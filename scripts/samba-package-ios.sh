#!/usr/bin/env bash
#
# EchoDrive - pack the cross-built Samba for iOS.
#
# Build first (scripts/samba-build.sh). This script:
#   1. copies smbd, nmbd, smbpasswd, pdbedit and the full closure of dylibs
#   2. rewrites the build-tree absolute install names to @loader_path relative
#      paths (binaries use @loader_path/../lib, dylibs use @loader_path)
#   3. signs every Mach-O with ldid -S
#   4. verifies no build-tree paths remain and writes a tarball
#
# Output: $PROBE_DIR/ios-package/{bin,lib} and
#         $PROBE_DIR/echodrive-samba-$VERSION-ios.tar.gz
#
# Environment: SAMBA_VERSION, SAMBA_PROBE_DIR, THEOS,
#              SAMBA_PACKAGE_BINARIES (default "smbd nmbd smbpasswd pdbedit").

set -uo pipefail

PROBE_DIR="${SAMBA_PROBE_DIR:-$HOME/samba-probe}"
VERSION="${SAMBA_VERSION:-4.10.18}"
XSRC="$PROBE_DIR/samba-$VERSION-ios"
PKG="$PROBE_DIR/ios-package"
TARBALL="$PROBE_DIR/echodrive-samba-$VERSION-ios.tar.gz"
THEOS="${THEOS:-$HOME/theos}"
TC="$THEOS/toolchain/linux/iphone/bin"
INST="$TC/install_name_tool"
OTOOL="$TC/otool"
LDID="$TC/ldid"
BINARIES="${SAMBA_PACKAGE_BINARIES:-smbd nmbd smbpasswd pdbedit}"

say() { printf '%s\n' "$*"; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

[ -e "$XSRC/bin/smbd" ] || die "cross build not found at $XSRC; run scripts/samba-build.sh first"
[ -x "$INST" ] || die "install_name_tool not found at $INST"
[ -x "$OTOOL" ] || die "otool not found at $OTOOL"
[ -x "$LDID" ] || die "ldid not found at $LDID"

rm -rf "$PKG" || die "cannot clean $PKG"
mkdir -p "$PKG/bin" "$PKG/lib" || die "cannot create $PKG"
ERRLOG="$PKG/.errors"
: > "$ERRLOG"
: > "$PKG/.queue"

# --- 1. binaries and dependency closure ---------------------------------
for b in $BINARIES; do
    if [ ! -e "$XSRC/bin/$b" ]; then
        say "WARNING: $XSRC/bin/$b is missing, skipping"
        continue
    fi
    cp -L "$XSRC/bin/$b" "$PKG/bin/$b" || die "copy failed: $b"
    echo "$PKG/bin/$b" >> "$PKG/.queue"
done

i=0
while [ "$i" -lt "$(wc -l < "$PKG/.queue")" ]; do
    f="$(sed -n "$((i+1))p" "$PKG/.queue")"
    i=$((i+1))
    "$OTOOL" -L "$f" 2>/dev/null | awk 'NR>1 {print $1}' | while read -r dep; do
        case "$dep" in
            "$XSRC"/*)
                n="$(basename "$dep")"
                if [ ! -f "$PKG/lib/$n" ]; then
                    cp -L "$dep" "$PKG/lib/$n" && echo "$PKG/lib/$n" >> "$PKG/.queue"
                fi
                ;;
        esac
    done
done
say "binaries: $(ls "$PKG/bin" | wc -l)   libs: $(ls "$PKG/lib" | wc -l)"

# --- 2. rewrite install names -------------------------------------------
for f in "$PKG"/lib/*.dylib; do
    "$INST" -id "@rpath/$(basename "$f")" "$f" 2>> "$ERRLOG"
done
for f in "$PKG"/bin/*; do
    "$OTOOL" -L "$f" 2>/dev/null | awk 'NR>1 {print $1}' | grep "^$XSRC/" | while read -r dep; do
        "$INST" -change "$dep" "@loader_path/../lib/$(basename "$dep")" "$f" 2>> "$ERRLOG"
    done
done
for f in "$PKG"/lib/*.dylib; do
    "$OTOOL" -L "$f" 2>/dev/null | awk 'NR>1 {print $1}' | grep "^$XSRC/" | while read -r dep; do
        "$INST" -change "$dep" "@loader_path/$(basename "$dep")" "$f" 2>> "$ERRLOG"
    done
done

# --- 3. sign -------------------------------------------------------------
signed=0
for f in "$PKG"/bin/* "$PKG"/lib/*.dylib; do
    if "$LDID" -S "$f" 2>> "$ERRLOG"; then
        signed=$((signed+1))
    else
        say "WARNING: ldid failed for $f"
    fi
done
say "signed: $signed"

# --- 4. verify and tar ---------------------------------------------------
remain=0
for f in "$PKG"/bin/* "$PKG"/lib/*.dylib; do
    if "$OTOOL" -L "$f" 2>/dev/null | grep -q "$XSRC/"; then
        say "REMAINS: $f"
        remain=$((remain+1))
    fi
done
if [ "$remain" -ne 0 ]; then
    die "$remain file(s) still reference the build tree"
fi
say "no build-tree references remain"

rm -f "$TARBALL"
tar czf "$TARBALL" -C "$PROBE_DIR" ios-package || die "tar failed"
say ""
say "package : $PKG"
say "tarball : $TARBALL ($(du -h "$TARBALL" | cut -f1))"
say "sample  :"
"$OTOOL" -L "$PKG/bin/smbd" 2>/dev/null | head -n 5
