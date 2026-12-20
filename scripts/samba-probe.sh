#!/usr/bin/env bash
#
# EchoDrive - Phase C0 probe.
#
# Collects the facts needed before choosing a Samba version. It installs
# nothing, needs no root, changes nothing outside $PROBE_DIR and never talks
# to the iPad. Everything it learns is written to $PROBE_DIR/summary.txt.
#
# Usage:
#   ./scripts/samba-probe.sh
#   SAMBA_VERSIONS="4.10.18 4.11.17" ./scripts/samba-probe.sh
#   SAMBA_PROBE_DIR=/some/where ./scripts/samba-probe.sh
#
# What it answers:
#   1. does this host's python3 run the old Samba configure at all?
#   2. which configure switches exist in each candidate version?
#   3. does a native configure pass, and if not, which dependency is missing?
#   4. is waf present so the cross-compile step can be attempted next?
#
# Override the native configure switches with SAMBA_CONFIGURE_ARGS, e.g.
#   SAMBA_CONFIGURE_ARGS="--without-ad-dc --disable-python --without-json" ./scripts/samba-probe.sh

set -uo pipefail

PROBE_DIR="${SAMBA_PROBE_DIR:-$HOME/samba-probe}"
VERSIONS="${SAMBA_VERSIONS:-4.10.18 4.11.17}"
PYTHON="${PYTHON:-python3}"

# Configure switches for the native probe. --without-json skips the jansson
# dependency (JSON is only needed for AD DC / net JSON printers).
CONFIGURE_ARGS_STR="${SAMBA_CONFIGURE_ARGS:---without-ad-dc --disable-python --without-json --without-libarchive --without-acl-support --without-systemd --without-gettext --without-ldb-lmdb --without-ldap --without-ads --without-winbind --without-pam --without-ntvfs-fileserver --without-lttng}"
read -r -a CONFIGURE_ARGS <<< "$CONFIGURE_ARGS_STR"

# Samba 4.10 test snippets predate C23. GCC 14/15 make implicit-int and
# implicit function declarations errors by default, so old configure tests
# (the credential checks in source3/lib/util_sec.c) fail to compile. Relax
# only those diagnostics; the language standard is not touched.
export CFLAGS="${CFLAGS:--Wno-error=implicit-int -Wno-error=implicit-function-declaration -Wno-error=int-conversion -Wno-error=incompatible-pointer-types}"

say() { printf '%s\n' "$*"; }
hr()  { printf '%s\n' '============================================================'; }

if ! command -v "$PYTHON" >/dev/null 2>&1; then
    say "python interpreter '$PYTHON' not found"
    exit 1
fi

if command -v curl >/dev/null 2>&1; then
    FETCH=(curl -fsSL -o)
elif command -v wget >/dev/null 2>&1; then
    FETCH=(wget -q -O)
else
    say "neither curl nor wget is available"
    exit 1
fi

# Run a command inside a source tree with output captured to a log file.
run_in() {
    local dir="$1" log="$2"
    shift 2
    ( cd "$dir" && "$@" ) > "$log" 2>&1
}

mkdir -p "$PROBE_DIR"
SUMMARY="$PROBE_DIR/summary.txt"
: > "$SUMMARY"

say "EchoDrive Samba probe"
say "  host    : $(uname -srm)"
say "  python  : $("$PYTHON" --version 2>&1)"
say "  THEOS   : ${THEOS:-<unset>}"
if [ -n "${THEOS:-}" ] && [ -x "$THEOS/bin/ldid" ]; then
    say "  ldid    : $THEOS/bin/ldid"
else
    say "  ldid    : not at \$THEOS/bin/ldid (build.sh searches the toolchain)"
fi
say "  workdir : $PROBE_DIR"
say ""
say "available python interpreters:"
for cand in python3 python3.9 python3.10 python3.11 python3.12 python3.13 python3.14; do
    if command -v "$cand" >/dev/null 2>&1; then
        cver=$("$cand" --version 2>&1)
        if "$cand" -c 'import imp' >/dev/null 2>&1; then
            cimp="imp ok"
        else
            cimp="no imp"
        fi
        say "  $cand -> $cver ($cimp)"
    fi
done
say ""

for ver in $VERSIONS; do
    hr
    say "== Samba $ver =="

    tgz="$PROBE_DIR/samba-$ver.tar.gz"
    src="$PROBE_DIR/samba-$ver"
    help="$PROBE_DIR/help-$ver.txt"
    clog="$PROBE_DIR/configure-$ver.log"

    if [ ! -f "$tgz" ]; then
        url="https://download.samba.org/pub/samba/stable/samba-$ver.tar.gz"
        say "  download $url"
        if ! "${FETCH[@]}" "$tgz.part" "$url"; then
            say "  DOWNLOAD FAILED"
            rm -f "$tgz.part"
            printf 'Samba %s: download failed\n' "$ver" >> "$SUMMARY"
            continue
        fi
        mv "$tgz.part" "$tgz"
    fi
    say "  sha256  : $(sha256sum "$tgz" | awk '{print $1}')"

    if [ ! -d "$src" ]; then
        if ! tar -xzf "$tgz" -C "$PROBE_DIR"; then
            say "  EXTRACT FAILED"
            printf 'Samba %s: extract failed\n' "$ver" >> "$SUMMARY"
            continue
        fi
    fi

    # A release tarball ships a configure script that is either a python
    # script or a wrapper around waf. Follow whatever the shebang says.
    if head -n1 "$src/configure" 2>/dev/null | grep -q python; then
        CONFIG=("$PYTHON" ./configure)
    else
        CONFIG=(./configure)
    fi

    if run_in "$src" "$help" "${CONFIG[@]}" --help; then
        say "  configure --help : OK"
    else
        say "  configure --help : FAILED"
        tail -n 6 "$help" | sed 's/^/    /'
        if grep -q "No module named 'imp'" "$help"; then
            say "    -> bundled waf needs the 'imp' module, removed in Python 3.12"
            say "    -> rerun with an older interpreter: PYTHON=python3.10 ./scripts/samba-probe.sh"
        fi
        printf 'Samba %s: configure --help failed (host python?)\n' "$ver" >> "$SUMMARY"
        continue
    fi

    for opt in --without-ad-dc --disable-python --without-gnutls --without-ldap --without-ads --disable-cups; do
        if grep -q -- "$opt" "$help"; then
            say "    option present : $opt"
        else
            say "    option missing : $opt"
        fi
    done

    if grep -qi 'cross' "$help"; then
        say "    cross-related mentions in --help:"
        grep -i 'cross' "$help" | head -n 5 | sed 's/^/      /'
    else
        say "    --help mentions no cross-compile switches (waf options live elsewhere)"
    fi

    say "    feature options found in --help:"
    grep -iE 'ads|ldap|cups|gnutls|json|python|readline|pam' "$help" | head -n 12 | sed 's/^/      /'

    if [ -f "$src/buildtools/bin/waf" ]; then
        say "  waf             : present"
    else
        say "  waf             : NOT found in buildtools/bin"
    fi

    say "  native configure: $CONFIGURE_ARGS_STR"
    if run_in "$src" "$clog" "${CONFIG[@]}" "${CONFIGURE_ARGS[@]}"; then
        say "    OK"
        printf 'Samba %s: native configure OK (%s)\n' "$ver" "$CONFIGURE_ARGS_STR" >> "$SUMMARY"
    else
        say "    FAILED - missing dependency or host python issue:"
        tail -n 8 "$clog" | sed 's/^/      /'
        if [ -f "$src/bin/config.log" ]; then
            say "    compiler diagnostics from bin/config.log:"
            grep -iE 'error:|implicit|undefined reference' "$src/bin/config.log" | tail -n 5 | sed 's/^/      /'
        fi
        if grep -qi 'jansson' "$clog"; then
            say "    -> jansson is optional: --without-json disables it"
        fi
        if grep -qi 'libarchive' "$clog"; then
            say "    -> libarchive is optional: --without-libarchive disables it"
        fi
        if grep -qi 'ACL support not found' "$clog"; then
            say "    -> ACL support is optional: --without-acl-support disables it"
        fi
        if grep -qi 'LDAP support not found' "$clog"; then
            say "    -> LDAP support is optional: --without-ldap disables it"
        fi
        printf 'Samba %s: native configure FAILED (see %s)\n' "$ver" "$clog" >> "$SUMMARY"
    fi
done

hr
say "summary ($SUMMARY):"
cat "$SUMMARY"
