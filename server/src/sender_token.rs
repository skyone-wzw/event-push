// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use crate::app_error;
use crate::error::{AppErrorResultExt, AppErrorType, AppResult};
use anyhow::bail;
use base64::Engine;
use base64::engine::general_purpose::URL_SAFE_NO_PAD;
use rand::TryRng;
use rand::rngs::SysRng;
use sha2::{Digest, Sha512};

pub const SENDER_TOKEN_PREFIX: &str = "ep_st_";
/// 48 random bytes = 384 bits of entropy (64 Base64URL chars, 70 chars total with prefix).
pub const SENDER_TOKEN_RANDOM_BYTES: usize = 48;
const MAX_TOKEN_NAME_LEN: usize = 128;

/// Generates a high-entropy sender token formatted as `ep_st_<base64url(48 bytes)>`.
pub fn generate_sender_token() -> AppResult<String> {
    let mut random_bytes = [0u8; SENDER_TOKEN_RANDOM_BYTES];
    SysRng
        .try_fill_bytes(&mut random_bytes)
        .with_app_error(AppErrorType::Internal, "failed to generate sender token")?;

    let encoded = URL_SAFE_NO_PAD.encode(random_bytes);
    Ok(format!("{SENDER_TOKEN_PREFIX}{encoded}"))
}

/// Computes the lowercase hex SHA-512 digest of a raw sender token (128 hex chars).
pub fn hash_sender_token(raw: &str) -> String {
    let digest = Sha512::digest(raw.as_bytes());
    let mut hex = String::with_capacity(digest.len() * 2);
    for b in digest {
        use std::fmt::Write;
        let _ = write!(&mut hex, "{b:02x}");
    }
    hex
}

pub fn normalize_token_name(raw: &str) -> AppResult<String> {
    let trimmed = raw.trim();
    if trimmed.is_empty() {
        return Err(app_error!(
            AppErrorType::Validation,
            "sender token name must not be empty"
        ));
    }
    if trimmed.chars().count() > MAX_TOKEN_NAME_LEN {
        return Err(app_error!(
            AppErrorType::Validation,
            format!("sender token name must be at most {MAX_TOKEN_NAME_LEN} characters")
        ));
    }
    if trimmed.chars().any(char::is_control) {
        return Err(app_error!(
            AppErrorType::Validation,
            "sender token name must not contain control characters"
        ));
    }
    Ok(trimmed.to_string())
}

pub fn parse_and_normalize_allowed_types(types: &[u32]) -> AppResult<Vec<u32>> {
    if types.is_empty() {
        return Err(app_error!(
            AppErrorType::Validation,
            "allowed event types must not be empty"
        ));
    }
    if types.contains(&0) {
        return Err(app_error!(
            AppErrorType::Validation,
            "event type must be a positive integer"
        ));
    }
    let mut normalized = types.to_vec();
    normalized.sort_unstable();
    normalized.dedup();
    Ok(normalized)
}

pub fn serialize_allowed_types(types: Option<&[u32]>) -> AppResult<Option<String>> {
    match types {
        None => Ok(None),
        Some(slice) => {
            let normalized = parse_and_normalize_allowed_types(slice)?;
            let json = serde_json::to_string(&normalized).with_app_error(
                AppErrorType::Internal,
                "failed to serialize allowed event types",
            )?;
            Ok(Some(json))
        }
    }
}

pub fn deserialize_allowed_types(raw: Option<&str>) -> AppResult<Option<Vec<u32>>> {
    match raw {
        None => Ok(None),
        Some(s) => {
            let list = serde_json::from_str::<Vec<u32>>(s).with_app_error(
                AppErrorType::Internal,
                "failed to parse stored allowed event types",
            )?;
            Ok(Some(list))
        }
    }
}

pub fn is_event_type_allowed(allowed_types: Option<&[u32]>, event_type: u32) -> bool {
    match allowed_types {
        None => true,
        Some(allowed) => allowed.contains(&event_type),
    }
}

pub fn format_allowed_types(allowed_types: Option<&[u32]>) -> String {
    match allowed_types {
        None => "all".to_string(),
        Some(list) => list
            .iter()
            .map(ToString::to_string)
            .collect::<Vec<_>>()
            .join(","),
    }
}

pub fn parse_expires_at_ms(raw: &str, now_ms: i64) -> anyhow::Result<i64> {
    let duration = humantime::parse_duration(raw.trim())
        .map_err(|e| anyhow::anyhow!("invalid --expires duration '{raw}': {e}"))?;
    if duration.is_zero() {
        bail!("--expires must be greater than 0");
    }
    let millis = i64::try_from(duration.as_millis())
        .map_err(|_| anyhow::anyhow!("--expires duration is too large"))?;
    now_ms
        .checked_add(millis)
        .ok_or_else(|| anyhow::anyhow!("--expires duration is too large"))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn generates_high_entropy_token_and_hashes_with_sha512() {
        let t1 = generate_sender_token().expect("token 1");
        let t2 = generate_sender_token().expect("token 2");

        assert!(t1.starts_with(SENDER_TOKEN_PREFIX));
        assert_eq!(t1.len(), SENDER_TOKEN_PREFIX.len() + 64);
        assert_ne!(t1, t2);

        let h1 = hash_sender_token(&t1);
        let h1_again = hash_sender_token(&t1);
        let h2 = hash_sender_token(&t2);
        assert_eq!(h1.len(), 128);
        assert!(h1.chars().all(|c| c.is_ascii_hexdigit() && !c.is_ascii_uppercase()));
        assert_eq!(h1, h1_again);
        assert_ne!(h1, h2);
    }

    #[test]
    fn normalizes_and_validates_token_name() {
        assert_eq!(normalize_token_name("  backup-cron  ").unwrap(), "backup-cron");
        assert!(normalize_token_name("").is_err());
        assert!(normalize_token_name("   ").is_err());
        assert!(normalize_token_name("bad\nname").is_err());
        assert!(normalize_token_name(&"a".repeat(MAX_TOKEN_NAME_LEN)).is_ok());
        assert!(normalize_token_name(&"a".repeat(MAX_TOKEN_NAME_LEN + 1)).is_err());
    }

    #[test]
    fn normalizes_and_checks_allowed_types() {
        assert!(parse_and_normalize_allowed_types(&[]).is_err());
        assert!(parse_and_normalize_allowed_types(&[1, 0, 2]).is_err());

        let normalized = parse_and_normalize_allowed_types(&[4, 2, 1, 2, 3]).unwrap();
        assert_eq!(normalized, vec![1, 2, 3, 4]);

        let serialized = serialize_allowed_types(Some(&[3, 1, 3])).unwrap();
        assert_eq!(serialized.as_deref(), Some("[1,3]"));
        let deserialized = deserialize_allowed_types(serialized.as_deref()).unwrap();
        assert_eq!(deserialized, Some(vec![1, 3]));
        assert!(is_event_type_allowed(deserialized.as_deref(), 1));
        assert!(!is_event_type_allowed(deserialized.as_deref(), 2));
        assert!(is_event_type_allowed(None, 999));

        assert_eq!(format_allowed_types(None), "all");
        assert_eq!(format_allowed_types(Some(&[1, 2, 3, 4])), "1,2,3,4");
    }

    #[test]
    fn parses_expires_duration() {
        let now = 1_700_000_000_000_i64;
        let one_year = parse_expires_at_ms("1year", now).unwrap();
        assert_eq!(one_year - now, 31_557_600 * 1_000);

        let thirty_days = parse_expires_at_ms("30d", now).unwrap();
        assert_eq!(thirty_days - now, 30 * 86_400 * 1_000);

        let five_mins = parse_expires_at_ms("5m", now).unwrap();
        assert_eq!(five_mins - now, 5 * 60 * 1_000);

        assert!(parse_expires_at_ms("0s", now).is_err());
        assert!(parse_expires_at_ms("invalid", now).is_err());
        assert!(parse_expires_at_ms("999999999years", now).is_err());
    }
}
