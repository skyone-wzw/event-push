use crate::app_error;
use crate::error::{AppErrorResultExt, AppErrorType, AppResult};
use aes_gcm::aead::{Aead, KeyInit};
use aes_gcm::{Aes256Gcm, Key, Nonce};
use base64::Engine;
use base64::engine::general_purpose::STANDARD;
use rand::TryRng;
use rand::rngs::SysRng;

pub const AES_KEY_LEN: usize = 32;
pub const NONCE_LEN: usize = 12;
pub const TAG_LEN: usize = 16;

pub fn decode_aes_key(key_b64: &str) -> AppResult<[u8; AES_KEY_LEN]> {
    let bytes = STANDARD
        .decode(key_b64.trim())
        .with_app_error(AppErrorType::Validation, "invalid aes_key base64")?;
    let key: [u8; AES_KEY_LEN] = bytes
        .try_into()
        .map_err(|_| app_error!(AppErrorType::Validation, "aes_key must be 32 bytes"))?;
    Ok(key)
}

/// Encrypts `plaintext` with AES-256-GCM (no AAD) and returns
/// Standard Base64 of `Nonce (12B) || Ciphertext || Tag (16B)`.
pub fn encrypt_payload(plaintext: &[u8], key: &[u8; AES_KEY_LEN]) -> AppResult<String> {
    let mut nonce = [0u8; NONCE_LEN];
    SysRng
        .try_fill_bytes(&mut nonce)
        .with_app_error(AppErrorType::Internal, "failed to generate nonce")?;
    encrypt_payload_with_nonce(plaintext, key, &nonce)
}

pub fn encrypt_payload_with_nonce(
    plaintext: &[u8],
    key: &[u8; AES_KEY_LEN],
    nonce: &[u8; NONCE_LEN],
) -> AppResult<String> {
    let cipher = Aes256Gcm::new(&Key::<Aes256Gcm>::from(*key));
    let nonce_arr = Nonce::from(*nonce);
    let ciphertext_with_tag = cipher.encrypt(&nonce_arr, plaintext).map_err(|e| {
        crate::error::AppError::from_error_with_message(
            anyhow::anyhow!("{e}"),
            AppErrorType::Internal,
            "failed to encrypt payload",
        )
    })?;

    let mut combined = Vec::with_capacity(NONCE_LEN + ciphertext_with_tag.len());
    combined.extend_from_slice(nonce);
    combined.extend_from_slice(&ciphertext_with_tag);
    Ok(STANDARD.encode(combined))
}

/// Decrypts Standard Base64 of `Nonce (12B) || Ciphertext || Tag (16B)`.
pub fn decrypt_payload(encoded: &str, key: &[u8; AES_KEY_LEN]) -> AppResult<Vec<u8>> {
    let combined = STANDARD
        .decode(encoded.trim())
        .with_app_error(AppErrorType::Validation, "invalid ciphertext base64")?;

    if combined.len() < NONCE_LEN + TAG_LEN {
        return Err(app_error!(
            AppErrorType::Validation,
            "ciphertext payload too short"
        ));
    }

    let (nonce_bytes, ct_and_tag) = combined.split_at(NONCE_LEN);
    let nonce_arr: [u8; NONCE_LEN] = nonce_bytes
        .try_into()
        .map_err(|_| app_error!(AppErrorType::Validation, "invalid nonce length"))?;
    let cipher = Aes256Gcm::new(&Key::<Aes256Gcm>::from(*key));
    let nonce = Nonce::from(nonce_arr);
    cipher.decrypt(&nonce, ct_and_tag).map_err(|e| {
            crate::error::AppError::from_error_with_message(
                anyhow::anyhow!("{e}"),
                AppErrorType::Validation,
                "failed to decrypt payload",
            )
        })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn round_trip_encrypt_decrypt() {
        let key = [0x42u8; AES_KEY_LEN];
        let plaintext = br#"{"v":1,"id":"test","type":"plain_text","timestamp":1735265000000,"payload":{"title":"hi","body":"hello"}}"#;

        let encoded = encrypt_payload(plaintext, &key).expect("encrypt");
        let decrypted = decrypt_payload(&encoded, &key).expect("decrypt");
        assert_eq!(decrypted, plaintext);
    }

    #[test]
    fn rejects_invalid_key_lengths() {
        assert!(decode_aes_key(&STANDARD.encode([0u8; 16])).is_err());
        assert!(decode_aes_key("not-valid-base64!!!").is_err());
        assert!(decode_aes_key(&STANDARD.encode([7u8; 32])).is_ok());
    }

    #[test]
    fn rejects_wrong_key_tampered_and_short_data() {
        let key = [0x11u8; AES_KEY_LEN];
        let other_key = [0x22u8; AES_KEY_LEN];
        let encoded = encrypt_payload(b"secret message", &key).expect("encrypt");

        assert!(decrypt_payload(&encoded, &other_key).is_err());

        let mut raw = STANDARD.decode(&encoded).expect("decode");
        let last = raw.len() - 1;
        raw[last] ^= 0xFF;
        assert!(decrypt_payload(&STANDARD.encode(raw), &key).is_err());

        assert!(decrypt_payload(&STANDARD.encode([0u8; 27]), &key).is_err());
    }

    #[test]
    fn deterministic_cross_platform_vector() {
        let key: [u8; AES_KEY_LEN] = [
            0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d,
            0x0e, 0x0f, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b,
            0x1c, 0x1d, 0x1e, 0x1f,
        ];
        let nonce: [u8; NONCE_LEN] = [
            0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xab,
        ];
        let plaintext = br#"{"v":1,"id":"00000000-0000-4000-8000-000000000001","timestamp":1735265000000,"source":"monitor","type":"plain_text","payload":{"title":"Alert","body":"Disk usage 92%"}}"#;

        let encoded = encrypt_payload_with_nonce(plaintext, &key, &nonce).expect("encrypt");
        println!("CROSS_PLATFORM_KEY_B64={}", STANDARD.encode(key));
        println!("CROSS_PLATFORM_WIRE_B64={encoded}");

        let decrypted = decrypt_payload(&encoded, &key).expect("decrypt");
        assert_eq!(decrypted, plaintext);
    }
}
