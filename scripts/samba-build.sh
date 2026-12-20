#!/usr/bin/env bash
#
# EchoDrive - build targets in the configured cross tree (arm64 iOS).
#
# Run scripts/samba-cross-probe.sh (configure) and scripts/samba-host-tools.sh
# (native asn1_compile/compile_et) first. Usage:
#
#   ./scripts/samba-build.sh                       # smbd/smbd + nmbd
#   ./scripts/samba-build.sh alloc samba-util     # other targets
#
# Environment: SAMBA_VERSION, SAMBA_PROBE_DIR, PYTHON.

set -uo pipefail

PROBE_DIR="${SAMBA_PROBE_DIR:-$HOME/samba-probe}"
VERSION="${SAMBA_VERSION:-4.10.18}"
XSRC="$PROBE_DIR/samba-$VERSION-ios"
HOSTBIN="$PROBE_DIR/hostbin"
PYTHON="${PYTHON:-python3.10}"
export PYTHON

die() { printf 'error: %s\n' "$*" >&2; exit 1; }

command -v "$PYTHON" >/dev/null 2>&1 || die "python interpreter '$PYTHON' not found"
[ -x "$HOSTBIN/asn1_compile" ] && [ -x "$HOSTBIN/compile_et" ] || \
    die "host tools missing in $HOSTBIN; run scripts/samba-host-tools.sh first"
[ -f "$XSRC/configure" ] || die "cross tree not found at $XSRC; run scripts/samba-cross-probe.sh first"

export PATH="$HOSTBIN:$PATH"
export ASN1_COMPILE="$HOSTBIN/asn1_compile"
export COMPILE_ET="$HOSTBIN/compile_et"

TARGETS="${1:-smbd/smbd,nmbd}"

cd "$XSRC" || exit 1
printf '== building %s ==\n' "$TARGETS"
"$PYTHON" ./buildtools/bin/waf build --targets="$TARGETS"
