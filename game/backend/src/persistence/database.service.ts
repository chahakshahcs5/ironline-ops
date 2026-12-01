import { Inject, Injectable, Logger, OnModuleDestroy, OnModuleInit, Optional } from '@nestjs/common';
import * as crypto from 'crypto';
import { Pool } from 'pg';
import { PERSISTENCE_SCHEMA_SQL } from './database.schema';
import { DATABASE_URL_TOKEN, buildPgPoolConfig } from './pg-config';
import {
  AccountRecord,
  AntiCheatAuditEvent,
  AntiCheatReplayFrame,
  AntiCheatReportRecord,
  AntiCheatReviewStatus,
  AntiCheatSuspect,
  ContractSyncEntry,
  FriendSummary,
  InventoryRecord,
  LeaderboardRow,
  MatchHistoryRow,
  MatchParticipantInput,
  ModeCareerStats,
  ProfileRecord,
  WeaponCareerStats,
  DEFAULT_UNLOCKED_WEAPONS,
  computeRankTier,
  isUuid,
} from './persistence.types';

function createDefaultProfile(accountId: string, displayName = 'Operator'): ProfileRecord {
  return {
    accountId,
    displayName: displayName || 'Operator',
    xp: 0,
    level: 1,
    mmr: 1000,
    peakMmr: 1000,
    rankTier: computeRankTier(1000),
    kills: 0,
    deaths: 0,
    headshots: 0,
    damageDealt: 0,
    wins: 0,
    matchesPlayed: 0,
    rankedWins: 0,
    rankedMatches: 0,
    winStreak: 0,
    bestWinStreak: 0,
    score: 0,
    modeStats: {},
    weaponStats: {},
    friends: [],
  };
}

export function computeEloDelta(
  playerMmr: number,
  opponentAvgMmr: number,
  matchesPlayed: number,
  kills: number,
  deaths: number,
  won: boolean,
  queueType: 'casual' | 'ranked' = 'casual',
): number {
  const expected = 1 / (1 + Math.pow(10, (opponentAvgMmr - playerMmr) / 400));
  const actual = won ? 1 : 0;
  const baseK = matchesPlayed < 10 ? 32 : 24;
  const k = queueType === 'ranked' ? baseK * 1.25 : baseK;
  const kd = kills / Math.max(1, deaths);
  const perfAdj = Math.max(-4, Math.min(6, Math.round((kd - 1.0) * 3)));
  let delta = Math.round(k * (actual - expected)) + perfAdj;
  if (won && delta < 4) delta = 4;
  if (!won && delta > -3) delta = -3;
  return delta;
}

function mergeStatsIntoRecord(
  p: ProfileRecord,
  params: {
    displayName?: string;
    kills: number;
    deaths: number;
    score: number;
    won: boolean;
    headshots?: number;
    damageDealt?: number;
    modeId?: string;
    queueType?: 'casual' | 'ranked';
    weaponStats?: Record<string, WeaponCareerStats>;
    opponentAvgMmr?: number;
  },
): ProfileRecord {
  if (params.displayName && params.displayName.trim().length > 0) {
    p.displayName = params.displayName.trim();
  }
  const safeKills = Math.max(0, params.kills);
  const safeDeaths = Math.max(0, params.deaths);
  const safeScore = Math.max(0, params.score);
  const safeHeadshots = Math.max(0, Math.floor(Number(params.headshots) || 0));
  const safeDamage = Math.max(0, Math.floor(Number(params.damageDealt) || 0));
  const queueType = params.queueType === 'ranked' ? 'ranked' : 'casual';
  const gainedXp = safeKills * 100 + (params.won ? (queueType === 'ranked' ? 450 : 350) : 120);
  const mmrDelta = computeEloDelta(
    p.mmr,
    params.opponentAvgMmr ?? 1000,
    p.matchesPlayed,
    safeKills,
    safeDeaths,
    params.won,
    queueType,
  );

  p.xp += gainedXp;
  p.level = 1 + Math.floor(p.xp / 1000);
  p.mmr = Math.max(100, p.mmr + mmrDelta);
  p.peakMmr = Math.max(p.peakMmr ?? p.mmr, p.mmr);
  p.rankTier = computeRankTier(p.mmr);
  p.kills += safeKills;
  p.deaths += safeDeaths;
  p.headshots = (p.headshots ?? 0) + safeHeadshots;
  p.damageDealt = (p.damageDealt ?? 0) + safeDamage;
  p.wins += params.won ? 1 : 0;
  p.matchesPlayed += 1;
  if (queueType === 'ranked') {
    p.rankedMatches = (p.rankedMatches ?? 0) + 1;
    p.rankedWins = (p.rankedWins ?? 0) + (params.won ? 1 : 0);
  }
  p.winStreak = params.won ? (p.winStreak ?? 0) + 1 : 0;
  p.bestWinStreak = Math.max(p.bestWinStreak ?? 0, p.winStreak);
  p.score += safeScore;

  const modeKey = (params.modeId && params.modeId.trim()) || 'tdm';
  p.modeStats = p.modeStats ?? {};
  const mPrev: ModeCareerStats = p.modeStats[modeKey] ?? { matches: 0, wins: 0, kills: 0, deaths: 0 };
  p.modeStats[modeKey] = {
    matches: mPrev.matches + 1,
    wins: mPrev.wins + (params.won ? 1 : 0),
    kills: mPrev.kills + safeKills,
    deaths: mPrev.deaths + safeDeaths,
  };

  if (params.weaponStats) {
    p.weaponStats = p.weaponStats ?? {};
    for (const [wid, ws] of Object.entries(params.weaponStats)) {
      if (!wid) continue;
      const wPrev: WeaponCareerStats = p.weaponStats[wid] ?? { kills: 0, headshots: 0, damage: 0 };
      p.weaponStats[wid] = {
        kills: wPrev.kills + Math.max(0, Math.floor(Number(ws.kills) || 0)),
        headshots: wPrev.headshots + Math.max(0, Math.floor(Number(ws.headshots) || 0)),
        damage: wPrev.damage + Math.max(0, Math.floor(Number(ws.damage) || 0)),
      };
    }
  }
  return p;
}

@Injectable()
export class DatabaseService implements OnModuleInit, OnModuleDestroy {
  private readonly logger = new Logger(DatabaseService.name);
  private pool: Pool | null = null;
  private initialized = false;

  // In-memory fallback stores used when DATABASE_URL is unset (unit tests / local dev without containers)
  private readonly memAccountsByUsername = new Map<string, AccountRecord>();
  private readonly memAccountsById = new Map<string, AccountRecord>();
  private readonly memProfiles = new Map<string, ProfileRecord>();
  private readonly memInventories = new Map<string, InventoryRecord>();
  private readonly memMatches: MatchHistoryRow[] = [];
  private readonly memAntiCheatReports: AntiCheatReportRecord[] = [];

  private readonly databaseUrl: string | undefined;

  constructor(@Optional() @Inject(DATABASE_URL_TOKEN) databaseUrl?: string) {
    this.databaseUrl = databaseUrl !== undefined ? databaseUrl : process.env.DATABASE_URL;
  }

  get isPostgresEnabled(): boolean {
    return this.pool !== null;
  }

  async onModuleInit(): Promise<void> {
    await this.ensureInitialized();
  }

  async onModuleDestroy(): Promise<void> {
    if (this.pool) {
      await this.pool.end();
      this.pool = null;
    }
  }

  async ensureInitialized(): Promise<void> {
    if (this.initialized) return;
    const url = this.databaseUrl?.trim();
    if (!url) {
      this.initialized = true;
      this.logger.warn('DATABASE_URL unset — running DatabaseService with in-memory fallback.');
      return;
    }

    this.pool = new Pool(buildPgPoolConfig(url));
    this.pool.on('error', (err) => {
      this.logger.error(`PostgreSQL pool error: ${err?.message ?? err}`);
    });

    await this.runWithStartupRetry(() => this.ensureSchema());
    this.initialized = true;
    this.logger.log('Connected to PostgreSQL persistence.');
  }

  private async runWithStartupRetry(fn: () => Promise<void>, attempts = 10): Promise<void> {
    let lastErr: unknown;
    for (let i = 0; i < attempts; ++i) {
      try {
        await fn();
        return;
      } catch (err) {
        lastErr = err;
        await new Promise((r) => setTimeout(r, 500));
      }
    }
    throw lastErr;
  }

  async ensureSchema(): Promise<void> {
    if (!this.pool) return;
    await this.pool.query(PERSISTENCE_SCHEMA_SQL);
  }

  async findAccountByUsername(username: string): Promise<AccountRecord | null> {
    await this.ensureInitialized();
    if (!this.pool) {
      return this.memAccountsByUsername.get(username) ?? null;
    }
    const res = await this.pool.query(
      'SELECT id, username, password_hash, banned, created_at FROM accounts WHERE username = $1',
      [username],
    );
    if (res.rows.length === 0) return null;
    const row = res.rows[0];
    return {
      id: String(row.id),
      username: String(row.username),
      passwordHash: String(row.password_hash),
      banned: Boolean(row.banned),
      createdAt: new Date(row.created_at).toISOString(),
    };
  }

  async findAccountById(accountId: string): Promise<AccountRecord | null> {
    await this.ensureInitialized();
    if (!this.pool || !isUuid(accountId)) {
      return this.memAccountsById.get(accountId) ?? null;
    }
    const res = await this.pool.query(
      'SELECT id, username, password_hash, banned, created_at FROM accounts WHERE id = $1',
      [accountId],
    );
    if (res.rows.length === 0) return null;
    const row = res.rows[0];
    return {
      id: String(row.id),
      username: String(row.username),
      passwordHash: String(row.password_hash),
      banned: Boolean(row.banned),
      createdAt: new Date(row.created_at).toISOString(),
    };
  }

  async setAccountBanned(accountId: string, banned: boolean): Promise<void> {
    await this.ensureInitialized();
    const mem = this.memAccountsById.get(accountId);
    if (mem) {
      mem.banned = banned;
    }
    if (!this.pool || !isUuid(accountId)) return;
    await this.pool.query('UPDATE accounts SET banned = $2 WHERE id = $1', [accountId, banned]);
  }

  async createAccount(id: string, username: string, passwordHash: string): Promise<AccountRecord> {
    await this.ensureInitialized();
    if (!this.pool) {
      const rec: AccountRecord = {
        id,
        username,
        passwordHash,
        createdAt: new Date().toISOString(),
      };
      this.memAccountsByUsername.set(username, rec);
      this.memAccountsById.set(id, rec);
      await this.getOrCreateProfile(id, username);
      await this.getInventory(id);
      return rec;
    }

    const client = await this.pool.connect();
    try {
      await client.query('BEGIN');
      const accRes = await client.query(
        'INSERT INTO accounts (id, username, password_hash) VALUES ($1, $2, $3) RETURNING id, username, password_hash, created_at',
        [id, username, passwordHash],
      );
      await client.query(
        'INSERT INTO player_profiles (account_id, display_name) VALUES ($1, $2) ON CONFLICT (account_id) DO NOTHING',
        [id, username],
      );
      await client.query(
        'INSERT INTO player_inventories (account_id, unlocked_weapons) VALUES ($1, $2::jsonb) ON CONFLICT (account_id) DO NOTHING',
        [id, JSON.stringify(DEFAULT_UNLOCKED_WEAPONS)],
      );
      await client.query('COMMIT');
      const row = accRes.rows[0];
      return {
        id: String(row.id),
        username: String(row.username),
        passwordHash: String(row.password_hash),
        createdAt: new Date(row.created_at).toISOString(),
      };
    } catch (err) {
      await client.query('ROLLBACK');
      throw err;
    } finally {
      client.release();
    }
  }

  async getOrCreateProfile(accountId: string, displayName = 'Operator'): Promise<ProfileRecord> {
    await this.ensureInitialized();
    if (!this.pool || !isUuid(accountId)) {
      let p = this.memProfiles.get(accountId);
      if (!p) {
        p = createDefaultProfile(accountId, displayName);
        this.memProfiles.set(accountId, p);
      } else if (displayName && displayName !== 'Operator' && p.displayName === 'Operator') {
        p.displayName = displayName;
      }
      p.rankTier = computeRankTier(p.mmr);
      p.friendDetails = p.friends.map((fid) => {
        const fp = this.memProfiles.get(fid);
        const mmr = fp?.mmr ?? 1000;
        return {
          accountId: fid,
          displayName: fp?.displayName ?? fid,
          level: fp?.level ?? 1,
          mmr,
          rankTier: computeRankTier(mmr),
        };
      });
      return p;
    }

    const accCheck = await this.pool.query('SELECT id, username FROM accounts WHERE id = $1', [accountId]);
    if (accCheck.rows.length === 0) {
      // Non-account UUID (e.g., unit test ID): return transient default or memory-backed profile
      let p = this.memProfiles.get(accountId);
      if (!p) {
        p = createDefaultProfile(accountId, displayName);
        this.memProfiles.set(accountId, p);
      }
      p.rankTier = computeRankTier(p.mmr);
      p.friendDetails = p.friends.map((fid) => {
        const fp = this.memProfiles.get(fid);
        const mmr = fp?.mmr ?? 1000;
        return {
          accountId: fid,
          displayName: fp?.displayName ?? fid,
          level: fp?.level ?? 1,
          mmr,
          rankTier: computeRankTier(mmr),
        };
      });
      return p;
    }

    const fallbackName = displayName !== 'Operator' ? displayName : String(accCheck.rows[0].username);
    await this.pool.query(
      'INSERT INTO player_profiles (account_id, display_name) VALUES ($1, $2) ON CONFLICT (account_id) DO NOTHING',
      [accountId, fallbackName],
    );
    const profRes = await this.pool.query(
      `SELECT account_id, display_name, xp, level, mmr, peak_mmr, kills, deaths, headshots, damage_dealt,
              wins, matches_played, ranked_wins, ranked_matches, win_streak, best_win_streak,
              score, credits, contracts_json, mode_stats_json, weapon_stats_json
       FROM player_profiles WHERE account_id = $1`,
      [accountId],
    );
    const friendsRes = await this.pool.query(
      `SELECT pf.friend_id, COALESCE(pp.display_name, a.username) AS display_name,
              COALESCE(pp.level, 1) AS level, COALESCE(pp.mmr, 1000) AS mmr
       FROM player_friends pf
       JOIN accounts a ON a.id = pf.friend_id
       LEFT JOIN player_profiles pp ON pp.account_id = pf.friend_id
       WHERE pf.account_id = $1
       ORDER BY pf.created_at ASC`,
      [accountId],
    );
    const row = profRes.rows[0];
    const mmr = Number(row.mmr);
    return {
      accountId: String(row.account_id),
      displayName: String(row.display_name),
      xp: Number(row.xp),
      level: Number(row.level),
      mmr,
      peakMmr: Math.max(mmr, Number(row.peak_mmr ?? mmr)),
      rankTier: computeRankTier(mmr),
      kills: Number(row.kills),
      deaths: Number(row.deaths),
      headshots: Number(row.headshots ?? 0),
      damageDealt: Number(row.damage_dealt ?? 0),
      wins: Number(row.wins),
      matchesPlayed: Number(row.matches_played),
      rankedWins: Number(row.ranked_wins ?? 0),
      rankedMatches: Number(row.ranked_matches ?? 0),
      winStreak: Number(row.win_streak ?? 0),
      bestWinStreak: Number(row.best_win_streak ?? 0),
      score: Number(row.score),
      credits: row.credits !== undefined ? Number(row.credits) : 1500,
      contracts: Array.isArray(row.contracts_json) ? (row.contracts_json as ContractSyncEntry[]) : [],
      modeStats: (row.mode_stats_json && typeof row.mode_stats_json === 'object') ? row.mode_stats_json : {},
      weaponStats: (row.weapon_stats_json && typeof row.weapon_stats_json === 'object') ? row.weapon_stats_json : {},
      friends: friendsRes.rows.map((r) => String(r.friend_id)),
      friendDetails: friendsRes.rows.map((r) => {
        const fMmr = Number(r.mmr);
        return {
          accountId: String(r.friend_id),
          displayName: String(r.display_name),
          level: Number(r.level),
          mmr: fMmr,
          rankTier: computeRankTier(fMmr),
        };
      }),
    };
  }

  async syncContractsToProfile(
    accountId: string,
    creditsBonus: number,
    xpBonus: number,
    contracts: ContractSyncEntry[],
  ): Promise<ProfileRecord> {
    await this.ensureInitialized();
    const safeCredits = Math.max(0, Math.min(5000, Math.floor(Number(creditsBonus) || 0)));
    const safeXp = Math.max(0, Math.min(5000, Math.floor(Number(xpBonus) || 0)));
    const sanitized = (Array.isArray(contracts) ? contracts : [])
      .filter((c) => c && typeof c.id === 'string' && c.id.length > 0)
      .slice(0, 16)
      .map((c) => ({
        id: c.id,
        progress: Math.max(0, Math.floor(Number(c.progress) || 0)),
        completed: Boolean(c.completed),
        claimed: Boolean(c.claimed),
      }));

    const existing = await this.getOrCreateProfile(accountId);
    if (!this.pool || !isUuid(accountId)) {
      existing.credits = (existing.credits ?? 1500) + safeCredits;
      existing.xp += safeXp;
      existing.level = 1 + Math.floor(existing.xp / 1000);
      existing.contracts = sanitized;
      return existing;
    }

    const exists = await this.pool.query('SELECT id FROM accounts WHERE id = $1', [accountId]);
    if (exists.rows.length === 0) {
      existing.credits = (existing.credits ?? 1500) + safeCredits;
      existing.xp += safeXp;
      existing.level = 1 + Math.floor(existing.xp / 1000);
      existing.contracts = sanitized;
      return existing;
    }

    await this.pool.query(
      `UPDATE player_profiles
       SET credits = credits + $2,
           xp = xp + $3,
           level = 1 + FLOOR((xp + $3) / 1000.0)::int,
           contracts_json = $4::jsonb
       WHERE account_id = $1`,
      [accountId, safeCredits, safeXp, JSON.stringify(sanitized)],
    );
    return this.getOrCreateProfile(accountId);
  }

  async addFriend(accountId: string, friendId: string): Promise<ProfileRecord> {
    await this.ensureInitialized();
    const prof = await this.getOrCreateProfile(accountId);
    if (!friendId || friendId === accountId) {
      return prof;
    }
    if (!this.pool || !isUuid(accountId) || !isUuid(friendId)) {
      if (!prof.friends.includes(friendId)) {
        prof.friends.push(friendId);
      }
      return this.getOrCreateProfile(accountId);
    }

    const friendExists = await this.pool.query('SELECT id FROM accounts WHERE id = $1', [friendId]);
    if (friendExists.rows.length > 0) {
      await this.pool.query(
        'INSERT INTO player_friends (account_id, friend_id) VALUES ($1, $2) ON CONFLICT DO NOTHING',
        [accountId, friendId],
      );
    }
    return this.getOrCreateProfile(accountId);
  }

  async applyMatchOutcomeToProfile(
    accountId: string,
    displayName: string | undefined,
    kills: number,
    deaths: number,
    score: number,
    won: boolean,
    extras?: {
      headshots?: number;
      damageDealt?: number;
      modeId?: string;
      queueType?: 'casual' | 'ranked';
      weaponStats?: Record<string, WeaponCareerStats>;
      opponentAvgMmr?: number;
    },
  ): Promise<ProfileRecord> {
    if (!this.pool || !isUuid(accountId)) {
      const p = await this.getOrCreateProfile(accountId, displayName ?? 'Operator');
      return mergeStatsIntoRecord(p, { displayName, kills, deaths, score, won, ...extras });
    }

    const exists = await this.pool.query('SELECT id FROM accounts WHERE id = $1', [accountId]);
    if (exists.rows.length === 0) {
      const p = await this.getOrCreateProfile(accountId, displayName ?? 'Operator');
      return mergeStatsIntoRecord(p, { displayName, kills, deaths, score, won, ...extras });
    }

    const cur = await this.getOrCreateProfile(accountId, displayName ?? 'Operator');
    const updated = mergeStatsIntoRecord({ ...cur, modeStats: { ...cur.modeStats }, weaponStats: { ...cur.weaponStats } }, {
      displayName,
      kills,
      deaths,
      score,
      won,
      ...extras,
    });
    await this.pool.query(
      `UPDATE player_profiles
       SET display_name = $2,
           xp = $3,
           level = $4,
           mmr = $5,
           peak_mmr = $6,
           kills = $7,
           deaths = $8,
           headshots = $9,
           damage_dealt = $10,
           wins = $11,
           matches_played = $12,
           ranked_wins = $13,
           ranked_matches = $14,
           win_streak = $15,
           best_win_streak = $16,
           score = $17,
           mode_stats_json = $18::jsonb,
           weapon_stats_json = $19::jsonb
       WHERE account_id = $1`,
      [
        accountId,
        updated.displayName,
        updated.xp,
        updated.level,
        updated.mmr,
        updated.peakMmr,
        updated.kills,
        updated.deaths,
        updated.headshots,
        updated.damageDealt,
        updated.wins,
        updated.matchesPlayed,
        updated.rankedWins,
        updated.rankedMatches,
        updated.winStreak,
        updated.bestWinStreak,
        updated.score,
        JSON.stringify(updated.modeStats ?? {}),
        JSON.stringify(updated.weaponStats ?? {}),
      ],
    );
    return this.getOrCreateProfile(accountId);
  }

  async getInventory(accountId: string): Promise<InventoryRecord> {
    await this.ensureInitialized();
    if (!this.pool || !isUuid(accountId)) {
      let inv = this.memInventories.get(accountId);
      if (!inv) {
        inv = {
          accountId,
          unlockedWeapons: [...DEFAULT_UNLOCKED_WEAPONS],
          equippedPrimary: 'ar_m4',
          equippedSecondary: 'pistol_p226',
        };
        this.memInventories.set(accountId, inv);
      }
      return inv;
    }

    const accRes = await this.pool.query('SELECT id FROM accounts WHERE id = $1', [accountId]);
    if (accRes.rows.length === 0) {
      let inv = this.memInventories.get(accountId);
      if (!inv) {
        inv = {
          accountId,
          unlockedWeapons: [...DEFAULT_UNLOCKED_WEAPONS],
          equippedPrimary: 'ar_m4',
          equippedSecondary: 'pistol_p226',
        };
        this.memInventories.set(accountId, inv);
      }
      return inv;
    }

    await this.pool.query(
      'INSERT INTO player_inventories (account_id, unlocked_weapons) VALUES ($1, $2::jsonb) ON CONFLICT (account_id) DO NOTHING',
      [accountId, JSON.stringify(DEFAULT_UNLOCKED_WEAPONS)],
    );
    const res = await this.pool.query(
      'SELECT account_id, unlocked_weapons, equipped_primary, equipped_secondary FROM player_inventories WHERE account_id = $1',
      [accountId],
    );
    const row = res.rows[0];
    return {
      accountId: String(row.account_id),
      unlockedWeapons: Array.isArray(row.unlocked_weapons)
        ? row.unlocked_weapons.map(String)
        : [...DEFAULT_UNLOCKED_WEAPONS],
      equippedPrimary: String(row.equipped_primary),
      equippedSecondary: String(row.equipped_secondary),
    };
  }

  async recordMatchResult(
    matchId: string,
    modeId: string,
    mapId: string | undefined,
    participants: MatchParticipantInput[],
    topScorer: string | undefined,
    queueType: 'casual' | 'ranked' = 'casual',
  ): Promise<void> {
    await this.ensureInitialized();
    const recordedAt = new Date().toISOString();

    const preMmrs = new Map<string, number>();
    for (const p of participants) {
      const existing = await this.getOrCreateProfile(p.accountId, p.displayName);
      preMmrs.set(p.accountId, existing.mmr);
    }
    const avgOpponentFor = (accountId: string): number => {
      const others = participants.filter((o) => o.accountId !== accountId);
      if (others.length === 0) return 1000;
      const sum = others.reduce((acc, o) => acc + (preMmrs.get(o.accountId) ?? 1000), 0);
      return Math.round(sum / others.length);
    };

    if (!this.pool || !isUuid(matchId)) {
      this.memMatches.unshift({
        matchId,
        modeId: modeId || 'tdm',
        mapId,
        queueType,
        recordedAt,
        participantCount: participants.length,
        topScorer,
      });
      if (this.memMatches.length > 50) {
        this.memMatches.length = 50;
      }
      for (const p of participants) {
        const memProf = await this.getOrCreateProfile(p.accountId, p.displayName);
        mergeStatsIntoRecord(memProf, {
          displayName: p.displayName,
          kills: p.kills,
          deaths: p.deaths,
          score: p.score,
          won: p.won,
          headshots: p.headshots,
          damageDealt: p.damageDealt,
          modeId,
          queueType,
          weaponStats: p.weaponStats,
          opponentAvgMmr: avgOpponentFor(p.accountId),
        });
      }
      return;
    }

    const client = await this.pool.connect();
    try {
      await client.query('BEGIN');
      await client.query(
        `INSERT INTO match_history (match_id, mode_id, map_id, queue_type, participant_count, top_scorer, ended_at)
         VALUES ($1, $2, $3, $4, $5, $6, NOW())
         ON CONFLICT (match_id) DO NOTHING`,
        [matchId, modeId || 'tdm', mapId ?? '', queueType, participants.length, topScorer ?? null],
      );

      for (const p of participants) {
        let verifiedAccountId: string | null = null;
        if (isUuid(p.accountId)) {
          const accCheck = await client.query('SELECT id FROM accounts WHERE id = $1', [p.accountId]);
          if (accCheck.rows.length > 0) {
            verifiedAccountId = p.accountId;
          }
        }
        await client.query(
          `INSERT INTO match_participants (match_id, participant_key, account_id, display_name, kills, deaths, score, won)
           VALUES ($1, $2, $3, $4, $5, $6, $7, $8)
           ON CONFLICT (match_id, participant_key) DO NOTHING`,
          [matchId, p.accountId, verifiedAccountId, p.displayName, p.kills, p.deaths, p.score, p.won],
        );

        if (verifiedAccountId) {
          await this.applyMatchOutcomeToProfile(
            verifiedAccountId,
            p.displayName,
            p.kills,
            p.deaths,
            p.score,
            p.won,
            {
              headshots: p.headshots,
              damageDealt: p.damageDealt,
              modeId,
              queueType,
              weaponStats: p.weaponStats,
              opponentAvgMmr: avgOpponentFor(p.accountId),
            },
          );
        }
      }
      await client.query('COMMIT');
    } catch (err) {
      await client.query('ROLLBACK');
      throw err;
    } finally {
      client.release();
    }
  }

  async getLeaderboard(limit = 20, sortBy: 'score' | 'mmr' = 'score'): Promise<LeaderboardRow[]> {
    await this.ensureInitialized();
    if (!this.pool) {
      return Array.from(this.memProfiles.values())
        .filter((p) => p.matchesPlayed > 0 || p.score > 0 || p.kills > 0)
        .map((p) => ({
          accountId: p.accountId,
          displayName: p.displayName,
          mmr: p.mmr,
          rankTier: computeRankTier(p.mmr),
          kills: p.kills,
          deaths: p.deaths,
          wins: p.wins,
          matchesPlayed: p.matchesPlayed,
          score: p.score,
          winStreak: p.winStreak ?? 0,
          kdRatio: Number((p.kills / Math.max(1, p.deaths)).toFixed(2)),
        }))
        .sort((a, b) => (sortBy === 'mmr' ? (b.mmr - a.mmr || b.score - a.score) : (b.score - a.score || b.mmr - a.mmr)))
        .slice(0, limit);
    }

    const orderCol = sortBy === 'mmr' ? 'mmr DESC, score DESC, wins DESC' : 'score DESC, wins DESC, kills DESC';
    const res = await this.pool.query(
      `SELECT account_id, display_name, mmr, kills, deaths, wins, matches_played, score, win_streak
       FROM player_profiles
       WHERE matches_played > 0 OR score > 0 OR kills > 0
       ORDER BY ${orderCol}
       LIMIT $1`,
      [limit],
    );
    return res.rows.map((r) => {
      const kills = Number(r.kills);
      const deaths = Number(r.deaths);
      const mmr = Number(r.mmr ?? 1000);
      return {
        accountId: String(r.account_id),
        displayName: String(r.display_name),
        mmr,
        rankTier: computeRankTier(mmr),
        kills,
        deaths,
        wins: Number(r.wins),
        matchesPlayed: Number(r.matches_played),
        score: Number(r.score),
        winStreak: Number(r.win_streak ?? 0),
        kdRatio: Number((kills / Math.max(1, deaths)).toFixed(2)),
      };
    });
  }

  async getRecentMatches(limit = 15): Promise<MatchHistoryRow[]> {
    await this.ensureInitialized();
    if (!this.pool) {
      return this.memMatches.slice(0, limit);
    }

    const res = await this.pool.query(
      `SELECT match_id, mode_id, map_id, queue_type, ended_at, participant_count, top_scorer
       FROM match_history
       ORDER BY ended_at DESC
       LIMIT $1`,
      [limit],
    );
    return res.rows.map((r) => ({
      matchId: String(r.match_id),
      modeId: String(r.mode_id),
      mapId: r.map_id ? String(r.map_id) : undefined,
      queueType: r.queue_type === 'ranked' ? 'ranked' : 'casual',
      recordedAt: new Date(r.ended_at).toISOString(),
      participantCount: Number(r.participant_count),
      topScorer: r.top_scorer ? String(r.top_scorer) : undefined,
    }));
  }

  async recordAntiCheatReport(input: {
    reportId?: string;
    matchId: string;
    modeId?: string;
    mapId?: string;
    totalEvents?: number;
    warningCount?: number;
    criticalCount?: number;
    suspects?: AntiCheatSuspect[];
    events?: AntiCheatAuditEvent[];
    replayFrames?: AntiCheatReplayFrame[];
  }): Promise<AntiCheatReportRecord> {
    await this.ensureInitialized();
    const events = Array.isArray(input.events) ? input.events.slice(-120) : [];
    const replayFrames = Array.isArray(input.replayFrames) ? input.replayFrames.slice(-90) : [];
    const suspects = Array.isArray(input.suspects) ? input.suspects.slice(0, 32) : [];
    const warningCount = Math.max(0, Number(input.warningCount ?? events.filter((e) => e.severity === 'warning').length));
    const criticalCount = Math.max(0, Number(input.criticalCount ?? events.filter((e) => e.severity === 'critical').length));
    const totalEvents = Math.max(events.length, Number(input.totalEvents ?? warningCount + criticalCount));
    const record: AntiCheatReportRecord = {
      reportId: input.reportId?.trim() || crypto.randomUUID(),
      matchId: input.matchId.trim(),
      modeId: input.modeId?.trim() || 'tdm',
      mapId: input.mapId?.trim() || '',
      createdAt: new Date().toISOString(),
      totalEvents,
      warningCount,
      criticalCount,
      reviewStatus: criticalCount > 0 ? 'flagged' : 'pending',
      suspects,
      events,
      replayFrames,
    };

    if (!this.pool || !isUuid(record.reportId)) {
      this.memAntiCheatReports.unshift(record);
      if (this.memAntiCheatReports.length > 50) {
        this.memAntiCheatReports.length = 50;
      }
      return record;
    }

    await this.pool.query(
      `INSERT INTO match_anticheat_reports
       (report_id, match_id, mode_id, map_id, total_events, warning_count, critical_count,
        review_status, suspects_json, events_json, replay_frames_json)
       VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9::jsonb, $10::jsonb, $11::jsonb)`,
      [
        record.reportId,
        record.matchId,
        record.modeId,
        record.mapId,
        record.totalEvents,
        record.warningCount,
        record.criticalCount,
        record.reviewStatus,
        JSON.stringify(record.suspects),
        JSON.stringify(record.events),
        JSON.stringify(record.replayFrames),
      ],
    );
    return record;
  }

  async listAntiCheatReports(matchId?: string, limit = 25): Promise<AntiCheatReportRecord[]> {
    await this.ensureInitialized();
    const safeLimit = Math.max(1, Math.min(100, limit));
    if (!this.pool) {
      return this.memAntiCheatReports
        .filter((r) => !matchId || r.matchId === matchId)
        .slice(0, safeLimit);
    }

    const res = matchId
      ? await this.pool.query(
          `SELECT * FROM match_anticheat_reports WHERE match_id = $1 ORDER BY created_at DESC LIMIT $2`,
          [matchId, safeLimit],
        )
      : await this.pool.query(
          `SELECT * FROM match_anticheat_reports ORDER BY created_at DESC LIMIT $1`,
          [safeLimit],
        );
    return res.rows.map((r) => ({
      reportId: String(r.report_id),
      matchId: String(r.match_id),
      modeId: String(r.mode_id),
      mapId: String(r.map_id ?? ''),
      createdAt: new Date(r.created_at).toISOString(),
      totalEvents: Number(r.total_events),
      warningCount: Number(r.warning_count),
      criticalCount: Number(r.critical_count),
      reviewStatus: (r.review_status as AntiCheatReviewStatus) ?? 'pending',
      reviewedBy: r.reviewed_by ? String(r.reviewed_by) : undefined,
      reviewNote: r.review_note ? String(r.review_note) : undefined,
      reviewedAt: r.reviewed_at ? new Date(r.reviewed_at).toISOString() : undefined,
      suspects: Array.isArray(r.suspects_json) ? r.suspects_json : [],
      events: Array.isArray(r.events_json) ? r.events_json : [],
      replayFrames: Array.isArray(r.replay_frames_json) ? r.replay_frames_json : [],
    }));
  }

  async reviewAntiCheatReport(
    reportId: string,
    decision: AntiCheatReviewStatus,
    reviewedBy: string,
    reviewNote?: string,
  ): Promise<AntiCheatReportRecord | null> {
    await this.ensureInitialized();
    const reviewedAt = new Date().toISOString();
    let target: AntiCheatReportRecord | null = null;

    if (!this.pool || !isUuid(reportId)) {
      target = this.memAntiCheatReports.find((r) => r.reportId === reportId) ?? null;
      if (!target) return null;
      target.reviewStatus = decision;
      target.reviewedBy = reviewedBy;
      target.reviewNote = reviewNote;
      target.reviewedAt = reviewedAt;
    } else {
      const upd = await this.pool.query(
        `UPDATE match_anticheat_reports
         SET review_status = $2, reviewed_by = $3, review_note = $4, reviewed_at = NOW()
         WHERE report_id = $1
         RETURNING *`,
        [reportId, decision, reviewedBy, reviewNote ?? null],
      );
      if (upd.rows.length === 0) return null;
      const r = upd.rows[0];
      target = {
        reportId: String(r.report_id),
        matchId: String(r.match_id),
        modeId: String(r.mode_id),
        mapId: String(r.map_id ?? ''),
        createdAt: new Date(r.created_at).toISOString(),
        totalEvents: Number(r.total_events),
        warningCount: Number(r.warning_count),
        criticalCount: Number(r.critical_count),
        reviewStatus: (r.review_status as AntiCheatReviewStatus) ?? decision,
        reviewedBy: r.reviewed_by ? String(r.reviewed_by) : undefined,
        reviewNote: r.review_note ? String(r.review_note) : undefined,
        reviewedAt: r.reviewed_at ? new Date(r.reviewed_at).toISOString() : reviewedAt,
        suspects: Array.isArray(r.suspects_json) ? r.suspects_json : [],
        events: Array.isArray(r.events_json) ? r.events_json : [],
        replayFrames: Array.isArray(r.replay_frames_json) ? r.replay_frames_json : [],
      };
    }

    if (decision === 'banned' && target) {
      for (const s of target.suspects) {
        if (s.accountId) {
          await this.setAccountBanned(s.accountId, true);
        }
      }
    }
    return target;
  }
}
