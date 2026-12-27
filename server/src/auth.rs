use crate::app_error;
use crate::error::{AppError, AppErrorType};
use crate::routes::AppState;
use axum::extract::FromRequestParts;
use http::header::AUTHORIZATION;
use http::request::Parts;
use subtle::ConstantTimeEq;

pub struct ClientAuth;
pub struct IngestAuth;

fn verify_bearer(parts: &Parts, expected: &str) -> Result<(), AppError> {
    let header_value = parts
        .headers
        .get(AUTHORIZATION)
        .and_then(|v| v.to_str().ok())
        .ok_or_else(|| app_error!(AppErrorType::Unauthorized, "missing authorization header"))?;

    let token = header_value
        .strip_prefix("Bearer ")
        .or_else(|| header_value.strip_prefix("bearer "))
        .ok_or_else(|| app_error!(AppErrorType::Unauthorized, "invalid authorization scheme"))?;

    if token.as_bytes().ct_eq(expected.as_bytes()).into() {
        Ok(())
    } else {
        Err(app_error!(AppErrorType::Unauthorized, "invalid token"))
    }
}

impl FromRequestParts<AppState> for ClientAuth {
    type Rejection = AppError;

    async fn from_request_parts(
        parts: &mut Parts,
        state: &AppState,
    ) -> Result<Self, Self::Rejection> {
        verify_bearer(parts, &state.config.client_token)?;
        Ok(ClientAuth)
    }
}

impl FromRequestParts<AppState> for IngestAuth {
    type Rejection = AppError;

    async fn from_request_parts(
        parts: &mut Parts,
        state: &AppState,
    ) -> Result<Self, Self::Rejection> {
        verify_bearer(parts, &state.config.ingest_token)?;
        Ok(IngestAuth)
    }
}
