use crate::auth::{ClientAuth, IngestAuth};
use crate::config::Config;
use crate::db::DeviceRepository;
use crate::error::AppResult;
use crate::models::{
    AuthVerifyResponse, BroadcastResponse, DeviceInfoResponse, HealthResponse, IngestEventRequest,
    PROTOCOL_VERSION, RegisterDeviceRequest, RegisterDeviceResponse, UpdateDeviceRequest,
};
use crate::pusher::Pusher;
use axum::extract::{Path, State};
use axum::routing::{get, post};
use axum::{Json, Router};
use http::StatusCode;
use std::sync::Arc;
use tower_http::trace::TraceLayer;

#[derive(Clone)]
pub struct AppState {
    pub config: Arc<Config>,
    pub repo: DeviceRepository,
    pub pusher: Arc<Pusher>,
}

pub fn build_router(state: AppState) -> Router {
    Router::new()
        .route("/health", get(health))
        .route("/api/v1/client/auth/verify", get(verify_auth))
        .route("/api/v1/client/devices", post(register_device))
        .route(
            "/api/v1/client/devices/{id}",
            get(get_device).patch(update_device).delete(delete_device),
        )
        .route("/api/v1/events", post(ingest_event))
        .layer(TraceLayer::new_for_http())
        .with_state(state)
}

async fn health() -> Json<HealthResponse> {
    Json(HealthResponse {
        status: "ok",
        version: env!("CARGO_PKG_VERSION"),
    })
}

async fn verify_auth(_auth: ClientAuth) -> Json<AuthVerifyResponse> {
    Json(AuthVerifyResponse {
        ok: true,
        protocol_version: PROTOCOL_VERSION,
        server_version: env!("CARGO_PKG_VERSION"),
    })
}

async fn register_device(
    _auth: ClientAuth,
    State(state): State<AppState>,
    Json(mut req): Json<RegisterDeviceRequest>,
) -> AppResult<(StatusCode, Json<RegisterDeviceResponse>)> {
    req.validate()?;
    let device = state.repo.create(&req).await?;
    Ok((
        StatusCode::CREATED,
        Json(RegisterDeviceResponse {
            device_id: device.id,
            enabled: device.enabled != 0,
        }),
    ))
}

async fn get_device(
    _auth: ClientAuth,
    State(state): State<AppState>,
    Path(id): Path<String>,
) -> AppResult<Json<DeviceInfoResponse>> {
    let device = state.repo.get_by_id(&id).await?;
    Ok(Json(device.into()))
}

async fn update_device(
    _auth: ClientAuth,
    State(state): State<AppState>,
    Path(id): Path<String>,
    Json(mut patch): Json<UpdateDeviceRequest>,
) -> AppResult<Json<DeviceInfoResponse>> {
    patch.validate()?;
    let device = state.repo.update(&id, &patch).await?;
    Ok(Json(device.into()))
}

async fn delete_device(
    _auth: ClientAuth,
    State(state): State<AppState>,
    Path(id): Path<String>,
) -> AppResult<StatusCode> {
    state.repo.delete(&id).await?;
    Ok(StatusCode::NO_CONTENT)
}

async fn ingest_event(
    _auth: IngestAuth,
    State(state): State<AppState>,
    Json(req): Json<IngestEventRequest>,
) -> AppResult<Json<BroadcastResponse>> {
    let envelope = req.into_envelope()?;
    let summary = state.pusher.broadcast(&state.repo, &envelope).await?;
    Ok(Json(summary))
}
