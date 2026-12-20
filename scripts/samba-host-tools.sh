#!/usr/bin/env bash
#
# EchoDrive - build the two HOST tools Samba's bundled Heimdal needs.
#
# Samba 4.10's use_hostcc support bit-rotted (confirmed on samba-technical,
# Oct 2019): asn1_compile and compile_et end up built for arm64 and then
# cannot run on the x86_64 build host. The workaround used by embedded
# vendors is to build those two tools natively and let the cross configure
# find them with --bundled-libraries='!asn1_compile,!compile_et'.
#
# Run this AFTER scripts/samba-probe.sh has configured the native tree.
# Result: $PROBE_DIR/hostbin/asn1_compile and compile_et (x86_64 ELF).
#
# Environment: SAMBA_VERSION, SAMBA_PROBE_DIR, PYTHON.

set -uo pipefail

PROBE_DIR="${SAMBA_PROBE_DIR:-$HOME/samba-probe}"
VERSION="${SAMBA_VERSION:-4.10.18}"
SRC="$PROBE_DIR/samba-$VERSION"
HOSTBIN="$PROBE_DIR/hostbin"
PYTHON="${PYTHON:-python3.10}"
export PYTHON

say() { printf '%s\n' "$*"; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

command -v "$PYTHON" >/dev/null 2>&1 || die "python interpreter '$PYTHON' not found"
[ -f "$SRC/configure" ] || die "Samba source not found at $SRC; run scripts/samba-probe.sh first"
[ -d "$SRC/bin" ] || die "$SRC is not configured yet; run scripts/samba-probe.sh first"

# Host gcc 15 / glibc 2.35+: Samba 4.10's memset_s fallback calls
# memset_explicit() with the memset_s argument order (4 args) while the C23
# function takes (void *, int, size_t). Patch only the native tree.
if grep -q 'memset_explicit(dest, destsz, ch, count);' "$SRC/lib/replace/replace.c"; then
    say "== patching native memset_explicit() call for glibc 2.35+ =="
    sed -i 's/memset_explicit(dest, destsz, ch, count);/memset_explicit(dest, ch, count);/' "$SRC/lib/replace/replace.c"
fi

say "== building asn1_compile and compile_et (native x86_64) =="
cd "$SRC" || exit 1
"$PYTHON" ./buildtools/bin/waf build --targets=asn1_compile,compile_et || die "native host tools build failed"

mkdir -p "$HOSTBIN"
cp -f bin/asn1_compile bin/compile_et "$HOSTBIN/" || die "copy failed"

say ""
say "host tools:"
file "$HOSTBIN/asn1_compile" "$HOSTBIN/compile_et" 2>/dev/null || true
ls -l "$HOSTBIN"
say ""
say "next: run scripts/samba-cross-probe.sh"
