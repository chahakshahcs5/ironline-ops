import {
  Body,
  Controller,
  Delete,
  Get,
  Headers,
  Param,
  Post,
  Query,
} from '@nestjs/common';
import { MatchmakingService } from './matchmaking.service';
import { QueueType } from './matchmaking.types';

@Controller('matchmaking')
export class MatchmakingController {
  constructor(private readonly mm: MatchmakingService) {}

  @Get('ping')
  ping(@Query('region') region = 'global') {
    return { ok: true, region, timestamp: Date.now() };
  }

  @Get('regions')
  regions() {
    return this.mm.listRegions();
  }

  @Get('catalog')
  catalog() {
    return this.mm.listCatalog();
  }

  @Get('mutators')
  weeklyMutators() {
    const playlists = [
      { id: 'standard', name: 'Standard Tactical', flags: [] },
      { id: 'moon_arena', name: 'Lunar Shotguns', flags: ['low_gravity', 'all_shotguns'] },
      { id: 'instagib_heads', name: 'One-Tap Precision', flags: ['one_hit_kill', 'headshots_only', 'infinite_ammo'] },
      { id: 'hyper_blitz', name: 'Hyper Velocity', flags: ['low_gravity', 'hyper_speed', 'infinite_ammo'] },
    ];
    const weekBucket = Math.floor(Date.now() / (7 * 24 * 3600 * 1000));
    const nonStd = playlists.slice(1);
    const featured = process.env.WEEKLY_MUTATOR_PLAYLIST || nonStd[weekBucket % nonStd.length].id;
    return { featuredId: featured, playlists };
  }

  @Post('servers/register')
  registerServer(
    @Headers('x-server-secret') secret: string | undefined,
    @Body()
    body: {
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
  ) {
    return this.mm.registerServer(secret, body);
  }

  @Post('servers/heartbeat')
  heartbeatServer(
    @Headers('x-server-secret') secret: string | undefined,
    @Body()
    body: {
      serverId: string;
      currentPlayers?: number;
      maxPlayers?: number;
      modeId?: string;
      mapConfigPath?: string;
      activeRoomId?: string;
    },
  ) {
    return this.mm.heartbeatServer(secret, body);
  }

  @Get('servers')
  servers() {
    return this.mm.listServers();
  }

  @Post('parties')
  createParty(
    @Body()
    body: {
      accountId: string;
      displayName?: string;
      mmr?: number;
      modeId?: string;
      region?: string;
      queueType?: QueueType;
    },
  ) {
    return this.mm.createParty(
      body.accountId,
      body.displayName,
      body.mmr,
      body.modeId,
      body.region,
      body.queueType,
    );
  }

  @Post('parties/:partyId/join')
  joinParty(
    @Param('partyId') partyId: string,
    @Body() body: { accountId: string; displayName?: string; mmr?: number },
  ) {
    return this.mm.joinParty(partyId, body.accountId, body.displayName, body.mmr);
  }

  @Post('parties/:partyId/ready')
  setPartyReady(
    @Param('partyId') partyId: string,
    @Body() body: { accountId: string; ready: boolean },
  ) {
    return this.mm.setPartyReady(partyId, body.accountId, body.ready);
  }

  @Post('parties/:partyId/settings')
  updatePartySettings(
    @Param('partyId') partyId: string,
    @Body() body: { accountId: string; modeId?: string; region?: string; queueType?: QueueType; mapConfigPath?: string },
  ) {
    return this.mm.updatePartySettings(partyId, body.accountId, body);
  }

  @Post('parties/:partyId/chat')
  sendPartyChat(
    @Param('partyId') partyId: string,
    @Body() body: { accountId: string; displayName?: string; text: string },
  ) {
    return this.mm.sendPartyChat(partyId, body.accountId, body.displayName, body.text);
  }

  @Post('parties/:partyId/kick')
  kickPartyMember(
    @Param('partyId') partyId: string,
    @Body() body: { accountId: string; targetAccountId: string },
  ) {
    return this.mm.kickPartyMember(partyId, body.accountId, body.targetAccountId);
  }

  @Post('parties/:partyId/leave')
  leaveParty(
    @Param('partyId') partyId: string,
    @Body() body: { accountId: string },
  ) {
    return this.mm.leaveParty(partyId, body.accountId);
  }

  @Get('parties/:partyId')
  getParty(@Param('partyId') partyId: string) {
    return this.mm.getParty(partyId);
  }

  @Post('queue')
  enqueue(
    @Body()
    body: {
      accountId: string;
      modeId: string;
      region: string;
      mmr?: number;
      partyId?: string;
      queueType?: QueueType;
    },
  ) {
    return this.mm.enqueue(
      body.accountId,
      body.modeId,
      body.region,
      body.mmr,
      body.partyId,
      undefined,
      undefined,
      body.queueType,
    );
  }

  @Get('queue/:ticketId')
  ticketStatus(@Param('ticketId') ticketId: string) {
    return this.mm.getTicketStatus(ticketId);
  }

  @Delete('queue/:ticketId')
  async cancel(@Param('ticketId') ticketId: string) {
    return { cancelled: await this.mm.cancel(ticketId) };
  }

  @Get('rooms')
  rooms() {
    return this.mm.listRooms();
  }

  @Post('rooms/:roomId/vote')
  voteMap(
    @Param('roomId') roomId: string,
    @Body() body: { accountId: string; mapConfigPath: string; modeId?: string },
  ) {
    return this.mm.voteMap(roomId, body.accountId, body.mapConfigPath, body.modeId);
  }

  @Post('custom-maps')
  publishCustomMap(
    @Body()
    body: {
      accountId: string;
      authorName?: string;
      mapId?: string;
      displayName: string;
      baseMapId?: string;
      configJson: Record<string, unknown>;
    },
  ) {
    return this.mm.publishCustomMap(body);
  }

  @Get('custom-maps')
  listCustomMaps() {
    return this.mm.listCustomMaps();
  }

  @Get('custom-maps/:mapId')
  getCustomMap(@Param('mapId') mapId: string) {
    return this.mm.getCustomMap(mapId);
  }
}
