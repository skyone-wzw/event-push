// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use crate::error::{AppErrorOptionExt, AppErrorType, AppResult};
use crate::models::{DeviceInfoResponse, RegisterDeviceRequest, UpdateDeviceRequest};
use anyhow::Context;
use chrono::Utc;
use sqlx::sqlite::{SqliteConnectOptions, SqliteJournalMode, SqlitePoolOptions};
use sqlx::{FromRow, SqlitePool};
use std::path::Path;
use std::str::FromStr;
use std::time::Duration;
use uuid::Uuid;

#[derive(Clone, Debug, FromRow)]
pub struct DeviceRecord {
    pub id: String,
    pub name: String,
    pub endpoint: String,
    pub p256dh: String,
    pub auth: String,
    pub identity_public_key: String,
    pub distributor: Option<String>,
    pub enabled: i64,
    pub created_at: i64,
    pub updated_at: i64,
    pub last_push_at: Option<i64>,
    pub last_push_status: Option<String>,
}

#[derive(Clone, Debug, FromRow)]
pub struct PairingCodeRecord {
    pub id: String,
    pub code_hash: String,
    pub expires_at: i64,
    pub max_attempts: i64,
    pub failed_attempts: i64,
    pub used_at: Option<i64>,
    pub used_by_device_id: Option<String>,
    pub created_at: i64,
}

#[derive(Clone, Debug, FromRow)]
pub struct SenderTokenRecord {
    pub id: String,
    pub name: String,
    pub token_hash: String,
    pub allowed_types: Option<String>,
    pub expires_at: Option<i64>,
    pub created_at: i64,
    pub last_used_at: Option<i64>,
}

impl From<DeviceRecord> for DeviceInfoResponse {
    fn from(r: DeviceRecord) -> Self {
        Self {
            device_id: r.id,
            name: r.name,
            endpoint: r.endpoint,
            distributor: r.distributor,
            enabled: r.enabled != 0,
            created_at: r.created_at,
            updated_at: r.updated_at,
            last_push_at: r.last_push_at,
            last_push_status: r.last_push_status,
        }
    }
}

pub async fn init_pool(database_url: &str) -> anyhow::Result<SqlitePool> {
    if let Some(path_part) = database_url.strip_prefix("sqlite://") {
        let file_path = path_part.split('?').next().unwrap_or("");
        if !file_path.is_empty()
            && file_path != ":memory:"
            && let Some(parent) = Path::new(file_path).parent()
            && !parent.as_os_str().is_empty()
        {
            std::fs::create_dir_all(parent).with_context(|| {
                format!("failed to create database directory: {}", parent.display())
            })?;
        }
    }

    let options = SqliteConnectOptions::from_str(database_url)
        .with_context(|| format!("invalid DATABASE_URL: {database_url}"))?
        .create_if_missing(true)
        .journal_mode(SqliteJournalMode::Wal)
        .busy_timeout(Duration::from_secs(5))
        .foreign_keys(true);

    let max_connections = if database_url.contains(":memory:") {
        1
    } else {
        8
    };

    let pool = SqlitePoolOptions::new()
        .max_connections(max_connections)
        .connect_with(options)
        .await
        .context("failed to connect to sqlite database")?;

    sqlx::migrate!("./migrations")
        .run(&pool)
        .await
        .context("failed to run database migrations")?;

    Ok(pool)
}

#[derive(Clone)]
pub struct DeviceRepository {
    pool: SqlitePool,
}

impl DeviceRepository {
    pub fn new(pool: SqlitePool) -> Self {
        Self { pool }
    }

    pub async fn create_pairing_code(
        &self,
        code_hash: &str,
        expires_at: i64,
        max_attempts: i64,
    ) -> AppResult<PairingCodeRecord> {
        let id = Uuid::new_v4().to_string();
        let now = Utc::now().timestamp_millis();

        sqlx::query("DELETE FROM pairing_codes WHERE used_at IS NULL AND expires_at <= ?")
            .bind(now)
            .execute(&self.pool)
            .await?;

        sqlx::query(
            r#"
            INSERT INTO pairing_codes (id, code_hash, expires_at, max_attempts, failed_attempts, created_at)
            VALUES (?, ?, ?, ?, 0, ?)
            "#,
        )
        .bind(&id)
        .bind(code_hash)
        .bind(expires_at)
        .bind(max_attempts)
        .bind(now)
        .execute(&self.pool)
        .await?;

        let record = sqlx::query_as::<_, PairingCodeRecord>(
            r#"
            SELECT id, code_hash, expires_at, max_attempts, failed_attempts, used_at, used_by_device_id, created_at
            FROM pairing_codes
            WHERE id = ?
            "#,
        )
        .bind(&id)
        .fetch_one(&self.pool)
        .await?;

        Ok(record)
    }

    /// Atomically verifies and consumes a pairing code and inserts the new device record.
    /// Returns `Ok(None)` if the code is invalid, expired, exhausted, or already used, and
    /// increments `failed_attempts` on all currently active pairing codes to resist brute force.
    pub async fn consume_pairing_code_and_create_device(
        &self,
        code_hash: &str,
        req: &RegisterDeviceRequest,
    ) -> AppResult<Option<DeviceRecord>> {
        let device_id = Uuid::new_v4().to_string();
        let now = Utc::now().timestamp_millis();

        let mut tx = self.pool.begin().await?;

        let consumed = sqlx::query(
            r#"
            UPDATE pairing_codes
            SET used_at = ?, used_by_device_id = ?
            WHERE code_hash = ?
              AND used_at IS NULL
              AND expires_at > ?
              AND failed_attempts < max_attempts
            "#,
        )
        .bind(now)
        .bind(&device_id)
        .bind(code_hash)
        .bind(now)
        .execute(&mut *tx)
        .await?;

        if consumed.rows_affected() == 0 {
            sqlx::query(
                r#"
                UPDATE pairing_codes
                SET failed_attempts = failed_attempts + 1
                WHERE used_at IS NULL
                  AND expires_at > ?
                  AND failed_attempts < max_attempts
                "#,
            )
            .bind(now)
            .execute(&mut *tx)
            .await?;

            tx.commit().await?;
            return Ok(None);
        }

        sqlx::query(
            r#"
            INSERT INTO devices (id, name, endpoint, p256dh, auth, identity_public_key, distributor, enabled, created_at, updated_at)
            VALUES (?, ?, ?, ?, ?, ?, ?, 1, ?, ?)
            "#,
        )
        .bind(&device_id)
        .bind(&req.name)
        .bind(&req.endpoint)
        .bind(&req.p256dh)
        .bind(&req.auth)
        .bind(&req.identity_public_key)
        .bind(&req.distributor)
        .bind(now)
        .bind(now)
        .execute(&mut *tx)
        .await?;

        let record = sqlx::query_as::<_, DeviceRecord>(
            r#"
            SELECT id, name, endpoint, p256dh, auth, identity_public_key, distributor, enabled, created_at, updated_at, last_push_at, last_push_status
            FROM devices
            WHERE id = ?
            "#,
        )
        .bind(&device_id)
        .fetch_one(&mut *tx)
        .await?;

        tx.commit().await?;
        Ok(Some(record))
    }

    pub async fn get_by_id(&self, id: &str) -> AppResult<DeviceRecord> {
        let record = sqlx::query_as::<_, DeviceRecord>(
            r#"
            SELECT id, name, endpoint, p256dh, auth, identity_public_key, distributor, enabled, created_at, updated_at, last_push_at, last_push_status
            FROM devices
            WHERE id = ?
            "#,
        )
        .bind(id)
        .fetch_optional(&self.pool)
        .await?;

        record.ok_or_app_error(AppErrorType::NotFound, "device not found")
    }

    pub async fn list_enabled(&self) -> AppResult<Vec<DeviceRecord>> {
        let records = sqlx::query_as::<_, DeviceRecord>(
            r#"
            SELECT id, name, endpoint, p256dh, auth, identity_public_key, distributor, enabled, created_at, updated_at, last_push_at, last_push_status
            FROM devices
            WHERE enabled = 1
            ORDER BY created_at ASC
            "#,
        )
        .fetch_all(&self.pool)
        .await?;

        Ok(records)
    }

    pub async fn update(&self, id: &str, patch: &UpdateDeviceRequest) -> AppResult<DeviceRecord> {
        let existing = self.get_by_id(id).await?;
        let now = Utc::now().timestamp_millis();

        let name = patch.name.as_deref().unwrap_or(&existing.name);
        let endpoint = patch.endpoint.as_deref().unwrap_or(&existing.endpoint);
        let p256dh = patch.p256dh.as_deref().unwrap_or(&existing.p256dh);
        let auth = patch.auth.as_deref().unwrap_or(&existing.auth);
        let distributor = match &patch.distributor {
            Some(v) if v.is_empty() => None,
            Some(v) => Some(v.as_str()),
            None => existing.distributor.as_deref(),
        };
        let enabled = patch
            .enabled
            .map(|b| if b { 1i64 } else { 0i64 })
            .unwrap_or(existing.enabled);

        sqlx::query(
            r#"
            UPDATE devices
            SET name = ?, endpoint = ?, p256dh = ?, auth = ?, distributor = ?, enabled = ?, updated_at = ?
            WHERE id = ?
            "#,
        )
        .bind(name)
        .bind(endpoint)
        .bind(p256dh)
        .bind(auth)
        .bind(distributor)
        .bind(enabled)
        .bind(now)
        .bind(id)
        .execute(&self.pool)
        .await?;

        self.get_by_id(id).await
    }

    pub async fn delete(&self, id: &str) -> AppResult<()> {
        let result = sqlx::query("DELETE FROM devices WHERE id = ?")
            .bind(id)
            .execute(&self.pool)
            .await?;

        if result.rows_affected() == 0 {
            return Err(crate::app_error!(AppErrorType::NotFound, "device not found"));
        }
        Ok(())
    }

    pub async fn record_push_result(&self, id: &str, status: &str) {
        let now = Utc::now().timestamp_millis();
        if let Err(err) = sqlx::query(
            "UPDATE devices SET last_push_at = ?, last_push_status = ? WHERE id = ?",
        )
        .bind(now)
        .bind(status)
        .bind(id)
        .execute(&self.pool)
        .await
        {
            tracing::warn!(device_id = id, error = ?err, "failed to record push result");
        }
    }
}

#[derive(Clone)]
pub struct SenderTokenRepository {
    pool: SqlitePool,
}

impl SenderTokenRepository {
    pub fn new(pool: SqlitePool) -> Self {
        Self { pool }
    }

    pub async fn create(
        &self,
        name: &str,
        token_hash: &str,
        allowed_types: Option<&str>,
        expires_at: Option<i64>,
    ) -> AppResult<SenderTokenRecord> {
        let id = Uuid::new_v4().to_string();
        let now = Utc::now().timestamp_millis();

        let insert_res = sqlx::query(
            r#"
            INSERT INTO sender_tokens (id, name, token_hash, allowed_types, expires_at, created_at)
            VALUES (?, ?, ?, ?, ?, ?)
            "#,
        )
        .bind(&id)
        .bind(name)
        .bind(token_hash)
        .bind(allowed_types)
        .bind(expires_at)
        .bind(now)
        .execute(&self.pool)
        .await;

        if let Err(err) = insert_res {
            if let sqlx::Error::Database(ref db_err) = err
                && db_err.is_unique_violation()
            {
                let msg = if db_err.message().contains("sender_tokens.token_hash") {
                    "sender token hash already exists".to_string()
                } else {
                    format!("sender token name '{name}' already exists")
                };
                return Err(crate::app_error!(AppErrorType::Validation, msg));
            }
            return Err(err.into());
        }

        let record = sqlx::query_as::<_, SenderTokenRecord>(
            r#"
            SELECT id, name, token_hash, allowed_types, expires_at, created_at, last_used_at
            FROM sender_tokens
            WHERE id = ?
            "#,
        )
        .bind(&id)
        .fetch_one(&self.pool)
        .await?;

        Ok(record)
    }

    pub async fn find_by_hash(&self, token_hash: &str) -> AppResult<Option<SenderTokenRecord>> {
        let record = sqlx::query_as::<_, SenderTokenRecord>(
            r#"
            SELECT id, name, token_hash, allowed_types, expires_at, created_at, last_used_at
            FROM sender_tokens
            WHERE token_hash = ?
            "#,
        )
        .bind(token_hash)
        .fetch_optional(&self.pool)
        .await?;

        Ok(record)
    }

    pub async fn list(&self) -> AppResult<Vec<SenderTokenRecord>> {
        let records = sqlx::query_as::<_, SenderTokenRecord>(
            r#"
            SELECT id, name, token_hash, allowed_types, expires_at, created_at, last_used_at
            FROM sender_tokens
            ORDER BY created_at ASC
            "#,
        )
        .fetch_all(&self.pool)
        .await?;

        Ok(records)
    }

    pub async fn delete_by_name_or_id(&self, target: &str) -> AppResult<Option<SenderTokenRecord>> {
        let mut tx = self.pool.begin().await?;
        let record = sqlx::query_as::<_, SenderTokenRecord>(
            r#"
            SELECT id, name, token_hash, allowed_types, expires_at, created_at, last_used_at
            FROM sender_tokens
            WHERE name = ? OR id = ?
            LIMIT 1
            "#,
        )
        .bind(target)
        .bind(target)
        .fetch_optional(&mut *tx)
        .await?;

        if let Some(ref found) = record {
            sqlx::query("DELETE FROM sender_tokens WHERE id = ?")
                .bind(&found.id)
                .execute(&mut *tx)
                .await?;
        }

        tx.commit().await?;
        Ok(record)
    }

    pub async fn touch_last_used(&self, id: &str) {
        let now = Utc::now().timestamp_millis();
        if let Err(err) = sqlx::query("UPDATE sender_tokens SET last_used_at = ? WHERE id = ?")
            .bind(now)
            .bind(id)
            .execute(&self.pool)
            .await
        {
            tracing::warn!(token_id = id, error = ?err, "failed to update sender token last_used_at");
        }
    }
}
