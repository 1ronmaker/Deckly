# Protocol (Switch ↔ PC)

Plain UDP, default port **5005** on the PC. Text messages are UTF‑8 with `|` as separator. Binary messages start with a 3‑byte ASCII tag. All integers are little‑endian.

The Switch sends from an ephemeral port; the PC always replies to the address/port of the **last `HELLO` it received**. Discovery: while no packet has arrived from the PC, the Switch also sends its `HELLO` to the local broadcast addresses (`255.255.255.255` and the subnet broadcast); the PC's replies tell the Switch its address.

## Switch → PC

| Message | Meaning |
|---|---|
| `HELLO\|<artId>\|<iconId>,<iconId>,…\|<lyricsId>\|<wallpaperId>` | Heartbeat (1 s, or immediately after something finished downloading). Lists what the Switch already has so the PC only sends what is missing. `0` = nothing. |
| `BTN_<nn>` / `BTN_<nn>_L` | Key `nn` (1‑based, on the page currently shown) pressed / long‑pressed. |
| `PAGE\|1` / `PAGE\|-1` | Next / previous page (ignored while a folder is open). |
| `BACK` | Close the open folder (B button or the first key of the folder). |
| `SPOTIFY_PLAY_PAUSE`, `SPOTIFY_NEXT`, `SPOTIFY_PREV` | Playback control. |
| `SEEK\|<0..1>` | Seek to a fraction of the song. |
| `SPVOL\|<0..1>`, `PCVOL\|<0..1>` | Set the volume of the playing app / the PC. |
| `APPS?` | Ask for the list of apps playing sound (sent every ~0.9 s while the app-volume card is open). |
| `APPVOL\|<exe>\|<0..1000>` | Set one app's volume (`exe` = process name, e.g. `discord.exe`). |
| `APPMUTE\|<exe>\|<0/1>` | Mute / unmute one app. |

## PC → Switch (text)

| Message | Meaning |
|---|---|
| `STATE\|<playing 0/1>\|<pos ms>\|<dur ms>\|<artId>\|<title>\|<artist>` | Now‑playing state (~1 s). |
| `LAYOUT\|LG;<lang>\|[TH;<theme>]\|SL;<minutes>\|GL;<0/1>\|ID;<pc id>\|[PG;<index>;<count>;<name>]\|[FD;]\|<key>\|<key>…` | Keys of the current page. `TH;n` (only sent when a theme is chosen): 1 neon coast, 2 aurora, 3 new year; absent = default. `SL` = minutes without touch until the night screen (0 = off). `GL` = glass design on the Switch: 1 on, 0 the flat design; absent = on. `ID` = random id of this PC; the Switch keeps its cached view per id. `FD` is only sent while a folder is open (then there is no `PG`). Clients ignore parts they do not know. `<key>` = `r,g,b,iconId,flags,label`; flags joined by `+`: `off` (muted), `act` (recording/streaming), `on` (active scene), `long` (has long‑press action), `fold` (folder; the icon is a preview of its keys, the label is always empty), `back` (first key of an open folder), `w=<cpu\|ram\|gpu\|net\|batt>` (system gauge). `lang` = `tr en de pt br fr ja ar` (Switch shows English for `ar`). |
| `SRC\|<name>\|<1 if Spotify>` | App shown on the now‑playing card, sent with every `STATE`. Empty name = nothing is playing. |
| `VOL\|<playing app 0..1000>\|<pc 0..1000>` | Volumes (‑1 = unknown). |
| `APPS\|<exe>;<volume 0..1000>;<muted 0/1>;<iconId>\|…` | Apps playing sound (up to 8). Empty list = nothing is playing. `iconId` = id of the app's logo, sent as a normal `ICO` (0 = none yet). |
| `LYR\|<songId>\|<0 searching, 1 ready, 2 none>` | Lyrics status. |
| `SYS\|cpu\|ram\|gpu\|gpuTemp\|downKB\|upKB\|battery\|plugged` | System gauge values (1 s). |
| `NIGHT` | Open the night screen now (button in the panel). |
| `NOTE\|<app>\|<title>\|<body>` | Show a notification banner. |
| `RES\|<key>\|<1 ok / 0 failed>` | Result of a key action (only used by the microphone key for the check/cross feedback). |

## PC → Switch (binary, chunked)

Every chunk carries up to **1400** payload bytes; the Switch collects chunks by `idx` and the PC repeats them until the matching id shows up in `HELLO`.

| Tag | Header after the tag | Payload |
|---|---|---|
| `ART` | `id(4) idx(2) total(2)` | 256×256 RGB24 cover (Spotify: looked up on the internet by title and artist; other players: the picture the player gives to Windows) |
| `ICO` | `slot(1, unused) id(4) idx(2) total(2)` | 256×256 RGBA key icon |
| `WAL` | `id(4) idx(2) total(2)` | 480×270 RGB24 wallpaper (388 800 bytes, 278 chunks). Shown behind everything once complete. |

Text: `WALOFF` (PC removed the wallpaper; the Switch clears it).
| `LRC` | `id(4) idx(2) total(2)` | zlib‑compressed synced lyrics (`<ms>\|<line>` per line; the Switch works out the word times itself) |

The constants `ART_SIZE`, `ICON_SIZE`, `CHUNK` in `server/server.py` must match `ART`, `ICON`, `CHUNK` in `source/main.cpp`.
