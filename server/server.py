"""
Deckly - PC server (Windows).

  * Runs the commands the Switch sends over UDP (Spotify control + macros)
  * Sends the "now playing" info, album art, lyrics, volumes and status to the Switch
  * Settings panel:  http://localhost:8765   (keys, pages, icons, OBS, notifications, language)

Install:  pip install -r requirements.txt      (start-server.bat does this for you)
Run:      python server.py
Env:      SD_ALLOWED_IP=<switch ip>   only accept commands from that address (optional)
"""
import asyncio
import base64
import io
import json
import os
import re
import socket
import struct
import subprocess
import threading
import time
import urllib.parse
import urllib.request
import webbrowser
import zlib
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import pyautogui
from PIL import Image, ImageOps

try:
    from winrt.windows.media.control import (
        GlobalSystemMediaTransportControlsSessionManager as SMTC,
        GlobalSystemMediaTransportControlsSessionPlaybackStatus as PBS,
    )
    from winrt.windows.storage.streams import Buffer, InputStreamOptions
    HAVE_SMTC = True
except Exception as _e:
    print(f"[warning] 'Now playing' is disabled ({_e}). Install the packages: pip install -r requirements.txt")
    HAVE_SMTC = False

UDP_HOST, UDP_PORT = "0.0.0.0", int(os.environ.get("SD_UDP_PORT", "5005"))   # Switch port (set SD_UDP_PORT to change it; same value on the Switch)
WEB_PORT = int(os.environ.get("SD_WEB_PORT", "8765"))   # settings panel port (set SD_WEB_PORT to change it)
ALLOWED_IP = os.environ.get("SD_ALLOWED_IP", "")   # ornek: set SD_ALLOWED_IP=192.168.1.50 -> yalnizca bu adresten (Switch) gelen komutlari kabul et
ART_SIZE = 256           # album kapagi 256x256 RGB (tam ekranda da keskin gorunsun)
ICON_SIZE = 256          # makro simgesi 256x256 RGBA (karolar buyuk oldugunda bile keskin kalsin)
CHUNK = 1400             # UDP paket verisi (basliklarla ~1411 bayt: Ethernet MTU'sunu asmaz)
MAX_MACROS = 9
VOLUME_STEP = 0.06
HERE = os.path.dirname(os.path.abspath(__file__))
CONFIG_PATH = os.path.join(HERE, "macros.json")
NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0)

pyautogui.FAILSAFE = False
pyautogui.PAUSE = 0


# ------------------------------------------------------------------ makro ayarlari
import extras

TYPES = ("hotkey", "write", "run", "app", "url", "action", "widget", "appvol", "seq", "obs")
NO_LONG = ("widget",)      # uzun basma eylemi olamayan turler
PAGE_MAX = 9                        # her sayfa en fazla 3x3 tus; Switch'te kaydirinca sayfa degisir


def default_macros():
    base = [
        ("Microphone", "#c0392b", "hotkey", "ctrl+shift+m"),
        ("Copy", "#2c7be5", "hotkey", "ctrl+c"),
        ("Paste", "#2c7be5", "hotkey", "ctrl+v"),
        ("Desktop", "#8e44ad", "hotkey", "win+d"),
        ("Notepad", "#7f8c8d", "run", "notepad.exe"),
    ]
    return [{"label": l, "color": c, "type": t, "value": v, "icon": "", "show_label": False,
             "long_type": "", "long_value": ""} for l, c, t, v in base]


macros_lock = threading.Lock()
store = {"main": default_macros(), "pages": []}   # pages: [{"id", "name", "macros": [...]}]
cur_page = None                     # None: ana sayfa; yoksa Switch'te gosterilen sayfanin kimligi
macros = list(store["main"])        # ekranda gosterilen sayfanin tuslari (alt sayfada ilk tus "Geri")
icon_rt = []                        # gosterilen tuslarin simgeleri {"id", "rgba"}
all_icons = {}                      # kimlik -> rgba: TUM sayfalardaki simgeler (Switch'e onceden gonderilir)
_icon_cache = {}
settings = {"mono": False,          # True: simgeleri siyah-beyaz goster
            "obs": {"host": "127.0.0.1", "port": 4455, "password": ""},
            "notify": {"enabled": True, "apps": ["discord"]},
            "lang": "",               # arayuz dili: tr | en | de | pt | br | fr | ja | ar (panel + Switch yazilari)
            "theme": 0}               # Switch temasi: 0 varsayilan, 1 neon sahil, 2 aurora, 3 yilbasi
layout_dirty = threading.Event()
WAL_W, WAL_H = 480, 270                    # duvar kagidi: Switch'e RGB24 olarak gider (ekrana buyutulur)
WAL_PATH = os.path.join(HERE, "wallpaper.png")  # panelden secilen resmin kopyasi (git'e girmez)
WAL_MAX_BYTES = 8 * 1024 * 1024            # yuklenecek resmin ustsinir boyutu
obs = extras.Obs(lambda: settings["obs"])
stats = extras.Stats()
notifier = extras.Notifier(lambda: settings["notify"], lambda *a: notify_push(*a))


def clean_macro(m):
    color = str(m.get("color", "#34495e"))
    if not (len(color) == 7 and color[0] == "#"):
        color = "#34495e"
    typ = m.get("type", "hotkey")
    if typ not in TYPES:
        typ = "hotkey"
    icon = str(m.get("icon", ""))
    if not icon.startswith("data:image/") or len(icon) > 300_000:
        icon = ""
    lt = m.get("long_type", "")
    if lt not in TYPES or lt in NO_LONG:
        lt = ""
    return {"label": str(m.get("label", "")).strip()[:24], "color": color, "type": typ,
            "value": str(m.get("value", ""))[:6000], "icon": icon, "show_label": bool(m.get("show_label")),
            "long_type": lt, "long_value": str(m.get("long_value", ""))[:6000]}


def clean_page(p, used):
    pid = re.sub(r"\W", "", str(p.get("id") or ""))[:16] or f"p{int(time.time() * 1000) % 10**8}"
    while pid in used:
        pid += "x"
    used.add(pid)
    return {"id": pid, "name": str(p.get("name", "Sayfa")).strip()[:20] or "Sayfa",
            "macros": [clean_macro(x) for x in p.get("macros", [])][:PAGE_MAX]}


def all_macros():
    return store["main"] + [m for p in store["pages"] for m in p["macros"]]


def make_icon(data_url):
    """data URL -> {"id", "rgba"} (256x256 RGBA)"""
    if not data_url:
        return {"id": 0, "rgba": b""}
    ckey = (data_url, settings["mono"])
    if ckey in _icon_cache:
        return _icon_cache[ckey]
    try:
        raw = base64.b64decode(data_url.split(",", 1)[1])
        img = Image.open(io.BytesIO(raw)).convert("RGBA")
        img = ImageOps.contain(img, (ICON_SIZE, ICON_SIZE), Image.LANCZOS)  # kucukse buyutur, buyukse kucultur
        canvas = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), (0, 0, 0, 0))
        canvas.paste(img, ((ICON_SIZE - img.width) // 2, (ICON_SIZE - img.height) // 2))
        if settings["mono"]:  # renksiz (gri tonlu) simge; koyu logolar da okunsun diye aciltilir
            a = canvas.getchannel("A")
            g = ImageOps.autocontrast(ImageOps.grayscale(canvas.convert("RGB")))
            g = g.point(lambda v: 120 + int(v * 0.58))
            canvas = Image.merge("RGBA", (g, g, g, a))
        rgba = canvas.tobytes()
        res = {"id": (zlib.crc32(rgba) & 0x7FFFFFFF) or 1, "rgba": rgba}
    except Exception as e:
        print(f"[uyari] simge islenemedi: {e}")
        res = {"id": 0, "rgba": b""}
    if len(_icon_cache) > 200:
        _icon_cache.clear()
    _icon_cache[ckey] = res
    return res


DEFAULT_BADGES = {
    "seq": ("\uE945", "#a855f7", "#6b21a8"),
    "obs:record": ("\uE7C8", "#ef4444", "#991b1b"), "obs:stream": ("\uE93E", "#a855f7", "#6b21a8"),
    "obs:pause": ("\uE769", "#f59e0b", "#b45309"), "obs:replay": ("\uE895", "#0ea5e9", "#0369a1"),
    "obs:scene": ("\uE81E", "#6366f1", "#3730a3"), "obs:mute": ("\uE720", "#22c55e", "#15803d"),
    "appvol:mute": ("\uE74F", "#f59e0b", "#b45309"), "appvol:up": ("\uE767", "#22c55e", "#15803d"),
    "appvol:down": ("\uE993", "#3b82f6", "#1d4ed8"),
}


def default_icon(m):
    """Simgesi olmayan yeni tur tuslar icin otomatik renkli rozet (data URL); yoksa bos."""
    t, v = m["type"], m["value"]
    if t == "obs":
        key = "obs:" + v.partition(":")[0]
    elif t == "appvol":
        key = "appvol:" + v.partition("|")[2]
    else:
        key = t
    spec = DEFAULT_BADGES.get(key)
    if not spec:
        return ""
    k = "def:" + key
    if k not in _preset_icons:
        _preset_icons[k] = badge_icon(spec[0], spec[1], spec[2], False)
    return _preset_icons[k]


def effective_icon(m):
    if m["icon"]:
        return m["icon"]
    return default_icon(m)


def rebuild_view():
    """Gosterilen sayfanin tuslarini ve tum sayfalardaki simgeleri hazirlar."""
    global macros, icon_rt, all_icons, cur_page
    pg = next((p for p in store["pages"] if p["id"] == cur_page), None)
    if pg is None:
        cur_page = None
    lst = list(pg["macros"]) if pg else list(store["main"])
    rt = [make_icon(effective_icon(m)) for m in lst]
    allic = {}
    for m in all_macros():
        r = make_icon(effective_icon(m))
        if r["id"]:
            allic[r["id"]] = r["rgba"]
    with macros_lock:
        macros, icon_rt, all_icons = lst, rt, allic
    obs.watch = {m["value"].partition(":")[2] for m in all_macros()
                 if m["type"] == "obs" and m["value"].startswith("mute:")}
    layout_dirty.set()


def set_store(main, pages=None, mono=None, new_settings=None):
    global store
    if mono is not None:
        settings["mono"] = bool(mono)
    if new_settings:
        o = new_settings.get("obs") or {}
        try:
            port = int(o.get("port") or 4455)
        except (TypeError, ValueError):
            port = 4455
        settings["obs"] = {"host": str(o.get("host") or "127.0.0.1")[:64], "port": port,
                           "password": str(o.get("password", ""))[:128]}
        settings["lang"] = new_settings.get("lang") if new_settings.get("lang") in LANGS else ""
        try:
            th = int(new_settings.get("theme", 0))
        except (TypeError, ValueError):
            th = 0
        settings["theme"] = th if th in (0, 1, 2, 3) else 0
        n = new_settings.get("notify") or {}
        settings["notify"] = {"enabled": bool(n.get("enabled", True)),
                              "apps": [str(a).strip()[:60] for a in n.get("apps", []) if str(a).strip()][:20]}
    if pages is None:
        pages = store["pages"]
    used = set()
    # klasor kaldirildi; 3x5 doneminden kalan sarki widget'i da atilir (bu surumde yok)
    keep = lambda lst: [m for m in lst if m.get("type") != "folder" and not (m.get("type") == "widget" and m.get("value") == "song")]
    store = {"main": [clean_macro(m) for m in keep(main)][:MAX_MACROS] or default_macros()[:1],
             "pages": [clean_page(dict(p, macros=keep(p.get("macros", []))), used) for p in pages][:11]}
    rebuild_view()


def load_macros():
    if os.path.exists(CONFIG_PATH):
        try:
            with open(CONFIG_PATH, encoding="utf-8") as f:
                data = json.load(f)
            set_store(data["macros"], data.get("pages", []), data.get("mono", False), data.get("settings"))
            return
        except Exception as e:
            print(f"[uyari] macros.json okunamadi: {e}")
    save_macros(default_macros())


def save_macros(main, pages=None, mono=None, new_settings=None):
    set_store(main, pages, mono, new_settings)
    with open(CONFIG_PATH, "w", encoding="utf-8") as f:
        json.dump({"macros": store["main"], "pages": store["pages"], "mono": settings["mono"],
                   "settings": {"obs": settings["obs"], "notify": settings["notify"], "lang": settings["lang"],
                                "theme": settings["theme"]}}, f, ensure_ascii=False, indent=2)


def upgrade_icons():
    """Eski (128 px) kayitli uygulama simgelerini 256 px kaynaktan yeniden uretir. Kullanicinin yukledigi
    ozel resimlere dokunmaz: yalnizca yeni cikarilan simge eskisiyle ayni resimse (kucuk fark) degistirilir."""
    from PIL import ImageChops, ImageStat

    def flat(im, size):
        bg = Image.new("RGBA", (size, size), (0, 0, 0, 255))
        bg.alpha_composite(im.resize((size, size), Image.LANCZOS))
        return bg.convert("RGB")

    try:
        changed = False
        for m in all_macros():
            ic = m.get("icon", "")
            if m.get("type") != "app" or not m.get("value") or not ic:
                continue
            old = Image.open(io.BytesIO(base64.b64decode(ic.split(",", 1)[1]))).convert("RGBA")
            if old.width >= ICON_SIZE:
                continue
            url = extract_icon(m["value"])
            if not url:
                continue
            new = Image.open(io.BytesIO(base64.b64decode(url.split(",", 1)[1]))).convert("RGBA")
            diff = sum(ImageStat.Stat(ImageChops.difference(flat(old, 64), flat(new, 64))).mean) / 3
            if diff < 14:
                m["icon"] = url
                changed = True
                print(f"  simge yenilendi (256 px): {m.get('label') or m['value'][-30:]}")
        if changed:
            save_macros(store["main"], store["pages"])
    except Exception as e:
        print(f"[uyari] simge yenileme: {e}")


def page_ids():
    return [None] + [p["id"] for p in store["pages"]]


def page_index():
    ids = page_ids()
    return ids.index(cur_page) if cur_page in ids else 0


def goto_page(pid):
    global cur_page
    cur_page = pid if pid and any(p["id"] == pid for p in store["pages"]) else None
    rebuild_view()
    send(build_layout())


def page_step(d):
    """Switch'te kaydirma: d=+1 sonraki, -1 onceki sayfa (uclarda donmez)."""
    ids = page_ids()
    j = page_index() + d
    if 0 <= j < len(ids):
        goto_page(ids[j])


def run_step(t, v):
    """Tek bir eylemi calistirir; basarili ise True."""
    v = v.strip()
    if not v:
        return False
    try:
        if t == "hotkey":
            pyautogui.hotkey(*[k.strip().lower() for k in v.split("+") if k.strip()])
        elif t == "write":
            pyautogui.write(v, interval=0.01)
        elif t == "run":
            subprocess.Popen(v, shell=True)
        elif t == "app":
            os.startfile(v)  # .exe, .lnk (baslat menusu kisayolu), dosya...
        elif t == "url":
            if not v.lower().startswith(("http://", "https://")):
                return False
            webbrowser.open(v)
        elif t == "action":
            do_action(v)
        elif t == "appvol":
            return extras.appvol(v)
        elif t == "obs":
            return obs.do(v)
        elif t == "seq":
            ok = True
            for st in json.loads(v)[:30]:
                tt = str(st.get("type", ""))
                if tt in TYPES and tt not in ("seq", "widget"):
                    ok = run_step(tt, str(st.get("value", ""))) and ok
                try:
                    w = int(st.get("wait") or 0)
                except (TypeError, ValueError):
                    w = 0
                if w > 0:
                    time.sleep(min(w, 60000) / 1000.0)
            return ok
        else:
            return False
        return True
    except Exception as e:
        print(f"  ! makro hatasi ({t}): {e}")
        return False


def run_macro(idx, long=False):
    with macros_lock:
        m = dict(macros[idx]) if 0 <= idx < len(macros) else None
    if not m:
        return
    if long:
        if not m["long_type"] or not m["long_value"].strip():
            return
        t, v = m["long_type"], m["long_value"]
    else:
        t, v = m["type"], m["value"]
    if t == "widget":
        return
    ok = run_step(t, v)
    if t == "action" and v.strip() == "mic_toggle":  # tik/carpi geri bildirimi yalnizca mikrofon tusunda
        send(f"RES|{idx}|{1 if ok else 0}".encode())
    if t in ("action", "appvol", "obs"):
        state_wake.set()


# ------------------------------------------------------------------ yerlesik eylemler + hazir kisayollar
ACTIONS = {"mic_toggle": "Mikrofonu aç/kapat", "mute_toggle": "Bilgisayar sesini aç/kapat"}


def do_action(name):
    """Kisayolu olmayan islemler (Windows ses uc noktalarina dogrudan). Her cagri kendi COM kutuphanesini kurar."""
    import comtypes
    from comtypes import CLSCTX_ALL
    from ctypes import POINTER, cast
    from pycaw.pycaw import AudioUtilities, IAudioEndpointVolume
    comtypes.CoInitialize()
    dev = ep = None
    try:
        if name == "mic_toggle":
            dev = AudioUtilities.GetMicrophone()
            raw = dev.Activate(IAudioEndpointVolume._iid_, CLSCTX_ALL, None)
            ep = cast(raw, POINTER(IAudioEndpointVolume))
            _com_leak.append((dev, raw, ep))  # serbest birakilmaz (cift Release cokmesini onler)
            label = "Mikrofon"
        elif name == "mute_toggle":
            d = AudioUtilities.GetSpeakers()
            ep = d.EndpointVolume
            _com_leak.append((d, ep))
            label = "Bilgisayar sesi"
        else:
            return
        new = 0 if ep.GetMute() else 1
        ep.SetMute(new, None)
        print(f"  {label}: {'KAPALI (sessiz)' if new else 'ACIK'}")
        state_wake.set()  # tus simgesi hemen guncellensin
    finally:
        pass  # CoUninitialize cagrilmaz: nesneler yasamaya devam eder, is parcacigi bitince sistem temizler


# Hazir kisayollar: (anahtar, ad, tur, deger, simge karakteri [Segoe MDL2], renk1, renk2, ustu cizili mi)
PRESETS = [
    ("mic", "Mikrofon aç/kapat", "action", "mic_toggle", "\uE720", "#22c55e", "#15803d", False),
    ("snip", "Ekran alıntısı", "hotkey", "win+shift+s", "\uE8C6", "#3b82f6", "#1d4ed8", False),
    ("clip", "Game Bar klip (son 30 sn)", "hotkey", "win+alt+g", "\uE714", "#8b5cf6", "#5b21b6", False),
    ("rec", "Game Bar kayıt başlat/durdur", "hotkey", "win+alt+r", "\uE7C8", "#f43f5e", "#9f1239", False),
    ("mute", "Bilgisayar sesini kapat", "action", "mute_toggle", "\uE767", "#f59e0b", "#b45309", False),
    ("task", "Görev Yöneticisi", "hotkey", "ctrl+shift+esc", "\uE9D9", "#14b8a6", "#0f766e", False),
    ("desk", "Masaüstünü göster", "hotkey", "win+d", "\uE7F4", "#06b6d4", "#0e7490", False),
    ("shot", "Tam ekran görüntüsü (kaydeder)", "hotkey", "win+printscreen", "\uE8B9", "#22c55e", "#15803d", False),
    ("lock", "Bilgisayarı kilitle", "hotkey", "win+l", "\uE72E", "#64748b", "#334155", False),
]
_preset_icons = {}
# Durumu olan eylemlerin "kapali/sessiz" simgesi: eylem -> (simge, renk1, renk2); kirmizi rozet = kapali
OFF_BADGE = {"mic_toggle": ("", "#ef4444", "#991b1b"), "mute_toggle": ("", "#ef4444", "#991b1b")}


def preset_icon(key):
    if key in _preset_icons:
        return _preset_icons[key]
    p = next(x for x in PRESETS if x[0] == key)
    url = badge_icon(p[4], p[5], p[6], p[7])
    _preset_icons[key] = url
    return url


def off_icon(action):
    k = "off:" + action
    if k not in _preset_icons:
        g, c1, c2 = OFF_BADGE[action]
        _preset_icons[k] = badge_icon(g, c1, c2, False)
    return _preset_icons[k]


def badge_icon(glyph, c1, c2, slash):
    """Renkli yuvarlak kose rozet + beyaz Windows simgesi (256x256), data URL."""
    from PIL import ImageDraw, ImageFont
    S, F = 256, 3                                  # 3x buyuk ciz, kucult (kenarlar yumusak)
    big = S * F
    hexrgb = lambda h: tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))
    a, b = hexrgb(c1), hexrgb(c2)
    grad = Image.new("RGB", (big, big))
    px = grad.load()
    for y in range(big):
        t = y / (big - 1)
        col = tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))
        for x in range(big):
            px[x, y] = col
    mask = Image.new("L", (big, big), 0)
    m = int(big * 0.04)
    ImageDraw.Draw(mask).rounded_rectangle([m, m, big - m, big - m], radius=int(big * 0.22), fill=255)
    badge = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    badge.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(badge)
    font = ImageFont.truetype(os.path.join(os.environ.get("WINDIR", r"C:\Windows"), "Fonts", "segmdl2.ttf"), int(big * 0.52))
    bb = d.textbbox((0, 0), glyph, font=font)
    d.text(((big - (bb[2] - bb[0])) / 2 - bb[0], (big - (bb[3] - bb[1])) / 2 - bb[1]), glyph, font=font, fill="white")
    if slash:  # kapali durumu: capraz cizgi (rozet renginde kontur + beyaz)
        w = int(big * 0.05)
        x0, y0, x1, y1 = big * 0.30, big * 0.26, big * 0.70, big * 0.74
        d.line([(x0, y0), (x1, y1)], fill=c2, width=w * 3)
        d.line([(x0, y0), (x1, y1)], fill="white", width=w)
    out = badge.resize((S, S), Image.LANCZOS)
    buf = io.BytesIO()
    out.save(buf, "PNG")
    return "data:image/png;base64," + base64.b64encode(buf.getvalue()).decode()


# Tus simgesi durumu gosterir: mikrofon/ses kapaliyken kirmizi rozetli "kapali" simge cikar.
state_wake = threading.Event()
state_now = {}      # "mic_toggle"/"mute_toggle"/"app:<islem>" -> True: kapali/sessiz


def read_mute_states():
    """(mikrofon sessiz mi, bilgisayar sesi sessiz mi); okunamayan None."""
    from comtypes import CLSCTX_ALL
    from ctypes import POINTER, cast
    from pycaw.pycaw import AudioUtilities, IAudioEndpointVolume
    # NESNELER BIR KEZ ACILIR VE HIC SERBEST BIRAKILMAZ: cast ile olusan isaretci, Activate'in dondurdugu ile
    # ayni COM nesnesini paylasir; ikisi de serbest birakilinca sayac tasar ve Python sessizce coker.
    mic = spk = None
    try:
        if "mic" not in _com_keep:
            dev = AudioUtilities.GetMicrophone()
            raw = dev.Activate(IAudioEndpointVolume._iid_, CLSCTX_ALL, None)
            _com_keep["mic"] = (dev, raw, cast(raw, POINTER(IAudioEndpointVolume)))
        mic = bool(_com_keep["mic"][2].GetMute())
    except Exception:
        _com_keep.pop("mic", None)
    try:
        if "spk" not in _com_keep:
            d = AudioUtilities.GetSpeakers()
            _com_keep["spk"] = (d, d.EndpointVolume)
        spk = bool(_com_keep["spk"][1].GetMute())
    except Exception:
        _com_keep.pop("spk", None)
    return mic, spk


_com_keep = {}   # durum izleyicisinin kalici COM nesneleri (yalnizca o is parcaciginda kullanilir)
_com_leak = []   # eylemlerde (do_action) kullanilan nesneler de serbest birakilmaz (cok kucuk, tus basimi basina)


def state_icon_worker():
    """Tus durumlarini (mikrofon, ses, uygulama sesi, OBS) izler; degisince yerlesimi yeniden gonderir."""
    import comtypes
    comtypes.CoInitialize()
    last = None
    while True:
        state_wake.wait(0.5)
        state_wake.clear()
        try:
            mic, spk = read_mute_states()
            state_now["mic_toggle"], state_now["mute_toggle"] = mic, spk
            for m in all_macros():
                if m["type"] == "appvol" and m["value"].endswith("|mute"):
                    proc = m["value"].split("|")[0].lower()
                    state_now["app:" + proc] = extras.appmute_state(proc)
            with macros_lock:
                sig = tuple(tile_flags(m) for m in macros)
            if sig != last:
                last = sig
                layout_dirty.set()
        except Exception as e:
            print(f"  ! durum izleyici: {e}")
            time.sleep(1)


ACTIONS_PT = {"mic_toggle": "Silenciar / ativar microfone", "mute_toggle": "Silenciar / ativar som do PC"}
ACTIONS_BR = ACTIONS_PT
PRESET_PT = {"mic": "Microfone ligar/desligar", "snip": "Captura de ecrã (recorte)", "clip": "Clipe da Game Bar (últimos 30 s)",
             "rec": "Gravação da Game Bar iniciar/parar", "mute": "Silenciar som do PC", "task": "Gestor de Tarefas",
             "desk": "Mostrar ambiente de trabalho", "shot": "Captura de ecrã completa (guarda)", "lock": "Bloquear computador"}
PRESET_BR = {"mic": "Microfone ligar/desligar", "snip": "Captura de tela (recorte)", "clip": "Clipe da Game Bar (últimos 30 s)",
             "rec": "Gravação da Game Bar iniciar/parar", "mute": "Silenciar som do PC", "task": "Gerenciador de Tarefas",
             "desk": "Mostrar área de trabalho", "shot": "Captura de tela completa (salva)", "lock": "Bloquear computador"}
ACTIONS_DE = {"mic_toggle": "Mikrofon stummschalten / aufheben", "mute_toggle": "PC-Ton stummschalten / aufheben"}
PRESET_DE = {"mic": "Mikrofon ein/aus", "snip": "Screenshot (Ausschnitt)", "clip": "Game-Bar-Clip (letzte 30 s)",
             "rec": "Game-Bar-Aufnahme Start/Stopp", "mute": "PC-Ton stummschalten", "task": "Task-Manager",
             "desk": "Desktop anzeigen", "shot": "Vollbild-Screenshot (speichert)", "lock": "Computer sperren"}
ACTIONS_EN = {"mic_toggle": "Toggle microphone mute", "mute_toggle": "Toggle PC sound mute"}
PRESET_EN = {"mic": "Toggle microphone", "snip": "Screenshot (snip)", "clip": "Game Bar clip (last 30 s)",
             "rec": "Game Bar record start/stop", "mute": "Mute PC sound", "task": "Task Manager",
             "desk": "Show desktop", "shot": "Full screenshot (saves)", "lock": "Lock computer"}
LANGS = ("tr", "en", "de", "pt", "br", "fr", "ja", "ar")
ACTIONS_FR = {"mic_toggle": "Couper/rétablir le micro", "mute_toggle": "Couper/rétablir le son du PC"}
PRESET_FR = {"mic": "Activer/désactiver le micro", "snip": "Capture d'écran (extrait)", "clip": "Clip de la Game Bar (30 dernières s)",
             "rec": "Game Bar : démarrer/arrêter l'enregistrement", "mute": "Couper/rétablir le son du PC", "task": "Gestionnaire des tâches",
             "desk": "Afficher le bureau", "shot": "Capture d'écran complète (enregistre)", "lock": "Verrouiller l'ordinateur"}
ACTIONS_JA = {"mic_toggle": "マイクのミュート切替", "mute_toggle": "PCのサウンドのミュート切替"}
PRESET_JA = {"mic": "マイクのオン/オフ", "snip": "スクリーンショット（範囲指定）", "clip": "ゲームバーのクリップ（直近30秒）",
             "rec": "ゲームバーの録画 開始/停止", "mute": "PCのサウンドをミュート", "task": "タスクマネージャー",
             "desk": "デスクトップを表示", "shot": "全画面スクリーンショット（保存）", "lock": "コンピューターをロック"}
ACTIONS_AR = {"mic_toggle": "كتم/إلغاء كتم الميكروفون", "mute_toggle": "كتم/إلغاء كتم صوت الكمبيوتر"}
PRESET_AR = {"mic": "تشغيل/إيقاف الميكروفون", "snip": "لقطة شاشة (تحديد)", "clip": "مقطع من Game Bar (آخر 30 ثانية)",
             "rec": "Game Bar: بدء/إيقاف التسجيل", "mute": "كتم صوت الكمبيوتر", "task": "مدير المهام",
             "desk": "إظهار سطح المكتب", "shot": "لقطة شاشة كاملة (تُحفظ)", "lock": "قفل الكمبيوتر"}


def presets_json():
    return [{"key": k, "label": l, "label_en": PRESET_EN.get(k, l), "label_de": PRESET_DE.get(k, l), "label_pt": PRESET_PT.get(k, l), "label_br": PRESET_BR.get(k, l), "label_fr": PRESET_FR.get(k, l), "label_ja": PRESET_JA.get(k, l), "label_ar": PRESET_AR.get(k, l), "color": c1, "type": t, "value": v, "icon": preset_icon(k)}
            for k, l, t, v, g, c1, c2, s in PRESETS]


def tile_flags(m):
    """Switch'e giden durum bayraklari: off (kapali/sessiz), act (kayit/yayin), on (secili), long, w=widget."""
    fl = []
    t, v = m["type"], m["value"].strip()
    if t == "action" and state_now.get(v):
        fl.append("off")
    elif t == "appvol" and v.endswith("|mute") and state_now.get("app:" + v.split("|")[0].lower()):
        fl.append("off")
    elif t == "obs":
        k, _, a = v.partition(":")
        st = obs.state
        if k == "record" and st["recording"]:
            fl.append("act")
        elif k == "stream" and st["streaming"]:
            fl.append("act")
        elif k == "scene" and a and st["scene"] == a:
            fl.append("on")
        elif k == "mute" and st["muted"].get(a):
            fl.append("off")
    if m["long_type"] and m["long_value"].strip():
        fl.append("long")
    if t == "widget":
        fl.append("w=" + (v or "cpu"))
    return "+".join(fl)


def build_layout():
    parts = ["LAYOUT", "LG;" + (settings["lang"] or "en")]
    if settings["theme"]:   # TH;n yalnizca tema secilmisse gider (varsayilanda eski bicim)
        parts.append(f"TH;{settings['theme']}")
    n = 1 + len(store["pages"])
    if n > 1:   # sayfa bilgisi: PG;sira;toplam;ad  (Switch'te nokta gostergesi + kaydirma)
        pname = "Ana sayfa" if cur_page is None else next((p["name"] for p in store["pages"] if p["id"] == cur_page), "")
        parts.append(f"PG;{page_index()};{n};" + re.sub(r"[;,|]", " ", pname))
    with macros_lock:
        for m, ic in zip(macros, icon_rt):
            c = m["color"].lstrip("#")
            r, g, b = int(c[0:2], 16), int(c[2:4], 16), int(c[4:6], 16)
            label = re.sub(r"[,|]", " ", m["label"]) if m["show_label"] else ""
            parts.append(f"{r},{g},{b},{ic['id']},{tile_flags(m)},{label}")
    return "|".join(parts).encode("utf-8")


# ------------------------------------------------------------------ uygulama listesi + simge
def list_apps():
    roots = [os.path.join(os.environ.get("ProgramData", ""), r"Microsoft\Windows\Start Menu\Programs"),
             os.path.join(os.environ.get("APPDATA", ""), r"Microsoft\Windows\Start Menu\Programs")]
    apps = {}
    for root in roots:
        for dp, _, files in os.walk(root):
            for f in files:
                if f.lower().endswith(".lnk"):
                    name = f[:-4]
                    if any(w in name.lower() for w in ("uninstall", "kaldir", "kaldır")):
                        continue
                    apps.setdefault(name, os.path.join(dp, f))
    for name, appid in list_store_apps():          # Microsoft Store (UWP/MSIX) uygulamalari
        apps.setdefault(name, STORE_PREFIX + appid)
    return [{"name": n, "path": p} for n, p in sorted(apps.items(), key=lambda x: x[0].lower())]


STORE_PREFIX = "shell:AppsFolder\\"
_store_cache = {"t": 0.0, "apps": []}


def _powershell(script, env_extra=None, timeout=30):
    env = dict(os.environ, **(env_extra or {}))
    full = "[Console]::OutputEncoding=[Text.Encoding]::UTF8;" + script
    return subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", full],
                          capture_output=True, text=True, encoding="utf-8", errors="replace",
                          timeout=timeout, env=env, creationflags=NO_WINDOW).stdout


def list_store_apps():
    """Get-StartApps: AppID icinde '!' olanlar Store uygulamasi (orn. SpotifyAB.SpotifyMusic_xxx!Spotify)."""
    if time.time() - _store_cache["t"] < 120 and _store_cache["apps"]:
        return _store_cache["apps"]
    try:
        out = _powershell("Get-StartApps | Where-Object { $_.AppID -like '*!*' } | "
                          "ForEach-Object { $_.Name + \"`t\" + $_.AppID }")
        apps = []
        for line in out.splitlines():
            if "\t" in line:
                name, appid = line.split("\t", 1)
                apps.append((name.strip(), appid.strip()))
        _store_cache.update(t=time.time(), apps=apps)
    except Exception as e:
        print(f"[uyari] Store uygulamalari listelenemedi: {e}")
    return _store_cache["apps"]


def store_icon_file(appid):
    """Paketin manifestinden en buyuk logo dosyasini bul."""
    import xml.etree.ElementTree as ET
    fam, _, app_id = appid.partition("!")
    loc = _powershell("(Get-AppxPackage | Where-Object { $_.PackageFamilyName -eq $env:SD_FAM } | "
                      "Select-Object -First 1).InstallLocation", {"SD_FAM": fam}).strip()
    manifest = os.path.join(loc, "AppxManifest.xml")
    if not loc or not os.path.exists(manifest):
        return None
    root = ET.parse(manifest).getroot()
    strip = lambda t: t.rsplit("}", 1)[-1]
    for app in root.iter():
        if strip(app.tag) != "Application" or app.get("Id", "").lower() != app_id.lower():
            continue
        for ve in app.iter():
            if strip(ve.tag) != "VisualElements":
                continue
            for attr in ("Square44x44Logo", "Square150x150Logo", "Square71x71Logo", "Logo"):
                rel = ve.get(attr)
                if not rel:
                    continue
                folder = os.path.join(loc, os.path.dirname(rel))
                stem = os.path.splitext(os.path.basename(rel))[0].lower()
                if not os.path.isdir(folder):
                    continue
                cands = [f for f in os.listdir(folder)
                         if f.lower().startswith(stem) and f.lower().endswith(".png")
                         and "contrast" not in f.lower()]
                if cands:
                    best = max(cands, key=lambda f: ("unplated" in f.lower(), "targetsize-256" in f.lower(),
                                                     os.path.getsize(os.path.join(folder, f))))
                    return os.path.join(folder, best)
    return None


ICON_PS = r"""
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class SDX { [DllImport("user32.dll", CharSet=CharSet.Unicode)]
 public static extern uint PrivateExtractIcons(string f, int i, int cx, int cy, IntPtr[] h, uint[] ids, uint n, uint fl); }
"@
$p = $env:SD_PATH; $src = $p; $idx = 0
if ($p.ToLower().EndsWith('.lnk')) {
  $l = (New-Object -ComObject WScript.Shell).CreateShortcut($p)
  $parts = $l.IconLocation -split ','
  if ($parts[0] -and (Test-Path $parts[0])) { $src = $parts[0]; if ($parts.Count -gt 1) { [int]::TryParse($parts[1], [ref]$idx) | Out-Null } }
  elseif ($l.TargetPath -and (Test-Path $l.TargetPath)) { $src = $l.TargetPath }
}
$bmp = $null
try {
  $h = New-Object IntPtr[] 1; $ids = New-Object uint32[] 1
  $n = [SDX]::PrivateExtractIcons($src, $idx, 256, 256, $h, $ids, 1, 0)
  if ($n -ge 1 -and $h[0] -ne [IntPtr]::Zero) { $bmp = [System.Drawing.Icon]::FromHandle($h[0]).ToBitmap() }
} catch {}
if (-not $bmp) { $bmp = [System.Drawing.Icon]::ExtractAssociatedIcon($src).ToBitmap() }
$ms = New-Object System.IO.MemoryStream
$bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
[Convert]::ToBase64String($ms.ToArray())
"""


def extract_icon(path):
    if path.startswith(STORE_PREFIX):
        f = store_icon_file(path[len(STORE_PREFIX):])
        if not f:
            return ""
        img = Image.open(f).convert("RGBA")
    else:
        if not os.path.exists(path):
            return ""
        out = _powershell(ICON_PS, {"SD_PATH": path}, timeout=20).strip()
        if not out:
            return ""
        img = Image.open(io.BytesIO(base64.b64decode(out))).convert("RGBA")
    img = ImageOps.contain(img, (ICON_SIZE, ICON_SIZE), Image.LANCZOS)
    canvas = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), (0, 0, 0, 0))
    canvas.paste(img, ((ICON_SIZE - img.width) // 2, (ICON_SIZE - img.height) // 2))
    img = canvas
    buf = io.BytesIO()
    img.save(buf, "PNG")
    return "data:image/png;base64," + base64.b64encode(buf.getvalue()).decode()


# ------------------------------------------------------------------ Spotify kontrolu
LOOP = None
MGR = None


def pick_session(mgr):
    """Sadece Spotify oturumu: YouTube vb. etkilenmesin."""
    for s in mgr.get_sessions():
        if "spotify" in s.source_app_user_model_id.lower():
            return s
    return None


async def spotify_cmd(name, arg=None):
    if MGR is None:
        return
    sess = pick_session(MGR)
    if sess is None:
        return
    try:
        if name == "toggle":
            await sess.try_toggle_play_pause_async()
        elif name == "next":
            await sess.try_skip_next_async()
        elif name == "prev":
            await sess.try_skip_previous_async()
        elif name == "seek" and np["dur"] > 0:
            await sess.try_change_playback_position_async(int(arg * np["dur"] * 10000))
    except Exception as e:
        print(f"  ! Spotify komutu hatasi: {e}")


def run_spotify(name, arg=None):
    if LOOP is not None:
        asyncio.run_coroutine_threadsafe(spotify_cmd(name, arg), LOOP)


def change_volume(delta):
    """Sadece Spotify'in ses seviyesi (Windows ses karistiricisi); sistem sesine dokunmaz."""
    try:
        import comtypes
        from pycaw.pycaw import AudioUtilities
        comtypes.CoInitialize()
        try:
            for s in AudioUtilities.GetAllSessions():
                if s.Process and s.Process.name().lower() == "spotify.exe":
                    v = s.SimpleAudioVolume
                    v.SetMasterVolume(min(1.0, max(0.0, v.GetMasterVolume() + delta)), None)
                    return
        finally:
            comtypes.CoUninitialize()
    except ImportError:
        pyautogui.press("volumeup" if delta > 0 else "volumedown")  # pycaw yoksa sistem sesi
    except Exception as e:
        print(f"  ! ses hatasi: {e}")


# ------------------------------------------------------------------ ses cubuklari (PC + Spotify)
vol_state = {"sp": -1.0, "pc": -1.0}      # son okunan degerler (0..1), -1: bilinmiyor
vol_target = {"sp": None, "pc": None}     # Switch'ten istenen yeni degerler
vol_lock = threading.Lock()
vol_event = threading.Event()


def set_volume(kind, value):
    """Switch'ten gelen ses cubugu degeri. Tek bir isci is parcacigi uygular (COM icin)."""
    with vol_lock:
        vol_target[kind] = min(1.0, max(0.0, value))
    vol_event.set()


def volume_worker():
    import comtypes
    from pycaw.pycaw import AudioUtilities
    comtypes.CoInitialize()
    endpoint = None
    last_poll = 0.0
    while True:
        vol_event.wait(0.25)
        vol_event.clear()
        with vol_lock:
            sp_t, pc_t = vol_target["sp"], vol_target["pc"]
            vol_target["sp"] = vol_target["pc"] = None
        try:
            sessions = None
            if sp_t is not None:   # sadece Spotify uygulamasinin sesi
                sessions = AudioUtilities.GetAllSessions()
                for s in sessions:
                    if s.Process and s.Process.name().lower() == "spotify.exe":
                        s.SimpleAudioVolume.SetMasterVolume(sp_t, None)
                        vol_state["sp"] = sp_t
                        break
            if pc_t is not None:   # bilgisayarin ana sesi
                if endpoint is None:
                    endpoint = AudioUtilities.GetSpeakers().EndpointVolume
                endpoint.SetMasterVolumeLevelScalar(pc_t, None)
                vol_state["pc"] = pc_t
            if time.time() - last_poll > 0.4:   # mevcut seviyeleri oku (Switch'e gosterilir)
                last_poll = time.time()
                if endpoint is None:
                    endpoint = AudioUtilities.GetSpeakers().EndpointVolume
                vol_state["pc"] = float(endpoint.GetMasterVolumeLevelScalar())
                found = -1.0
                for s in AudioUtilities.GetAllSessions():
                    if s.Process and s.Process.name().lower() == "spotify.exe":
                        found = float(s.SimpleAudioVolume.GetMasterVolume())
                        break
                vol_state["sp"] = found
        except Exception as e:
            print(f"  ! ses hatasi: {e}")
            endpoint = None
            time.sleep(0.5)


def send_volumes():
    sp, pc = vol_state["sp"], vol_state["pc"]
    send(f"VOL|{int(sp * 1000) if sp >= 0 else -1}|{int(pc * 1000) if pc >= 0 else -1}".encode())


# ------------------------------------------------------------------ istemci (Switch)
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
client = {"addr": None, "seen": 0.0, "art_ack": 0, "lyr_ack": 0, "wal_ack": 0, "ico_have": set()}


def client_active():
    return client["addr"] is not None and time.time() - client["seen"] < 8


APP_ICONS = {}          # exe adi (kucuk harf) -> {"id", "rgba"}; id 0: logo cikarilamadi
APP_SHOWN_IDS = []      # son APPS'ta listelenen uygulamalarin logo kimlikleri (Switch'e oncelikli gonderilir)
_app_icon_busy = set()


def _load_app_icon(name, path):
    try:
        ic = make_icon(extract_icon(path)) if path else {"id": 0, "rgba": b""}
    except Exception as e:
        print(f"  ! uygulama logosu ({name}): {e}")
        ic = {"id": 0, "rgba": b""}
    APP_ICONS[name.lower()] = ic
    _app_icon_busy.discard(name.lower())


def send_apps():
    """Ses calan uygulamalari Switch'e gonderir: APPS|ad;ses;sessiz;logoKimligi|... (ses 0..1000, sessiz 0/1)."""
    global APP_SHOWN_IDS
    items = {}
    try:
        for name, sv in extras._sessions():
            if name in items or ";" in name or "|" in name:
                continue
            items[name] = (int(round(sv.GetMasterVolume() * 1000)), 1 if sv.GetMute() else 0)
        paths = extras.app_exes() if any(n.lower() not in APP_ICONS for n in items) else {}
    except Exception as e:
        print(f"  ! uygulama sesleri: {e}")
        return
    parts, ids = [], []
    for name in sorted(items, key=str.lower)[:8]:
        v, m = items[name]
        key = name.lower()
        if key not in APP_ICONS and key not in _app_icon_busy:   # logo arka planda bir kez cikarilir
            _app_icon_busy.add(key)
            threading.Thread(target=_load_app_icon, args=(name, paths.get(name, "")), daemon=True).start()
        iid = APP_ICONS.get(key, {}).get("id", 0)
        if iid:
            ids.append(iid)
        parts.append(f"{name};{v};{m};{iid}")
    APP_SHOWN_IDS = ids
    send(("APPS|" + "|".join(parts)).encode("utf-8"))


def set_app_from_switch(text):
    """APPVOL|ad.exe|0..1000 ve APPMUTE|ad.exe|0/1 (Switch'in uygulama ses karti)."""
    try:
        cmd, name, val = text.split("|", 2)
        if not re.fullmatch(r"[\w .()-]{1,60}", name):
            return
        if cmd == "APPVOL":
            extras.app_apply(name, vol=max(0, min(1000, int(val))) / 1000.0)
        elif cmd == "APPMUTE":
            extras.app_apply(name, mute=(val.strip() == "1"))
    except Exception as e:
        print(f"  ! uygulama sesi: {e}")


def handle_packet(data, ip, port):
    text = data.decode("utf-8", errors="ignore").strip()
    if text.startswith("HELLO"):
        new = client["addr"] != (ip, port)
        client["addr"] = (ip, port)
        client["seen"] = time.time()
        parts = text.split("|")
        try:
            client["art_ack"] = int(parts[1])
            client["ico_have"] = {int(x) for x in parts[2].split(",") if x.strip() and x.strip() != "0"}
            client["lyr_ack"] = int(parts[3])
        except (IndexError, ValueError):
            pass
        try:
            client["wal_ack"] = int(parts[4])   # Switch'in sahip oldugu duvar kagidi kimligi
        except (IndexError, ValueError):
            pass
        if new:
            print(f"Switch connected: {ip}")
            layout_dirty.set()
        return
    print(f"{ip} -> {text}")
    if text == "SPOTIFY_PLAY_PAUSE":
        run_spotify("toggle")
    elif text == "SPOTIFY_NEXT":
        run_spotify("next")
    elif text == "SPOTIFY_PREV":
        run_spotify("prev")
    elif text == "SPOTIFY_VOL_UP":
        threading.Thread(target=change_volume, args=(VOLUME_STEP,), daemon=True).start()
    elif text == "SPOTIFY_VOL_DOWN":
        threading.Thread(target=change_volume, args=(-VOLUME_STEP,), daemon=True).start()
    elif text.startswith("BTN_"):   # BTN_05 (kisa basma) | BTN_05_L (uzun basma)
        try:
            parts = text[4:].split("_")
            threading.Thread(target=run_macro, args=(int(parts[0]) - 1, len(parts) > 1 and parts[1] == "L"),
                             daemon=True).start()
        except ValueError:
            pass
    elif text.startswith("PAGE|"):
        try:
            page_step(1 if int(text[5:]) > 0 else -1)
        except ValueError:
            pass
    elif text.startswith(("SPVOL|", "PCVOL|")):
        try:
            set_volume("sp" if text.startswith("SPVOL") else "pc", float(text.split("|")[1]))
        except ValueError:
            pass
    elif text == "APPS?":
        threading.Thread(target=send_apps, daemon=True).start()
    elif text.startswith(("APPVOL|", "APPMUTE|")):
        threading.Thread(target=set_app_from_switch, args=(text,), daemon=True).start()
    elif text.startswith("SEEK|"):
        try:
            run_spotify("seek", min(max(float(text[5:]), 0.0), 1.0))
        except ValueError:
            pass


def udp_thread():
    sock.bind((UDP_HOST, UDP_PORT))
    while True:
        try:
            data, (ip, port) = sock.recvfrom(2048)
        except OSError:
            continue
        if ALLOWED_IP and ip != ALLOWED_IP:
            continue
        try:
            handle_packet(data, ip, port)
        except Exception as e:
            print(f"  ! Hata: {e}")


def send(data):
    if client_active():
        try:
            sock.sendto(data, client["addr"])
        except OSError:
            pass


def notify_push(app, title, body=""):
    """Switch'te kisa sureli bildirim seridi: NOTE|uygulama|baslik|metin"""
    cl = lambda t, n: re.sub(r"[|\r\n]", " ", t)[:n]
    send(f"NOTE|{cl(app, 24)}|{cl(title, 60)}|{cl(body, 90)}".encode("utf-8"))
    print(f"  bildirim: {app}")


# ------------------------------------------------------------------ su an calan (SMTC)
np = {"title": "", "artist": "", "playing": False, "pos": 0.0, "dur": 0.0,
      "art_id": 0, "art": b"", "key": None, "hash": None, "empty": 0, "album": "",
      "key_t": 0.0, "cand_hash": None, "cand_n": 0, "notart": 0, "settled": False,
      "s_title": "", "s_artist": "", "s_pos": 0.0, "s_dur": 0.0}   # s_*: Switch'e bildirilen (kapakla senkron)
ART_COUNTER = 0
WINDOW = 6.0        # sarki degisiminden sonra kapagi izleme suresi (sn)
SETTLE_MAX = 1.5    # yeni albumun kapagini beklerken yazilari en fazla bu kadar tut (sn)


def is_blank(rgb):
    """Tek renk (siyah/beyaz) ara goruntu mu? Spotify gecis aninda bos kapak verebiliyor."""
    from PIL import ImageStat
    im = Image.frombytes("RGB", (ART_SIZE, ART_SIZE), rgb)
    return max(ImageStat.Stat(im).stddev) < 6


ART_CACHE = {}      # (baslik, sanatci) -> 256x256 RGB (b"" = bulunamadi)


def _http_get(url):
    import urllib.request
    req = urllib.request.Request(url, headers={"User-Agent": "Deckly"})
    with urllib.request.urlopen(req, timeout=6) as r:
        return r.read()


def _clean_title(t):
    t = re.sub(r"\s*[\(\[].*?[\)\]]", "", t)   # (feat. x) / [Remastered]
    t = re.sub(r"\s+-\s+.*$", "", t)            # " - Remastered 2011"
    return t.strip() or t


def web_art(title, artist, album):
    """Kapak Spotify'dan degil, internetten alinir: once Deezer, bulunamazsa iTunes. Disariya yalnizca parca adi ve
    sanatci gider. Sonuc 256x256 RGB (bulunamazsa b"")."""
    from urllib.parse import quote
    a1 = re.split(r"\s*(?:,|;|&|\sfeat\.?\s|\sft\.?\s)\s*", artist or "")[0].strip()
    t1 = _clean_title(title)
    al = (album or "").strip().lower()

    def artist_ok(name):
        n, a = (name or "").lower(), a1.lower()
        return not a or a in n or n in a

    url = ""
    try:   # Deezer
        for q in (f'artist:"{a1}" track:"{t1}"', f"{a1} {t1}"):
            items = (json.loads(_http_get("https://api.deezer.com/search?limit=5&q=" + quote(q))).get("data") or [])
            items = [i for i in items if artist_ok((i.get("artist") or {}).get("name"))]
            pick = next((i for i in items if al and ((i.get("album") or {}).get("title") or "").lower() == al), None) \
                or (items[0] if items else None)
            if pick:
                a = pick.get("album") or {}
                url = a.get("cover_big") or a.get("cover_xl") or a.get("cover_medium") or ""
                if url:
                    break
    except Exception:
        pass
    if not url:
        try:   # iTunes (yedek)
            res = json.loads(_http_get("https://itunes.apple.com/search?media=music&entity=song&limit=5&term="
                                       + quote(f"{a1} {t1}"))).get("results") or []
            res = [r for r in res if artist_ok(r.get("artistName"))]
            if res:
                url = (res[0].get("artworkUrl100") or "").replace("100x100bb", "600x600bb")
        except Exception:
            pass
    if not url:
        return b""
    try:
        img = Image.open(io.BytesIO(_http_get(url))).convert("RGB")
        w, h = img.size
        s = min(w, h)
        img = img.crop(((w - s) // 2, (h - s) // 2, (w - s) // 2 + s, (h - s) // 2 + s))
        return img.resize((ART_SIZE, ART_SIZE), Image.LANCZOS).tobytes()
    except Exception:
        return b""


async def poll_media():
    global ART_COUNTER
    sess = pick_session(MGR)
    if sess is None:
        # sarki/albüm gecisinde Spotify oturumu bir an kaybolabilir: hemen sifirlama (kapak yanip sonmesin)
        np["gone"] = np.get("gone", 0) + 1
        if np["gone"] >= 6:
            np.update(title="", artist="", playing=False, pos=0.0, dur=0.0, art_id=0, art=b"", hash=None,
                      key=None, empty=0, s_title="", s_artist="", s_pos=0.0, s_dur=0.0)
        return None
    np["gone"] = 0
    props = await sess.try_get_media_properties_async()
    title, artist = props.title or "", props.artist or ""
    # sarki gecisinde Spotify bir an bos baslik verebilir: kisa sureli bosluklari yoksay
    if not title and np["title"] and np["empty"] < 6:
        np["empty"] += 1
        return sess
    np["empty"] = 0

    playing = sess.get_playback_info().playback_status == PBS.PLAYING
    tl = sess.get_timeline_properties()
    dur = (tl.end_time - tl.start_time).total_seconds() * 1000
    pos = (tl.position - tl.start_time).total_seconds() * 1000
    if playing:
        try:
            pos += (datetime.now(timezone.utc) - tl.last_updated_time).total_seconds() * 1000
        except Exception:
            pass
    pos = max(0.0, min(pos, dur)) if dur > 0 else 0.0

    now_t = time.time()
    album = props.album_title or ""
    key = (title, artist)
    if key != np["key"]:
        first = np["key"] is None or not np["s_title"]
        same_album = (not first) and album != "" and album == np["album"]
        # ayni albumde kapak degismez: yazilar hemen; yeni albumde kapak gelene kadar beklenir
        np.update(key=key, key_t=now_t, cand_hash=None, cand_n=0, notart=0, settled=first or same_album)
    np["album"] = album

    # Kapak: Spotify'dan degil, parca adi + sanatcidan internet servisinden (web_art) alinir; arka planda aranir.
    # Bulunamazsa 15 sn arayla 3 kez denenir. Yeni kapak gelince yazilarla birlikte duyurulur.
    ck = (title, artist)
    if title:
        if np.get("art_for") != ck:   # yeni parca
            np.update(art_for=ck, art_tries=0, art_try_t=0.0, art_fut=None)
        fut = np.get("art_fut")
        if fut is not None and fut.done():
            np["art_fut"] = None
            try:
                found = fut.result()
            except Exception:
                found = b""
            if found:
                ART_CACHE[ck] = found
                if len(ART_CACHE) > 40:
                    ART_CACHE.pop(next(iter(ART_CACHE)))
            else:
                np["art_tries"] += 1
                np["art_try_t"] = now_t
                if np["art_tries"] >= 3:
                    ART_CACHE[ck] = b""   # bulunamadi: vazgec
        if ck not in ART_CACHE and np["art_fut"] is None and now_t - np["art_try_t"] > 15.0:
            np["art_fut"] = asyncio.get_running_loop().run_in_executor(None, web_art, title, artist, album)
        art = ART_CACHE.get(ck, b"")
        if art:
            h = zlib.crc32(art)
            if h != np["hash"]:
                ART_COUNTER = ART_COUNTER % 0xFFFFFF + 1  # asla sifirlanmayan kimlik
                np.update(art=art, art_id=ART_COUNTER, hash=h)
            np.update(settled=True, art_owner=ck)
        elif ck in ART_CACHE:   # bulunamadi: eski sarkinin kapagi kalmasin
            if np["art_id"]:
                np.update(art=b"", art_id=0, hash=None)
            np.update(settled=True, art_owner=None)
        elif np.get("art_owner") != ck and np["art_id"] and now_t - np["key_t"] > 5.0:
            np.update(art=b"", art_id=0, hash=None, art_owner=None)   # yenisi gec geliyor: eskiyi tutma
    if not np["settled"] and now_t - np["key_t"] > SETTLE_MAX:
        np["settled"] = True
    if np["settled"]:
        np.update(s_title=title, s_artist=artist, s_pos=pos, s_dur=dur)
    np.update(title=title, artist=artist, playing=playing, pos=pos, dur=dur)
    return sess


def send_state():
    t = np["s_title"].replace("|", "/")
    a = np["s_artist"].replace("|", "/")
    msg = f"STATE|{int(np['playing'])}|{int(np['s_pos'])}|{int(np['s_dur'])}|{np['art_id']}|{t}|{a}"
    send(msg.encode("utf-8")[:1200])


# ------------------------------------------------------------------ duvar kagidi (panelden yuklenir)
# WAL_STATE = (kimlik, RGB24 veri). Kimlik 0: duvar kagidi yok. Tek atamayla degisir (is parcacigi guvenli).
WAL_STATE = (0, b"")


def set_wal_raw(img):
    global WAL_STATE
    raw = img.tobytes()
    wid = (zlib.crc32(raw) ^ int(time.time() * 1000)) & 0xFFFFFFFF or 1
    WAL_STATE = (wid, raw)


def wallpaper_load():
    if not os.path.exists(WAL_PATH):
        return
    try:
        with Image.open(WAL_PATH) as im:
            set_wal_raw(im.convert("RGB"))
    except Exception as e:
        print(f"  ! duvar kagidi okunamadi: {e}")


def wallpaper_set(data_url):
    if not data_url.startswith("data:image/"):
        raise ValueError("resim degil")
    raw = base64.b64decode(data_url.split(",", 1)[1])
    if len(raw) > WAL_MAX_BYTES:
        raise ValueError("resim cok buyuk")
    with Image.open(io.BytesIO(raw)) as im:
        img = ImageOps.fit(im.convert("RGB"), (WAL_W, WAL_H), Image.LANCZOS)  # ortadan kirpar, oran korunur
    img.save(WAL_PATH, "PNG")
    set_wal_raw(img)


def wallpaper_clear():
    global WAL_STATE
    try:
        os.remove(WAL_PATH)
    except FileNotFoundError:
        pass
    WAL_STATE = (0, b"")


def send_chunks(prefix, data, ident, still_valid=None):
    chunks = [data[i:i + CHUNK] for i in range(0, len(data), CHUNK)]
    for i, c in enumerate(chunks):
        if still_valid is not None and not still_valid():
            return  # kapak bu sirada degisti: eski kapagin paketlerini gonderme
        send(prefix + struct.pack("<IHH", ident, i, len(chunks)) + c)
        time.sleep(0.002)


# ------------------------------------------------------------------ sarki sozleri (LRCLIB, zaman damgali)
# Calan sarkinin adi/sanatcisi/suresi ile ucretsiz LRCLIB servisinde aranir. Sozler zaman damgalidir;
# Switch kendi saatiyle satirlari sarkiyla senkron kaydirir.
LRCLIB = "https://lrclib.net/api"
LYR_UA = "Deckly/1.0"
lyr = {"id": 0, "key": None, "status": 0, "data": b""}   # status: 0 araniyor, 1 hazir, 2 yok
LYR_COUNTER = 0
_STAMP = re.compile(r"\[(\d+):(\d+(?:\.\d+)?)\]")


def _http_json(url):
    req = urllib.request.Request(url, headers={"User-Agent": LYR_UA})
    with urllib.request.urlopen(req, timeout=8) as r:
        return json.loads(r.read().decode("utf-8"))


def parse_lrc(text):
    out = []
    for line in text.splitlines():
        stamps = _STAMP.findall(line)
        if not stamps:
            continue
        body = _STAMP.sub("", line).strip()
        for m, s in stamps:
            out.append((int((int(m) * 60 + float(s)) * 1000), body))
    out.sort(key=lambda x: x[0])
    return out


def clean_title(t):
    t = re.sub(r"\s*[\(\[][^\)\]]*(feat|ft\.|with|remaster|live|version|edit)[^\)\]]*[\)\]]", "", t, flags=re.I)
    t = re.sub(r"\s+-\s+.*(remaster|version|edit|live|mono|stereo).*$", "", t, flags=re.I)
    return t.strip() or t


def find_lyrics(title, artist, dur_s):
    q = urllib.parse.urlencode
    first = re.split(r"\s*(?:,|;|&|/| feat\.? | ft\.? )\s*", artist, flags=re.I)[0] or artist
    ct = clean_title(title)
    urls = [f"{LRCLIB}/get?{q({'track_name': title, 'artist_name': artist, 'duration': dur_s})}"]
    if first != artist or ct != title:
        urls.append(f"{LRCLIB}/get?{q({'track_name': ct, 'artist_name': first, 'duration': dur_s})}")
    for u in urls:
        try:
            d = _http_json(u)
            if d.get("syncedLyrics"):
                return parse_lrc(d["syncedLyrics"])
        except Exception:
            pass
    try:  # bulunamazsa arama: suresi en yakin (en fazla 4 sn fark) zaman damgali sonuc
        best = None
        for d in _http_json(f"{LRCLIB}/search?{q({'track_name': ct, 'artist_name': first})}"):
            if not d.get("syncedLyrics"):
                continue
            diff = abs((d.get("duration") or 0) - dur_s)
            if diff <= 4 and (best is None or diff < best[0]):
                best = (diff, d)
        if best:
            return parse_lrc(best[1]["syncedLyrics"])
    except Exception:
        pass
    return None


def lyr_worker(lid, title, artist, dur_s):
    lines = find_lyrics(title, artist, dur_s)
    if lyr["id"] != lid:
        return  # bu arada sarki degisti
    if not lines:
        lyr["status"] = 2
        print(f"  sozler: bulunamadi ({title})")
        return
    payload = "\n".join(f"{ms}|{t.replace('|', '/')}" for ms, t in lines).encode("utf-8")
    data = zlib.compress(payload, 9)
    if len(data) > 120 * CHUNK:
        lyr["status"] = 2
        return
    lyr["data"], lyr["status"] = data, 1
    print(f"  sozler: {len(lines)} satir ({title})")


def track_lyrics():
    """Switch'e bildirilen sarki degisince yeni sozleri arka planda aramaya baslar."""
    global LYR_COUNTER
    if not np["s_title"] or np["s_dur"] <= 0:
        return
    key = (np["s_title"], np["s_artist"], int(round(np["s_dur"] / 1000)))
    if key != lyr["key"]:
        LYR_COUNTER = LYR_COUNTER % 0xFFFFFF + 1
        lyr.update(id=LYR_COUNTER, key=key, status=0, data=b"")
        threading.Thread(target=lyr_worker, args=(LYR_COUNTER, key[0], key[1], key[2]), daemon=True).start()


async def media_loop():
    global LOOP, MGR
    LOOP = asyncio.get_running_loop()
    MGR = await SMTC.request_async() if HAVE_SMTC else None
    last_layout = last_art = last_lyr = last_wal = 0.0
    last_ico = {}
    last_sys = 0.0
    while True:
        if MGR is not None:
            try:
                await poll_media()
            except Exception as e:
                print(f"  ! medya okuma hatasi: {e}")
        if client_active():
            now = time.time()
            if layout_dirty.is_set() or now - last_layout > 3:
                layout_dirty.clear()
                send(build_layout())
                last_layout = now
            send_state()
            send_volumes()
            track_lyrics()
            send(f"LYR|{lyr['id']}|{lyr['status']}".encode())
            if lyr["status"] == 1 and client["lyr_ack"] != lyr["id"] and now - last_lyr > 1.5:
                last_lyr = now
                lid = lyr["id"]
                await LOOP.run_in_executor(None, send_chunks, b"LRC", lyr["data"], lid,
                                           lambda: lyr["id"] == lid)
            if np["art_id"] and np["art"] and client["art_ack"] != np["art_id"] and now - last_art > 1.2:
                last_art = now
                aid = np["art_id"]
                await LOOP.run_in_executor(None, send_chunks, b"ART", np["art"], aid,
                                           lambda: np["art_id"] == aid)
            wid, wdata = WAL_STATE
            if wid and client["wal_ack"] != wid and now - last_wal > 2.0:
                last_wal = now
                await LOOP.run_in_executor(None, send_chunks, b"WAL", wdata, wid,
                                           lambda: WAL_STATE[0] == wid)
            elif not wid and client["wal_ack"]:
                send(b"WALOFF")   # duvar kagidi kaldirildi: Switch da kaldirsin
            if now - last_sys > 1.0:
                last_sys = now
                send(stats.line().encode())
            # Simgeler: once gosterilen sayfa, sonra diger sayfalar (Switch kimlige gore saklar)
            sent = 0
            with macros_lock:
                cur_ids = [ic["id"] for ic in icon_rt if ic["id"]]
                allic = all_icons
            app_ic = {v["id"]: v["rgba"] for v in list(APP_ICONS.values()) if v["id"] and v["id"] in APP_SHOWN_IDS}
            if app_ic:   # uygulama sesleri sayfasindaki logolar da gonderilir (oncelikli)
                allic = {**allic, **app_ic}
                cur_ids = cur_ids + [i for i in app_ic if i not in cur_ids]
            order = cur_ids + [i for i in allic if i not in cur_ids]
            for iid in order:
                if sent >= 2:
                    break
                # Switch en fazla 64 simge saklar: gosterilen sayfa her zaman, diger sayfalar yer varsa onceden gonderilir
                if iid not in cur_ids and len(client["ico_have"]) >= 56:
                    continue
                if iid in client["ico_have"] or now - last_ico.get(iid, 0) < 2 or iid not in allic:
                    continue
                last_ico[iid] = now
                sent += 1
                await LOOP.run_in_executor(None, send_chunks, b"ICO" + bytes([0]), allic[iid], iid)
        await asyncio.sleep(0.15 if time.time() - np["key_t"] < WINDOW else 0.5)  # gecis aninda sik oku


# ------------------------------------------------------------------ web ayar paneli
PANEL_PATH = os.path.join(HERE, "panel.html")


class Web(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def _ok(self, body=b"", ctype="application/json"):
        self.send_response(200)
        self.send_header("Content-Type", ctype + "; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _trusted(self):
        origin = self.headers.get("Origin")
        if origin and origin not in (f"http://localhost:{WEB_PORT}", f"http://127.0.0.1:{WEB_PORT}"):
            return False
        return self.headers.get("X-SD") == "1"

    def _json_body(self):
        n = int(self.headers.get("Content-Length", 0))
        return json.loads(self.rfile.read(n))

    def do_GET(self):
        if self.path == "/":
            with open(PANEL_PATH, "rb") as f:
                self._ok(f.read(), "text/html")
        elif self.path == "/api/macros":
            self._ok(json.dumps({"macros": store["main"], "pages": store["pages"], "mono": settings["mono"],
                                 "settings": {"obs": settings["obs"], "notify": settings["notify"], "lang": settings["lang"],
                                              "theme": settings["theme"]},
                                 "defaults": {k: default_icon({"type": k, "value": ""}) for k in ("seq",)}
                                 }).encode("utf-8"))
        elif self.path == "/api/obs":
            self._ok(json.dumps(obs.info()).encode("utf-8"))
        elif self.path == "/api/notify/sources":
            self._ok(json.dumps(notifier.sources()).encode("utf-8"))
        elif self.path == "/api/audioapps":
            self._ok(json.dumps(extras.audio_apps()).encode("utf-8"))
        elif self.path == "/api/stats":
            self._ok(json.dumps(stats.v).encode("utf-8"))
        elif self.path == "/api/apps":
            self._ok(json.dumps(list_apps()).encode("utf-8"))
        elif self.path == "/api/wallpaper":
            self._ok(json.dumps({"has": bool(WAL_STATE[0])}).encode("utf-8"))
        elif self.path.startswith("/wallpaper.png"):
            if os.path.exists(WAL_PATH):
                with open(WAL_PATH, "rb") as f:
                    self._ok(f.read(), "image/png")
            else:
                self.send_error(404)
        elif self.path == "/api/presets":
            self._ok(json.dumps({"presets": presets_json(), "actions": ACTIONS, "actions_en": ACTIONS_EN, "actions_de": ACTIONS_DE, "actions_pt": ACTIONS_PT, "actions_br": ACTIONS_BR,
                                 "actions_fr": ACTIONS_FR, "actions_ja": ACTIONS_JA, "actions_ar": ACTIONS_AR}).encode("utf-8"))
        else:
            self.send_error(404)

    def do_POST(self):
        if not self._trusted():
            self.send_error(403)
            return
        try:
            if self.path == "/api/macros":
                body = self._json_body()
                save_macros(body["macros"], body.get("pages", []), body.get("mono"), body.get("settings"))
                self._ok(b"{}")
            elif self.path == "/api/run":      # panelden: bir tusu hemen dene (kisa/uzun)
                m = clean_macro(self._json_body().get("macro", {}))
                def go(m=m):
                    ok = run_step(m["type"], m["value"]) if m["type"] != "widget" else True
                    print(f"  panel denemesi: {m['type']} -> {'tamam' if ok else 'basarisiz'}")
                threading.Thread(target=go, daemon=True).start()
                self._ok(b"{}")
            elif self.path == "/api/notify/test":
                notify_push("Deckly", "Deneme bildirimi", "Bildirimler calisiyor")
                self._ok(b"{}")
            elif self.path == "/api/wallpaper":
                wallpaper_set(self._json_body().get("data", ""))
                self._ok(b"{}")
            elif self.path == "/api/wallpaper/clear":
                wallpaper_clear()
                self._ok(b"{}")
            elif self.path == "/api/icon":
                self._ok(json.dumps({"icon": extract_icon(self._json_body().get("path", ""))}).encode())
            elif self.path.startswith("/api/test/"):
                idx = int(self.path.rsplit("/", 1)[1])
                threading.Thread(target=run_macro, args=(idx,), daemon=True).start()
                self._ok(b"{}")
            else:
                self.send_error(404)
        except Exception as e:
            print(f"  ! web hatasi: {e}")
            self.send_error(400)


def main():
    load_macros()
    wallpaper_load()
    threading.Thread(target=upgrade_icons, daemon=True).start()
    threading.Thread(target=udp_thread, daemon=True).start()
    threading.Thread(target=volume_worker, daemon=True).start()
    threading.Thread(target=state_icon_worker, daemon=True).start()
    obs.start()
    stats.start()
    notifier.start()
    web = ThreadingHTTPServer(("127.0.0.1", WEB_PORT), Web)
    threading.Thread(target=web.serve_forever, daemon=True).start()
    ips = socket.gethostbyname_ex(socket.gethostname())[2]
    print(f"Listening on UDP :{UDP_PORT}  |  this PC: {', '.join(ips)}")
    print(f"Settings panel: http://localhost:{WEB_PORT}")
    print("Start the app on the Switch - it finds this PC automatically (or set ip= in sd:/switch/Deckly/config.txt).")
    asyncio.run(media_loop())


if __name__ == "__main__":
    main()
