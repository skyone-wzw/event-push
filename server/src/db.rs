use crate::error::{AppErrorOptionExt, AppErrorType, AppResult};
use crate::models::{DeviceInfoResponse, RegisterDeviceRequest, UpdateDeviceRequest};
use anyhow::Context;
use chrono::Utc;
use sqlx::sqlite::{SqliteConnectOptions, SqliteJournalMode, SqlitePoolOptions};
use sqlx::{FromRow, SqlitePool};
use std::path::Path;
use std::str::FromStr;
use uuid::Uuid;

#[derive(Clone, Debug, FromRow)]
pub struct DeviceRecord {
    pub id: String,
    pub name: String,
    pub endpoint: String,
    pub p256dh: String,
    pub auth: String,
    pub distributor: Option<String>,
    pub enabled: i64,
    pub created_at: i64,
    pub updated_at: i64,
    pub last_push_at: Option<i64>,
    pub last_push_status: Option<String>,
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

    pub async fn create(&self, req: &RegisterDeviceRequest) -> AppResult<DeviceRecord> {
        let id = Uuid::new_v4().to_string();
        let now = Utc::now().timestamp_millis();

        sqlx::query(
            r#"
            INSERT INTO devices (id, name, endpoint, p256dh, auth, distributor, enabled, created_at, updated_at)
            VALUES (?, ?, ?, ?, ?, ?, 1, ?, ?)
            "#,
        )
        .bind(&id)
        .bind(&req.name)
        .bind(&req.endpoint)
        .bind(&req.p256dh)
        .bind(&req.auth)
        .bind(&req.distributor)
        .bind(now)
        .bind(now)
        .execute(&self.pool)
        .await?;

        self.get_by_id(&id).await
    }

    pub async fn get_by_id(&self, id: &str) -> AppResult<DeviceRecord> {
        let record = sqlx::query_as::<_, DeviceRecord>(
            r#"
            SELECT id, name, endpoint, p256dh, auth, distributor, enabled, created_at, updated_at, last_push_at, last_push_status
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
            SELECT id, name, endpoint, p256dh, auth, distributor, enabled, created_at, updated_at, last_push_at, last_push_status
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
