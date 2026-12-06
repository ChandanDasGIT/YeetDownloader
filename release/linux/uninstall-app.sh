#!/bin/bash
# Removes what install-app.sh installed. Your settings and yt-dlp
# (~/.config/YeetDownloader, ~/.local/share/YeetDownloader) and your downloads stay.
set -euo pipefail

data="${XDG_DATA_HOME:-$HOME/.local/share}"
target="$HOME/.local/opt/YeetDownloader"

for file in "$data/applications/yeetdownloader.desktop" "$data/icons/hicolor/256x256/apps/yeetdownloader.png" \
            "$HOME/.local/bin/YeetDownloader" "$target" "$target.new" "$target.old"; do
    if [ -e "$file" ] || [ -L "$file" ]; then
        rm -rf -- "$file"
        echo "Removed $file"
    fi
done
command -v update-desktop-database >/dev/null && update-desktop-database -q "$data/applications" || true
echo "Your settings are still in ~/.config/YeetDownloader."
