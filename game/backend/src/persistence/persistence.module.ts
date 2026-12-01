import { Module } from '@nestjs/common';
import { CacheService } from './cache.service';
import { DatabaseService } from './database.service';

export * from './pg-config';
export * from './persistence.types';
export * from './database.service';
export * from './cache.service';

@Module({
  providers: [DatabaseService, CacheService],
  exports: [DatabaseService, CacheService],
})
export class PersistenceModule {}
