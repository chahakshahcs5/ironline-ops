import {
  BadRequestException,
  Body,
  Controller,
  Get,
  Injectable,
  Module,
  NotFoundException,
  Optional,
  Param,
  Post,
  Query,
} from '@nestjs/common';
import { DatabaseService, PersistenceModule, ProfileRecord } from '../persistence/persistence.module';

export type PlayerProfile = ProfileRecord;

@Injectable()
export class ProfilesService {
  private readonly db: DatabaseService;

  constructor(@Optional() db?: DatabaseService) {
    this.db = db ?? new DatabaseService('');
  }

  getOrCreate(accountId: string, displayName = 'Operator'): Promise<PlayerProfile> {
    return this.db.getOrCreateProfile(accountId, displayName);
  }

  applyMatchOutcome(
    accountId: string,
    displayName: string | undefined,
    kills: number,
    won: boolean,
    deaths = 0,
    score = 0,
  ): Promise<PlayerProfile> {
    return this.db.applyMatchOutcomeToProfile(accountId, displayName, kills, deaths, score, won);
  }

  async addFriend(accountId: string, friendIdOrUsername: { friendId?: string; username?: string } | string): Promise<PlayerProfile> {
    let targetId = '';
    if (typeof friendIdOrUsername === 'string') {
      targetId = friendIdOrUsername.trim();
    } else if (friendIdOrUsername.friendId && friendIdOrUsername.friendId.trim()) {
      targetId = friendIdOrUsername.friendId.trim();
    } else if (friendIdOrUsername.username && friendIdOrUsername.username.trim()) {
      const uname = friendIdOrUsername.username.trim();
      const acc = await this.db.findAccountByUsername(uname);
      if (!acc) {
        throw new NotFoundException(`Player '${uname}' not found`);
      }
      targetId = acc.id;
    }
    if (!targetId) {
      throw new BadRequestException('friendId or username is required');
    }
    return this.db.addFriend(accountId, targetId);
  }

  syncContracts(
    accountId: string,
    creditsBonus = 0,
    xpBonus = 0,
    contracts: Array<{ id: string; progress: number; completed: boolean; claimed: boolean }> = [],
  ): Promise<PlayerProfile> {
    return this.db.syncContractsToProfile(accountId, creditsBonus, xpBonus, contracts);
  }

  async getRotatingContractSchedule(accountId: string, nowMs = Date.now()) {
    const dayIndex = Math.max(1, Math.floor(nowMs / 86_400_000));
    const weekIndex = Math.max(1, Math.floor(dayIndex / 7));
    const dailyPool = [
      { id: 'daily_vanguard_elims', title: 'Daily: Vanguard Strikes', targetCount: 8, rewardCredits: 300, rewardXp: 200, cadence: 'daily' },
      { id: 'daily_headhunter', title: 'Daily: Headhunter', targetCount: 3, rewardCredits: 350, rewardXp: 240, cadence: 'daily' },
      { id: 'daily_breach', title: 'Daily: Close Quarters', targetCount: 4, rewardCredits: 320, rewardXp: 210, cadence: 'daily' },
      { id: 'daily_parkour', title: 'Daily: Mobility Specialist', targetCount: 6, rewardCredits: 280, rewardXp: 180, cadence: 'daily' },
      { id: 'daily_ordnance', title: 'Daily: Demolition', targetCount: 3, rewardCredits: 340, rewardXp: 220, cadence: 'daily' },
    ];
    const weeklyPool = [
      { id: 'weekly_veteran_wins', title: 'Weekly: Arena Domination', targetCount: 5, rewardCredits: 900, rewardXp: 700, cadence: 'weekly' },
      { id: 'weekly_sharpshooter', title: 'Weekly: Master Marksman', targetCount: 15, rewardCredits: 850, rewardXp: 650, cadence: 'weekly' },
      { id: 'weekly_slayer', title: 'Weekly: High-Tempo Slayer', targetCount: 40, rewardCredits: 1000, rewardXp: 750, cadence: 'weekly' },
    ];
    const dailyContracts = [0, 1, 2].map((k) => ({ ...dailyPool[(dayIndex + k) % dailyPool.length], cycleId: dayIndex }));
    const weeklyContracts = [0, 1].map((k) => ({ ...weeklyPool[(weekIndex + k) % weeklyPool.length], cycleId: weekIndex }));
    const prof = await this.getOrCreate(accountId);
    return {
      dayIndex,
      weekIndex,
      rankTier: prof.rankTier,
      mmr: prof.mmr,
      dailyContracts,
      weeklyContracts,
    };
  }
}

@Controller('profiles')
export class ProfilesController {
  constructor(private readonly profiles: ProfilesService) {}

  @Get(':accountId')
  getProfile(
    @Param('accountId') accountId: string,
    @Query('displayName') displayName?: string,
  ) {
    return this.profiles.getOrCreate(accountId, displayName);
  }

  @Post(':accountId/friends')
  addFriend(
    @Param('accountId') accountId: string,
    @Body() body: { friendId?: string; username?: string },
  ) {
    return this.profiles.addFriend(accountId, body ?? {});
  }

  @Get(':accountId/contracts/rotation')
  getContractRotation(@Param('accountId') accountId: string) {
    return this.profiles.getRotatingContractSchedule(accountId);
  }

  @Post(':accountId/contracts/sync')
  syncContracts(
    @Param('accountId') accountId: string,
    @Body()
    body: {
      creditsBonus?: number;
      xpBonus?: number;
      contracts?: Array<{ id: string; progress: number; completed: boolean; claimed: boolean }>;
    },
  ) {
    return this.profiles.syncContracts(
      accountId,
      body?.creditsBonus ?? 0,
      body?.xpBonus ?? 0,
      Array.isArray(body?.contracts) ? body.contracts : [],
    );
  }
}

@Module({
  imports: [PersistenceModule],
  controllers: [ProfilesController],
  providers: [ProfilesService],
  exports: [ProfilesService],
})
export class ProfilesModule {}
