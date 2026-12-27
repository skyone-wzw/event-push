use crate::crypto::{decode_aes_key, encrypt_payload};
use crate::db::{DeviceRecord, DeviceRepository};
use crate::error::{AppErrorResultExt, AppErrorType, AppResult};
use crate::models::{BroadcastResponse, DeviceDeliveryResult, EventEnvelope};
use futures::stream::{self, StreamExt};
use reqwest::Client;
use std::time::Duration;
use tracing::{info, warn};

const NTFY_TEXT_LIMIT_BYTES: usize = 4096;

#[derive(Clone)]
pub struct Pusher {
    client: Client,
    max_concurrency: usize,
}

impl Pusher {
    pub fn new(timeout_secs: u64, max_concurrency: usize) -> anyhow::Result<Self> {
        crate::init_rustls_crypto_provider();
        let client = Client::builder()
            .timeout(Duration::from_secs(timeout_secs))
            .build()?;
        Ok(Self {
            client,
            max_concurrency,
        })
    }

    pub async fn broadcast(
        &self,
        repo: &DeviceRepository,
        envelope: &EventEnvelope,
    ) -> AppResult<BroadcastResponse> {
        let plaintext = serde_json::to_vec(envelope)
            .with_app_error(AppErrorType::Internal, "failed to serialize event")?;

        let devices = repo.list_enabled().await?;
        let total_devices = devices.len();

        let results: Vec<DeviceDeliveryResult> = stream::iter(devices)
            .map(|device| {
                let client = self.client.clone();
                let repo = repo.clone();
                let plaintext = plaintext.clone();
                async move { deliver_to_device(&client, &repo, &device, &plaintext).await }
            })
            .buffer_unordered(self.max_concurrency)
            .collect()
            .await;

        let succeeded = results.iter().filter(|r| r.ok).count();
        let failed = total_devices - succeeded;

        info!(
            event_id = %envelope.id,
            total_devices,
            succeeded,
            failed,
            "event broadcast finished"
        );

        Ok(BroadcastResponse {
            event_id: envelope.id.clone(),
            total_devices,
            succeeded,
            failed,
            results,
        })
    }
}

async fn deliver_to_device(
    client: &Client,
    repo: &DeviceRepository,
    device: &DeviceRecord,
    plaintext: &[u8],
) -> DeviceDeliveryResult {
    let key = match decode_aes_key(&device.aes_key_b64) {
        Ok(k) => k,
        Err(err) => {
            repo.record_push_result(&device.id, "invalid_key").await;
            return DeviceDeliveryResult {
                device_id: device.id.clone(),
                ok: false,
                status_code: None,
                error: Some(err.client_message.unwrap_or_else(|| "invalid key".into())),
            };
        }
    };

    let wire_body = match encrypt_payload(plaintext, &key) {
        Ok(body) => body,
        Err(err) => {
            repo.record_push_result(&device.id, "encrypt_error").await;
            return DeviceDeliveryResult {
                device_id: device.id.clone(),
                ok: false,
                status_code: None,
                error: Some(err.client_message.unwrap_or_else(|| "encrypt error".into())),
            };
        }
    };

    if wire_body.len() > NTFY_TEXT_LIMIT_BYTES {
        warn!(
            device_id = %device.id,
            size_bytes = wire_body.len(),
            "encrypted payload exceeds 4096 bytes"
        );
    }

    match client
        .post(&device.endpoint)
        .header(http::header::CONTENT_TYPE, "text/plain; charset=utf-8")
        .body(wire_body)
        .send()
        .await
    {
        Ok(response) => {
            let status = response.status();
            if status.is_success() {
                repo.record_push_result(&device.id, &format!("ok:{}", status.as_u16()))
                    .await;
                DeviceDeliveryResult {
                    device_id: device.id.clone(),
                    ok: true,
                    status_code: Some(status.as_u16()),
                    error: None,
                }
            } else {
                let status_label = format!("http:{}", status.as_u16());
                repo.record_push_result(&device.id, &status_label).await;
                warn!(
                    device_id = %device.id,
                    status = status.as_u16(),
                    "push endpoint returned non-success status"
                );
                DeviceDeliveryResult {
                    device_id: device.id.clone(),
                    ok: false,
                    status_code: Some(status.as_u16()),
                    error: Some(format!("endpoint returned HTTP {}", status.as_u16())),
                }
            }
        }
        Err(err) => {
            let reason = if err.is_timeout() {
                "timeout".to_string()
            } else {
                "network_error".to_string()
            };
            repo.record_push_result(&device.id, &reason).await;
            warn!(device_id = %device.id, error = %err, "failed to push to endpoint");
            DeviceDeliveryResult {
                device_id: device.id.clone(),
                ok: false,
                status_code: None,
                error: Some(err.to_string()),
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn installs_ring_crypto_provider() {
        let _pusher = Pusher::new(5, 4).expect("build pusher with ring provider");
        assert!(rustls::crypto::CryptoProvider::get_default().is_some());
    }
}
