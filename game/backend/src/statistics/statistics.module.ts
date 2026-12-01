import {
  BadRequestException,
  Body,
  Controller,
  ForbiddenException,
  Get,
  Headers,
  Injectable,
  Module,
  NotFoundException,
  Optional,
  Param,
  Post,
  Query,
} from '@nestjs/common';
import { AuthModule, AuthService } from '../authentication/auth.module';
import {
  AntiCheatAuditEvent,
  AntiCheatReplayFrame,
  AntiCheatReportRecord,
  AntiCheatReviewStatus,
  AntiCheatSuspect,
  DatabaseService,
  LeaderboardRow,
  MatchHistoryRow,
  MatchParticipantInput,
  PersistenceModule,
  WeaponCareerStats,
} from '../persistence/persistence.module';

export interface MatchResultReport {
  matchId: string;
  modeId: string;
  mapId?: string;
  queueType?: 'casual' | 'ranked';
  participants: Array<{
    accountId: string;
    displayName?: string;
    kills: number;
    deaths: number;
    score: number;
    won: boolean;
    headshots?: number;
    damageDealt?: number;
    weaponStats?: Record<string, WeaponCareerStats>;
  }>;
}

export interface AntiCheatReportSubmission {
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
}

export type LeaderboardEntry = LeaderboardRow;
export type RecordedMatchSummary = MatchHistoryRow;

@Injectable()
export class StatisticsService {
  private readonly serverSecret = process.env.DEDICATED_SERVER_SECRET ?? 'dev-server-secret';
  private readonly db: DatabaseService;

  constructor(@Optional() db?: DatabaseService) {
    this.db = db ?? new DatabaseService(undefined);
  }

  async recordAuthoritativeMatch(serverSecretHeader: string | undefined, report: MatchResultReport): Promise<void> {
    // Competitive match results are accepted ONLY from authenticated dedicated servers, never clients.
    if (serverSecretHeader !== this.serverSecret) {
      throw new ForbiddenException('Only authenticated game servers may submit match results');
    }
    if (!report || !report.matchId || !Array.isArray(report.participants)) {
      throw new BadRequestException('Invalid match result report payload');
    }

    let topParticipant: { name: string; score: number } | null = null;
    const normalized: MatchParticipantInput[] = [];

    for (const p of report.participants) {
      if (!p.accountId) continue;
      const displayName = (p.displayName && p.displayName.trim().length > 0) ? p.displayName.trim() : p.accountId;
      const score = Math.max(0, Number(p.score) || 0);
      const kills = Math.max(0, Number(p.kills) || 0);
      const deaths = Math.max(0, Number(p.deaths) || 0);
      const won = Boolean(p.won);
      const headshots = Math.max(0, Number(p.headshots) || 0);
      const damageDealt = Math.max(0, Number(p.damageDealt) || 0);

      if (!topParticipant || score > topParticipant.score) {
        topParticipant = { name: displayName, score };
      }

      normalized.push({
        accountId: p.accountId,
        displayName,
        kills,
        deaths,
        score,
        won,
        headshots,
        damageDealt,
        weaponStats: p.weaponStats,
      });
    }

    await this.db.recordMatchResult(
      report.matchId,
      report.modeId || 'tdm',
      report.mapId,
      normalized,
      topParticipant?.name,
      report.queueType === 'ranked' ? 'ranked' : 'casual',
    );
  }

  leaderboard(limit = 20, sortBy: 'score' | 'mmr' = 'score'): Promise<LeaderboardEntry[]> {
    return this.db.getLeaderboard(limit, sortBy);
  }

  recentMatches(limit = 15): Promise<RecordedMatchSummary[]> {
    return this.db.getRecentMatches(limit);
  }

  async submitAntiCheatReport(
    serverSecretHeader: string | undefined,
    payload: AntiCheatReportSubmission,
  ): Promise<AntiCheatReportRecord> {
    if (serverSecretHeader !== this.serverSecret) {
      throw new ForbiddenException('Only authenticated game servers may submit anti-cheat reports');
    }
    if (!payload || !payload.matchId) {
      throw new BadRequestException('matchId is required');
    }
    return this.db.recordAntiCheatReport(payload);
  }

  listAntiCheatReports(matchId?: string, limit = 25): Promise<AntiCheatReportRecord[]> {
    return this.db.listAntiCheatReports(matchId, limit);
  }

  async reviewAntiCheatReport(
    reportId: string,
    decision: AntiCheatReviewStatus,
    reviewedBy: string,
    reviewNote?: string,
  ): Promise<AntiCheatReportRecord> {
    if (!['pending', 'cleared', 'flagged', 'banned'].includes(decision)) {
      throw new BadRequestException('Invalid review decision');
    }
    const updated = await this.db.reviewAntiCheatReport(reportId, decision, reviewedBy, reviewNote);
    if (!updated) {
      throw new NotFoundException(`Anti-cheat report '${reportId}' not found`);
    }
    return updated;
  }
}

@Controller('statistics')
export class StatisticsController {
  private readonly serverSecret = process.env.DEDICATED_SERVER_SECRET ?? 'dev-server-secret';

  constructor(
    private readonly svc: StatisticsService,
    @Optional() private readonly auth?: AuthService,
  ) {}

  @Post('match-results')
  async submitResult(
    @Headers('x-server-secret') secret: string | undefined,
    @Body() report: MatchResultReport,
  ) {
    await this.svc.recordAuthoritativeMatch(secret, report);
    return { recorded: true };
  }

  @Get('leaderboard')
  leaderboard(@Query('sort') sort?: string) {
    return this.svc.leaderboard(20, sort === 'mmr' ? 'mmr' : 'score');
  }

  @Get('matches')
  recentMatches() {
    return this.svc.recentMatches();
  }

  @Post('anticheat-reports')
  submitAntiCheat(
    @Headers('x-server-secret') secret: string | undefined,
    @Body() report: AntiCheatReportSubmission,
  ) {
    return this.svc.submitAntiCheatReport(secret, report);
  }

  @Get('anticheat-reports')
  listAntiCheat(@Query('matchId') matchId?: string) {
    return this.svc.listAntiCheatReports(matchId);
  }

  @Post('anticheat-reports/:reportId/review')
  async reviewAntiCheat(
    @Param('reportId') reportId: string,
    @Headers('x-server-secret') secret: string | undefined,
    @Headers('authorization') authHeader: string | undefined,
    @Body() body: { decision: AntiCheatReviewStatus; reviewedBy?: string; note?: string },
  ) {
    let reviewer = body?.reviewedBy?.trim() || '';
    const hasServerSecret = secret === this.serverSecret;
    if (!hasServerSecret) {
      const token = authHeader && authHeader.startsWith('Bearer ') ? authHeader.slice(7).trim() : '';
      const session = this.auth && token ? await this.auth.verifyServerSessionToken(token) : null;
      if (!session) {
        throw new ForbiddenException('Moderator session or server secret required');
      }
      reviewer = session.username;
    }
    return this.svc.reviewAntiCheatReport(
      reportId,
      body?.decision ?? 'flagged',
      reviewer || 'ServerAdmin',
      body?.note,
    );
  }
}

@Module({
  imports: [PersistenceModule, AuthModule],
  controllers: [StatisticsController],
  providers: [StatisticsService],
  exports: [StatisticsService],
})
export class StatisticsModule {}
