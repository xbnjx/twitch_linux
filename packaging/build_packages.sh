#!/usr/bin/env bash
set -euo pipefail

VERSION="1.1.0"
APP_NAME="twitch-linux"
ARCH="${1:-x86_64}"

if [ "$ARCH" = "x86_64" ]; then
    BUILD_DIR="build-x86_64"
    DEB_ARCH="amd64"
    RPM_ARCH="x86_64"
    DEPS_DIR="deps/x86_64"
    CMAKE_FLAGS=""
elif [ "$ARCH" = "x86" ] || [ "$ARCH" = "i386" ]; then
    ARCH="x86"
    BUILD_DIR="build-x86"
    DEB_ARCH="i386"
    RPM_ARCH="i686"
    DEPS_DIR="deps/x86"
    CMAKE_FLAGS="-DBUILD_32BIT=ON"
else
    echo "Unsupported arch: $ARCH (use x86_64 or x86)"
    exit 1
fi

# Ensure bundled runtime dependencies exist for this architecture
if [ ! -f "$DEPS_DIR/lib/libvlc.so.5" ] || [ ! -d "$DEPS_DIR/vlc/plugins" ]; then
    echo "Bundled dependencies missing in $DEPS_DIR; fetching automatically..."
    python3 packaging/fetch_deps.py "$ARCH"
fi

cmake -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release $CMAKE_FLAGS
cmake --build "$BUILD_DIR" -j"$(nproc)"

mkdir -p dist

write_launcher() {
    local target="$1"
    cat > "$target" <<'EOF'
#!/usr/bin/env sh
APP_DIR="/usr/lib/twitch-linux"
export TWITCH_ASSET_DIR="/usr/share/twitch-linux/assets"
if [ -r "/usr/share/twitch-linux/ca-certificates.crt" ]; then
    export TWITCH_CA_BUNDLE="/usr/share/twitch-linux/ca-certificates.crt"
fi
export VLC_PLUGIN_PATH="$APP_DIR/vlc/plugins"
if [ -n "${LD_LIBRARY_PATH:-}" ]; then
    export TWITCH_ORIG_LD_LIBRARY_PATH="$LD_LIBRARY_PATH"
    export LD_LIBRARY_PATH="$APP_DIR/lib:$LD_LIBRARY_PATH"
else
    export LD_LIBRARY_PATH="$APP_DIR/lib"
fi
if [ -z "${LIBVA_DRIVERS_PATH:-}" ] && [ -d "$APP_DIR/dri" ]; then
    if grep -qs "0x8086" /sys/class/drm/card*/device/vendor 2>/dev/null; then
        if [ ! -r /usr/lib/x86_64-linux-gnu/dri/iHD_drv_video.so ] && \
           [ ! -r /usr/lib/i386-linux-gnu/dri/iHD_drv_video.so ] && \
           [ ! -r /usr/lib/dri/iHD_drv_video.so ] && \
           [ ! -r /usr/lib64/dri/iHD_drv_video.so ]; then
            export LIBVA_DRIVERS_PATH="$APP_DIR/dri"
        fi
    fi
fi
export TWITCH_BUNDLED_READY=1
exec "$APP_DIR/twitch-linux.bin" "$@"
EOF
    chmod 755 "$target"
}

# 1. Build self-contained .deb
DEB_ROOT="dist/${APP_NAME}_${VERSION}_${DEB_ARCH}"
rm -rf "$DEB_ROOT"
mkdir -p "$DEB_ROOT/DEBIAN" \
         "$DEB_ROOT/usr/bin" \
         "$DEB_ROOT/usr/lib/${APP_NAME}/lib" \
         "$DEB_ROOT/usr/lib/${APP_NAME}/vlc/plugins" \
         "$DEB_ROOT/usr/lib/${APP_NAME}/dri" \
         "$DEB_ROOT/usr/share/${APP_NAME}/assets" \
         "$DEB_ROOT/usr/share/doc/${APP_NAME}" \
         "$DEB_ROOT/usr/share/icons/hicolor/256x256/apps" \
         "$DEB_ROOT/usr/share/applications"

cp "$BUILD_DIR/twitch_linux" "$DEB_ROOT/usr/lib/${APP_NAME}/${APP_NAME}.bin"
chmod 755 "$DEB_ROOT/usr/lib/${APP_NAME}/${APP_NAME}.bin"
write_launcher "$DEB_ROOT/usr/bin/${APP_NAME}"

cp -a "$DEPS_DIR/lib/." "$DEB_ROOT/usr/lib/${APP_NAME}/lib/"
cp -a "$DEPS_DIR/vlc/plugins/." "$DEB_ROOT/usr/lib/${APP_NAME}/vlc/plugins/"
if [ -d "$DEPS_DIR/dri" ]; then
    cp -a "$DEPS_DIR/dri/." "$DEB_ROOT/usr/lib/${APP_NAME}/dri/"
fi
if [ -f "deps/common/ca-certificates.crt" ]; then
    cp "deps/common/ca-certificates.crt" "$DEB_ROOT/usr/share/${APP_NAME}/ca-certificates.crt"
fi

cp -r assets/* "$DEB_ROOT/usr/share/${APP_NAME}/assets/"
cp assets/icons/twitch-linux.png "$DEB_ROOT/usr/share/icons/hicolor/256x256/apps/${APP_NAME}.png"
cp LICENSE "$DEB_ROOT/usr/share/doc/${APP_NAME}/copyright"
cp LICENSE "$DEB_ROOT/usr/share/${APP_NAME}/LICENSE"

cat > "$DEB_ROOT/usr/share/applications/${APP_NAME}.desktop" <<EOF
[Desktop Entry]
Name=Twitch Linux
Comment=Lightweight native Twitch client for Linux
Exec=${APP_NAME}
Icon=${APP_NAME}
Type=Application
Categories=AudioVideo;Video;Network;
Terminal=false
EOF

cat > "$DEB_ROOT/DEBIAN/control" <<EOF
Package: ${APP_NAME}
Version: ${VERSION}
Section: video
Priority: optional
Architecture: ${DEB_ARCH}
Depends: libc6
Recommends: xdg-utils
Maintainer: Twitch Linux Contributors
Description: Self-contained native Twitch client for Linux (x86/x86_64)
 Ultra-lightweight native Twitch client for Linux built with C11 and SDL2,
 with all required runtime libraries and VLC media plugins bundled inside.
EOF

if command -v dpkg-deb >/dev/null 2>&1; then
    dpkg-deb --root-owner-group -Zgzip -z6 --build "$DEB_ROOT" "dist/${APP_NAME}_${DEB_ARCH}.deb"
else
    echo "dpkg-deb not found; skipping .deb build"
fi

# 2. Build self-contained .rpm
if command -v rpmbuild >/dev/null 2>&1; then
    RPM_TOP="$(pwd)/dist/rpmbuild_${RPM_ARCH}"
    rm -rf "$RPM_TOP"
    mkdir -p "$RPM_TOP"/{BUILD,RPMS,SOURCES,SPECS,SRPMS}

    cat > "$RPM_TOP/SPECS/${APP_NAME}.spec" <<EOF
%define _build_id_links none
%define __strip /bin/true
%define debug_package %{nil}

Name:           ${APP_NAME}
Version:        ${VERSION}
Release:        1%{?dist}
Summary:        Self-contained native Twitch client for Linux
License:        GPL-3.0-only
AutoReqProv:    no

%description
Ultra-lightweight native Twitch client for Linux built with C11 and SDL2,
with all required runtime libraries and VLC media plugins bundled inside.

%install
mkdir -p %{buildroot}/usr/bin
mkdir -p %{buildroot}/usr/lib/${APP_NAME}/lib
mkdir -p %{buildroot}/usr/lib/${APP_NAME}/vlc/plugins
mkdir -p %{buildroot}/usr/lib/${APP_NAME}/dri
mkdir -p %{buildroot}/usr/share/${APP_NAME}/assets
mkdir -p %{buildroot}/usr/share/licenses/${APP_NAME}
mkdir -p %{buildroot}/usr/share/icons/hicolor/256x256/apps
mkdir -p %{buildroot}/usr/share/applications
cp $(pwd)/${DEB_ROOT}/usr/bin/${APP_NAME} %{buildroot}/usr/bin/${APP_NAME}
cp $(pwd)/${BUILD_DIR}/twitch_linux %{buildroot}/usr/lib/${APP_NAME}/${APP_NAME}.bin
chmod 755 %{buildroot}/usr/bin/${APP_NAME} %{buildroot}/usr/lib/${APP_NAME}/${APP_NAME}.bin
cp -a $(pwd)/${DEPS_DIR}/lib/. %{buildroot}/usr/lib/${APP_NAME}/lib/
cp -a $(pwd)/${DEPS_DIR}/vlc/plugins/. %{buildroot}/usr/lib/${APP_NAME}/vlc/plugins/
if [ -d "$(pwd)/${DEPS_DIR}/dri" ]; then
    cp -a $(pwd)/${DEPS_DIR}/dri/. %{buildroot}/usr/lib/${APP_NAME}/dri/
fi
if [ -f "$(pwd)/deps/common/ca-certificates.crt" ]; then
    cp $(pwd)/deps/common/ca-certificates.crt %{buildroot}/usr/share/${APP_NAME}/ca-certificates.crt
fi
cp -r $(pwd)/assets/* %{buildroot}/usr/share/${APP_NAME}/assets/
cp $(pwd)/assets/icons/twitch-linux.png %{buildroot}/usr/share/icons/hicolor/256x256/apps/${APP_NAME}.png
cp $(pwd)/LICENSE %{buildroot}/usr/share/licenses/${APP_NAME}/LICENSE
cp $(pwd)/${DEB_ROOT}/usr/share/applications/${APP_NAME}.desktop %{buildroot}/usr/share/applications/

%files
/usr/bin/${APP_NAME}
/usr/lib/${APP_NAME}
/usr/share/${APP_NAME}
/usr/share/licenses/${APP_NAME}/LICENSE
/usr/share/icons/hicolor/256x256/apps/${APP_NAME}.png
/usr/share/applications/${APP_NAME}.desktop
EOF

    if [ "$RPM_ARCH" = "i686" ]; then
        setarch i386 rpmbuild --define "_topdir $RPM_TOP" --target i386 -bb "$RPM_TOP/SPECS/${APP_NAME}.spec"
        cp "$RPM_TOP/RPMS/"*/*"${APP_NAME}-${VERSION}-1."*.rpm "dist/${APP_NAME}-i386.rpm"
    else
        rpmbuild --define "_topdir $RPM_TOP" --target "$RPM_ARCH" -bb "$RPM_TOP/SPECS/${APP_NAME}.spec"
        cp "$RPM_TOP/RPMS/${RPM_ARCH}/${APP_NAME}-${VERSION}-1."*.rpm "dist/${APP_NAME}-${RPM_ARCH}.rpm"
    fi
else
    echo "rpmbuild not found; skipping .rpm build (install rpm to build .rpm)"
fi

# 3. Build self-contained AppImage AppDir
APPDIR="dist/${APP_NAME}-${VERSION}-${ARCH}.AppDir"
rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" \
         "$APPDIR/usr/lib/${APP_NAME}/lib" \
         "$APPDIR/usr/lib/${APP_NAME}/vlc/plugins" \
         "$APPDIR/usr/lib/${APP_NAME}/dri" \
         "$APPDIR/usr/share/${APP_NAME}/assets" \
         "$APPDIR/usr/share/licenses/${APP_NAME}"

cp "$BUILD_DIR/twitch_linux" "$APPDIR/usr/lib/${APP_NAME}/${APP_NAME}.bin"
chmod 755 "$APPDIR/usr/lib/${APP_NAME}/${APP_NAME}.bin"
cp -a "$DEPS_DIR/lib/." "$APPDIR/usr/lib/${APP_NAME}/lib/"
cp -a "$DEPS_DIR/vlc/plugins/." "$APPDIR/usr/lib/${APP_NAME}/vlc/plugins/"
if [ -d "$DEPS_DIR/dri" ]; then
    cp -a "$DEPS_DIR/dri/." "$APPDIR/usr/lib/${APP_NAME}/dri/"
fi
if [ -f "deps/common/ca-certificates.crt" ]; then
    cp "deps/common/ca-certificates.crt" "$APPDIR/usr/share/${APP_NAME}/ca-certificates.crt"
fi

cp -r assets/* "$APPDIR/usr/share/${APP_NAME}/assets/"
cp assets/icons/twitch-linux.png "$APPDIR/${APP_NAME}.png"
cp LICENSE "$APPDIR/LICENSE"
cp LICENSE "$APPDIR/usr/share/licenses/${APP_NAME}/LICENSE"
cp "$DEB_ROOT/usr/share/applications/${APP_NAME}.desktop" "$APPDIR/${APP_NAME}.desktop"

cat > "$APPDIR/AppRun" <<'EOF'
#!/usr/bin/env sh
HERE="$(dirname "$(readlink -f "$0")")"
APP_DIR="$HERE/usr/lib/twitch-linux"
export TWITCH_ASSET_DIR="$HERE/usr/share/twitch-linux/assets"
if [ -r "$HERE/usr/share/twitch-linux/ca-certificates.crt" ]; then
    export TWITCH_CA_BUNDLE="$HERE/usr/share/twitch-linux/ca-certificates.crt"
fi
export VLC_PLUGIN_PATH="$APP_DIR/vlc/plugins"
if [ -n "${LD_LIBRARY_PATH:-}" ]; then
    export TWITCH_ORIG_LD_LIBRARY_PATH="$LD_LIBRARY_PATH"
    export LD_LIBRARY_PATH="$APP_DIR/lib:$LD_LIBRARY_PATH"
else
    export LD_LIBRARY_PATH="$APP_DIR/lib"
fi
if [ -z "${LIBVA_DRIVERS_PATH:-}" ] && [ -d "$APP_DIR/dri" ]; then
    if grep -qs "0x8086" /sys/class/drm/card*/device/vendor 2>/dev/null; then
        if [ ! -r /usr/lib/x86_64-linux-gnu/dri/iHD_drv_video.so ] && \
           [ ! -r /usr/lib/i386-linux-gnu/dri/iHD_drv_video.so ] && \
           [ ! -r /usr/lib/dri/iHD_drv_video.so ] && \
           [ ! -r /usr/lib64/dri/iHD_drv_video.so ]; then
            export LIBVA_DRIVERS_PATH="$APP_DIR/dri"
        fi
    fi
fi
export TWITCH_BUNDLED_READY=1
cd "$HERE/usr/share/twitch-linux"
exec "$APP_DIR/twitch-linux.bin" "$@"
EOF
chmod +x "$APPDIR/AppRun"

APPIMAGETOOL=""
if command -v appimagetool >/dev/null 2>&1; then
    APPIMAGETOOL="appimagetool"
elif [ -x "$HOME/.local/bin/appimagetool" ]; then
    APPIMAGETOOL="$HOME/.local/bin/appimagetool"
fi

if [ -n "$APPIMAGETOOL" ]; then
    APP_ARCH="$ARCH"
    if [ "$APP_ARCH" = "x86" ]; then APP_ARCH="i686"; fi
    ARCH="$APP_ARCH" "$APPIMAGETOOL" --appimage-extract-and-run "$APPDIR" "dist/${APP_NAME}-${ARCH}.AppImage"
else
    echo "appimagetool not found; self-contained AppDir prepared at $APPDIR"
fi

echo "Self-contained packaging complete for $ARCH in dist/"
