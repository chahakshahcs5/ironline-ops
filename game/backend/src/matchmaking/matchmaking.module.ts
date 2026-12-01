import { Module } from '@nestjs/common';
import { PersistenceModule } from '../persistence/persistence.module';
import { MatchmakingController } from './matchmaking.controller';
import { MatchmakingService } from './matchmaking.service';

export * from './matchmaking.types';
export * from './matchmaking.service';
export * from './matchmaking.controller';

@Module({
  imports: [PersistenceModule],
  controllers: [MatchmakingController],
  providers: [MatchmakingService],
  exports: [MatchmakingService],
})
export class MatchmakingModule {}
