import { Controller, Get, Injectable, Module, Optional, Param } from '@nestjs/common';
import { DatabaseService, InventoryRecord, PersistenceModule } from '../persistence/persistence.module';

export type PlayerInventory = InventoryRecord;

@Injectable()
export class InventoryService {
  private readonly db: DatabaseService;

  constructor(@Optional() db?: DatabaseService) {
    this.db = db ?? new DatabaseService(undefined);
  }

  getInventory(accountId: string): Promise<PlayerInventory> {
    return this.db.getInventory(accountId);
  }
}

@Controller('inventory')
export class InventoryController {
  constructor(private readonly inv: InventoryService) {}

  @Get(':accountId')
  get(@Param('accountId') accountId: string) {
    return this.inv.getInventory(accountId);
  }
}

@Module({
  imports: [PersistenceModule],
  controllers: [InventoryController],
  providers: [InventoryService],
  exports: [InventoryService],
})
export class InventoryModule {}
