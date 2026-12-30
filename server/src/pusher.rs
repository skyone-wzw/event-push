// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use crate::crypto::{
    WEB_PUSH_MAX_PAYLOAD_BYTES, build_web_push_request, decode_auth, decode_p256dh,
};
use crate::db::{DeviceRecord, DeviceRepository};
use crate::error::AppResult;
use crate::frame::encode_envelope;
use crate::models::{BroadcastResponse, DeviceDeliveryResult, EventEnvelope};
use futures::stream::{self, StreamExt};
use reqwest::Client;
use std::time::Duration;
use tracing::{info, warn};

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
            .redirect(reqwest::redirect::Policy::none())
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
        let plaintext = encode_envelope(envelope)?;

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
    let p256dh = match decode_p256dh(&device.p256dh) {
        Ok(k) => k,
        Err(_) => {
            repo.record_push_result(&device.id, "invalid_key").await;
            warn!(device_id = %device.id, "device push key is invalid");
            return DeviceDeliveryResult {
                device_id: device.id.clone(),
                ok: false,
            };
        }
    };

    let auth = match decode_auth(&device.auth) {
        Ok(a) => a,
        Err(_) => {
            repo.record_push_result(&device.id, "invalid_key").await;
            warn!(device_id = %device.id, "device push auth secret is invalid");
            return DeviceDeliveryResult {
                device_id: device.id.clone(),
                ok: false,
            };
        }
    };

    let http_req = match build_web_push_request(&device.endpoint, &p256dh, &auth, plaintext) {
        Ok(req) => req,
        Err(_) => {
            repo.record_push_result(&device.id, "encrypt_error").await;
            warn!(device_id = %device.id, "failed to encrypt push payload");
            return DeviceDeliveryResult {
                device_id: device.id.clone(),
                ok: false,
            };
        }
    };

    if http_req.body().len() > WEB_PUSH_MAX_PAYLOAD_BYTES {
        warn!(
            device_id = %device.id,
            size_bytes = http_req.body().len(),
            "encrypted payload exceeds 4096 bytes"
        );
    }

    let request = match reqwest::Request::try_from(http_req) {
        Ok(req) => req,
        Err(err) => {
            repo.record_push_result(&device.id, "invalid_request").await;
            warn!(
                device_id = %device.id,
                error = %err.without_url(),
                "failed to construct push request"
            );
            return DeviceDeliveryResult {
                device_id: device.id.clone(),
                ok: false,
            };
        }
    };

    match client.execute(request).await {
        Ok(response) => {
            let status = response.status();
            if status.is_success() {
                repo.record_push_result(&device.id, &format!("ok:{}", status.as_u16()))
                    .await;
                DeviceDeliveryResult {
                    device_id: device.id.clone(),
                    ok: true,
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
            warn!(
                device_id = %device.id,
                reason = %reason,
                error = %err.without_url(),
                "failed to push to endpoint"
            );
            DeviceDeliveryResult {
                device_id: device.id.clone(),
                ok: false,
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
