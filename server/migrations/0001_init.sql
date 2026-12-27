CREATE TABLE IF NOT EXISTS devices (
    id TEXT PRIMARY KEY NOT NULL,
    name TEXT NOT NULL,
    endpoint TEXT NOT NULL,
    aes_key_b64 TEXT NOT NULL,
    distributor TEXT,
    enabled INTEGER NOT NULL DEFAULT 1,
    created_at INTEGER NOT NULL,
    updated_at INTEGER NOT NULL,
    last_push_at INTEGER,
    last_push_status TEXT
);

CREATE INDEX IF NOT EXISTS idx_devices_enabled ON devices(enabled);
