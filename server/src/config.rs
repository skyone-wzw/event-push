use anyhow::{Context, bail};
use axum_client_ip::ClientIpSource;
use std::env;
use std::net::SocketAddr;
use std::str::FromStr;

#[derive(Clone, Debug)]
pub struct Config {
    pub listen_addr: SocketAddr,
    pub database_url: String,
    pub ingest_token: String,
    pub client_ip_source: ClientIpSource,
    pub push_timeout_secs: u64,
    pub push_max_concurrency: usize,
}

impl Config {
    pub fn database_url_from_env() -> String {
        let _ = dotenvy::dotenv();
        env::var("DATABASE_URL")
            .unwrap_or_else(|_| "sqlite://data/event_push.db?mode=rwc".to_string())
    }

    pub fn from_env() -> anyhow::Result<Self> {
        let _ = dotenvy::dotenv();

        let listen_addr_raw =
            env::var("LISTEN_ADDR").unwrap_or_else(|_| "0.0.0.0:8080".to_string());
        let listen_addr = listen_addr_raw
            .parse::<SocketAddr>()
            .with_context(|| format!("invalid LISTEN_ADDR: {listen_addr_raw}"))?;

        let database_url = Self::database_url_from_env();
        let ingest_token = required_non_empty("INGEST_TOKEN")?;

        let client_ip_source_raw =
            env::var("CLIENT_IP_SOURCE").unwrap_or_else(|_| "ConnectInfo".to_string());
        let client_ip_source = ClientIpSource::from_str(client_ip_source_raw.trim())
            .with_context(|| format!("invalid CLIENT_IP_SOURCE: {client_ip_source_raw}"))?;

        let push_timeout_secs = env::var("PUSH_TIMEOUT_SECS")
            .ok()
            .filter(|v| !v.trim().is_empty())
            .map(|v| v.parse::<u64>().context("invalid PUSH_TIMEOUT_SECS"))
            .transpose()?
            .unwrap_or(10);

        let push_max_concurrency = env::var("PUSH_MAX_CONCURRENCY")
            .ok()
            .filter(|v| !v.trim().is_empty())
            .map(|v| v.parse::<usize>().context("invalid PUSH_MAX_CONCURRENCY"))
            .transpose()?
            .unwrap_or(16);

        if push_max_concurrency == 0 {
            bail!("PUSH_MAX_CONCURRENCY must be greater than 0");
        }

        Ok(Self {
            listen_addr,
            database_url,
            ingest_token,
            client_ip_source,
            push_timeout_secs,
            push_max_concurrency,
        })
    }
}

fn required_non_empty(name: &str) -> anyhow::Result<String> {
    match env::var(name) {
        Ok(value) if !value.trim().is_empty() => Ok(value),
        _ => bail!("missing required environment variable: {name}"),
    }
}
