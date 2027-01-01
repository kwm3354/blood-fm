#!/usr/bin/python3
"""Answers "Show in folder" of browsers and messengers (the D-Bus service org.freedesktop.FileManager1)
by opening blood-fm. The desktop starts it on demand; it leaves after a short while without calls."""
import os
import signal
import subprocess
import sys

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib

BIN = sys.argv[1]
IDLE_SECONDS = 20
XML = """<node><interface name="org.freedesktop.FileManager1">
<method name="ShowFolders"><arg type="as" direction="in"/><arg type="s" direction="in"/></method>
<method name="ShowItems"><arg type="as" direction="in"/><arg type="s" direction="in"/></method>
<method name="ShowItemProperties"><arg type="as" direction="in"/><arg type="s" direction="in"/></method>
</interface></node>"""

# Closed windows must not stay behind as zombies.
signal.signal(signal.SIGCHLD, signal.SIG_IGN)
loop = GLib.MainLoop()
timer = 0


def rest():
    """Starts the countdown to leaving over again."""
    global timer
    if timer:
        GLib.source_remove(timer)
    timer = GLib.timeout_add_seconds(IDLE_SECONDS, loop.quit)


def start(args, startup_id):
    env = dict(os.environ)
    if startup_id:
        env["DESKTOP_STARTUP_ID"] = startup_id
    subprocess.Popen([BIN, *args], env=env, start_new_session=True, stdin=subprocess.DEVNULL,
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def on_call(_bus, _sender, _path, _interface, method, params, call):
    uris, startup_id = params.unpack()
    paths = [p for p in (Gio.File.new_for_uri(u).get_path() for u in uris) if p]
    if method == "ShowFolders":
        for p in paths:
            start([p], startup_id)
    else:
        # One window for each folder, with its files chosen.
        folders = {}
        for p in paths:
            folders.setdefault(os.path.dirname(p), []).append(p)
        for group in folders.values():
            start(["--properties" if method == "ShowItemProperties" else "--select", *group], startup_id)
    call.return_value(None)
    rest()


def on_bus(bus, _name):
    bus.register_object("/org/freedesktop/FileManager1", Gio.DBusNodeInfo.new_for_xml(XML).interfaces[0], on_call, None, None)


Gio.bus_own_name(Gio.BusType.SESSION, "org.freedesktop.FileManager1", Gio.BusNameOwnerFlags.NONE,
                 on_bus, None, lambda *_: loop.quit())
rest()
loop.run()
