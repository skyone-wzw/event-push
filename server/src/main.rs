use anyhow::bail;
use chrono::{DateTime, Local, Utc};
use clap::{Parser, Subcommand};
use event_push_server::config::Config;
use event_push_server::db::{DeviceRepository, init_pool};
use event_push_server::http_sig::NonceCache;
use event_push_server::pairing::{PairingRateLimiter, generate_pairing_code, normalize_and_hash_code};
use event_push_server::pusher::Pusher;
use event_push_server::routes::{AppState, build_router};
use std::net::SocketAddr;
use std::sync::Arc;
use std::time::Duration;
use tokio::net::TcpListener;
use tracing::info;
use tracing_subscriber::EnvFilter;

#[derive(Parser)]
#[command(name = "event-push", version, about = "EventPush notification gateway")]
struct Cli {
    #[command(subcommand)]
    command: Option<Command>,
}

#[derive(Subcommand)]
enum Command {
    /// Start the HTTP event gateway server (default)
    Serve,
    /// Generate a one-time device pairing code
    Pair {
        /// Pairing code validity duration (e.g. 5m, 10m, 1h)
        #[arg(long, default_value = "5m")]
        expires: String,
        /// Maximum failed attempts before invalidating active pairing codes
        #[arg(long, default_value_t = 5)]
        max_attempts: u32,
        /// Override DATABASE_URL for pairing code storage
        #[arg(long)]
        database_url: Option<String>,
    },
}

#[tokio::main]
async fn main() -> anyhow::Result<()> {
    let cli = Cli::parse();

    match cli.command.unwrap_or(Command::Serve) {
        Command::Serve => run_server().await,
        Command::Pair {
            expires,
            max_attempts,
            database_url,
        } => run_pair(expires, max_attempts, database_url).await,
    }
}

async fn run_server() -> anyhow::Result<()> {
    tracing_subscriber::fmt()
        .with_env_filter(
            EnvFilter::try_from_default_env()
                .unwrap_or_else(|_| EnvFilter::new("info,event_push_server=debug")),
        )
        .init();

    event_push_server::init_rustls_crypto_provider();
    let config = Arc::new(Config::from_env()?);
    let pool = init_pool(&config.database_url).await?;
    let repo = DeviceRepository::new(pool);
    let pusher = Arc::new(Pusher::new(
        config.push_timeout_secs,
        config.push_max_concurrency,
    )?);

    let state = AppState {
        config: Arc::clone(&config),
        repo,
        pusher,
        rate_limiter: Arc::new(PairingRateLimiter::new()),
        nonce_cache: Arc::new(NonceCache::new()),
    };

    let router = build_router(state);
    let listener = TcpListener::bind(config.listen_addr).await?;
    info!(
        addr = %config.listen_addr,
        client_ip_source = %config.client_ip_source,
        "event-push server listening"
    );

    axum::serve(
        listener,
        router.into_make_service_with_connect_info::<SocketAddr>(),
    )
    .with_graceful_shutdown(shutdown_signal())
    .await?;

    Ok(())
}

async fn run_pair(
    expires: String,
    max_attempts: u32,
    database_url: Option<String>,
) -> anyhow::Result<()> {
    let duration = humantime::parse_duration(expires.trim())
        .map_err(|e| anyhow::anyhow!("invalid --expires duration '{expires}': {e}"))?;
    let min_duration = Duration::from_secs(10);
    let max_duration = Duration::from_secs(24 * 60 * 60);
    if duration < min_duration || duration > max_duration {
        bail!("--expires must be between 10s and 24h");
    }
    if !(1..=20).contains(&max_attempts) {
        bail!("--max-attempts must be between 1 and 20");
    }

    let db_url = database_url.unwrap_or_else(Config::database_url_from_env);
    let pool = init_pool(&db_url).await?;
    let repo = DeviceRepository::new(pool);

    let code = generate_pairing_code()?;
    let code_hash = normalize_and_hash_code(&code)?;
    let expires_at_ms = Utc::now().timestamp_millis() + duration.as_millis() as i64;
    repo.create_pairing_code(&code_hash, expires_at_ms, max_attempts as i64)
        .await?;

    let expires_dt = DateTime::<Utc>::from_timestamp_millis(expires_at_ms)
        .unwrap_or_else(Utc::now)
        .with_timezone(&Local);

    println!("EventPush Device Pairing");
    println!();
    println!("Code      {code}");
    println!("Expires   {} ({})", expires_dt.format("%Y-%m-%d %H:%M:%S %:z"), expires.trim());
    Ok(())
}

async fn shutdown_signal() {
    let ctrl_c = async {
        let _ = tokio::signal::ctrl_c().await;
    };

    #[cfg(unix)]
    let terminate = async {
        if let Ok(mut signal) =
            tokio::signal::unix::signal(tokio::signal::unix::SignalKind::terminate())
        {
            signal.recv().await;
        }
    };

    #[cfg(not(unix))]
    let terminate = std::future::pending::<()>();

    tokio::select! {
        _ = ctrl_c => {},
        _ = terminate => {},
    }
    info!("shutdown signal received");
}
