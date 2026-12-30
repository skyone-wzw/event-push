// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use crate::app_error;
use crate::auth::IngestAuth;
use crate::config::Config;
use crate::crypto::decode_identity_public_key;
use crate::db::{DeviceRecord, DeviceRepository, SenderTokenRepository};
use crate::error::{AppErrorResultExt, AppErrorType, AppResult};
use crate::http_sig::{
    NonceCache, PAIRING_KEY_ID, extract_signature_headers, verify_http_signature,
    verify_parsed_signature,
};
use crate::models::{
    BroadcastResponse, DeviceInfoResponse, HealthResponse, IngestEventRequest,
    RegisterDeviceRequest, RegisterDeviceResponse, UpdateDeviceRequest,
};
use crate::pairing::{PairingRateLimiter, normalize_and_hash_code};
use crate::pusher::Pusher;
use axum::body::to_bytes;
use axum::extract::{DefaultBodyLimit, Path, Request, State};
use axum::routing::{get, post};
use axum::{Json, Router};
use axum_client_ip::{ClientIp, ClientIpSource};
use chrono::Utc;
use http::StatusCode;
use http::request::Parts;
use std::sync::Arc;
use tower_http::trace::TraceLayer;

const MAX_CLIENT_BODY_BYTES: usize = 64 * 1024;
const MAX_INGEST_BODY_BYTES: usize = 256 * 1024;

#[derive(Clone)]
pub struct AppState {
    pub config: Arc<Config>,
    pub repo: DeviceRepository,
    pub sender_tokens: SenderTokenRepository,
    pub pusher: Arc<Pusher>,
    pub rate_limiter: Arc<PairingRateLimiter>,
    pub nonce_cache: Arc<NonceCache>,
}

impl AsRef<SenderTokenRepository> for AppState {
    fn as_ref(&self) -> &SenderTokenRepository {
        &self.sender_tokens
    }
}

impl AppState {
    fn trust_forwarded_host(&self) -> bool {
        self.config.client_ip_source != ClientIpSource::ConnectInfo
    }
}

pub fn build_router(state: AppState) -> Router {
    let ip_source_ext = state.config.client_ip_source.clone().into_extension();
    Router::new()
        .route("/health", get(health))
        .route("/api/v1/client/devices", post(register_device))
        .route(
            "/api/v1/client/devices/{id}",
            get(get_device).patch(update_device).delete(delete_device),
        )
        .route(
            "/api/v1/events",
            post(ingest_event).layer(DefaultBodyLimit::max(MAX_INGEST_BODY_BYTES)),
        )
        .layer(ip_source_ext)
        .layer(TraceLayer::new_for_http())
        .with_state(state)
}

async fn health() -> Json<HealthResponse> {
    Json(HealthResponse {
        status: "ok",
        version: env!("CARGO_PKG_VERSION"),
    })
}

async fn register_device(
    ClientIp(client_ip): ClientIp,
    State(state): State<AppState>,
    req: Request,
) -> AppResult<(StatusCode, Json<RegisterDeviceResponse>)> {
    let now_ms = Utc::now().timestamp_millis();
    state.rate_limiter.check_allowed(client_ip, now_ms)?;

    let (parts, body) = req.into_parts();
    let body_bytes = to_bytes(body, MAX_CLIENT_BODY_BYTES)
        .await
        .with_app_error(AppErrorType::Validation, "invalid or oversized request body")?;

    let mut payload: RegisterDeviceRequest = serde_json::from_slice(&body_bytes)
        .with_app_error(AppErrorType::Validation, "invalid JSON body")?;
    payload.validate()?;

    let identity_pub = decode_identity_public_key(&payload.identity_public_key)?;
    verify_http_signature(
        &parts,
        &body_bytes,
        PAIRING_KEY_ID,
        &identity_pub,
        state.trust_forwarded_host(),
        true,
        &state.nonce_cache,
    )?;

    let code_hash = normalize_and_hash_code(&payload.pairing_code)?;
    match state
        .repo
        .consume_pairing_code_and_create_device(&code_hash, &payload)
        .await?
    {
        Some(device) => {
            state.rate_limiter.clear_failures(client_ip);
            Ok((
                StatusCode::CREATED,
                Json(RegisterDeviceResponse {
                    device_id: device.id,
                    enabled: device.enabled != 0,
                }),
            ))
        }
        None => {
            state.rate_limiter.record_failure(client_ip, now_ms);
            Err(app_error!(
                AppErrorType::Unauthorized,
                "invalid or expired pairing code"
            ))
        }
    }
}

async fn verify_device_request(
    state: &AppState,
    device_id: &str,
    parts: &Parts,
    body: &[u8],
    require_content_digest: bool,
) -> AppResult<DeviceRecord> {
    let sig_headers = extract_signature_headers(&parts.headers)?;
    if sig_headers.signature_params().keyid.as_deref() != Some(device_id) {
        return Err(app_error!(
            AppErrorType::Forbidden,
            "signature keyid mismatch"
        ));
    }

    let device = state.repo.get_by_id(device_id).await?;
    let identity_pub = decode_identity_public_key(&device.identity_public_key)?;
    verify_parsed_signature(
        parts,
        body,
        &sig_headers,
        device_id,
        &identity_pub,
        state.trust_forwarded_host(),
        require_content_digest,
        &state.nonce_cache,
        Utc::now().timestamp(),
    )?;
    Ok(device)
}

async fn get_device(
    State(state): State<AppState>,
    Path(id): Path<String>,
    req: Request,
) -> AppResult<Json<DeviceInfoResponse>> {
    let (parts, body) = req.into_parts();
    let body_bytes = to_bytes(body, MAX_CLIENT_BODY_BYTES)
        .await
        .with_app_error(AppErrorType::Validation, "invalid or oversized request body")?;
    let device = verify_device_request(&state, &id, &parts, &body_bytes, false).await?;
    Ok(Json(device.into()))
}

async fn update_device(
    State(state): State<AppState>,
    Path(id): Path<String>,
    req: Request,
) -> AppResult<Json<DeviceInfoResponse>> {
    let (parts, body) = req.into_parts();
    let body_bytes = to_bytes(body, MAX_CLIENT_BODY_BYTES)
        .await
        .with_app_error(AppErrorType::Validation, "invalid or oversized request body")?;
    verify_device_request(&state, &id, &parts, &body_bytes, true).await?;

    let mut patch: UpdateDeviceRequest = serde_json::from_slice(&body_bytes)
        .with_app_error(AppErrorType::Validation, "invalid JSON body")?;
    patch.validate()?;
    let device = state.repo.update(&id, &patch).await?;
    Ok(Json(device.into()))
}

async fn delete_device(
    State(state): State<AppState>,
    Path(id): Path<String>,
    req: Request,
) -> AppResult<StatusCode> {
    let (parts, body) = req.into_parts();
    let body_bytes = to_bytes(body, MAX_CLIENT_BODY_BYTES)
        .await
        .with_app_error(AppErrorType::Validation, "invalid or oversized request body")?;
    verify_device_request(&state, &id, &parts, &body_bytes, false).await?;
    state.repo.delete(&id).await?;
    Ok(StatusCode::NO_CONTENT)
}

async fn ingest_event(
    auth: IngestAuth,
    State(state): State<AppState>,
    Json(req): Json<IngestEventRequest>,
) -> AppResult<Json<BroadcastResponse>> {
    let envelope = req.into_envelope()?;
    auth.authorize_event_type(envelope.kind)?;
    state.sender_tokens.touch_last_used(&auth.token_id).await;
    tracing::info!(
        sender_token_id = %auth.token_id,
        sender_token_name = %auth.token_name,
        event_id = %envelope.id,
        event_type = envelope.kind,
        "accepted event from sender"
    );
    let summary = state.pusher.broadcast(&state.repo, &envelope).await?;
    Ok(Json(summary))
}
