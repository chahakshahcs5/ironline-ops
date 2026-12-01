import { Inject, Injectable, Logger, OnModuleDestroy, OnModuleInit, Optional } from '@nestjs/common';
import Redis from 'ioredis';
import { REDIS_URL_TOKEN } from './pg-config';

@Injectable()
export class CacheService implements OnModuleInit, OnModuleDestroy {
  private readonly logger = new Logger(CacheService.name);
  private redis: Redis | null = null;
  private initialized = false;
  private readonly memStore = new Map<string, { value: string; expiresAt: number | null }>();

  private readonly redisUrl: string | undefined;

  constructor(@Optional() @Inject(REDIS_URL_TOKEN) redisUrl?: string) {
    this.redisUrl = redisUrl !== undefined ? redisUrl : process.env.REDIS_URL;
  }

  get isRedisEnabled(): boolean {
    return this.redis !== null;
  }

  async onModuleInit(): Promise<void> {
    await this.ensureInitialized();
  }

  async onModuleDestroy(): Promise<void> {
    if (this.redis) {
      await this.redis.quit();
      this.redis = null;
    }
  }

  async ensureInitialized(): Promise<void> {
    if (this.initialized) return;
    const url = this.redisUrl?.trim();
    if (!url) {
      this.initialized = true;
      this.logger.warn('REDIS_URL unset — running CacheService with in-memory TTL fallback.');
      return;
    }

    this.redis = new Redis(url, {
      maxRetriesPerRequest: 3,
      connectTimeout: 5000,
    });
    this.redis.on('error', (err) => {
      this.logger.error(`Valkey/Redis error: ${err?.message ?? err}`);
    });
    await this.redis.ping();
    this.initialized = true;
    this.logger.log('Connected to Valkey/Redis cache.');
  }

  private pruneMemIfExpired(key: string): { value: string; expiresAt: number | null } | null {
    const entry = this.memStore.get(key);
    if (!entry) return null;
    if (entry.expiresAt !== null && Date.now() >= entry.expiresAt) {
      this.memStore.delete(key);
      return null;
    }
    return entry;
  }

  async get(key: string): Promise<string | null> {
    await this.ensureInitialized();
    if (!this.redis) {
      return this.pruneMemIfExpired(key)?.value ?? null;
    }
    return this.redis.get(key);
  }

  async set(key: string, value: string, ttlSeconds?: number): Promise<void> {
    await this.ensureInitialized();
    if (!this.redis) {
      const expiresAt = ttlSeconds && ttlSeconds > 0 ? Date.now() + ttlSeconds * 1000 : null;
      this.memStore.set(key, { value, expiresAt });
      return;
    }
    if (ttlSeconds && ttlSeconds > 0) {
      await this.redis.set(key, value, 'EX', Math.ceil(ttlSeconds));
    } else {
      await this.redis.set(key, value);
    }
  }

  async del(key: string): Promise<number> {
    await this.ensureInitialized();
    if (!this.redis) {
      return this.memStore.delete(key) ? 1 : 0;
    }
    return this.redis.del(key);
  }

  async incrWithWindow(key: string, windowMs: number): Promise<{ count: number; ttlMs: number }> {
    await this.ensureInitialized();
    if (!this.redis) {
      const now = Date.now();
      const existing = this.pruneMemIfExpired(key);
      if (!existing) {
        this.memStore.set(key, { value: '1', expiresAt: now + windowMs });
        return { count: 1, ttlMs: windowMs };
      }
      const next = Number(existing.value) + 1;
      existing.value = String(next);
      return {
        count: next,
        ttlMs: existing.expiresAt !== null ? Math.max(1, existing.expiresAt - now) : windowMs,
      };
    }

    const count = await this.redis.incr(key);
    if (count === 1) {
      await this.redis.pexpire(key, windowMs);
      return { count, ttlMs: windowMs };
    }
    const ttl = await this.redis.pttl(key);
    if (ttl < 0) {
      await this.redis.pexpire(key, windowMs);
      return { count, ttlMs: windowMs };
    }
    return { count, ttlMs: ttl };
  }
}
