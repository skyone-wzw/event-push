FROM rust:1-alpine AS builder

RUN apk add --no-cache build-base musl-dev

WORKDIR /app

COPY Cargo.toml Cargo.lock ./
RUN mkdir -p src \
    && touch src/lib.rs \
    && printf 'fn main() {}\n' > src/main.rs \
    && cargo build --release --locked \
    && rm -rf src

COPY src ./src
COPY migrations ./migrations
RUN touch src/lib.rs src/main.rs \
    && cargo build --release --locked --bin event-push-server

FROM alpine:3.25

ARG UID=1000
ARG GID=1000

RUN apk add --no-cache ca-certificates tzdata libgcc \
    && addgroup -g "${GID}" eventpush \
    && adduser -D -H -s /sbin/nologin -u "${UID}" -G eventpush eventpush \
    && mkdir -p /data \
    && chown "${UID}:${GID}" /data

COPY --from=builder /app/target/release/event-push-server /app/event-push-server
RUN ln -s /app/event-push-server /usr/local/bin/event-push

ENV LISTEN_ADDR="0.0.0.0:8080" \
    DATABASE_URL="sqlite:///data/event_push.db?mode=rwc" \
    RUST_LOG="info,event_push_server=info"

USER ${UID}:${GID}
WORKDIR /data
VOLUME ["/data"]
EXPOSE 8080

HEALTHCHECK --interval=30s --timeout=3s --start-period=5s --retries=3 \
    CMD wget -qO- http://127.0.0.1:8080/health || exit 1

CMD ["/app/event-push-server"]
