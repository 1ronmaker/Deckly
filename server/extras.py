"""
Deckly - ek ozellikler (server.py kullanir):
  * Obs        : OBS WebSocket v5 istemcisi (ek paket gerekmez, standart kutuphane)
  * Stats      : CPU / RAM / GPU / ag / pil degerleri (psutil + nvidia-smi)
  * Notifier   : Windows bildirim veritabanini izler, secili uygulamalarin bildirimlerini iletir
  * uygulama bazli ses (pycaw): appvol / appmute_state / audio_apps
"""
import base64
import glob
import hashlib
import json
import os
import re
import shutil
import socket
import sqlite3
import struct
import subprocess
import tempfile
import threading
import time
import xml.etree.ElementTree as ET

NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0)


# ------------------------------------------------------------------ OBS (WebSocket v5)
class _WS:
    """Cok kucuk WebSocket istemcisi (yalnizca metin cerceveleri)."""

    def __init__(self, host, port, timeout=3.0):
        self.s = socket.create_connection((host, port), timeout=timeout)
        self.s.settimeout(timeout)
        key = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall((f"GET / HTTP/1.1\r\nHost: {host}:{port}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                        f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n"
                        f"Sec-WebSocket-Protocol: obswebsocket.json\r\n\r\n").encode())
        buf = b""
        while b"\r\n\r\n" not in buf:
            chunk = self.s.recv(4096)
            if not chunk:
                raise ConnectionError("baglanti kapandi")
            buf += chunk
        head, _, self.buf = buf.partition(b"\r\n\r\n")
        if b" 101 " not in head.split(b"\r\n")[0]:
            raise ConnectionError("WebSocket el sikismasi reddedildi")

    def _need(self, n):
        while len(self.buf) < n:
            chunk = self.s.recv(65536)
            if not chunk:
                raise ConnectionError("baglanti kapandi")
            self.buf += chunk

    def send(self, text):
        data = text.encode("utf-8")
        n = len(data)
        hdr = bytearray([0x81])
        if n < 126:
            hdr.append(0x80 | n)
        elif n < 65536:
            hdr.append(0x80 | 126)
            hdr += struct.pack(">H", n)
        else:
            hdr.append(0x80 | 127)
            hdr += struct.pack(">Q", n)
        mask = os.urandom(4)
        hdr += mask
        self.s.sendall(bytes(hdr) + bytes(b ^ mask[i % 4] for i, b in enumerate(data)))

    def recv(self):
        """Bir metin mesaji dondurur (ping/pong islenir)."""
        msg = b""
        while True:
            self._need(2)
            b1, b2 = self.buf[0], self.buf[1]
            op, ln, off = b1 & 0x0F, b2 & 0x7F, 2
            if ln == 126:
                self._need(4)
                ln, off = struct.unpack(">H", self.buf[2:4])[0], 4
            elif ln == 127:
                self._need(10)
                ln, off = struct.unpack(">Q", self.buf[2:10])[0], 10
            self._need(off + ln)
            payload = self.buf[off:off + ln]
            self.buf = self.buf[off + ln:]
            if op == 0x8:
                raise ConnectionError("OBS baglantiyi kapatti")
            if op == 0x9:  # ping -> pong
                mask = os.urandom(4)
                self.s.sendall(bytes([0x8A, 0x80 | len(payload)]) + mask +
                               bytes(b ^ mask[i % 4] for i, b in enumerate(payload)))
                continue
            if op in (0x1, 0x0):
                msg += payload
                if b1 & 0x80:
                    return msg.decode("utf-8", "replace")

    def close(self):
        try:
            self.s.close()
        except OSError:
            pass


class Obs:
    def __init__(self, get_cfg):
        self.get_cfg = get_cfg            # -> {"host","port","password"}
        self.lock = threading.RLock()
        self.ws = None
        self.error = "OBS'e baglanilmadi"
        self.state = {"recording": False, "streaming": False, "scene": "", "muted": {}}
        self.watch = set()                # durumu izlenecek girisler (mute tuslari)
        self._last_try = 0.0

    @property
    def connected(self):
        return self.ws is not None

    def start(self):
        threading.Thread(target=self._loop, daemon=True).start()

    # -- baglanti
    def _connect(self):
        cfg = self.get_cfg()
        ws = None
        try:
            ws = _WS(cfg.get("host") or "127.0.0.1", int(cfg.get("port") or 4455))
            hello = json.loads(ws.recv())
            ident = {"rpcVersion": 1, "eventSubscriptions": 0}
            auth = (hello.get("d") or {}).get("authentication")
            if auth:
                secret = base64.b64encode(hashlib.sha256((cfg.get("password", "") + auth["salt"]).encode()).digest()).decode()
                ident["authentication"] = base64.b64encode(hashlib.sha256((secret + auth["challenge"]).encode()).digest()).decode()
            ws.send(json.dumps({"op": 1, "d": ident}))
            reply = json.loads(ws.recv())
            if reply.get("op") != 2:
                raise ConnectionError("kimlik dogrulanamadi (sifre?)")
            self.ws, self.error = ws, ""
            print("  OBS baglandi")
            return True
        except Exception as e:
            if ws:
                ws.close()
            self.ws = None
            if isinstance(e, (ConnectionRefusedError, TimeoutError, socket.timeout)) or \
                    (isinstance(e, OSError) and not isinstance(e, ConnectionError)):
                self.error = "OBS kapali ya da WebSocket sunucusu acik degil (OBS > Araclar > WebSocket Sunucu Ayarlari)"
            else:
                self.error = str(e)
            return False

    def _drop(self, why=""):
        if self.ws:
            self.ws.close()
        self.ws = None
        self.state.update(recording=False, streaming=False)
        if why:
            self.error = why

    def request(self, rtype, data=None):
        """(basarili mi, responseData)"""
        with self.lock:
            if self.ws is None and not self._connect():
                return False, {}
            try:
                rid = f"{time.time():.6f}"
                self.ws.send(json.dumps({"op": 6, "d": {"requestType": rtype, "requestId": rid, "requestData": data or {}}}))
                end = time.time() + 3
                while time.time() < end:
                    m = json.loads(self.ws.recv())
                    if m.get("op") == 7 and m["d"].get("requestId") == rid:
                        ok = bool(m["d"]["requestStatus"]["result"])
                        return ok, m["d"].get("responseData") or {}
                return False, {}
            except Exception as e:
                self._drop(f"baglanti koptu: {e}")
                return False, {}

    # -- arka plan: baglan + durumu oku
    def _loop(self):
        while True:
            time.sleep(1.0)
            with self.lock:
                if self.ws is None:
                    if time.time() - self._last_try < 4:
                        continue
                    self._last_try = time.time()
                    if not self._connect():
                        continue
            try:
                ok, d = self.request("GetRecordStatus")
                if ok:
                    self.state["recording"] = bool(d.get("outputActive"))
                ok, d = self.request("GetStreamStatus")
                if ok:
                    self.state["streaming"] = bool(d.get("outputActive"))
                ok, d = self.request("GetCurrentProgramScene")
                if ok:
                    self.state["scene"] = d.get("currentProgramSceneName") or d.get("sceneName") or ""
                for name in list(self.watch):
                    ok, d = self.request("GetInputMute", {"inputName": name})
                    if ok:
                        self.state["muted"][name] = bool(d.get("inputMuted"))
            except Exception:
                pass

    # -- tuslardan gelen eylemler: "record" "stream" "pause" "replay" "scene:AD" "mute:GIRIS"
    def do(self, spec):
        spec = spec.strip()
        kind, _, arg = spec.partition(":")
        calls = {"record": ("ToggleRecord", None), "stream": ("ToggleStream", None),
                 "pause": ("ToggleRecordPause", None), "replay": ("SaveReplayBuffer", None)}
        if kind in calls:
            ok, _ = self.request(*calls[kind])
        elif kind == "scene" and arg:
            ok, _ = self.request("SetCurrentProgramScene", {"sceneName": arg})
        elif kind == "mute" and arg:
            ok, _ = self.request("ToggleInputMute", {"inputName": arg})
        else:
            return False
        return ok

    def info(self):
        """Panel icin: sahne ve giris listesi."""
        if self.ws is None:
            self._last_try = 0
            self.request("GetVersion")
        res = {"connected": self.connected, "error": self.error, "scenes": [], "inputs": []}
        if self.connected:
            ok, d = self.request("GetSceneList")
            if ok:
                res["scenes"] = [s["sceneName"] for s in reversed(d.get("scenes", []))]
            ok, d = self.request("GetInputList")
            if ok:
                res["inputs"] = [i["inputName"] for i in d.get("inputs", [])]
        return res


# ------------------------------------------------------------------ sistem istatistikleri
class Stats:
    def __init__(self):
        import psutil
        self.ps = psutil
        self.v = {"cpu": 0, "ram": 0, "gpu": 0, "gtemp": 0, "down": 0, "up": 0, "batt": -1, "plug": 0}
        self._smi = shutil.which("nvidia-smi")

    def start(self):
        threading.Thread(target=self._loop, daemon=True).start()

    def _gpu(self):
        if not self._smi:
            return
        try:
            out = subprocess.run([self._smi, "--query-gpu=utilization.gpu,temperature.gpu", "--format=csv,noheader,nounits"],
                                 capture_output=True, text=True, timeout=4, creationflags=NO_WINDOW).stdout.strip()
            a, b = [x.strip() for x in out.splitlines()[0].split(",")[:2]]
            self.v["gpu"], self.v["gtemp"] = int(float(a)), int(float(b))
        except Exception:
            pass

    def _loop(self):
        ps = self.ps
        ps.cpu_percent(None)
        last = ps.net_io_counters()
        t_last = time.time()
        n = 0
        while True:
            time.sleep(1.0)
            try:
                now = time.time()
                io = ps.net_io_counters()
                dt = max(now - t_last, 0.1)
                self.v["down"] = int((io.bytes_recv - last.bytes_recv) / dt / 1024)  # KB/sn
                self.v["up"] = int((io.bytes_sent - last.bytes_sent) / dt / 1024)
                last, t_last = io, now
                self.v["cpu"] = int(ps.cpu_percent(None))
                self.v["ram"] = int(ps.virtual_memory().percent)
                b = ps.sensors_battery()
                self.v["batt"], self.v["plug"] = (int(b.percent), int(bool(b.power_plugged))) if b else (-1, 0)
                if n % 2 == 0:
                    self._gpu()
                n += 1
            except Exception:
                pass

    def line(self):
        v = self.v
        return f"SYS|{v['cpu']}|{v['ram']}|{v['gpu']}|{v['gtemp']}|{v['down']}|{v['up']}|{v['batt']}|{v['plug']}"


# ------------------------------------------------------------------ bildirimler
class Notifier:
    """Windows'un bildirim veritabanini (wpndatabase.db) okur: yeni 'toast' bildirimlerini yakalar."""

    DIR = os.path.expandvars(r"%LOCALAPPDATA%\Microsoft\Windows\Notifications")

    def __init__(self, get_cfg, push):
        self.get_cfg, self.push = get_cfg, push
        self.last = None

    def start(self):
        threading.Thread(target=self._loop, daemon=True).start()

    @staticmethod
    def friendly(pid):
        p = pid.split("!")[-1] if "!" in pid else pid
        p = p.rsplit(".", 1)[-1] if "." in p and "!" not in pid else p
        return p[:1].upper() + p[1:] if p else pid

    def _rows(self, where="", args=()):
        tmp = tempfile.mkdtemp()
        try:
            for f in glob.glob(os.path.join(self.DIR, "wpndatabase.db*")):
                try:
                    shutil.copy2(f, tmp)
                except OSError:
                    pass
            db = sqlite3.connect(os.path.join(tmp, "wpndatabase.db"))
            try:
                return db.execute("select h.PrimaryId, n.Payload, n.ArrivalTime from Notification n "
                                  "join NotificationHandler h on n.HandlerId=h.RecordId where n.Type='toast' "
                                  + where + " order by n.ArrivalTime asc", args).fetchall()
            finally:
                db.close()
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    @staticmethod
    def texts(payload):
        if isinstance(payload, bytes):
            try:
                payload = payload.decode("utf-8")
            except UnicodeDecodeError:
                payload = payload.decode("utf-16", "replace")
        try:
            root = ET.fromstring(payload.strip("\x00"))
        except ET.ParseError:
            return []
        return [(t.text or "").strip() for t in root.iter("text") if (t.text or "").strip()]

    def sources(self):
        """Panel icin: son bildirimlerin geldigi uygulamalar."""
        try:
            seen = {}
            for pid, _, _ in self._rows():
                seen[pid] = self.friendly(pid)
            return [{"id": k, "name": v} for k, v in seen.items()]
        except Exception:
            return []

    def _loop(self):
        while True:
            time.sleep(2.0)
            cfg = self.get_cfg()
            if not cfg.get("enabled"):
                self.last = None
                continue
            try:
                if self.last is None:
                    rows = self._rows()
                    self.last = max([r[2] for r in rows], default=0)
                    continue
                for pid, payload, arrival in self._rows("and n.ArrivalTime > ?", (self.last,)):
                    self.last = max(self.last, arrival)
                    apps = [a.strip().lower() for a in cfg.get("apps", []) if a.strip()]
                    if apps and not any(a in pid.lower() for a in apps):
                        continue
                    tx = self.texts(payload)
                    if tx:
                        self.push(self.friendly(pid), tx[0], " ".join(tx[1:]))
            except Exception:
                pass


# ------------------------------------------------------------------ uygulama bazli ses
def _sessions(proc=None):
    import comtypes
    from pycaw.pycaw import AudioUtilities
    comtypes.CoInitialize()
    out = []
    for s in AudioUtilities.GetAllSessions():
        try:
            if s.Process:
                name = s.Process.name()
                if proc is None or name.lower() == proc.lower():
                    out.append((name, s.SimpleAudioVolume))
        except Exception:
            pass
    return out


def app_exes():
    """{exe adi: tam yol}: ses oturumu olan uygulamalar (logolarini cikarmak icin)."""
    import comtypes
    from pycaw.pycaw import AudioUtilities
    comtypes.CoInitialize()
    out = {}
    for s in AudioUtilities.GetAllSessions():
        try:
            if s.Process:
                out.setdefault(s.Process.name(), s.Process.exe())
        except Exception:
            pass
    return out


def audio_apps():
    """Sesi olan (calan/oturumu acik) uygulamalar."""
    try:
        return sorted({n for n, _ in _sessions()}, key=str.lower)
    except Exception:
        return []


def appvol(spec):
    """spec: 'discord.exe|mute' | 'up' | 'down'. Eslesen tum oturumlara uygulanir."""
    proc, _, mode = spec.partition("|")
    ss = _sessions(proc.strip())
    for _, sv in ss:
        if mode == "mute":
            sv.SetMute(0 if sv.GetMute() else 1, None)
        elif mode in ("up", "down"):
            v = sv.GetMasterVolume() + (0.1 if mode == "up" else -0.1)
            sv.SetMasterVolume(min(1.0, max(0.0, v)), None)
        else:
            return False
    return bool(ss)


def app_apply(proc, vol=None, mute=None):
    """Switch'ten gelen uygulama sesi: proc = exe adi; vol 0..1 (None: degismez); mute True/False/None."""
    for _, sv in _sessions(proc):
        if mute is not None:
            sv.SetMute(1 if mute else 0, None)
        if vol is not None:
            sv.SetMasterVolume(min(1.0, max(0.0, vol)), None)


def appmute_state(proc):
    ss = _sessions(proc)
    return bool(ss[0][1].GetMute()) if ss else None
