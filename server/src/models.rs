use crate::app_error;
use crate::crypto::{decode_auth, decode_identity_public_key, decode_p256dh};
use crate::error::{AppErrorResultExt, AppErrorType, AppResult};
use crate::pairing::normalize_code;
use chrono::Utc;
use reqwest::Url;
use serde::{Deserialize, Serialize};
use uuid::Uuid;

pub const PROTOCOL_VERSION: u32 = 1;

#[derive(Clone, Copy, Debug, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "snake_case")]
pub enum BackupStatus {
    Success,
    Partial,
    Failed,
}

#[derive(Clone, Copy, Debug, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "snake_case")]
pub enum BackupTaskStatus {
    Success,
    Failed,
    Skipped,
}

#[derive(Clone, Debug, Serialize, Deserialize, PartialEq, Eq)]
pub struct BackupTask {
    pub name: String,
    pub status: BackupTaskStatus,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub duration_secs: Option<u64>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub message: Option<String>,
}

#[derive(Clone, Debug, Serialize, Deserialize, PartialEq, Eq)]
#[serde(tag = "type", content = "payload", rename_all = "snake_case")]
pub enum EventPayload {
    PlainText {
        #[serde(default)]
        title: String,
        body: String,
    },
    BackupReport {
        status: BackupStatus,
        host: String,
        #[serde(skip_serializing_if = "Option::is_none")]
        started_at: Option<i64>,
        #[serde(skip_serializing_if = "Option::is_none")]
        finished_at: Option<i64>,
        #[serde(skip_serializing_if = "Option::is_none")]
        duration_secs: Option<u64>,
        #[serde(skip_serializing_if = "Option::is_none")]
        message: Option<String>,
        #[serde(default)]
        tasks: Vec<BackupTask>,
    },
}

#[derive(Clone, Debug, Serialize, Deserialize, PartialEq, Eq)]
pub struct EventEnvelope {
    pub v: u32,
    pub id: String,
    pub timestamp: i64,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub source: Option<String>,
    #[serde(flatten)]
    pub payload: EventPayload,
}

#[derive(Clone, Debug, Deserialize)]
pub struct IngestEventRequest {
    pub id: Option<String>,
    pub timestamp: Option<i64>,
    pub source: Option<String>,
    #[serde(flatten)]
    pub payload: EventPayload,
}

impl IngestEventRequest {
    pub fn into_envelope(mut self) -> AppResult<EventEnvelope> {
        match &mut self.payload {
            EventPayload::PlainText { body, .. } => {
                if body.trim().is_empty() {
                    return Err(app_error!(
                        AppErrorType::Validation,
                        "plain_text payload.body must not be empty"
                    ));
                }
            }
            EventPayload::BackupReport {
                host,
                started_at,
                finished_at,
                duration_secs,
                message,
                tasks,
                ..
            } => {
                let trimmed_host = host.trim();
                if trimmed_host.is_empty() {
                    return Err(app_error!(
                        AppErrorType::Validation,
                        "backup_report payload.host must not be empty"
                    ));
                }
                *host = trimmed_host.to_string();

                if let Some(s) = *started_at
                    && s < 0
                {
                    return Err(app_error!(
                        AppErrorType::Validation,
                        "backup_report payload.started_at must be non-negative"
                    ));
                }

                if let Some(f) = *finished_at
                    && f < 0
                {
                    return Err(app_error!(
                        AppErrorType::Validation,
                        "backup_report payload.finished_at must be non-negative"
                    ));
                }

                if let (Some(s), Some(f)) = (*started_at, *finished_at) {
                    if f < s {
                        return Err(app_error!(
                            AppErrorType::Validation,
                            "backup_report payload.finished_at must be >= started_at"
                        ));
                    }
                    if duration_secs.is_none() {
                        *duration_secs = Some((f - s) as u64);
                    }
                }

                *message = message
                    .take()
                    .map(|m| m.trim().to_string())
                    .filter(|m| !m.is_empty());

                for task in tasks.iter_mut() {
                    let trimmed_name = task.name.trim();
                    if trimmed_name.is_empty() {
                        return Err(app_error!(
                            AppErrorType::Validation,
                            "backup_report task name must not be empty"
                        ));
                    }
                    task.name = trimmed_name.to_string();
                    task.message = task
                        .message
                        .take()
                        .map(|m| m.trim().to_string())
                        .filter(|m| !m.is_empty());
                }
            }
        }

        let id = self
            .id
            .map(|s| s.trim().to_string())
            .filter(|s| !s.is_empty())
            .unwrap_or_else(|| Uuid::new_v4().to_string());

        let timestamp = self
            .timestamp
            .unwrap_or_else(|| Utc::now().timestamp_millis());

        let source = self
            .source
            .map(|s| s.trim().to_string())
            .filter(|s| !s.is_empty());

        Ok(EventEnvelope {
            v: PROTOCOL_VERSION,
            id,
            timestamp,
            source,
            payload: self.payload,
        })
    }
}

#[derive(Clone, Debug, Serialize)]
pub struct HealthResponse {
    pub status: &'static str,
    pub version: &'static str,
}

#[derive(Clone, Debug, Deserialize)]
pub struct RegisterDeviceRequest {
    pub pairing_code: String,
    pub name: String,
    pub endpoint: String,
    pub p256dh: String,
    pub auth: String,
    pub identity_public_key: String,
    pub distributor: Option<String>,
}

impl RegisterDeviceRequest {
    pub fn validate(&mut self) -> AppResult<()> {
        if normalize_code(&self.pairing_code).is_empty() {
            return Err(app_error!(
                AppErrorType::Validation,
                "pairing_code must not be empty"
            ));
        }
        self.name = self.name.trim().to_string();
        if self.name.is_empty() {
            return Err(app_error!(
                AppErrorType::Validation,
                "device name must not be empty"
            ));
        }
        self.endpoint = validate_endpoint_url(&self.endpoint)?;
        self.p256dh = self.p256dh.trim().to_string();
        decode_p256dh(&self.p256dh)?;
        self.auth = self.auth.trim().to_string();
        decode_auth(&self.auth)?;
        self.identity_public_key = self.identity_public_key.trim().to_string();
        decode_identity_public_key(&self.identity_public_key)?;
        self.distributor = self
            .distributor
            .as_ref()
            .map(|s| s.trim().to_string())
            .filter(|s| !s.is_empty());
        Ok(())
    }
}

#[derive(Clone, Debug, Serialize)]
pub struct RegisterDeviceResponse {
    pub device_id: String,
    pub enabled: bool,
}

#[derive(Clone, Debug, Deserialize)]
pub struct UpdateDeviceRequest {
    pub name: Option<String>,
    pub endpoint: Option<String>,
    pub p256dh: Option<String>,
    pub auth: Option<String>,
    pub distributor: Option<String>,
    pub enabled: Option<bool>,
}

impl UpdateDeviceRequest {
    pub fn validate(&mut self) -> AppResult<()> {
        if let Some(name) = &mut self.name {
            let trimmed = name.trim();
            if trimmed.is_empty() {
                return Err(app_error!(
                    AppErrorType::Validation,
                    "device name must not be empty"
                ));
            }
            *name = trimmed.to_string();
        }
        if let Some(endpoint) = &mut self.endpoint {
            *endpoint = validate_endpoint_url(endpoint)?;
        }
        if self.p256dh.is_some() != self.auth.is_some() {
            return Err(app_error!(
                AppErrorType::Validation,
                "p256dh and auth must be provided together"
            ));
        }
        if let Some(p256dh) = &mut self.p256dh {
            let trimmed = p256dh.trim();
            decode_p256dh(trimmed)?;
            *p256dh = trimmed.to_string();
        }
        if let Some(auth) = &mut self.auth {
            let trimmed = auth.trim();
            decode_auth(trimmed)?;
            *auth = trimmed.to_string();
        }
        if let Some(distributor) = &mut self.distributor {
            *distributor = distributor.trim().to_string();
        }
        Ok(())
    }
}

#[derive(Clone, Debug, Serialize)]
pub struct DeviceInfoResponse {
    pub device_id: String,
    pub name: String,
    pub endpoint: String,
    pub distributor: Option<String>,
    pub enabled: bool,
    pub created_at: i64,
    pub updated_at: i64,
    pub last_push_at: Option<i64>,
    pub last_push_status: Option<String>,
}

#[derive(Clone, Debug, Serialize)]
pub struct DeviceDeliveryResult {
    pub device_id: String,
    pub ok: bool,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub status_code: Option<u16>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub error: Option<String>,
}

#[derive(Clone, Debug, Serialize)]
pub struct BroadcastResponse {
    pub event_id: String,
    pub total_devices: usize,
    pub succeeded: usize,
    pub failed: usize,
    pub results: Vec<DeviceDeliveryResult>,
}

pub fn validate_endpoint_url(raw: &str) -> AppResult<String> {
    let trimmed = raw.trim();
    let parsed = Url::parse(trimmed)
        .with_app_error(AppErrorType::Validation, "invalid endpoint URL")?;
    match parsed.scheme() {
        "http" | "https" => Ok(parsed.to_string()),
        _ => Err(app_error!(
            AppErrorType::Validation,
            "endpoint URL must use http or https"
        )),
    }
}
