export const PERSISTENCE_SCHEMA_SQL = `
      CREATE TABLE IF NOT EXISTS accounts (
        id UUID PRIMARY KEY,
        username VARCHAR(64) UNIQUE NOT NULL,
        password_hash TEXT NOT NULL,
        banned BOOLEAN NOT NULL DEFAULT FALSE,
        created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
      );

      ALTER TABLE accounts ADD COLUMN IF NOT EXISTS banned BOOLEAN NOT NULL DEFAULT FALSE;

      CREATE TABLE IF NOT EXISTS player_profiles (
        account_id UUID PRIMARY KEY REFERENCES accounts(id) ON DELETE CASCADE,
        display_name VARCHAR(64) NOT NULL,
        xp BIGINT NOT NULL DEFAULT 0,
        level INT NOT NULL DEFAULT 1,
        mmr INT NOT NULL DEFAULT 1000,
        peak_mmr INT NOT NULL DEFAULT 1000,
        kills INT NOT NULL DEFAULT 0,
        deaths INT NOT NULL DEFAULT 0,
        headshots INT NOT NULL DEFAULT 0,
        damage_dealt BIGINT NOT NULL DEFAULT 0,
        wins INT NOT NULL DEFAULT 0,
        matches_played INT NOT NULL DEFAULT 0,
        ranked_wins INT NOT NULL DEFAULT 0,
        ranked_matches INT NOT NULL DEFAULT 0,
        win_streak INT NOT NULL DEFAULT 0,
        best_win_streak INT NOT NULL DEFAULT 0,
        score BIGINT NOT NULL DEFAULT 0
      );

      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS matches_played INT NOT NULL DEFAULT 0;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS score BIGINT NOT NULL DEFAULT 0;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS credits INT NOT NULL DEFAULT 1500;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS contracts_json JSONB NOT NULL DEFAULT '[]'::jsonb;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS peak_mmr INT NOT NULL DEFAULT 1000;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS headshots INT NOT NULL DEFAULT 0;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS damage_dealt BIGINT NOT NULL DEFAULT 0;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS ranked_wins INT NOT NULL DEFAULT 0;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS ranked_matches INT NOT NULL DEFAULT 0;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS win_streak INT NOT NULL DEFAULT 0;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS best_win_streak INT NOT NULL DEFAULT 0;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS mode_stats_json JSONB NOT NULL DEFAULT '{}'::jsonb;
      ALTER TABLE player_profiles ADD COLUMN IF NOT EXISTS weapon_stats_json JSONB NOT NULL DEFAULT '{}'::jsonb;

      CREATE TABLE IF NOT EXISTS player_friends (
        account_id UUID NOT NULL REFERENCES accounts(id) ON DELETE CASCADE,
        friend_id UUID NOT NULL REFERENCES accounts(id) ON DELETE CASCADE,
        created_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
        PRIMARY KEY (account_id, friend_id)
      );

      CREATE TABLE IF NOT EXISTS player_inventories (
        account_id UUID PRIMARY KEY REFERENCES accounts(id) ON DELETE CASCADE,
        unlocked_weapons JSONB NOT NULL DEFAULT '["ar_m4","smg_mp5","shotgun_m870","sniper_awm","pistol_p226"]'::jsonb,
        equipped_primary VARCHAR(64) NOT NULL DEFAULT 'ar_m4',
        equipped_secondary VARCHAR(64) NOT NULL DEFAULT 'pistol_p226',
        updated_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
      );

      CREATE TABLE IF NOT EXISTS match_history (
        match_id UUID PRIMARY KEY,
        mode_id VARCHAR(32) NOT NULL,
        map_id VARCHAR(64) NOT NULL DEFAULT '',
        participant_count INT NOT NULL DEFAULT 0,
        top_scorer VARCHAR(64),
        started_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
        ended_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
      );

      ALTER TABLE match_history ADD COLUMN IF NOT EXISTS map_id VARCHAR(64) NOT NULL DEFAULT '';
      ALTER TABLE match_history ADD COLUMN IF NOT EXISTS participant_count INT NOT NULL DEFAULT 0;
      ALTER TABLE match_history ADD COLUMN IF NOT EXISTS top_scorer VARCHAR(64);
      ALTER TABLE match_history ADD COLUMN IF NOT EXISTS queue_type VARCHAR(16) NOT NULL DEFAULT 'casual';

      CREATE TABLE IF NOT EXISTS match_participants (
        match_id UUID NOT NULL REFERENCES match_history(match_id) ON DELETE CASCADE,
        participant_key VARCHAR(128) NOT NULL,
        account_id UUID REFERENCES accounts(id) ON DELETE SET NULL,
        display_name VARCHAR(64) NOT NULL,
        kills INT NOT NULL DEFAULT 0,
        deaths INT NOT NULL DEFAULT 0,
        score INT NOT NULL DEFAULT 0,
        won BOOLEAN NOT NULL DEFAULT FALSE,
        PRIMARY KEY (match_id, participant_key)
      );

      CREATE TABLE IF NOT EXISTS match_anticheat_reports (
        report_id UUID PRIMARY KEY,
        match_id VARCHAR(128) NOT NULL,
        mode_id VARCHAR(32) NOT NULL DEFAULT 'tdm',
        map_id VARCHAR(64) NOT NULL DEFAULT '',
        total_events INT NOT NULL DEFAULT 0,
        warning_count INT NOT NULL DEFAULT 0,
        critical_count INT NOT NULL DEFAULT 0,
        review_status VARCHAR(24) NOT NULL DEFAULT 'pending',
        reviewed_by VARCHAR(64),
        review_note TEXT,
        reviewed_at TIMESTAMPTZ,
        suspects_json JSONB NOT NULL DEFAULT '[]'::jsonb,
        events_json JSONB NOT NULL DEFAULT '[]'::jsonb,
        replay_frames_json JSONB NOT NULL DEFAULT '[]'::jsonb,
        created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
      );
`;
