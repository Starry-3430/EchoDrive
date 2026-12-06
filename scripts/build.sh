#!/usr/bin/env bash
#
# Build and sign the EchoDrive System Test binary.
#
# Runs on the Ubuntu VM only. Theos has no Windows host support, so this
# script exists precisely so the Windows side never tries to compile.

set -euo pipefail

cd "$(dirname "$0")/.."

if [ -z "${THEOS:-}" ]; then
    echo "THEOS is not set; run: export THEOS=\"\$HOME/theos\"" >&2
    exit 1
fi

if [ ! -f "$THEOS/makefiles/common.mk" ]; then
    echo "THEOS points at '$THEOS' but makefiles/common.mk is missing" >&2
    exit 1
fi

echo "==> Theos : $THEOS"
echo "==> make"
make clean >/dev/null 2>&1 || true
make

# Theos links into .theos/obj/... whose layout depends on the version, so the
# binary is located instead of hardcoded.
BIN="$(find .theos -type f -name echodrive-systest -perm -u+x 2>/dev/null | head -n1 || true)"
if [ -z "$BIN" ]; then
    echo "build reported success but no echodrive-systest binary was found" >&2
    exit 1
fi

LDID="$THEOS/bin/ldid"
if [ ! -x "$LDID" ]; then
    echo "ldid not executable at $LDID" >&2
    exit 1
fi

echo "==> sign"
"$LDID" -S "$BIN"

echo
echo "binary : $BIN"
echo "size   : $(wc -c < "$BIN") bytes"

if command -v file >/dev/null 2>&1; then
    file "$BIN"
fi

echo
echo "next   : IPAD_HOST=<ipad-ip> ./scripts/deploy.sh"
