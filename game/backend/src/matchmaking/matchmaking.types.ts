export type QueueType = 'casual' | 'ranked';

export interface MatchTicket {
  ticketId: string;
  accountId: string;
  playerIds: string[];
  partyId?: string;
  modeId: string;
  queueType?: QueueType;
  region: string;
  mmr: number;
  queuedAt: number;
  expiresAt: number;
}

export interface PartyMember {
  accountId: string;
  displayName: string;
  mmr: number;
  ready: boolean;
}

export interface PartyChatMessage {
  senderId: string;
  senderName: string;
  text: string;
  sentAt: number;
}

export interface PartyState {
  partyId: string;
  leaderAccountId: string;
  modeId: string;
  queueType?: QueueType;
  region: string;
  mapConfigPath?: string;
  members: PartyMember[];
  chat?: PartyChatMessage[];
  activeTicketId?: string;
  assignedRoomId?: string;
  createdAt: number;
}

export interface CustomMapRecord {
  mapId: string;
  displayName: string;
  authorAccountId: string;
  authorName: string;
  baseMapId: string;
  propCount: number;
  spawnCount: number;
  objectiveCount: number;
  downloads: number;
  updatedAt: number;
  configJson: Record<string, unknown>;
}

export interface RegisteredGameServer {
  serverId: string;
  host: string;
  port: number;
  region: string;
  modeId: string;
  mapConfigPath: string;
  currentPlayers: number;
  maxPlayers: number;
  activeRoomId?: string;
  lastHeartbeatAt: number;
}

export interface GameRoomAssignment {
  roomId: string;
  modeId: string;
  queueType?: QueueType;
  region: string;
  mapConfigPath: string;
  serverId?: string;
  serverHost: string;
  serverPort: number;
  players: string[];
  teamAssignments?: Record<string, 0 | 1>;
  createdAt: number;
}

export interface TicketStatusResult {
  status: 'queued' | 'matched' | 'expired' | 'not_found';
  ticket?: MatchTicket;
  searchWindowMmr?: number;
  assignment?: GameRoomAssignment | null;
}

export const QUEUE_KEY = 'mm:queue:v1';
export const ROOMS_KEY = 'mm:rooms:v1';
export const SERVERS_KEY = 'mm:servers:v1';
export const PARTIES_KEY = 'mm:parties:v1';
export const CUSTOM_MAPS_KEY = 'mm:custom_maps:v1';
export const TICKET_ASSIGNMENTS_KEY = 'mm:ticket_assignments:v1';

export const DEFAULT_REGIONS = ['global', 'us-east', 'eu-west', 'ap-south'];
export const SERVER_HEARTBEAT_TTL_MS = 30_000;
export const DEFAULT_QUEUE_TIMEOUT_MS = Number(process.env.MM_QUEUE_TIMEOUT_MS ?? 120_000);
export const BASE_MMR_WINDOW = 100;
export const BASE_RANKED_MMR_WINDOW = 75;
export const MMR_EXPAND_STEP = 100;
export const MMR_EXPAND_INTERVAL_MS = 10_000;
export const MAX_MMR_WINDOW = 1000;
export const MAX_RANKED_MMR_WINDOW = 450;
export const MAX_ROOM_PLAYERS = 10;

