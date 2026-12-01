import {
  Body,
  ConflictException,
  Controller,
  ForbiddenException,
  Get,
  Headers,
  HttpCode,
  Injectable,
  Module,
  Optional,
  Post,
  UnauthorizedException,
} from '@nestjs/common';
import * as crypto from 'crypto';
import { CacheService, DatabaseService, PersistenceModule } from '../persistence/persistence.module';

export interface AuthSession {
  accountId: string;
  username: string;
  token: string;
  accessToken: string;
  refreshToken: string;
  expiresIn: number;
  issuedAt: number;
}

interface JwtPayload {
  sub: string;
  username: string;
  type: 'access' | 'refresh';
  jti: string;
  iat: number;
  exp: number;
}

function base64UrlEncode(input: Buffer | string): string {
  const buf = typeof input === 'string' ? Buffer.from(input, 'utf8') : input;
  return buf.toString('base64').replace(/=/g, '').replace(/\+/g, '-').replace(/\//g, '_');
}

function base64UrlDecode(input: string): Buffer {
  const padLen = (4 - (input.length % 4)) % 4;
  const normalized = input.replace(/-/g, '+').replace(/_/g, '/') + '='.repeat(padLen);
  return Buffer.from(normalized, 'base64');
}

function scryptAsync(password: string, saltHex: string): Promise<Buffer> {
  return new Promise((resolve, reject) => {
    crypto.scrypt(password, saltHex, 64, { N: 16384, r: 8, p: 1 }, (err, derivedKey) => {
      if (err) reject(err);
      else resolve(derivedKey);
    });
  });
}

@Injectable()
export class AuthService {
  private readonly serverSecret = process.env.DEDICATED_SERVER_SECRET ?? 'dev-server-secret';
  private readonly jwtSecret = process.env.JWT_SECRET ?? 'dev-jwt-secret-change-in-prod';
  private readonly accessTtlSec = Math.max(60, Number(process.env.JWT_ACCESS_TTL_SEC ?? 900));
  private readonly refreshTtlSec = Math.max(300, Number(process.env.JWT_REFRESH_TTL_SEC ?? 604800));
  private readonly db: DatabaseService;
  private readonly cache: CacheService;

  constructor(
    @Optional() db?: DatabaseService,
    @Optional() cache?: CacheService,
  ) {
    this.db = db ?? new DatabaseService(undefined);
    this.cache = cache ?? new CacheService(undefined);
  }

  private async hashPassword(password: string): Promise<string> {
    const salt = crypto.randomBytes(16).toString('hex');
    const derived = await scryptAsync(password, salt);
    return `scrypt$${salt}$${derived.toString('hex')}`;
  }

  private async verifyPassword(password: string, stored: string): Promise<boolean> {
    const parts = stored.split('$');
    if (parts.length !== 3 || parts[0] !== 'scrypt') {
      return false;
    }
    const [, saltHex, hashHex] = parts;
    const expectedBuf = Buffer.from(hashHex, 'hex');
    const actualBuf = await scryptAsync(password, saltHex);
    if (expectedBuf.length !== actualBuf.length) {
      return false;
    }
    return crypto.timingSafeEqual(expectedBuf, actualBuf);
  }

  private signJwt(payload: JwtPayload): string {
    const headerPart = base64UrlEncode(JSON.stringify({ alg: 'HS256', typ: 'JWT' }));
    const payloadPart = base64UrlEncode(JSON.stringify(payload));
    const signingInput = `${headerPart}.${payloadPart}`;
    const sig = crypto.createHmac('sha256', this.jwtSecret).update(signingInput).digest();
    return `${signingInput}.${base64UrlEncode(sig)}`;
  }

  private verifyJwt(token: string, expectedType: 'access' | 'refresh'): JwtPayload | null {
    if (!token || typeof token !== 'string') return null;
    const parts = token.split('.');
    if (parts.length !== 3) return null;

    const [headerPart, payloadPart, sigPart] = parts;
    const signingInput = `${headerPart}.${payloadPart}`;
    const expectedSig = crypto.createHmac('sha256', this.jwtSecret).update(signingInput).digest();
    let actualSig: Buffer;
    try {
      actualSig = base64UrlDecode(sigPart);
    } catch {
      return null;
    }
    if (expectedSig.length !== actualSig.length || !crypto.timingSafeEqual(expectedSig, actualSig)) {
      return null;
    }

    try {
      const header = JSON.parse(base64UrlDecode(headerPart).toString('utf8')) as { alg?: string; typ?: string };
      if (header.alg !== 'HS256') return null;
      const payload = JSON.parse(base64UrlDecode(payloadPart).toString('utf8')) as JwtPayload;
      const nowSec = Math.floor(Date.now() / 1000);
      if (
        !payload ||
        typeof payload.sub !== 'string' ||
        typeof payload.username !== 'string' ||
        typeof payload.jti !== 'string' ||
        payload.type !== expectedType ||
        typeof payload.exp !== 'number' ||
        payload.exp <= nowSec
      ) {
        return null;
      }
      return payload;
    } catch {
      return null;
    }
  }

  private async issueSession(accountId: string, username: string): Promise<AuthSession> {
    const nowMs = Date.now();
    const nowSec = Math.floor(nowMs / 1000);

    const accessPayload: JwtPayload = {
      sub: accountId,
      username,
      type: 'access',
      jti: crypto.randomUUID(),
      iat: nowSec,
      exp: nowSec + this.accessTtlSec,
    };
    const refreshJti = crypto.randomUUID();
    const refreshPayload: JwtPayload = {
      sub: accountId,
      username,
      type: 'refresh',
      jti: refreshJti,
      iat: nowSec,
      exp: nowSec + this.refreshTtlSec,
    };

    const accessToken = this.signJwt(accessPayload);
    const refreshToken = this.signJwt(refreshPayload);

    await this.cache.set(
      `auth:refresh:${refreshJti}`,
      JSON.stringify({ accountId, username }),
      this.refreshTtlSec,
    );

    return {
      accountId,
      username,
      token: accessToken,
      accessToken,
      refreshToken,
      expiresIn: this.accessTtlSec,
      issuedAt: nowMs,
    };
  }

  async register(username: string, password: string): Promise<AuthSession> {
    const cleanName = typeof username === 'string' ? username.trim() : '';
    const cleanPass = typeof password === 'string' ? password : '';
    if (!cleanName || cleanPass.length < 6) {
      throw new UnauthorizedException('Username required and password >= 6 chars');
    }

    const existing = await this.db.findAccountByUsername(cleanName);
    if (existing) {
      const ok = await this.verifyPassword(cleanPass, existing.passwordHash);
      if (!ok) {
        throw new ConflictException('Username is already registered');
      }
      if (existing.banned) {
        throw new ForbiddenException('Account suspended following anti-cheat review');
      }
      return this.issueSession(existing.id, existing.username);
    }

    const accountId = crypto.randomUUID();
    const passwordHash = await this.hashPassword(cleanPass);
    const created = await this.db.createAccount(accountId, cleanName, passwordHash);
    return this.issueSession(created.id, created.username);
  }

  async login(username: string, password: string): Promise<AuthSession> {
    const cleanName = typeof username === 'string' ? username.trim() : '';
    const cleanPass = typeof password === 'string' ? password : '';
    const acc = await this.db.findAccountByUsername(cleanName);
    if (!acc || !(await this.verifyPassword(cleanPass, acc.passwordHash))) {
      throw new UnauthorizedException('Invalid credentials');
    }
    if (acc.banned) {
      throw new ForbiddenException('Account suspended following anti-cheat review');
    }
    return this.issueSession(acc.id, acc.username);
  }

  async refresh(refreshToken: string): Promise<AuthSession> {
    const payload = this.verifyJwt(refreshToken, 'refresh');
    if (!payload) {
      throw new UnauthorizedException('Invalid or expired refresh token');
    }
    const cacheKey = `auth:refresh:${payload.jti}`;
    const stored = await this.cache.get(cacheKey);
    if (!stored) {
      throw new UnauthorizedException('Refresh token has been revoked or already rotated');
    }
    const acc = await this.db.findAccountById(payload.sub);
    if (acc?.banned) {
      throw new ForbiddenException('Account suspended following anti-cheat review');
    }
    // Rotate refresh token: revoke old jti and issue fresh token pair
    await this.cache.del(cacheKey);
    return this.issueSession(payload.sub, payload.username);
  }

  async logout(accessToken: string | undefined, refreshToken: string | undefined): Promise<void> {
    if (accessToken) {
      const payload = this.verifyJwt(accessToken, 'access');
      if (payload) {
        const remaining = Math.max(1, payload.exp - Math.floor(Date.now() / 1000));
        await this.cache.set(`auth:revoked:${payload.jti}`, '1', remaining);
      }
    }
    if (refreshToken) {
      const rPayload = this.verifyJwt(refreshToken, 'refresh');
      if (rPayload) {
        await this.cache.del(`auth:refresh:${rPayload.jti}`);
      }
    }
  }

  async verifyServerSessionToken(token: string): Promise<{ accountId: string; username: string; issuedAt: number } | null> {
    const payload = this.verifyJwt(token, 'access');
    if (!payload) return null;
    const revoked = await this.cache.get(`auth:revoked:${payload.jti}`);
    if (revoked !== null) return null;
    return {
      accountId: payload.sub,
      username: payload.username,
      issuedAt: payload.iat * 1000,
    };
  }

  async verifyForDedicatedServer(serverSecretHeader: string | undefined, token: string | undefined): Promise<{
    valid: boolean;
    accountId?: string;
    username?: string;
  }> {
    if (serverSecretHeader !== this.serverSecret) {
      throw new ForbiddenException('Only authenticated game servers may verify session tokens');
    }
    const session = await this.verifyServerSessionToken(token ?? '');
    if (!session) {
      return { valid: false };
    }
    const acc = await this.db.findAccountById(session.accountId);
    if (acc?.banned) {
      return { valid: false };
    }
    return {
      valid: true,
      accountId: session.accountId,
      username: session.username,
    };
  }
}

@Controller('auth')
export class AuthController {
  constructor(private readonly auth: AuthService) {}

  @Post('register')
  register(@Body() body: { username?: string; password?: string }) {
    return this.auth.register(body?.username ?? '', body?.password ?? '');
  }

  @Post('login')
  @HttpCode(200)
  login(@Body() body: { username?: string; password?: string }) {
    return this.auth.login(body?.username ?? '', body?.password ?? '');
  }

  @Post('refresh')
  @HttpCode(200)
  refresh(@Body() body: { refreshToken?: string }) {
    return this.auth.refresh(body?.refreshToken ?? '');
  }

  @Post('logout')
  @HttpCode(200)
  async logout(
    @Headers('authorization') authHeader: string | undefined,
    @Body() body: { refreshToken?: string },
  ) {
    const prefix = 'Bearer ';
    const accessToken = authHeader && authHeader.startsWith(prefix) ? authHeader.slice(prefix.length).trim() : undefined;
    await this.auth.logout(accessToken, body?.refreshToken);
    return { loggedOut: true };
  }

  @Get('me')
  async me(@Headers('authorization') authHeader: string | undefined) {
    const prefix = 'Bearer ';
    const token = authHeader && authHeader.startsWith(prefix) ? authHeader.slice(prefix.length).trim() : '';
    const session = await this.auth.verifyServerSessionToken(token);
    if (!session) {
      throw new UnauthorizedException('Invalid or expired session token');
    }
    return session;
  }

  @Post('verify')
  @HttpCode(200)
  verify(
    @Headers('x-server-secret') secret: string | undefined,
    @Body() body: { token?: string },
  ) {
    return this.auth.verifyForDedicatedServer(secret, body?.token);
  }
}

@Module({
  imports: [PersistenceModule],
  controllers: [AuthController],
  providers: [AuthService],
  exports: [AuthService],
})
export class AuthModule {}
