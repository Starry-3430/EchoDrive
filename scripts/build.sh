#!/usr/bin/env bash
#
# Build and sign the EchoDrive binaries.
#
# Runs on the Ubuntu VM only. Theos has no Windows host support, so this
# script exists precisely so the Windows side never tries to compile.
#
# Produces:
#   echodrive          production binary (System Test / --serve / --daemon)
#   echodrive-systest  same sources under the original Phase A/B name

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

# Theos links into .theos/obj/... whose layout depends on the version, so each
# binary is located instead of hardcoded.
# Theos already signed the binaries while linking. Locate a standalone ldid
# for a defensive re-sign: different Theos layouts keep it in different places.
LDID=""
if [ -x "$THEOS/bin/ldid" ]; then
    LDID="$THEOS/bin/ldid"
elif command -v ldid >/dev/null 2>&1; then
    LDID="$(command -v ldid)"
else
    LDID="$(find "$THEOS/toolchain" -type f -name ldid -perm -u+x 2>/dev/null | head -n1 || true)"
fi

for TOOL in echodrive echodrive-systest; do
    BIN="$(find .theos -type f -name "$TOOL" -perm -u+x 2>/dev/null | head -n1 || true)"
    if [ -z "$BIN" ]; then
        echo "build reported success but no $TOOL binary was found" >&2
        exit 1
    fi
    if [ -n "$LDID" ]; then
        echo "==> sign $TOOL with $LDID"
        "$LDID" -S "$BIN"
    else
        echo "==> $TOOL: no standalone ldid found; relying on Theos signing step"
    fi
    echo
    echo "binary : $BIN"
    echo "size   : $(wc -c < "$BIN") bytes"
    if command -v file >/dev/null 2>&1; then
        file "$BIN"
    fi
done

echo
echo "next   : IPAD_HOST=<ipad-ip> ./scripts/deploy-daemon.sh   # daemon + LaunchDaemon"
echo "         IPAD_HOST=<ipad-ip> ./scripts/deploy.sh          # System Test / echo"
