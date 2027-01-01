# Deckly

Turn your Nintendo Switch's touchscreen into a control surface for your Windows PC.

<img width="930" alt="Deckly: glass keys over flowing black liquid" src="docs/deckly.png" />

<img width="930" alt="Full-screen player with lyrics that light up word by word" src="docs/lyrics.png" />

<sub>Rendered previews of the 1.2 design. The video below shows an earlier version.</sub>

[![Watch the Deckly introduction video](https://img.youtube.com/vi/TOHtBe2B-2U/hqdefault.jpg)](https://www.youtube.com/watch?v=TOHtBe2B-2U)

**[▶ Watch the introduction video](https://www.youtube.com/watch?v=TOHtBe2B-2U)**


A homebrew app on the Switch talks over your local Wi‑Fi to a small Python server on the PC. You get macro keys with real app icons, a "now playing" card (Spotify, browser videos and other players) with lyrics that light up word by word, volume sliders, OBS controls, live system gauges, PC notifications, a per‑app volume mixer and animated themes – all configured from a web panel on the PC, never on the Switch.

> **English** · [Türkçe](README.tr.md)

> ⚠️ Unofficial hobby project. Not affiliated with or endorsed by Nintendo, Elgato, Spotify, OBS Project, Microsoft or Discord. It needs a Switch that can run homebrew (custom firmware). Use at your own risk.

## Features

**Liquid glass design**
- Keys, sliders, buttons and the song card are thick, clear glass: their edges bend the picture behind them like a lens, catch the light and spring under your finger.
- The default theme has slowly flowing black liquid behind the glass, drawn live by the Switch (no video file). The other themes and your own wallpaper shine through the glass as well.
- Prefer the flat look? Turn off **Appearance → Glass design on the Switch** in the panel and the old design comes back at once.
- The web panel has the same glass look; its glass and motion can be turned off separately.

**Keys and pages**
- Up to 9 keys per page (3×3), as many pages as you like (up to 12). Swipe left/right on the Switch or use **L / R** to change page.
- Key types: keyboard shortcut, type text, run a command, open an app (its icon is extracted automatically), open a URL, built‑in actions, per‑app volume, OBS control, multi‑step action sequences, live system gauges, folders.
- **Folders**: a folder key opens its own set of up to 8 keys on the Switch; the first key (or **B**) goes back. A folder has no name or icon of its own: it shows a small preview of the keys inside.
- Optional label under the icon, optional **long press** action (hold 0.6 s) per key.
- Microphone / PC‑sound mute keys show their state (dimmed icon with a red slash) instantly.
- Ready‑made shortcuts: screenshot (snip), Game Bar clip/record, task manager, show desktop, lock, …

**Media**
- Now‑playing card with cover, title, artist, seek bar, play/pause/previous/next. The information comes from the Windows media session, so it works with the Spotify desktop app and with other players that report to Windows: YouTube and other videos in Chrome, Edge, Brave or Firefox, Windows Media Player, … The card follows whatever is playing; you can limit it to Spotify in the panel. (VLC 3 does not report to Windows by itself.)
- Spotify covers are looked up online by title and artist (Deezer, then iTunes); for other players the picture the player itself provides is used.
- Tap the card for a full‑screen player with **lyrics that light up word by word** (from [LRCLIB](https://lrclib.net)). LRCLIB only knows when a line starts; the Switch works out the word times from the length of the words, so long held notes can be slightly off.
- Volume slider for the app that is playing and PC volume slider (drag on the touchscreen).

**More**
- **OBS Studio** (WebSocket v5): start/stop recording or stream, pause, save replay, switch scene, mute an input. Keys show live state (recording = pulsing red dot, active scene = green dot).
- **System gauges** as keys: CPU, RAM, GPU (NVIDIA: load + temperature), network speed, battery.
- **Notifications**: pick apps (e.g. Discord) and their Windows toast notifications slide in at the top of the Switch screen.
- **Languages**: English, Türkçe, Deutsch, Português, Português (Brasil), Français, 日本語, العربية – for the web panel. The Switch screen has English, Türkçe, Deutsch, Português, Português (Brasil), Français and 日本語; Arabic shows English there (the Switch's system fonts have no Arabic letters).
- **App volumes page**: tap the PC volume bar for a full‑screen mixer with a card for every app that is playing sound: its own logo, a vertical slider and a mute button. Cards slide in one after another. The volume bars have large touch areas.
- **Themes**: Default, Neon Coast (sunset and neon grid), Aurora (northern lights) and New Year (fireworks and snow). Pick one in the web panel; the Switch draws the colors and the animated background.
- **Wallpaper**: upload any picture in the web panel; it is cropped to 16:9 and used as the Switch background. Works together with the themes.
- **Battery and clock**: the Switch's battery level (with a charging bolt) and system clock are always visible at the bottom right.
- **Night screen**: when the Switch is not touched for a while (5 minutes by default, adjustable or off in the panel) the screen goes black and only a large clock, the date, battery and current song remain. The first touch only wakes it. To open it right away press **−** on the Switch or **Open now** in the panel (under **Appearance**). While charging, Deckly keeps the console from going to sleep so the clock stays on.
- **Remembers where you were**: the PC keeps the last page, the panel reopens where you left it, and the Switch shows the last keys of that PC immediately at start (each PC has its own).
- **Smooth animations**: frame‑rate independent, spring‑based transitions for the full‑screen player, the app mixer, page changes, themes and notifications.
- **Black‑and‑white icons**: one checkbox in the web panel turns every key icon monochrome.
- **Zero‑config networking**: the Switch finds the PC on the local network by itself – no IP address to type.

## How it works

```
 Nintendo Switch (homebrew .nro)  <──── UDP, local Wi‑Fi ────>  PC server (Python, Windows)
   touchscreen UI, SDL2                                           runs keys, reads media/volume/OBS
                                                                  web panel: http://localhost:8765
```

See [docs/PROTOCOL.md](docs/PROTOCOL.md) for the wire format.

## Requirements

- Windows 10/11 PC and a Switch **on the same local network**
- Switch with custom firmware and the Homebrew Menu
- Python 3.10 or newer on the PC
- Optional: Spotify desktop app, OBS Studio 28+ (WebSocket server enabled)

## Install

### 1. PC server

1. Download or clone this repository.
2. Double‑click **`Deckly.exe`** (or `start-server.bat`). It starts the server and shows the settings panel in its own window; closing the window keeps the server running in the system tray (right‑click the icon for Open panel / Start / Stop / Quit). On first run it installs the Python packages from `server/requirements.txt`.
3. Windows Firewall will ask about Python: allow it on **private networks** (the Switch connects over UDP port 5005).
4. The settings panel is in the Deckly window. It also opens in any browser on the same PC: <http://localhost:8765> (use this if you start the server with `start-server.bat`).

To stop the server press **Stop** in Deckly (or `stop-server.bat`). Closing the window only hides it in the tray; **Quit** from the tray menu stops the server. `Deckly.exe` is built from `tools/DecklyLauncher.cs` with `tools/build-launcher.bat` (no extra software needed).

### 2. Switch app

1. Get `Deckly.nro` from the [Releases](../../releases) page (or [build it yourself](#build-from-source)).
2. Copy it to your SD card as `sd:/switch/Deckly/Deckly.nro`.
3. Start **Homebrew Menu** → **Deckly**. With the server running, the Switch finds the PC and the status line (bottom left) turns green: *PC connected*.

### Fixed address instead of auto‑discovery

The first start creates `sd:/switch/Deckly/config.txt`:

```
ip=auto
port=5005
```

Replace `auto` with the PC's address (e.g. `ip=192.168.1.50`) if auto‑discovery does not work on your network (some routers block broadcasts between Wi‑Fi clients). Give the PC a fixed address in your router in that case.

## Using it

Open Deckly (or <http://localhost:8765> in a browser) on the PC that runs the server (`localhost` always means "this computer", so everyone opens their own panel; it cannot be opened from other devices). Select a key and set it up on the right: what it does, its icon and its name (long press and color are under **More settings**). Drag keys to reorder, add pages with **+ Page**, click a ready‑made key to add it. Choose **Folder** as the function to make a folder, then **Open folder** to fill it. Everything saves automatically and appears on the Switch immediately.

| Setting | Where |
|---|---|
| Keys, pages, folders, icons | **Keys** |
| Theme, glass design, wallpaper, night screen, black‑and‑white icons | **Appearance** |
| Which app the now‑playing card follows | **Media** |
| Notifications | **Notifications** – choose which apps are shown |
| OBS address / port / password | **OBS** (in OBS: *Tools → WebSocket Server Settings*) |
| Language | list at the top right |

Your settings are stored in `server/macros.json`, the last page in `server/view.json` (never committed to git). The Switch keeps a small copy of the last view in `sd:/switch/Deckly/cache`; you can delete that folder at any time.

## Privacy and security

- **No accounts, no API keys, no logins.** Deckly does not use the official API of Spotify, Discord or any other service. It talks to your own PC: the Windows media session (song info and controls), the Windows audio system (volumes), keyboard/app/URL actions and the Windows notification database. Only these use an interface: **OBS Studio**'s built‑in WebSocket server on your own PC (only if you turn it on), and the public lyrics and cover services listed below (no account needed).
- Outgoing internet requests are made only for music: title, artist and duration go to `lrclib.net` (lyrics), title, artist and album to Deezer and, if nothing is found, iTunes (cover). Titles of videos and other non‑music media are never sent anywhere.
- Notifications are read locally from the Windows notification database; nothing leaves your PC.
- The Switch↔PC protocol is plain UDP **without authentication**: anyone on your local network could press your keys. Use it on a network you trust. To only accept one device set the environment variable `SD_ALLOWED_IP=<switch ip>` before starting the server.
- The web panel listens on `127.0.0.1` only and rejects requests that did not come from the panel itself.
- Keys can run commands on your PC by design – only add commands you trust.

## Troubleshooting

| Problem | What to try |
|---|---|
| The Deckly window shows "Open in browser" instead of the panel | The panel inside the window uses Microsoft Edge WebView2, which is part of Windows 11 and most Windows 10 PCs. Without it everything still works in the browser; installing the *WebView2 Runtime* from Microsoft brings the panel into the window. |
| Switch does not connect automatically | Close the server (`stop-server.bat`), exit Deckly on the Switch (**+** button), open Deckly again, then start the server again (`start-server.bat`). |
| The panel does not open, or the server says the address is already in use | Another program uses port 8765. Open a Command Prompt in the Deckly folder and run `set SD_WEB_PORT=8800 && start-server.bat`, then open `http://localhost:8800`. |
| Switch shows "Searching the network…" forever | Is the server running? Allow Python in the firewall (private networks). Check both devices are on the same network/VLAN. Set `ip=` in `config.txt`. |
| Keys work but there is no song info | Start playback; for Spotify use the **desktop** app (the info comes from the Windows media session). For other players check that **Media** in the panel is set to *Automatic*. |
| Cover art stays a placeholder | For Spotify the cover is looked up online (Deezer, then iTunes) by song title and artist; the PC needs internet access, and local files, podcasts or unreleased tracks may have no match. |
| The Switch screen stutters | Press **X** on the Switch to see the frame rate (press again to hide it). Turning off the glass design in the panel (**Appearance**) is the lightest setting. |
| OBS keys do nothing | Enable the WebSocket server in OBS and enter the password in the panel; use the "Test connection" button. |
| Notifications never appear | Windows must actually show the toast (Focus Assist / Do Not Disturb hides them); add the app to the list in the panel. |

## Build from source

Needs [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the Switch toolchain:

```bash
sudo dkp-pacman -S --needed switch-dev switch-sdl2 switch-sdl2_ttf
export DEVKITPRO=/opt/devkitpro
make            # -> Deckly.nro
```

There is also an optional manual GitHub Actions workflow ("Build Switch app (manual)") that builds the `.nro`; it depends on the devkitPro package server, which sometimes rejects CI machines, so building locally is the reliable way.

## Project layout

```
source/main.cpp          Switch app (C++, libnx + SDL2)
source/glass.h, *.inc    glass and liquid (OpenGL ES 2 shaders)
source/lyrics.h          LRC parser and word timing
data/                    fonts built into the app (Inter, Unbounded)
server/server.py         PC server: UDP, media, volumes, key execution, web panel API
server/extras.py         OBS client, system stats, notification reader, per‑app volume
server/panel.html        web settings panel
docs/PROTOCOL.md         UDP protocol
start-server.bat         start the PC server (installs requirements on first run)
tools/DecklyLauncher.cs  Deckly.exe: window with the panel, tray icon, starts/stops the PC server
```

## License

[MIT](LICENSE). Third‑party components keep their own licenses (see the license file).
