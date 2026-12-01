import {
  BadRequestException,
  ForbiddenException,
  Injectable,
  NotFoundException,
  Optional,
} from '@nestjs/common';
import * as crypto from 'crypto';
import { CacheService } from '../persistence/persistence.module';
import {
  BASE_MMR_WINDOW,
  BASE_RANKED_MMR_WINDOW,
  CUSTOM_MAPS_KEY,
  CustomMapRecord,
  DEFAULT_QUEUE_TIMEOUT_MS,
  DEFAULT_REGIONS,
  GameRoomAssignment,
  MAX_MMR_WINDOW,
  MAX_RANKED_MMR_WINDOW,
  MAX_ROOM_PLAYERS,
  MMR_EXPAND_INTERVAL_MS,
  MMR_EXPAND_STEP,
  MatchTicket,
  PARTIES_KEY,
  PartyMember,
  PartyState,
  QUEUE_KEY,
  QueueType,
  ROOMS_KEY,
  RegisteredGameServer,
  SERVERS_KEY,
  SERVER_HEARTBEAT_TTL_MS,
  TICKET_ASSIGNMENTS_KEY,
  TicketStatusResult,
} from './matchmaking.types';

@Injectable()
export class MatchmakingService {
  private readonly cache: CacheService;
  private readonly serverSecret = process.env.DEDICATED_SERVER_SECRET ?? 'dev-server-secret';

  constructor(@Optional() cache?: CacheService) {
    this.cache = cache ?? new CacheService('');
  }

  private async loadJson<T>(key: string, fallback: T): Promise<T> {
    const raw = await this.cache.get(key);
    if (!raw) return fallback;
    try {
      return JSON.parse(raw) as T;
    } catch {
      return fallback;
    }
  }

  private saveJson<T>(key: string, value: T, ttlSec = 86400): Promise<void> {
    return this.cache.set(key, JSON.stringify(value), ttlSec);
  }

  computeSearchWindowMmr(ticket: MatchTicket, nowMs = Date.now()): number {
    const waitedMs = Math.max(0, nowMs - ticket.queuedAt);
    const steps = Math.floor(waitedMs / MMR_EXPAND_INTERVAL_MS);
    const isRanked = ticket.queueType === 'ranked';
    const base = isRanked ? BASE_RANKED_MMR_WINDOW : BASE_MMR_WINDOW;
    const cap = isRanked ? MAX_RANKED_MMR_WINDOW : MAX_MMR_WINDOW;
    const step = isRanked ? 75 : MMR_EXPAND_STEP;
    return Math.min(cap, base + steps * step);
  }

  private canTicketsMatch(a: MatchTicket, b: MatchTicket, nowMs: number): boolean {
    const qA = a.queueType ?? 'casual';
    const qB = b.queueType ?? 'casual';
    if (a.modeId !== b.modeId || a.region !== b.region || qA !== qB) return false;
    const windowA = this.computeSearchWindowMmr(a, nowMs);
    const windowB = this.computeSearchWindowMmr(b, nowMs);
    const minWindow = (qA === 'ranked') ? Math.min(windowA, windowB) : Math.max(windowA, windowB);
    return Math.abs(a.mmr - b.mmr) <= minWindow;
  }

  private draftBalancedTeams(selected: MatchTicket[]): Record<string, 0 | 1> {
    const sorted = [...selected].sort((a, b) => b.mmr - a.mmr);
    let team0Mmr = 0;
    let team1Mmr = 0;
    let team0Count = 0;
    let team1Count = 0;
    const teams: Record<string, 0 | 1> = {};
    for (const ticket of sorted) {
      const n = Math.max(1, ticket.playerIds.length);
      const assignTeam1 =
        (team1Count < team0Count) ||
        (team1Count === team0Count && team1Mmr < team0Mmr);
      const team: 0 | 1 = assignTeam1 ? 1 : 0;
      for (const pid of ticket.playerIds) {
        teams[pid] = team;
      }
      if (team === 0) {
        team0Mmr += ticket.mmr * n;
        team0Count += n;
      } else {
        team1Mmr += ticket.mmr * n;
        team1Count += n;
      }
    }
    return teams;
  }

  private async loadHealthyServers(nowMs = Date.now()): Promise<RegisteredGameServer[]> {
    const all = await this.loadJson<RegisteredGameServer[]>(SERVERS_KEY, []);
    const healthy = all.filter((s) => nowMs - s.lastHeartbeatAt <= SERVER_HEARTBEAT_TTL_MS);
    if (healthy.length !== all.length) {
      await this.saveJson(SERVERS_KEY, healthy, 3600);
    }
    return healthy;
  }

  async registerServer(
    serverSecretHeader: string | undefined,
    payload: {
      serverId?: string;
      host: string;
      port: number;
      region?: string;
      modeId?: string;
      mapConfigPath?: string;
      currentPlayers?: number;
      maxPlayers?: number;
      activeRoomId?: string;
    },
  ): Promise<RegisteredGameServer> {
    if (serverSecretHeader !== this.serverSecret) {
      throw new ForbiddenException('Only authenticated dedicated servers may register');
    }
    if (!payload || !payload.host || !payload.port) {
      throw new BadRequestException('host and port are required');
    }
    const nowMs = Date.now();
    const servers = await this.loadHealthyServers(nowMs);
    const serverId = payload.serverId?.trim() || `${payload.host}:${payload.port}`;
    const next: RegisteredGameServer = {
      serverId,
      host: payload.host.trim(),
      port: Number(payload.port),
      region: payload.region?.trim() || 'global',
      modeId: payload.modeId?.trim() || 'tdm',
      mapConfigPath: payload.mapConfigPath?.trim() || 'maps/training_compound.json',
      currentPlayers: Math.max(0, Number(payload.currentPlayers ?? 0)),
      maxPlayers: Math.max(2, Number(payload.maxPlayers ?? 16)),
      activeRoomId: payload.activeRoomId,
      lastHeartbeatAt: nowMs,
    };
    const idx = servers.findIndex((s) => s.serverId === serverId);
    if (idx >= 0) {
      servers[idx] = { ...servers[idx], ...next, activeRoomId: next.activeRoomId ?? servers[idx].activeRoomId };
    } else {
      servers.push(next);
    }
    await this.saveJson(SERVERS_KEY, servers, 3600);
    return servers[idx >= 0 ? idx : servers.length - 1];
  }

  async heartbeatServer(
    serverSecretHeader: string | undefined,
    payload: {
      serverId: string;
      currentPlayers?: number;
      maxPlayers?: number;
      modeId?: string;
      mapConfigPath?: string;
      activeRoomId?: string;
    },
  ): Promise<RegisteredGameServer | null> {
    if (serverSecretHeader !== this.serverSecret) {
      throw new ForbiddenException('Only authenticated dedicated servers may send heartbeats');
    }
    const nowMs = Date.now();
    const servers = await this.loadHealthyServers(nowMs);
    const srv = servers.find((s) => s.serverId === payload?.serverId);
    if (!srv) return null;
    srv.lastHeartbeatAt = nowMs;
    if (payload.currentPlayers !== undefined) srv.currentPlayers = Math.max(0, Number(payload.currentPlayers));
    if (payload.maxPlayers !== undefined) srv.maxPlayers = Math.max(2, Number(payload.maxPlayers));
    if (payload.modeId) srv.modeId = payload.modeId;
    if (payload.mapConfigPath) srv.mapConfigPath = payload.mapConfigPath;
    if (payload.activeRoomId !== undefined) srv.activeRoomId = payload.activeRoomId;
    await this.saveJson(SERVERS_KEY, servers, 3600);
    return srv;
  }

  listServers(): Promise<RegisteredGameServer[]> {
    return this.loadHealthyServers(Date.now());
  }

  async listRegions(): Promise<Array<{ region: string; availableServers: number }>> {
    const servers = await this.loadHealthyServers(Date.now());
    const counts = new Map<string, number>();
    for (const r of DEFAULT_REGIONS) counts.set(r, 0);
    for (const s of servers) {
      counts.set(s.region, (counts.get(s.region) ?? 0) + 1);
    }
    return Array.from(counts.entries()).map(([region, availableServers]) => ({ region, availableServers }));
  }

  private async allocateServerForRoom(
    region: string,
    modeId: string,
    playerCount: number,
    roomId: string,
  ): Promise<{ serverId?: string; host: string; port: number; mapConfigPath: string }> {
    const servers = await this.loadHealthyServers(Date.now());
    const candidates = servers.filter((s) =>
      (s.region === region || s.region === 'global' || region === 'global') &&
      (s.currentPlayers + playerCount <= s.maxPlayers),
    );
    // Prefer unallocated server in exact region & mode, then any healthy matching server
    candidates.sort((a, b) => {
      const score = (s: RegisteredGameServer) =>
        (s.activeRoomId ? 0 : 100) +
        (s.region === region ? 20 : 0) +
        (s.modeId === modeId ? 10 : 0) -
        s.currentPlayers;
      return score(b) - score(a);
    });

    if (candidates.length > 0) {
      const chosen = candidates[0];
      chosen.activeRoomId = roomId;
      await this.saveJson(SERVERS_KEY, servers, 3600);
      return {
        serverId: chosen.serverId,
        host: chosen.host,
        port: chosen.port,
        mapConfigPath: chosen.mapConfigPath || 'maps/training_compound.json',
      };
    }

    const defaultMapForMode = (id: string): string => {
      switch (id) {
        case 'gunfight':
          return 'maps/metro_bunker.json';
        case 'vip_escort':
          return 'maps/skyline_helipad.json';
        case 'payload':
          return 'maps/cargo_depot.json';
        case 'infection':
        case 'wave_survival':
          return 'maps/bio_greenhouse.json';
        case 'extraction':
          return 'maps/arctic_outpost.json';
        default:
          return 'maps/training_compound.json';
      }
    };

    return {
      host: process.env.GAME_SERVER_HOST ?? '127.0.0.1',
      port: Number(process.env.GAME_SERVER_PORT ?? 7777),
      mapConfigPath: defaultMapForMode(modeId),
    };
  }

  async createParty(
    accountId: string,
    displayName = 'Operator',
    mmr = 1000,
    modeId = 'tdm',
    region = 'global',
    queueType: QueueType = 'casual',
  ): Promise<PartyState> {
    if (!accountId) throw new BadRequestException('accountId required');
    const parties = await this.loadJson<Record<string, PartyState>>(PARTIES_KEY, {});
    // Remove member from any previous party
    await this.removeMemberFromAllParties(parties, accountId);

    const code = crypto.randomBytes(3).toString('hex').toUpperCase();
    const party: PartyState = {
      partyId: code,
      leaderAccountId: accountId,
      modeId: modeId || 'tdm',
      queueType: queueType === 'ranked' ? 'ranked' : 'casual',
      region: region || 'global',
      members: [{ accountId, displayName: displayName || accountId, mmr, ready: true }],
      chat: [],
      createdAt: Date.now(),
    };
    parties[code] = party;
    await this.saveJson(PARTIES_KEY, parties, 86400);
    return party;
  }

  private async removeMemberFromAllParties(parties: Record<string, PartyState>, accountId: string): Promise<void> {
    for (const [pid, p] of Object.entries(parties)) {
      const idx = p.members.findIndex((m) => m.accountId === accountId);
      if (idx >= 0) {
        p.members.splice(idx, 1);
        if (p.members.length === 0) {
          delete parties[pid];
        } else if (p.leaderAccountId === accountId) {
          p.leaderAccountId = p.members[0].accountId;
        }
      }
    }
  }

  async joinParty(partyId: string, accountId: string, displayName = 'Operator', mmr = 1000): Promise<PartyState> {
    const code = partyId.trim().toUpperCase();
    const parties = await this.loadJson<Record<string, PartyState>>(PARTIES_KEY, {});
    const target = parties[code];
    if (!target) throw new NotFoundException(`Party '${code}' not found`);
    if (target.members.length >= 5 && !target.members.some((m) => m.accountId === accountId)) {
      throw new BadRequestException('Party is full (max 5 players)');
    }

    await this.removeMemberFromAllParties(parties, accountId);
    // Reload reference in case target wasn't deleted (since user wasn't in it or was re-added)
    if (!parties[code]) {
      parties[code] = target;
    }
    const existing = parties[code].members.find((m) => m.accountId === accountId);
    if (existing) {
      existing.displayName = displayName || existing.displayName;
      existing.mmr = mmr;
      existing.ready = true;
    } else {
      parties[code].members.push({ accountId, displayName: displayName || accountId, mmr, ready: true });
    }
    await this.saveJson(PARTIES_KEY, parties, 86400);
    return parties[code];
  }

  async setPartyReady(partyId: string, accountId: string, ready: boolean): Promise<PartyState> {
    const code = partyId.trim().toUpperCase();
    const parties = await this.loadJson<Record<string, PartyState>>(PARTIES_KEY, {});
    const party = parties[code];
    if (!party) throw new NotFoundException(`Party '${code}' not found`);
    const member = party.members.find((m) => m.accountId === accountId);
    if (!member) throw new ForbiddenException('Not a member of this party');
    member.ready = Boolean(ready);
    await this.saveJson(PARTIES_KEY, parties, 86400);
    return party;
  }

  async updatePartySettings(
    partyId: string,
    accountId: string,
    settings: { modeId?: string; region?: string; queueType?: QueueType; mapConfigPath?: string },
  ): Promise<PartyState> {
    const code = partyId.trim().toUpperCase();
    const parties = await this.loadJson<Record<string, PartyState>>(PARTIES_KEY, {});
    const party = parties[code];
    if (!party) throw new NotFoundException(`Party '${code}' not found`);
    if (party.leaderAccountId !== accountId) {
      throw new ForbiddenException('Only party leader may update lobby settings');
    }
    if (settings.modeId && settings.modeId.trim()) party.modeId = settings.modeId.trim();
    if (settings.region && settings.region.trim()) party.region = settings.region.trim();
    if (settings.mapConfigPath && settings.mapConfigPath.trim()) {
      party.mapConfigPath = settings.mapConfigPath.trim().slice(0, 128);
    }
    if (settings.queueType === 'ranked' || settings.queueType === 'casual') {
      party.queueType = settings.queueType;
    }
    await this.saveJson(PARTIES_KEY, parties, 86400);
    return party;
  }

  async sendPartyChat(
    partyId: string,
    accountId: string,
    displayName: string | undefined,
    text: string,
  ): Promise<PartyState> {
    const code = partyId.trim().toUpperCase();
    const cleanText = typeof text === 'string' ? text.trim().slice(0, 180) : '';
    if (!cleanText) throw new BadRequestException('Chat message cannot be empty');
    const parties = await this.loadJson<Record<string, PartyState>>(PARTIES_KEY, {});
    const party = parties[code];
    if (!party) throw new NotFoundException(`Party '${code}' not found`);
    const member = party.members.find((m) => m.accountId === accountId);
    if (!member) throw new ForbiddenException('Only party members may chat in party lobby');
    party.chat = Array.isArray(party.chat) ? party.chat : [];
    party.chat.push({
      senderId: accountId,
      senderName: (displayName && displayName.trim()) || member.displayName,
      text: cleanText,
      sentAt: Date.now(),
    });
    if (party.chat.length > 24) {
      party.chat = party.chat.slice(-24);
    }
    await this.saveJson(PARTIES_KEY, parties, 86400);
    return party;
  }

  async kickPartyMember(partyId: string, leaderAccountId: string, targetAccountId: string): Promise<PartyState> {
    const code = partyId.trim().toUpperCase();
    const parties = await this.loadJson<Record<string, PartyState>>(PARTIES_KEY, {});
    const party = parties[code];
    if (!party) throw new NotFoundException(`Party '${code}' not found`);
    if (party.leaderAccountId !== leaderAccountId) {
      throw new ForbiddenException('Only party leader may kick members');
    }
    if (!targetAccountId || targetAccountId === leaderAccountId) {
      throw new BadRequestException('Cannot kick party leader');
    }
    const before = party.members.length;
    party.members = party.members.filter((m) => m.accountId !== targetAccountId);
    if (party.members.length === before) {
      throw new NotFoundException('Target member not found in party');
    }
    await this.saveJson(PARTIES_KEY, parties, 86400);
    return party;
  }

  async leaveParty(partyId: string, accountId: string): Promise<{ left: boolean; party: PartyState | null }> {
    const code = partyId.trim().toUpperCase();
    const parties = await this.loadJson<Record<string, PartyState>>(PARTIES_KEY, {});
    const party = parties[code];
    if (!party) return { left: false, party: null };
    const before = party.members.length;
    party.members = party.members.filter((m) => m.accountId !== accountId);
    if (party.members.length === 0) {
      delete parties[code];
      await this.saveJson(PARTIES_KEY, parties, 86400);
      return { left: before > 0, party: null };
    }
    if (party.leaderAccountId === accountId) {
      party.leaderAccountId = party.members[0].accountId;
    }
    await this.saveJson(PARTIES_KEY, parties, 86400);
    return { left: before !== party.members.length, party };
  }

  async getParty(partyId: string): Promise<{ party: PartyState; assignment: GameRoomAssignment | null }> {
    const code = partyId.trim().toUpperCase();
    const parties = await this.loadJson<Record<string, PartyState>>(PARTIES_KEY, {});
    const party = parties[code];
    if (!party) throw new NotFoundException(`Party '${code}' not found`);

    let assignment: GameRoomAssignment | null = null;
    if (party.assignedRoomId) {
      const rooms = await this.loadJson<GameRoomAssignment[]>(ROOMS_KEY, []);
      assignment = rooms.find((r) => r.roomId === party.assignedRoomId) ?? null;
    } else if (party.activeTicketId) {
      const status = await this.getTicketStatus(party.activeTicketId);
      if (status.assignment) {
        assignment = status.assignment;
      } else if (status.status === 'expired' || status.status === 'not_found') {
        party.activeTicketId = undefined;
        await this.saveJson(PARTIES_KEY, parties, 86400);
      }
    }
    return { party, assignment };
  }

  private async runMatchingPass(nowMs = Date.now()): Promise<{
    matchedTickets: Map<string, GameRoomAssignment>;
    expiredTicketIds: Set<string>;
  }> {
    const queue = await this.loadJson<MatchTicket[]>(QUEUE_KEY, []);
    const expiredTicketIds = new Set<string>();
    const activeQueue: MatchTicket[] = [];
    for (const t of queue) {
      if (nowMs >= t.expiresAt) {
        expiredTicketIds.add(t.ticketId);
      } else {
        activeQueue.push(t);
      }
    }

    const matchedTickets = new Map<string, GameRoomAssignment>();
    const consumedTicketIds = new Set<string>();
    const rooms = await this.loadJson<GameRoomAssignment[]>(ROOMS_KEY, []);
    const assignmentsByTicket = await this.loadJson<Record<string, GameRoomAssignment>>(TICKET_ASSIGNMENTS_KEY, {});
    const parties = await this.loadJson<Record<string, PartyState>>(PARTIES_KEY, {});

    for (let i = 0; i < activeQueue.length; ++i) {
      const anchor = activeQueue[i];
      if (consumedTicketIds.has(anchor.ticketId)) continue;

      const selected: MatchTicket[] = [anchor];
      let totalPlayers = anchor.playerIds.length;

      for (let j = i + 1; j < activeQueue.length; ++j) {
        const cand = activeQueue[j];
        if (consumedTicketIds.has(cand.ticketId)) continue;
        if (totalPlayers + cand.playerIds.length > MAX_ROOM_PLAYERS) continue;
        if (this.canTicketsMatch(anchor, cand, nowMs)) {
          selected.push(cand);
          totalPlayers += cand.playerIds.length;
          if (totalPlayers >= MAX_ROOM_PLAYERS) break;
        }
      }

      if (selected.length >= 2) {
        const roomId = crypto.randomUUID();
        const players = selected.flatMap((s) => s.playerIds);
        const alloc = await this.allocateServerForRoom(anchor.region, anchor.modeId, players.length, roomId);
        const room: GameRoomAssignment = {
          roomId,
          modeId: anchor.modeId,
          queueType: anchor.queueType ?? 'casual',
          region: anchor.region,
          mapConfigPath: alloc.mapConfigPath,
          serverId: alloc.serverId,
          serverHost: alloc.host,
          serverPort: alloc.port,
          players,
          teamAssignments: this.draftBalancedTeams(selected),
          createdAt: nowMs,
        };
        rooms.push(room);
        for (const s of selected) {
          consumedTicketIds.add(s.ticketId);
          matchedTickets.set(s.ticketId, room);
          assignmentsByTicket[s.ticketId] = room;
          if (s.partyId && parties[s.partyId]) {
            parties[s.partyId].assignedRoomId = room.roomId;
            parties[s.partyId].activeTicketId = undefined;
          }
        }
      }
    }

    const remainingQueue = activeQueue.filter((t) => !consumedTicketIds.has(t.ticketId));
    if (expiredTicketIds.size > 0) {
      for (const expId of expiredTicketIds) {
        await this.cache.set(`mm:expired:${expId}`, '1', 600);
      }
    }
    if (remainingQueue.length !== queue.length || matchedTickets.size > 0 || expiredTicketIds.size > 0) {
      await this.saveJson(QUEUE_KEY, remainingQueue, 3600);
      await this.saveJson(ROOMS_KEY, rooms, 86400);
      await this.saveJson(TICKET_ASSIGNMENTS_KEY, assignmentsByTicket, 3600);
      await this.saveJson(PARTIES_KEY, parties, 86400);
    }

    return { matchedTickets, expiredTicketIds };
  }

  async enqueue(
    accountId: string,
    modeId: string,
    region: string,
    mmr = 1000,
    partyId?: string,
    queuedAtOverride?: number,
    timeoutMsOverride?: number,
    queueType: QueueType = 'casual',
  ): Promise<{
    ticket: MatchTicket;
    assignment: GameRoomAssignment | null;
  }> {
    const nowMs = Date.now();
    const queuedAt = queuedAtOverride ?? nowMs;
    const timeoutMs = Math.max(1000, timeoutMsOverride ?? DEFAULT_QUEUE_TIMEOUT_MS);

    let playerIds = [accountId];
    let effectiveMmr = mmr;
    const cleanMode = modeId || 'tdm';
    const cleanRegion = region || 'global';
    let cleanQueueType: QueueType = queueType === 'ranked' ? 'ranked' : 'casual';
    const parties = await this.loadJson<Record<string, PartyState>>(PARTIES_KEY, {});
    let cleanPartyId: string | undefined;

    if (partyId && partyId.trim()) {
      const code = partyId.trim().toUpperCase();
      const party = parties[code];
      if (!party) throw new NotFoundException(`Party '${code}' not found`);
      if (!party.members.some((m) => m.accountId === accountId)) {
        throw new ForbiddenException('Only party members may queue this party');
      }
      if (party.leaderAccountId !== accountId && party.members.length > 1) {
        throw new ForbiddenException('Only party leader may start matchmaking');
      }
      const unready = party.members.find((m) => m.ready === false);
      if (unready) {
        throw new BadRequestException(`Party member ${unready.displayName} is not ready`);
      }
      cleanPartyId = code;
      if (party.queueType === 'ranked') {
        cleanQueueType = 'ranked';
      }
      playerIds = party.members.map((m) => m.accountId);
      const sumMmr = party.members.reduce((acc, m) => acc + m.mmr, 0);
      effectiveMmr = Math.round(sumMmr / Math.max(1, party.members.length));
    }

    const queue = await this.loadJson<MatchTicket[]>(QUEUE_KEY, []);
    // Deduplicate prior queued tickets for these players
    const playerSet = new Set(playerIds);
    const filteredQueue = queue.filter((t) => !t.playerIds.some((pid) => playerSet.has(pid)));

    const ticket: MatchTicket = {
      ticketId: crypto.randomUUID(),
      accountId,
      playerIds,
      partyId: cleanPartyId,
      modeId: cleanMode,
      queueType: cleanQueueType,
      region: cleanRegion,
      mmr: effectiveMmr,
      queuedAt,
      expiresAt: queuedAt + timeoutMs,
    };
    filteredQueue.push(ticket);
    await this.saveJson(QUEUE_KEY, filteredQueue, 3600);

    if (cleanPartyId && parties[cleanPartyId]) {
      parties[cleanPartyId].activeTicketId = ticket.ticketId;
      parties[cleanPartyId].assignedRoomId = undefined;
      parties[cleanPartyId].modeId = cleanMode;
      parties[cleanPartyId].queueType = cleanQueueType;
      parties[cleanPartyId].region = cleanRegion;
      await this.saveJson(PARTIES_KEY, parties, 86400);
    }

    const { matchedTickets } = await this.runMatchingPass(nowMs);
    return {
      ticket,
      assignment: matchedTickets.get(ticket.ticketId) ?? null,
    };
  }

  async getTicketStatus(ticketId: string, nowMs = Date.now()): Promise<TicketStatusResult> {
    const { matchedTickets, expiredTicketIds } = await this.runMatchingPass(nowMs);
    if (matchedTickets.has(ticketId)) {
      return { status: 'matched', assignment: matchedTickets.get(ticketId)! };
    }
    if (expiredTicketIds.has(ticketId) || (await this.cache.get(`mm:expired:${ticketId}`)) !== null) {
      return { status: 'expired' };
    }
    const assignments = await this.loadJson<Record<string, GameRoomAssignment>>(TICKET_ASSIGNMENTS_KEY, {});
    if (assignments[ticketId]) {
      return { status: 'matched', assignment: assignments[ticketId] };
    }
    const queue = await this.loadJson<MatchTicket[]>(QUEUE_KEY, []);
    const active = queue.find((t) => t.ticketId === ticketId);
    if (active) {
      return {
        status: 'queued',
        ticket: active,
        searchWindowMmr: this.computeSearchWindowMmr(active, nowMs),
      };
    }
    return { status: 'not_found' };
  }

  async cancel(ticketId: string): Promise<boolean> {
    const queue = await this.loadJson<MatchTicket[]>(QUEUE_KEY, []);
    const idx = queue.findIndex((q) => q.ticketId === ticketId);
    if (idx >= 0) {
      const removed = queue[idx];
      queue.splice(idx, 1);
      await this.saveJson(QUEUE_KEY, queue, 3600);
      if (removed.partyId) {
        const parties = await this.loadJson<Record<string, PartyState>>(PARTIES_KEY, {});
        if (parties[removed.partyId]?.activeTicketId === ticketId) {
          parties[removed.partyId].activeTicketId = undefined;
          await this.saveJson(PARTIES_KEY, parties, 86400);
        }
      }
      return true;
    }
    return false;
  }

  listRooms(): Promise<GameRoomAssignment[]> {
    return this.loadJson<GameRoomAssignment[]>(ROOMS_KEY, []);
  }

  listCatalog() {
    return {
      arenas: [
        { id: 'training_compound', name: 'Training Compound', mapConfigPath: 'maps/training_compound.json' },
        { id: 'urban_courtyard', name: 'Urban Courtyard', mapConfigPath: 'maps/urban_courtyard.json' },
        { id: 'cargo_depot', name: 'Cargo Depot', mapConfigPath: 'maps/cargo_depot.json' },
        { id: 'industrial_foundry', name: 'Industrial Foundry', mapConfigPath: 'maps/industrial_foundry.json' },
        { id: 'desert_outpost', name: 'Desert Outpost', mapConfigPath: 'maps/desert_outpost.json' },
        { id: 'arctic_outpost', name: 'Arctic Research Station', mapConfigPath: 'maps/arctic_outpost.json' },
        { id: 'metro_bunker', name: 'Metro Transit Bunker', mapConfigPath: 'maps/metro_bunker.json' },
        { id: 'skyline_helipad', name: 'Skyline Helipad', mapConfigPath: 'maps/skyline_helipad.json' },
        { id: 'bio_greenhouse', name: 'Botanical Conservatory', mapConfigPath: 'maps/bio_greenhouse.json' },
      ],
      modes: [
        'tdm',
        'ffa',
        'domination',
        'hardpoint',
        'kill_confirmed',
        'koth',
        'ctf',
        'snd',
        'gunfight',
        'payload',
        'vip_escort',
        'demolition',
        'extraction',
        'infection',
        'bounty_hunt',
        'gungame',
        'one_in_chamber',
        'wave_survival',
        'tactical_econ',
      ],
    };
  }

  async voteMap(
    roomId: string,
    accountId: string,
    mapConfigPath: string,
    modeId?: string,
  ): Promise<{
    tally: Record<string, number>;
    leadingMap: string;
    modeTally: Record<string, number>;
    leadingMode: string;
  }> {
    const rooms = await this.loadJson<GameRoomAssignment[]>(ROOMS_KEY, []);
    const room = rooms.find((r) => r.roomId === roomId);

    const voteKey = `mm:votes:${roomId}`;
    const votes = await this.loadJson<Record<string, string>>(voteKey, {});
    votes[accountId] = mapConfigPath;
    await this.saveJson(voteKey, votes, 86400);

    const tally: Record<string, number> = {};
    let leadingMap = room?.mapConfigPath ?? mapConfigPath;
    let bestCount = -1;
    for (const m of Object.values(votes)) {
      tally[m] = (tally[m] ?? 0) + 1;
      if (tally[m] > bestCount) {
        bestCount = tally[m];
        leadingMap = m;
      }
    }

    const modeVoteKey = `mm:mode_votes:${roomId}`;
    const modeVotes = await this.loadJson<Record<string, string>>(modeVoteKey, {});
    if (modeId && modeId.trim()) {
      modeVotes[accountId] = modeId.trim();
      await this.saveJson(modeVoteKey, modeVotes, 86400);
    }
    const modeTally: Record<string, number> = {};
    let leadingMode = room?.modeId ?? modeId ?? 'tdm';
    let bestModeCount = -1;
    for (const md of Object.values(modeVotes)) {
      modeTally[md] = (modeTally[md] ?? 0) + 1;
      if (modeTally[md] > bestModeCount) {
        bestModeCount = modeTally[md];
        leadingMode = md;
      }
    }

    if (room) {
      room.mapConfigPath = leadingMap;
      if (bestModeCount > 0) {
        room.modeId = leadingMode;
      }
      await this.saveJson(ROOMS_KEY, rooms, 86400);
    }
    return { tally, leadingMap, modeTally, leadingMode };
  }

  async publishCustomMap(payload: {
    accountId: string;
    authorName?: string;
    mapId?: string;
    displayName: string;
    baseMapId?: string;
    configJson: Record<string, unknown>;
  }): Promise<Omit<CustomMapRecord, 'configJson'>> {
    if (!payload?.accountId?.trim()) {
      throw new BadRequestException('accountId is required');
    }
    const displayName = (payload.displayName ?? '').trim().slice(0, 64);
    if (!displayName) {
      throw new BadRequestException('displayName is required');
    }
    const cfg = payload.configJson;
    if (!cfg || typeof cfg !== 'object' || Array.isArray(cfg)) {
      throw new BadRequestException('configJson object is required');
    }
    const spawns = Array.isArray((cfg as any).spawnPoints) ? (cfg as any).spawnPoints : [];
    const boundsMin = Array.isArray((cfg as any).boundsMin) ? (cfg as any).boundsMin : [];
    const boundsMax = Array.isArray((cfg as any).boundsMax) ? (cfg as any).boundsMax : [];
    const visualModel = typeof (cfg as any).visualModel === 'string' ? (cfg as any).visualModel.trim() : '';
    if (!visualModel || boundsMin.length !== 3 || boundsMax.length !== 3 || spawns.length < 2) {
      throw new BadRequestException('Custom map must include visualModel, boundsMin/boundsMax[3], and >=2 spawnPoints');
    }
    const serialized = JSON.stringify(cfg);
    if (serialized.length > 256_000) {
      throw new BadRequestException('Custom map configJson exceeds 256KB limit');
    }

    const customProps = Array.isArray((cfg as any).customProps) ? (cfg as any).customProps : [];
    const objectives = Array.isArray((cfg as any).objectives) ? (cfg as any).objectives : [];
    const slug = (payload.mapId || displayName)
      .toLowerCase()
      .replace(/[^a-z0-9_-]+/g, '_')
      .replace(/^_+|_+$/g, '')
      .slice(0, 48);
    const shortHash = crypto.createHash('sha1').update(payload.accountId).digest('hex').slice(0, 6);
    const mapId = `${slug || 'custom_arena'}_${shortHash}`;

    const maps = await this.loadJson<Record<string, CustomMapRecord>>(CUSTOM_MAPS_KEY, {});
    const existing = maps[mapId];
    const record: CustomMapRecord = {
      mapId,
      displayName,
      authorAccountId: payload.accountId.trim(),
      authorName: (payload.authorName ?? payload.accountId).trim().slice(0, 32),
      baseMapId: (payload.baseMapId ?? String((cfg as any).id ?? 'training_compound')).trim().slice(0, 48),
      propCount: customProps.length,
      spawnCount: spawns.length,
      objectiveCount: objectives.length,
      downloads: existing?.downloads ?? 0,
      updatedAt: Date.now(),
      configJson: cfg,
    };
    maps[mapId] = record;
    await this.saveJson(CUSTOM_MAPS_KEY, maps, 7 * 86400);
    const { configJson: _omit, ...summary } = record;
    return summary;
  }

  async listCustomMaps(): Promise<Array<Omit<CustomMapRecord, 'configJson'>>> {
    const maps = await this.loadJson<Record<string, CustomMapRecord>>(CUSTOM_MAPS_KEY, {});
    return Object.values(maps)
      .sort((a, b) => b.updatedAt - a.updatedAt)
      .map(({ configJson: _omit, ...summary }) => summary);
  }

  async getCustomMap(mapId: string): Promise<CustomMapRecord> {
    const key = mapId.trim();
    const maps = await this.loadJson<Record<string, CustomMapRecord>>(CUSTOM_MAPS_KEY, {});
    const rec = maps[key];
    if (!rec) {
      throw new NotFoundException(`Custom map '${key}' not found`);
    }
    rec.downloads += 1;
    await this.saveJson(CUSTOM_MAPS_KEY, maps, 7 * 86400);
    return rec;
  }
}
