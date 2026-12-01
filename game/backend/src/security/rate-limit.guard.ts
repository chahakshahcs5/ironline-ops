import { CanActivate, ExecutionContext, HttpException, HttpStatus, Injectable, Optional } from '@nestjs/common';
import { CacheService } from '../persistence/persistence.module';

export interface RateLimitPolicy {
  scope: string;
  limit: number;
  windowMs: number;
}

const DEFAULT_POLICY: RateLimitPolicy = {
  scope: 'api',
  limit: Number(process.env.API_RATE_LIMIT_MAX ?? 120),
  windowMs: Number(process.env.RATE_LIMIT_WINDOW_MS ?? 60_000),
};

const AUTH_POLICY: RateLimitPolicy = {
  scope: 'auth',
  limit: Number(process.env.AUTH_RATE_LIMIT_MAX ?? 20),
  windowMs: Number(process.env.RATE_LIMIT_WINDOW_MS ?? 60_000),
};

@Injectable()
export class RateLimitGuard implements CanActivate {
  private readonly serverSecret = process.env.DEDICATED_SERVER_SECRET ?? 'dev-server-secret';

  constructor(@Optional() private readonly cache?: CacheService) {}

  async canActivate(context: ExecutionContext): Promise<boolean> {
    const http = context.switchToHttp();
    const req = http.getRequest<{
      ip?: string;
      path?: string;
      url?: string;
      headers?: Record<string, string | string[] | undefined>;
      socket?: { remoteAddress?: string };
    }>();
    const res = http.getResponse<{ setHeader?: (name: string, val: string) => void }>();

    if (!req) return true;

    const secretHeader = req.headers?.['x-server-secret'];
    if (typeof secretHeader === 'string' && secretHeader === this.serverSecret) {
      return true;
    }

    const path = req.path ?? req.url ?? '/';
    const isAuthMutation =
      path.startsWith('/auth/login') ||
      path.startsWith('/auth/register') ||
      path.startsWith('/auth/refresh');
    const policy = isAuthMutation ? AUTH_POLICY : DEFAULT_POLICY;

    if (policy.limit <= 0 || !this.cache) {
      return true;
    }

    const rawIp = req.ip || req.socket?.remoteAddress || 'unknown';
    const key = `ratelimit:${policy.scope}:${rawIp}`;
    const { count, ttlMs } = await this.cache.incrWithWindow(key, policy.windowMs);

    const remaining = Math.max(0, policy.limit - count);
    res?.setHeader?.('X-RateLimit-Limit', String(policy.limit));
    res?.setHeader?.('X-RateLimit-Remaining', String(remaining));

    if (count > policy.limit) {
      const retryAfterSec = Math.max(1, Math.ceil(ttlMs / 1000));
      res?.setHeader?.('Retry-After', String(retryAfterSec));
      throw new HttpException(
        `Rate limit exceeded for ${policy.scope}. Retry after ${retryAfterSec}s.`,
        HttpStatus.TOO_MANY_REQUESTS,
      );
    }

    return true;
  }
}
