// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

pub mod auth;
pub mod config;
pub mod crypto;
pub mod db;
pub mod error;
pub mod frame;
pub mod http_sig;
pub mod models;
pub mod pairing;
pub mod pusher;
pub mod routes;
pub mod sender_token;

pub fn init_rustls_crypto_provider() {
    // rustls >= 0.23.48 marks ring::default_provider deprecated because ring lacks post-quantum algorithms.
    #[allow(deprecated)]
    let _ = rustls::crypto::ring::default_provider().install_default();
}
