import * as fs from 'node:fs';
import { PoolConfig } from 'pg';

export function buildPgPoolConfig(rawUrl: string): PoolConfig {
  const cfg: PoolConfig = {
    connectionString: rawUrl,
    max: 10,
    idleTimeoutMillis: 30000,
    connectionTimeoutMillis: 8000,
  };
  try {
    const parsed = new URL(rawUrl);
    const sslMode = (parsed.searchParams.get('sslmode') ?? '').toLowerCase();
    const sslRootCert = parsed.searchParams.get('sslrootcert') ?? process.env.PGSSLROOTCERT ?? '';
    if (sslRootCert && fs.existsSync(sslRootCert)) {
      cfg.ssl = {
        ca: fs.readFileSync(sslRootCert, 'utf8'),
        rejectUnauthorized: true,
      };
    } else if (sslMode === 'require' || sslMode === 'prefer' || sslMode === 'allow') {
      // Cloud providers (e.g. Aiven) use custom project CAs; strip sslmode so pg-connection-string
      // does not enforce verify-full over TLS while keeping encrypted transport active.
      parsed.searchParams.delete('sslmode');
      cfg.connectionString = parsed.toString();
      cfg.ssl = { rejectUnauthorized: false };
    } else if (sslMode === 'verify-ca' || sslMode === 'verify-full') {
      cfg.ssl = { rejectUnauthorized: true };
    }
  } catch {
    // Preserve caller URL verbatim if non-standard URL syntax is supplied.
  }
  return cfg;
}

export const DATABASE_URL_TOKEN = 'FPS_DATABASE_URL';
export const REDIS_URL_TOKEN = 'FPS_REDIS_URL';
