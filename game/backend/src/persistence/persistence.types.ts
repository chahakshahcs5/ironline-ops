export interface AccountRecord {
  id: string;
  username: string;
  passwordHash: string;
  banned?: boolean;
  createdAt: string;
}

export interface FriendSummary {
  accountId: string;
  displayName: string;
  level: number;
  mmr: number;
  rankTier?: string;
}

export interface ContractSyncEntry {
  id: string;
  progress: number;
  completed: boolean;
  claimed: boolean;
}

export interface ModeCareerStats {
  matches: number;
  wins: number;
  kills: number;
  deaths: number;
}

export interface WeaponCareerStats {
  kills: number;
  headshots: number;
  damage: number;
}

export type RankDivisionTier =
  | 'Bronze'
  | 'Silver'
  | 'Gold'
  | 'Platinum'
  | 'Diamond'
  | 'Master'
  | 'Apex';

export function computeRankTier(mmr: number): RankDivisionTier {
  if (mmr >= 2400) return 'Apex';
  if (mmr >= 2050) return 'Master';
  if (mmr >= 1750) return 'Diamond';
  if (mmr >= 1450) return 'Platinum';
  if (mmr >= 1150) return 'Gold';
  if (mmr >= 850) return 'Silver';
  return 'Bronze';
}

export interface ProfileRecord {
  accountId: string;
  displayName: string;
  xp: number;
  level: number;
  mmr: number;
  peakMmr: number;
  rankTier: RankDivisionTier;
  kills: number;
  deaths: number;
  headshots: number;
  damageDealt: number;
  wins: number;
  matchesPlayed: number;
  rankedWins: number;
  rankedMatches: number;
  winStreak: number;
  bestWinStreak: number;
  score: number;
  credits?: number;
  contracts?: ContractSyncEntry[];
  modeStats?: Record<string, ModeCareerStats>;
  weaponStats?: Record<string, WeaponCareerStats>;
  friends: string[];
  friendDetails?: FriendSummary[];
}

export interface InventoryRecord {
  accountId: string;
  unlockedWeapons: string[];
  equippedPrimary: string;
  equippedSecondary: string;
}

export interface MatchParticipantInput {
  accountId: string;
  displayName: string;
  kills: number;
  deaths: number;
  score: number;
  won: boolean;
  headshots?: number;
  damageDealt?: number;
  weaponStats?: Record<string, WeaponCareerStats>;
}

export interface LeaderboardRow {
  accountId: string;
  displayName: string;
  mmr: number;
  rankTier: RankDivisionTier;
  kills: number;
  deaths: number;
  wins: number;
  matchesPlayed: number;
  score: number;
  winStreak: number;
  kdRatio: number;
}

export interface MatchHistoryRow {
  matchId: string;
  modeId: string;
  mapId?: string;
  queueType?: 'casual' | 'ranked';
  recordedAt: string;
  participantCount: number;
  topScorer?: string;
}

export interface AntiCheatAuditEvent {
  serverTick: number;
  peerId: number;
  actorId: number;
  accountId?: string;
  severity: 'info' | 'warning' | 'critical';
  category: string;
  detail: string;
}

export interface AntiCheatReplayPose {
  actorId: number;
  teamId: number;
  alive: boolean;
  pos: [number, number, number];
  yaw: number;
  pitch: number;
}

export interface AntiCheatReplayFrame {
  tick: number;
  actors: AntiCheatReplayPose[];
}

export interface AntiCheatSuspect {
  actorId: number;
  accountId: string;
  displayName: string;
  warningCount: number;
  criticalCount: number;
  riskScore: number;
  categories: string[];
}

export type AntiCheatReviewStatus = 'pending' | 'cleared' | 'flagged' | 'banned';

export interface AntiCheatReportRecord {
  reportId: string;
  matchId: string;
  modeId: string;
  mapId: string;
  createdAt: string;
  totalEvents: number;
  warningCount: number;
  criticalCount: number;
  reviewStatus: AntiCheatReviewStatus;
  reviewedBy?: string;
  reviewNote?: string;
  reviewedAt?: string;
  suspects: AntiCheatSuspect[];
  events: AntiCheatAuditEvent[];
  replayFrames: AntiCheatReplayFrame[];
}

export const DEFAULT_UNLOCKED_WEAPONS = ['ar_m4', 'smg_mp5', 'shotgun_m870', 'sniper_awm', 'pistol_p226'];
const UUID_REGEX = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i;

export function isUuid(v: string): boolean {
  return UUID_REGEX.test(v);
}
