import * as assert from 'node:assert/strict';
import * as dgram from 'node:dgram';
import * as http from 'node:http';
import * as net from 'node:net';
import { HttpException, HttpStatus } from '@nestjs/common';
import { test } from 'node:test';
import { AuthService } from '../src/authentication/auth.module';
import { InventoryService } from '../src/inventory/inventory.module';
import { MatchmakingService } from '../src/matchmaking/matchmaking.module';
import { CacheService, DatabaseService } from '../src/persistence/persistence.module';
import { ProfilesService } from '../src/player_profiles/profiles.module';
import {
  WsRelayService,
  computeWebSocketAccept,
  decodeWebSocketFrame,
  encodeWebSocketFrame,
} from '../src/relay/ws-relay.service';
import { RateLimitGuard } from '../src/security/rate-limit.guard';
import { StatisticsService } from '../src/statistics/statistics.module';

test('AuthService uses salted scrypt hashes, issues JWT access/refresh tokens, rotates refresh tokens, and revokes on logout', async () => {
  const db = new DatabaseService('');
  const cache = new CacheService('');
  const auth = new AuthService(db, cache);

  const s1 = await auth.register('alpha_op', 'secret123');
  const s2 = await auth.register('bravo_op', 'secret123');
  assert.equal(s1.username, 'alpha_op');
  assert.equal(s1.token.split('.').length, 3);
  assert.equal(s1.refreshToken.split('.').length, 3);
  assert.ok(s1.expiresIn >= 60);

  const acc1 = await db.findAccountByUsername('alpha_op');
  const acc2 = await db.findAccountByUsername('bravo_op');
  assert.ok(acc1?.passwordHash.startsWith('scrypt$'));
  assert.ok(acc2?.passwordHash.startsWith('scrypt$'));
  assert.notEqual(acc1?.passwordHash, acc2?.passwordHash); // unique per-user salts

  const verified = await auth.verifyServerSessionToken(s1.accessToken);
  assert.equal(verified?.accountId, s1.accountId);

  const serverCheck = await auth.verifyForDedicatedServer('dev-server-secret', s1.accessToken);
  assert.equal(serverCheck.valid, true);
  assert.equal(serverCheck.accountId, s1.accountId);
  assert.equal(serverCheck.username, 'alpha_op');

  await assert.rejects(() => auth.verifyForDedicatedServer('bad-secret', s1.accessToken));
  await assert.rejects(() => auth.register('alpha_op', 'wrong_password'));

  // Refresh token rotation
  const rotated = await auth.refresh(s1.refreshToken);
  assert.equal(rotated.accountId, s1.accountId);
  assert.notEqual(rotated.refreshToken, s1.refreshToken);
  await assert.rejects(() => auth.refresh(s1.refreshToken)); // reuse of rotated token fails

  // Logout revokes both access and refresh tokens
  await auth.logout(rotated.accessToken, rotated.refreshToken);
  assert.equal(await auth.verifyServerSessionToken(rotated.accessToken), null);
  await assert.rejects(() => auth.refresh(rotated.refreshToken));
});

test('MatchmakingService persists queues, rooms, and map votes in CacheService', async () => {
  const cache = new CacheService('');
  const mm1 = new MatchmakingService(cache);
  const r1 = await mm1.enqueue('p1', 'tdm', 'ap-south');
  assert.equal(r1.assignment, null);
  const r2 = await mm1.enqueue('p2', 'tdm', 'ap-south');
  assert.ok(r2.assignment !== null);
  assert.equal(r2.assignment?.players.length, 2);

  // New service instance backed by same cache sees persisted rooms and votes
  const mm2 = new MatchmakingService(cache);
  const roomId = r2.assignment!.roomId;
  await mm2.voteMap(roomId, 'p1', 'maps/cargo_depot.json');
  const res = await mm2.voteMap(roomId, 'p2', 'maps/cargo_depot.json');
  assert.equal(res.leadingMap, 'maps/cargo_depot.json');
  assert.equal(res.tally['maps/cargo_depot.json'], 2);
  assert.equal((await mm2.listRooms()).length, 1);
});

test('StatisticsService, ProfilesService, and InventoryService persist through shared DatabaseService', async () => {
  const db = new DatabaseService('');
  const profiles = new ProfilesService(db);
  const stats = new StatisticsService(db);
  const inv = new InventoryService(db);

  await assert.rejects(() =>
    stats.recordAuthoritativeMatch('wrong-secret', {
      matchId: 'm1',
      modeId: 'tdm',
      participants: [{ accountId: 'p1', kills: 10, deaths: 1, score: 1000, won: true }],
    }),
  );

  await stats.recordAuthoritativeMatch('dev-server-secret', {
    matchId: 'm1',
    modeId: 'tdm',
    mapId: 'training_compound',
    participants: [{ accountId: 'p1', displayName: 'AlphaOp', kills: 10, deaths: 1, score: 1000, won: true }],
  });

  const lb = await stats.leaderboard();
  assert.equal(lb.length, 1);
  assert.equal(lb[0].displayName, 'AlphaOp');
  assert.equal(lb[0].kills, 10);
  assert.equal(lb[0].matchesPlayed, 1);
  assert.equal(lb[0].kdRatio, 10);

  const recent = await stats.recentMatches();
  assert.equal(recent.length, 1);
  assert.equal(recent[0].mapId, 'training_compound');
  assert.equal(recent[0].topScorer, 'AlphaOp');
  assert.ok((await profiles.getOrCreate('p1')).xp >= 1350);

  const pInv = await inv.getInventory('p1');
  assert.ok(pInv.unlockedWeapons.includes('ar_m4'));
});

test('RateLimitGuard throttles repeated auth calls and allows server secret bypass', async () => {
  const cache = new CacheService('');
  const guard = new RateLimitGuard(cache);
  const headersOut: Record<string, string> = {};
  const ctxFor = (path: string, secret?: string) =>
    ({
      switchToHttp: () => ({
        getRequest: () => ({
          ip: '10.1.2.3',
          path,
          headers: secret ? { 'x-server-secret': secret } : {},
        }),
        getResponse: () => ({
          setHeader: (k: string, v: string) => {
            headersOut[k] = v;
          },
        }),
      }),
    }) as any;

  for (let i = 0; i < 20; ++i) {
    assert.equal(await guard.canActivate(ctxFor('/auth/login')), true);
  }
  await assert.rejects(
    () => guard.canActivate(ctxFor('/auth/login')),
    (err: unknown) => err instanceof HttpException && err.getStatus() === HttpStatus.TOO_MANY_REQUESTS,
  );
  assert.ok(headersOut['Retry-After']);
  assert.equal(await guard.canActivate(ctxFor('/auth/verify', 'dev-server-secret')), true);
});

test('MatchmakingService expands MMR search windows, expires timed-out tickets, supports parties, and allocates registered servers', async () => {
  const cache = new CacheService('');
  const mm = new MatchmakingService(cache);

  // Register a dedicated server in us-east
  const srv = await mm.registerServer('dev-server-secret', {
    serverId: 'srv-useast-1',
    host: '198.51.100.10',
    port: 7788,
    region: 'us-east',
    modeId: 'tdm',
    mapConfigPath: 'maps/cargo_depot.json',
    currentPlayers: 0,
    maxPlayers: 16,
  });
  assert.equal(srv.port, 7788);

  // MMR gap of 400 does NOT match immediately (base window +/-100)
  const lowMmr = await mm.enqueue('p_low', 'tdm', 'us-east', 1000);
  const highMmr = await mm.enqueue('p_high', 'tdm', 'us-east', 1400);
  assert.equal(lowMmr.assignment, null);
  assert.equal(highMmr.assignment, null);

  // Cancel and re-enqueue lowMmr as if queued 35s ago (window expands to 100 + 3*100 = 400)
  assert.equal(await mm.cancel(lowMmr.ticket.ticketId), true);
  const aged = await mm.enqueue('p_low', 'tdm', 'us-east', 1000, undefined, Date.now() - 35_000);
  assert.ok(aged.assignment !== null);
  assert.equal(aged.assignment?.serverHost, '198.51.100.10');
  assert.equal(aged.assignment?.serverPort, 7788);
  assert.equal(aged.assignment?.serverId, 'srv-useast-1');
  assert.equal(aged.assignment?.mapConfigPath, 'maps/cargo_depot.json');

  // Party queueing keeps all party members in the same assigned room
  const party = await mm.createParty('leader_1', 'Leader', 1050, 'domination', 'eu-west');
  await mm.joinParty(party.partyId, 'mate_2', 'Mate2', 1150);
  const partyQueue = await mm.enqueue('leader_1', 'domination', 'eu-west', 1050, party.partyId);
  assert.equal(partyQueue.assignment, null);
  const soloOpp = await mm.enqueue('solo_3', 'domination', 'eu-west', 1100);
  assert.ok(soloOpp.assignment !== null);
  assert.deepEqual(soloOpp.assignment?.players.sort(), ['leader_1', 'mate_2', 'solo_3']);

  const partyState = await mm.getParty(party.partyId);
  assert.equal(partyState.assignment?.roomId, soloOpp.assignment?.roomId);

  // Queue timeout expiration
  const expiredTicket = await mm.enqueue('timeout_op', 'snd', 'ap-south', 1000, undefined, Date.now() - 10_000, 5_000);
  assert.equal(expiredTicket.assignment, null);
  const status = await mm.getTicketStatus(expiredTicket.ticket.ticketId);
  assert.equal(status.status, 'expired');
});

test('ProfilesService adds friends by username and returns friendDetails', async () => {
  const db = new DatabaseService('');
  const cache = new CacheService('');
  const auth = new AuthService(db, cache);
  const profiles = new ProfilesService(db);

  const a1 = await auth.register('squad_lead', 'secret123');
  const a2 = await auth.register('wingman', 'secret123');

  const updated = await profiles.addFriend(a1.accountId, { username: 'wingman' });
  assert.deepEqual(updated.friends, [a2.accountId]);
  assert.equal(updated.friendDetails?.length, 1);
  assert.equal(updated.friendDetails?.[0].displayName, 'wingman');
});

test('ProfilesService syncContracts and MatchmakingController expose mutator schedules', async () => {
  const { MatchmakingController } = await import('../src/matchmaking/matchmaking.module');
  const db = new DatabaseService('');
  const cache = new CacheService('');
  const profiles = new ProfilesService(db);
  const mm = new MatchmakingService(cache);
  const ctrl = new MatchmakingController(mm);

  const mutators = ctrl.weeklyMutators();
  assert.ok(Array.isArray(mutators.playlists) && mutators.playlists.length >= 4);
  assert.ok(typeof mutators.featuredId === 'string' && mutators.featuredId.length > 0);

  const synced = await profiles.syncContracts('p_contracts', 450, 300, [
    { id: 'contract_elims', progress: 12, completed: true, claimed: true },
  ]);
  assert.equal(synced.credits, 1950);
  assert.equal(synced.xp, 300);
  assert.equal(synced.contracts?.length, 1);
  assert.equal(synced.contracts?.[0].completed, true);

  const day1 = await profiles.getRotatingContractSchedule('p_contracts', 86_400_000 * 10);
  const day2 = await profiles.getRotatingContractSchedule('p_contracts', 86_400_000 * 11);
  assert.equal(day1.dailyContracts.length, 3);
  assert.equal(day1.weeklyContracts.length, 2);
  assert.notDeepEqual(
    day1.dailyContracts.map((c) => c.id),
    day2.dailyContracts.map((c) => c.id),
  );
  const { computeRankTier } = await import('../src/persistence/persistence.module');
  assert.equal(computeRankTier(700), 'Bronze');
  assert.equal(computeRankTier(1000), 'Silver');
  assert.equal(computeRankTier(1200), 'Gold');
  assert.equal(computeRankTier(1500), 'Platinum');
  assert.equal(computeRankTier(1800), 'Diamond');
  assert.equal(computeRankTier(2100), 'Master');
  assert.equal(computeRankTier(2500), 'Apex');
});

test('buildPgPoolConfig handles sslmode=require cleanly for cloud PostgreSQL providers', async () => {
  const { buildPgPoolConfig } = await import('../src/persistence/persistence.module');
  const cloudCfg = buildPgPoolConfig('postgres://u:p@db.example.com:13417/defaultdb?sslmode=require');
  assert.equal(cloudCfg.connectionString, 'postgres://u:p@db.example.com:13417/defaultdb');
  assert.deepEqual(cloudCfg.ssl, { rejectUnauthorized: false });

  const localCfg = buildPgPoolConfig('postgres://fps:fps_dev_password@localhost:5432/fps_game');
  assert.equal(localCfg.connectionString, 'postgres://fps:fps_dev_password@localhost:5432/fps_game');
  assert.equal(localCfg.ssl, undefined);
});

test('Backend concurrent load soak handles 40 player registrations, matchmaking queues, and match reports', async () => {
  const db = new DatabaseService('');
  const cache = new CacheService('');
  const auth = new AuthService(db, cache);
  const mm = new MatchmakingService(cache);
  const stats = new StatisticsService(db);

  const accounts = await Promise.all(
    Array.from({ length: 40 }, (_, i) => auth.register(`soak_op_${i}`, 'soakPass123!')),
  );
  assert.equal(accounts.length, 40);

  let roomsFormed = 0;
  for (let i = 0; i < accounts.length; ++i) {
    const mode = i % 2 === 0 ? 'tdm' : 'domination';
    const res = await mm.enqueue(accounts[i].accountId, mode, 'us-east', 1000 + (i % 3) * 20);
    if (res.assignment) roomsFormed++;
  }
  assert.ok(roomsFormed >= 15);

  await Promise.all(
    Array.from({ length: 10 }, (_, mIdx) =>
      stats.recordAuthoritativeMatch('dev-server-secret', {
        matchId: `soak_match_${mIdx}`,
        modeId: 'tdm',
        mapId: 'training_compound',
        participants: [
          {
            accountId: accounts[mIdx].accountId,
            displayName: `soak_op_${mIdx}`,
            kills: 5 + mIdx,
            deaths: 2,
            score: 500 + mIdx * 100,
            won: mIdx % 2 === 0,
          },
        ],
      }),
    ),
  );

  const lb = await stats.leaderboard();
  assert.ok(lb.length >= 10);
});

test('Ranked ELO calculation, balanced team draft, and persistent mode/weapon career stats work end-to-end', async () => {
  const db = new DatabaseService('');
  const cache = new CacheService('');
  const auth = new AuthService(db, cache);
  const profiles = new ProfilesService(db);
  const stats = new StatisticsService(db);
  const mm = new MatchmakingService(cache);

  const underdog = await auth.register('underdog_ranked', 'pass1234!');
  const favorite = await auth.register('favorite_ranked', 'pass1234!');

  // Seed favorite with higher MMR via wins
  await db.applyMatchOutcomeToProfile(favorite.accountId, 'favorite_ranked', 20, 2, 2400, true, {
    queueType: 'ranked',
    opponentAvgMmr: 1400,
  });
  const favBefore = await profiles.getOrCreate(favorite.accountId);
  assert.ok(favBefore.mmr > 1000);

  // Underdog defeats higher-MMR favorite in Ranked SnD with weaponStats
  await stats.recordAuthoritativeMatch('dev-server-secret', {
    matchId: 'ranked-match-1',
    modeId: 'snd',
    mapId: 'urban_courtyard',
    queueType: 'ranked',
    participants: [
      {
        accountId: underdog.accountId,
        displayName: 'underdog_ranked',
        kills: 9,
        deaths: 2,
        headshots: 4,
        damageDealt: 980,
        score: 1650,
        won: true,
        weaponStats: { ar_m4: { kills: 9, headshots: 4, damage: 980 } },
      },
      {
        accountId: favorite.accountId,
        displayName: 'favorite_ranked',
        kills: 3,
        deaths: 9,
        headshots: 1,
        damageDealt: 390,
        score: 480,
        won: false,
        weaponStats: { sniper_awm: { kills: 3, headshots: 1, damage: 390 } },
      },
    ],
  });

  const uProf = await profiles.getOrCreate(underdog.accountId);
  assert.ok(uProf.mmr > 1020);
  assert.equal(uProf.peakMmr, uProf.mmr);
  assert.equal(uProf.rankedWins, 1);
  assert.equal(uProf.rankedMatches, 1);
  assert.equal(uProf.winStreak, 1);
  assert.equal(uProf.headshots, 4);
  assert.equal(uProf.damageDealt, 980);
  assert.equal(uProf.modeStats?.['snd']?.wins, 1);
  assert.equal(uProf.weaponStats?.['ar_m4']?.kills, 9);

  const mmrLb = await stats.leaderboard(20, 'mmr');
  assert.ok(mmrLb.length >= 2);
  assert.ok(typeof mmrLb[0].rankTier === 'string');

  // Ranked queue drafts balanced Alpha vs Bravo teams
  const q1 = await mm.enqueue('r_p1', 'snd', 'global', 1600, undefined, undefined, undefined, 'ranked');
  assert.equal(q1.assignment, null);
  const q2 = await mm.enqueue('r_p2', 'snd', 'global', 1580, undefined, undefined, undefined, 'ranked');
  assert.ok(q2.assignment !== null);
  assert.equal(q2.assignment?.queueType, 'ranked');
  assert.ok(q2.assignment?.teamAssignments !== undefined);
  assert.notEqual(q2.assignment?.teamAssignments?.['r_p1'], q2.assignment?.teamAssignments?.['r_p2']);
});

test('Party lobby supports ready check enforcement, settings sync, chat, and kick', async () => {
  const cache = new CacheService('');
  const mm = new MatchmakingService(cache);

  const party = await mm.createParty('lead_op', 'LeaderOp', 1200, 'tdm', 'us-east', 'ranked');
  assert.equal(party.queueType, 'ranked');
  await mm.joinParty(party.partyId, 'mate_op', 'MateOp', 1180);

  // Unready mate blocks party queue
  await mm.setPartyReady(party.partyId, 'mate_op', false);
  await assert.rejects(() =>
    mm.enqueue('lead_op', 'tdm', 'us-east', 1200, party.partyId, undefined, undefined, 'ranked'),
  );

  // Ready up + chat + host settings sync + kick
  const readyParty = await mm.setPartyReady(party.partyId, 'mate_op', true);
  assert.equal(readyParty.members.every((m) => m.ready), true);
  const chatParty = await mm.sendPartyChat(party.partyId, 'mate_op', 'MateOp', 'Ready for Ranked!');
  assert.equal(chatParty.chat?.length, 1);
  assert.equal(chatParty.chat?.[0].text, 'Ready for Ranked!');

  const updatedSettings = await mm.updatePartySettings(party.partyId, 'lead_op', { modeId: 'hardpoint', region: 'eu-west' });
  assert.equal(updatedSettings.modeId, 'hardpoint');
  assert.equal(updatedSettings.region, 'eu-west');

  const kicked = await mm.kickPartyMember(party.partyId, 'lead_op', 'mate_op');
  assert.equal(kicked.members.length, 1);
});

test('Anti-cheat replay report pipeline stores telemetry, restricts rogue accounts, and blocks banned logins', async () => {
  const db = new DatabaseService('');
  const cache = new CacheService('');
  const auth = new AuthService(db, cache);
  const stats = new StatisticsService(db);

  const suspect = await auth.register('sus_aimbot', 'pass1234!');
  assert.ok(suspect.accountId);

  // Clients without server secret cannot forge anti-cheat reports
  await assert.rejects(() =>
    stats.submitAntiCheatReport('bad-secret', {
      matchId: 'ac-match-1',
      warningCount: 1,
    }),
  );

  const report = await stats.submitAntiCheatReport('dev-server-secret', {
    matchId: 'ac-match-1',
    modeId: 'snd',
    mapId: 'Training Compound',
    warningCount: 3,
    criticalCount: 2,
    suspects: [
      {
        actorId: 2,
        accountId: suspect.accountId,
        displayName: 'sus_aimbot',
        warningCount: 3,
        criticalCount: 2,
        riskScore: 100,
        categories: ['InvalidInputNan', 'PacketRateLimit'],
      },
    ],
    events: [
      {
        serverTick: 180,
        peerId: 1,
        actorId: 2,
        accountId: suspect.accountId,
        severity: 'critical',
        category: 'InvalidInputNan',
        detail: 'NaN/Inf angles rejected by server authority',
      },
    ],
    replayFrames: [
      {
        tick: 180,
        actors: [{ actorId: 2, teamId: 1, alive: true, pos: [1, 0, -4], yaw: 90, pitch: 0 }],
      },
    ],
  });

  assert.equal(report.reviewStatus, 'flagged');
  assert.equal(report.replayFrames.length, 1);
  assert.equal((await stats.listAntiCheatReports('ac-match-1')).length, 1);

  const reviewed = await stats.reviewAntiCheatReport(report.reportId, 'banned', 'ModLead', 'Confirmed spoofed NaN input');
  assert.equal(reviewed.reviewStatus, 'banned');
  assert.equal(reviewed.reviewedBy, 'ModLead');

  // Banned suspect cannot sign in or verify dedicated-server session token anymore
  await assert.rejects(() => auth.login('sus_aimbot', 'pass1234!'));
  const srvVerify = await auth.verifyForDedicatedServer('dev-server-secret', suspect.accessToken);
  assert.equal(srvVerify.valid, false);
});

test('WsRelayService upgrades WebSocket connections and bridges binary frames bidirectionally to UDP', async () => {
  const udpEcho = dgram.createSocket('udp4');
  await new Promise<void>((resolve) => {
    udpEcho.bind(0, '127.0.0.1', () => resolve());
  });
  udpEcho.on('message', (msg, rinfo) => {
    const tagged = Buffer.concat([Buffer.from([0xaa, 0xbb]), msg]);
    udpEcho.send(tagged, rinfo.port, rinfo.address);
  });
  const udpAddr = udpEcho.address() as net.AddressInfo;

  const relay = new WsRelayService();
  const server = http.createServer();
  relay.attachToServer(server);
  await new Promise<void>((resolve) => {
    server.listen(0, '127.0.0.1', () => resolve());
  });
  const srvAddr = server.address() as net.AddressInfo;

  try {
    const clientKey = 'dGhlIHNhbXBsZSBub25jZQ==';
    const echoedPayload = await new Promise<Buffer>((resolve, reject) => {
      const sock = net.connect(srvAddr.port, '127.0.0.1');
      const timer = setTimeout(() => {
        sock.destroy();
        reject(new Error('Timed out waiting for WS-UDP relay roundtrip'));
      }, 4000);
      let upgraded = false;
      let rxBuf: Buffer<ArrayBufferLike> = Buffer.alloc(0);

      sock.on('error', (err) => {
        clearTimeout(timer);
        reject(err);
      });
      sock.on('connect', () => {
        sock.write(
          `GET /ws-relay?host=127.0.0.1&port=${udpAddr.port} HTTP/1.1\r\n` +
            `Host: 127.0.0.1:${srvAddr.port}\r\n` +
            'Upgrade: websocket\r\n' +
            'Connection: Upgrade\r\n' +
            `Sec-WebSocket-Key: ${clientKey}\r\n` +
            'Sec-WebSocket-Version: 13\r\n\r\n',
        );
      });

      sock.on('data', (chunk) => {
        rxBuf = Buffer.concat([rxBuf, chunk]);
        if (!upgraded) {
          const hdrEnd = rxBuf.indexOf('\r\n\r\n');
          if (hdrEnd < 0) return;
          const headers = rxBuf.subarray(0, hdrEnd).toString('utf8');
          assert.ok(headers.includes('101 Switching Protocols'));
          assert.ok(headers.includes(computeWebSocketAccept(clientKey)));
          upgraded = true;
          rxBuf = rxBuf.subarray(hdrEnd + 4);
          sock.write(encodeWebSocketFrame(0x2, Buffer.from('HELLO_ENET_RELAY'), true));
        }

        if (upgraded && rxBuf.length >= 2) {
          const frame = decodeWebSocketFrame(rxBuf);
          if (frame) {
            clearTimeout(timer);
            sock.destroy();
            resolve(frame.payload);
          }
        }
      });
    });

    assert.equal(echoedPayload.subarray(0, 2).toString('hex'), 'aabb');
    assert.equal(echoedPayload.subarray(2).toString('utf8'), 'HELLO_ENET_RELAY');
  } finally {
    relay.onModuleDestroy();
    server.closeAllConnections?.();
    await new Promise<void>((resolve) => server.close(() => resolve()));
    udpEcho.close();
  }
});

test('MatchmakingService catalog, mode-default arena routing, mode+map voting, and custom map sharing work end-to-end', async () => {
  const cache = new CacheService('');
  const mm = new MatchmakingService(cache);

  const catalog = mm.listCatalog();
  assert.equal(catalog.arenas.length, 9);
  assert.equal(catalog.modes.length, 19);
  assert.ok(catalog.arenas.some((a) => a.id === 'metro_bunker'));
  assert.ok(catalog.arenas.some((a) => a.id === 'skyline_helipad'));
  assert.ok(catalog.arenas.some((a) => a.id === 'bio_greenhouse'));
  assert.ok(catalog.modes.includes('gunfight'));
  assert.ok(catalog.modes.includes('payload'));
  assert.ok(catalog.modes.includes('vip_escort'));

  // Without dedicated servers overriding mapConfigPath, mode routes to its default signature arena
  await mm.enqueue('gf_1', 'gunfight', 'global', 1000);
  const gfMatch = await mm.enqueue('gf_2', 'gunfight', 'global', 1020);
  assert.equal(gfMatch.assignment?.mapConfigPath, 'maps/metro_bunker.json');

  await mm.enqueue('vip_1', 'vip_escort', 'global', 1000);
  const vipMatch = await mm.enqueue('vip_2', 'vip_escort', 'global', 1020);
  assert.equal(vipMatch.assignment?.mapConfigPath, 'maps/skyline_helipad.json');

  // Room map + mode voting
  const roomId = gfMatch.assignment!.roomId;
  await mm.voteMap(roomId, 'gf_1', 'maps/bio_greenhouse.json', 'payload');
  const voteRes = await mm.voteMap(roomId, 'gf_2', 'maps/bio_greenhouse.json', 'payload');
  assert.equal(voteRes.leadingMap, 'maps/bio_greenhouse.json');
  assert.equal(voteRes.leadingMode, 'payload');

  // Community custom map sharing + validation + download tracking
  await assert.rejects(() =>
    mm.publishCustomMap({
      accountId: 'builder_1',
      displayName: 'Broken Map',
      configJson: { visualModel: '', spawnPoints: [] },
    }),
  );

  const published = await mm.publishCustomMap({
    accountId: 'builder_1',
    authorName: 'Architect',
    displayName: 'Skyline Fortress',
    configJson: {
      id: 'skyline_helipad',
      visualModel: 'models/maps/skyline_helipad.glb',
      boundsMin: [-23, 0, -23],
      boundsMax: [23, 5.5, 23],
      spawnPoints: [
        { team: 0, position: [0, 0.2, 18], yawDeg: -90 },
        { team: 1, position: [0, 0.2, -18], yawDeg: 90 },
      ],
      objectives: [{ id: 'zone_a', name: 'Helipad', position: [0, 0.5, 0], radius: 4.0 }],
      customProps: [{ propType: 'chainlink_fence', position: [3, 0, 0] }],
    },
  });
  assert.equal(published.propCount, 1);
  assert.equal(published.spawnCount, 2);

  const listed = await mm.listCustomMaps();
  assert.equal(listed.length, 1);
  assert.equal(listed[0].mapId, published.mapId);

  const downloaded = await mm.getCustomMap(published.mapId);
  assert.equal(downloaded.downloads, 1);
  assert.equal((await mm.getCustomMap(published.mapId)).downloads, 2);
});
