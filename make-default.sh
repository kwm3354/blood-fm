#!/bin/sh
# Opens folders and "Show in folder" of other programs in blood-fm, for the current user only.
# `./make-default.sh --undo` gives both back to the program that had them before.
set -eu
cd "$(dirname "$0")"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
keep="${XDG_CONFIG_HOME:-$HOME/.config}/blood-fm/before-default"
service="$data/dbus-1/services/org.freedesktop.FileManager1.service"
bin="$HOME/.local/bin/blood-fm"
list="${XDG_CONFIG_HOME:-$HOME/.config}/mimeapps.list"
type="inode/directory"

reload() { busctl --user call org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus ReloadConfig >/dev/null 2>&1 || true; }

if [ "${1:-}" = "--undo" ]; then
    [ -e "$keep" ] || { echo "Nothing to undo" >&2; exit 1; }
    app="$(cat "$keep")"
    sed -i --follow-symlinks "\\#^$type=blood-fm.desktop;*\$#d" "$list"
    [ -z "$app" ] || [ "$(xdg-mime query default "$type")" = "$app" ] || xdg-mime default "$app" "$type"
    rm -f "$service" "$keep"
    reload
    echo "Folders open in $(xdg-mime query default inode/directory) again"
    exit 0
fi

[ -x "$bin" ] || { echo "Run ./install.sh first" >&2; exit 1; }
if [ ! -e "$keep" ]; then
    mkdir -p "$(dirname "$keep")"
    xdg-mime query default "$type" > "$keep"
fi
install -Dm644 assets/filemanager1.py "$data/blood-fm/filemanager1.py"
mkdir -p "$(dirname "$service")"
printf '[D-BUS Service]\nName=org.freedesktop.FileManager1\nExec=/usr/bin/python3 %s %s\n' "$data/blood-fm/filemanager1.py" "$bin" > "$service"
xdg-mime default blood-fm.desktop "$type"
reload
echo "Folders now open in $(xdg-mime query default inode/directory)"
