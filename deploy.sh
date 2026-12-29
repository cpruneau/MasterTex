#!/bin/bash
# Build MasterTex in Release mode and make a self-contained MasterTex.app
# (Qt libraries bundled inside), plus a .dmg to hand to other people.
#
#   ./deploy.sh                 # app + dmg in dist/
#   ./deploy.sh --no-dmg        # app only
#   QT_DIR=/path/to/Qt/6.x/macos ./deploy.sh   # use a specific Qt
#   SIGN_ID="Some Certificate" ./deploy.sh     # sign with a specific certificate
#
# Signing: macOS remembers privacy permissions (Documents, Desktop, Dropbox...)
# by the app's signing identity. With an ad hoc signature that identity changes
# on every rebuild, so macOS keeps asking again. If a code-signing certificate
# named "MasterTex Code Signing" is in your keychain (see the user manual,
# building.html), it is used automatically and permissions are remembered.
set -euo pipefail
cd "$(dirname "$0")"

MAKE_DMG=1
[[ "${1:-}" == "--no-dmg" ]] && MAKE_DMG=0

# ---- find Qt ---------------------------------------------------------------
if [[ -z "${QT_DIR:-}" ]]; then
    for c in "$HOME/Developer/Qt6/6.12.0/macos" $(ls -d "$HOME"/Qt/6.*/macos "$HOME"/Developer/Qt*/6.*/macos 2>/dev/null | sort -V -r); do
        [[ -d "$c/lib/cmake/Qt6" ]] && { QT_DIR="$c"; break; }
    done
fi
if [[ -z "${QT_DIR:-}" ]] && command -v brew >/dev/null && [[ -d "$(brew --prefix qt 2>/dev/null)" ]]; then
    QT_DIR="$(brew --prefix qt)"
fi
if [[ -z "${QT_DIR:-}" ]]; then
    echo "Could not find Qt 6. Run again with QT_DIR=/path/to/Qt/6.x/macos ./deploy.sh" >&2
    exit 1
fi
echo "==> Using Qt at $QT_DIR"

# ---- build -----------------------------------------------------------------

/Applications/CMake.app/Contents/bin/cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT_DIR"
/Applications/CMake.app/Contents/bin/cmake --build build-release -j"$(sysctl -n hw.ncpu)"

# ---- bundle Qt into the app ------------------------------------------------
# Start from the build-tree app: unlike an installed copy it still carries an
# rpath to $QT_DIR/lib, so macdeployqt can resolve every @rpath/Qt*.framework.
rm -rf dist
mkdir -p dist
cp -R build-release/MasterTex.app dist/
APP="dist/MasterTex.app"

MACDEPLOYQT="$QT_DIR/bin/macdeployqt"
[[ -x "$MACDEPLOYQT" ]] || { echo "macdeployqt not found at $MACDEPLOYQT" >&2; exit 1; }
echo "==> Bundling Qt with macdeployqt"
"$MACDEPLOYQT" "$APP" -libpath="$QT_DIR/lib" -verbose=1

# Drop the build-time rpath to the Qt install so the app only ever loads the
# frameworks inside the bundle (macdeployqt adds @executable_path/../Frameworks).
EXE="$APP/Contents/MacOS/MasterTex"
for rp in $(otool -l "$EXE" | awk '/cmd LC_RPATH/{getline; getline; print $2}'); do
    if [[ "$rp" != @* ]]; then
        echo "    removing rpath $rp"
        install_name_tool -delete_rpath "$rp" "$EXE"
    fi
done
otool -l "$EXE" | awk '/cmd LC_RPATH/{getline; getline; print "    rpath: " $2}'

# ---- licences of Qt, Yrs and the other libraries -----------------------------
# Must come before signing: the signature covers these files.
echo "==> Adding third-party licences"
LICENSES="$APP/Contents/Resources/licenses"
mkdir -p "$LICENSES"
for f in NOTICES.txt LGPL-3.0.txt GPL-3.0.txt Rust-libraries.txt; do
    cp "build-release/licenses/$f" "$LICENSES/"   # stops here if one is missing
done
# Qt's own lists of the software inside it, for exactly this version (Qt 6.8 and later)
for m in qtbase qtsvg qtwebengine; do
    found=0
    for f in "$QT_DIR/sbom/$m"-*.spdx; do
        [[ -f "$f" ]] || continue
        cp "$f" "$LICENSES/"
        found=1
    done
    [[ $found == 1 ]] || echo "    note: no $m list in $QT_DIR/sbom; NOTICES.txt links to Qt's web page instead"
done

# Bundling rewrites library paths, which breaks code signatures; Apple Silicon
# refuses to run unsigned code, so re-sign the whole bundle.
if [[ -z "${SIGN_ID:-}" ]]; then
    if security find-identity -v -p codesigning 2>/dev/null | grep -q '"MasterTex Code Signing"'; then
        SIGN_ID="MasterTex Code Signing"
    else
        SIGN_ID="-"
    fi
fi
if [[ "$SIGN_ID" == "-" ]]; then
    echo "==> Signing (ad hoc: macOS will ask for folder permissions again after each rebuild)"
else
    echo "==> Signing with \"$SIGN_ID\""
fi
codesign --force --deep --sign "$SIGN_ID" "$APP"
codesign --verify --deep --strict "$APP" && echo "    signature OK"

# ---- check nothing still points at the Qt install ----------------------------
echo "==> Checking for links outside the bundle"
BAD=0
while IFS= read -r f; do
    if otool -L "$f" 2>/dev/null | tail -n +2 | grep -q "$QT_DIR"; then
        echo "    still linked to $QT_DIR: $f"; BAD=1
    fi
done < <(find "$APP/Contents" -type f \( -perm -u+x -o -name '*.dylib' \))
[[ $BAD == 0 ]] && echo "    OK: Qt is fully inside the app"

du -sh "$APP"

# ---- optional .dmg -----------------------------------------------------------
if [[ $MAKE_DMG == 1 ]]; then
    VERSION=$(/usr/libexec/PlistBuddy -c "Print CFBundleShortVersionString" "$APP/Contents/Info.plist" 2>/dev/null || echo 0)
    STAGE=$(mktemp -d)
    cp -R "$APP" "$STAGE/"
    ln -s /Applications "$STAGE/Applications"
    cp -R "$LICENSES" "$STAGE/Third-Party Licenses"
    hdiutil create -volname MasterTex -srcfolder "$STAGE" -ov -format UDZO "dist/MasterTex-$VERSION.dmg" >/dev/null
    rm -rf "$STAGE"
    echo "==> dist/MasterTex-$VERSION.dmg"
fi
echo "==> Done: $APP"
