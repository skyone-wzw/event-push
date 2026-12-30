// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use crate::app_error;
use crate::error::{AppErrorResultExt, AppErrorType, AppResult};
use base64::Engine;
use base64::engine::general_purpose::STANDARD;
use chrono::Utc;
use http::HeaderMap;
use http::request::Parts;
use httpsig::prelude::message_component::{
    DerivedComponentName, HttpMessageComponent, HttpMessageComponentId, HttpMessageComponentName,
};
use httpsig::prelude::{
    AlgorithmName, HttpSignatureBase, HttpSignatureHeaders, HttpSignatureParams, PublicKey,
    SecretKey,
};
use sha2::{Digest, Sha256};
use std::collections::HashMap;
use std::sync::Mutex;
use subtle::ConstantTimeEq;

pub const SIGNATURE_LABEL: &str = "sig1";
pub const SIGNATURE_ALG: &str = "ecdsa-p256-sha256";
pub const PAIRING_KEY_ID: &str = "pairing";
pub const MAX_CLOCK_SKEW_SECS: i64 = 300;
pub const NONCE_TTL_SECS: i64 = 660;
const MAX_NONCE_LEN: usize = 128;

pub struct NonceCache {
    inner: Mutex<HashMap<(String, String), i64>>,
}

impl Default for NonceCache {
    fn default() -> Self {
        Self::new()
    }
}

impl NonceCache {
    pub fn new() -> Self {
        Self {
            inner: Mutex::new(HashMap::new()),
        }
    }

    /// Returns `true` if `(key_id, nonce)` was not seen within the TTL window and records it.
    pub fn check_and_insert(&self, key_id: &str, nonce: &str, now_secs: i64) -> bool {
        let mut map = self.inner.lock().unwrap_or_else(|e| e.into_inner());
        if map.len() > 2048 {
            map.retain(|_, &mut expires_at| expires_at > now_secs);
        }
        let key = (key_id.to_string(), nonce.to_string());
        if let Some(&expires_at) = map.get(&key)
            && expires_at > now_secs
        {
            return false;
        }
        map.insert(key, now_secs + NONCE_TTL_SECS);
        true
    }
}

pub fn compute_content_digest(body: &[u8]) -> String {
    let hash = Sha256::digest(body);
    format!("sha-256=:{}:", STANDARD.encode(hash))
}

pub fn resolve_authority(parts: &Parts, trust_forwarded_host: bool) -> Option<String> {
    if trust_forwarded_host
        && let Some(raw) = parts
            .headers
            .get("x-forwarded-host")
            .and_then(|v| v.to_str().ok())
        && let Some(first) = raw.split(',').next().map(str::trim)
        && !first.is_empty()
    {
        return Some(first.to_ascii_lowercase());
    }

    if let Some(host) = parts
        .headers
        .get(http::header::HOST)
        .and_then(|v| v.to_str().ok())
        .map(str::trim)
        .filter(|s| !s.is_empty())
    {
        return Some(host.to_ascii_lowercase());
    }

    parts
        .uri
        .authority()
        .map(|a| a.as_str().trim().to_ascii_lowercase())
        .filter(|s| !s.is_empty())
}

pub fn extract_signature_headers(headers: &HeaderMap) -> AppResult<HttpSignatureHeaders> {
    let sig_header = headers
        .get("signature")
        .and_then(|v| v.to_str().ok())
        .ok_or_else(|| app_error!(AppErrorType::Unauthorized, "missing signature header"))?;
    let sig_input_header = headers
        .get("signature-input")
        .and_then(|v| v.to_str().ok())
        .ok_or_else(|| app_error!(AppErrorType::Unauthorized, "missing signature-input header"))?;

    let mut header_map = HttpSignatureHeaders::try_parse(sig_header, sig_input_header)
        .with_app_error(AppErrorType::Unauthorized, "invalid signature headers")?;

    header_map
        .shift_remove(SIGNATURE_LABEL)
        .ok_or_else(|| app_error!(AppErrorType::Unauthorized, "missing sig1 signature"))
}

pub fn verify_http_signature(
    parts: &Parts,
    body: &[u8],
    expected_key_id: &str,
    public_key_bytes: &[u8; 65],
    trust_forwarded_host: bool,
    require_content_digest: bool,
    nonce_cache: &NonceCache,
) -> AppResult<()> {
    let sig_headers = extract_signature_headers(&parts.headers)?;
    verify_parsed_signature(
        parts,
        body,
        &sig_headers,
        expected_key_id,
        public_key_bytes,
        trust_forwarded_host,
        require_content_digest,
        nonce_cache,
        Utc::now().timestamp(),
    )
}

#[allow(clippy::too_many_arguments)]
pub fn verify_parsed_signature(
    parts: &Parts,
    body: &[u8],
    sig_headers: &HttpSignatureHeaders,
    expected_key_id: &str,
    public_key_bytes: &[u8; 65],
    trust_forwarded_host: bool,
    require_content_digest: bool,
    nonce_cache: &NonceCache,
    now_secs: i64,
) -> AppResult<()> {
    let params = sig_headers.signature_params();

    if params.alg.as_deref() != Some(SIGNATURE_ALG) {
        return Err(app_error!(
            AppErrorType::Unauthorized,
            "unsupported signature algorithm"
        ));
    }

    if params.keyid.as_deref() != Some(expected_key_id) {
        return Err(app_error!(
            AppErrorType::Forbidden,
            "signature keyid mismatch"
        ));
    }

    let created = params.created.ok_or_else(|| {
        app_error!(AppErrorType::Unauthorized, "missing signature created timestamp")
    })?;
    let created_i64 = i64::try_from(created)
        .map_err(|_| app_error!(AppErrorType::Unauthorized, "invalid signature timestamp"))?;
    if (now_secs - created_i64).abs() > MAX_CLOCK_SKEW_SECS {
        return Err(app_error!(
            AppErrorType::Unauthorized,
            "signature timestamp out of allowed window"
        ));
    }

    let nonce = params
        .nonce
        .as_deref()
        .filter(|n| !n.is_empty() && n.len() <= MAX_NONCE_LEN)
        .ok_or_else(|| app_error!(AppErrorType::Unauthorized, "missing or invalid signature nonce"))?;

    let mut has_method = false;
    let mut has_authority = false;
    let mut has_path = false;
    let mut has_content_digest = false;

    for id in &params.covered_components {
        match &id.name {
            HttpMessageComponentName::Derived(DerivedComponentName::Method) => has_method = true,
            HttpMessageComponentName::Derived(DerivedComponentName::Authority) => {
                has_authority = true
            }
            HttpMessageComponentName::Derived(DerivedComponentName::Path) => has_path = true,
            HttpMessageComponentName::HttpField(name)
                if name.eq_ignore_ascii_case("content-digest") =>
            {
                has_content_digest = true
            }
            _ => {
                return Err(app_error!(
                    AppErrorType::Unauthorized,
                    "unsupported covered component"
                ));
            }
        }
    }

    let need_digest = require_content_digest || !body.is_empty() || has_content_digest;
    if !has_method || !has_authority || !has_path || (need_digest && !has_content_digest) {
        return Err(app_error!(
            AppErrorType::Unauthorized,
            "missing required covered components"
        ));
    }

    let verified_digest = if need_digest {
        let header_digest = parts
            .headers
            .get("content-digest")
            .and_then(|v| v.to_str().ok())
            .map(str::trim)
            .ok_or_else(|| {
                app_error!(AppErrorType::Unauthorized, "missing content-digest header")
            })?;
        let expected_digest = compute_content_digest(body);
        if header_digest
            .as_bytes()
            .ct_eq(expected_digest.as_bytes())
            .unwrap_u8()
            != 1
        {
            return Err(app_error!(
                AppErrorType::Unauthorized,
                "content-digest mismatch"
            ));
        }
        Some(expected_digest)
    } else {
        None
    };

    let authority = resolve_authority(parts, trust_forwarded_host)
        .ok_or_else(|| app_error!(AppErrorType::Unauthorized, "missing request authority"))?;
    let path = {
        let p = parts.uri.path();
        if p.is_empty() { "/" } else { p }
    };

    let mut components = Vec::with_capacity(params.covered_components.len());
    for id in &params.covered_components {
        let value = match &id.name {
            HttpMessageComponentName::Derived(DerivedComponentName::Method) => {
                parts.method.as_str().to_string()
            }
            HttpMessageComponentName::Derived(DerivedComponentName::Authority) => authority.clone(),
            HttpMessageComponentName::Derived(DerivedComponentName::Path) => path.to_string(),
            HttpMessageComponentName::HttpField(name)
                if name.eq_ignore_ascii_case("content-digest") =>
            {
                verified_digest.clone().unwrap_or_default()
            }
            _ => {
                return Err(app_error!(
                    AppErrorType::Unauthorized,
                    "unsupported covered component"
                ));
            }
        };
        let comp = HttpMessageComponent::try_from((id, &[value][..]))
            .with_app_error(AppErrorType::Unauthorized, "invalid signature component")?;
        components.push(comp);
    }

    let sig_base = HttpSignatureBase::try_new(&components, params)
        .with_app_error(AppErrorType::Unauthorized, "failed to build signature base")?;
    let verifying_key = PublicKey::from_bytes(&AlgorithmName::EcdsaP256Sha256, public_key_bytes)
        .with_app_error(AppErrorType::Unauthorized, "invalid identity public key")?;

    sig_base
        .verify_signature_headers(&verifying_key, sig_headers)
        .with_app_error(AppErrorType::Unauthorized, "invalid request signature")?;

    if !nonce_cache.check_and_insert(expected_key_id, nonce, now_secs) {
        return Err(app_error!(
            AppErrorType::Unauthorized,
            "replayed signature nonce"
        ));
    }

    Ok(())
}

/// Builds RFC 9421 + RFC 9530 headers (`content-digest`, `signature-input`, `signature`).
#[allow(clippy::too_many_arguments)]
pub fn sign_request_headers(
    method: &str,
    authority: &str,
    path: &str,
    body: Option<&[u8]>,
    secret_key_bytes: &[u8; 32],
    key_id: &str,
    created: u64,
    nonce: &str,
) -> (Option<String>, String, String, String) {
    let content_digest = body.map(compute_content_digest);
    let mut component_ids = vec![
        HttpMessageComponentId::try_from("@method").unwrap(),
        HttpMessageComponentId::try_from("@authority").unwrap(),
        HttpMessageComponentId::try_from("@path").unwrap(),
    ];
    let mut components = vec![
        HttpMessageComponent::try_from((&component_ids[0], &[method.to_string()][..])).unwrap(),
        HttpMessageComponent::try_from((&component_ids[1], &[authority.to_ascii_lowercase()][..]))
            .unwrap(),
        HttpMessageComponent::try_from((
            &component_ids[2],
            &[(if path.is_empty() { "/" } else { path }).to_string()][..],
        ))
        .unwrap(),
    ];
    if let Some(digest) = &content_digest {
        let digest_id = HttpMessageComponentId::try_from("content-digest").unwrap();
        let digest_comp =
            HttpMessageComponent::try_from((&digest_id, &[digest.clone()][..])).unwrap();
        component_ids.push(digest_id);
        components.push(digest_comp);
    }

    let mut params = HttpSignatureParams::try_new(&component_ids).unwrap();
    params.set_created(created);
    params.set_nonce(nonce);
    params.set_alg(&AlgorithmName::EcdsaP256Sha256);
    params.set_keyid(key_id);

    let sig_base = HttpSignatureBase::try_new(&components, &params).unwrap();
    let base_str = sig_base.to_string();
    let signing_key =
        SecretKey::from_bytes(&AlgorithmName::EcdsaP256Sha256, secret_key_bytes).unwrap();
    let sig_headers = sig_base
        .build_signature_headers(&signing_key, Some(SIGNATURE_LABEL))
        .unwrap();

    (
        content_digest,
        sig_headers.signature_input_header_value(),
        sig_headers.signature_header_value(),
        base_str,
    )
}

#[cfg(test)]
mod tests {
    use super::*;
    use base64::engine::general_purpose::URL_SAFE_NO_PAD;
    use http::Request;
    use web_push_native::p256::SecretKey as P256SecretKey;
    use web_push_native::p256::elliptic_curve::Generate;
    use web_push_native::p256::elliptic_curve::sec1::ToSec1Point;

    fn test_keypair() -> ([u8; 32], [u8; 65]) {
        let sk = P256SecretKey::generate();
        let sk_bytes: [u8; 32] = sk.to_bytes().into();
        let pk_bytes: [u8; 65] = sk
            .public_key()
            .as_affine()
            .to_sec1_point(false)
            .as_bytes()
            .try_into()
            .unwrap();
        (sk_bytes, pk_bytes)
    }

    #[test]
    fn round_trip_get_and_patch_with_replay_protection() {
        let (sk, pk) = test_keypair();
        let cache = NonceCache::new();
        let now = Utc::now().timestamp();

        // GET without body
        let (_, sig_in, sig, _) = sign_request_headers(
            "GET",
            "push.example.com:8443",
            "/api/v1/client/devices/dev-1",
            None,
            &sk,
            "dev-1",
            now as u64,
            "nonce-get-1",
        );
        let req = Request::builder()
            .method("GET")
            .uri("/api/v1/client/devices/dev-1")
            .header("host", "push.example.com:8443")
            .header("signature-input", sig_in)
            .header("signature", sig)
            .body(())
            .unwrap();
        let (parts, _) = req.into_parts();
        assert!(verify_http_signature(&parts, b"", "dev-1", &pk, false, false, &cache).is_ok());

        // Replay rejected
        assert!(verify_http_signature(&parts, b"", "dev-1", &pk, false, false, &cache).is_err());

        // PATCH with body
        let body = br#"{"enabled":false}"#;
        let (cd, sig_in, sig, _) = sign_request_headers(
            "PATCH",
            "push.example.com:8443",
            "/api/v1/client/devices/dev-1",
            Some(body),
            &sk,
            "dev-1",
            now as u64,
            "nonce-patch-1",
        );
        let req = Request::builder()
            .method("PATCH")
            .uri("/api/v1/client/devices/dev-1")
            .header("host", "push.example.com:8443")
            .header("content-digest", cd.unwrap())
            .header("signature-input", sig_in)
            .header("signature", sig)
            .body(())
            .unwrap();
        let (parts, _) = req.into_parts();
        assert!(verify_http_signature(&parts, body, "dev-1", &pk, false, true, &cache).is_ok());

        // Tampered body rejected
        assert!(
            verify_http_signature(&parts, br#"{"enabled":true}"#, "dev-1", &pk, false, true, &cache)
                .is_err()
        );
    }

    #[test]
    fn rejects_wrong_key_keyid_authority_and_expired_timestamp() {
        let (sk, pk) = test_keypair();
        let (_, other_pk) = test_keypair();
        let cache = NonceCache::new();
        let now = Utc::now().timestamp();

        let (cd, sig_in, sig, _) = sign_request_headers(
            "PATCH",
            "push.example.com",
            "/api/v1/client/devices/dev-1",
            Some(b"{}"),
            &sk,
            "dev-1",
            now as u64,
            "nonce-check-1",
        );
        let req = Request::builder()
            .method("PATCH")
            .uri("/api/v1/client/devices/dev-1")
            .header("host", "push.example.com")
            .header("content-digest", cd.clone().unwrap())
            .header("signature-input", sig_in.clone())
            .header("signature", sig.clone())
            .body(())
            .unwrap();
        let (parts, _) = req.into_parts();

        // Wrong key
        assert!(verify_http_signature(&parts, b"{}", "dev-1", &other_pk, false, true, &cache).is_err());
        // Wrong keyid
        let err = verify_http_signature(&parts, b"{}", "dev-2", &pk, false, true, &cache).unwrap_err();
        assert_eq!(err.error_type, AppErrorType::Forbidden);

        // Wrong authority
        let bad_host_req = Request::builder()
            .method("PATCH")
            .uri("/api/v1/client/devices/dev-1")
            .header("host", "evil.example.com")
            .header("content-digest", cd.unwrap())
            .header("signature-input", sig_in)
            .header("signature", sig)
            .body(())
            .unwrap();
        let (bad_host_parts, _) = bad_host_req.into_parts();
        assert!(
            verify_http_signature(&bad_host_parts, b"{}", "dev-1", &pk, false, true, &cache)
                .is_err()
        );

        // Expired timestamp
        let (_, old_in, old_sig, _) = sign_request_headers(
            "GET",
            "push.example.com",
            "/api/v1/client/devices/dev-1",
            None,
            &sk,
            "dev-1",
            (now - MAX_CLOCK_SKEW_SECS - 10) as u64,
            "nonce-old",
        );
        let old_req = Request::builder()
            .method("GET")
            .uri("/api/v1/client/devices/dev-1")
            .header("host", "push.example.com")
            .header("signature-input", old_in)
            .header("signature", old_sig)
            .body(())
            .unwrap();
        let (old_parts, _) = old_req.into_parts();
        assert!(
            verify_http_signature(&old_parts, b"", "dev-1", &pk, false, false, &cache).is_err()
        );
    }

    #[test]
    fn generates_cross_platform_rfc9421_vector() {
        let sk_bytes: [u8; 32] = URL_SAFE_NO_PAD
            .decode("q1dXpw3UpT5VOmu_cf_v6ih07Aems3njxI-JWgLcM94")
            .unwrap()
            .try_into()
            .unwrap();
        let pk_bytes: [u8; 65] = URL_SAFE_NO_PAD
            .decode("BCVxsr7N_eNgVRqvHtD0zTZsEc6-VV-JvLexhqUzORcxaOzi6-AYWXvTBHm4bjyPjs7Vd8pZGH6SRpkNtoIAiw4")
            .unwrap()
            .try_into()
            .unwrap();
        let body = br#"{"enabled":false}"#;
        let created = 1735519600u64;
        let nonce = "AAAAAAAAAAAAAAAAAAAAAA";

        let (cd, sig_in, sig, base_str) = sign_request_headers(
            "PATCH",
            "push.example.com:8080",
            "/api/v1/client/devices/dev-123",
            Some(body),
            &sk_bytes,
            "dev-123",
            created,
            nonce,
        );
        println!("RFC9421_CONTENT_DIGEST={}", cd.as_deref().unwrap());
        println!("RFC9421_SIGNATURE_INPUT={sig_in}");
        println!("RFC9421_SIGNATURE={sig}");
        println!("RFC9421_BASE={}", base_str.replace('\n', "\\n"));

        let req = Request::builder()
            .method("PATCH")
            .uri("/api/v1/client/devices/dev-123")
            .header("host", "push.example.com:8080")
            .header("content-digest", cd.unwrap())
            .header("signature-input", sig_in)
            .header("signature", sig)
            .body(())
            .unwrap();
        let (parts, _) = req.into_parts();
        let sig_headers = extract_signature_headers(&parts.headers).unwrap();
        let cache = NonceCache::new();
        assert!(
            verify_parsed_signature(
                &parts,
                body,
                &sig_headers,
                "dev-123",
                &pk_bytes,
                false,
                true,
                &cache,
                created as i64,
            )
            .is_ok()
        );
    }
}
