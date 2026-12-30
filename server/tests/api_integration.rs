use axum::body::{Body, Bytes};
use axum::extract::{Path, State};
use axum::routing::post;
use axum::{Router, body::to_bytes};
use base64::Engine;
use base64::engine::general_purpose::URL_SAFE_NO_PAD;
use event_push_server::config::Config;
use event_push_server::crypto::decrypt_payload;
use event_push_server::db::{DeviceRepository, init_pool};
use event_push_server::models::{
    BackupStatus, BackupTask, BackupTaskStatus, EventEnvelope, EventPayload,
};
use event_push_server::pusher::Pusher;
use event_push_server::routes::{AppState, build_router};
use http::{HeaderMap, Request, StatusCode, header};
use serde_json::{Value, json};
use std::sync::{Arc, Mutex};
use tokio::net::TcpListener;
use tower::ServiceExt;
use web_push_native::Auth;
use web_push_native::p256::SecretKey;
use web_push_native::p256::elliptic_curve::Generate;
use web_push_native::p256::elliptic_curve::sec1::ToSec1Point;

const CLIENT_TOKEN: &str = "test-client-token";
const INGEST_TOKEN: &str = "test-ingest-token";

#[derive(Clone, Debug)]
struct CapturedPush {
    topic: String,
    content_type: Option<String>,
    content_encoding: Option<String>,
    ttl: Option<String>,
    body: Vec<u8>,
}

fn generate_device_keys() -> (SecretKey, String, Auth, String) {
    let secret = SecretKey::generate();
    let p256dh = URL_SAFE_NO_PAD.encode(secret.public_key().as_affine().to_sec1_point(false).as_bytes());
    let auth = Auth::generate();
    let auth_b64 = URL_SAFE_NO_PAD.encode(auth);
    (secret, p256dh, auth, auth_b64)
}

async fn setup_app() -> Router {
    let config = Arc::new(Config {
        listen_addr: "127.0.0.1:0".parse().unwrap(),
        database_url: "sqlite::memory:".to_string(),
        client_token: CLIENT_TOKEN.to_string(),
        ingest_token: INGEST_TOKEN.to_string(),
        push_timeout_secs: 5,
        push_max_concurrency: 8,
    });
    let pool = init_pool(&config.database_url).await.expect("init db");
    let repo = DeviceRepository::new(pool);
    let pusher = Arc::new(Pusher::new(5, 8).expect("pusher"));
    build_router(AppState {
        config,
        repo,
        pusher,
    })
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
async fn token_isolation_and_auth_checks() {
    let app = setup_app().await;

    // Missing token -> 401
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
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);

    // Valid client token -> 200
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .uri("/api/v1/client/auth/verify")
                .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                .body(Body::empty())
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);

    // Ingest token rejected on client route -> 401
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .uri("/api/v1/client/auth/verify")
                .header(header::AUTHORIZATION, format!("Bearer {INGEST_TOKEN}"))
                .body(Body::empty())
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);

    // Client token rejected on ingest route -> 401
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({"type":"plain_text","payload":{"title":"t","body":"b"}}).to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::UNAUTHORIZED);
}

#[tokio::test]
async fn device_crud_lifecycle() {
    let app = setup_app().await;
    let (_secret, p256dh, _auth, auth_b64) = generate_device_keys();
    let (_secret2, p256dh2, _auth2, auth_b64_2) = generate_device_keys();

    // Create
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/client/devices")
                .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({
                        "name": "Pixel",
                        "endpoint": "https://ntfy.example/topic1",
                        "p256dh": p256dh,
                        "auth": auth_b64,
                        "distributor": "io.heckel.ntfy"
                    })
                    .to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::CREATED);
    let created = json_body(res).await;
    let device_id = created["device_id"].as_str().unwrap().to_string();
    assert_eq!(created["enabled"], true);

    // Patch only p256dh -> 400
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("PATCH")
                .uri(format!("/api/v1/client/devices/{device_id}"))
                .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(json!({ "p256dh": p256dh2 }).to_string()))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::BAD_REQUEST);

    // Patch only auth -> 400
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("PATCH")
                .uri(format!("/api/v1/client/devices/{device_id}"))
                .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(json!({ "auth": auth_b64_2 }).to_string()))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::BAD_REQUEST);

    // Patch disable + new endpoint + paired keys -> 200
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("PATCH")
                .uri(format!("/api/v1/client/devices/{device_id}"))
                .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({
                        "enabled": false,
                        "endpoint": "https://ntfy.example/topic2",
                        "p256dh": p256dh2,
                        "auth": auth_b64_2
                    })
                    .to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);
    let updated = json_body(res).await;
    assert_eq!(updated["enabled"], false);
    assert_eq!(updated["endpoint"], "https://ntfy.example/topic2");

    // Get reflects update
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .uri(format!("/api/v1/client/devices/{device_id}"))
                .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                .body(Body::empty())
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::OK);
    assert_eq!(json_body(res).await["enabled"], false);

    // Delete
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("DELETE")
                .uri(format!("/api/v1/client/devices/{device_id}"))
                .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                .body(Body::empty())
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::NO_CONTENT);

    // Get after delete -> 404
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .uri(format!("/api/v1/client/devices/{device_id}"))
                .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                .body(Body::empty())
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::NOT_FOUND);
    assert_eq!(json_body(res).await["error"], "NotFound");
}

#[tokio::test]
async fn broadcast_encrypts_per_device_and_skips_disabled() {
    let app = setup_app().await;
    let (mock_base, captured) = start_mock_push_server().await;

    let (secret1, p256dh1, auth1, auth1_b64) = generate_device_keys();
    let (secret2, p256dh2, auth2, auth2_b64) = generate_device_keys();
    let (_secret3, p256dh3, _auth3, auth3_b64) = generate_device_keys();

    let mut ids = Vec::new();
    for (name, topic, p256dh, auth_b64) in [
        ("dev1", "t1", p256dh1, auth1_b64),
        ("dev2", "t2", p256dh2, auth2_b64),
        ("dev3", "t3", p256dh3, auth3_b64),
    ] {
        let res = app
            .clone()
            .oneshot(
                Request::builder()
                    .method("POST")
                    .uri("/api/v1/client/devices")
                    .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                    .header(header::CONTENT_TYPE, "application/json")
                    .body(Body::from(
                        json!({
                            "name": name,
                            "endpoint": format!("{mock_base}/{topic}"),
                            "p256dh": p256dh,
                            "auth": auth_b64,
                        })
                        .to_string(),
                    ))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(res.status(), StatusCode::CREATED);
        ids.push(json_body(res).await["device_id"].as_str().unwrap().to_string());
    }

    // Disable dev3
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("PATCH")
                .uri(format!("/api/v1/client/devices/{}", ids[2]))
                .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(json!({ "enabled": false }).to_string()))
                .unwrap(),
        )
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
                .header(header::AUTHORIZATION, format!("Bearer {INGEST_TOKEN}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({
                        "type": "plain_text",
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

    let env1: EventEnvelope =
        serde_json::from_slice(&decrypt_payload(&p1.body, &secret1, &auth1).unwrap()).unwrap();
    let env2: EventEnvelope =
        serde_json::from_slice(&decrypt_payload(&p2.body, &secret2, &auth2).unwrap()).unwrap();

    assert_eq!(env1, env2);
    assert_eq!(env1.v, 1);
    assert_eq!(env1.source.as_deref(), Some("ci"));
    assert!(decrypt_payload(&p1.body, &secret2, &auth2).is_err());
}

#[tokio::test]
async fn broadcast_backup_report_and_auto_computes_duration() {
    let app = setup_app().await;
    let (mock_base, captured) = start_mock_push_server().await;
    let (secret, p256dh, auth, auth_b64) = generate_device_keys();

    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/client/devices")
                .header(header::AUTHORIZATION, format!("Bearer {CLIENT_TOKEN}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({
                        "name": "pixel",
                        "endpoint": format!("{mock_base}/backup-topic"),
                        "p256dh": p256dh,
                        "auth": auth_b64,
                    })
                    .to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert_eq!(res.status(), StatusCode::CREATED);

    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {INGEST_TOKEN}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({
                        "type": "backup_report",
                        "source": "backup-cron",
                        "payload": {
                            "status": "failed",
                            "host": " server-01 ",
                            "started_at": 1735264800,
                            "finished_at": 1735264820,
                            "message": "  ",
                            "tasks": [
                                { "name": "database", "status": "success", "duration_secs": 3 },
                                { "name": "files", "status": "failed", "duration_secs": 15, "message": " exit=1 " },
                                { "name": "config", "status": "skipped", "message": "disabled" }
                            ]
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
    assert_eq!(summary["total_devices"], 1);
    assert_eq!(summary["succeeded"], 1);

    let pushes = captured.lock().unwrap().clone();
    assert_eq!(pushes.len(), 1);
    assert_eq!(pushes[0].content_encoding.as_deref(), Some("aes128gcm"));
    let env: EventEnvelope =
        serde_json::from_slice(&decrypt_payload(&pushes[0].body, &secret, &auth).unwrap()).unwrap();
    assert_eq!(env.source.as_deref(), Some("backup-cron"));
    assert_eq!(
        env.payload,
        EventPayload::BackupReport {
            status: BackupStatus::Failed,
            host: "server-01".to_string(),
            started_at: Some(1735264800),
            finished_at: Some(1735264820),
            duration_secs: Some(20),
            message: None,
            tasks: vec![
                BackupTask {
                    name: "database".to_string(),
                    status: BackupTaskStatus::Success,
                    duration_secs: Some(3),
                    message: None,
                },
                BackupTask {
                    name: "files".to_string(),
                    status: BackupTaskStatus::Failed,
                    duration_secs: Some(15),
                    message: Some("exit=1".to_string()),
                },
                BackupTask {
                    name: "config".to_string(),
                    status: BackupTaskStatus::Skipped,
                    duration_secs: None,
                    message: Some("disabled".to_string()),
                },
            ],
        }
    );
}

#[tokio::test]
async fn backup_report_validation_rejects_invalid_payloads() {
    let app = setup_app().await;

    let validation_cases = vec![
        json!({
            "type": "backup_report",
            "payload": { "status": "success", "host": "   " }
        }),
        json!({
            "type": "backup_report",
            "payload": {
                "status": "success",
                "host": "server-01",
                "tasks": [{ "name": " ", "status": "success" }]
            }
        }),
        json!({
            "type": "backup_report",
            "payload": {
                "status": "success",
                "host": "server-01",
                "started_at": 100,
                "finished_at": 90
            }
        }),
        json!({
            "type": "backup_report",
            "payload": {
                "status": "success",
                "host": "server-01",
                "started_at": -1
            }
        }),
    ];

    for payload in validation_cases {
        let res = app
            .clone()
            .oneshot(
                Request::builder()
                    .method("POST")
                    .uri("/api/v1/events")
                    .header(header::AUTHORIZATION, format!("Bearer {INGEST_TOKEN}"))
                    .header(header::CONTENT_TYPE, "application/json")
                    .body(Body::from(payload.to_string()))
                    .unwrap(),
            )
            .await
            .unwrap();
        assert_eq!(res.status(), StatusCode::BAD_REQUEST, "payload: {payload}");
    }

    // Unknown status enum rejected during JSON deserialization
    let res = app
        .clone()
        .oneshot(
            Request::builder()
                .method("POST")
                .uri("/api/v1/events")
                .header(header::AUTHORIZATION, format!("Bearer {INGEST_TOKEN}"))
                .header(header::CONTENT_TYPE, "application/json")
                .body(Body::from(
                    json!({
                        "type": "backup_report",
                        "payload": {
                            "status": "unknown_status",
                            "host": "server-01"
                        }
                    })
                    .to_string(),
                ))
                .unwrap(),
        )
        .await
        .unwrap();
    assert!(res.status().is_client_error());
}
