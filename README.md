# blood-fm

[Русский](README.ru.md)

A small, fast file manager for Linux, written in [Blood](https://github.com/anomalyco/blood), a pre-alpha systems language. It draws its own window on the GPU, without GTK or Qt.

![List view](assets/list.png)
![Tiles with previews and the context menu](assets/tiles.png)

## Why

Nautilus took a long time to open my Downloads folder: the window was there, empty, with the CPU busy, and then everything appeared at once. The disk is fast. I wanted a folder that opens right away, and an excuse to try a new language.

### Why Nautilus is slow here

My first guess was previews. The measurements say otherwise.

A folder with 446 items, Nautilus 46.4, GTK 4.14.5, Ubuntu 24.04, Xeon E5-2670, SATA SSD. Time from launch:

| What opens | Window appears | Files appear |
|---|---|---|
| Nautilus, previews already cached | 0.8 s | 1.9 s |
| Nautilus, previews turned off | 0.8 s | 1.9 s |
| Nautilus, previews made from scratch | 0.8 s | 1.9 s |
| blood-fm | 1.0 s | 1.0 s |

- **Previews don't delay the list.** Files appear at the same moment with and without them. Previews do cost CPU time: making them from scratch doubled it, from 1.8 to 3.6 s.
- **It isn't the disk.** `ls -lA` reads the same folder in 9 ms.
- **The window stays empty for over a second with one core almost fully busy.** Stack samples from that time mostly show GTK creating and laying out widgets. It looks like the interface is built for a large batch of files first and shown only after that.

How I measured: an Xvfb virtual screen, the folder already in the disk cache, 1–2 runs per row. Nautilus drew without the GPU (`GSK_RENDERER=cairo`), blood-fm through Vulkan. This was the first version, before tabs and the preview pane. Expect different numbers on a real desktop. The stacks were taken without debug symbols, so the last point is an explanation that fits the data, not a proof.

blood-fm builds only the rows on screen, and makes previews only for those.

## Features

- List and tiles of any size, with previews of photos, videos and PDFs. Each folder remembers its view and order.
- A preview pane with a large picture and the facts about the file.
- When sorted by date, files are grouped by day, and a bar under each size shows what takes up the space.
- Tabs.
- Disks and bookmarks in the sidebar. The bookmarks are shared with Nautilus, and you can rename and reorder them.
- Can be the default file manager, including for "Show in folder" in browsers and other programs.
- Undo and redo for pasting, renaming, new folders and the trash.
- A question when a pasted name is already taken: keep both, replace or skip.
- "Move to" and "Copy to" with a window to choose the folder.
- Renaming many files at once, by replacing text or from a pattern with numbers, with the new names shown first. All of them or none, and undone in one step.
- "Open with", and properties with the size of a folder and permissions you can change.
- Packing into zip, 7z and tar.xz, unpacking zip, 7z, rar, tar, gz, xz, zst and bz2, split archives too. It uses the programs you have installed (`unzip`, `7z`, `unrar`) and falls back to libarchive. This runs in the background and finishes even if you close the window.
- Light and dark, following the system.
- Copy, move and paste files, including to and from other programs. This runs in the background, with progress and cancel.
- Drag and drop inside the window and to other programs, rectangle selection, `Ctrl` and `Shift`.
- The list updates by itself when files in the open folder change.
- New folder, rename, trash with restore and empty, also the trash of other disks, right-click menu.
- Search in the open folder and everything below it: just start typing. `file 2` is sorted before `file 10`.
- English and Russian interface, chosen by the system language.

| Keys | Action |
|---|---|
| `Ctrl+1` / `Ctrl+2` | list / tiles |
| `Ctrl+C` / `Ctrl+X` / `Ctrl+V` | copy / cut / paste |
| `Ctrl+Shift+M` / `Ctrl+Shift+C` | move to / copy to |
| `Ctrl+Z` / `Ctrl+Shift+Z` | undo / redo |
| `Space` | preview pane |
| `Ctrl+T` / `Ctrl+W` / `Ctrl+Shift+T` | new tab / close / reopen |
| `Ctrl+N` | new window |
| `Ctrl+PgUp` / `Ctrl+PgDn`, `Alt+1`…`Alt+9` | switch tabs |
| `Ctrl+F`, `Ctrl+L` | find, type a path |
| `Alt+Enter` | properties |
| `Ctrl+D` | bookmark this folder |
| `Ctrl` with `+`, `-` or the wheel | tile size |
| `Ctrl+A`, `Esc` | select all, select nothing |
| `F2`, `Delete` | rename one or many, move to trash (inside the trash: delete for good, after a question) |
| `Shift+Delete` | delete for good, after a question |
| `Ctrl+Shift+N` | new folder |
| `Ctrl+H`, `F5` | hidden files, refresh |
| `Alt+←` / `Alt+→` / `Alt+↑` | back / forward / up |

## Build

Tested only on Ubuntu 24.04 with X11 and Blood 0.0.30. The language changes quickly, so another version may not build this.

1. Install [Blood](https://github.com/anomalyco/blood#readme) 0.0.30.
2. Install the packages:
   ```sh
   sudo apt install clang-19 lld-19 libwayland-dev libxcb1-dev libxkbcommon-dev \
     libfreetype-dev libharfbuzz-dev libfontconfig1-dev libvulkan1
   ```
3. Put [wgpu-native](https://github.com/gfx-rs/wgpu-native/releases) v29 in `/usr/local` (`include` and `lib`).
4. Build and install:
   ```sh
   BLOOD_CC=clang-19 blood build fm.app.main -o build/fm
   ./install.sh
   ```

To open folders and "Show in folder" from other programs in blood-fm, run `./make-default.sh`. It changes settings only for your user and needs `python3-gi`. `./make-default.sh --undo` puts the old file manager back. If Nautilus is already running, "Show in folder" goes to it until it quits.

On a CPU without AVX2, put `BLOOD_CPU=generic` before the `blood` commands. The official 0.0.30 compiler for Linux does not start on such a CPU ([issue](https://github.com/anomalyco/blood/issues/4092)), so you have to build the compiler itself with that setting too.

Previews need `gdk-pixbuf-thumbnailer`, `ffmpeg` (video) and `evince-thumbnailer` (PDF). Without them you get icons.

7z and rar need Python 3 and libarchive, which Ubuntu has already. With `7z` or `unrar` installed, those are used instead.

Tests: `blood test fm app`.

## Not there yet

- Archives with a password.
- Some smaller things Nautilus has. The full comparison with Nautilus is in [docs/nautilus.ru.md](docs/nautilus.ru.md) (in Russian).
- Wayland: the file clipboard and drag and drop work only on X11.
- On a network drive, changes made from another computer show up only after `F5`.
- The preview cache, `~/.cache/blood-fm`, is never cleaned up.
- No previews for docx files and archives.
- Folders are read on the main thread, so a slow network disk can freeze the window.

## Layout

- `fm/`: the core without a UI: reading folders, sorting, copying.
- `app/`: the window.
- `pkg/`: libraries from the Blood repository: `ui`, `image`, `abi`, `color`, `gpu` and `motion`. I added a file clipboard, drag and drop, folder watching and a first picture of the window to `ui`; those places are marked `fm:`.

## License

[MIT](LICENSE).

The code in `pkg/` comes from Blood, © 2026 Anomaly, MIT: [pkg/LICENSE-blood](pkg/LICENSE-blood) and [pkg/THIRD-PARTY-NOTICES.md](pkg/THIRD-PARTY-NOTICES.md).
