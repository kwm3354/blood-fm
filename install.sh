#!/bin/sh
# Installs the built program for the current user: binary, icon and menu entry.
set -eu
cd "$(dirname "$0")"
[ -x build/fm ] || { echo "Build the program first, see README.md" >&2; exit 1; }
data="${XDG_DATA_HOME:-$HOME/.local/share}"
bin="$HOME/.local/bin/blood-fm"
install -Dm755 build/fm "$bin"
# By its path, not by name: GNOME keeps the picture of a name until the next login.
icon="$data/icons/hicolor/scalable/apps/blood-fm.svg"
install -Dm644 assets/blood-fm.svg "$icon"
mkdir -p "$data/applications"
sed -e "s#@BIN@#$bin#" -e "s#@ICON@#$icon#" assets/blood-fm.desktop > "$data/applications/blood-fm.desktop"
update-desktop-database -q "$data/applications" 2>/dev/null || true
echo "Installed: $bin"
