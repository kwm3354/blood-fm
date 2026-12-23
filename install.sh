#!/bin/sh
# Installs the built program for the current user: binary, icon and menu entry.
set -eu
cd "$(dirname "$0")"
[ -x build/fm ] || { echo "Build the program first, see README.md" >&2; exit 1; }
data="${XDG_DATA_HOME:-$HOME/.local/share}"
bin="$HOME/.local/bin/blood-fm"
install -Dm755 build/fm "$bin"
install -Dm644 assets/blood-fm.svg "$data/icons/hicolor/scalable/apps/blood-fm.svg"
mkdir -p "$data/applications"
sed "s#@BIN@#$bin#" assets/blood-fm.desktop > "$data/applications/blood-fm.desktop"
echo "Installed: $bin"
