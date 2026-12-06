#!/bin/bash
# Makes the Linux packages from a release build:
#   YeetDownloader-<version>-x86_64.AppImage
#   YeetDownloader-<version>-linux-x86_64.tar.xz  (install-app.sh / uninstall-app.sh inside)
# Both hold the app with Qt and the libraries it needs. They run on systems as
# new as the one that built them (glibc), so release builds come from an older
# system (CI: Ubuntu 24.04). yt-dlp isn't included: the app sets it up itself.
#
# Usage: release/linux/make-packages.sh <build folder> <output folder>
# Needs: the Qt the build used (qmake6 / qmake on PATH, or QMAKE=/path/to/qmake), curl.
# The packaging tools are downloaded once into TOOLS (default: <output folder>/tools).
set -euo pipefail

build="$(cd "$1" && pwd)"
mkdir -p "$2"
out="$(cd "$2" && pwd)"
here="$(cd "$(dirname "$0")" && pwd)"
project="$(cd "$here/../.." && pwd)"
version=$(sed -n 's/^project(YeetDownloader VERSION \([0-9.]*\).*/\1/p' "$project/CMakeLists.txt")
program=appYeetDownloader

export ARCH=x86_64
export APPIMAGE_EXTRACT_AND_RUN=1 # the tools are AppImages too; no FUSE needed
export NO_STRIP=1                 # linuxdeploy's own strip is older than newer systems' libraries and fails on them

# ------------------------------------------------------------------ Qt
QMAKE="${QMAKE:-$(command -v qmake6 || command -v qmake || true)}"
if [ -z "$QMAKE" ]; then
    echo "qmake not found: put Qt's bin folder on PATH, or set QMAKE=/path/to/qmake" >&2
    exit 1
fi
export QMAKE
qtLibs="$("$QMAKE" -query QT_INSTALL_LIBS)"
qtPlugins="$("$QMAKE" -query QT_INSTALL_PLUGINS)"
qtQml="$("$QMAKE" -query QT_INSTALL_QML)"
echo "Using Qt from $("$QMAKE" -query QT_INSTALL_PREFIX)"

# ------------------------------------------------------------------ the tools, pinned (downloaded once)
tools="${TOOLS:-$out/tools}"
mkdir -p "$tools"
tools="$(cd "$tools" && pwd)"
fetch() { [ -x "$tools/$2" ] || { curl -fsSL --retry 3 -o "$tools/$2" "$1" && chmod +x "$tools/$2"; }; }
fetch https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage linuxdeploy-x86_64.AppImage
fetch https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage linuxdeploy-plugin-qt-x86_64.AppImage
fetch https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage appimagetool-x86_64.AppImage
export PATH="$tools:$PATH" # linuxdeploy finds its Qt plugin here

# ------------------------------------------------------------------ the AppDir: the app, as installed
appdir="$out/AppDir"
rm -rf "$appdir"
DESTDIR="$appdir" cmake --install "$build" --prefix /usr
icon="$appdir/usr/share/icons/hicolor/256x256/apps/yeetdownloader.png"
for f in "$appdir/usr/bin/$program" "$icon"; do
    [ -e "$f" ] || { echo "Missing after install: $f" >&2; exit 1; }
done
# The package's own menu entry (the build's names the folder it was configured for)
desktop="$appdir/usr/share/applications/yeetdownloader.desktop"
cat > "$desktop" <<EOF
[Desktop Entry]
Type=Application
Name=YeetDownloader
Comment=Video and Audio Downloader
Exec=$program
Icon=yeetdownloader
Terminal=false
Categories=Network;AudioVideo;Utility;
EOF

# ------------------------------------------------------------------ Qt and the libraries (linuxdeploy)
# Only the app's QML is scanned for imports (not build folders)
qmlSources="$out/qml-sources"
rm -rf "$qmlSources"
mkdir -p "$qmlSources"
cp -r "$project/frontend" "$qmlSources/"
export QML_SOURCES_PATHS="$qmlSources"

# Wayland: Qt 6.10+ has one platform plugin (libqwayland.so), older Qt two.
# Offscreen: for start-up tests without a screen (CI).
platforms=""
for p in libqwayland.so libqwayland-generic.so libqwayland-egl.so libqoffscreen.so; do
    [ -f "$qtPlugins/platforms/$p" ] && platforms="${platforms:+$platforms;}$p"
done
export EXTRA_PLATFORM_PLUGINS="$platforms"
extra=""
for d in wayland-decoration-client wayland-graphics-integration-client wayland-shell-integration tls; do
    [ -d "$qtPlugins/$d" ] && extra="${extra:+$extra;}$d"
done
export EXTRA_QT_PLUGINS="$extra"

linuxdeploy-x86_64.AppImage --appdir "$appdir" --plugin qt \
    --executable "$appdir/usr/bin/$program" --desktop-file "$desktop" --icon-file "$icon"

# Wayland's plugins: linuxdeploy doesn't pick them all up. Without the shell
# integration (xdg-shell) Qt can't open a window on Wayland and falls back to
# X11 (XWayland); without the graphics one it can't draw with OpenGL.
for kind in wayland-shell-integration wayland-graphics-integration-client wayland-decoration-client tls; do
    [ -d "$qtPlugins/$kind" ] || continue
    mkdir -p "$appdir/usr/plugins/$kind"
    for f in "$qtPlugins/$kind"/*.so; do
        [ -e "$f" ] || continue
        case "$f" in
            *-server.so) ;; # (server side: not needed by an app)
            *) cp -L "$f" "$appdir/usr/plugins/$kind/" ;;
        esac
    done
done
for lib in libQt6WaylandClient.so.6 libQt6WaylandEglClientHwIntegration.so.6 libQt6WlShellIntegration.so.6; do
    if [ ! -e "$appdir/usr/lib/$lib" ] && [ -e "$qtLibs/$lib" ]; then cp -L "$qtLibs/$lib" "$appdir/usr/lib/"; fi
done

# ------------------------------------------------------------------ untouched libraries, plugins, QML modules
# linuxdeploy rewrites the headers of everything it bundles (where to look for
# libraries); on newer systems that damages some and the app crashes as they
# load. So each is put back exactly as it is in Qt or on this system; AppRun
# (below) sets the library path instead.
originalLib() { # <file name> -> the untouched 64-bit library, or nothing
    local src="$qtLibs/$1"
    if [ ! -e "$src" ]; then
        src="$( { ldconfig -p 2>/dev/null || /sbin/ldconfig -p 2>/dev/null || true; } \
                | awk -v l="$1" '$1 == l && /x86-64/ && !found { print $NF; found = 1 }' )"
    fi
    printf '%s' "$src"
}
while IFS= read -r -d '' f; do
    src="$(originalLib "$(basename "$f")")"
    if [ -n "$src" ] && [ -e "$src" ]; then cp -L --remove-destination "$src" "$f"; fi
done < <(find "$appdir/usr/lib" -maxdepth 1 \( -type f -o -type l \) -name '*.so*' -print0)

restoreTree() { # <folder in the AppDir> <the same folder in Qt>
    local f rel
    [ -d "$1" ] || return 0
    while IFS= read -r -d '' f; do
        rel="${f#"$1"/}"
        if [ -f "$2/$rel" ]; then cp -L --remove-destination "$2/$rel" "$f"; fi
    done < <(find "$1" -type f -name '*.so*' -print0)
}
restoreTree "$appdir/usr/plugins" "$qtPlugins"
restoreTree "$appdir/usr/qml" "$qtQml"

# Left out: libraries that must be the system's own, matching its services
# (systemd, the sound server); every desktop Linux has them.
for library in libsystemd.so libudev.so libpipewire-0.3.so libpulse libasound.so libjack.so; do
    rm -f "$appdir"/usr/lib/"$library"*
done

# Qt finds its plugins and QML modules here (no environment variables, so the
# programs the app starts don't inherit them)
cat > "$appdir/usr/bin/qt.conf" <<'EOF'
[Paths]
Prefix = ..
Plugins = plugins
QmlImports = qml
Qml2Imports = qml
EOF

# AppRun: points the app at the bundled libraries; the app gives programs it
# starts the user's own LD_LIBRARY_PATH back (main.cpp). (It replaces
# linuxdeploy's, which sets Qt's paths and theme for every program started.)
rm -rf "$appdir/AppRun" "$appdir/AppRun.wrapped" "$appdir/apprun-hooks"
cat > "$appdir/AppRun" <<EOF
#!/bin/sh
HERE="\$(dirname "\$(readlink -f "\$0")")"
export YEETDOWNLOADER_BUNDLE=1
export YEETDOWNLOADER_LD_LIBRARY_PATH="\${LD_LIBRARY_PATH:-}"
export LD_LIBRARY_PATH="\$HERE/usr/lib\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}"
exec "\$HERE/usr/bin/$program" "\$@"
EOF
chmod +x "$appdir/AppRun"

# ------------------------------------------------------------------ licences of what's bundled
doc="$appdir/usr/share/doc/YeetDownloader"
mkdir -p "$doc/licenses"
cp "$here/THIRD-PARTY-NOTICES.txt" "$doc/"
# Each bundled library other than Qt's own: its package's licence files
# (Debian/Ubuntu or Fedora). Any whose licence isn't found is named in the log.
unlicensed=""
while IFS= read -r -d '' f; do
    name="$(basename "$f")"
    case "$name" in libQt6*) continue ;; esac # Qt: see THIRD-PARTY-NOTICES.txt
    src="$(originalLib "$name")"
    found=0
    if [ -n "$src" ]; then
        real="$(readlink -f "$src")"
        if command -v dpkg >/dev/null; then
            pkg="$(dpkg -S "$real" 2>/dev/null | head -1 | cut -d: -f1 || true)"
            if [ -n "$pkg" ] && [ -f "/usr/share/doc/$pkg/copyright" ]; then
                install -Dm644 "/usr/share/doc/$pkg/copyright" "$doc/licenses/$pkg/copyright"
                found=1
            fi
        elif command -v rpm >/dev/null; then
            pkg="$(rpm -qf --qf '%{NAME}\n' "$real" 2>/dev/null | head -1 || true)"
            if [ -n "$pkg" ] && rpm -q "$pkg" >/dev/null 2>&1; then
                while IFS= read -r licence; do
                    if [ -f "$licence" ]; then
                        install -Dm644 "$licence" "$doc/licenses/$pkg/$(basename "$licence")"
                        found=1
                    fi
                done < <(rpm -qL "$pkg" 2>/dev/null)
            fi
        fi
    fi
    # ICU from Qt's own folder (Qt's builds bring it): its licence, kept in this folder
    case "$name" in libicu*)
        if [ $found = 0 ]; then
            install -Dm644 "$here/ICU-LICENSE.txt" "$doc/licenses/icu/LICENSE"
            found=1
        fi ;;
    esac
    [ $found = 1 ] || unlicensed="$unlicensed $name"
done < <(find "$appdir/usr/lib" -maxdepth 1 \( -type f -o -type l \) -name '*.so*' -print0)
if [ -n "$unlicensed" ]; then
    # A release must not ship without them (CI); a local test build only warns
    if [ "${GITHUB_ACTIONS:-}" = true ]; then
        echo "::error::No licence file found for these bundled libraries:$unlicensed"
        exit 1
    fi
    echo "Warning: no licence file found for these bundled libraries:$unlicensed" >&2
fi

# ------------------------------------------------------------------ the AppImage
appImage="YeetDownloader-$version-x86_64.AppImage"
appimagetool-x86_64.AppImage --no-appstream "$appdir" "$out/$appImage"

# ------------------------------------------------------------------ the tarball: the same files, with the install scripts
name="YeetDownloader-$version-linux-x86_64"
stage="$out/$name"
rm -rf "$stage"
mkdir -p "$stage"
cp -a "$appdir" "$stage/app"
install -m755 "$here/install-app.sh" "$here/uninstall-app.sh" "$stage/"
cp "$here/THIRD-PARTY-NOTICES.txt" "$stage/"
XZ_OPT=-T0 tar -C "$out" -cJf "$out/$name.tar.xz" "$name"
rm -rf "$stage" "$qmlSources"

echo "Made, in $out:"
echo "  $appImage"
echo "  $name.tar.xz"
