// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use crate::app_error;
use crate::error::{AppErrorResultExt, AppErrorType, AppResult};
use base64::Engine;
use base64::engine::general_purpose::URL_SAFE_NO_PAD;
use http::{Request, Uri};
use web_push_native::p256::{PublicKey, SecretKey};
use web_push_native::{Auth, WebPushBuilder};

pub const P256_PUBLIC_KEY_LEN: usize = 65;
pub const AUTH_SECRET_LEN: usize = 16;
pub const WEB_PUSH_MAX_PAYLOAD_BYTES: usize = 4096;

pub fn decode_p256_public_key_bytes(
    b64url: &str,
    field_name: &str,
) -> AppResult<[u8; P256_PUBLIC_KEY_LEN]> {
    let bytes = URL_SAFE_NO_PAD
        .decode(b64url.trim())
        .with_app_error(AppErrorType::Validation, format!("invalid {field_name} base64url"))?;

    let arr: [u8; P256_PUBLIC_KEY_LEN] = bytes.try_into().map_err(|_| {
        app_error!(
            AppErrorType::Validation,
            format!("{field_name} must be a 65-byte uncompressed P-256 public key")
        )
    })?;

    if arr[0] != 0x04 {
        return Err(app_error!(
            AppErrorType::Validation,
            format!("{field_name} must be a 65-byte uncompressed P-256 public key")
        ));
    }

    PublicKey::from_sec1_bytes(&arr)
        .map_err(|_| app_error!(AppErrorType::Validation, format!("invalid {field_name}")))?;

    Ok(arr)
}

/// Decodes an unpadded Base64URL uncompressed NIST P-256 public key (65 bytes, prefix 0x04).
pub fn decode_p256dh(p256dh_b64url: &str) -> AppResult<PublicKey> {
    let arr = decode_p256_public_key_bytes(p256dh_b64url, "p256dh")?;
    PublicKey::from_sec1_bytes(&arr)
        .map_err(|_| app_error!(AppErrorType::Validation, "invalid P-256 public key"))
}

/// Decodes an unpadded Base64URL uncompressed NIST P-256 device identity public key.
pub fn decode_identity_public_key(b64url: &str) -> AppResult<[u8; P256_PUBLIC_KEY_LEN]> {
    decode_p256_public_key_bytes(b64url, "identity_public_key")
}

/// Decodes an unpadded Base64URL 16-byte Web Push authentication secret.
pub fn decode_auth(auth_b64url: &str) -> AppResult<Auth> {
    let bytes = URL_SAFE_NO_PAD
        .decode(auth_b64url.trim())
        .with_app_error(AppErrorType::Validation, "invalid auth base64url")?;

    let auth: Auth = bytes
        .try_into()
        .map_err(|_| app_error!(AppErrorType::Validation, "auth must be 16 bytes"))?;
    Ok(auth)
}

/// Encrypts opaque bytes using RFC 8291 / RFC 8188 (`aes128gcm`).
pub fn encrypt_payload(
    plaintext: &[u8],
    p256dh: &PublicKey,
    auth: &Auth,
) -> AppResult<Vec<u8>> {
    if plaintext.is_empty() {
        return Err(app_error!(
            AppErrorType::Validation,
            "plaintext must not be empty"
        ));
    }

    web_push_native::encrypt(plaintext.to_vec(), p256dh, auth).map_err(|e| {
        crate::error::AppError::from_error_with_message(
            anyhow::anyhow!("{e}"),
            AppErrorType::Internal,
            "failed to encrypt payload",
        )
    })
}

/// Builds an RFC 8030 HTTP POST request carrying an RFC 8291 (`aes128gcm`) encrypted body.
pub fn build_web_push_request(
    endpoint: &str,
    p256dh: &PublicKey,
    auth: &Auth,
    plaintext: &[u8],
) -> AppResult<Request<Vec<u8>>> {
    if plaintext.is_empty() {
        return Err(app_error!(
            AppErrorType::Validation,
            "plaintext must not be empty"
        ));
    }

    let uri: Uri = endpoint
        .parse()
        .with_app_error(AppErrorType::Validation, "invalid endpoint URL")?;

    WebPushBuilder::new(uri, *p256dh, *auth)
        .build(plaintext.to_vec())
        .map_err(|e| {
            crate::error::AppError::from_error_with_message(
                anyhow::anyhow!("{e}"),
                AppErrorType::Internal,
                "failed to encrypt payload",
            )
        })
}

/// Decrypts an RFC 8291 / RFC 8188 (`aes128gcm`) binary payload into opaque bytes.
pub fn decrypt_payload(
    ciphertext: &[u8],
    ua_secret: &SecretKey,
    auth: &Auth,
) -> AppResult<Vec<u8>> {
    web_push_native::decrypt(ciphertext.to_vec(), ua_secret, auth).map_err(|e| {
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
    use web_push_native::p256::elliptic_curve::Generate;
    use web_push_native::p256::elliptic_curve::sec1::ToSec1Point;

    const RFC8291_UA_PRIVATE: &str = "q1dXpw3UpT5VOmu_cf_v6ih07Aems3njxI-JWgLcM94";
    const RFC8291_UA_PUBLIC: &str =
        "BCVxsr7N_eNgVRqvHtD0zTZsEc6-VV-JvLexhqUzORcxaOzi6-AYWXvTBHm4bjyPjs7Vd8pZGH6SRpkNtoIAiw4";
    const RFC8291_AUTH: &str = "BTBZMqHH6r4Tts7J_aSIgg";
    const RFC8291_CIPHERTEXT: &str = "DGv6ra1nlYgDCS1FRnbzlwAAEABBBP4z9KsN6nGRTbVYI_c7VJSPQTBtkgcy27mlmlMoZIIgDll6e3vCYLocInmYWAmS6TlzAC8wEqKK6PBru3jl7A_yl95bQpu6cVPTpK4Mqgkf1CXztLVBSt2Ks3oZwbuwXPXLWyouBWLVWGNWQexSgSxsj_Qulcy4a-fN";
    const RFC8291_PLAINTEXT: &[u8] = b"When I grow up, I want to be a watermelon";

    #[test]
    fn round_trip_encrypt_decrypt_opaque_bytes() {
        let secret = SecretKey::generate();
        let public = secret.public_key();
        let auth = Auth::generate();
        let plaintext = b"\x00binary\x01payload\x02with\xffbytes\x00";

        let ciphertext = encrypt_payload(plaintext, &public, &auth).expect("encrypt");
        let decrypted = decrypt_payload(&ciphertext, &secret, &auth).expect("decrypt");
        assert_eq!(decrypted, plaintext);
    }

    #[test]
    fn decrypts_rfc8291_appendix_a_vector() {
        let priv_bytes = URL_SAFE_NO_PAD.decode(RFC8291_UA_PRIVATE).unwrap();
        let ua_secret = SecretKey::from_slice(&priv_bytes).unwrap();
        let auth = decode_auth(RFC8291_AUTH).unwrap();
        let ciphertext = URL_SAFE_NO_PAD.decode(RFC8291_CIPHERTEXT).unwrap();

        let plaintext = decrypt_payload(&ciphertext, &ua_secret, &auth).expect("decrypt");
        assert_eq!(plaintext, RFC8291_PLAINTEXT);
    }

    #[test]
    fn rejects_invalid_p256dh_and_auth() {
        let valid_secret = SecretKey::generate();
        let valid_pub = valid_secret.public_key();
        let valid_pub_uncompressed = valid_pub.as_affine().to_sec1_point(false);
        let valid_pub_compressed = valid_pub.as_affine().to_sec1_point(true);

        let valid_b64url = URL_SAFE_NO_PAD.encode(valid_pub_uncompressed.as_bytes());
        assert!(decode_p256dh(&valid_b64url).is_ok());

        // Padded base64url rejected
        assert!(decode_p256dh(&format!("{valid_b64url}=")).is_err());
        // Bad base64url rejected
        assert!(decode_p256dh("not+valid/base64!!!").is_err());
        // 33-byte compressed key rejected
        assert!(decode_p256dh(&URL_SAFE_NO_PAD.encode(valid_pub_compressed.as_bytes())).is_err());
        // Wrong length rejected
        assert!(decode_p256dh(&URL_SAFE_NO_PAD.encode([0x04u8; 32])).is_err());
        // Wrong prefix byte rejected
        let mut bad_prefix = [0x02u8; P256_PUBLIC_KEY_LEN];
        bad_prefix[1..].copy_from_slice(&valid_pub_uncompressed.as_bytes()[1..]);
        assert!(decode_p256dh(&URL_SAFE_NO_PAD.encode(bad_prefix)).is_err());
        // Off-curve point rejected
        let mut invalid_point = [0u8; P256_PUBLIC_KEY_LEN];
        invalid_point[0] = 0x04;
        assert!(decode_p256dh(&URL_SAFE_NO_PAD.encode(invalid_point)).is_err());

        // Auth secret validation
        assert!(decode_auth(&URL_SAFE_NO_PAD.encode([0x55u8; 16])).is_ok());
        assert!(decode_auth(&URL_SAFE_NO_PAD.encode([0x55u8; 15])).is_err());
        assert!(decode_auth(&URL_SAFE_NO_PAD.encode([0x55u8; 17])).is_err());
        assert!(decode_auth("not+valid/base64!!!").is_err());
    }

    #[test]
    fn rejects_wrong_key_wrong_auth_tampered_and_short_data() {
        let secret = SecretKey::generate();
        let other_secret = SecretKey::generate();
        let auth = Auth::generate();
        let other_auth = Auth::generate();

        let ciphertext = encrypt_payload(b"secret message", &secret.public_key(), &auth).unwrap();

        assert!(decrypt_payload(&ciphertext, &other_secret, &auth).is_err());
        assert!(decrypt_payload(&ciphertext, &secret, &other_auth).is_err());

        let mut tampered = ciphertext.clone();
        let last = tampered.len() - 1;
        tampered[last] ^= 0xFF;
        assert!(decrypt_payload(&tampered, &secret, &auth).is_err());

        assert!(decrypt_payload(b"plain json", &secret, &auth).is_err());
        assert!(decrypt_payload(&[0u8; 102], &secret, &auth).is_err());
    }

    #[test]
    fn builds_standard_web_push_request() {
        let secret = SecretKey::generate();
        let auth = Auth::generate();
        let plaintext = b"{\"v\":1,\"id\":\"1\",\"type\":\"plain_text\"}";

        let req = build_web_push_request(
            "https://ntfy.example/topic1?up=1",
            &secret.public_key(),
            &auth,
            plaintext,
        )
        .expect("build request");

        assert_eq!(req.method(), http::Method::POST);
        assert_eq!(
            req.headers()
                .get(http::header::CONTENT_TYPE)
                .and_then(|v| v.to_str().ok()),
            Some("application/octet-stream")
        );
        assert_eq!(
            req.headers()
                .get(http::header::CONTENT_ENCODING)
                .and_then(|v| v.to_str().ok()),
            Some("aes128gcm")
        );
        assert!(req.headers().get("ttl").is_some());

        let decrypted = decrypt_payload(req.body(), &secret, &auth).expect("decrypt");
        assert_eq!(decrypted, plaintext);
    }

    #[test]
    fn rejects_empty_plaintext() {
        let secret = SecretKey::generate();
        let auth = Auth::generate();
        assert!(encrypt_payload(b"", &secret.public_key(), &auth).is_err());
        assert!(
            build_web_push_request(
                "https://ntfy.example/t",
                &secret.public_key(),
                &auth,
                b""
            )
            .is_err()
        );
    }

    #[test]
    fn generates_cross_platform_vector_for_rfc8291_recipient() {
        let ua_public = decode_p256dh(RFC8291_UA_PUBLIC).unwrap();
        let ua_secret =
            SecretKey::from_slice(&URL_SAFE_NO_PAD.decode(RFC8291_UA_PRIVATE).unwrap()).unwrap();
        let auth = decode_auth(RFC8291_AUTH).unwrap();
        let plaintext = br#"{"v":1,"id":"00000000-0000-4000-8000-000000000001","timestamp":1735265000000,"source":"monitor","type":"plain_text","payload":{"title":"Alert","body":"Disk usage 92%"}}"#;

        let ciphertext = encrypt_payload(plaintext, &ua_public, &auth).expect("encrypt");
        println!(
            "CROSS_PLATFORM_RFC8291_WIRE_B64URL={}",
            URL_SAFE_NO_PAD.encode(&ciphertext)
        );
        let decrypted = decrypt_payload(&ciphertext, &ua_secret, &auth).expect("decrypt");
        assert_eq!(decrypted, plaintext);
    }
}
