import { Global, Module } from '@nestjs/common';
import { WsRelayService } from './ws-relay.service';

@Global()
@Module({
  providers: [WsRelayService],
  exports: [WsRelayService],
})
export class RelayModule {}
