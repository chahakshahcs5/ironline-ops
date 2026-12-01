import { Injectable, OnModuleDestroy } from '@nestjs/common';
import * as crypto from 'node:crypto';
import * as dgram from 'node:dgram';
import * as http from 'node:http';
import * as net from 'node:net';

const WS_GUID = '258EAFA5-E914-47DA-95CA-C5AB0DC85B11';

export function computeWebSocketAccept(clientKey: string): string {
  return crypto.createHash('sha1').update(`${clientKey.trim()}${WS_GUID}`).digest('base64');
}

export function encodeWebSocketFrame(opcode: number, payload: Buffer, maskPayload = false): Buffer {
  const len = payload.length;
  let headerLen = 2;
  if (len >= 126 && len <= 0xffff) headerLen += 2;
  else if (len > 0xffff) headerLen += 8;
  if (maskPayload) headerLen += 4;

  const out = Buffer.allocUnsafe(headerLen + len);
  out[0] = 0x80 | (opcode & 0x0f);
  const maskBit = maskPayload ? 0x80 : 0x00;
  let offset = 2;
  if (len < 126) {
    out[1] = maskBit | len;
  } else if (len <= 0xffff) {
    out[1] = maskBit | 126;
    out.writeUInt16BE(len, 2);
    offset = 4;
  } else {
    out[1] = maskBit | 127;
    out.writeBigUInt64BE(BigInt(len), 2);
    offset = 10;
  }

  if (maskPayload) {
    const mask = crypto.randomBytes(4);
    mask.copy(out, offset);
    offset += 4;
    for (let i = 0; i < len; i++) {
      out[offset + i] = payload[i] ^ mask[i % 4];
    }
  } else {
    payload.copy(out, offset);
  }
  return out;
}

export interface DecodedWsFrame {
  fin: boolean;
  opcode: number;
  payload: Buffer;
  consumed: number;
}

export function decodeWebSocketFrame(buf: Buffer): DecodedWsFrame | null {
  if (buf.length < 2) return null;
  const b0 = buf[0];
  const b1 = buf[1];
  const fin = (b0 & 0x80) !== 0;
  const opcode = b0 & 0x0f;
  const masked = (b1 & 0x80) !== 0;
  let payloadLen = b1 & 0x7f;
  let offset = 2;

  if (payloadLen === 126) {
    if (buf.length < offset + 2) return null;
    payloadLen = buf.readUInt16BE(offset);
    offset += 2;
  } else if (payloadLen === 127) {
    if (buf.length < offset + 8) return null;
    const bigLen = Number(buf.readBigUInt64BE(offset));
    if (!Number.isFinite(bigLen) || bigLen > 16 * 1024 * 1024) return null;
    payloadLen = bigLen;
    offset += 8;
  }

  let maskKey: Buffer | null = null;
  if (masked) {
    if (buf.length < offset + 4) return null;
    maskKey = buf.subarray(offset, offset + 4);
    offset += 4;
  }

  if (buf.length < offset + payloadLen) return null;
  const payload = Buffer.allocUnsafe(payloadLen);
  for (let i = 0; i < payloadLen; i++) {
    payload[i] = maskKey ? buf[offset + i] ^ maskKey[i % 4] : buf[offset + i];
  }
  return {
    fin,
    opcode,
    payload,
    consumed: offset + payloadLen,
  };
}

@Injectable()
export class WsRelayService implements OnModuleDestroy {
  private readonly activeUdpSockets = new Set<dgram.Socket>();
  private readonly activeClientSockets = new Set<net.Socket>();
  private readonly attachedServers = new WeakSet<http.Server>();

  attachToServer(server: http.Server): void {
    if (!server || this.attachedServers.has(server)) return;
    this.attachedServers.add(server);

    server.on('upgrade', (req, socket: net.Socket, head) => {
      const reqUrl = new URL(req.url ?? '/', 'http://127.0.0.1');
      if (reqUrl.pathname !== '/ws-relay') {
        socket.destroy();
        return;
      }

      const clientKey = req.headers['sec-websocket-key'];
      if (typeof clientKey !== 'string' || !clientKey) {
        socket.write('HTTP/1.1 400 Bad Request\r\n\r\n');
        socket.destroy();
        return;
      }

      const targetHost = (reqUrl.searchParams.get('host') ?? '127.0.0.1').trim() || '127.0.0.1';
      const targetPort = Number(reqUrl.searchParams.get('port') ?? '7777');
      if (!Number.isInteger(targetPort) || targetPort < 1024 || targetPort > 65535) {
        socket.write('HTTP/1.1 400 Invalid Port\r\n\r\n');
        socket.destroy();
        return;
      }

      const accept = computeWebSocketAccept(clientKey);
      socket.write(
        'HTTP/1.1 101 Switching Protocols\r\n' +
          'Upgrade: websocket\r\n' +
          'Connection: Upgrade\r\n' +
          `Sec-WebSocket-Accept: ${accept}\r\n\r\n`,
      );

      const udp = dgram.createSocket('udp4');
      this.activeUdpSockets.add(udp);
      this.activeClientSockets.add(socket);
      let closed = false;
      let rxAccum = head.length > 0 ? Buffer.from(head) : Buffer.alloc(0);

      const cleanup = () => {
        if (closed) return;
        closed = true;
        this.activeUdpSockets.delete(udp);
        this.activeClientSockets.delete(socket);
        try {
          udp.close();
        } catch {
          // ignore
        }
        if (!socket.destroyed) {
          socket.destroy();
        }
      };

      udp.on('message', (msg) => {
        if (!closed && !socket.destroyed) {
          socket.write(encodeWebSocketFrame(0x2, msg, false));
        }
      });
      udp.on('error', cleanup);
      socket.on('error', cleanup);
      socket.on('close', cleanup);

      const drainFrames = () => {
        while (!closed && rxAccum.length >= 2) {
          const frame = decodeWebSocketFrame(rxAccum);
          if (!frame) break;
          rxAccum = rxAccum.subarray(frame.consumed);
          if (frame.opcode === 0x8) {
            if (!socket.destroyed) {
              socket.write(encodeWebSocketFrame(0x8, Buffer.alloc(0), false));
            }
            cleanup();
            return;
          }
          if (frame.opcode === 0x9) {
            if (!socket.destroyed) {
              socket.write(encodeWebSocketFrame(0xA, frame.payload, false));
            }
            continue;
          }
          if ((frame.opcode === 0x2 || frame.opcode === 0x0) && frame.payload.length > 0) {
            udp.send(frame.payload, targetPort, targetHost);
          }
        }
      };

      socket.on('data', (chunk: Buffer) => {
        if (closed) return;
        rxAccum = Buffer.concat([rxAccum, chunk]);
        drainFrames();
      });

      if (rxAccum.length > 0) {
        drainFrames();
      }
    });
  }

  onModuleDestroy(): void {
    for (const sock of this.activeUdpSockets) {
      try {
        sock.close();
      } catch {
        // ignore
      }
    }
    this.activeUdpSockets.clear();
    for (const client of this.activeClientSockets) {
      try {
        if (!client.destroyed) client.destroy();
      } catch {
        // ignore
      }
    }
    this.activeClientSockets.clear();
  }
}
