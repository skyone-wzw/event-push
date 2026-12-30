#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
LINUX_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
OUT_DIR="${SCRIPT_DIR}/out"
IMAGE_NAME="eventpush-deb13-builder:trixie"
RUNTIME_IMAGE="debian:trixie"

NO_CACHE=0
RUN_TEST=0
TEST_ONLY=0

usage() {
    cat <<'EOF'
Usage: build.sh [OPTIONS]

Build a Debian 13 (trixie) .deb package for EventPush inside a Docker container.
Note: This build script is for testing only; automated CI packaging will be added later.

Options:
  --no-cache    Rebuild the builder Docker image without cache
  --test        Install the built .deb in a clean debian:trixie container and smoke-test it
  --test-only   Skip building and run the smoke test on the existing .deb in out/
  -h, --help    Show this help message
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --no-cache)
            NO_CACHE=1
            shift
            ;;
        --test)
            RUN_TEST=1
            shift
            ;;
        --test-only)
            RUN_TEST=1
            TEST_ONLY=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            usage >&2
            exit 1
            ;;
    esac
done

if ! command -v docker >/dev/null 2>&1; then
    echo "Error: docker is required but not found in PATH." >&2
    exit 1
fi

HOST_UID="$(id -u)"
HOST_GID="$(id -g)"

build_deb() {
    local docker_build_args=()
    if [[ "${NO_CACHE}" -eq 1 ]]; then
        docker_build_args+=(--no-cache)
    fi

    echo "==> Building Debian 13 builder image (${IMAGE_NAME})..."
    docker build "${docker_build_args[@]}" -t "${IMAGE_NAME}" -f "${SCRIPT_DIR}/Dockerfile" "${SCRIPT_DIR}"

    mkdir -p "${OUT_DIR}"
    rm -f "${OUT_DIR}"/*.deb "${OUT_DIR}"/*.ddeb "${OUT_DIR}"/*.changes "${OUT_DIR}"/*.buildinfo

    echo "==> Building .deb package inside container..."
    docker run --rm \
        -v "${LINUX_DIR}:/src:ro" \
        -v "${OUT_DIR}:/out" \
        -e "HOST_UID=${HOST_UID}" \
        -e "HOST_GID=${HOST_GID}" \
        "${IMAGE_NAME}" \
        bash -euo pipefail -c '
            rm -rf /tmp/build
            mkdir -p /tmp/build/eventpush
            tar -C /src \
                --exclude="./build" \
                --exclude="./cmake-build-*" \
                --exclude="./archlinux" \
                --exclude="./debian/out" \
                -cf - . | tar -C /tmp/build/eventpush -xf -
            chmod +x /tmp/build/eventpush/debian/rules

            cd /tmp/build/eventpush
            dpkg-buildpackage -us -uc -b

            cp -v /tmp/build/*.deb /tmp/build/*.changes /tmp/build/*.buildinfo /out/ 2>/dev/null || true
            chown -R "${HOST_UID}:${HOST_GID}" /out
        '

    echo "==> Build complete. Artifacts in ${OUT_DIR}:"
    ls -lh "${OUT_DIR}"
}

test_deb() {
    local deb_file
    deb_file="$(find "${OUT_DIR}" -maxdepth 1 -name 'eventpush_*.deb' ! -name '*-dbgsym_*' | head -n 1 || true)"
    if [[ -z "${deb_file}" ]]; then
        echo "Error: no eventpush_*.deb found in ${OUT_DIR}. Run without --test-only first." >&2
        exit 1
    fi

    local deb_name
    deb_name="$(basename "${deb_file}")"

    echo "==> Testing ${deb_name} in a clean ${RUNTIME_IMAGE} container..."
    docker run --rm \
        -v "${OUT_DIR}:/out:ro" \
        "${RUNTIME_IMAGE}" \
        bash -euo pipefail -c "
            export DEBIAN_FRONTEND=noninteractive
            apt-get update -qq
            apt-get install -y --no-install-recommends dbus-daemon \"/out/${deb_name}\"

            echo '==> Installed package metadata:'
            dpkg -s eventpush

            echo '==> Installed files:'
            dpkg -L eventpush

            echo '==> Shared library check (ldd /usr/bin/eventpush):'
            ldd /usr/bin/eventpush | grep 'not found' && exit 1 || true

            echo '==> Smoke-testing /usr/bin/eventpush under dbus-run-session + offscreen Qt:'
            set +e
            dbus-run-session -- env \
                QT_QPA_PLATFORM=offscreen \
                XDG_CONFIG_HOME=/tmp/xdg-config \
                XDG_DATA_HOME=/tmp/xdg-data \
                timeout 5s /usr/bin/eventpush >/tmp/eventpush.log 2>&1
            rc=\$?
            set -e

            cat /tmp/eventpush.log
            # timeout(1) returns 124 when the GUI app stays alive until the 5s timeout.
            if [[ \${rc} -ne 124 && \${rc} -ne 0 ]]; then
                echo \"Error: eventpush exited unexpectedly with code \${rc}\" >&2
                exit \${rc}
            fi
            echo '==> Smoke test passed (eventpush started and remained healthy for 5s).'
        "
}

if [[ "${TEST_ONLY}" -eq 0 ]]; then
    build_deb
fi

if [[ "${RUN_TEST}" -eq 1 ]]; then
    test_deb
fi
