// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

use anyhow::bail;
use chrono::{DateTime, Local, Utc};
use clap::{Parser, Subcommand};
use event_push_server::config::Config;
use event_push_server::db::{DeviceRepository, SenderTokenRepository, init_pool};
use event_push_server::error::AppError;
use event_push_server::http_sig::NonceCache;
use event_push_server::pairing::{
    PairingRateLimiter, generate_pairing_code, normalize_and_hash_code,
};
use event_push_server::pusher::Pusher;
use event_push_server::routes::{AppState, build_router};
use event_push_server::sender_token::{
    deserialize_allowed_types, format_allowed_types, generate_sender_token, hash_sender_token,
    normalize_token_name, parse_and_normalize_allowed_types, parse_expires_at_ms,
    serialize_allowed_types,
};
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
    /// Manage upstream sender API tokens
    SenderToken {
        #[command(subcommand)]
        action: SenderTokenAction,
    },
}

#[derive(Subcommand, Debug, PartialEq, Eq)]
enum SenderTokenAction {
    /// Create a new upstream sender token
    Add {
        /// Unique name identifying this sender token
        #[arg(long)]
        name: String,
        /// Token validity duration (e.g. 30d, 6months, 1year); never expires if omitted
        #[arg(long)]
        expires: Option<String>,
        /// Allowed event type IDs, comma-separated (e.g. 1,2,3,4); all types allowed if omitted
        #[arg(long = "allow-type", value_delimiter = ',')]
        allow_type: Option<Vec<u32>>,
        /// Override DATABASE_URL for token storage
        #[arg(long)]
        database_url: Option<String>,
    },
    /// List configured sender tokens
    List {
        /// Override DATABASE_URL for token storage
        #[arg(long)]
        database_url: Option<String>,
    },
    /// Revoke and delete a sender token by name or ID
    #[command(visible_alias = "rm", alias = "delete")]
    Revoke {
        /// Sender token name or ID
        target: String,
        /// Override DATABASE_URL for token storage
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
        Command::SenderToken { action } => run_sender_token(action).await,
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
    let repo = DeviceRepository::new(pool.clone());
    let sender_tokens = SenderTokenRepository::new(pool);
    let pusher = Arc::new(Pusher::new(
        config.push_timeout_secs,
        config.push_max_concurrency,
    )?);

    let state = AppState {
        config: Arc::clone(&config),
        repo,
        sender_tokens,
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

    let code = generate_pairing_code().map_err(cli_error)?;
    let code_hash = normalize_and_hash_code(&code).map_err(cli_error)?;
    let expires_at_ms = Utc::now().timestamp_millis() + duration.as_millis() as i64;
    repo.create_pairing_code(&code_hash, expires_at_ms, max_attempts as i64)
        .await
        .map_err(cli_error)?;

    println!("EventPush Device Pairing");
    println!();
    println!("Code      {code}");
    println!(
        "Expires   {} ({})",
        format_local_timestamp(expires_at_ms),
        expires.trim()
    );
    Ok(())
}

async fn run_sender_token(action: SenderTokenAction) -> anyhow::Result<()> {
    match action {
        SenderTokenAction::Add {
            name,
            expires,
            allow_type,
            database_url,
        } => run_sender_token_add(name, expires, allow_type, database_url).await,
        SenderTokenAction::List { database_url } => run_sender_token_list(database_url).await,
        SenderTokenAction::Revoke {
            target,
            database_url,
        } => run_sender_token_revoke(target, database_url).await,
    }
}

async fn run_sender_token_add(
    name: String,
    expires: Option<String>,
    allow_type: Option<Vec<u32>>,
    database_url: Option<String>,
) -> anyhow::Result<()> {
    let name = normalize_token_name(&name).map_err(cli_error)?;
    let normalized_types = match allow_type {
        Some(types) => Some(parse_and_normalize_allowed_types(&types).map_err(cli_error)?),
        None => None,
    };
    let allowed_types_json =
        serialize_allowed_types(normalized_types.as_deref()).map_err(cli_error)?;

    let now_ms = Utc::now().timestamp_millis();
    let expires_at_ms = expires
        .as_deref()
        .map(|raw| parse_expires_at_ms(raw, now_ms))
        .transpose()?;

    let db_url = database_url.unwrap_or_else(Config::database_url_from_env);
    let pool = init_pool(&db_url).await?;
    let repo = SenderTokenRepository::new(pool);

    let raw_token = generate_sender_token().map_err(cli_error)?;
    let token_hash = hash_sender_token(&raw_token);
    let record = repo
        .create(&name, &token_hash, allowed_types_json.as_deref(), expires_at_ms)
        .await
        .map_err(cli_error)?;

    let expires_display = match (record.expires_at, expires.as_deref()) {
        (Some(ts), Some(raw)) => format!("{} ({})", format_local_timestamp(ts), raw.trim()),
        (Some(ts), None) => format_local_timestamp(ts),
        (None, _) => "never".to_string(),
    };

    println!("EventPush Sender Token");
    println!();
    println!("ID             {}", record.id);
    println!("Name           {}", record.name);
    println!("Token          {raw_token}");
    println!(
        "Allowed Types  {}",
        format_allowed_types(normalized_types.as_deref())
    );
    println!("Expires        {expires_display}");
    println!();
    println!("Save this token now. It cannot be shown again.");
    Ok(())
}

async fn run_sender_token_list(database_url: Option<String>) -> anyhow::Result<()> {
    let db_url = database_url.unwrap_or_else(Config::database_url_from_env);
    let pool = init_pool(&db_url).await?;
    let repo = SenderTokenRepository::new(pool);

    let records = repo.list().await.map_err(cli_error)?;
    if records.is_empty() {
        println!("No sender tokens found.");
        return Ok(());
    }

    let now_ms = Utc::now().timestamp_millis();
    let headers = [
        "ID",
        "NAME",
        "STATUS",
        "ALLOWED_TYPES",
        "EXPIRES",
        "LAST_USED",
        "CREATED",
    ];
    let mut rows: Vec<[String; 7]> = Vec::with_capacity(records.len());

    for rec in records {
        let status = if rec.expires_at.is_some_and(|exp| exp <= now_ms) {
            "expired"
        } else {
            "active"
        };
        let allowed = deserialize_allowed_types(rec.allowed_types.as_deref()).map_err(cli_error)?;
        let expires = rec
            .expires_at
            .map(format_local_timestamp)
            .unwrap_or_else(|| "never".to_string());
        let last_used = rec
            .last_used_at
            .map(format_local_timestamp)
            .unwrap_or_else(|| "never".to_string());
        let created = format_local_timestamp(rec.created_at);
        rows.push([
            rec.id,
            rec.name,
            status.to_string(),
            format_allowed_types(allowed.as_deref()),
            expires,
            last_used,
            created,
        ]);
    }

    let mut widths = headers.map(str::len);
    for row in &rows {
        for (i, col) in row.iter().enumerate() {
            widths[i] = widths[i].max(col.len());
        }
    }

    print_row(&headers.map(str::to_string), &widths);
    for row in &rows {
        print_row(row, &widths);
    }
    Ok(())
}

async fn run_sender_token_revoke(target: String, database_url: Option<String>) -> anyhow::Result<()> {
    let target = target.trim();
    if target.is_empty() {
        bail!("sender token name or ID must not be empty");
    }

    let db_url = database_url.unwrap_or_else(Config::database_url_from_env);
    let pool = init_pool(&db_url).await?;
    let repo = SenderTokenRepository::new(pool);

    match repo.delete_by_name_or_id(target).await.map_err(cli_error)? {
        Some(record) => {
            println!("Revoked sender token \"{}\" ({}).", record.name, record.id);
            Ok(())
        }
        None => bail!("sender token not found: {target}"),
    }
}

fn format_local_timestamp(ts_ms: i64) -> String {
    DateTime::<Utc>::from_timestamp_millis(ts_ms)
        .unwrap_or_else(Utc::now)
        .with_timezone(&Local)
        .format("%Y-%m-%d %H:%M:%S %:z")
        .to_string()
}

fn print_row(cols: &[String; 7], widths: &[usize; 7]) {
    let line = cols
        .iter()
        .enumerate()
        .map(|(i, col)| {
            if i + 1 == cols.len() {
                col.clone()
            } else {
                format!("{col:<width$}", width = widths[i])
            }
        })
        .collect::<Vec<_>>()
        .join("  ");
    println!("{line}");
}

fn cli_error(err: AppError) -> anyhow::Error {
    let msg = err
        .client_message
        .unwrap_or_else(|| err.inner.to_string());
    anyhow::anyhow!(msg)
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

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_sender_token_cli_commands() {
        let cli = Cli::try_parse_from(["event-push", "sender-token", "add", "--name", "monitor"])
            .expect("parse default add");
        match cli.command {
            Some(Command::SenderToken { action }) => assert_eq!(
                action,
                SenderTokenAction::Add {
                    name: "monitor".to_string(),
                    expires: None,
                    allow_type: None,
                    database_url: None,
                }
            ),
            _ => panic!("expected SenderToken command"),
        }

        let cli = Cli::try_parse_from([
            "event-push",
            "sender-token",
            "add",
            "--name",
            "backup-cron",
            "--expires",
            "1year",
            "--allow-type",
            "1,2,3,4",
        ])
        .expect("parse full add");
        match cli.command {
            Some(Command::SenderToken { action }) => assert_eq!(
                action,
                SenderTokenAction::Add {
                    name: "backup-cron".to_string(),
                    expires: Some("1year".to_string()),
                    allow_type: Some(vec![1, 2, 3, 4]),
                    database_url: None,
                }
            ),
            _ => panic!("expected SenderToken command"),
        }

        let cli = Cli::try_parse_from(["event-push", "sender-token", "list"]).expect("parse list");
        match cli.command {
            Some(Command::SenderToken { action }) => {
                assert_eq!(action, SenderTokenAction::List { database_url: None })
            }
            _ => panic!("expected SenderToken command"),
        }

        let cli = Cli::try_parse_from(["event-push", "sender-token", "revoke", "backup-cron"])
            .expect("parse revoke");
        match cli.command {
            Some(Command::SenderToken { action }) => assert_eq!(
                action,
                SenderTokenAction::Revoke {
                    target: "backup-cron".to_string(),
                    database_url: None,
                }
            ),
            _ => panic!("expected SenderToken command"),
        }
    }
}
