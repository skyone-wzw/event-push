// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use crate::app_error;
use crate::db::SenderTokenRepository;
use crate::error::{AppError, AppErrorType, AppResult};
use crate::sender_token::{
    deserialize_allowed_types, hash_sender_token, is_event_type_allowed,
};
use axum::extract::FromRequestParts;
use chrono::Utc;
use http::header::AUTHORIZATION;
use http::request::Parts;
use subtle::ConstantTimeEq;

#[derive(Clone, Debug)]
pub struct IngestAuth {
    pub token_id: String,
    pub token_name: String,
    pub allowed_types: Option<Vec<u32>>,
}

impl IngestAuth {
    pub fn authorize_event_type(&self, event_type: u32) -> AppResult<()> {
        if is_event_type_allowed(self.allowed_types.as_deref(), event_type) {
            Ok(())
        } else {
            Err(app_error!(
                AppErrorType::Forbidden,
                "token is not allowed to send this event type"
            ))
        }
    }
}

fn extract_bearer_token(parts: &Parts) -> Result<&str, AppError> {
    let header_value = parts
        .headers
        .get(AUTHORIZATION)
        .and_then(|v| v.to_str().ok())
        .ok_or_else(|| app_error!(AppErrorType::Unauthorized, "missing authorization header"))?;

    let token = header_value
        .strip_prefix("Bearer ")
        .or_else(|| header_value.strip_prefix("bearer "))
        .ok_or_else(|| app_error!(AppErrorType::Unauthorized, "invalid authorization scheme"))?;

    if token.is_empty() {
        return Err(app_error!(AppErrorType::Unauthorized, "empty bearer token"));
    }

    Ok(token)
}

impl<S> FromRequestParts<S> for IngestAuth
where
    S: AsRef<SenderTokenRepository> + Sync,
{
    type Rejection = AppError;

    async fn from_request_parts(parts: &mut Parts, state: &S) -> Result<Self, Self::Rejection> {
        let raw_token = extract_bearer_token(parts)?;
        let token_hash = hash_sender_token(raw_token);

        let record = state
            .as_ref()
            .find_by_hash(&token_hash)
            .await?
            .ok_or_else(|| app_error!(AppErrorType::Unauthorized, "invalid token"))?;

        if !bool::from(record.token_hash.as_bytes().ct_eq(token_hash.as_bytes())) {
            return Err(app_error!(AppErrorType::Unauthorized, "invalid token"));
        }

        if record
            .expires_at
            .is_some_and(|exp| exp <= Utc::now().timestamp_millis())
        {
            return Err(app_error!(AppErrorType::Unauthorized, "token expired"));
        }

        let allowed_types = deserialize_allowed_types(record.allowed_types.as_deref())?;

        Ok(IngestAuth {
            token_id: record.id,
            token_name: record.name,
            allowed_types,
        })
    }
}
