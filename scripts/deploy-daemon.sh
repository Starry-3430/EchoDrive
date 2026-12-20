#!/usr/bin/env bash
#
# Install the EchoDrive daemon and its LaunchDaemon on the iPad.
#
# Requires root SSH (ssh/scp prompt for the password unless keys are set up).
#   IPAD_HOST=192.168.137.240 ./scripts/deploy-daemon.sh
#
# What it does:
#   - installs /usr/local/bin/echodrive (from the Theos build)
#   - installs /Library/LaunchDaemons/com.echodrive.daemon.plist
#   - removes the old com.echodrive.smbd job (smbd is now a child of the daemon)
#   - loads the daemon; the daemon starts and supervises smbd
#
# Environment: IPAD_HOST (required), IPAD_USER (default root), IPAD_PORT (22)

set -euo pipefail

cd "$(dirname "$0")/.."

: "${IPAD_HOST:?set IPAD_HOST, e.g. export IPAD_HOST=192.168.137.240}"
IPAD_USER="${IPAD_USER:-root}"
IPAD_PORT="${IPAD_PORT:-22}"

BIN="$(find .theos -type f -name echodrive -perm -u+x 2>/dev/null | head -n1 || true)"
if [ -z "$BIN" ]; then
    echo "no echodrive binary found; run scripts/build.sh first" >&2
    exit 1
fi
PLIST="config/launchd/com.echodrive.daemon.plist"
if [ ! -f "$PLIST" ]; then
    echo "missing $PLIST" >&2
    exit 1
fi

SSH=(ssh -p "$IPAD_PORT" -o StrictHostKeyChecking=accept-new "$IPAD_USER@$IPAD_HOST")
SCP=(scp -P "$IPAD_PORT" -o StrictHostKeyChecking=accept-new)

echo "==> target $IPAD_USER@$IPAD_HOST:$IPAD_PORT"
"${SSH[@]}" "mkdir -p /usr/local/bin"

echo "==> uploading $(basename "$BIN") and $PLIST"
"${SCP[@]}" "$BIN" "$IPAD_USER@$IPAD_HOST:/usr/local/bin/echodrive.new"
"${SCP[@]}" "$PLIST" "$IPAD_USER@$IPAD_HOST:/Library/LaunchDaemons/com.echodrive.daemon.plist"

echo "==> switching to the EchoDrive daemon"
"${SSH[@]}" 'set -e
chmod 0755 /usr/local/bin/echodrive.new
mv -f /usr/local/bin/echodrive.new /usr/local/bin/echodrive

launchctl unload -w /Library/LaunchDaemons/com.echodrive.daemon.plist 2>/dev/null || true
launchctl unload -w /Library/LaunchDaemons/com.echodrive.smbd.plist 2>/dev/null || true
rm -f /Library/LaunchDaemons/com.echodrive.smbd.plist

killall smbd 2>/dev/null || true
killall echodrive 2>/dev/null || true
sleep 1

launchctl load -w /Library/LaunchDaemons/com.echodrive.daemon.plist
sleep 3

echo "--- launchctl ---"
launchctl list | grep -iE "echodrive" || true
echo "--- processes ---"
ps -o pid,user,args -ax | grep -E "echodrive --daemon|smbd -F" | grep -v grep | head -10
echo "--- daemon log ---"
tail -n 10 /var/log/echodrive-daemon.err.log 2>/dev/null || true'
