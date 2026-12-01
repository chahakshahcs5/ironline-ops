import { Module } from '@nestjs/common';
import { APP_GUARD } from '@nestjs/core';
import { AuthModule } from './authentication/auth.module';
import { ProfilesModule } from './player_profiles/profiles.module';
import { MatchmakingModule } from './matchmaking/matchmaking.module';
import { InventoryModule } from './inventory/inventory.module';
import { StatisticsModule } from './statistics/statistics.module';
import { PersistenceModule } from './persistence/persistence.module';
import { RelayModule } from './relay/relay.module';
import { RateLimitGuard } from './security/rate-limit.guard';

@Module({
  imports: [
    PersistenceModule,
    RelayModule,
    AuthModule,
    ProfilesModule,
    MatchmakingModule,
    InventoryModule,
    StatisticsModule,
  ],
  providers: [
    {
      provide: APP_GUARD,
      useClass: RateLimitGuard,
    },
  ],
})
export class AppModule {}
