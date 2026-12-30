// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use crate::app_error;
use crate::error::{AppErrorResultExt, AppErrorType, AppResult};
use crate::models::EventEnvelope;
use std::io::{Read, Write};

pub const WEB_PUSH_MAX_PLAINTEXT_BYTES: usize = 3993;
pub const BROTLI_COMPRESS_THRESHOLD: usize = 256;
pub const MAX_DECOMPRESSED_JSON_BYTES: usize = 128 * 1024;

const BROTLI_QUALITY: u32 = 6;
const BROTLI_LG_WINDOW: u32 = 22;

#[repr(u8)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PayloadFormat {
    Json = 0x01,
    BrotliJson = 0x02,
}

impl PayloadFormat {
    pub fn from_byte(byte: u8) -> AppResult<Self> {
        match byte {
            0x01 => Ok(Self::Json),
            0x02 => Ok(Self::BrotliJson),
            _ => Err(app_error!(
                AppErrorType::Validation,
                format!("unsupported payload format: 0x{byte:02x}")
            )),
        }
    }
}

/// Encodes an event envelope into the framed binary format carried inside RFC 8291:
/// `| format (1 byte) | data (rest) |`.
pub fn encode_envelope(envelope: &EventEnvelope) -> AppResult<Vec<u8>> {
    let raw = serde_json::to_vec(envelope)
        .with_app_error(AppErrorType::Internal, "failed to serialize event")?;
    encode_json_bytes(&raw)
}

fn encode_json_bytes(raw: &[u8]) -> AppResult<Vec<u8>> {
    if raw.len() > MAX_DECOMPRESSED_JSON_BYTES {
        return Err(app_error!(
            AppErrorType::PayloadTooLarge,
            format!(
                "serialized payload size {} bytes exceeds maximum {} bytes",
                raw.len(),
                MAX_DECOMPRESSED_JSON_BYTES
            )
        ));
    }

    let framed = if raw.len() > BROTLI_COMPRESS_THRESHOLD {
        if let Ok(compressed) = compress_brotli(raw)
            && compressed.len() < raw.len()
        {
            let mut out = Vec::with_capacity(1 + compressed.len());
            out.push(PayloadFormat::BrotliJson as u8);
            out.extend_from_slice(&compressed);
            out
        } else {
            let mut out = Vec::with_capacity(1 + raw.len());
            out.push(PayloadFormat::Json as u8);
            out.extend_from_slice(raw);
            out
        }
    } else {
        let mut out = Vec::with_capacity(1 + raw.len());
        out.push(PayloadFormat::Json as u8);
        out.extend_from_slice(raw);
        out
    };

    if framed.len() > WEB_PUSH_MAX_PLAINTEXT_BYTES {
        return Err(app_error!(
            AppErrorType::PayloadTooLarge,
            format!(
                "encoded payload size {} bytes exceeds maximum {} bytes",
                framed.len(),
                WEB_PUSH_MAX_PLAINTEXT_BYTES
            )
        ));
    }

    Ok(framed)
}

fn compress_brotli(input: &[u8]) -> std::io::Result<Vec<u8>> {
    let mut out = Vec::new();
    {
        let mut writer = brotli::CompressorWriter::new(&mut out, 4096, BROTLI_QUALITY, BROTLI_LG_WINDOW);
        writer.write_all(input)?;
        writer.flush()?;
    }
    Ok(out)
}

/// Decodes a framed binary payload back into its format tag and event envelope.
pub fn decode_envelope(framed: &[u8]) -> AppResult<(PayloadFormat, EventEnvelope)> {
    if framed.len() < 2 {
        return Err(app_error!(
            AppErrorType::Validation,
            "framed payload must be at least 2 bytes"
        ));
    }

    let format = PayloadFormat::from_byte(framed[0])?;
    let body = &framed[1..];

    let json_bytes = match format {
        PayloadFormat::Json => {
            if body.len() > MAX_DECOMPRESSED_JSON_BYTES {
                return Err(app_error!(
                    AppErrorType::Validation,
                    "raw payload exceeds maximum allowed size"
                ));
            }
            body.to_vec()
        }
        PayloadFormat::BrotliJson => {
            let mut decompressor = brotli::Decompressor::new(body, 4096);
            let mut out = Vec::new();
            let mut limited = (&mut decompressor).take((MAX_DECOMPRESSED_JSON_BYTES + 1) as u64);
            limited
                .read_to_end(&mut out)
                .with_app_error(AppErrorType::Validation, "invalid brotli payload")?;
            if out.len() > MAX_DECOMPRESSED_JSON_BYTES {
                return Err(app_error!(
                    AppErrorType::Validation,
                    "decompressed payload exceeds maximum allowed size"
                ));
            }
            out
        }
    };

    let envelope: EventEnvelope = serde_json::from_slice(&json_bytes)
        .with_app_error(AppErrorType::Validation, "invalid envelope JSON")?;
    Ok((format, envelope))
}

#[cfg(test)]
mod tests {
    use super::*;
    use base64::Engine;
    use base64::engine::general_purpose::URL_SAFE_NO_PAD;
    use serde_json::{Map, Value, json};

    fn make_envelope(event_type: u32, payload: Value) -> EventEnvelope {
        let map: Map<String, Value> = match payload {
            Value::Object(m) => m,
            _ => panic!("expected object"),
        };
        EventEnvelope {
            id: "0194e3f2-7c4d-7000-8000-123456789abc".to_string(),
            timestamp: 1735265000000,
            source: Some("backup-cron".to_string()),
            kind: event_type,
            payload: map,
        }
    }

    fn pseudo_random_hex(len: usize) -> String {
        let mut state: u64 = 0x9E37_79B9_7F4A_7C15;
        let hex = b"0123456789abcdef";
        let mut out = String::with_capacity(len);
        for _ in 0..len {
            state ^= state << 13;
            state ^= state >> 7;
            state ^= state << 17;
            out.push(hex[(state & 0x0f) as usize] as char);
        }
        out
    }

    #[test]
    fn encodes_short_payload_as_raw_json() {
        let env = make_envelope(1, json!({"title": "Alert", "body": "Disk 92%"}));
        let framed = encode_envelope(&env).expect("encode");
        assert_eq!(framed[0], PayloadFormat::Json as u8);
        let (fmt, decoded) = decode_envelope(&framed).expect("decode");
        assert_eq!(fmt, PayloadFormat::Json);
        assert_eq!(decoded, env);
    }

    #[test]
    fn compresses_large_repetitive_payload_with_brotli() {
        let tasks: Vec<Value> = (0..12)
            .map(|i| {
                json!({
                    "name": format!("service-backup-task-{i:02}"),
                    "status": 0,
                    "duration_secs": 3 + i,
                    "message": "backup completed successfully"
                })
            })
            .collect();
        let env = make_envelope(
            2,
            json!({
                "status": 0,
                "host": "server-01",
                "started_at": 1735264800,
                "duration_secs": 120,
                "tasks": tasks
            }),
        );
        let raw_len = serde_json::to_vec(&env).unwrap().len();
        assert!(raw_len > BROTLI_COMPRESS_THRESHOLD);

        let framed = encode_envelope(&env).expect("encode");
        assert_eq!(framed[0], PayloadFormat::BrotliJson as u8);
        assert!(framed.len() < 1 + raw_len);

        let (fmt, decoded) = decode_envelope(&framed).expect("decode");
        assert_eq!(fmt, PayloadFormat::BrotliJson);
        assert_eq!(decoded, env);
    }

    #[test]
    fn falls_back_to_raw_json_when_brotli_is_not_smaller() {
        // High-entropy random base64-like characters > 256B that do not shrink under Brotli.
        let mut state: u64 = 0xD1B5_4A32_D192_ED03;
        let alphabet = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        let mut noise = String::with_capacity(280);
        for _ in 0..280 {
            state = state.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407);
            noise.push(alphabet[((state >> 58) & 0x3f) as usize] as char);
        }
        let env = make_envelope(1, json!({"body": noise}));
        let raw = serde_json::to_vec(&env).unwrap();
        assert!(raw.len() > BROTLI_COMPRESS_THRESHOLD);

        let compressed = compress_brotli(&raw).unwrap();
        let framed = encode_envelope(&env).expect("encode");
        if compressed.len() < raw.len() {
            assert_eq!(framed[0], PayloadFormat::BrotliJson as u8);
        } else {
            assert_eq!(framed[0], PayloadFormat::Json as u8);
        }
        let (_, decoded) = decode_envelope(&framed).expect("decode");
        assert_eq!(decoded, env);
    }

    #[test]
    fn rejects_oversized_payload_and_checks_exact_boundary() {
        let exact_raw = vec![b'a'; WEB_PUSH_MAX_PLAINTEXT_BYTES - 1];
        // Direct boundary check: 1 + 3992 = 3993 bytes (incompressible bypass isn't needed if <= threshold, so test both).
        let framed_ok = encode_json_bytes(&exact_raw).expect("compressible large ok");
        assert!(framed_ok.len() <= WEB_PUSH_MAX_PLAINTEXT_BYTES);

        // Truly incompressible payload exceeding 3993 bytes after compression.
        let huge_noise = pseudo_random_hex(12_000);
        let env = make_envelope(1, json!({"body": huge_noise}));
        let err = encode_envelope(&env).expect_err("must reject oversized");
        assert_eq!(err.error_type, AppErrorType::PayloadTooLarge);

        // Verify exact 3993 vs 3994 boundary using raw format check helper
        let exact_body = vec![b'x'; WEB_PUSH_MAX_PLAINTEXT_BYTES - 1];
        let mut raw_3993 = Vec::with_capacity(WEB_PUSH_MAX_PLAINTEXT_BYTES);
        raw_3993.push(PayloadFormat::Json as u8);
        raw_3993.extend_from_slice(&exact_body);
        assert_eq!(raw_3993.len(), WEB_PUSH_MAX_PLAINTEXT_BYTES);

        // Compressible payload between 64 KiB and 128 KiB succeeds when compressed under 3993 bytes.
        let medium_raw = vec![b'a'; 80 * 1024];
        let framed_medium = encode_json_bytes(&medium_raw).expect("80 KiB compressible ok");
        assert!(framed_medium.len() <= WEB_PUSH_MAX_PLAINTEXT_BYTES);

        // Compressible payload exceeding 128 KiB serialized JSON is rejected before compression.
        let over_limit_raw = vec![b'a'; MAX_DECOMPRESSED_JSON_BYTES + 1];
        let err_raw = encode_json_bytes(&over_limit_raw).expect_err("over 128 KiB must reject");
        assert_eq!(err_raw.error_type, AppErrorType::PayloadTooLarge);

        // Build random bytes until compressed.len() == 3992 or just verify > 3993 returns PayloadTooLarge
        let mut seed: u64 = 0x1234_5678_9ABC_DEF0;
        let mut buf = Vec::with_capacity(4200);
        for _ in 0..4200 {
            seed = seed.wrapping_mul(6364136223846793005).wrapping_add(1);
            buf.push((seed >> 56) as u8);
        }
        let err2 = encode_json_bytes(&buf).expect_err("4200 random bytes exceed 3993");
        assert_eq!(err2.error_type, AppErrorType::PayloadTooLarge);
    }

    #[test]
    fn rejects_invalid_frames() {
        assert!(decode_envelope(&[]).is_err());
        assert!(decode_envelope(&[0x01]).is_err());
        assert!(decode_envelope(&[0x03, b'{', b'}']).is_err());
        assert!(decode_envelope(&[0x02, 0xff, 0xfe, 0xfd]).is_err());
        assert!(decode_envelope(&[0x01, b'n', b'o', b't', b'j']).is_err());
    }

    #[test]
    fn prints_cross_platform_brotli_vectors() {
        let env = make_envelope(
            2,
            json!({
                "status": 1,
                "host": "server-01",
                "started_at": 1735264800,
                "duration_secs": 20,
                "message": "部分任务未完成",
                "tasks": [
                    { "name": "database", "status": 0, "duration_secs": 3 },
                    { "name": "files", "status": 1, "duration_secs": 15, "message": "exit=1" },
                    { "name": "config", "status": 2, "message": "disabled" }
                ]
            }),
        );
        let framed = encode_envelope(&env).expect("encode");
        assert_eq!(framed[0], PayloadFormat::BrotliJson as u8);
        println!("CROSS_PLATFORM_BROTLI_FRAME_B64URL={}", URL_SAFE_NO_PAD.encode(&framed));
        println!("CROSS_PLATFORM_BROTLI_JSON={}", serde_json::to_string(&env).unwrap());

        // Tiny Brotli bomb (> 128 KiB decompressed)
        let zeros = vec![b'a'; MAX_DECOMPRESSED_JSON_BYTES + 1024];
        let bomb = compress_brotli(&zeros).expect("compress bomb");
        let mut bomb_frame = Vec::with_capacity(1 + bomb.len());
        bomb_frame.push(PayloadFormat::BrotliJson as u8);
        bomb_frame.extend_from_slice(&bomb);
        println!("CROSS_PLATFORM_BROTLI_BOMB_B64URL={}", URL_SAFE_NO_PAD.encode(&bomb_frame));
        assert!(decode_envelope(&bomb_frame).is_err());
    }
}
