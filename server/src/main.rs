use event_push_server::config::Config;
use event_push_server::db::{DeviceRepository, init_pool};
use event_push_server::pusher::Pusher;
use event_push_server::routes::{AppState, build_router};
use std::sync::Arc;
use tokio::net::TcpListener;
use tracing::info;
use tracing_subscriber::EnvFilter;

#[tokio::main]
async fn main() -> anyhow::Result<()> {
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
    };

    let router = build_router(state);
    let listener = TcpListener::bind(config.listen_addr).await?;
    info!(addr = %config.listen_addr, "event-push server listening");

    axum::serve(listener, router)
        .with_graceful_shutdown(shutdown_signal())
        .await?;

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
