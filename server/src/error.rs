// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use axum::Json;
use axum::response::{IntoResponse, Response};
use serde::{Deserialize, Serialize};
use std::fmt::{self, Debug, Display};
use std::panic::Location;
use strum::Display;
use tracing::error;

#[derive(Clone, Copy, Debug, Display, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "PascalCase")]
pub enum AppErrorType {
    /// 请求参数或负载不符合约定
    Validation,
    /// 缺少或无效的访问令牌 / 签名 / 配对码
    Unauthorized,
    /// 无权操作目标资源
    Forbidden,
    /// 目标资源不存在
    NotFound,
    /// 请求过于频繁
    TooManyRequests,
    /// 封装后的负载超出上限
    PayloadTooLarge,
    /// 服务端内部错误
    Internal,
}

#[macro_export]
macro_rules! app_error {
    ($type:expr) => {
        $crate::error::AppError::new($type)
    };
    ($type:expr, $msg:expr) => {
        $crate::error::AppError::new_with_message($type, $msg)
    };
}

impl AppErrorType {
    fn status_code(&self) -> http::StatusCode {
        match self {
            AppErrorType::Validation => http::StatusCode::BAD_REQUEST,
            AppErrorType::Unauthorized => http::StatusCode::UNAUTHORIZED,
            AppErrorType::Forbidden => http::StatusCode::FORBIDDEN,
            AppErrorType::NotFound => http::StatusCode::NOT_FOUND,
            AppErrorType::TooManyRequests => http::StatusCode::TOO_MANY_REQUESTS,
            AppErrorType::PayloadTooLarge => http::StatusCode::PAYLOAD_TOO_LARGE,
            AppErrorType::Internal => http::StatusCode::INTERNAL_SERVER_ERROR,
        }
    }
}

#[derive(Clone, Debug, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct AppErrorBody {
    pub error: AppErrorType,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub message: Option<String>,
}

pub struct AppError {
    pub error_type: AppErrorType,
    pub client_message: Option<String>,
    pub inner: anyhow::Error,
    pub caller: Location<'static>,
}

pub type AppResult<T> = Result<T, AppError>;

impl Debug for AppError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("AppError")
            .field("error_type", &self.error_type)
            .field("client_message", &self.client_message)
            .field("caller", &format_args!("{}", self.caller))
            .field("inner", &self.inner)
            .finish()
    }
}

impl Display for AppError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "{} at {}: {}", self.error_type, self.caller, self.inner)
    }
}

impl std::error::Error for AppError {}

impl IntoResponse for AppError {
    fn into_response(self) -> Response {
        let status_code = self.error_type.status_code();
        if status_code.is_server_error() {
            error!(
                error_type = %self.error_type,
                caller = %self.caller,
                error = ?self.inner,
                "request failed"
            );
        }
        let body = AppErrorBody {
            error: self.error_type,
            message: self.client_message,
        };
        (status_code, Json(body)).into_response()
    }
}

impl From<sqlx::Error> for AppError {
    #[track_caller]
    fn from(cause: sqlx::Error) -> Self {
        let error_type = match cause {
            sqlx::Error::RowNotFound => AppErrorType::NotFound,
            _ => AppErrorType::Internal,
        };
        Self {
            error_type,
            client_message: None,
            inner: cause.into(),
            caller: *Location::caller(),
        }
    }
}

impl From<AppErrorType> for AppError {
    #[track_caller]
    fn from(error_type: AppErrorType) -> Self {
        Self::new(error_type)
    }
}

pub trait AppErrorResultExt<T, E: Into<anyhow::Error>> {
    fn with_app_error_type(self, error_type: AppErrorType) -> AppResult<T>;
    fn with_app_error(self, error_type: AppErrorType, message: impl Into<String>) -> AppResult<T>;
}

impl<T, E: Into<anyhow::Error>> AppErrorResultExt<T, E> for Result<T, E> {
    #[track_caller]
    fn with_app_error_type(self, error_type: AppErrorType) -> AppResult<T> {
        self.map_err(|error| AppError::from_error(error, error_type))
    }

    #[track_caller]
    fn with_app_error(self, error_type: AppErrorType, message: impl Into<String>) -> AppResult<T> {
        self.map_err(|error| AppError::from_error_with_message(error, error_type, message))
    }
}

pub trait AppErrorExt<T> {
    fn override_error_type(self, error_type: AppErrorType) -> AppResult<T>;
    fn override_client_message(self, message: impl Into<String>) -> AppResult<T>;
    fn clear_client_message(self) -> AppResult<T>;
    fn override_app_error(
        self,
        error_type: AppErrorType,
        message: impl Into<String>,
    ) -> AppResult<T>;
}

impl<T> AppErrorExt<T> for AppResult<T> {
    fn override_error_type(self, error_type: AppErrorType) -> AppResult<T> {
        self.map_err(|mut e| {
            e.error_type = error_type;
            e
        })
    }

    fn override_client_message(self, message: impl Into<String>) -> AppResult<T> {
        self.map_err(|mut e| {
            e.client_message = Some(message.into());
            e
        })
    }

    fn clear_client_message(self) -> AppResult<T> {
        self.map_err(|mut e| {
            e.client_message = None;
            e
        })
    }

    fn override_app_error(
        self,
        error_type: AppErrorType,
        message: impl Into<String>,
    ) -> AppResult<T> {
        self.map_err(|mut e| {
            e.error_type = error_type;
            e.client_message = Some(message.into());
            e
        })
    }
}

pub trait AppErrorOptionExt<T> {
    fn ok_or_app_error_type(self, error_type: AppErrorType) -> AppResult<T>;
    fn ok_or_app_error(self, error_type: AppErrorType, message: impl Into<String>) -> AppResult<T>;
}

impl<T> AppErrorOptionExt<T> for Option<T> {
    #[track_caller]
    fn ok_or_app_error_type(self, error_type: AppErrorType) -> AppResult<T> {
        self.ok_or_else(|| AppError::new(error_type))
    }

    #[track_caller]
    fn ok_or_app_error(self, error_type: AppErrorType, message: impl Into<String>) -> AppResult<T> {
        self.ok_or_else(|| AppError::new_with_message(error_type, message))
    }
}

impl AppError {
    #[track_caller]
    pub fn new(error_type: AppErrorType) -> Self {
        Self {
            error_type,
            client_message: None,
            inner: anyhow::anyhow!("{}", error_type),
            caller: *Location::caller(),
        }
    }

    #[track_caller]
    pub fn new_with_message(error_type: AppErrorType, message: impl Into<String>) -> Self {
        Self {
            error_type,
            client_message: Some(message.into()),
            inner: anyhow::anyhow!("{}", error_type),
            caller: *Location::caller(),
        }
    }

    #[track_caller]
    pub fn from_error(error: impl Into<anyhow::Error>, error_type: AppErrorType) -> Self {
        Self {
            error_type,
            client_message: None,
            inner: error.into(),
            caller: *Location::caller(),
        }
    }

    #[track_caller]
    pub fn from_error_with_message(
        error: impl Into<anyhow::Error>,
        error_type: AppErrorType,
        message: impl Into<String>,
    ) -> Self {
        Self {
            error_type,
            client_message: Some(message.into()),
            inner: error.into(),
            caller: *Location::caller(),
        }
    }
}
