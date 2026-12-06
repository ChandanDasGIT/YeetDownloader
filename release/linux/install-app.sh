#!/bin/bash
# Installs YeetDownloader for your user (no administrator rights needed):
#   the app in ~/.local/opt/YeetDownloader, the YeetDownloader command in
#   ~/.local/bin, a menu entry and its icon.
# Run it from the unpacked folder: ./install-app.sh. Running it again updates
# the app (the app's own updater runs it too); until the new copy is complete,
# the old one stays as it was. Remove it with ./uninstall-app.sh (your
# settings and downloads stay).
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
target="$HOME/.local/opt/YeetDownloader"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
bin="$HOME/.local/bin"
apps="$data/applications"
icons="$data/icons/hicolor/256x256/apps"

if [ ! -x "$here/app/AppRun" ]; then
    echo "Run this from the unpacked YeetDownloader folder (app/AppRun is missing)." >&2
    exit 1
fi

# The app. The new copy goes next to the old one first and replaces it only
# once it's complete, so a failed copy (disk full...) leaves the old one working.
next="$target.new"
previous="$target.old"
restore() {
    rm -rf "$next"
    # (stopped between the two moves: the old copy goes back)
    if [ ! -e "$target" ] && [ -e "$previous" ]; then
        mv "$previous" "$target"
    fi
}
swapped=0
trap 'status=$?
if [ $status -ne 0 ]; then
    if [ $swapped = 1 ]; then
        echo "The app is installed, but its menu entry or command couldn'"'"'t be set up." >&2
    else
        restore
        echo "Not installed: the app you had is unchanged." >&2
    fi
fi' EXIT

rm -rf "$next" "$previous"
mkdir -p "$next"
cp -a "$here/app/." "$next/"
if [ ! -x "$next/AppRun" ] || [ ! -x "$next/usr/bin/appYeetDownloader" ] \
    || [ "$(cd "$here/app" && find . | wc -l)" != "$(cd "$next" && find . | wc -l)" ]; then
    echo "The copy is incomplete." >&2
    exit 1
fi
if [ -e "$target" ]; then
    mv "$target" "$previous"
fi
mv "$next" "$target"
swapped=1
# (the old copy stays in $previous while it may still be running: the new
# one removes it when it starts)

# Menu entry and icon. Desktop files quote with "…"; inside, \ " ` $ are escaped.
quoted="\"$(printf '%s' "$target/AppRun" | sed -e 's/[\\"`$]/\\&/g')\""
sedEscape() { printf '%s' "$1" | sed -e 's/[\\&|]/\\&/g'; }
mkdir -p "$apps" "$icons"
sed -e "s|^Exec=.*|Exec=$(sedEscape "$quoted")|" "$target/usr/share/applications/yeetdownloader.desktop" > "$apps/yeetdownloader.desktop"
chmod 644 "$apps/yeetdownloader.desktop"
install -m644 "$target/usr/share/icons/hicolor/256x256/apps/yeetdownloader.png" "$icons/yeetdownloader.png"
command -v update-desktop-database >/dev/null && update-desktop-database -q "$apps" || true

# The YeetDownloader command
mkdir -p "$bin"
ln -sf "$target/AppRun" "$bin/YeetDownloader"

echo "YeetDownloader is installed."
echo "  Program : $target"
echo "  Command : $bin/YeetDownloader"
echo "  Menu    : $apps/yeetdownloader.desktop"
case ":$PATH:" in
    *":$bin:"*) ;;
    *) echo "Note: $bin is not on your PATH, so the YeetDownloader command works only once you add it." ;;
esac
