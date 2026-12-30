// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use crate::app_error;
use crate::error::{AppErrorResultExt, AppErrorType, AppResult};
use rand::TryRng;
use rand::rngs::SysRng;
use sha2::{Digest, Sha256};
use std::collections::HashMap;
use std::net::IpAddr;
use std::sync::Mutex;

const PAIRING_ALPHABET: &[u8; 32] = b"23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
pub const PAIRING_CODE_LEN: usize = 16;

const REQUEST_WINDOW_MS: i64 = 60_000;
const MAX_REQUESTS_PER_WINDOW: usize = 10;

const FAILURE_WINDOW_MS: i64 = 15 * 60_000;
const MAX_FAILURES_BEFORE_LOCKOUT: usize = 5;
const LOCKOUT_DURATION_MS: i64 = 15 * 60_000;

/// Generates a 16-character pairing code formatted as `XXXX-XXXX-XXXX-XXXX` (80 bits of entropy).
pub fn generate_pairing_code() -> AppResult<String> {
    let mut random_bytes = [0u8; PAIRING_CODE_LEN];
    SysRng
        .try_fill_bytes(&mut random_bytes)
        .with_app_error(AppErrorType::Internal, "failed to generate pairing code")?;

    let mut formatted = String::with_capacity(PAIRING_CODE_LEN + 3);
    for (i, byte) in random_bytes.iter().enumerate() {
        if i > 0 && i % 4 == 0 {
            formatted.push('-');
        }
        let idx = (byte & 0x1F) as usize;
        formatted.push(PAIRING_ALPHABET[idx] as char);
    }
    Ok(formatted)
}

/// Strips hyphens and ASCII whitespace, uppercases, and returns lowercase hex SHA-256.
pub fn normalize_and_hash_code(raw: &str) -> AppResult<String> {
    let normalized = normalize_code(raw);
    if normalized.is_empty() {
        return Err(app_error!(
            AppErrorType::Validation,
            "pairing_code must not be empty"
        ));
    }
    let digest = Sha256::digest(normalized.as_bytes());
    let mut hex = String::with_capacity(digest.len() * 2);
    for b in digest {
        use std::fmt::Write;
        let _ = write!(&mut hex, "{b:02x}");
    }
    Ok(hex)
}

pub fn normalize_code(raw: &str) -> String {
    raw.chars()
        .filter(|c| !c.is_ascii_whitespace() && *c != '-')
        .map(|c| c.to_ascii_uppercase())
        .collect()
}

#[derive(Default)]
struct IpRateState {
    requests: Vec<i64>,
    failures: Vec<i64>,
    locked_until: Option<i64>,
}

pub struct PairingRateLimiter {
    inner: Mutex<HashMap<IpAddr, IpRateState>>,
}

impl Default for PairingRateLimiter {
    fn default() -> Self {
        Self::new()
    }
}

impl PairingRateLimiter {
    pub fn new() -> Self {
        Self {
            inner: Mutex::new(HashMap::new()),
        }
    }

    pub fn check_allowed(&self, ip: IpAddr, now_ms: i64) -> AppResult<()> {
        let mut map = self.inner.lock().unwrap_or_else(|e| e.into_inner());
        prune_inactive(&mut map, now_ms);

        let entry = map.entry(ip).or_default();
        if let Some(until) = entry.locked_until {
            if now_ms < until {
                return Err(app_error!(
                    AppErrorType::TooManyRequests,
                    "too many failed pairing attempts, please try again later"
                ));
            }
            entry.locked_until = None;
        }

        entry.requests.retain(|&ts| now_ms - ts < REQUEST_WINDOW_MS);
        if entry.requests.len() >= MAX_REQUESTS_PER_WINDOW {
            return Err(app_error!(
                AppErrorType::TooManyRequests,
                "too many pairing requests, please try again later"
            ));
        }

        entry.requests.push(now_ms);
        Ok(())
    }

    pub fn record_failure(&self, ip: IpAddr, now_ms: i64) {
        let mut map = self.inner.lock().unwrap_or_else(|e| e.into_inner());
        let entry = map.entry(ip).or_default();
        entry.failures.retain(|&ts| now_ms - ts < FAILURE_WINDOW_MS);
        entry.failures.push(now_ms);
        if entry.failures.len() >= MAX_FAILURES_BEFORE_LOCKOUT {
            entry.locked_until = Some(now_ms + LOCKOUT_DURATION_MS);
            entry.failures.clear();
        }
    }

    pub fn clear_failures(&self, ip: IpAddr) {
        let mut map = self.inner.lock().unwrap_or_else(|e| e.into_inner());
        if let Some(entry) = map.get_mut(&ip) {
            entry.failures.clear();
            entry.locked_until = None;
        }
    }
}

fn prune_inactive(map: &mut HashMap<IpAddr, IpRateState>, now_ms: i64) {
    if map.len() < 1024 {
        return;
    }
    map.retain(|_, state| {
        let has_lock = state.locked_until.is_some_and(|u| u > now_ms);
        let has_req = state
            .requests
            .iter()
            .any(|&ts| now_ms - ts < REQUEST_WINDOW_MS);
        let has_fail = state
            .failures
            .iter()
            .any(|&ts| now_ms - ts < FAILURE_WINDOW_MS);
        has_lock || has_req || has_fail
    });
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::net::Ipv4Addr;

    #[test]
    fn generates_valid_formatted_code_and_normalizes() {
        let code = generate_pairing_code().expect("generate");
        assert_eq!(code.len(), 19);
        let groups: Vec<&str> = code.split('-').collect();
        assert_eq!(groups.len(), 4);
        for g in groups {
            assert_eq!(g.len(), 4);
            assert!(g.bytes().all(|b| PAIRING_ALPHABET.contains(&b)));
        }

        let lower_spaced = code.to_ascii_lowercase().replace('-', "  ");
        assert_eq!(
            normalize_and_hash_code(&code).unwrap(),
            normalize_and_hash_code(&lower_spaced).unwrap()
        );
    }

    #[test]
    fn enforces_request_rate_limit() {
        let limiter = PairingRateLimiter::new();
        let ip = IpAddr::V4(Ipv4Addr::new(10, 0, 0, 1));
        let start = 1_000_000;

        for i in 0..MAX_REQUESTS_PER_WINDOW {
            assert!(limiter.check_allowed(ip, start + i as i64).is_ok());
        }
        assert!(limiter.check_allowed(ip, start + 1_000).is_err());
        assert!(limiter.check_allowed(ip, start + REQUEST_WINDOW_MS + 1).is_ok());
    }

    #[test]
    fn enforces_failure_lockout_and_recovers() {
        let limiter = PairingRateLimiter::new();
        let ip = IpAddr::V4(Ipv4Addr::new(10, 0, 0, 2));
        let start = 2_000_000;

        for i in 0..MAX_FAILURES_BEFORE_LOCKOUT {
            limiter.record_failure(ip, start + i as i64);
        }
        assert!(limiter.check_allowed(ip, start + 1_000).is_err());
        assert!(limiter.check_allowed(ip, start + LOCKOUT_DURATION_MS + 100).is_ok());
    }
}
