# Protocol (Switch ↔ PC)

Plain UDP, default port **5005** on the PC. Text messages are UTF‑8 with `|` as separator. Binary messages start with a 3‑byte ASCII tag. All integers are little‑endian.

The Switch sends from an ephemeral port; the PC always replies to the address/port of the **last `HELLO` it received**. Discovery: while no packet has arrived from the PC, the Switch also sends its `HELLO` to the local broadcast addresses (`255.255.255.255` and the subnet broadcast); the PC's replies tell the Switch its address.

## Switch → PC

| Message | Meaning |
|---|---|
| `HELLO\|<artId>\|<iconId>,<iconId>,…\|<lyricsId>` | Heartbeat (1 s, or immediately after something finished downloading). Lists what the Switch already has so the PC only sends what is missing. `0` = nothing. |
| `BTN_<nn>` / `BTN_<nn>_L` | Key `nn` (1‑based, on the page currently shown) pressed / long‑pressed. |
| `PAGE\|1` / `PAGE\|-1` | Next / previous page. |
| `SPOTIFY_PLAY_PAUSE`, `SPOTIFY_NEXT`, `SPOTIFY_PREV` | Playback control. |
| `SEEK\|<0..1>` | Seek to a fraction of the song. |
| `SPVOL\|<0..1>`, `PCVOL\|<0..1>` | Set Spotify / PC volume. |

## PC → Switch (text)

| Message | Meaning |
|---|---|
| `STATE\|<playing 0/1>\|<pos ms>\|<dur ms>\|<artId>\|<title>\|<artist>` | Now‑playing state (~1 s). |
| `LAYOUT\|LG;<lang>\|[PG;<index>;<count>;<name>]\|<key>\|<key>…` | Keys of the current page. `<key>` = `r,g,b,iconId,flags,label`; flags joined by `+`: `off` (muted), `act` (recording/streaming), `on` (active scene), `long` (has long‑press action), `w=<cpu\|ram\|gpu\|net\|batt>` (system gauge). `lang` = `tr en de pt br`. |
| `VOL\|<spotify 0..1000>\|<pc 0..1000>` | Volumes (‑1 = unknown). |
| `LYR\|<songId>\|<0 searching, 1 ready, 2 none>` | Lyrics status. |
| `SYS\|cpu\|ram\|gpu\|gpuTemp\|downKB\|upKB\|battery\|plugged` | System gauge values (1 s). |
| `NOTE\|<app>\|<title>\|<body>` | Show a notification banner. |
| `RES\|<key>\|<1 ok / 0 failed>` | Result of a key action (only used by the microphone key for the check/cross feedback). |

## PC → Switch (binary, chunked)

Every chunk carries up to **1400** payload bytes; the Switch collects chunks by `idx` and the PC repeats them until the matching id shows up in `HELLO`.

| Tag | Header after the tag | Payload |
|---|---|---|
| `ART` | `id(4) idx(2) total(2)` | 256×256 RGB24 album art |
| `ICO` | `slot(1, unused) id(4) idx(2) total(2)` | 256×256 RGBA key icon |
| `LRC` | `id(4) idx(2) total(2)` | zlib‑compressed synced lyrics (`[mm:ss.xx] line` per line) |

The constants `ART_SIZE`, `ICON_SIZE`, `CHUNK` in `server/server.py` must match `ART`, `ICON`, `CHUNK` in `source/main.cpp`.
