// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use axum::body::{Body, Bytes};
use axum::extract::{ConnectInfo, Path, State};
use axum::routing::post;
use axum::{Router, body::to_bytes};
use axum_client_ip::ClientIpSource;
use base64::Engine;
use base64::engine::general_purpose::URL_SAFE_NO_PAD;
use chrono::Utc;
use event_push_server::config::Config;
use event_push_server::crypto::decrypt_payload;
use event_push_server::db::{DeviceRepository, SenderTokenRepository, init_pool};
use event_push_server::error::AppErrorType;
use event_push_server::frame::{PayloadFormat, decode_envelope};
use event_push_server::http_sig::{NonceCache, PAIRING_KEY_ID, sign_request_headers};
use event_push_server::pairing::{
    PairingRateLimiter, generate_pairing_code, normalize_and_hash_code,
};
use event_push_server::pusher::Pusher;
use event_push_server::routes::{AppState, build_router};
use event_push_server::sender_token::{
    generate_sender_token, hash_sender_token, serialize_allowed_types,
};
use http::{HeaderMap, Request, StatusCode, header};
use serde_json::{Value, json};
use std::net::{IpAddr, Ipv4Addr, SocketAddr};
use std::sync::{Arc, Mutex};
use tokio::net::TcpListener;
use tower::ServiceExt;
use uuid::Uuid;
use web_push_native::Auth;
use web_push_native::p256::SecretKey;
use web_push_native::p256::elliptic_curve::Generate;
use web_push_native::p256::elliptic_curve::sec1::ToSec1Point;

const TEST_HOST: &str = "push.example.com:8080";

#[derive(Clone, Debug)]
struct CapturedPush {
    topic: String,
    content_type: Option<String>,
    content_encoding: Option<String>,
    ttl: Option<String>,
    body: Vec<u8>,
}

struct DeviceKeys {
    push_secret: SecretKey,
    p256dh: String,
    push_auth: Auth,
    auth_b64: String,
    identity_secret: [u8; 32],
    identity_public_b64: String,
}

fn generate_device_keys() -> DeviceKeys {
    let push_secret = SecretKey::generate();
    let p256dh = URL_SAFE_NO_PAD.encode(
        push_secret
            .public_key()
            .as_affine()
            .to_sec1_point(false)
            .as_bytes(),
    );
    let push_auth = Auth::generate();
    let auth_b64 = URL_SAFE_NO_PAD.encode(push_auth);

    let id_sk = SecretKey::generate();
    let identity_secret: [u8; 32] = id_sk.to_bytes().into();
    let identity_public_b64 = URL_SAFE_NO_PAD.encode(
        id_sk
            .public_key()
            .as_affine()
            .to_sec1_point(false)
            .as_bytes(),
    );

    DeviceKeys {
        push_secret,
        p256dh,
        push_auth,
        auth_b64,
        identity_secret,
        identity_public_b64,
    }
}

async fn setup_app() -> (Router, DeviceRepository, SenderTokenRepository) {
    let config = Arc::new(Config {
        listen_addr: "127.0.0.1:0".parse().unwrap(),
        database_url: "sqlite::memory:".to_string(),
        client_ip_source: ClientIpSource::ConnectInfo,
        push_timeout_secs: 5,
        push_max_concurrency: 8,
    });
    let pool = init_pool(&config.database_url).await.expect("init db");
    let repo = DeviceRepository::new(pool.clone());
    let sender_tokens = SenderTokenRepository::new(pool);
    let pusher = Arc::new(Pusher::new(5, 8).expect("pusher"));
    let router = build_router(AppState {
        config,
        repo: repo.clone(),
        sender_tokens: sender_tokens.clone(),
        pusher,
        rate_limiter: Arc::new(PairingRateLimiter::new()),
        nonce_cache: Arc::new(NonceCache::new()),
    });
    (router, repo, sender_tokens)
}

async fn create_sender_token(
    repo: &SenderTokenRepository,
    name: &str,
    allowed_types: Option<&[u32]>,
    expires_in_ms: Option<i64>,
) -> String {
    let raw_token = generate_sender_token().expect("generate sender token");
    let token_hash = hash_sender_token(&raw_token);
    let allowed_json = serialize_allowed_types(allowed_types).expect("serialize allowed types");
    let expires_at = expires_in_ms.map(|delta| Utc::now().timestamp_millis() + delta);
    repo.create(name, &token_hash, allowed_json.as_deref(), expires_at)
        .await
        .expect("insert sender token");
    raw_token
}

async fn create_pairing_code(repo: &DeviceRepository, expires_in_ms: i64, max_attempts: i64) -> String {
    let code = generate_pairing_code().expect("generate code");
    let hash = normalize_and_hash_code(&code).expect("hash code");
    let expires_at = Utc::now().timestamp_millis() + expires_in_ms;
    repo.create_pairing_code(&hash, expires_at, max_attempts)
        .await
        .expect("insert pairing code");
    code
}

fn build_signed_request(
    method: &str,
    path: &str,
    body: Option<Vec<u8>>,
    identity_secret: &[u8; 32],
    key_id: &str,
    client_ip: IpAddr,
    nonce: Option<&str>,
) -> Request<Body> {
    let now = Utc::now().timestamp() as u64;
    let nonce_str = nonce
        .map(ToString::to_string)
        .unwrap_or_else(|| Uuid::new_v4().to_string());
    let (cd, sig_in, sig, _) = sign_request_headers(
        method,
        TEST_HOST,
        path,
        body.as_deref(),
        identity_secret,
        key_id,
        now,
        &nonce_str,
    );

    let mut builder = Request::builder()
        .method(method)
        .uri(path)
        .header(header::HOST, TEST_HOST)
        .header("signature-input", sig_in)
        .header("signature", sig)
        .extension(ConnectInfo(SocketAddr::new(client_ip, 12345)));

    if let Some(digest) = cd {
        builder = builder
            .header("content-digest", digest)
            .header(header::CONTENT_TYPE, "application/json");
    }

    builder
        .body(match body {
            Some(bytes) => Body::from(bytes),
            None => Body::empty(),
        })
        .unwrap()
}

async fn register_device_helper(
    app: &Router,
    repo: &DeviceRepository,
    name: &str,
    endpoint: &str,
    keys: &DeviceKeys,
) -> String {
    let code = create_pairing_code(repo, 300_000, 5).await;
    let body = serde_json::to_vec(&json!({
        "pairing_code": code,
        "name": name,
        "endpoint": endpoint,
        "p256dh": keys.p256dh,
        "auth": keys.auth_b64,
        "identity_public_key": keys.identity_public_b64,
        "distributor": "io.heckel.ntfy"
    }))
    .unwrap();
    let req = build_signed_request(
        "POST",
        "/api/v1/client/devices",
        Some(body),
        &keys.identity_secret,
        PAIRING_KEY_ID,
        IpAddr::V4(Ipv4Addr::new(127, 0, 0, 1)),
        None,
    );
    let res = app.clone().oneshot(req).await.unwrap();
    assert_eq!(res.status(), StatusCode::CREATED);
    json_body(res).await["device_id"]
        .as_str()
        .unwrap()
        .to_string()
}

async fn start_mock_push_server() -> (String, Arc<Mutex<Vec<CapturedPush>>>) {
    let captured = Arc::new(Mutex::new(Vec::<CapturedPush>::new()));
    let app = Router::new()
        .route(
            "/{topic}",
            post(
                |State(store): State<Arc<Mutex<Vec<CapturedPush>>>>,
                 Path(topic): Path<String>,
                 headers: HeaderMap,
                 body: Bytes| async move {
                    let content_type = headers
                        .get(header::CONTENT_TYPE)
                        .and_then(|v| v.to_str().ok())
                        .map(|s| s.to_string());
                    let content_encoding = headers
                        .get(header::CONTENT_ENCODING)
                        .and_then(|v| v.to_str().ok())
                        .map(|s| s.to_string());
                    let ttl = headers
                        .get("ttl")
                        .and_then(|v| v.to_str().ok())
                        .map(|s| s.to_string());
                    store.lock().unwrap().push(CapturedPush {
                        topic,
                        content_type,
                        content_encoding,
                        ttl,
                        body: body.to_vec(),
                    });
                    StatusCode::OK
                },
            ),
        )
        .with_state(Arc::clone(&captured));

    let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let addr = listener.local_addr().unwrap();
    tokio::spawn(async move {
        let _ = axum::serve(listener, app).await;
    });
    (format!("http://{addr}"), captured)
}

async fn json_body(response: axum::response::Response) -> Value {
    let bytes = to_bytes(response.into_body(), usize::MAX).await.unwrap();
    serde_json::from_slice(&bytes).unwrap()
}

#[tokio::test]
async fn ingest_auth_and_health_checks() {
    let (app, _, sender_tokens) = setup_app().await;

    let res = app
        .clone()
        .oneshot(Request::builder().uri("/health").body(Body::empty()).unwrap())
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);

    // Removed client auth verify endpoint -> 404
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .uri("/api/v1/client/auth/verify")
                .body(Body::empty())
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::NOT_FOUND);

    // Missing ingest token -> 401
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({"type":1,"payload":{"title":"t","body":"b"}}).to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);

    // Invalid scheme / empty bearer / unknown token / expired token -> 401
    let expired_token = create_sender_token(&sender_tokens, "expired-job", None, Some(-1_000)).await;
    for auth_header in [
        "Basic abc123".to_string(),
        "Bearer ".to_string(),
        "Bearer ep_st_unknown".to_string(),
        format!("Bearer {expired_token}"),
    ] {
        let res = app
            .clone()
            .oneshot(
                Request::builder()
                    .method("POST")
                    .uri("/api/v1/events")
                    .header(header::AUTHORIZATION, &auth_header)
                    .header(header::CONTENT_TYPE, "application/json")
                    .body(Body::from(
                        json!({"type":1,"payload":{"title":"t","body":"b"}}).to_string(),
                    ))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(
            res.status(),
            StatusCode::UNAUTHORIZED,
            "expected 401 for Authorization: {auth_header}"
        );
    }
}

#[tokio::test]
async fn sender_token_permissions_digest_storage_uniqueness_and_revoke() {
    let (app, _, sender_tokens) = setup_app().await;

    // 1. Default token: never expires, all types allowed, stored only as SHA-512 digest.
    let full_token = create_sender_token(&sender_tokens, "monitor", None, None).await;
    let stored = sender_tokens
        .find_by_hash(&hash_sender_token(&full_token))
        .await
        .unwrap()
        .expect("stored record");
    assert_eq!(stored.token_hash.len(), 128);
    assert_ne!(stored.token_hash, full_token);
    assert!(stored.last_used_at.is_none());
    assert!(sender_tokens.find_by_hash(&full_token).await.unwrap().is_none());

    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {full_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({"type":99,"source":"custom","payload":{"k":"v"}}).to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);

    let after = sender_tokens
        .find_by_hash(&hash_sender_token(&full_token))
        .await
        .unwrap()
        .expect("stored record after use");
    assert!(after.last_used_at.is_some());

    // 2. Duplicate name rejected.
    let dup_hash = hash_sender_token(&generate_sender_token().unwrap());
    let dup_err = sender_tokens
        .create("monitor", &dup_hash, None, None)
        .await
        .expect_err("duplicate name must fail");
    assert_eq!(dup_err.error_type, AppErrorType::Validation);

    // 3. Restricted token: allows [1, 2], forbids 3 (403), rejects type 0 (400).
    let restricted_token =
        create_sender_token(&sender_tokens, "backup-cron", Some(&[1, 2]), Some(3_600_000)).await;
    for allowed_type in [1, 2] {
        let res = app
            .clone()
            .oneshot(
                Request::builder()
                    .method("POST")
                    .uri("/api/v1/events")
                    .header(header::AUTHORIZATION, format!("Bearer {restricted_token}"))
                    .header(header::CONTENT_TYPE, "application/json")
                    .body(Body::from(
                        json!({"type":allowed_type,"payload":{"body":"ok"}}).to_string(),
                    ))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(res.status(), StatusCode::OK);
    }

    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {restricted_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({"type":3,"payload":{"body":"denied"}}).to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::FORBIDDEN);

    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {restricted_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(json!({"type":0,"payload":{}}).to_string()))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::BAD_REQUEST);

    // 4. Revoke invalidates token immediately and frees the name for re-creation.
    let revoked = sender_tokens
        .delete_by_name_or_id("backup-cron")
        .await
        .unwrap()
        .expect("revoked record");
    assert_eq!(revoked.name, "backup-cron");

    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {restricted_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({"type":1,"payload":{"body":"revoked"}}).to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);

    let recreated_token = create_sender_token(&sender_tokens, "backup-cron", None, None).await;
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {recreated_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({"type":3,"payload":{"body":"recreated"}}).to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);
}

#[tokio::test]
async fn pairing_code_single_use_pop_expiration_and_rate_limits() {
    let (app, repo, _) = setup_app().await;
    let keys = generate_device_keys();
    let wrong_keys = generate_device_keys();
    let ip1 = IpAddr::V4(Ipv4Addr::new(10, 1, 0, 1));
    let ip2 = IpAddr::V4(Ipv4Addr::new(10, 1, 0, 2));
    let ip3 = IpAddr::V4(Ipv4Addr::new(10, 1, 0, 3));

    let code = create_pairing_code(&repo, 300_000, 5).await;

    // 1. Bad PoP signature rejected (401) and does NOT consume the code
    let bad_body = serde_json::to_vec(&json!({
        "pairing_code": code,
        "name": "Pixel",
        "endpoint": "https://ntfy.example/topic1",
        "p256dh": keys.p256dh,
        "auth": keys.auth_b64,
        "identity_public_key": keys.identity_public_b64,
    }))
    .unwrap();
    let bad_pop_req = build_signed_request(
        "POST",
        "/api/v1/client/devices",
        Some(bad_body.clone()),
        &wrong_keys.identity_secret,
        PAIRING_KEY_ID,
        ip1,
        None,
    );
    let res = app.clone().oneshot(bad_pop_req).await.unwrap();
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);

    // 2. Valid PoP + valid pairing code succeeds once (201)
    let ok_req = build_signed_request(
        "POST",
        "/api/v1/client/devices",
        Some(bad_body.clone()),
        &keys.identity_secret,
        PAIRING_KEY_ID,
        ip1,
        None,
    );
    let res = app.clone().oneshot(ok_req).await.unwrap();
    assert_eq!(res.status(), StatusCode::CREATED);

    // 3. Reusing the same pairing code fails (401)
    let reuse_req = build_signed_request(
        "POST",
        "/api/v1/client/devices",
        Some(bad_body),
        &keys.identity_secret,
        PAIRING_KEY_ID,
        ip1,
        None,
    );
    let res = app.clone().oneshot(reuse_req).await.unwrap();
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);

    // 4. Expired pairing code fails (401)
    let expired_code = create_pairing_code(&repo, -1_000, 5).await;
    let expired_body = serde_json::to_vec(&json!({
        "pairing_code": expired_code,
        "name": "Pixel",
        "endpoint": "https://ntfy.example/topic1",
        "p256dh": keys.p256dh,
        "auth": keys.auth_b64,
        "identity_public_key": keys.identity_public_b64,
    }))
    .unwrap();
    let res = app
        .clone()
        .oneshot(build_signed_request(
            "POST",
            "/api/v1/client/devices",
            Some(expired_body),
            &keys.identity_secret,
            PAIRING_KEY_ID,
            ip2,
            None,
        ))
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);

    // 5. Failed guesses exhaust max_attempts on active pairing code and lock out IP
    let victim_code = create_pairing_code(&repo, 300_000, 5).await;
    let guess_body = serde_json::to_vec(&json!({
        "pairing_code": "AAAA-BBBB-CCCC-DDDD",
        "name": "Brute",
        "endpoint": "https://ntfy.example/topic-b",
        "p256dh": keys.p256dh,
        "auth": keys.auth_b64,
        "identity_public_key": keys.identity_public_b64,
    }))
    .unwrap();
    for _ in 0..5 {
        let res = app
            .clone()
            .oneshot(build_signed_request(
                "POST",
                "/api/v1/client/devices",
                Some(guess_body.clone()),
                &keys.identity_secret,
                PAIRING_KEY_ID,
                ip3,
                None,
            ))
            .await
            .unwrap();
        assert_eq!(res.status(), StatusCode::UNAUTHORIZED);
    }

    // IP3 is now locked out -> 429
    let res = app
        .clone()
        .oneshot(build_signed_request(
            "POST",
            "/api/v1/client/devices",
            Some(guess_body),
            &keys.identity_secret,
            PAIRING_KEY_ID,
            ip3,
            None,
        ))
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::TOO_MANY_REQUESTS);

    // Even from a fresh IP, victim_code was invalidated after 5 failed attempts -> 401
    let ip4 = IpAddr::V4(Ipv4Addr::new(10, 1, 0, 4));
    let victim_body = serde_json::to_vec(&json!({
        "pairing_code": victim_code,
        "name": "Victim",
        "endpoint": "https://ntfy.example/topic-v",
        "p256dh": keys.p256dh,
        "auth": keys.auth_b64,
        "identity_public_key": keys.identity_public_b64,
    }))
    .unwrap();
    let res = app
        .clone()
        .oneshot(build_signed_request(
            "POST",
            "/api/v1/client/devices",
            Some(victim_body),
            &keys.identity_secret,
            PAIRING_KEY_ID,
            ip4,
            None,
        ))
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);
}

#[tokio::test]
async fn device_crud_and_cross_device_isolation() {
    let (app, repo, _) = setup_app().await;
    let keys_a = generate_device_keys();
    let keys_b = generate_device_keys();
    let keys_a_new = generate_device_keys();
    let ip = IpAddr::V4(Ipv4Addr::new(127, 0, 0, 1));

    let dev_a = register_device_helper(&app, &repo, "DeviceA", "https://ntfy.example/a", &keys_a).await;
    let _dev_b = register_device_helper(&app, &repo, "DeviceB", "https://ntfy.example/b", &keys_b).await;

    // Cross-device attack: Device B signs a request targeting Device A -> 403
    let cross_req = build_signed_request(
        "GET",
        &format!("/api/v1/client/devices/{dev_a}"),
        None,
        &keys_b.identity_secret,
        "other-device",
        ip,
        None,
    );
    let res = app.clone().oneshot(cross_req).await.unwrap();
    assert_eq!(res.status(), StatusCode::FORBIDDEN);

    // Cross-device impersonation: Device B claims Device A's keyid -> 401
    let impersonate_req = build_signed_request(
        "GET",
        &format!("/api/v1/client/devices/{dev_a}"),
        None,
        &keys_b.identity_secret,
        &dev_a,
        ip,
        None,
    );
    let res = app.clone().oneshot(impersonate_req).await.unwrap();
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);

    // Valid GET by Device A + replay rejection
    let get_req_1 = build_signed_request(
        "GET",
        &format!("/api/v1/client/devices/{dev_a}"),
        None,
        &keys_a.identity_secret,
        &dev_a,
        ip,
        Some("fixed-nonce-1"),
    );
    let res = app.clone().oneshot(get_req_1).await.unwrap();
    assert_eq!(res.status(), StatusCode::OK);

    let replay_req = build_signed_request(
        "GET",
        &format!("/api/v1/client/devices/{dev_a}"),
        None,
        &keys_a.identity_secret,
        &dev_a,
        ip,
        Some("fixed-nonce-1"),
    );
    let res = app.clone().oneshot(replay_req).await.unwrap();
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);

    // Tampered PATCH body -> 401
    let signed_patch = serde_json::to_vec(&json!({ "enabled": false })).unwrap();
    let (cd, sig_in, sig, _) = sign_request_headers(
        "PATCH",
        TEST_HOST,
        &format!("/api/v1/client/devices/{dev_a}"),
        Some(&signed_patch),
        &keys_a.identity_secret,
        &dev_a,
        Utc::now().timestamp() as u64,
        "nonce-tamper",
    );
    let tampered_req = Request::builder()
        .method("PATCH")
        .uri(format!("/api/v1/client/devices/{dev_a}"))
        .header(header::HOST, TEST_HOST)
        .header("content-digest", cd.unwrap())
        .header("signature-input", sig_in)
        .header("signature", sig)
        .header(header::CONTENT_TYPE, "application/json")
        .body(Body::from(json!({ "enabled": true }).to_string()))
        .unwrap();
    let res = app.clone().oneshot(tampered_req).await.unwrap();
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);

    // PATCH only p256dh -> 400
    let single_key_body = serde_json::to_vec(&json!({ "p256dh": keys_a_new.p256dh })).unwrap();
    let res = app
        .clone()
        .oneshot(build_signed_request(
            "PATCH",
            &format!("/api/v1/client/devices/{dev_a}"),
            Some(single_key_body),
            &keys_a.identity_secret,
            &dev_a,
            ip,
            None,
        ))
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::BAD_REQUEST);

    // Valid PATCH disable + new endpoint + paired keys -> 200
    let patch_body = serde_json::to_vec(&json!({
        "enabled": false,
        "endpoint": "https://ntfy.example/a2",
        "p256dh": keys_a_new.p256dh,
        "auth": keys_a_new.auth_b64
    }))
    .unwrap();
    let res = app
        .clone()
        .oneshot(build_signed_request(
            "PATCH",
            &format!("/api/v1/client/devices/{dev_a}"),
            Some(patch_body),
            &keys_a.identity_secret,
            &dev_a,
            ip,
            None,
        ))
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);
    let updated = json_body(res).await;
    assert_eq!(updated["enabled"], false);
    assert_eq!(updated["endpoint"], "https://ntfy.example/a2");

    // Delete by Device A -> 204
    let res = app
        .clone()
        .oneshot(build_signed_request(
            "DELETE",
            &format!("/api/v1/client/devices/{dev_a}"),
            None,
            &keys_a.identity_secret,
            &dev_a,
            ip,
            None,
        ))
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::NO_CONTENT);

    // GET after delete -> 404
    let res = app
        .clone()
        .oneshot(build_signed_request(
            "GET",
            &format!("/api/v1/client/devices/{dev_a}"),
            None,
            &keys_a.identity_secret,
            &dev_a,
            ip,
            None,
        ))
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::NOT_FOUND);
}

#[tokio::test]
async fn broadcast_encrypts_per_device_and_skips_disabled() {
    let (app, repo, sender_tokens) = setup_app().await;
    let ingest_token = create_sender_token(&sender_tokens, "ci-sender", None, None).await;
    let (mock_base, captured) = start_mock_push_server().await;

    let k1 = generate_device_keys();
    let k2 = generate_device_keys();
    let k3 = generate_device_keys();

    let _id1 = register_device_helper(&app, &repo, "dev1", &format!("{mock_base}/t1"), &k1).await;
    let _id2 = register_device_helper(&app, &repo, "dev2", &format!("{mock_base}/t2"), &k2).await;
    let id3 = register_device_helper(&app, &repo, "dev3", &format!("{mock_base}/t3"), &k3).await;

    // Disable dev3 using dev3's identity signature
    let disable_body = serde_json::to_vec(&json!({ "enabled": false })).unwrap();
    let res = app
        .clone()
        .oneshot(build_signed_request(
            "PATCH",
            &format!("/api/v1/client/devices/{id3}"),
            Some(disable_body),
            &k3.identity_secret,
            &id3,
            IpAddr::V4(Ipv4Addr::new(127, 0, 0, 1)),
            None,
        ))
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);

    // Broadcast event
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {ingest_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({
                        "id": "upstream-ignored-id",
                        "timestamp": 123,
                        "type": 1,
                        "source": "ci",
                        "payload": {
                            "title": "Build passed",
                            "body": "Pipeline #42 finished"
                        }
                    })
                    .to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);
    let summary = json_body(res).await;
    assert_eq!(summary["total_devices"], 2);
    assert_eq!(summary["succeeded"], 2);
    assert_eq!(summary["failed"], 0);

    let pushes = captured.lock().unwrap().clone();
    assert_eq!(pushes.len(), 2);

    let p1 = pushes.iter().find(|p| p.topic == "t1").expect("t1 received");
    let p2 = pushes.iter().find(|p| p.topic == "t2").expect("t2 received");
    assert!(pushes.iter().all(|p| p.topic != "t3"));

    assert_eq!(p1.content_type.as_deref(), Some("application/octet-stream"));
    assert_eq!(p1.content_encoding.as_deref(), Some("aes128gcm"));
    assert!(p1.ttl.is_some());
    assert_eq!(p2.content_type.as_deref(), Some("application/octet-stream"));
    assert_eq!(p2.content_encoding.as_deref(), Some("aes128gcm"));
    assert!(p2.ttl.is_some());
    assert_ne!(p1.body, p2.body);

    let (fmt1, env1) =
        decode_envelope(&decrypt_payload(&p1.body, &k1.push_secret, &k1.push_auth).unwrap()).unwrap();
    let (fmt2, env2) =
        decode_envelope(&decrypt_payload(&p2.body, &k2.push_secret, &k2.push_auth).unwrap()).unwrap();

    assert_eq!(fmt1, PayloadFormat::Json);
    assert_eq!(fmt2, PayloadFormat::Json);
    assert_eq!(env1, env2);
    assert_ne!(env1.id, "upstream-ignored-id");
    assert_eq!(
        Uuid::parse_str(&env1.id).unwrap().get_version(),
        Some(uuid::Version::SortRand)
    );
    assert!(env1.timestamp > 1_700_000_000_000);
    assert_eq!(env1.source.as_deref(), Some("ci"));
    assert_eq!(env1.kind, 1);
    assert_eq!(
        env1.payload,
        serde_json::from_value(json!({
            "title": "Build passed",
            "body": "Pipeline #42 finished"
        }))
        .unwrap()
    );
    assert!(decrypt_payload(&p1.body, &k2.push_secret, &k2.push_auth).is_err());
}

#[tokio::test]
async fn broadcast_large_backup_report_uses_brotli_and_passes_payload_verbatim() {
    let (app, repo, sender_tokens) = setup_app().await;
    let ingest_token = create_sender_token(&sender_tokens, "backup-sender", None, None).await;
    let (mock_base, captured) = start_mock_push_server().await;
    let keys = generate_device_keys();

    let _id = register_device_helper(&app, &repo, "pixel", &format!("{mock_base}/backup-topic"), &keys).await;

    let tasks: Vec<Value> = (0..10)
        .map(|i| {
            json!({
                "name": format!("task-{i:02}"),
                "status": if i == 1 { 1 } else if i == 2 { 2 } else { 0 },
                "duration_secs": 3 + i,
                "message": "backup status message"
            })
        })
        .collect();
    let payload_obj = json!({
        "status": 1,
        "host": " server-01 ",
        "started_at": 1735264800,
        "duration_secs": 20,
        "message": "  ",
        "tasks": tasks
    });

    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {ingest_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({
                        "type": 2,
                        "source": " backup-cron ",
                        "payload": payload_obj
                    })
                    .to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);
    let summary = json_body(res).await;
    assert_eq!(summary["total_devices"], 1);
    assert_eq!(summary["succeeded"], 1);

    let pushes = captured.lock().unwrap().clone();
    assert_eq!(pushes.len(), 1);
    assert_eq!(pushes[0].content_encoding.as_deref(), Some("aes128gcm"));
    let (fmt, env) =
        decode_envelope(&decrypt_payload(&pushes[0].body, &keys.push_secret, &keys.push_auth).unwrap())
            .unwrap();
    assert_eq!(fmt, PayloadFormat::BrotliJson);
    assert_eq!(env.source.as_deref(), Some("backup-cron"));
    assert_eq!(env.kind, 2);
    // Gateway passes payload through verbatim without trimming or modifying fields.
    assert_eq!(Value::Object(env.payload), payload_obj);
}

#[tokio::test]
async fn gateway_passes_unknown_type_verbatim_and_rejects_invalid_or_oversized_events() {
    let (app, repo, sender_tokens) = setup_app().await;
    let ingest_token = create_sender_token(&sender_tokens, "test-sender", None, None).await;
    let (mock_base, captured) = start_mock_push_server().await;
    let keys = generate_device_keys();
    let _id = register_device_helper(&app, &repo, "dev", &format!("{mock_base}/u"), &keys).await;

    // Unknown future event type passes through verbatim.
    let custom_payload = json!({ "nested": { "flag": true }, "items": [1, 2, 3] });
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {ingest_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({
                        "type": 99,
                        "source": "   ",
                        "payload": custom_payload
                    })
                    .to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);
    let pushes = captured.lock().unwrap().clone();
    assert_eq!(pushes.len(), 1);
    let (_, env) =
        decode_envelope(&decrypt_payload(&pushes[0].body, &keys.push_secret, &keys.push_auth).unwrap())
            .unwrap();
    assert_eq!(env.kind, 99);
    assert!(env.source.is_none());
    assert_eq!(Value::Object(env.payload), custom_payload);

    // type = 0 -> 400 Bad Request
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {ingest_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(json!({ "type": 0, "payload": {} }).to_string()))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::BAD_REQUEST);

    // Non-integer type / non-object payload -> 422 Unprocessable Entity
    for bad in [
        json!({ "type": "plain_text", "payload": {} }),
        json!({ "type": 1, "payload": "not an object" }),
        json!({ "type": 1, "payload": [1, 2, 3] }),
    ] {
        let res = app
            .clone()
            .oneshot(
                Request::builder()
                    .method("POST")
                    .uri("/api/v1/events")
                    .header(header::AUTHORIZATION, format!("Bearer {ingest_token}"))
                    .header(header::CONTENT_TYPE, "application/json")
                    .body(Body::from(bad.to_string()))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(res.status(), StatusCode::UNPROCESSABLE_ENTITY, "bad: {bad}");
    }

    // Oversized incompressible payload -> 413 Payload Too Large and no push sent
    let mut state: u64 = 0x9E37_79B9_7F4A_7C15;
    let hex = b"0123456789abcdef";
    let mut noise = String::with_capacity(12_000);
    for _ in 0..12_000 {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        noise.push(hex[(state & 0x0f) as usize] as char);
    }
    let count_before = captured.lock().unwrap().len();
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {ingest_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({ "type": 1, "payload": { "body": noise } }).to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::PAYLOAD_TOO_LARGE);
    assert_eq!(captured.lock().unwrap().len(), count_before);

    // Highly compressible event between 64 KiB and 128 KiB -> 200 OK and delivered
    let medium_body = "a".repeat(80 * 1024);
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {ingest_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({ "type": 1, "payload": { "body": medium_body } }).to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);
    let pushes = captured.lock().unwrap().clone();
    assert_eq!(pushes.len(), count_before + 1);
    let (fmt, env) = decode_envelope(
        &decrypt_payload(&pushes.last().unwrap().body, &keys.push_secret, &keys.push_auth).unwrap(),
    )
    .unwrap();
    assert_eq!(fmt, PayloadFormat::BrotliJson);
    assert_eq!(env.payload["body"], medium_body);

    // Compressible event > 128 KiB serialized JSON (under 256 KiB body limit) -> 413 Payload Too Large
    let count_before_140k = captured.lock().unwrap().len();
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {ingest_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({ "type": 1, "payload": { "body": "a".repeat(140 * 1024) } }).to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::PAYLOAD_TOO_LARGE);
    assert_eq!(captured.lock().unwrap().len(), count_before_140k);

    // Request body > 256 KiB DefaultBodyLimit -> 413 Payload Too Large
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {ingest_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({ "type": 1, "payload": { "body": "a".repeat(270 * 1024) } }).to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::PAYLOAD_TOO_LARGE);
    assert_eq!(captured.lock().unwrap().len(), count_before_140k);
}

#[tokio::test]
async fn push_disables_redirects_and_sanitizes_failure_responses() {
    use std::sync::atomic::{AtomicUsize, Ordering};

    let (app, repo, sender_tokens) = setup_app().await;
    let ingest_token = create_sender_token(&sender_tokens, "redirect-test", None, None).await;

    let target_hits = Arc::new(AtomicUsize::new(0));
    let target_hits_clone = Arc::clone(&target_hits);

    let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let mock_addr = listener.local_addr().unwrap();
    let mock_base = format!("http://{mock_addr}");
    let redirect_target = format!("{mock_base}/target");

    let mock_router = Router::new()
        .route(
            "/redirect",
            post(move || {
                let loc = redirect_target.clone();
                async move {
                    (
                        StatusCode::FOUND,
                        [(header::LOCATION, loc)],
                        Body::empty(),
                    )
                }
            }),
        )
        .route(
            "/target",
            post(move || {
                let hits = Arc::clone(&target_hits_clone);
                async move {
                    hits.fetch_add(1, Ordering::SeqCst);
                    StatusCode::OK
                }
            }),
        )
        .route("/fail", post(|| async { StatusCode::INTERNAL_SERVER_ERROR }));

    tokio::spawn(async move {
        let _ = axum::serve(listener, mock_router).await;
    });

    // Reserve and drop a listener to produce a guaranteed connection-refused error.
    let closed_listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let closed_addr = closed_listener.local_addr().unwrap();
    drop(closed_listener);

    let k1 = generate_device_keys();
    let k2 = generate_device_keys();
    let k3 = generate_device_keys();
    let _id1 = register_device_helper(&app, &repo, "redir", &format!("{mock_base}/redirect"), &k1).await;
    let _id2 = register_device_helper(&app, &repo, "fail500", &format!("{mock_base}/fail"), &k2).await;
    let _id3 = register_device_helper(
        &app,
        &repo,
        "connref",
        &format!("http://{closed_addr}/secret-endpoint-token-xyz"),
        &k3,
    )
    .await;

    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {ingest_token}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({ "type": 1, "payload": { "body": "ping" } }).to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);
    let summary = json_body(res).await;
    let raw_summary = summary.to_string();

    assert_eq!(summary["total_devices"], 3);
    assert_eq!(summary["succeeded"], 0);
    assert_eq!(summary["failed"], 3);
    assert_eq!(target_hits.load(Ordering::SeqCst), 0);
    assert!(!raw_summary.contains("secret-endpoint-token-xyz"));
    assert!(!raw_summary.contains("http://"));

    let results = summary["results"].as_array().expect("results array");
    assert_eq!(results.len(), 3);
    for entry in results {
        let obj = entry.as_object().expect("result object");
        assert_eq!(obj.len(), 2, "unexpected fields in result: {entry}");
        assert!(obj.contains_key("device_id"));
        assert_eq!(obj.get("ok"), Some(&Value::Bool(false)));
    }
}
