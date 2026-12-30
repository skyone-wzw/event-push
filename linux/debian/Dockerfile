FROM debian:trixie

ARG DEBIAN_FRONTEND=noninteractive
ARG KUNIFIEDPUSH_TAG=v26.12.0

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    ca-certificates \
    cmake \
    debhelper \
    devscripts \
    dpkg-dev \
    extra-cmake-modules \
    git \
    libbrotli-dev \
    libkf6dbusaddons-dev \
    libkf6notifications-dev \
    libkf6statusnotifieritem-dev \
    libkirigami-dev \
    libssl-dev \
    ninja-build \
    pkgconf \
    qt6-base-dev \
    qt6-declarative-dev \
    qt6-svg-dev \
    && rm -rf /var/lib/apt/lists/*

# Debian 13 (trixie) does not package KUnifiedPush yet.
# Build the client-only static library so the resulting .deb has no external runtime dependency.
RUN git clone --depth 1 --branch "${KUNIFIEDPUSH_TAG}" https://invent.kde.org/libraries/kunifiedpush.git /tmp/kunifiedpush \
    && cmake -S /tmp/kunifiedpush -B /tmp/kunifiedpush/build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/opt/kunifiedpush \
        -DKUNIFIEDPUSH_CLIENT_ONLY=ON \
        -DBUILD_SHARED_LIBS=OFF \
        -DBUILD_TESTING=OFF \
    && cmake --build /tmp/kunifiedpush/build \
    && cmake --install /tmp/kunifiedpush/build \
    && rm -rf /tmp/kunifiedpush

WORKDIR /build
