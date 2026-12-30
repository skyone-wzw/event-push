use crate::app_error;
use crate::crypto::{decode_auth, decode_identity_public_key, decode_p256dh};
use crate::error::{AppErrorResultExt, AppErrorType, AppResult};
use crate::pairing::normalize_code;
use chrono::Utc;
use reqwest::Url;
use serde::{Deserialize, Serialize};
use uuid::Uuid;

#[derive(Clone, Debug, Serialize, Deserialize, PartialEq, Eq)]
pub struct EventEnvelope {
    pub id: String,
    pub timestamp: i64,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub source: Option<String>,
    #[serde(rename = "type")]
    pub kind: u32,
    pub payload: serde_json::Map<String, serde_json::Value>,
}

#[derive(Clone, Debug, Deserialize)]
pub struct IngestEventRequest {
    pub source: Option<String>,
    #[serde(rename = "type")]
    pub kind: u32,
    pub payload: serde_json::Map<String, serde_json::Value>,
}

impl IngestEventRequest {
    pub fn into_envelope(self) -> AppResult<EventEnvelope> {
        if self.kind == 0 {
            return Err(app_error!(
                AppErrorType::Validation,
                "event type must be a positive integer"
            ));
        }

        let source = self
            .source
            .map(|s| s.trim().to_string())
            .filter(|s| !s.is_empty());

        Ok(EventEnvelope {
            id: Uuid::now_v7().to_string(),
            timestamp: Utc::now().timestamp_millis(),
            source,
            kind: self.kind,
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
