#!/usr/bin/env bash
#
# Copy the signed binary to the iPad and run it there.
#
# Environment:
#   IPAD_HOST   required, e.g. 192.168.1.115
#   IPAD_USER   default "mobile"  (root only for permission comparisons)
#   IPAD_PORT   default 22
#   IPAD_DEST   default /var/mobile/Media/EchoDrive/.system/bin
#
# Anything after "--" is forwarded to the test binary, e.g.
#   IPAD_HOST=192.168.1.115 ./scripts/deploy.sh -- --verbose

set -euo pipefail

cd "$(dirname "$0")/.."

: "${IPAD_HOST:?set IPAD_HOST, e.g. export IPAD_HOST=192.168.1.115}"
IPAD_USER="${IPAD_USER:-mobile}"
IPAD_PORT="${IPAD_PORT:-22}"
IPAD_DEST="${IPAD_DEST:-/var/mobile/Media/EchoDrive/.system/bin}"

BIN="$(find .theos -type f -name echodrive-systest -perm -u+x 2>/dev/null | head -n1 || true)"
if [ -z "$BIN" ]; then
    echo "no binary found; run scripts/build.sh first" >&2
    exit 1
fi

ARGS=""
if [ "${1:-}" = "--" ]; then
    shift
    ARGS="$*"
fi

echo "==> target $IPAD_USER@$IPAD_HOST:$IPAD_PORT"
ssh -p "$IPAD_PORT" -o StrictHostKeyChecking=accept-new \
    "$IPAD_USER@$IPAD_HOST" "mkdir -p '$IPAD_DEST'"

echo "==> uploading $(basename "$BIN")"
scp -P "$IPAD_PORT" -o StrictHostKeyChecking=accept-new \
    "$BIN" "$IPAD_USER@$IPAD_HOST:$IPAD_DEST/echodrive-systest.new"

echo "==> installing and running"
ssh -p "$IPAD_PORT" -o StrictHostKeyChecking=accept-new \
    "$IPAD_USER@$IPAD_HOST" \
    "cd '$IPAD_DEST' && mv -f echodrive-systest.new echodrive-systest && chmod 0755 echodrive-systest && ./echodrive-systest $ARGS"
