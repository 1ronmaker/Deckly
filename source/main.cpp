// Deckly - libnx + SDL2 + SDL2_ttf
// Sol: uygulama/makro logolari (en fazla 3x3, notr renk). Sag: "su an calan" karti
// (albüm kapagi, sarki adi, ilerleme, onceki/oynat/sonraki, ses -/+).
// Renk temasi calan sarkinin kapagindan turetilir. Aga UDP ile baglanir.

#include <switch.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <vector>

static const int W = 1280, H = 720;
static const char *CONFIG_DIR = "sdmc:/switch/Deckly";
static const char *CONFIG_PATH = "sdmc:/switch/Deckly/config.txt";
static const int MAX_MACROS = 9;

// Hata ayiklama kaydi: uygulama nxlink ile (-s) baslatilirsa bilgisayara akar, yoksa kayboler.
#define LOG(fmt, ...) fprintf(stderr, "[%7llu] " fmt "\n", (unsigned long long)SDL_GetTicks64(), ##__VA_ARGS__)

// ------------------------------------------------------------------ durum
struct Macro {
    SDL_Rect rect{};
    u32 iconId = 0;  // PC'nin bildirdigi simge kimligi (0 = simge yok)
    bool off = false;  // kapali/sessiz durumu (mikrofon, ses): simge karartilir, kirmizi cizgi cizilir
    bool act = false;  // kayit/yayin suruyor: kosede nabiz atan kirmizi nokta
    bool on = false;   // secili sahne: kosede yesil nokta
    bool lng = false;  // uzun basma eylemi var
    bool fold = false;  // klasor: simge (icindekilerin onizlemesi) tusu doldurur
    int widget = 0;    // 0 normal tus; 1 cpu, 2 ram, 3 gpu, 4 ag, 5 pil (sistem gostergesi)
    std::string label;  // simgenin altinda kucuk yazi (bos olabilir)
};
static std::vector<Macro> g_macros;  // 1..9 adet, PC'deki panelden gelir
// arayuz dili (PC panelinden secilir): 0 Turkce, 1 Ingilizce, 2 Almanca, 3 Portekizce, 4 Brezilya Portekizcesi,
// 5 Fransizca, 6 Japonca, 7 Arapca (Switch'in yazi tiplerinde Arapca harfi yok: Ingilizce gosterilir)
static int g_theme = 0;  // 0 varsayilan, 1 neon sahil, 2 aurora, 3 yilbasi (LAYOUT'taki TH;n)
static int g_lang = 1;
// Fransizca (5) ve Japonca (6) metinleri. Anahtar: Ingilizce metin. Karsiligi olmayan metin Ingilizce kalir.
struct LangTr {
    const char *en, *fr, *ja;
};
static const LangTr LANG_TR[] = {
    {"    +  =  exit", "    +  =  quitter", "    +  =  終了"},
    {"App volumes", "Volumes des applis", "アプリの音量"},
    {"Automatic", "Automatique", "自動"},
    {"Back to automatic search", "Retour à la recherche automatique", "自動検索に戻りました"},
    {"BATT", "BATT", "電池"},
    {"charging", "en charge", "充電中"},
    {"Close", "Fermer", "閉じる"},
    {"Connecting to PC...", "Connexion au PC...", "PCに接続中..."},
    {"Drag to set the volume  -  tap the logo to mute", "Glissez pour régler le volume  -  touchez le logo pour couper", "ドラッグで音量調整  -  ロゴをタップでミュート"},
    {"exit", "quitter", "終了"},
    {"Exit", "Quitter", "終了"},
    {"Invalid IP address (e.g. 192.168.1.50)", "Adresse IP invalide (ex. 192.168.1.50)", "IPアドレスが無効です（例: 192.168.1.50）"},
    {"Invalid port (1-65535)", "Port invalide (1-65535)", "ポートが無効です（1-65535）"},
    {"Is the server running? Same network? Or enter the PC address below.",
     "Serveur lancé ? Même réseau ? Sinon, saisissez l'adresse du PC ci-dessous.", "サーバーは起動中？同じネットワーク？下にPCアドレスを入力"},
    {"Loading from PC...", "Chargement depuis le PC...", "PCから読み込み中..."},
    {"Loading lyrics...", "Chargement des paroles...", "歌詞を読み込み中..."},
    {"NET", "RÉS", "通信"},
    {"Network error  ", "Erreur réseau  ", "ネットワークエラー  "},
    {"No app is playing sound", "Aucune appli ne joue du son", "音を再生中のアプリはありません"},
    {"No synced lyrics for this song", "Pas de paroles synchronisées pour ce titre", "この曲には同期歌詞がありません"},
    {"PC connected  ", "PC connecté  ", "PC接続済み  "},
    {"PC IP address", "Adresse IP du PC", "PCのIPアドレス"},
    {"PC not connected", "PC non connecté", "PC未接続"},
    {"PC unreachable  ", "PC injoignable  ", "PCに接続できません  "},
    {"Port", "Port", "ポート"},
    {"Saved: ", "Enregistré : ", "保存: "},
    {"Saved: port ", "Enregistré : port ", "保存: ポート "},
    {"Search automatically", "Rechercher automatiquement", "自動で検索"},
    {"Searching lyrics...", "Recherche des paroles...", "歌詞を検索中..."},
    {"Searching the network...", "Recherche sur le réseau...", "ネットワークを検索中..."},
    {"Spotify is not playing", "Spotify ne joue rien", "Spotifyは再生していません"},
    {"Start a song", "Lancez un morceau", "曲を再生してください"},
    {"up ", "envoi ", "送信 "},
};
static const char *L(const char *tr, const char *en, const char *de, const char *pt, const char *br) {
    if (g_lang == 5 || g_lang == 6) {
        for (const LangTr &t : LANG_TR)
            if (strcmp(t.en, en) == 0) return g_lang == 5 ? t.fr : t.ja;
        return en;
    }
    return g_lang == 1 ? en : g_lang == 2 ? de : g_lang == 3 ? pt : g_lang == 4 ? br : g_lang == 7 ? en : tr;
}
static int g_pageIdx = 0, g_pageCnt = 1;  // sayfalar: PC'de tanimli, Switch'te kaydirinca degisir
static int g_pageDir = 1;
static Uint64 g_pageAt = 0;  // son sayfa degisim ani (kayma animasyonu)

static const int ICON = 256, ICON_BYTES = ICON * ICON * 4;  // PC ile ayni olmali (server.py: ICON_SIZE)
static const int ART = 256, CHUNK = 1400;  // PC ile ayni olmali (server.py: ART_SIZE, CHUNK)
// Simgeler kimlige gore saklanir (tum sayfalarin simgeleri onceden gelir; sayfa degisince bos kalmaz)
struct Ico {
    SDL_Texture *tex = nullptr;
    Uint64 used = 0;
};
static std::map<u32, Ico> g_ico;
struct IcoIn {
    std::vector<u8> buf;
    std::vector<char> got;
    int gotCount = 0;
    Uint64 t = 0;
};
static std::map<u32, IcoIn> g_icoIn;

// PC durumu (SYS paketi) ve bildirim seridi (NOTE paketi)
static struct {
    int cpu = 0, ram = 0, gpu = 0, gtemp = 0, down = 0, up = 0, batt = -1, plug = 0;
    bool ok = false;
} g_sys;
static struct {
    std::string app, title, body;
    Uint64 at = 0;
} g_note;
static Uint64 g_flashAt[10] = {0};  // makro sonucu (RES): basari/hata parlamasi
static bool g_flashOk[10] = {false};

static struct {
    bool playing = false;
    std::string title, artist;
    double posMs = 0, durMs = 0;
    Uint64 stamp = 0;
    u32 artId = 0;
} g_np;

static Uint64 g_lastRecv = 0;
static std::string g_ip;  // bos = otomatik bul (ag yayini ile); dolu = sabit PC adresi (config.txt: ip=...)
static int g_port = 5005;

static SDL_Texture *g_artTex = nullptr, *g_artPrev = nullptr;
// Duvar kagidi (panelden): 480x270 RGB24, WAL paketleriyle gelir; tamamlaninca gosterilir
static const int WAL_W = 480, WAL_H = 270;
static u32 g_walDone = 0, g_walIncoming = 0;  // gosterilen / gelmekte olan kimlik (0: yok)
static std::vector<u8> g_walBuf(WAL_W * WAL_H * 3);
static std::vector<char> g_walGot;
static int g_walGotCount = 0;
static SDL_Texture *g_walTex = nullptr;
static Uint64 g_artChangeAt = 0, g_lockUntil = 0;
static float g_spVol = -1.f, g_pcVol = -1.f;   // PC'den gelen Spotify / bilgisayar ses seviyesi (0..1, <0 bilinmiyor)
static Uint64 g_spLock = 0, g_pcLock = 0;      // surukleme sirasinda PC'den gelen eski deger yok sayilir
// PC'de ses calan uygulamalar (uygulama ses karti): APPS paketiyle gelir
struct AppVol {
    std::string name;     // exe adi (ornek: discord.exe)
    float vol = 0.f;      // 0..1
    bool mute = false;
    u32 iconId = 0;       // uygulamanin logosu (PC'den ICO olarak gelir; 0: yok)
    Uint64 lockUntil = 0; // kullanici kaydirirken PC'den gelen eski deger yok sayilir
};
static std::vector<AppVol> g_apps;
static Uint64 g_appsAt = 0;  // son APPS paketinin zamani (0: henuz gelmedi)
static AppVol *findApp(const std::string &name) {
    for (auto &a : g_apps)
        if (a.name == name) return &a;
    return nullptr;
}
static bool g_helloNow = false;     // kapak/simge tamamlaninca PC'ye hemen haber ver
static Uint64 g_navAt = 0;          // son onceki/sonraki dokunmasi
static int g_navDir = -1, g_artDir = -1;  // kaydirma yonu: -1 sola (sonraki), +1 saga (onceki)
static u32 g_artDone = 0, g_artIncoming = 0;
static std::vector<u8> g_artBuf(ART * ART * 3);
static std::vector<char> g_artGot;
static int g_artGotCount = 0;
// Sarki sozleri (zaman damgali): PC sikistirilmis gonderir, burada satirlara ayrilip yerlestirilir
struct LyrLine {
    double ms = 0;
    std::vector<std::string> rows;  // genisliğe gore bolunmus satirlar
    int h = 0, off = 0;             // yukseklik ve baslangic konumu (piksel)
};
static std::vector<LyrLine> g_lyr;
static u32 g_lyrId = 0, g_lyrDone = 0, g_lyrIncoming = 0;
static int g_lyrStatus = 0;  // 0 araniyor, 1 hazir, 2 yok
static std::vector<u8> g_lyrBuf(130 * 1400);
static std::vector<char> g_lyrGot;
static int g_lyrGotCount = 0;
static size_t g_lyrCompLen = 0;
static void finishLyrics(size_t compLen);  // main.cpp'nin ilerisinde (yazi olcumu icin)
static const SDL_Color DEFAULT_AVG = {74, 64, 128, 255};
static SDL_Color g_avg = DEFAULT_AVG;  // kapagin ortalama rengi (tema)

// ------------------------------------------------------------------ config
// config.txt'te saklanan degerler (g_ip/g_port otomatik bulunan adresle degisebilir, bunlar degismez)
static std::string g_cfgIp;
static int g_cfgPort = 5005;

static void saveConfig() {
    FILE *f = fopen(CONFIG_PATH, "w");
    if (!f) return;
    fprintf(f, "# ip=auto : find the PC on the local network automatically.\n"
               "# Or set a fixed address, e.g. ip=192.168.1.50\n"
               "ip=%s\nport=%d\n", g_cfgIp.empty() ? "auto" : g_cfgIp.c_str(), g_cfgPort);
    fclose(f);
}

// Sistem klavyesi (sayi tusu takimi): iptal edilirse ya da bos birakilirsa false
static bool askText(const char *header, const char *initial, const char *guide, int maxLen, bool dotKey,
                    char *out, size_t outSize) {
    SwkbdConfig kbd;
    if (R_FAILED(swkbdCreate(&kbd, 0))) return false;
    swkbdConfigMakePresetDefault(&kbd);
    swkbdConfigSetType(&kbd, SwkbdType_NumPad);
    if (dotKey) swkbdConfigSetLeftOptionalSymbolKey(&kbd, ".");
    swkbdConfigSetHeaderText(&kbd, header);
    swkbdConfigSetGuideText(&kbd, guide);
    swkbdConfigSetInitialText(&kbd, initial);
    swkbdConfigSetStringLenMax(&kbd, maxLen);
    out[0] = 0;
    Result rc = swkbdShow(&kbd, out, outSize);
    swkbdClose(&kbd);
    return R_SUCCEEDED(rc) && out[0];
}

static void loadConfig() {
    mkdir("sdmc:/switch", 0777);
    mkdir(CONFIG_DIR, 0777);
    FILE *f = fopen(CONFIG_PATH, "r");
    if (!f) {
        g_cfgIp.clear();
        g_cfgPort = g_port;
        saveConfig();
        return;
    }
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        char val[96];
        int p;
        if (sscanf(line, "ip=%95s", val) == 1) g_ip = strcmp(val, "auto") == 0 ? "" : val;
        if (sscanf(line, "port=%d", &p) == 1 && p > 0 && p < 65536) g_port = p;
    }
    fclose(f);
    g_cfgIp = g_ip;
    g_cfgPort = g_port;
}

// ------------------------------------------------------------------ ag
static int g_sock = -1;
static sockaddr_in g_addr;

static bool g_haveAddr = false;  // PC adresi biliniyor (config'ten ya da otomatik bulundu)
static bool g_linked = false;    // PC'den son zamanlarda paket geldi
static sockaddr_in g_bcast[2];   // yerel ag yayin adresleri (PC'yi bulmak icin)
static int g_bcastN = 0;

static bool netInit() {
    g_sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_sock < 0) return false;
    fcntl(g_sock, F_SETFL, fcntl(g_sock, F_GETFL, 0) | O_NONBLOCK);
    int yes = 1;
    setsockopt(g_sock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));
    memset(&g_addr, 0, sizeof(g_addr));
    g_addr.sin_family = AF_INET;
    g_addr.sin_port = htons((uint16_t)g_port);
    g_haveAddr = !g_ip.empty() && inet_pton(AF_INET, g_ip.c_str(), &g_addr.sin_addr) == 1;
    if (!g_haveAddr) g_ip.clear();
    // yayin adresleri: 255.255.255.255 ve (biliniyorsa) alt agin yayin adresi
    memset(g_bcast, 0, sizeof(g_bcast));
    g_bcast[0].sin_family = AF_INET;
    g_bcast[0].sin_port = htons((uint16_t)g_port);
    g_bcast[0].sin_addr.s_addr = htonl(INADDR_BROADCAST);
    g_bcastN = 1;
    u32 ip = 0, mask = 0, gw = 0, d1 = 0, d2 = 0;
    if (R_SUCCEEDED(nifmInitialize(NifmServiceType_User)) &&
        R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&ip, &mask, &gw, &d1, &d2)) && ip && mask) {
        g_bcast[1] = g_bcast[0];
        g_bcast[1].sin_addr.s_addr = (ip & mask) | ~mask;
        g_bcastN = 2;
    }
    return true;
}

// Elle girilen (ya da sifirlanan) adres/port'u soketlere uygula
static void applyAddr() {
    g_addr.sin_family = AF_INET;
    g_addr.sin_port = htons((uint16_t)g_port);
    g_haveAddr = !g_ip.empty() && inet_pton(AF_INET, g_ip.c_str(), &g_addr.sin_addr) == 1;
    if (!g_haveAddr) g_ip.clear();
    for (int i = 0; i < g_bcastN; i++) g_bcast[i].sin_port = htons((uint16_t)g_port);
}

static void sendText(const char *s) {
    if (g_sock >= 0 && g_haveAddr) sendto(g_sock, s, strlen(s), 0, (sockaddr *)&g_addr, sizeof(g_addr));
}

// Kalp atisi: bilinen PC'ye; PC'den haber yoksa ayrica yerel aga yayin (PC adresi girmeden bulunsun)
static void sendHello(const char *s) {
    if (g_sock < 0) return;
    if (g_haveAddr) sendto(g_sock, s, strlen(s), 0, (sockaddr *)&g_addr, sizeof(g_addr));
    if (!g_linked)
        for (int i = 0; i < g_bcastN; i++) sendto(g_sock, s, strlen(s), 0, (sockaddr *)&g_bcast[i], sizeof(g_bcast[i]));
}

static std::vector<std::string> split(const std::string &s, char d, size_t maxParts = 0) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        size_t p = s.find(d, start);
        if (p == std::string::npos || (maxParts && out.size() + 1 == maxParts)) {
            out.push_back(s.substr(start));
            break;
        }
        out.push_back(s.substr(start, p - start));
        start = p + 1;
    }
    return out;
}

// 1..9 makro icin satir/sutun: sol alana ortali, kare logo karolari
static void computeLayout() {
    int n = (int)g_macros.size();
    if (n == 0) return;
    static const int ROWS[10] = {0, 1, 1, 1, 2, 2, 2, 3, 3, 3};
    static const int COLS[10] = {0, 1, 2, 3, 2, 3, 3, 3, 3, 3};
    int rows = ROWS[n], cols = COLS[n];
    const int gx = 100, gy = 24, gw = 752, gh = 672, gap = 22;  // solda PC ses cubugu icin yer birakildi
    int s = (gw - gap * (cols - 1)) / cols;
    int sh = (gh - gap * (rows - 1)) / rows;
    if (sh < s) s = sh;
    if (s > 240) s = 240;
    int totalH = s * rows + gap * (rows - 1);
    int top = gy + (gh - totalH) / 2;
    for (int i = 0; i < n; i++) {
        int row = i / cols, col = i % cols;
        int inRow = (row == rows - 1) ? n - cols * (rows - 1) : cols;  // son satir eksik olabilir
        int rowW = inRow * s + (inRow - 1) * gap;
        int left = gx + (gw - rowW) / 2;
        g_macros[i].rect = {left + col * (s + gap), top + row * (s + gap), s, s};
    }
}

static void updateArtTexture(SDL_Renderer *r) {
    // eski kapak yumusak gecis (crossfade) icin saklanir
    if (g_artPrev) SDL_DestroyTexture(g_artPrev);
    g_artPrev = g_artTex;
    g_artTex = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STATIC, ART, ART);
    SDL_SetTextureScaleMode(g_artTex, SDL_ScaleModeLinear);
    SDL_SetTextureBlendMode(g_artTex, SDL_BLENDMODE_BLEND);
    g_artChangeAt = SDL_GetTicks64();
    g_artDir = (g_artChangeAt - g_navAt < 4000) ? g_navDir : -1;  // onceki'ye basildiysa saga kayar
    LOG("ART updateTexture dir=%d prev=%d", g_artDir, g_artPrev ? 1 : 0);
    SDL_UpdateTexture(g_artTex, nullptr, g_artBuf.data(), ART * 3);
    unsigned long R = 0, G = 0, B = 0;
    for (size_t i = 0; i < g_artBuf.size(); i += 3) {
        R += g_artBuf[i];
        G += g_artBuf[i + 1];
        B += g_artBuf[i + 2];
    }
    size_t n = g_artBuf.size() / 3;
    g_avg = {(Uint8)(R / n), (Uint8)(G / n), (Uint8)(B / n), 255};
}

static void handlePacket(SDL_Renderer *r, const char *buf, int n) {
    if (n >= 12 && memcmp(buf, "ICO", 3) == 0) {  // ICO slot(1) id(4) idx(2) total(2) data
        u32 id;
        u16 idx, total;
        memcpy(&id, buf + 4, 4);
        memcpy(&idx, buf + 8, 2);
        memcpy(&total, buf + 10, 2);
        if (total == 0 || total > 300 || id == 0) return;
        g_lastRecv = SDL_GetTicks64();
        if (g_ico.count(id)) return;  // zaten var
        IcoIn &s = g_icoIn[id];
        if (s.got.empty()) {
            s.buf.assign(ICON_BYTES, 0);
            s.got.assign(total, 0);
            s.gotCount = 0;
        }
        s.t = SDL_GetTicks64();
        int len = n - 12;
        size_t off = (size_t)idx * CHUNK;
        if (idx >= s.got.size() || off + len > s.buf.size()) return;
        if (!s.got[idx]) {
            memcpy(s.buf.data() + off, buf + 12, len);
            s.got[idx] = 1;
            s.gotCount++;
        }
        if (s.gotCount == (int)s.got.size()) {
            SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, ICON, ICON);
            if (t) {
                SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
                SDL_UpdateTexture(t, nullptr, s.buf.data(), ICON * 4);
                g_ico[id].tex = t;
                g_ico[id].used = SDL_GetTicks64();
            }
            g_icoIn.erase(id);
            // cok birikirse: ekranda olmayan en eski simgeleri at
            while (g_ico.size() > 64) {
                u32 victim = 0;
                Uint64 best = ~0ULL;
                for (auto &e : g_ico) {
                    bool vis = false;
                    for (auto &m : g_macros)
                        if (m.iconId == e.first) vis = true;
                    if (!vis && e.first != id && e.second.used < best) best = e.second.used, victim = e.first;
                }
                if (!victim) break;
                if (g_ico[victim].tex) SDL_DestroyTexture(g_ico[victim].tex);
                g_ico.erase(victim);
            }
            g_helloNow = true;
        }
        if (g_icoIn.size() > 4) {  // yarim kalan eski aktarimlari birak
            u32 old = 0;
            Uint64 best = ~0ULL;
            for (auto &e : g_icoIn)
                if (e.second.t < best) best = e.second.t, old = e.first;
            g_icoIn.erase(old);
        }
        return;
    }
    if (n == 6 && memcmp(buf, "WALOFF", 6) == 0) {  // PC duvar kagidini kaldirdi
        g_walDone = 0;
        g_walIncoming = 0;
        g_walGot.clear();
        g_walGotCount = 0;
        if (g_walTex) {
            SDL_DestroyTexture(g_walTex);
            g_walTex = nullptr;
        }
        return;
    }
    if (n >= 11 && memcmp(buf, "WAL", 3) == 0) {  // WAL id(4) idx(2) total(2) veri (RGB24, WAL_W x WAL_H)
        u32 id;
        u16 idx, total;
        memcpy(&id, buf + 3, 4);
        memcpy(&idx, buf + 7, 2);
        memcpy(&total, buf + 9, 2);
        if (id == 0 || id == g_walDone || total == 0 || total > 400) return;  // 388800 bayt = 278 parca
        if (id != g_walIncoming) {
            g_walIncoming = id;
            g_walGot.assign(total, 0);
            g_walGotCount = 0;
        }
        int len = n - 11;
        size_t off = (size_t)idx * CHUNK;
        if (idx >= g_walGot.size() || off + len > g_walBuf.size()) return;
        if (!g_walGot[idx]) {
            memcpy(g_walBuf.data() + off, buf + 11, len);
            g_walGot[idx] = 1;
            g_walGotCount++;
        }
        if (g_walGotCount == (int)g_walGot.size()) {  // tamam: eski duvar kagidi bu ana kadar ekranda kalir
            if (!g_walTex) {
                g_walTex = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STATIC, WAL_W, WAL_H);
                if (g_walTex) SDL_SetTextureScaleMode(g_walTex, SDL_ScaleModeLinear);
            }
            if (g_walTex) SDL_UpdateTexture(g_walTex, nullptr, g_walBuf.data(), WAL_W * 3);
            g_walDone = id;
            g_walIncoming = 0;
            LOG("WAL tamam id=%u", id);
        }
        return;
    }
    if (n >= 11 && memcmp(buf, "ART", 3) == 0) {
        u32 id;
        u16 idx, total;
        memcpy(&id, buf + 3, 4);
        memcpy(&idx, buf + 7, 2);
        memcpy(&total, buf + 9, 2);
        // Sadece PC'nin su an bildirdigi kapagi kabul et: gecikmis/eski kapak paketleri
        // (yeniden gonderimler) yeni kapagin uzerine yazip iki kapak arasinda gidip gelmesin.
        if (id != g_np.artId || id == g_artDone || total == 0 || total > 200) {
            static u32 lastDropId = 0;
            if (id != lastDropId) {
                lastDropId = id;
                LOG("ART DROP id=%u (state=%u done=%u)", id, g_np.artId, g_artDone);
            }
            return;
        }
        if (id != g_artIncoming) {
            g_artIncoming = id;
            g_artGot.assign(total, 0);
            g_artGotCount = 0;
        }
        int len = n - 11;
        size_t off = (size_t)idx * CHUNK;
        if (idx >= g_artGot.size() || off + len > g_artBuf.size()) return;
        if (!g_artGot[idx]) {
            memcpy(g_artBuf.data() + off, buf + 11, len);
            g_artGot[idx] = 1;
            g_artGotCount++;
        }
        if (g_artGotCount == (int)g_artGot.size()) {
            LOG("ART complete id=%u", id);
            updateArtTexture(r);
            g_artDone = id;
            g_helloNow = true;
        }
        g_lastRecv = SDL_GetTicks64();
        return;
    }

    if (n >= 11 && memcmp(buf, "LRC", 3) == 0) {  // LRC id(4) idx(2) total(2) veri (zlib ile sikistirilmis)
        u32 id;
        u16 idx, total;
        memcpy(&id, buf + 3, 4);
        memcpy(&idx, buf + 7, 2);
        memcpy(&total, buf + 9, 2);
        if (id != g_lyrId || id == g_lyrDone || total == 0 || total > 130) return;
        if (id != g_lyrIncoming) {
            g_lyrIncoming = id;
            g_lyrGot.assign(total, 0);
            g_lyrGotCount = 0;
        }
        int len = n - 11;
        size_t off = (size_t)idx * CHUNK;
        if (idx >= g_lyrGot.size() || off + len > g_lyrBuf.size()) return;
        if (!g_lyrGot[idx]) {
            memcpy(g_lyrBuf.data() + off, buf + 11, len);
            g_lyrGot[idx] = 1;
            g_lyrGotCount++;
            if (idx + 1 == total) g_lyrCompLen = off + len;  // son parca: toplam sikistirilmis uzunluk
        }
        if (g_lyrGotCount == (int)g_lyrGot.size()) {
            finishLyrics(g_lyrCompLen);
            g_lyrDone = id;
            g_helloNow = true;
        }
        g_lastRecv = SDL_GetTicks64();
        return;
    }

    std::string s(buf, n);
    if (s.rfind("STATE|", 0) == 0) {
        auto p = split(s, '|', 7);  // STATE,playing,pos,dur,artid,title,artist
        if (p.size() < 7) return;
        Uint64 t0 = SDL_GetTicks64();
        if (t0 >= g_lockUntil) {  // dokunma sonrasi kisa sure eski sunucu durumunu yoksay (titremesin)
            g_np.playing = p[1] == "1";
            g_np.posMs = atof(p[2].c_str());
            g_np.stamp = t0;
        }
        g_np.durMs = atof(p[3].c_str());
        {
            u32 na = (u32)strtoul(p[4].c_str(), nullptr, 10);
            if (na != g_np.artId || p[5] != g_np.title)
                LOG("STATE artId %u->%u done=%u title='%s'", g_np.artId, na, g_artDone, p[5].c_str());
            g_np.artId = na;
        }
        g_np.title = p[5];
        g_np.artist = p[6];
        g_lastRecv = SDL_GetTicks64();
    } else if (s.rfind("LYR|", 0) == 0) {  // LYR|id|durum (0 araniyor, 1 hazir, 2 yok)
        auto p = split(s, '|');
        if (p.size() >= 3) {
            u32 id = (u32)strtoul(p[1].c_str(), nullptr, 10);
            int st = atoi(p[2].c_str());
            if (id != g_lyrId) {  // yeni sarki: eski sozleri birak
                g_lyrId = id;
                g_lyr.clear();
                g_lyrDone = 0;
                g_lyrIncoming = 0;
            }
            g_lyrStatus = st;
        }
        g_lastRecv = SDL_GetTicks64();
    } else if (s.rfind("VOL|", 0) == 0) {  // VOL|spotifySes|pcSes (0..1000, -1 bilinmiyor)
        auto p = split(s, '|');
        if (p.size() >= 3) {
            Uint64 t = SDL_GetTicks64();
            if (t >= g_spLock) g_spVol = (float)atof(p[1].c_str()) / 1000.f;
            if (t >= g_pcLock) g_pcVol = (float)atof(p[2].c_str()) / 1000.f;
        }
        g_lastRecv = SDL_GetTicks64();
    } else if (s.rfind("APPS|", 0) == 0) {  // APPS|ad;ses;sessiz|... (ses 0..1000, sessiz 0/1)
        auto p = split(s, '|');
        Uint64 t = SDL_GetTicks64();
        std::vector<AppVol> na;
        for (size_t i = 1; i < p.size() && na.size() < 8; i++) {
            auto f = split(p[i], ';');
            if (f.size() < 3 || f[0].empty()) continue;
            AppVol a;
            a.name = f[0];
            a.vol = (float)atof(f[1].c_str()) / 1000.f;
            a.mute = f[2] == "1";
            if (f.size() >= 4) a.iconId = (u32)strtoul(f[3].c_str(), nullptr, 10);
            if (AppVol *old = findApp(a.name)) {  // kullanici bu uygulamayi kaydiriyorsa eski degeri birakma
                a.lockUntil = old->lockUntil;
                if (t < old->lockUntil) {
                    a.vol = old->vol;
                    a.mute = old->mute;
                }
            }
            na.push_back(a);
        }
        g_apps = na;
        g_appsAt = t;
        g_lastRecv = t;
    } else if (s.rfind("LAYOUT|", 0) == 0) {
        auto p = split(s, '|');
        std::vector<Macro> nm;
        bool pgSeen = false;
        int newIdx = 0, newCnt = 1, newTheme = 0;
        for (size_t i = 1; i < p.size() && (int)nm.size() < MAX_MACROS; i++) {
            if (p[i].rfind("TH;", 0) == 0) {  // TH;0..3 tema (yoksa varsayilan)
                int th = atoi(p[i].c_str() + 3);
                newTheme = th >= 0 && th <= 3 ? th : 0;
                continue;
            }
            if (p[i].rfind("LG;", 0) == 0) {
                g_lang = p[i] == "LG;en" ? 1 : p[i] == "LG;de" ? 2 : p[i] == "LG;pt" ? 3 : p[i] == "LG;br" ? 4 : p[i] == "LG;fr" ? 5 : p[i] == "LG;ja" ? 6 : p[i] == "LG;ar" ? 7 : 0;
                continue;
            }
            if (p[i].rfind("PG;", 0) == 0) {  // PG;sira;toplam;ad
                auto q = split(p[i], ';');
                if (q.size() >= 3) {
                    newIdx = atoi(q[1].c_str());
                    newCnt = atoi(q[2].c_str());
                    pgSeen = true;
                }
                continue;
            }
            auto q = split(p[i], ',', 6);  // r,g,b,iconId,bayraklar(+ ile),etiket
            if (q.size() < 4) continue;
            Macro m;
            m.iconId = (u32)strtoul(q[3].c_str(), nullptr, 10);
            if (q.size() >= 5)
                for (auto &f : split(q[4], '+')) {
                    if (f == "off") m.off = true;
                    else if (f == "act") m.act = true;
                    else if (f == "on") m.on = true;
                    else if (f == "long") m.lng = true;
                    else if (f == "fold") m.fold = true;
                    else if (f.rfind("w=", 0) == 0) {
                        const std::string w = f.substr(2);
                        m.widget = w == "cpu" ? 1 : w == "ram" ? 2 : w == "gpu" ? 3 : w == "net" ? 4 : w == "batt" ? 5 : 1;
                    }
                }
            if (q.size() >= 6) m.label = q[5];
            nm.push_back(m);
        }
        g_theme = newTheme;
        if (!pgSeen) newIdx = 0, newCnt = 1;
        if (newIdx != g_pageIdx && g_pageCnt > 1 && newCnt > 1) {  // sayfa degisti: yeni tuslar kayarak gelir
            g_pageDir = newIdx > g_pageIdx ? +1 : -1;
            g_pageAt = SDL_GetTicks64();
        }
        g_pageIdx = newIdx;
        g_pageCnt = newCnt;
        if (!nm.empty() || pgSeen) {  // bos sayfa da gecerli
            g_macros = nm;
            computeLayout();
        }
        g_lastRecv = SDL_GetTicks64();
    } else if (s.rfind("SYS|", 0) == 0) {  // SYS|cpu|ram|gpu|gpuSicaklik|indirKB|yukleKB|pil|sarjda
        auto p = split(s, '|');
        if (p.size() >= 9) {
            g_sys.cpu = atoi(p[1].c_str());
            g_sys.ram = atoi(p[2].c_str());
            g_sys.gpu = atoi(p[3].c_str());
            g_sys.gtemp = atoi(p[4].c_str());
            g_sys.down = atoi(p[5].c_str());
            g_sys.up = atoi(p[6].c_str());
            g_sys.batt = atoi(p[7].c_str());
            g_sys.plug = atoi(p[8].c_str());
            g_sys.ok = true;
        }
        g_lastRecv = SDL_GetTicks64();
    } else if (s.rfind("NOTE|", 0) == 0) {  // NOTE|uygulama|baslik|metin
        auto p = split(s, '|', 4);
        if (p.size() >= 3) {
            g_note.app = p[1];
            g_note.title = p[2];
            g_note.body = p.size() > 3 ? p[3] : "";
            g_note.at = SDL_GetTicks64();
        }
        g_lastRecv = SDL_GetTicks64();
    } else if (s.rfind("RES|", 0) == 0) {  // RES|tus|1/0: eylem sonucu
        auto p = split(s, '|');
        if (p.size() >= 3) {
            int i = atoi(p[1].c_str());
            if (i >= 0 && i < 10) {
                g_flashAt[i] = SDL_GetTicks64();
                g_flashOk[i] = p[2] == "1";
            }
        }
        g_lastRecv = SDL_GetTicks64();
    }
}

static void pollNet(SDL_Renderer *r) {
    char buf[2048];
    for (int i = 0; i < 128; i++) {
        sockaddr_in from;
        socklen_t fl = sizeof(from);
        ssize_t n = recvfrom(g_sock, buf, sizeof(buf), 0, (sockaddr *)&from, &fl);
        if (n <= 0) break;
        // Baglanti yokken PC'den gelen gecerli bir paket: adresi ogren (otomatik bulma)
        if (!g_linked && n > 6 && (memcmp(buf, "STATE|", 6) == 0 || memcmp(buf, "LAYOUT", 6) == 0 || memcmp(buf, "VOL|", 4) == 0) &&
            (!g_haveAddr || from.sin_addr.s_addr != g_addr.sin_addr.s_addr)) {
            g_addr = from;
            g_haveAddr = true;
            char ipb[32];
            inet_ntop(AF_INET, &from.sin_addr, ipb, sizeof(ipb));
            g_ip = ipb;
            g_port = ntohs(from.sin_port);
            LOG("PC bulundu: %s:%d", ipb, g_port);
        }
        handlePacket(r, buf, (int)n);
    }
}

// ------------------------------------------------------------------ cizim yardimcilari
static TTF_Font *fBig, *fArtist, *fArtistS, *fTiny, *fLyr;
static TTF_Font *fSongs[5];  // sarki adi: 34, 31, 28, 25, 22 punto (en kucuk 22: okunabilir kalsin)

struct CT {
    SDL_Texture *t;
    int w, h;
};
static std::map<std::tuple<TTF_Font *, std::string, Uint32>, CT> g_cache;

static CT getText(SDL_Renderer *r, TTF_Font *f, const std::string &s, SDL_Color c) {
    Uint32 ck = (c.r << 24) | (c.g << 16) | (c.b << 8) | c.a;
    auto key = std::make_tuple(f, s, ck);
    auto it = g_cache.find(key);
    if (it != g_cache.end()) return it->second;
    if (g_cache.size() > 96) {
        for (auto &e : g_cache)
            if (e.second.t) SDL_DestroyTexture(e.second.t);
        g_cache.clear();
    }
    CT ct = {nullptr, 0, 0};
    if (!s.empty()) {
        SDL_Surface *sf = TTF_RenderUTF8_Blended(f, s.c_str(), c);
        if (sf) {
            ct.t = SDL_CreateTextureFromSurface(r, sf);
            ct.w = sf->w;
            ct.h = sf->h;
            SDL_FreeSurface(sf);
        }
    }
    g_cache[key] = ct;
    return ct;
}

// align: 0 sol, 1 orta, 2 sag
// x/y kesirli olabilir: hareket eden yazilar piksel piksel atlamaz (durgun yazilar tam sayida kalir, keskin gorunur)
static void drawText(SDL_Renderer *r, TTF_Font *f, const std::string &s, SDL_Color c, float x, float y,
                     int align = 0, bool vcenter = false, Uint8 alpha = 255) {
    CT ct = getText(r, f, s, c);
    if (!ct.t) return;
    SDL_FRect d = {align == 1 ? x - (float)(ct.w / 2) : align == 2 ? x - (float)ct.w : x,
                   vcenter ? y - (float)(ct.h / 2) : y, (float)ct.w, (float)ct.h};
    SDL_SetTextureAlphaMod(ct.t, alpha);
    SDL_RenderCopyF(r, ct.t, nullptr, &d);
    SDL_SetTextureAlphaMod(ct.t, 255);
}

static std::string ellipsize(TTF_Font *f, std::string s, int maxW) {
    int w = 0, h = 0;
    TTF_SizeUTF8(f, s.c_str(), &w, &h);
    if (w <= maxW) return s;
    while (!s.empty()) {
        do {
            s.pop_back();
        } while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80);
        std::string t = s + "...";
        TTF_SizeUTF8(f, t.c_str(), &w, &h);
        if (w <= maxW) return t;
    }
    return "...";
}

static SDL_Color lerpc(SDL_Color a, SDL_Color b, float t) {
    return {(Uint8)(a.r + (b.r - a.r) * t), (Uint8)(a.g + (b.g - a.g) * t),
            (Uint8)(a.b + (b.b - a.b) * t), (Uint8)(a.a + (b.a - a.a) * t)};
}
static SDL_Color lighten(SDL_Color c, float k) { return lerpc(c, {255, 255, 255, c.a}, k); }

// Dikey gradyanli (ve istege bagli dokulu) yuvarlak dikdortgen - tek geometri cagrisi
static std::vector<SDL_Vertex> g_vb;
static void roundPoly(SDL_Renderer *r, float x, float y, float w, float h, float rad, SDL_Color top,
                      SDL_Color bot, SDL_Texture *tex = nullptr) {
    if (rad * 2 > h) rad = h / 2;
    if (rad * 2 > w) rad = w / 2;
    int seg = rad < 1 ? 1 : (int)(rad / 4);
    if (seg < 3 && rad >= 1) seg = 3;
    if (seg > 14) seg = 14;
    SDL_FPoint pts[4 * 15];
    int n = 0;
    const float cxs[4] = {x + w - rad, x + w - rad, x + rad, x + rad};
    const float cys[4] = {y + rad, y + h - rad, y + h - rad, y + rad};
    for (int k = 0; k < 4; k++)
        for (int s = 0; s <= seg; s++) {
            float a = (-90.f + 90.f * k + 90.f * s / seg) * 3.14159265f / 180.f;
            pts[n++] = {cxs[k] + rad * cosf(a), cys[k] + rad * sinf(a)};
        }
    auto mk = [&](float px, float py) {
        SDL_Vertex v;
        v.position = {px, py};
        v.color = lerpc(top, bot, (py - y) / h);
        v.tex_coord = {(px - x) / w, (py - y) / h};
        return v;
    };
    g_vb.clear();
    SDL_Vertex c = mk(x + w / 2, y + h / 2);
    for (int i = 0; i < n; i++) {
        g_vb.push_back(c);
        g_vb.push_back(mk(pts[i].x, pts[i].y));
        g_vb.push_back(mk(pts[(i + 1) % n].x, pts[(i + 1) % n].y));
    }
    SDL_RenderGeometry(r, tex, g_vb.data(), (int)g_vb.size(), nullptr, 0);
}
static void fillRoundRect(SDL_Renderer *r, float x, float y, float w, float h, float rad, SDL_Color c) {
    roundPoly(r, x, y, w, h, rad, c, c);
}
static void fillCircle(SDL_Renderer *r, float cx, float cy, float rad, SDL_Color c) {
    fillRoundRect(r, cx - rad, cy - rad, rad * 2, rad * 2, rad, c);
}
// yumusak radyal isik (arka plan derinligi)
static void glow(SDL_Renderer *r, float cx, float cy, float rad, SDL_Color c, Uint8 alpha) {
    const int N = 48;
    g_vb.clear();
    SDL_Vertex ctr, a, b;
    ctr.position = {cx, cy};
    ctr.color = {c.r, c.g, c.b, alpha};
    ctr.tex_coord = {0, 0};
    for (int i = 0; i < N; i++) {
        float a0 = 2 * 3.14159265f * i / N, a1 = 2 * 3.14159265f * (i + 1) / N;
        a.position = {cx + rad * cosf(a0), cy + rad * sinf(a0)};
        b.position = {cx + rad * cosf(a1), cy + rad * sinf(a1)};
        a.color = b.color = {c.r, c.g, c.b, 0};
        a.tex_coord = b.tex_coord = {0, 0};
        g_vb.push_back(ctr);
        g_vb.push_back(a);
        g_vb.push_back(b);
    }
    SDL_RenderGeometry(r, nullptr, g_vb.data(), (int)g_vb.size(), nullptr, 0);
}
// dir: +1 saga, -1 sola bakan ucgen
static void tri(SDL_Renderer *r, float cx, float cy, float s, int dir, SDL_Color c) {
    SDL_Vertex v[3];
    float bx = cx - dir * s / 2, tx = cx + dir * s / 2;
    v[0].position = {bx, cy - s / 2};
    v[1].position = {bx, cy + s / 2};
    v[2].position = {tx, cy};
    for (auto &p : v) {
        p.color = c;
        p.tex_coord = {0, 0};
    }
    SDL_RenderGeometry(r, nullptr, v, 3, nullptr, 0);
}
static void quad(SDL_Renderer *r, SDL_FPoint a, SDL_FPoint b, SDL_FPoint c, SDL_FPoint d, SDL_Color col) {
    SDL_Vertex v[6];
    SDL_FPoint p[6] = {a, b, c, a, c, d};
    for (int i = 0; i < 6; i++) {
        v[i].position = p[i];
        v[i].color = col;
        v[i].tex_coord = {0, 0};
    }
    SDL_RenderGeometry(r, nullptr, v, 6, nullptr, 0);
}
// hoparlor + eksi/arti simgesi (yazisiz)
static void speakerIcon(SDL_Renderer *r, int cx, int cy, bool plus, SDL_Color c, bool sign = true) {
    int x0 = sign ? cx - 26 : cx - 11;  // isaretsizse sadece hoparlor, ortali
    fillRoundRect(r, x0, cy - 7, 8, 14, 2, c);
    quad(r, {(float)x0 + 7, (float)cy - 7}, {(float)x0 + 7, (float)cy + 7}, {(float)x0 + 21, (float)cy + 15},
         {(float)x0 + 21, (float)cy - 15}, c);
    if (!sign) return;
    int sx = x0 + 34;
    fillRoundRect(r, sx, cy - 2, 18, 4, 2, c);
    if (plus) fillRoundRect(r, sx + 7, cy - 9, 4, 18, 2, c);
}
// ---- Kenari yumusatilmis (anti-alias) sekiller: SDL_RenderGeometry kenar yumusatmaz; bu yuzden her sekil
// kenar boyunca 1,5 piksellik, saydamliga solan bir halkayla cevrilir. Ic: dolu, dis: ayni renk alfa 0.
// p: kenar noktalari (saat yonunde/tersi fark etmez), n: o noktalardaki dis yone birim normal.
static void aaFill(SDL_Renderer *r, const std::vector<SDL_FPoint> &p, const std::vector<SDL_FPoint> &n,
                   SDL_FPoint ctr, SDL_Color top, SDL_Color bot, float y0, float y1) {
    const float h = 0.75f;
    auto col = [&](float y, bool edge) {
        float t = y1 > y0 ? (y - y0) / (y1 - y0) : 0.f;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        SDL_Color c = lerpc(top, bot, t);
        if (edge) c.a = 0;
        return c;
    };
    auto V = [&](SDL_FPoint pt, SDL_Color c) {
        SDL_Vertex v = {};
        v.position = pt;
        v.color = c;
        return v;
    };
    int m = (int)p.size();
    std::vector<SDL_Vertex> vs;
    vs.reserve(m * 9);
    for (int j = 0; j < m; j++) {
        int k = (j + 1) % m;
        SDL_FPoint Ij = {p[j].x - n[j].x * h, p[j].y - n[j].y * h}, Ik = {p[k].x - n[k].x * h, p[k].y - n[k].y * h};
        SDL_FPoint Oj = {p[j].x + n[j].x * h, p[j].y + n[j].y * h}, Ok = {p[k].x + n[k].x * h, p[k].y + n[k].y * h};
        vs.push_back(V(ctr, col(ctr.y, false)));
        vs.push_back(V(Ij, col(Ij.y, false)));
        vs.push_back(V(Ik, col(Ik.y, false)));
        vs.push_back(V(Ij, col(Ij.y, false)));
        vs.push_back(V(Oj, col(Oj.y, true)));
        vs.push_back(V(Ok, col(Ok.y, true)));
        vs.push_back(V(Ij, col(Ij.y, false)));
        vs.push_back(V(Ok, col(Ok.y, true)));
        vs.push_back(V(Ik, col(Ik.y, false)));
    }
    SDL_RenderGeometry(r, nullptr, vs.data(), (int)vs.size(), nullptr, 0);
}
static void aaRRectGrad(SDL_Renderer *r, float x, float y, float w, float h, float rad, SDL_Color top, SDL_Color bot) {
    if (w < 1 || h < 1) return;
    if (rad * 2 > h) rad = h / 2;
    if (rad * 2 > w) rad = w / 2;
    std::vector<SDL_FPoint> p, n;
    const int N = 10;
    // kose merkezleri ve baslangic acilari: sol-ust, sag-ust, sag-alt, sol-alt
    const float cxs[4] = {x + rad, x + w - rad, x + w - rad, x + rad}, cys[4] = {y + rad, y + rad, y + h - rad, y + h - rad};
    const float a0s[4] = {3.14159265f, 4.71238898f, 0.f, 1.57079633f};
    for (int c = 0; c < 4; c++)
        for (int k = 0; k <= N; k++) {
            float a = a0s[c] + 1.57079633f * k / N;
            p.push_back({cxs[c] + rad * cosf(a), cys[c] + rad * sinf(a)});
            n.push_back({cosf(a), sinf(a)});
        }
    aaFill(r, p, n, {x + w / 2, y + h / 2}, top, bot, y, y + h);
}
static void aaRRect(SDL_Renderer *r, float x, float y, float w, float h, float rad, SDL_Color c) {
    aaRRectGrad(r, x, y, w, h, rad, c, c);
}
static void aaCircle(SDL_Renderer *r, float cx, float cy, float rad, SDL_Color c) {
    aaRRect(r, cx - rad, cy - rad, rad * 2, rad * 2, rad, c);
}
// yay (hoparlor dalgalari icin): [a0,a1] radyan araliginda kalin cizgi, kenarlari yumusak, uclari yuvarlak
static void arcStroke(SDL_Renderer *r, float cx, float cy, float rad, float a0, float a1, float th, SDL_Color c) {
    const int N = 12;
    const float h = 0.75f;
    const float off[4] = {-(th / 2 + h), -(th / 2 - h), th / 2 - h, th / 2 + h};
    const Uint8 al[4] = {0, c.a, c.a, 0};
    std::vector<SDL_Vertex> vs;
    for (int i = 0; i < N; i++) {
        float t0 = a0 + (a1 - a0) * i / N, t1 = a0 + (a1 - a0) * (i + 1) / N;
        for (int s = 0; s < 3; s++) {
            SDL_Vertex q[4] = {};
            for (int e = 0; e < 4; e++) {
                float t = (e < 2) ? t0 : t1;
                int o = (e == 0 || e == 3) ? s : s + 1;  // 0:(t0,s) 1:(t0,s+1) 2:(t1,s+1) 3:(t1,s)
                q[e].position = {cx + (rad + off[o]) * cosf(t), cy + (rad + off[o]) * sinf(t)};
                q[e].color = {c.r, c.g, c.b, al[o]};
            }
            vs.push_back(q[0]); vs.push_back(q[1]); vs.push_back(q[2]);
            vs.push_back(q[0]); vs.push_back(q[2]); vs.push_back(q[3]);
        }
    }
    SDL_RenderGeometry(r, nullptr, vs.data(), (int)vs.size(), nullptr, 0);
    for (int s = -1; s <= 1; s += 2)  // yuvarlak uclar
        aaCircle(r, cx + rad * cosf(s < 0 ? a0 : a1), cy + rad * sinf(s < 0 ? a0 : a1), th / 2, c);
}
// Koseleri yuvarlatilmis DIS BUKEY cokgen (tek geciste dolu, ust uste binme yok): her kose, ic
// ofset cokgenin kosesi etrafinda rr yaricapli yay olur. Ucgen, yamuk vb. icin.
static void roundedConvex(SDL_Renderer *r, std::vector<SDL_FPoint> P, float rr, SDL_Color c) {
    int n = (int)P.size();
    float area = 0;
    for (int i = 0; i < n; i++) {
        const SDL_FPoint &a = P[i], &b = P[(i + 1) % n];
        area += a.x * b.y - b.x * a.y;
    }
    float sgn = area > 0 ? 1.f : -1.f;
    std::vector<SDL_FPoint> dir(n), nin(n), V(n);
    for (int i = 0; i < n; i++) {
        const SDL_FPoint &a = P[i], &b = P[(i + 1) % n];
        float dx = b.x - a.x, dy = b.y - a.y, len = sqrtf(dx * dx + dy * dy);
        dx /= len;
        dy /= len;
        dir[i] = {dx, dy};
        nin[i] = {-dy * sgn, dx * sgn};  // ice bakan normal
    }
    SDL_FPoint ctr = {0, 0};
    for (int i = 0; i < n; i++) {
        int e0 = (i + n - 1) % n, e1 = i;
        SDL_FPoint A = {P[e0].x + nin[e0].x * rr, P[e0].y + nin[e0].y * rr};
        SDL_FPoint B = {P[e1].x + nin[e1].x * rr, P[e1].y + nin[e1].y * rr};
        float den = dir[e0].x * dir[e1].y - dir[e0].y * dir[e1].x;
        if (fabsf(den) < 1e-4f) {
            V[i] = B;
        } else {
            float t = ((B.x - A.x) * dir[e1].y - (B.y - A.y) * dir[e1].x) / den;
            V[i] = {A.x + dir[e0].x * t, A.y + dir[e0].y * t};
        }
        ctr.x += V[i].x / n;
        ctr.y += V[i].y / n;
    }
    const int N = 8;
    std::vector<SDL_FPoint> pts, nrm;
    for (int i = 0; i < n; i++) {
        int e0 = (i + n - 1) % n, e1 = i;
        float a0 = atan2f(-nin[e0].y, -nin[e0].x), a1 = atan2f(-nin[e1].y, -nin[e1].x);
        float d = a1 - a0;
        while (d > 3.14159265f) d -= 6.2831853f;
        while (d < -3.14159265f) d += 6.2831853f;
        for (int k = 0; k <= N; k++) {
            float ang = a0 + d * k / N;
            pts.push_back({V[i].x + rr * cosf(ang), V[i].y + rr * sinf(ang)});
            nrm.push_back({cosf(ang), sinf(ang)});
        }
    }
    aaFill(r, pts, nrm, ctr, c, c, 0, 0);
}
// ses seviyesine gore 0-3 dalgali hoparlor (yumusak koseli govde + yuvarlak uclu dalgalar)
static void volIcon(SDL_Renderer *r, float cx, float cy, float level, SDL_Color c) {
    float x0 = cx - 21, y = cy;
    aaRRect(r, x0, y - 7, 10, 14, 4, c);
    roundedConvex(r, {{x0 + 7, y - 6.5f}, {x0 + 22, y - 16}, {x0 + 22, y + 16}, {x0 + 7, y + 6.5f}}, 2.8f, c);
    int waves = level < 0.02f ? 0 : level < 0.34f ? 1 : level < 0.67f ? 2 : 3;
    for (int i = 0; i < waves; i++) arcStroke(r, x0 + 18, y, 11.f + i * 8.f, -0.72f, 0.72f, 3.4f, c);
}
// onceki (dir=+1) / sonraki (dir=-1): ince cubuk + yumusak koseli ucgen. press: basma animasyonu (0..1), a: saydamlik
static void navIcon(SDL_Renderer *r, float cx, float cy, float s, int dir, float press, float a) {
    float sc = s * (1.f - 0.16f * press), u = (float)dir;
    float x = cx - u * 10.f * press;  // basinca gidecegi yone dogru kayar
    SDL_Color c = lerpc({255, 255, 255, 255}, {200, 200, 210, 255}, press);
    c.a = (Uint8)(255 * a);
    aaRRect(r, x - u * 10.5f * sc - 2.8f * sc, cy - 12.5f * sc, 5.6f * sc, 25 * sc, 2.8f * sc, c);
    float tip = x - u * 5.2f * sc, base = x + u * 11.5f * sc, h = 26 * sc;
    roundedConvex(r, {{tip, cy}, {base, cy - h / 2}, {base, cy + h / 2}}, 3.8f * sc, c);
}
// oynat/duraklat dugmesi: yumusak gradyanli daire + hale; pm: 0 oynat ucgeni .. 1 duraklat cubuklari
static void playButton(SDL_Renderer *r, float cx, float cy, float R, float pm, float press, float a) {
    float rad = R * (1.f - 0.12f * press), g = rad / 36.f;
    Uint8 A = (Uint8)(255 * a);
    aaCircle(r, cx, cy, rad + 9, {255, 255, 255, (Uint8)(22 * a)});
    SDL_Color top = lerpc({255, 255, 255, 255}, {214, 214, 226, 255}, press);
    SDL_Color bot = lerpc({226, 226, 240, 255}, {190, 190, 206, 255}, press);
    top.a = bot.a = A;
    aaRRectGrad(r, cx - rad, cy - rad, rad * 2, rad * 2, rad, top, bot);
    SDL_Color d = {22, 22, 30, 255};
    if (pm > 0.02f) {  // duraklat cubuklari
        float sc = (0.55f + 0.45f * pm) * g;
        d.a = (Uint8)(255 * pm * a);
        aaRRect(r, cx - 13 * sc, cy - 15 * sc, 10 * sc, 30 * sc, 4.5f * sc, d);
        aaRRect(r, cx + 3 * sc, cy - 15 * sc, 10 * sc, 30 * sc, 4.5f * sc, d);
    }
    if (pm < 0.98f) {  // oynat ucgeni
        float q = 1.f - pm, sc = (0.55f + 0.45f * q) * g;
        d.a = (Uint8)(255 * q * a);
        roundedConvex(r, {{cx - 8 * sc, cy - 16 * sc}, {cx - 8 * sc, cy + 16 * sc}, {cx + 17 * sc, cy}}, 4.6f * sc, d);
    }
}
// Modern ses cubugu: kalin hap sekilli iz, dolgu hafif gradyanli, ucta yumusak halkali beyaz tutamac.
// Tutulunca (k=1) kalinlasir. vert=true: dikey (ax,ay iz'in ust ucu), degilse yatay (ax,ay sol uc).
static void modernSlider(SDL_Renderer *r, bool vert, float ax, float ay, float len, float val, float k, Uint8 dim) {
    float th = 12.f + 6.f * k;
    SDL_Color bg = {255, 255, 255, (Uint8)(44 * dim / 255)};
    SDL_Color f1 = {255, 255, 255, dim}, f2 = {208, 208, 224, dim};
    SDL_Color halo = {255, 255, 255, (Uint8)((26 + 44 * k) * dim / 255)};
    float fl = len * val;
    float fe = fl < th ? th : fl;  // dolgu en az bir hap kadar
    float knob = th / 2 + 3 + 2 * k;
    if (!vert) {
        aaRRect(r, ax, ay - th / 2, len, th, th / 2.f, bg);
        aaRRectGrad(r, ax, ay - th / 2, fe, th, th / 2.f, f1, f2);
        aaCircle(r, ax + fl, ay, knob + 7, halo);
        aaCircle(r, ax + fl, ay, knob, f1);
    } else {
        aaRRect(r, ax - th / 2, ay, th, len, th / 2.f, bg);
        aaRRectGrad(r, ax - th / 2, ay + len - fe, th, fe, th / 2.f, f1, f2);
        aaCircle(r, ax, ay + len - fl, knob + 7, halo);
        aaCircle(r, ax, ay + len - fl, knob, f1);
    }
}
static bool inCircle(int x, int y, int cx, int cy, int rad) {
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= rad * rad;
}
// yuvarlak uclu kalin cizgi (onay isareti, capraz vb.)
static void capsuleLine(SDL_Renderer *r, float x0, float y0, float x1, float y1, float th, SDL_Color c) {
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < 1.f) return;
    float nx = -dy / l * th / 2, ny = dx / l * th / 2, ex = dx / l * th / 2, ey = dy / l * th / 2;
    roundedConvex(r, {{x0 - ex + nx, y0 - ey + ny}, {x1 + ex + nx, y1 + ey + ny},
                      {x1 + ex - nx, y1 + ey - ny}, {x0 - ex - nx, y0 - ey - ny}}, th / 2 * 0.9f, c);
}
static std::string fmtSpeed(int kb) {
    char b[24];
    if (kb >= 1024) snprintf(b, sizeof(b), "%.1f MB/s", kb / 1024.0);
    else snprintf(b, sizeof(b), "%d KB/s", kb);
    return b;
}

// ---------------- temalar (panelden secilir): renk paleti + hareketli arka plan efekti. Hepsi ozgun cizimdir.
struct Theme {
    SDL_Color bgTop, bgBot;  // arka plan gradyani
    SDL_Color t1, t2;        // karo gradyani (yari saydam: arka plan efekti gorunur)
    SDL_Color rim;           // karo ust kenar cizgisi
    SDL_Color accent;        // vurgu (isik halesi, kart rengi)
};
static const Theme THEMES[4] = {
    {{0, 0, 0, 255}, {0, 0, 0, 255}, {50, 50, 58, 235}, {28, 28, 34, 235}, {255, 255, 255, 40}, {74, 64, 128, 255}},       // 0 varsayilan
    {{30, 8, 66, 255}, {150, 34, 96, 255}, {124, 40, 124, 170}, {46, 12, 82, 182}, {255, 140, 215, 130}, {232, 72, 160, 255}},  // 1 neon sahil
    {{4, 10, 28, 255}, {8, 34, 44, 255}, {28, 84, 96, 150}, {8, 32, 48, 176}, {140, 255, 228, 110}, {40, 200, 160, 255}},        // 2 aurora
    {{6, 14, 46, 255}, {24, 40, 90, 255}, {38, 58, 118, 168}, {12, 22, 58, 184}, {255, 216, 124, 140}, {200, 50, 70, 255}},      // 3 yilbasi
};

static float g_fxA = 1.f;        // tema efekti saydamligi (tema degisirken solup belirir)
static double g_animT = 0.0;     // animasyon saati (sn): kare suresi toplamidir, ms yuvarlama titremesi yoktur
static inline SDL_Color FA(SDL_Color c) {
    c.a = (Uint8)(c.a * g_fxA);
    return c;
}
static void fxStars(SDL_Renderer *r, float t, int n, int maxY, SDL_Color c) {
    for (int i = 0; i < n; i++) {
        float x = (float)((i * 263 + 57) % W), y = (float)((i * 131 + 23) % maxY);
        float tw = 0.5f + 0.5f * sinf(t * 1.7f + i * 1.9f);
        SDL_Color k = c;
        k.a = (Uint8)((50 + 150 * tw) * g_fxA);
        fillCircle(r, x, y, 1.f + (i % 3 == 0), k);
    }
}

// neon sahil: ufukta batan buyuk gunes, ilerleyen neon izgara
static void fxSunset(SDL_Renderer *r, float t) {
    fxStars(r, t, 40, 330, {255, 230, 250, 255});
    roundPoly(r, 0, 300, W, 280, 0, FA({255, 90, 140, 0}), FA({255, 140, 70, 150}));  // ufuk isigi
    const float sx = 470, sy = 505;
    glow(r, sx, sy, 340, {255, 110, 150, 255}, (Uint8)(110 * g_fxA));
    aaCircle(r, sx, sy, 150, FA({255, 96, 150, 255}));
    aaCircle(r, sx, sy - 14, 128, FA({255, 170, 90, 255}));
    aaCircle(r, sx, sy - 28, 100, FA({255, 214, 110, 255}));
    const float hy = 560, vx = 640;
    roundPoly(r, 0, hy, W, H - hy, 0, FA({40, 6, 52, 235}), FA({12, 2, 24, 240}));  // zemin (gunesin alt kismini orter)
    for (int i = -9; i <= 9; i++) capsuleLine(r, vx + i * 14.f, hy, vx + i * 190.f, (float)H, 2.f, FA({255, 80, 190, 90}));
    for (int k = 0; k < 7; k++) {
        float ph = fmodf(k + t * 0.7f, 7.f) / 7.f;
        float y = hy + (H - hy) * ph * ph;
        capsuleLine(r, 0, y, (float)W, y, 2.f, FA({255, 80, 190, (Uint8)(40 + 90 * ph)}));
    }
}

// aurora: yildizli gokyuzunde dalgalanan uc renkli isik perdeleri (tek geometri cagrisi / perde)
static void fxAurora(SDL_Renderer *r, float t) {
    fxStars(r, t, 55, 380, {220, 255, 245, 255});
    static const SDL_Color cols[3] = {{60, 255, 170, 255}, {70, 190, 255, 255}, {170, 110, 255, 255}};
    const int step = 10, N = W / step + 1;
    float yt[140], ym[140], yb[140];
    Uint8 am[140];
    for (int L = 0; L < 3; L++) {
        for (int i = 0; i < N; i++) {
            float u = (float)i / (N - 1);
            float c = 210 + 55 * sinf(u * 5.f + t * 0.35f * (1 + L * 0.35f) + L * 2.1f) + 28 * sinf(u * 13.f + t * 0.8f + L);
            float hg = 140 + 50 * sinf(u * 3.3f - t * 0.5f + L * 1.3f);
            float a = 0.55f + 0.45f * sinf(u * 41.f + t * 0.9f + L * 3.f) * sinf(u * 4.f + t * 0.3f + L);
            yt[i] = c - hg;
            ym[i] = c;
            yb[i] = c + hg * 0.5f;
            am[i] = (Uint8)(120 * a * (L == 0 ? 1.f : 0.8f) * g_fxA);
        }
        const SDL_Color c = cols[L];
        auto V = [&](float x, float y, Uint8 a) {
            SDL_Vertex v;
            v.position = {x, y};
            v.color = {c.r, c.g, c.b, a};
            v.tex_coord = {0, 0};
            return v;
        };
        g_vb.clear();
        for (int i = 0; i + 1 < N; i++) {
            float x0 = (float)(i * step), x1 = (float)((i + 1) * step);
            SDL_Vertex t0 = V(x0, yt[i], 0), t1 = V(x1, yt[i + 1], 0), m0 = V(x0, ym[i], am[i]), m1 = V(x1, ym[i + 1], am[i + 1]);
            SDL_Vertex b0 = V(x0, yb[i], 0), b1 = V(x1, yb[i + 1], 0);
            g_vb.insert(g_vb.end(), {t0, t1, m0, t1, m1, m0, m0, m1, b0, m1, b1, b0});
        }
        SDL_RenderGeometry(r, nullptr, g_vb.data(), (int)g_vb.size(), nullptr, 0);
    }
}

// yilbasi: altin yildizlar, patlayan havai fisekler, yagan kar
static void fxNewYear(SDL_Renderer *r, float t) {
    fxStars(r, t, 50, 420, {255, 226, 150, 255});
    static const SDL_Color pal[4] = {{255, 214, 120, 255}, {255, 96, 116, 255}, {124, 204, 255, 255}, {176, 255, 156, 255}};
    const float period = 3.6f;
    for (int s = 0; s < 3; s++) {
        float tt = t + s * 1.2f;
        int k = (int)(tt / period);
        float age = (tt - k * period) / 1.6f;
        if (age >= 1.f) continue;
        unsigned hsh = (unsigned)k * 2654435761u + (unsigned)s * 40503u;
        float cx = 160.f + (float)((hsh >> 8) % 960), cy = 90.f + (float)((hsh >> 20) % 210);
        SDL_Color c = pal[(hsh >> 4) % 4];
        float e = 1.f - (1.f - age) * (1.f - age);
        glow(r, cx, cy, 90.f * e + 10.f, c, (Uint8)(70 * (1.f - age) * g_fxA));
        for (int j = 0; j < 20; j++) {
            float a = j * 6.2831853f / 20 + (float)(hsh & 7);
            float x = cx + cosf(a) * 120.f * e, y = cy + sinf(a) * 120.f * e + 46.f * age * age;
            SDL_Color sp = c;
            sp.a = (Uint8)(255 * (1.f - age) * g_fxA);
            aaCircle(r, x, y, 3.4f * (1.f - 0.5f * age), sp);
        }
    }
    for (int i = 0; i < 80; i++) {  // kar
        float sp = 22.f + (i % 7) * 9.f;
        float y = fmodf(i * 97.f + t * sp, H + 20.f) - 10.f;
        float x = (float)((i * 173) % W) + 18.f * sinf(t * 0.8f + i);
        fillCircle(r, x, y, 1.f + (i % 4 > 1 ? 2 : 1), FA({255, 255, 255, (Uint8)(120 + (i % 4) * 34)}));
    }
}

static void drawThemeFx(SDL_Renderer *r, int th, Uint64) {
    float t = (float)g_animT;
    if (th == 1) fxSunset(r, t);
    else if (th == 2) fxAurora(r, t);
    else if (th == 3) fxNewYear(r, t);
}

static bool inRect(int x, int y, SDL_Rect r) {
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}
static std::string fmtTime(double ms) {
    int s = (int)(ms / 1000);
    char b[16];
    snprintf(b, sizeof(b), "%d:%02d", s / 60, s % 60);
    return b;
}

// Yuvarlak kose maskesi: kosenin DISINDA kalan kismi dolduran, kenari yumusatilmis (4x4 ornekleme) beyaz
// doku. Rengi SDL_SetTextureColorMod ile arkadaki kartin rengine boyanir; 4 koseye aynalanarak konur.
static const int CORNER_R = 28;
static SDL_Texture *g_corner = nullptr;
static SDL_Texture *makeCornerTex(SDL_Renderer *r, int R) {
    std::vector<u8> px((size_t)R * R * 4);
    const int SS = 4;
    for (int j = 0; j < R; j++)
        for (int i = 0; i < R; i++) {
            int outside = 0;
            for (int sj = 0; sj < SS; sj++)
                for (int si = 0; si < SS; si++) {
                    float x = i + (si + .5f) / SS, y = j + (sj + .5f) / SS;
                    float dx = R - x, dy = R - y;  // yuvarlagin merkezi (R,R): sol ust kose icin
                    if (dx * dx + dy * dy > (float)R * R) outside++;
                }
            u8 *p = &px[((size_t)j * R + i) * 4];
            p[0] = p[1] = p[2] = 255;
            p[3] = (u8)(255 * outside / (SS * SS));
        }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, R, R);
    SDL_UpdateTexture(t, nullptr, px.data(), R * 4);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}
static void drawCorners(SDL_Renderer *r, SDL_Texture *c, int R, SDL_Rect rc, SDL_Color top, SDL_Color bot) {
    SDL_SetTextureColorMod(c, top.r, top.g, top.b);
    SDL_Rect d = {rc.x, rc.y, R, R};
    SDL_RenderCopyEx(r, c, nullptr, &d, 0, nullptr, SDL_FLIP_NONE);
    d = {rc.x + rc.w - R, rc.y, R, R};
    SDL_RenderCopyEx(r, c, nullptr, &d, 0, nullptr, SDL_FLIP_HORIZONTAL);
    SDL_SetTextureColorMod(c, bot.r, bot.g, bot.b);
    d = {rc.x, rc.y + rc.h - R, R, R};
    SDL_RenderCopyEx(r, c, nullptr, &d, 0, nullptr, SDL_FLIP_VERTICAL);
    d = {rc.x + rc.w - R, rc.y + rc.h - R, R, R};
    SDL_RenderCopyEx(r, c, nullptr, &d, 0, nullptr, (SDL_RendererFlip)(SDL_FLIP_HORIZONTAL | SDL_FLIP_VERTICAL));
}

// ------------------------------------------------------------------ yerlesim (sag kart)
static const SDL_Rect CARD = {876, 24, 380, 672};
static const SDL_Rect ARTR = {916, 50, 300, 300};
static const int SONG_Y = 362;  // sarki adi 1-2 satir; sanatci hemen altina gelir
static const int BAR_X = 916, BAR_W = 300, BAR_Y = 494, BAR_H = 6;
static const int CTRL_Y = 574, PREV_X = 976, PLAY_X = 1066, NEXT_X = 1156, PLAY_R = 36;
// Ses cubuklari: Spotify (kartin altinda, yatay) ve bilgisayar (sol kenarda, dikey)
static const int SPV_X0 = 966, SPV_X1 = 1216, SPV_Y = 654;
static const int PCV_X = 58, PCV_Y0 = 84, PCV_Y1 = 586;
// Dokunma alanlari goruntuden cok daha genis: Spotify cubugu = simgeden ucuna 70 px yuksek bant (kontrol dugmelerinin altinda),
// PC cubugu = sol seridin tamami (tuslarin hemen oncesine kadar)
static bool inSpV(int x, int y) { return x >= SPV_X0 - 76 && x <= SPV_X1 + 40 && y >= 632 && y <= 708; }
static bool inPcV(int x, int y) { return x >= 0 && x <= 96 && y >= 0 && y <= H; }
// Uygulama sesleri (PC ses cubuguna kisa dokunulunca acilir): tam ekran mikser. Her uygulama bir sutun:
// ustte logosu, ortada dikey kaydirici, altta yuzde ve hoparlor (logoya ya da hoparlore dokun: sustur)
static const SDL_Rect MIX_CLOSE = {1136, 28, 100, 60};
static const int MIX_MAX = 8, MIX_COLW = 140, MIX_GAP = 14, MIX_LOGO_Y = 112, MIX_LOGO = 108, MIX_TY0 = 268, MIX_TY1 = 540,
                 MIX_PCT_Y = 580, MIX_SPK_Y = 632, MIX_CARD_Y = 96, MIX_CARD_H = 580, MIX_NAME_Y = 242;
static int mixColX(int n, int i) {  // i. sutunun merkezi (sutunlar ekranda ortalanir)
    int total = n * MIX_COLW + (n - 1) * MIX_GAP;
    return (W - total) / 2 + i * (MIX_COLW + MIX_GAP) + MIX_COLW / 2;
}

enum { P_PREV = 100, P_PLAY, P_NEXT };

// Tam ekran "calan sarki" gorunumu (karta dokununca): solda kapak, yaninda yazilar + sozler, sagda kontroller
static const SDL_Rect FCOV = {56, 128, 360, 360};         // kapak + sure ekranda dikey ortali
static const int FB_X = 56, FB_W = 360, FB_Y = 530;       // ilerleme cubugu (kapagin altinda)
static const int FTX = 464;                                // yazi sutunu x'i (genislik LYR_W)
static const int FLY_B = 596;                              // sozler alaninin alti (ustu sarki adinin altindan baslar)
static const int FV_VX0 = 514, FV_VX1 = 1064, FV_VY = 646; // Spotify ses cubugu (yuzdesiz)
static const int FRX = 1176, FX_Y = 92, FPREV_Y = 262, FPLAY_Y = 392, FNEXT_Y = 522, FPLAY_R = 46;

// ---- sarki adi yerlesimi: once buyuk puntoyla tek satir; sigmazsa kuculterek dene (en az 22 punto);
// olmazsa iki satira bol; en son care sondaki kismi "..." ile kes.
struct TitleLayout {
    TTF_Font *font = nullptr;
    std::vector<std::string> lines;
    int skip = 0;
    TTF_Font *afont = nullptr;
    std::string artist;
};
static int textW(TTF_Font *f, const std::string &s) {
    int w = 0, h = 0;
    TTF_SizeUTF8(f, s.c_str(), &w, &h);
    return w;
}
static std::vector<std::string> wrapWords(TTF_Font *f, const std::string &s, int maxW) {
    std::vector<std::string> lines;
    std::string cur;
    size_t i = 0;
    while (i <= s.size()) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        std::string w = s.substr(i, j - i);
        i = j + 1;
        if (!w.empty()) {
            std::string trial = cur.empty() ? w : cur + " " + w;
            if (textW(f, trial) <= maxW) {
                cur = trial;
            } else {
                if (!cur.empty()) lines.push_back(cur);
                cur = w;
            }
        }
        if (j >= s.size()) break;
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}
static TitleLayout layoutTitle(const std::string &title, const std::string &artist, int maxW, int artistW = 300) {
    TitleLayout L;
    for (int k = 0; k < 5 && !L.font; k++)  // 1) tek satir, en buyuk sigan punto
        if (textW(fSongs[k], title) <= maxW) {
            L.font = fSongs[k];
            L.lines = {title};
        }
    for (int k = 2; k < 5 && !L.font; k++) {  // 2) iki satir (28, 25, 22 punto)
        auto ls = wrapWords(fSongs[k], title, maxW);
        bool ok = ls.size() <= 2;
        for (auto &l : ls)
            if (textW(fSongs[k], l) > maxW) ok = false;
        if (ok) {
            L.font = fSongs[k];
            L.lines = ls;
        }
    }
    if (!L.font) {  // 3) en kucuk puntoda iki satir, tasan kisim "..." ile
        TTF_Font *f = fSongs[4];
        auto ls = wrapWords(f, title, maxW);
        if (ls.size() > 2) {
            std::string rest = ls[1];
            for (size_t k = 2; k < ls.size(); k++) rest += " " + ls[k];
            ls.resize(2);
            ls[1] = rest;
        }
        for (auto &l : ls)
            if (textW(f, l) > maxW) l = ellipsize(f, l, maxW);
        L.font = f;
        L.lines = ls;
    }
    L.skip = TTF_FontLineSkip(L.font);
    L.afont = fArtist;
    L.artist = artist;
    if (textW(fArtist, artist) > artistW) {
        L.afont = fArtistS;
        L.artist = ellipsize(fArtistS, artist, artistW);
    }
    return L;
}

// Sozleri aciar (zlib) ve her satiri genislige gore bolup yukseklik/konum hesaplar
static const int LYR_W = 600;
static void finishLyrics(size_t compLen) {
    g_lyr.clear();
    std::vector<u8> out(262144);
    uLongf outLen = out.size();
    if (uncompress(out.data(), &outLen, g_lyrBuf.data(), (uLong)compLen) != Z_OK) return;
    std::string all((const char *)out.data(), outLen);
    size_t i = 0;
    while (i < all.size()) {
        size_t e = all.find('\n', i);
        if (e == std::string::npos) e = all.size();
        std::string ln = all.substr(i, e - i);
        i = e + 1;
        size_t bar = ln.find('|');
        if (bar == std::string::npos) continue;
        LyrLine L;
        L.ms = atof(ln.substr(0, bar).c_str());
        std::string text = ln.substr(bar + 1);
        if (!text.empty()) L.rows = wrapWords(fLyr, text, LYR_W);
        L.h = L.rows.empty() ? 40 : (int)L.rows.size() * TTF_FontLineSkip(fLyr) + 20;
        g_lyr.push_back(L);
    }
    int off = 0;
    for (auto &L : g_lyr) {
        L.off = off;
        off += L.h;
    }
}

static inline float easeOut(float t) {
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return 1.f - (1.f - t) * (1.f - t) * (1.f - t);
}
// ---------------- animasyon altyapisi: tum hareketler kare hizindan bagimsizdir (sure = gercek zaman)
static float g_dt = 1.f / 60.f;  // son karenin suresi (sn); her karenin basinda guncellenir
static inline float clamp01(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
static inline float easeIn(float t) { t = clamp01(t); return t * t * t; }
static inline float easeInOut(float t) {
    t = clamp01(t);
    return t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2;
}
// hafif tasan (yay gibi) giris egrisi
static inline float easeOutBack(float t, float s = 1.2f) {
    t = clamp01(t) - 1.f;
    return 1.f + t * t * ((s + 1.f) * t + s);
}
// Eski "v += (hedef - v) * f" (60 fps'te f) davranisinin kare hizindan bagimsiz karsiligi
static inline void smoothTo(float &v, float target, float f60) {
    v += (target - v) * (1.f - powf(1.f - f60, g_dt * 60.f));
}
// Yay: hedefe hizla ve yumusakca yaklasir; yon degisince hiz sureklidir (acilirken kapatma ziplamaz).
// z >= 1: kritik sonum (tasmaz), z < 1: az miktar tasar. w: hiz (rad/sn).
struct Spring {
    float x = 0.f, v = 0.f;
    void step(float target, float w, float z = 1.f) {
        const float dt = g_dt, d = x - target;
        if (z >= 1.f) {
            const float e = expf(-w * dt), j = v + w * d;
            x = target + (d + j * dt) * e;
            v = (v - j * w * dt) * e;
        } else {
            const float wd = w * sqrtf(1.f - z * z), e = expf(-z * w * dt), c = cosf(wd * dt), s = sinf(wd * dt);
            const float a = d, b = (v + z * w * d) / wd;
            x = target + e * (a * c + b * s);
            v = e * (-z * w * (a * c + b * s) + wd * (-a * s + b * c));
        }
    }
    void snap(float t) { x = t; v = 0.f; }
};

// Uygulama sesleri sayfasindaki bir kartin animasyon durumu (uygulama adina gore saklanir)
struct MixCard {
    Spring k;               // giris/cikis yayi (0..1, giriste hafif tasar)
    float x = 0.f;          // gosterilen yatay merkez (liste degisince yumusakca kayar)
    float dv = 0.f;         // gosterilen ses seviyesi
    float muteK = 0.f;      // susturma gecisi (0..1)
    float dragK = 0.f;      // tutma geri bildirimi (0..1)
    Uint64 goAt = 0;        // kademeli giris/cikis icin baslama ani
    Uint64 muteAt = 0;      // son sustur dokunusu (basma animasyonu)
    bool init = false, present = false;
    int idx = 0;
    AppVol app;             // son bilinen uygulama verisi (listeden cikinca solarak kaybolurken kullanilir)
};

int main(int, char **) {
    SocketInitConfig cfg = *socketGetDefaultInitConfig();
    cfg.udp_rx_buf_size = 0x20000;  // kapak/simge paketleri icin buyuk alim tamponu
    socketInitialize(&cfg);
    nxlinkStdio();  // nxlink -s ile acildiysa log bilgisayara akar
    plInitialize(PlServiceType_User);

    loadConfig();
    bool netOk = netInit();

    SDL_Init(SDL_INIT_VIDEO);
    TTF_Init();
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    SDL_Window *win = SDL_CreateWindow("Deckly", 0, 0, W, H, SDL_WINDOW_SHOWN);
    SDL_Renderer *ren =
        SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    g_corner = makeCornerTex(ren, CORNER_R);

    PlFontData fd;
    if (R_SUCCEEDED(plGetSharedFontByType(&fd, PlSharedFontType_Standard))) {
        auto open = [&](int sz) { return TTF_OpenFontRW(SDL_RWFromMem(fd.address, fd.size), 1, sz); };
        fBig = open(46);
        static const int songSizes[5] = {34, 31, 28, 25, 22};
        for (int k = 0; k < 5; k++) fSongs[k] = open(songSizes[k]);
        fArtist = open(23);
        fArtistS = open(20);
        fLyr = open(34);
        fTiny = open(17);
    }

    // PC'den duzen gelene kadar gecici 3x3
    for (int i = 0; i < 9; i++) g_macros.push_back(Macro());
    computeLayout();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    hidInitializeTouchScreen();
    timeInitialize();  // sistem saati (sag alttaki saat gostergesi)
    psmInitialize();   // pil yuzdesi ve sarj durumu

    std::vector<u32> prevFingers;
    // ses cubuklari durumu (Spotify: yatay, PC: dikey)
    bool dragSp = false, dragPc = false;
    bool pcPending = false;  // PC cubuguna basildi: henuz tik mi surukleme mi belli degil
    Uint64 pcPressAt = 0;
    int pcPressY = 0;
    bool mixOpen = false, mixDragOn = false;  // uygulama ses karti acik mi; bir kaydirici surukleniyor mu
    float mixK = 0.f;                         // acilma animasyonu
    Spring mixSp;                             // sayfa acilma yayi
    Spring pgSp;                              // sayfa noktasi (etkin nokta) yayi
    std::map<std::string, MixCard> mixCards;  // kart animasyon durumlari
    bool mixPrevOpen = false;
    Uint64 mixReqAt = 0, mixAppAt = 0;        // son APPS? istegi, son APPVOL gonderimi
    std::string mixDrag;                      // surklenen uygulama
    u32 mixDragId = 0;
    u32 dragSpId = 0, dragPcId = 0;
    float spVal = 0.5f, pcVal = 0.5f, spLast = -1.f, pcLast = -1.f;
    float spK = 0.f, pcK = 0.f, spShow = 0.f, pcShow = 0.f;
    Uint64 spSent = 0, pcSent = 0;
    TitleLayout tl, tlF;  // sarki adi/sanatci yerlesimi: ana kart / tam ekran (sarki degisince hesaplanir)
    bool fullOpen = false, lyrInit = false;  // tam ekran gorunum acik mi, sozler konumu hazir mi
    float fv = 0.f, lyrScroll = 0.f;         // acilma animasyonu (0..1), sozlerin yumusak kayma konumu
    Spring fvSp, lyrSp;                      // tam ekran acilma yayi, sozlerin kayma yayi
    Uint64 pressedAt[110] = {0};  // her dokunma noktasinin basilma ani (animasyon zarfi icin)
    // Uzun basma: uzun-eylemli tusa dokununca beklenir; 600 ms'den once birakilirsa kisa, tutulursa uzun eylem calisir
    int holdTile = -1;
    bool holdActive = false;
    int hx0 = 0, hy0 = 0, hxn = 0, hyn = 0;
    u32 holdFinger = 0;
    Uint64 holdT = 0;
    bool holdFired = false;
    const Uint64 HOLD_MS = 600;
    Uint64 lastHello = 0, textAt = 0, lastArtNonZero = 0, pendSince = 0;
    std::string dispTitle, dispArtist;  // ekranda gosterilen sarki bilgisi
    std::string shownKey;
    float tr = DEFAULT_AVG.r, tg = DEFAULT_AVG.g, tb = DEFAULT_AVG.b;  // yumusak gecisli tema rengi
    float pm = 0.f;        // oynat(0) <-> duraklat(1) gecisi
    float eqAmp = 0.f;     // ekolayzer genligi
    float dispFrac = 0.f;  // ilerleme cubugunun yumusatilmis konumu
    const SDL_Color WHITE = {255, 255, 255, 255}, GRAY = {176, 176, 188, 255};
    const SDL_Color GREEN = {29, 185, 84, 255};

    // Baglanti yokken cikan pencere: PC adresi/portu girilir ya da uygulamadan cikilir
    const SDL_Rect OV_CARD = {240, 150, 800, 420}, OV_IP = {280, 300, 480, 80}, OV_PORT = {780, 300, 220, 80},
                   OV_AUTO = {280, 420, 350, 80}, OV_EXIT = {650, 420, 350, 80};
    bool quitReq = false;
    int askReq = 0;  // 1: IP, 2: port (sistem klavyesi dongu icinde guvenli yerde acilir)
    float ovK = 0.f;
    Spring ovSp;  // baglanti penceresi acilma yayi
    Uint64 ovBlock = 0, ovPress[4] = {0, 0, 0, 0}, ovMsgAt = 0;
    std::string ovMsg;
    bool ovMsgErr = false;

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kd = padGetButtonsDown(&pad);
        if ((kd & HidNpadButton_Plus) || quitReq) break;
        if ((kd & HidNpadButton_B) && fullOpen) fullOpen = false;  // B: tam ekrandan geri
        if ((kd & HidNpadButton_B) && mixOpen) mixOpen = false;    // B: uygulama ses kartini kapat
        if (!fullOpen && g_pageCnt > 1) {  // sol/sag tetik tuslari (L/R): onceki/sonraki sayfa
            if ((kd & HidNpadButton_L) && g_pageIdx > 0) sendText("PAGE|-1");
            if ((kd & HidNpadButton_R) && g_pageIdx + 1 < g_pageCnt) sendText("PAGE|1");
        }
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
        }

        Uint64 now = SDL_GetTicks64();
        {   // kare suresi (mikrosaniye hassasiyetli): animasyonlar kare hizindan bagimsiz ilerler
            static Uint64 lastPc = 0;
            const Uint64 pc = SDL_GetPerformanceCounter();
            if (lastPc) {
                double d = (double)(pc - lastPc) / (double)SDL_GetPerformanceFrequency();
                if (d > 0.0125 && d < 0.0215) d = 1.0 / 60.0;  // vsync'e oturmus kare: olcum titremesini yut
                g_dt = (float)(d < 0.001 ? 0.001 : d > 0.05 ? 0.05 : d);
            }
            lastPc = pc;
        }
        g_animT += g_dt;
        {   // takilan kare (hitch) tespiti
            static Uint64 lastFrame = 0;
            if (lastFrame && now - lastFrame > 34) LOG("HITCH frame=%llu ms", (unsigned long long)(now - lastFrame));
            lastFrame = now;
        }
        if (now - lastHello > 1000 || (g_helloNow && now - lastHello > 80)) {  // kalp atisi: PC bu adrese cevap verir
            g_helloNow = false;
            char hb[1000];
            int o = snprintf(hb, sizeof(hb), "HELLO|%u|", g_artDone);
            int cnt = 0;
            for (auto &e : g_ico) {
                if (!e.second.tex || o > (int)sizeof(hb) - 40) continue;
                o += snprintf(hb + o, sizeof(hb) - o, cnt ? ",%u" : "%u", e.first);
                cnt++;
            }
            if (!cnt) o += snprintf(hb + o, sizeof(hb) - o, "0");
            snprintf(hb + o, sizeof(hb) - o, "|%u|%u", g_lyrDone, g_walDone);
            sendHello(hb);
            lastHello = now;
        }
        pollNet(ren);
        // Paketler okunurken g_lastRecv 'now'dan yeni olabilir: isaretsiz cikarma tasmasin
        now = SDL_GetTicks64();
        bool connected = g_lastRecv && (g_lastRecv >= now || now - g_lastRecv < 12000);
        g_linked = connected;
        const bool overlay = !connected && now > 4000;  // acilista PC'nin bulunmasi icin birkac sn beklenir
        if (mixOpen && !connected) mixOpen = false;     // baglanti koptuysa uygulama karti kapansin
        ovSp.step(overlay ? 1.f : 0.f, 13.f);
        ovSp.x = clamp01(ovSp.x);
        if (!overlay && ovSp.x < 0.004f) ovSp.snap(0.f);
        ovK = ovSp.x;
        if (overlay && ovK > 0.5f) {
            if (kd & HidNpadButton_A) askReq = 1;
            if (kd & HidNpadButton_Y) askReq = 2;
        }

        // basma animasyonu zarfi: hizli yumusak bas (90 ms), sonra yavasca birak
        auto env = [&](int id) -> float {
            Uint64 s = pressedAt[id];
            if (!s || now < s) return 0.f;
            float t = (float)(now - s);
            if (t < 90.f) return easeOut(t / 90.f);
            return expf(-(t - 90.f) / 130.f);
        };

        // ---------------- dokunma
        auto togglePlay = [&]() {
            sendText("SPOTIFY_PLAY_PAUSE");
            double pos = g_np.posMs + (g_np.playing ? (double)(now - g_np.stamp) : 0);
            g_np.playing = !g_np.playing;  // iyimser guncelleme
            g_np.posMs = pos;
            g_np.stamp = now;
            g_lockUntil = now + 1300;  // PC'den gelen eski durum simgeyi geri cevirmesin
            pressedAt[P_PLAY] = now;
        };
        auto navTrack = [&](int dir) {  // +1 onceki, -1 sonraki
            sendText(dir > 0 ? "SPOTIFY_PREV" : "SPOTIFY_NEXT");
            pressedAt[dir > 0 ? P_PREV : P_NEXT] = now;
            g_navAt = now;
            g_navDir = dir;
        };
        auto seekTo = [&](double f) {
            f = f < 0 ? 0 : f > 1 ? 1 : f;
            char m[32];
            snprintf(m, sizeof(m), "SEEK|%.4f", f);
            sendText(m);
            g_np.posMs = f * g_np.durMs;
            g_np.stamp = now;
            g_lockUntil = now + 1300;
        };
        HidTouchScreenState ts = {0};
        std::vector<u32> cur;
        bool gotTouch = hidGetTouchScreenStates(&ts, 1) && ts.count > 0;
        if (mixOpen) {  // uygulama ses karti acikken dokunmalar yalnizca ona gider
            for (s32 i = 0; i < ts.count; i++) cur.push_back(ts.touches[i].finger_id);
            for (s32 i = 0; i < ts.count && mixOpen; i++) {
                u32 id = ts.touches[i].finger_id;
                int x = (int)ts.touches[i].x, y = (int)ts.touches[i].y;
                bool isNew = true;
                for (u32 p : prevFingers)
                    if (p == id) isNew = false;
                if (!isNew) continue;
                if (inRect(x, y, MIX_CLOSE)) {  // kapat
                    mixOpen = false;
                    break;
                }
                const int nA = std::min((int)g_apps.size(), MIX_MAX);
                for (int r = 0; r < nA; r++) {
                    AppVol &a = g_apps[r];
                    int cx = mixColX(nA, r);
                    bool onLogo = abs(x - cx) <= MIX_LOGO / 2 + 8 && y >= MIX_LOGO_Y - 8 && y <= MIX_LOGO_Y + MIX_LOGO + 8;
                    bool onSpk = abs(x - cx) <= MIX_COLW / 2 && abs(y - MIX_SPK_Y) <= 34;  // susturma dugmesi (genis)
                    if (onLogo || onSpk) {  // logo ya da susturma dugmesi: sustur / ac
                        a.mute = !a.mute;
                        mixCards[a.name].muteAt = now;  // basma animasyonu
                        a.lockUntil = now + 1500;
                        char m[96];
                        snprintf(m, sizeof(m), "APPMUTE|%s|%d", a.name.c_str(), a.mute ? 1 : 0);
                        sendText(m);
                        break;
                    }
                    if (abs(x - cx) <= MIX_COLW / 2 + MIX_GAP / 2 && y >= MIX_NAME_Y - 6 && y <= MIX_PCT_Y + 20) {  // dikey kaydirici: kartin orta bolumunun tamami
                        mixDrag = a.name;
                        mixDragId = id;
                        mixDragOn = true;
                        break;
                    }
                }
            }
            if (mixDragOn) {  // kaydirici parmagi takip et
                bool held = false;
                for (s32 i = 0; i < ts.count; i++) {
                    if (ts.touches[i].finger_id != mixDragId) continue;
                    held = true;
                    if (AppVol *a = findApp(mixDrag)) {
                        float v = (float)(MIX_TY1 - (int)ts.touches[i].y) / (MIX_TY1 - MIX_TY0);  // yukari = yuksek ses
                        a->vol = v < 0 ? 0 : v > 1 ? 1 : v;
                        a->lockUntil = now + 1200;
                        if (now - mixAppAt > 60) {
                            char m[96];
                            snprintf(m, sizeof(m), "APPVOL|%s|%d", a->name.c_str(), (int)(a->vol * 1000 + 0.5f));
                            sendText(m);
                            mixAppAt = now;
                        }
                    }
                }
                if (!held) {  // parmak kalktı: son degeri gonder
                    mixDragOn = false;
                    if (AppVol *a = findApp(mixDrag)) {
                        char m[96];
                        snprintf(m, sizeof(m), "APPVOL|%s|%d", a->name.c_str(), (int)(a->vol * 1000 + 0.5f));
                        sendText(m);
                    }
                }
            }
            if (mixOpen && now - mixReqAt > 900) {  // liste ve seviyeler PC'den yenilensin
                sendText("APPS?");
                mixReqAt = now;
            }
            gotTouch = false;
        }
        if (gotTouch) {
            for (s32 i = 0; i < ts.count; i++) {
                u32 id = ts.touches[i].finger_id;
                cur.push_back(id);
                bool isNew = true;
                for (u32 p : prevFingers)
                    if (p == id) isNew = false;
                if (!isNew) continue;
                int x = (int)ts.touches[i].x, y = (int)ts.touches[i].y;

                if (overlay && ovK > 0.5f) {  // baglanti penceresi acikken yalnizca onun dugmeleri calisir
                    if (now < ovBlock) continue;
                    if (inRect(x, y, OV_IP)) {
                        askReq = 1;
                        ovPress[0] = now;
                    } else if (inRect(x, y, OV_PORT)) {
                        askReq = 2;
                        ovPress[1] = now;
                    } else if (inRect(x, y, OV_AUTO)) {
                        ovPress[2] = now;
                        g_ip.clear();
                        g_cfgIp.clear();
                        applyAddr();
                        saveConfig();
                        ovMsg = L("Otomatik aramaya donuldu", "Back to automatic search", "Zurück zur automatischen Suche",
                                  "Procura automática ativada", "Busca automática ativada");
                        ovMsgErr = false;
                        ovMsgAt = now;
                    } else if (inRect(x, y, OV_EXIT)) {
                        ovPress[3] = now;
                        quitReq = true;
                    }
                    continue;
                }
                if (fullOpen) {  // tam ekran "calan sarki" gorunumu: yalnizca kendi dokunma alanlari
                    if (x >= FV_VX0 - 76 && x <= FV_VX1 + 56 && y >= FV_VY - 58 && y <= H) {  // genis dokunma bandi
                        dragSp = true;
                        dragSpId = id;
                    } else if (inCircle(x, y, FRX, FX_Y, 56)) {
                        fullOpen = false;
                    } else if (inCircle(x, y, FRX, FPLAY_Y, FPLAY_R + 24)) {
                        togglePlay();
                    } else if (inCircle(x, y, FRX, FPREV_Y, 64)) {
                        navTrack(+1);
                    } else if (inCircle(x, y, FRX, FNEXT_Y, 64)) {
                        navTrack(-1);
                    } else if (y >= FB_Y - 30 && y <= FB_Y + 36 && x >= FB_X - 12 && x <= FB_X + FB_W + 12 &&
                               g_np.durMs > 0) {
                        seekTo((double)(x - FB_X) / FB_W);
                    }
                    continue;
                }
                if (inSpV(x, y)) {  // Spotify ses cubugu: parmak tutulup surulebilir
                    dragSp = true;
                    dragSpId = id;
                } else if (inPcV(x, y)) {  // bilgisayar ses cubugu
                    dragPc = true;
                    dragPcId = id;
                    pcPending = true;
                    pcPressAt = now;
                    pcPressY = y;
                } else if (inRect(x, y, {CARD.x, ARTR.y, CARD.w, BAR_Y - 30 - ARTR.y})) {
                    fullOpen = true;  // kapak / sarki adi uzerine basinca tam ekran gorunum
                } else if (inCircle(x, y, PLAY_X, CTRL_Y, PLAY_R + 18)) {
                    sendText("SPOTIFY_PLAY_PAUSE");
                    double pos = g_np.posMs + (g_np.playing ? (double)(now - g_np.stamp) : 0);
                    g_np.playing = !g_np.playing;  // iyimser guncelleme
                    g_np.posMs = pos;
                    g_np.stamp = now;
                    g_lockUntil = now + 1300;  // PC'den gelen eski durum simgeyi geri cevirmesin
                    pressedAt[P_PLAY] = now;
                } else if (inCircle(x, y, PREV_X, CTRL_Y, 50)) {
                    sendText("SPOTIFY_PREV");
                    pressedAt[P_PREV] = now;
                    g_navAt = now;
                    g_navDir = +1;
                } else if (inCircle(x, y, NEXT_X, CTRL_Y, 50)) {
                    sendText("SPOTIFY_NEXT");
                    pressedAt[P_NEXT] = now;
                    g_navAt = now;
                    g_navDir = -1;
                } else if (y >= BAR_Y - 26 && y <= BAR_Y + BAR_H + 26 && x >= BAR_X - 10 &&
                           x <= BAR_X + BAR_W + 10 && g_np.durMs > 0) {
                    double f = (double)(x - BAR_X) / BAR_W;
                    f = f < 0 ? 0 : f > 1 ? 1 : f;
                    char m[32];
                    snprintf(m, sizeof(m), "SEEK|%.4f", f);
                    sendText(m);
                    g_np.posMs = f * g_np.durMs;
                    g_np.stamp = now;
                    g_lockUntil = now + 1300;
                } else {
                    // Birden fazla sayfa varsa tus, parmak kalkinca (kaydirma degilse) basilmis sayilir;
                    // uzun-eylemli tuslar da boyle calisir. Tek sayfada kisa basma aninda gider.
                    bool defer = g_pageCnt > 1;
                    bool hit = false;
                    for (int b = 0; b < (int)g_macros.size(); b++) {
                        if (inRect(x, y, g_macros[b].rect)) {
                            hit = true;
                            pressedAt[b] = now;
                            if (g_macros[b].lng || defer) {
                                holdActive = true;
                                holdTile = b;
                                holdFinger = id;
                                holdT = now;
                                holdFired = false;
                                hx0 = hxn = x;
                                hy0 = hyn = y;
                            } else {
                                char cmd[16];
                                snprintf(cmd, sizeof(cmd), "BTN_%02d", b + 1);
                                sendText(cmd);
                            }
                            break;
                        }
                    }
                    if (!hit && defer && x < 868) {  // bos alandan baslayan kaydirma
                        holdActive = true;
                        holdTile = -1;
                        holdFinger = id;
                        holdT = now;
                        holdFired = false;
                        hx0 = hxn = x;
                        hy0 = hyn = y;
                    }
                }
            }
        }
        prevFingers = cur;

        if (askReq) {  // sistem klavyesi: IP (1) ya da port (2)
            int which = askReq;
            askReq = 0;
            char out[64] = {0};
            std::string okMsg;
            if (which == 1) {
                if (askText(L("PC IP adresi", "PC IP address", "PC-IP-Adresse", "Endereço IP do PC", "Endereço IP do PC"),
                            g_cfgIp.c_str(), "192.168.1.50", 15, true, out, sizeof(out))) {
                    in_addr tmp;
                    if (inet_pton(AF_INET, out, &tmp) == 1) {
                        g_ip = g_cfgIp = out;
                        applyAddr();
                        saveConfig();
                        ovMsg = std::string(L("Kaydedildi: ", "Saved: ", "Gespeichert: ", "Guardado: ", "Salvo: ")) + g_ip + ":" +
                                std::to_string(g_port);
                        ovMsgErr = false;
                    } else {
                        ovMsg = L("Gecersiz IP adresi (ornek: 192.168.1.50)", "Invalid IP address (e.g. 192.168.1.50)",
                                  "Ungültige IP-Adresse (z. B. 192.168.1.50)", "Endereço IP inválido (ex.: 192.168.1.50)",
                                  "Endereço IP inválido (ex.: 192.168.1.50)");
                        ovMsgErr = true;
                    }
                    ovMsgAt = SDL_GetTicks64();
                }
            } else {
                char init[8];
                snprintf(init, sizeof(init), "%d", g_cfgPort);
                if (askText("Port", init, "5005", 5, false, out, sizeof(out))) {
                    int p = atoi(out);
                    if (p > 0 && p < 65536) {
                        g_port = g_cfgPort = p;
                        applyAddr();
                        saveConfig();
                        ovMsg = std::string(L("Kaydedildi: port ", "Saved: port ", "Gespeichert: Port ", "Guardado: porta ", "Salvo: porta ")) +
                                std::to_string(p);
                        ovMsgErr = false;
                    } else {
                        ovMsg = L("Gecersiz port (1-65535)", "Invalid port (1-65535)", "Ungültiger Port (1-65535)",
                                  "Porta inválida (1-65535)", "Porta inválida (1-65535)");
                        ovMsgErr = true;
                    }
                    ovMsgAt = SDL_GetTicks64();
                }
            }
            ovBlock = SDL_GetTicks64() + 600;  // klavyeden donerken kalan dokunus yanlislikla dugmeye basmasin
        }

        if (holdActive) {  // uzun basma + sayfa kaydirma takibi
            bool down = false;
            for (s32 i = 0; i < ts.count; i++)
                if (ts.touches[i].finger_id == holdFinger) {
                    down = true;
                    hxn = (int)ts.touches[i].x;
                    hyn = (int)ts.touches[i].y;
                }
            if (holdTile >= (int)g_macros.size()) holdTile = -1;  // duzen degisti
            int dx = hxn - hx0, dy = hyn - hy0;
            bool still = abs(dx) < 45 && abs(dy) < 45;
            char cmd[32];
            if (down) {
                if (!holdFired && g_pageCnt > 1 && abs(dx) > 90 && abs(dx) * 2 > abs(dy) * 3) {
                    int dir = dx < 0 ? +1 : -1;  // sola kaydir: sonraki sayfa
                    if (g_pageIdx + dir >= 0 && g_pageIdx + dir < g_pageCnt) sendText(dir > 0 ? "PAGE|1" : "PAGE|-1");
                    holdFired = true;
                } else if (!holdFired && holdTile >= 0 && g_macros[holdTile].lng && still && now - holdT >= HOLD_MS) {
                    snprintf(cmd, sizeof(cmd), "BTN_%02d_L", holdTile + 1);
                    sendText(cmd);
                    holdFired = true;
                    pressedAt[holdTile] = now;
                }
            } else {
                if (!holdFired && holdTile >= 0 && still) {
                    snprintf(cmd, sizeof(cmd), "BTN_%02d", holdTile + 1);
                    sendText(cmd);
                }
                holdActive = false;
                holdTile = -1;
            }
        }

        // ---------------- ses cubuklari: surukleme (parmak bu karede de basili mi?)
        {
            auto touchPos = [&](u32 fid, int &tx, int &ty) {
                for (s32 i = 0; i < ts.count; i++)
                    if (ts.touches[i].finger_id == fid) {
                        tx = (int)ts.touches[i].x;
                        ty = (int)ts.touches[i].y;
                        return true;
                    }
                return false;
            };
            auto sendVol = [&](const char *cmd, float v) {
                char m[40];
                snprintf(m, sizeof(m), "%s|%.3f", cmd, v);
                sendText(m);
            };
            int tx = 0, ty2 = 0;
            if (dragSp) {
                if (touchPos(dragSpId, tx, ty2)) {
                    int vx0 = fullOpen ? FV_VX0 : SPV_X0, vx1 = fullOpen ? FV_VX1 : SPV_X1;
                    float v = (float)(tx - vx0) / (vx1 - vx0);
                    spVal = v < 0 ? 0 : v > 1 ? 1 : v;
                    g_spLock = now + 1500;
                    if (now - spSent > 60 && fabsf(spVal - spLast) > 0.004f) {
                        sendVol("SPVOL", spVal);
                        spSent = now;
                        spLast = spVal;
                    }
                } else {
                    dragSp = false;
                    sendVol("SPVOL", spVal);  // birakilan son deger
                    spLast = spVal;
                    g_spLock = now + 1500;
                }
            }
            if (dragPc) {
                if (touchPos(dragPcId, tx, ty2)) {
                    if (pcPending && (abs(ty2 - pcPressY) >= 14 || now - pcPressAt >= 400)) pcPending = false;
                    if (!pcPending) {  // kisa dokunma (tik) ise ses degismez; surukleme baslayinca degisir
                        float v = (float)(PCV_Y1 - ty2) / (PCV_Y1 - PCV_Y0);
                        pcVal = v < 0 ? 0 : v > 1 ? 1 : v;
                        g_pcLock = now + 1500;
                        if (now - pcSent > 60 && fabsf(pcVal - pcLast) > 0.004f) {
                            sendVol("PCVOL", pcVal);
                            pcSent = now;
                            pcLast = pcVal;
                        }
                    }
                } else {
                    dragPc = false;
                    if (pcPending) {  // tik: uygulama ses karti acilir
                        pcPending = false;
                        mixOpen = true;
                        mixReqAt = 0;
                    } else {
                        sendVol("PCVOL", pcVal);
                        pcLast = pcVal;
                        g_pcLock = now + 1500;
                    }
                }
            }
            // surukleme yokken PC'nin bildirdigi gercek seviyeye yumusakca yaklas
            if (!dragSp && now >= g_spLock && g_spVol >= 0) smoothTo(spVal, g_spVol, 0.3f);
            if (!dragPc && now >= g_pcLock && g_pcVol >= 0) smoothTo(pcVal, g_pcVol, 0.3f);
            smoothTo(spK, dragSp ? 1.f : 0.f, 0.3f);
            smoothTo(pcK, dragPc ? 1.f : 0.f, 0.3f);
            // yuzde baloncugu: surukleme sirasinda ve biraz sonrasina kadar gorunur
            smoothTo(spShow, dragSp || now < g_spLock ? 1.f : 0.f, 0.25f);
            smoothTo(pcShow, dragPc || now < g_pcLock ? 1.f : 0.f, 0.25f);
        }

        // ---------------- tema rengi (kapaktan), yumusak gecis
        // artId kisa sureligine 0 gelirse (sarki gecisi) kapagi/rengi hemen birakma
        if (g_np.artId != 0) lastArtNonZero = now;
        bool artActive = g_artTex && (now - lastArtNonZero < 2000);
        const Theme &TT = THEMES[g_theme];  // secili temanin hedef renkleri (asagida yumusak gecisle uygulanir)
        SDL_Color target = artActive ? g_avg
                           : g_theme ? SDL_Color{(Uint8)(TT.accent.r * 0.55f), (Uint8)(TT.accent.g * 0.55f), (Uint8)(TT.accent.b * 0.55f), 255}
                                     : DEFAULT_AVG;
        smoothTo(tr, target.r, 0.07f);
        smoothTo(tg, target.g, 0.07f);
        smoothTo(tb, target.b, 0.07f);
        float mx = fmaxf(tr, fmaxf(tg, tb));
        float kk = mx > 150.f ? 150.f / mx : 1.f;  // cok acik kapaklarda yazi okunurlugu
        SDL_Color tint = {(Uint8)(tr * kk), (Uint8)(tg * kk), (Uint8)(tb * kk), 255};
        const SDL_Color BASE = {10, 10, 14, 255};

        // Tema renkleri: tema degisince renkler ani degil, yumusak gecerek degisir
        static float thF[9][4];
        static bool thInit = false;
        Theme TH;
        SDL_Color mixFillT;
        float glowA1, glowA2;
        {
            SDL_Color tg9[7] = {g_theme ? TT.bgTop : lerpc(BASE, tint, 0.30f), g_theme ? TT.bgBot : BASE, TT.t1, TT.t2, TT.rim,
                                g_theme ? TT.accent : tint,
                                g_theme ? lighten(TT.accent, 0.25f) : SDL_Color{91, 140, 255, 255}};
            const float gt[2] = {g_theme ? 40.f : 70.f, g_theme ? 30.f : 55.f};
            for (int i = 0; i < 7; i++) {
                const float v[4] = {(float)tg9[i].r, (float)tg9[i].g, (float)tg9[i].b, (float)tg9[i].a};
                for (int c = 0; c < 4; c++) {
                    if (!thInit) thF[i][c] = v[c];
                    else smoothTo(thF[i][c], v[c], 0.11f);
                }
            }
            for (int i = 0; i < 2; i++) {
                if (!thInit) thF[7][i] = gt[i];
                else smoothTo(thF[7][i], gt[i], 0.11f);
            }
            thInit = true;
            auto col = [&](int i) {
                return SDL_Color{(Uint8)(thF[i][0] + 0.5f), (Uint8)(thF[i][1] + 0.5f), (Uint8)(thF[i][2] + 0.5f), (Uint8)(thF[i][3] + 0.5f)};
            };
            TH.bgTop = col(0);
            TH.bgBot = col(1);
            TH.t1 = col(2);
            TH.t2 = col(3);
            TH.rim = col(4);
            TH.accent = col(5);
            mixFillT = col(6);
            glowA1 = thF[7][0];
            glowA2 = thF[7][1];
        }

        // ---------------- cizim: arka plan
        const SDL_Color thTop = TH.bgTop;
        const SDL_Color thBot = TH.bgBot;
        roundPoly(ren, 0, 0, W, H, 0, thTop, thBot);
        if (g_walTex) {  // duvar kagidi: arka planin ustune; yazilarin okunmasi icin hafif karartma
            SDL_RenderCopy(ren, g_walTex, nullptr, nullptr);
            fillRoundRect(ren, 0, 0, W, H, 0, {6, 6, 10, 120});
        }
        {   // tema efekti: tema degisince eskisi solar, yenisi yavasca belirir
            static int fxTheme = 0;
            static float fxA = 0.f;
            smoothTo(fxA, g_theme == fxTheme ? 1.f : 0.f, 0.16f);
            if (g_theme != fxTheme && fxA < 0.05f) fxTheme = g_theme;
            if (fxTheme && fxA > 0.004f) {
                g_fxA = fxA;
                drawThemeFx(ren, fxTheme, now);
                g_fxA = 1.f;
            }
        }
        const SDL_Color gcol = TH.accent;
        glow(ren, 120, 700, 520, gcol, (Uint8)(glowA1 + 0.5f));
        glow(ren, 1000, 60, 420, lerpc(gcol, WHITE, 0.15f), (Uint8)(glowA2 + 0.5f));

        // ---------------- sol: logo karolari (notr renk)
        for (int i = 0; i < (int)g_macros.size(); i++) {
            Macro &m = g_macros[i];
            float p = env(i);
            SDL_FRect rc = {(float)m.rect.x, (float)m.rect.y, (float)m.rect.w, (float)m.rect.h};
            if (g_pageAt && now >= g_pageAt && now - g_pageAt < 460) {  // yeni sayfa yandan kayarak girer: sutunlar farkli mesafeden, hafif tasarak oturur
                float tp = (float)(now - g_pageAt) / 440.f;
                rc.x += g_pageDir * (1.f - easeOutBack(tp, 0.8f)) * 240.f * (1.f + 0.16f * (float)(i % 3));
            }
            float shrink = rc.w * 0.085f * p;  // basinca yumusakca kuculur
            rc.x += shrink; rc.y += shrink; rc.w -= 2 * shrink; rc.h -= 2 * shrink;
            SDL_Color t1 = lighten(TH.t1, 0.16f * p);
            SDL_Color t2 = lighten(TH.t2, 0.16f * p);
            roundPoly(ren, rc.x, rc.y, rc.w, rc.h, 38, t1, t2);
            fillRoundRect(ren, rc.x + 26, rc.y + 3, rc.w - 52, 2, 1, TH.rim);
            const float cx = rc.x + rc.w / 2, cy = rc.y + rc.h / 2;
            SDL_Texture *itex = nullptr;
            if (m.iconId) {
                auto it = g_ico.find(m.iconId);
                if (it != g_ico.end() && it->second.tex) {
                    itex = it->second.tex;
                    it->second.used = now;
                }
            }
            static float offA[10] = {0};  // kapali durumuna yumusak gecis (0..1)
            float &oa = offA[i % 10];
            smoothTo(oa, m.off ? 1.f : 0.f, 0.25f);
            const bool hasLabel = !m.label.empty() && m.widget == 0;
            if (m.widget) {  // sistem gostergesi: halka + deger
                SDL_Color ink = {255, 255, 255, 255};
                std::string cap, big, sub;
                float pct = 0;
                bool ring = true;
                switch (m.widget) {
                    case 1: cap = "CPU"; pct = g_sys.cpu / 100.f; big = std::to_string(g_sys.cpu) + "%"; break;
                    case 2: cap = "RAM"; pct = g_sys.ram / 100.f; big = std::to_string(g_sys.ram) + "%"; break;
                    case 3:
                        cap = "GPU"; pct = g_sys.gpu / 100.f; big = std::to_string(g_sys.gpu) + "%";
                        if (g_sys.gtemp > 0) sub = std::to_string(g_sys.gtemp) + " C";
                        break;
                    case 4:
                        cap = L("AG", "NET", "NETZ", "REDE", "REDE"); ring = false; big = fmtSpeed(g_sys.down); sub = std::string(L("yukle ", "up ", "hoch ", "env. ", "env. ")) + fmtSpeed(g_sys.up);
                        break;
                    default:
                        cap = L("PIL", "BATT", "AKKU", "BAT", "BAT"); pct = g_sys.batt < 0 ? 0 : g_sys.batt / 100.f;
                        big = g_sys.batt < 0 ? "AC" : std::to_string(g_sys.batt) + "%";
                        if (g_sys.batt >= 0 && g_sys.plug) sub = L("sarjda", "charging", "lädt", "a carregar", "carregando");
                        break;
                }
                if (!m.label.empty()) cap = m.label;
                if (!g_sys.ok) big = "--";
                bool bad = m.widget == 5 ? pct < 0.2f : pct > 0.85f;
                bool mid = m.widget == 5 ? pct < 0.4f : pct > 0.6f;
                SDL_Color col = bad ? SDL_Color{239, 68, 68, 255} : mid ? SDL_Color{245, 158, 11, 255} : SDL_Color{34, 197, 94, 255};
                drawText(ren, fTiny, cap, {170, 175, 190, 255}, cx, rc.y + (int)(rc.h * 0.13f), 1, true);
                if (ring) {
                    float rad = rc.w * 0.28f;
                    arcStroke(ren, (float)cx, (float)cy + 4, rad, 0, 6.2831f, 9.f, {255, 255, 255, 30});
                    if (pct > 0.01f)
                        arcStroke(ren, (float)cx, (float)cy + 4, rad, -1.5708f, -1.5708f + 6.2831f * (pct > 1 ? 1 : pct), 9.f, col);
                    drawText(ren, fArtist, big, ink, cx, cy + 4, 1, true);
                } else {
                    drawText(ren, fArtist, big, ink, cx, cy - 4, 1, true);
                }
                if (!sub.empty()) drawText(ren, fTiny, sub, {170, 175, 190, 255}, cx, rc.y + (int)(rc.h * 0.87f), 1, true);
            } else
            // Simge degisirken (yeni simge geliyorsa) eskisi gorunmeye devam eder: numara/bos kare flasi olmaz
            if (itex) {
                const float sz = rc.w * (m.fold ? (hasLabel ? 66 : 80) : (hasLabel ? 50 : 60)) / 100.f;
                const float icy = cy - (hasLabel ? rc.h * (m.fold ? 6 : 8) / 100.f : 0.f);
                SDL_FRect d = {cx - sz / 2, icy - sz / 2, sz, sz};
                Uint8 g = (Uint8)(255 - 125 * oa);
                SDL_SetTextureColorMod(itex, g, g, g);
                SDL_SetTextureAlphaMod(itex, (Uint8)(255 - 90 * oa));
                SDL_RenderCopyF(ren, itex, nullptr, &d);
                SDL_SetTextureColorMod(itex, 255, 255, 255);
                SDL_SetTextureAlphaMod(itex, 255);
                if (oa > 0.02f) {  // kirmizi capraz cizgi (beyaz konturlu), simgenin sol-ust -> sag-alt
                    float hx = sz * 0.5f * 0.80f * 0.62f;
                    capsuleLine(ren, cx - hx, icy - hx, cx + hx, icy + hx, sz * 0.115f, {255, 255, 255, (Uint8)(235 * oa)});
                    capsuleLine(ren, cx - hx, icy - hx, cx + hx, icy + hx, sz * 0.07f, {239, 68, 68, (Uint8)(255 * oa)});
                }
            } else if (!m.widget) {
                drawText(ren, fBig, std::to_string(i + 1), {255, 255, 255, 70}, cx, cy, 1, true);
            }
            if (hasLabel)  // simgenin altinda kucuk yazi
                drawText(ren, fTiny, ellipsize(fTiny, m.label, rc.w - 28), {215, 218, 228, 255}, cx,
                         rc.y + (int)(rc.h * 0.80f), 1, true);

            // durum noktasi: kayit/yayin = nabiz atan kirmizi, secili sahne = yesil
            static float actA[10] = {0};
            float &aa_ = actA[i % 10];
            smoothTo(aa_, (m.act || m.on) ? 1.f : 0.f, 0.2f);
            if (aa_ > 0.02f) {
                float pulse = m.act ? 0.65f + 0.35f * sinf((float)g_animT * 7.f) : 1.f;
                SDL_Color dc = (m.act ? SDL_Color{239, 68, 68, 255} : SDL_Color{34, 197, 94, 255});
                dc.a = (Uint8)(255 * aa_ * pulse);
                aaCircle(ren, (float)(rc.x + rc.w - 30), (float)(rc.y + 30), 15.f * (0.8f + 0.2f * aa_), {255, 255, 255, (Uint8)(60 * aa_)});
                aaCircle(ren, (float)(rc.x + rc.w - 30), (float)(rc.y + 30), 10.f, dc);
            }

            // eylem sonucu: basarili = yesil onay, basarisiz = kirmizi carpi (kisa sure)
            if (i < 10 && g_flashAt[i] && now - g_flashAt[i] < 900 && now >= g_flashAt[i]) {
                float t = (float)(now - g_flashAt[i]) / 900.f;
                float a = t < 0.15f ? t / 0.15f : 1.f - (t - 0.15f) / 0.85f;
                SDL_Color fc = g_flashOk[i] ? SDL_Color{34, 197, 94, 255} : SDL_Color{239, 68, 68, 255};
                roundPoly(ren, rc.x, rc.y, rc.w, rc.h, 38, {fc.r, fc.g, fc.b, (Uint8)(150 * a)}, {fc.r, fc.g, fc.b, (Uint8)(110 * a)});
                float s = rc.w * 0.26f;
                SDL_Color wc = {255, 255, 255, (Uint8)(255 * a)};
                if (g_flashOk[i]) {
                    capsuleLine(ren, cx - s * 0.55f, cy + s * 0.05f, cx - s * 0.12f, cy + s * 0.48f, rc.w * 0.075f, wc);
                    capsuleLine(ren, cx - s * 0.12f, cy + s * 0.48f, cx + s * 0.62f, cy - s * 0.42f, rc.w * 0.075f, wc);
                } else {
                    capsuleLine(ren, cx - s * 0.5f, cy - s * 0.5f, cx + s * 0.5f, cy + s * 0.5f, rc.w * 0.075f, wc);
                    capsuleLine(ren, cx + s * 0.5f, cy - s * 0.5f, cx - s * 0.5f, cy + s * 0.5f, rc.w * 0.075f, wc);
                }
            }

            // uzun basma ilerlemesi: parmak tutulurken tusun etrafinda dolan halka
            if (holdActive && holdTile == i && m.lng && !holdFired && abs(hxn - hx0) < 45 && abs(hyn - hy0) < 45 && now - holdT > 120) {
                float f = (float)(now - holdT) / (float)HOLD_MS;
                arcStroke(ren, (float)cx, (float)cy, rc.w * 0.42f, -1.5708f, -1.5708f + 6.2831f * (f > 1 ? 1 : f), 7.f, {91, 140, 255, 255});
            }
        }

        // sayfa noktalari (birden fazla sayfa varsa): etkin sayfa buyuk ve beyaz
        if (g_pageCnt > 1) {
            float sp = 22.f, x0 = 100 + 752 / 2.f - sp * (g_pageCnt - 1) / 2.f;
            pgSp.step((float)g_pageIdx, 15.f, 0.8f);  // etkin nokta yayla kayar, giderken hafif uzar
            if (pgSp.x < -0.5f || pgSp.x > g_pageCnt - 0.5f) pgSp.snap((float)g_pageIdx);
            for (int k = 0; k < g_pageCnt; k++) aaCircle(ren, x0 + sp * k, 708.f, 4.f, {255, 255, 255, 70});
            {
                const float stretch = 11.f + 10.f * clamp01(fabsf(pgSp.v) / 4.f);
                aaRRect(ren, x0 + sp * pgSp.x - stretch / 2, 708.f - 5.5f, stretch, 11.f, 5.5f, {255, 255, 255, 235});
            }
        }

        // ---------------- sag: calan kart
        // Kart opak: kapagin yuvarlak kose maskeleri kartla birebir ayni renkte olabilsin
        SDL_Color cardTop = lerpc({26, 26, 34, 255}, tint, 0.55f);
        cardTop.a = 255;
        SDL_Color cardBot = lerpc({14, 14, 20, 255}, tint, 0.16f);
        cardBot.a = 255;
        roundPoly(ren, CARD.x, CARD.y, CARD.w, CARD.h, 40, cardTop, cardBot);

        // kapak: eski kapak bir yana kayarken yeni kapak diger taraftan girer (yumusak ivmeli)
        SDL_Color phTop = lighten(tint, 0.25f), phBot = lerpc(tint, BASE, 0.5f);
        {   // kapak alani durum degisimlerini kaydet
            static int lastMode = -1;
            int mode = !artActive ? 0 : (now - g_artChangeAt < 520 ? 1 : 2);  // 0 yer tutucu, 1 gecis, 2 sabit
            if (mode != lastMode) {
                LOG("ARTMODE %s (artActive=%d artTex=%d prev=%d lastNonZeroAgo=%llu)",
                    mode == 0 ? "PLACEHOLDER" : mode == 1 ? "TRANSITION" : "STILL", artActive, g_artTex ? 1 : 0,
                    g_artPrev ? 1 : 0, (unsigned long long)(now - lastArtNonZero));
                lastMode = mode;
            }
        }
        if (artActive) {
            float t = (float)(now - g_artChangeAt) / 520.f;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            float f = t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2;  // easeInOutCubic
            // Kapak yalnizca SDL_RenderCopy + kirpma ile cizilir (dokulu geometri bu ekranda
            // yanip sonmeye yol aciyordu). Yuvarlak koseler, uste konan hazir maskelerle verilir.
            if (f < 1.f && !g_artPrev) roundPoly(ren, ARTR.x, ARTR.y, ARTR.w, ARTR.h, 28, phTop, phBot);
            SDL_Rect fr = {ARTR.x, ARTR.y, ARTR.w, ARTR.h};
            SDL_RenderSetClipRect(ren, &fr);
            if (f >= 1.f) {
                SDL_RenderCopy(ren, g_artTex, nullptr, &fr);
            } else {
                SDL_Rect a = fr, b = fr;
                a.x = (int)(ARTR.x + g_artDir * f * ARTR.w);
                b.x = (int)(ARTR.x - g_artDir * (1.f - f) * ARTR.w);
                if (g_artPrev) SDL_RenderCopy(ren, g_artPrev, nullptr, &a);
                SDL_RenderCopy(ren, g_artTex, nullptr, &b);
            }
            SDL_RenderSetClipRect(ren, nullptr);
            const int cr = CORNER_R;
            SDL_Color ctop = lerpc(cardTop, cardBot, (float)(ARTR.y + cr / 2 - CARD.y) / CARD.h);
            SDL_Color cbot = lerpc(cardTop, cardBot, (float)(ARTR.y + ARTR.h - cr / 2 - CARD.y) / CARD.h);
            drawCorners(ren, g_corner, cr, fr, ctop, cbot);
        } else {
            roundPoly(ren, ARTR.x, ARTR.y, ARTR.w, ARTR.h, 28, phTop, phBot);
            drawText(ren, fArtist, "Spotify", {255, 255, 255, 120}, ARTR.x + ARTR.w / 2,
                     ARTR.y + ARTR.h / 2, 1, true);
        }

        // Yeni sarkinin yazilari, kapagi gelene kadar (en fazla 1 sn) bekler: yazi ve kapak birlikte degisir
        {
            bool artReady = g_np.artId == 0 || g_np.artId == g_artDone;
            if (g_np.title != dispTitle || g_np.artist != dispArtist) {
                if (!pendSince) pendSince = now;
                if (artReady || dispTitle.empty() || now - pendSince > 1000) {
                    dispTitle = g_np.title;
                    dispArtist = g_np.artist;
                    pendSince = 0;
                }
            } else {
                pendSince = 0;
            }
        }
        std::string title = dispTitle, artist = dispArtist;
        if (!connected) {
            title = L("PC'ye baglaniliyor...", "Connecting to PC...", "Verbinde mit PC...", "A ligar ao PC...", "Conectando ao PC...");
            artist = g_ip.empty() ? std::string(L("Agda araniyor...", "Searching the network...", "Suche im Netzwerk...", "A procurar na rede...", "Procurando na rede..."))
                                  : g_ip + ":" + std::to_string(g_port);
        } else if (title.empty()) {
            title = L("Spotify calmiyor", "Spotify is not playing", "Spotify spielt nichts", "O Spotify não está a tocar", "O Spotify não está tocando");
            artist = L("Bir sarki baslatin", "Start a song", "Starte einen Song", "Inicie uma música", "Inicie uma música");
        }
        // sarki degisince yazilar asagidan yukari kayarak belirir
        std::string key = title + "\n" + artist;
        if (key != shownKey) {
            shownKey = key;
            textAt = now;
            tl = layoutTitle(title, artist, 300 - 34 - 10);  // boyut/satir sarki basina bir kez hesaplanir
            tlF = layoutTitle(title, artist, LYR_W, LYR_W);
        }
        float te = easeOut((float)(now - textAt) / 380.f);
        Uint8 ta = (Uint8)(255 * te);
        int ty = (int)((1.f - te) * 14.f);
        const int eqW = 34;
        // yazi blogu (sarki adi + sanatci), kapak ile ilerleme cubugu arasindaki bosluga dikey ortalanir
        int blockH = (int)tl.lines.size() * tl.skip + 2 + TTF_FontLineSkip(tl.afont);
        int areaTop = ARTR.y + ARTR.h, areaBot = BAR_Y - 6;
        int songY = areaTop + (areaBot - areaTop - blockH) / 2;
        if (songY < areaTop + 6) songY = areaTop + 6;
        int lineY = songY;
        for (auto &ln : tl.lines) {
            drawText(ren, tl.font, ln, WHITE, ARTR.x, lineY + ty, 0, false, ta);
            lineY += tl.skip;
        }
        drawText(ren, tl.afont, tl.artist, GRAY, ARTR.x, lineY + 2 + ty, 0, false, (Uint8)(ta * 0.9f));

        // ekolayzer: genlik yumusakca acilip kapanir
        {
            smoothTo(eqAmp, g_np.playing && connected ? 1.f : 0.f, 0.12f);
            float t = (float)g_animT;
            for (int b = 0; b < 4; b++) {
                float hgt = 6.f + eqAmp * (2.f + 18.f * fabsf(sinf(t * (3.1f + b * 1.3f) + b * 1.7f)));
                int bx = ARTR.x + 300 - eqW + b * 9;
                fillRoundRect(ren, bx, songY + 30 - (int)hgt, 5, (int)hgt, 2, lighten(tint, 0.75f));
            }
        }

        // ilerleme: cubuk hedefe yumusakca kayar (sarma / sarki degisimi ani ziplamasin)
        double pos = g_np.posMs + (g_np.playing ? (double)(now - g_np.stamp) : 0);
        if (pos > g_np.durMs) pos = g_np.durMs;
        float frac = g_np.durMs > 0 ? (float)(pos / g_np.durMs) : 0.f;
        smoothTo(dispFrac, frac, 0.28f);
        fillRoundRect(ren, BAR_X, BAR_Y, BAR_W, BAR_H, 3, {255, 255, 255, 50});
        int fw = (int)(BAR_W * dispFrac);
        if (fw > 0) fillRoundRect(ren, BAR_X, BAR_Y, fw < 6 ? 6 : fw, BAR_H, 3, WHITE);
        fillCircle(ren, BAR_X + fw, BAR_Y + BAR_H / 2, 8, WHITE);
        drawText(ren, fTiny, fmtTime(pos), GRAY, BAR_X, BAR_Y + 18, 0);
        drawText(ren, fTiny, fmtTime(g_np.durMs), GRAY, BAR_X + BAR_W, BAR_Y + 18, 2);

        // onceki / sonraki: basinca kuculur ve gidecegi yone dogru kayip geri doner
        {
            navIcon(ren, PREV_X, CTRL_Y, 1.f, +1, env(P_PREV), 1.f);
            navIcon(ren, NEXT_X, CTRL_Y, 1.f, -1, env(P_NEXT), 1.f);
        }

        // oynat <-> duraklat: iki simge birbirine donusur (buyuyup solarak)
        {
            smoothTo(pm, g_np.playing ? 1.f : 0.f, 0.24f);
            playButton(ren, PLAY_X, CTRL_Y, PLAY_R, pm, env(P_PLAY), 1.f);
        }

        // Spotify ses cubugu (kartin altinda, yatay): yalnizca Spotify uygulamasinin sesi
        {
            Uint8 dim = (g_spVol >= 0 || dragSp) ? 255 : 110;  // Spotify kapaliysa soluk
            SDL_Color ic = lerpc(WHITE, {200, 200, 210, 255}, spK);
            ic.a = dim;
            volIcon(ren, SPV_X0 - 44, SPV_Y, spVal, ic);
            modernSlider(ren, false, SPV_X0, SPV_Y, SPV_X1 - SPV_X0, spVal, spK, dim);
        }

        // Bilgisayar ses cubugu (sol kenarda, dikey): bilgisayarin ana sesi
        {
            fillRoundRect(ren, 24, 24, 68, 672, 34, {255, 255, 255, 18});
            drawText(ren, fTiny, "PC", {255, 255, 255, 120}, PCV_X, 54, 1, true);
            char pc[8];
            snprintf(pc, sizeof(pc), "%d%%", (int)(pcVal * 100 + 0.5f));
            Uint8 dim = (g_pcVol >= 0 || dragPc) ? 255 : 110;
            modernSlider(ren, true, PCV_X, PCV_Y0, PCV_Y1 - PCV_Y0, pcVal, pcK, dim);
            SDL_Color ic = lerpc(WHITE, {200, 200, 210, 255}, pcK);
            ic.a = dim;
            volIcon(ren, PCV_X, 628, pcVal, ic);
            drawText(ren, fTiny, pc, {255, 255, 255, (Uint8)(dim * 0.6f)}, PCV_X, 664, 1, true);
        }

        // durum satiri
        fillCircle(ren, 34, 708, 4, connected ? GREEN : SDL_Color{220, 70, 70, 255});
        std::string st = connected ? L("PC bagli  ", "PC connected  ", "PC verbunden  ", "PC ligado  ", "PC conectado  ")
                                   : (netOk ? L("PC'ye ulasilamiyor  ", "PC unreachable  ", "PC nicht erreichbar  ", "PC inacessível  ", "PC inacessível  ") : L("Ag hatasi  ", "Network error  ", "Netzwerkfehler  ", "Erro de rede  ", "Erro de rede  "));
        st += (g_ip.empty() ? std::string("auto") : g_ip + ":" + std::to_string(g_port)) + L("    +  =  cikis", "    +  =  exit", "    +  =  Beenden", "    +  =  sair", "    +  =  sair");
        drawText(ren, fTiny, st, {255, 255, 255, 110}, 46, 708, 0, true);

        // ================= tam ekran "calan sarki" gorunumu (karta dokununca acilir)
        fvSp.step(fullOpen ? 1.f : 0.f, 12.5f);
        fvSp.x = clamp01(fvSp.x);
        if (fullOpen ? fvSp.x > 0.997f : fvSp.x < 0.004f) fvSp.snap(fullOpen ? 1.f : 0.f);
        fv = fvSp.x;
        if (fv > 0.004f) {
            // Ogeler kademeli girer / ters kademeli cikar: her ogenin kendi ilerlemesi (gecikmeli), asagidan yumusak kayma
            auto stg = [&](float d) { return clamp01((fv - d) / (1.f - d)); };
            auto ofs = [](float k) { return (1.f - k) * (1.f - k) * 40.f; };
            auto mkAl = [](float k) {
                return [k](SDL_Color c, float m = 1.f) {
                    c.a = (Uint8)(c.a * k * m);
                    return c;
                };
            };
            const float fk = fv;
            const int ay = (int)ofs(fk);  // kapak: asagidan yukari kayarak belirir
            const Uint8 A255 = (Uint8)(255 * fk);
            auto Al = [&](SDL_Color c, float k = 1.f) {
                c.a = (Uint8)(c.a * fk * k);
                return c;
            };
            SDL_Color bgTop = thTop;
            roundPoly(ren, 0, 0, W, H, 0, Al(bgTop), Al(thBot));
            glow(ren, 1100, 60, 420, lerpc(tint, WHITE, 0.15f), (Uint8)(55 * fk));

            // kapak (kayma gecisi ana kartla ayni); koseler arka plana boyanan maskelerle yuvarlanir
            SDL_Rect fr = {FCOV.x, FCOV.y + ay, FCOV.w, FCOV.h};
            if (artActive && g_artTex) {
                float t = (float)(now - g_artChangeAt) / 520.f;
                t = t < 0 ? 0 : t > 1 ? 1 : t;
                float f = t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2;
                SDL_SetTextureAlphaMod(g_artTex, A255);
                if (g_artPrev) SDL_SetTextureAlphaMod(g_artPrev, A255);
                SDL_RenderSetClipRect(ren, &fr);
                if (f >= 1.f) {
                    SDL_RenderCopy(ren, g_artTex, nullptr, &fr);
                } else {
                    SDL_Rect a = fr, b = fr;
                    a.x = (int)(fr.x + g_artDir * f * fr.w);
                    b.x = (int)(fr.x - g_artDir * (1.f - f) * fr.w);
                    if (g_artPrev) SDL_RenderCopy(ren, g_artPrev, nullptr, &a);
                    SDL_RenderCopy(ren, g_artTex, nullptr, &b);
                }
                SDL_RenderSetClipRect(ren, nullptr);
                SDL_SetTextureAlphaMod(g_artTex, 255);
                if (g_artPrev) SDL_SetTextureAlphaMod(g_artPrev, 255);
                SDL_Color ct = lerpc(bgTop, thBot, (float)(fr.y + CORNER_R / 2) / H);
                SDL_Color cb = lerpc(bgTop, thBot, (float)(fr.y + fr.h - CORNER_R / 2) / H);
                SDL_SetTextureAlphaMod(g_corner, A255);
                drawCorners(ren, g_corner, CORNER_R, fr, ct, cb);
                SDL_SetTextureAlphaMod(g_corner, 255);
            } else {
                roundPoly(ren, fr.x, fr.y, fr.w, fr.h, 28, Al(lighten(tint, 0.25f)), Al(lerpc(tint, BASE, 0.5f)));
            }

            // ilerleme cubugu (kapagin altinda, dokunarak sarilir)
            {
                const float fk = stg(0.10f);
                const float ay = ofs(fk);
                auto Al = mkAl(fk);
                float by = FB_Y + ay;
                fillRoundRect(ren, FB_X, by, FB_W, BAR_H, 3, Al({255, 255, 255, 50}));
                int fw3 = (int)(FB_W * dispFrac);
                if (fw3 > 0) fillRoundRect(ren, FB_X, by, fw3 < 6 ? 6 : fw3, BAR_H, 3, Al(WHITE));
                fillCircle(ren, FB_X + fw3, by + BAR_H / 2, 8, Al(WHITE));
                drawText(ren, fTiny, fmtTime(pos), GRAY, FB_X, by + 18, 0, false, (Uint8)(255 * fk));
                drawText(ren, fTiny, fmtTime(g_np.durMs), GRAY, FB_X + FB_W, by + 18, 2, false, (Uint8)(255 * fk));
            }

            // sarki adi + sanatci (kapagin sagi)
            {
                const float fk = stg(0.12f);
                const float ay = ofs(fk);
                float ly = FCOV.y + ay;
                Uint8 a1 = (Uint8)(ta * fk);
                for (auto &ln : tlF.lines) {
                    drawText(ren, tlF.font, ln, WHITE, FTX, ly + ty, 0, false, a1);
                    ly += tlF.skip;
                }
                drawText(ren, tlF.afont, tlF.artist, GRAY, FTX, ly + 2 + ty, 0, false, (Uint8)(a1 * 0.9f));
            }

            // sozler: aktif satir ortada, parlak; digerleri soluk. Konum yumusakca kayar.
            {
                // sozler alani sarki adi + sanatci blogunun hemen altindan baslar (bosluk sabit, kisa)
                const int titleBottom = FCOV.y + (int)tlF.lines.size() * tlF.skip + 2 + TTF_FontLineSkip(tlF.afont);
                const int FLY_T = titleBottom + 26;
                const float fk = stg(0.20f);
                const float ay = ofs(fk);
                const int areaH = FLY_B - FLY_T;
                const float cy0 = (FLY_T + FLY_B) / 2 + ay;
                double lp = pos + 250;  // satirlar biraz erken gelsin (Windows konumu hafif geriden gelir)
                int curL = -1;
                for (int i = 0; i < (int)g_lyr.size() && g_lyr[i].ms <= lp; i++) curL = i;
                if (g_lyr.empty()) {
                    lyrInit = false;
                    const char *msg = g_lyrStatus == 2 ? L("Bu sarki icin senkron soz yok", "No synced lyrics for this song", "Keine synchronen Texte für diesen Song", "Sem letra sincronizada para esta música", "Sem letra sincronizada para esta música")
                                      : g_lyrStatus == 1 ? L("Sozler yukleniyor...", "Loading lyrics...", "Songtext wird geladen...", "A carregar letra...", "Carregando letra...")
                                                         : L("Sozler araniyor...", "Searching lyrics...", "Songtext wird gesucht...", "A procurar letra...", "Procurando letra...");
                    drawText(ren, fArtist, msg, GRAY, FTX, cy0, 0, true, (Uint8)(200 * fk));
                } else {
                    int ci = curL < 0 ? 0 : curL;
                    float target = (float)(g_lyr[ci].off + g_lyr[ci].h / 2);
                    if (!lyrInit) {
                        lyrScroll = target;
                        lyrSp.snap(target);
                        lyrInit = true;
                    } else {
                        lyrSp.step(target, 10.5f);  // yay: satir degisiminde kayma ivmeyle baslar ve yumusakca durur
                        lyrScroll = lyrSp.x;
                    }
                    SDL_Rect clip = {FTX - 12, (int)(FLY_T + ay), LYR_W + 24, areaH};
                    SDL_RenderSetClipRect(ren, &clip);
                    const int skip = TTF_FontLineSkip(fLyr);
                    for (int i = 0; i < (int)g_lyr.size(); i++) {
                        const LyrLine &L = g_lyr[i];
                        float lc = cy0 + (L.off + L.h / 2 - lyrScroll);  // satirin ekrandaki orta noktasi
                        float d = fabsf(lc - cy0);
                        if (d > areaH / 2 + L.h || L.rows.empty()) continue;
                        float a = 255.f - d * 2.0f;
                        if (a < 70.f) a = 70.f;
                        float edge = (areaH / 2 - d) / 50.f;  // alanin ust/alt kenarinda solar
                        edge = edge < 0 ? 0 : edge > 1 ? 1 : edge;
                        Uint8 al = (Uint8)(a * edge * fk);
                        int ry = (int)(lc - L.rows.size() * skip / 2.f);
                        for (auto &row : L.rows) {
                            drawText(ren, fLyr, row, WHITE, FTX, ry, 0, false, al);
                            ry += skip;
                        }
                    }
                    SDL_RenderSetClipRect(ren, nullptr);
                }
            }

            // Spotify ses cubugu (yuzdesiz)
            {
                const float fk = stg(0.28f);
                const float ay = ofs(fk);
                float vy = FV_VY + ay;
                Uint8 dim = (Uint8)(((g_spVol >= 0 || dragSp) ? 255 : 110) * fk);
                SDL_Color ic = lerpc(WHITE, {200, 200, 210, 255}, spK);
                ic.a = dim;
                volIcon(ren, FV_VX0 - 50, vy, spVal, ic);
                modernSlider(ren, false, FV_VX0, vy, FV_VX1 - FV_VX0, spVal, spK, dim);
            }

            // sag sutun: carpi (geri), onceki, oynat/duraklat, sonraki
            {
                // dondurulmus cubuk (carpinin iki capraz cizgisi)
                auto slash = [&](float cx, float cy, float half, float th, float ang, SDL_Color c) {
                    float ca = cosf(ang), sa = sinf(ang), nx = -sa * th / 2, ny = ca * th / 2;
                    float dx = ca * half, dy = sa * half;
                    quad(ren, {cx - dx + nx, cy - dy + ny}, {cx + dx + nx, cy + dy + ny}, {cx + dx - nx, cy + dy - ny},
                         {cx - dx - nx, cy - dy - ny}, c);
                };
                {   // carpi: ilk girer
                    const float k = stg(0.14f);
                    auto Al = mkAl(k);
                    float cyx = FX_Y + ofs(k);
                    fillCircle(ren, FRX, cyx, 38, Al({255, 255, 255, 28}));
                    slash(FRX, cyx, 15.f, 5.f, 0.7854f, Al(WHITE));
                    slash(FRX, cyx, 15.f, 5.f, -0.7854f, Al(WHITE));
                }
                {   // onceki, oynat, sonraki: yukaridan asagi sirayla
                    const float k1 = stg(0.20f), k2 = stg(0.26f), k3 = stg(0.32f);
                    navIcon(ren, FRX, FPREV_Y + ofs(k1), 1.6f, +1, env(P_PREV), k1);
                    playButton(ren, FRX, FPLAY_Y + ofs(k2), FPLAY_R, pm, env(P_PLAY), k2);
                    navIcon(ren, FRX, FNEXT_Y + ofs(k3), 1.6f, -1, env(P_NEXT), k3);
                }
            }
        }

        // ---------------- baglanti penceresi (PC bagli degilken): adres/port gir ya da cik
        if (ovK > 0.01f) {
            auto A = [&](SDL_Color c) {
                c.a = (Uint8)(c.a * ovK);
                return c;
            };
            const Uint8 TA = (Uint8)(255 * ovK);
            auto flash = [&](int i) -> float {
                Uint64 s = ovPress[i];
                if (!s || now < s) return 0.f;
                float t = (float)(now - s);
                return t < 250.f ? 1.f - t / 250.f : 0.f;
            };
            fillRoundRect(ren, 0, 0, W, H, 0, A({6, 7, 14, 205}));
            const SDL_Rect &c = OV_CARD;
            roundPoly(ren, c.x - 3, c.y - 3, c.w + 6, c.h + 6, 36, A({0, 0, 0, 70}), A({0, 0, 0, 35}));
            roundPoly(ren, c.x, c.y, c.w, c.h, 32, A({44, 46, 58, 250}), A({26, 27, 36, 250}));
            fillRoundRect(ren, c.x + 30, c.y + 2, c.w - 60, 2, 1, A({255, 255, 255, 50}));
            fillCircle(ren, c.x + 52, c.y + 55, 7, A({220, 70, 70, 255}));
            drawText(ren, fSongs[0], L("PC bagli degil", "PC not connected", "PC nicht verbunden", "PC não ligado", "PC não conectado"),
                     WHITE, c.x + 76, c.y + 55, 0, true, TA);
            drawText(ren, fTiny,
                     L("Sunucu acik mi? Ayni agda misiniz? Ya da PC adresini asagiya yazin.",
                       "Is the server running? Same network? Or enter the PC address below.",
                       "Läuft der Server? Gleiches Netzwerk? Oder PC-Adresse unten eingeben.",
                       "O servidor está a correr? Mesma rede? Ou escreva o endereço do PC abaixo.",
                       "O servidor está rodando? Mesma rede? Ou digite o endereço do PC abaixo."),
                     {170, 175, 195, 255}, c.x + 40, c.y + 100, 0, true, TA);

            drawText(ren, fTiny, L("PC IP adresi", "PC IP address", "PC-IP-Adresse", "Endereço IP do PC", "Endereço IP do PC"),
                     {150, 165, 200, 255}, OV_IP.x + 6, OV_IP.y - 16, 0, true, TA);
            drawText(ren, fTiny, L("Port", "Port", "Port", "Port", "Port"), {150, 165, 200, 255}, OV_PORT.x + 6, OV_PORT.y - 16, 0, true, TA);
            fillRoundRect(ren, OV_IP.x, OV_IP.y, OV_IP.w, OV_IP.h, 22, A({255, 255, 255, (Uint8)(24 + 50 * flash(0))}));
            fillRoundRect(ren, OV_PORT.x, OV_PORT.y, OV_PORT.w, OV_PORT.h, 22, A({255, 255, 255, (Uint8)(24 + 50 * flash(1))}));
            drawText(ren, fArtist,
                     g_cfgIp.empty() ? std::string(L("Otomatik", "Automatic", "Automatisch", "Automático", "Automático")) : g_cfgIp,
                     WHITE, OV_IP.x + OV_IP.w / 2, OV_IP.y + OV_IP.h / 2, 1, true, TA);
            drawText(ren, fArtist, std::to_string(g_cfgPort), WHITE, OV_PORT.x + OV_PORT.w / 2, OV_PORT.y + OV_PORT.h / 2, 1, true, TA);

            if (!ovMsg.empty() && now - ovMsgAt < 3500)
                drawText(ren, fTiny, ovMsg, ovMsgErr ? SDL_Color{255, 120, 120, 255} : SDL_Color{120, 220, 150, 255},
                         c.x + c.w / 2, OV_IP.y + OV_IP.h + 22, 1, true, TA);

            fillRoundRect(ren, OV_AUTO.x, OV_AUTO.y, OV_AUTO.w, OV_AUTO.h, 26,
                          A(lerpc({62, 98, 214, 255}, {120, 150, 255, 255}, flash(2))));
            drawText(ren, fArtist,
                     L("Otomatik bul", "Search automatically", "Automatisch suchen", "Procurar automaticamente", "Procurar automaticamente"),
                     WHITE, OV_AUTO.x + OV_AUTO.w / 2, OV_AUTO.y + OV_AUTO.h / 2, 1, true, TA);
            fillRoundRect(ren, OV_EXIT.x, OV_EXIT.y, OV_EXIT.w, OV_EXIT.h, 26,
                          A(lerpc({176, 56, 56, 255}, {235, 100, 100, 255}, flash(3))));
            drawText(ren, fArtist, L("Cikis", "Exit", "Beenden", "Sair", "Sair"), WHITE, OV_EXIT.x + OV_EXIT.w / 2,
                     OV_EXIT.y + OV_EXIT.h / 2, 1, true, TA);

            drawText(ren, fTiny,
                     std::string("A: IP     Y: Port     +: ") + L("cikis", "exit", "Beenden", "sair", "sair"),
                     {130, 135, 155, 255}, c.x + c.w / 2, c.y + c.h - 32, 1, true, TA);
        }

        // ---------------- uygulama sesleri sayfasi (PC ses cubuguna kisa dokununca): her uygulamanin sesi ve susturma
        // Animasyon: sayfa yayla acilir; kartlar sirayla (kademeli) yukselir, kapanirken ters sirayla iner.
        // Her kart kendi yayina sahip: acilma/kapanma sirasinda yon degisse bile hareket kesintisiz surer.
        mixSp.step(mixOpen ? 1.f : 0.f, 14.f);
        mixSp.x = clamp01(mixSp.x);
        if (!mixOpen && mixSp.x < 0.004f) mixSp.snap(0.f);
        mixK = mixSp.x;
        if (mixK <= 0.f) {  // tamamen kapali: kartlar bir sonraki acilis icin sifirlanir
            mixCards.clear();
            mixPrevOpen = false;
        }
        if (mixOpen != mixPrevOpen) {  // acilis / kapanis basladi: kartlara kademeli gecikme ver
            const int n = (int)mixCards.size();
            for (auto &kv : mixCards) {  // sira: ekrandaki soldan saga konum (idx)
                const int ci = kv.second.idx < n ? kv.second.idx : n - 1;
                kv.second.goAt = now + (mixOpen ? ci * 42 : (n - 1 - ci) * 24);
            }
            mixPrevOpen = mixOpen;
        }
        if (mixK > 0.004f) {
            auto A = [&](SDL_Color c) {
                c.a = (Uint8)(c.a * mixK);
                return c;
            };
            const Uint8 TA = (Uint8)(255 * mixK);
            // tam ekran: sarki sozleri gibi ayri bir sayfa (arka plan tema renginde, arkadaki arayuze yumusakca karisir)
            roundPoly(ren, 0, 0, W, H, 0, A(thTop), A(thBot));
            glow(ren, 1000, 60, 420, lerpc(gcol, WHITE, 0.15f), (Uint8)(55 * mixK));
            glow(ren, 160, 700, 480, gcol, (Uint8)(60 * mixK));

            // baslik: soldan kayarak girer
            const float hk = clamp01((mixK - 0.05f) / 0.95f);
            const float hx = -(1.f - hk) * (1.f - hk) * 46.f;
            drawText(ren, fSongs[0],
                     L("Uygulama sesleri", "App volumes", "App-Lautstärke", "Volumes das apps", "Volumes dos apps"),
                     WHITE, 56 + hx, 44, 0, true, TA);
            drawText(ren, fTiny,
                     L("Kaydirarak sesi ayarla  -  susturmak icin logoya dokun", "Drag to set the volume  -  tap the logo to mute",
                       "Ziehen zum Einstellen  -  Logo antippen zum Stummschalten", "Arraste para ajustar  -  toque no logótipo para silenciar",
                       "Arraste para ajustar  -  toque no logo para silenciar"),
                     {150, 157, 180, 255}, 56 + hx * 1.4f, 80, 0, true, (Uint8)(TA * 0.9f));
            // kapat dugmesi (sag ust): cam gorunumlu hap, hafif tasarak buyuyerek belirir
            {
                const float ck = clamp01((mixK - 0.2f) / 0.8f);
                const float sc = 0.55f + 0.45f * easeOutBack(ck, 1.6f);
                SDL_Color k1 = TH.t1, k2 = TH.t2;
                k1.a = 225;
                k2.a = 225;
                const float cw = MIX_CLOSE.w * sc, ch = MIX_CLOSE.h * sc;
                const float cx0 = MIX_CLOSE.x + MIX_CLOSE.w / 2.f, cy0 = MIX_CLOSE.y + MIX_CLOSE.h / 2.f;
                const Uint8 ca = (Uint8)(255 * ck);
                auto Ac = [&](SDL_Color c) {
                    c.a = (Uint8)(c.a * ck);
                    return c;
                };
                roundPoly(ren, cx0 - cw / 2, cy0 - ch / 2, cw, ch, ch / 2, Ac(k1), Ac(k2));
                fillRoundRect(ren, cx0 - cw / 2 + 24 * sc, cy0 - ch / 2 + 2, cw - 48 * sc, 2, 1, Ac(TH.rim));
                capsuleLine(ren, cx0 - 10 * sc, cy0 - 10 * sc, cx0 + 10 * sc, cy0 + 10 * sc, 4.5f * sc, {255, 255, 255, ca});
                capsuleLine(ren, cx0 - 10 * sc, cy0 + 10 * sc, cx0 + 10 * sc, cy0 - 10 * sc, 4.5f * sc, {255, 255, 255, ca});
            }

            // kartlarin durumunu PC'den gelen listeyle esle (yeni gelen: yukselerek girer; giden: solarak cikar)
            const int nA = std::min((int)g_apps.size(), MIX_MAX);
            for (auto &kv : mixCards) kv.second.present = false;
            for (int r = 0; r < nA; r++) {
                MixCard &c = mixCards[g_apps[r].name];
                if (!c.init) {
                    c.init = true;
                    c.goAt = now + (mixOpen && mixPrevOpen ? r * 42 : 0);
                    c.x = (float)mixColX(nA, r);
                    c.dv = g_apps[r].vol;
                    c.muteK = g_apps[r].mute ? 1.f : 0.f;
                }
                c.present = true;
                c.app = g_apps[r];
                c.idx = r;
                smoothTo(c.x, (float)mixColX(nA, r), 0.22f);  // liste degisince kartlar yumusakca yer degistirir
            }
            if (nA == 0 && mixCards.empty())
                drawText(ren, fArtist,
                         g_appsAt == 0 ? L("PC'den alınıyor...", "Loading from PC...", "Lade vom PC...", "A carregar do PC...", "Carregando do PC...")
                                       : L("Ses çalan uygulama yok", "No app is playing sound", "Keine App spielt Ton", "Nenhum app a tocar som", "Nenhum app tocando som"),
                         {170, 175, 195, 255}, W / 2, H / 2, 1, true, TA);

            const SDL_Color fillC = mixFillT;
            const SDL_Color dimC = {130, 134, 150, 255};
            for (auto it = mixCards.begin(); it != mixCards.end();) {
                MixCard &c = it->second;
                const AppVol &a = c.app;
                const bool want = c.present ? (now >= c.goAt ? mixOpen : !mixOpen) : false;
                if (want) c.k.step(1.f, 15.f, 0.74f);  // giris: hafif tasar (canli his)
                else c.k.step(0.f, 22.f, 1.f);         // cikis: tasmadan hizla iner
                if (!want && !c.present && c.k.x < 0.01f) {  // giden uygulama: tamamen solunca silinir
                    it = mixCards.erase(it);
                    continue;
                }
                ++it;
                const float ek = clamp01(c.k.x);
                if (ek <= 0.002f) continue;
                const float oy = (1.f - c.k.x) * 64.f;  // asagidan yukari; tasma (k>1) kartin biraz yukari cikmasi demektir
                auto Ae = [&](SDL_Color col) {
                    col.a = (Uint8)(col.a * ek);
                    return col;
                };
                const Uint8 TAe = (Uint8)(255 * ek);
                smoothTo(c.dv, a.vol, 0.35f);
                smoothTo(c.muteK, a.mute ? 1.f : 0.f, 0.22f);
                const bool dragging = mixDragOn && mixDrag == a.name;
                smoothTo(c.dragK, dragging ? 1.f : 0.f, 0.3f);
                float bump = 0.f;  // dokunma geri bildirimi: kisa, yumusak kuculup donme
                if (c.muteAt && now >= c.muteAt && now - c.muteAt < 260) bump = sinf(3.14159f * (float)(now - c.muteAt) / 260.f);
                const float mk = c.muteK;
                const float cx = c.x;

                // kart: golge + yari saydam cam govde
                const float cardX = cx - MIX_COLW / 2.f, cardY = MIX_CARD_Y + oy;
                roundPoly(ren, cardX - 2, cardY + 5, MIX_COLW + 4, MIX_CARD_H, 36, Ae({0, 0, 0, 70}), Ae({0, 0, 0, 20}));
                SDL_Color c1 = TH.t1, c2 = TH.t2;
                c1.a = 215;
                c2.a = 225;
                roundPoly(ren, cardX, cardY, MIX_COLW, MIX_CARD_H, 32, Ae(c1), Ae(c2));
                fillRoundRect(ren, cardX + 26, cardY + 2, MIX_COLW - 52, 2, 1, Ae(TH.rim));

                // logo: arkada yumusak isik halkasi (susturulunca soner)
                const float lcy = MIX_LOGO_Y + MIX_LOGO / 2.f + oy;
                glow(ren, cx, lcy, 74.f, lerpc(fillC, dimC, mk), (Uint8)(70 * ek * (1.f - 0.5f * mk)));
                aaCircle(ren, cx, lcy, 50.f, Ae({255, 255, 255, 22}));
                SDL_Texture *itex = nullptr;
                if (a.iconId) {
                    auto git = g_ico.find(a.iconId);
                    if (git != g_ico.end() && git->second.tex) {
                        itex = git->second.tex;
                        git->second.used = now;
                    }
                }
                const float lsz = 76.f * (1.f - 0.09f * bump);
                if (itex) {
                    SDL_FRect d = {cx - lsz / 2, lcy - lsz / 2, lsz, lsz};
                    Uint8 g = (Uint8)(255 - 135 * mk);
                    SDL_SetTextureColorMod(itex, g, g, g);
                    SDL_SetTextureAlphaMod(itex, (Uint8)((255 - 105 * mk) * ek));
                    SDL_RenderCopyF(ren, itex, nullptr, &d);
                    SDL_SetTextureColorMod(itex, 255, 255, 255);
                    SDL_SetTextureAlphaMod(itex, 255);
                } else {  // logo yok/henuz gelmedi: uygulama adinin bas harfi
                    std::string ini = a.name.empty() ? "?" : std::string(1, (char)toupper((unsigned char)a.name[0]));
                    drawText(ren, fBig, ini, lerpc(WHITE, dimC, mk), cx, lcy, 1, true, TAe);
                }
                if (mk > 0.02f) {  // kirmizi capraz: susturulunca buyuyerek cizilir
                    const float hl = 28.f * (0.55f + 0.45f * easeOutBack(mk, 1.4f));
                    capsuleLine(ren, cx - hl, lcy - hl, cx + hl, lcy + hl, 9.f, Ae({255, 255, 255, (Uint8)(235 * mk)}));
                    capsuleLine(ren, cx - hl, lcy - hl, cx + hl, lcy + hl, 5.f, Ae({239, 68, 68, (Uint8)(255 * mk)}));
                }

                // uygulama adi (.exe olmadan, bas harf buyuk)
                std::string nm = a.name;
                if (nm.size() > 4 && nm.compare(nm.size() - 4, 4, ".exe") == 0) nm.resize(nm.size() - 4);
                if (!nm.empty()) nm[0] = (char)toupper((unsigned char)nm[0]);
                drawText(ren, fTiny, ellipsize(fTiny, nm, MIX_COLW - 22), lerpc({215, 218, 228, 255}, dimC, mk), cx, MIX_NAME_Y + oy, 1,
                         true, TAe);

                // dikey kaydirici: genis hap, alttan yukari dolar; tutulurken hafifce genisler
                const float sw = 58.f + 8.f * c.dragK, th = (float)(MIX_TY1 - MIX_TY0), ty0 = MIX_TY0 + oy, ty1 = MIX_TY1 + oy;
                fillRoundRect(ren, cx - sw / 2, ty0, sw, th, sw / 2, Ae({0, 0, 0, 90}));
                fillRoundRect(ren, cx - sw / 2 + 2, ty0 + 2, sw - 4, th - 4, sw / 2 - 2, Ae({255, 255, 255, 24}));
                const float fh = clamp01(c.dv) * th;
                if (fh > 2.f) {
                    SDL_Color f1 = lerpc(lighten(fillC, 0.22f), {120, 124, 140, 255}, mk);
                    SDL_Color f2 = lerpc(lerpc(fillC, {20, 30, 70, 255}, 0.25f), {82, 86, 100, 255}, mk);
                    roundPoly(ren, cx - sw / 2, ty1 - fh, sw, fh, sw / 2.f, Ae(f1), Ae(f2));
                    if (fh > 26.f) fillRoundRect(ren, cx - 14, ty1 - fh + 7, 28, 3, 1, Ae({255, 255, 255, 90}));
                }
                // tutamac (tutulurken buyur ve parlar)
                {
                    float ky = ty1 - fh - 3.f;
                    ky = ky < ty0 ? ty0 : ky > ty1 - 6.f ? ty1 - 6.f : ky;
                    const float hw = sw - 16.f + 6.f * c.dragK, hh = 6.f + 2.f * c.dragK;
                    if (c.dragK > 0.02f) glow(ren, cx, ky + 3.f, 38.f, fillC, (Uint8)(80 * c.dragK * ek));
                    fillRoundRect(ren, cx - hw / 2, ky - (hh - 6.f) / 2, hw, hh, hh / 2, Ae({255, 255, 255, 235}));
                }

                // yuzde (rakam degisirken yumusak: dv'ye gore degil gercek degere gore yazilir)
                char pct[8];
                snprintf(pct, sizeof(pct), "%d%%", (int)(a.vol * 100.f + 0.5f));
                drawText(ren, fArtist, pct, lerpc(WHITE, dimC, mk), cx, MIX_PCT_Y + oy, 1, true, TAe);

                // susturma dugmesi (genis hap): basinca kuculur, susturulunca kirmiziya doner
                {
                    const float chW = (MIX_COLW - 28) * (1.f - 0.07f * bump), chH = 46.f * (1.f - 0.07f * bump);
                    SDL_Color m1 = lerpc({255, 255, 255, 34}, {239, 68, 68, 95}, mk);
                    SDL_Color m2 = lerpc({255, 255, 255, 18}, {190, 48, 48, 110}, mk);
                    roundPoly(ren, cx - chW / 2, MIX_SPK_Y + oy - chH / 2, chW, chH, chH / 2, Ae(m1), Ae(m2));
                    volIcon(ren, cx, MIX_SPK_Y + oy, a.mute ? 0.f : a.vol, Ae(WHITE));
                }
            }
        }

        // ---------------- bildirim seridi (PC'den gelen kisa bildirim): ustten kayarak girer, ~5 sn sonra kaybolur
        if (g_note.at && now >= g_note.at && now - g_note.at < 5400) {
            float t = (float)(now - g_note.at);
            // giris: hafif tasarak iner; cikis: hizlanarak yukari kayar
            float slide = t < 380 ? easeOutBack(t / 380.f, 0.9f) : t > 5000 ? 1.f - easeIn((t - 5000.f) / 380.f) : 1.f;
            const int bw = 660, bh = 100;
            float bx = (float)((1280 - bw) / 2), by = -bh - 16 + (bh + 40) * slide;
            roundPoly(ren, bx - 3, by - 3, bw + 6, bh + 6, 34, {0, 0, 0, (Uint8)(60 * slide)}, {0, 0, 0, (Uint8)(30 * slide)});
            roundPoly(ren, bx, by, bw, bh, 30, {44, 46, 58, 248}, {26, 27, 36, 248});
            fillRoundRect(ren, bx + 28, by + 2, bw - 56, 2, 1, {255, 255, 255, 50});
            aaCircle(ren, (float)(bx + 40), (float)(by + bh / 2), 14.f, {91, 140, 255, 255});
            aaCircle(ren, (float)(bx + 40), (float)(by + bh / 2), 6.f, {255, 255, 255, 255});
            drawText(ren, fTiny, ellipsize(fTiny, g_note.app, bw - 110), {150, 165, 200, 255}, bx + 72, by + 22, 0, true);
            drawText(ren, fArtist, ellipsize(fArtist, g_note.title, bw - 110), {255, 255, 255, 255}, bx + 72, by + 48, 0, true);
            if (!g_note.body.empty())
                drawText(ren, fTiny, ellipsize(fTiny, g_note.body, bw - 110), {185, 190, 205, 255}, bx + 72, by + 78, 0, true);
        }

        // ---------------- saat: Switch'in sistem saati, her ekranda (tam ekran sayfalarda da) sag altta gorunur
        {
            static Uint64 clkAt = 0;
            static char clk[8] = "";
            if (!clkAt || now - clkAt > 1000) {
                clkAt = now;
                u64 ts = 0;
                TimeCalendarTime cal;
                if (R_SUCCEEDED(timeGetCurrentTime(TimeType_Default, &ts)) &&
                    R_SUCCEEDED(timeToCalendarTimeWithMyRule(ts, &cal, nullptr)))
                    snprintf(clk, sizeof(clk), "%02u:%02u", (unsigned)cal.hour, (unsigned)cal.minute);
            }
            int clkW = 0, clkH = 0;
            if (clk[0]) {
                drawText(ren, fTiny, clk, {205, 210, 225, 255}, W - 18, H - 12, 2, true);
                TTF_SizeUTF8(fTiny, clk, &clkW, &clkH);
            }
            // pil: Switch'in kendi sarj yuzdesi ve sarj durumu (saatin soluna), 5 sn'de bir okunur
            static Uint64 batAt = 0;
            static int batPct = -1;
            static bool batChg = false;
            if (!batAt || now - batAt > 5000) {
                batAt = now;
                u32 pc = 0;
                PsmChargerType ct = PsmChargerType_Unconnected;
                if (R_SUCCEEDED(psmGetBatteryChargePercentage(&pc))) batPct = (int)(pc > 100 ? 100 : pc);
                if (R_SUCCEEDED(psmGetChargerType(&ct))) batChg = ct != PsmChargerType_Unconnected;
            }
            if (batPct >= 0) {
                char bt[16];
                snprintf(bt, sizeof(bt), "%d%%", batPct);
                int btW = 0, btH = 0;
                TTF_SizeUTF8(fTiny, bt, &btW, &btH);
                const int rx = W - 18 - clkW - (clkW ? 22 : 0);  // saatle arasinda bosluk
                const bool low = batPct <= 15 && !batChg;
                const SDL_Color bc = batChg ? SDL_Color{74, 222, 128, 255} : low ? SDL_Color{239, 68, 68, 255}
                                     : batPct <= 30 ? SDL_Color{245, 158, 11, 255} : SDL_Color{205, 210, 225, 255};
                drawText(ren, fTiny, bt, bc, rx, H - 12, 2, true);
                // pil simgesi: govde + uc, ici yuzdeye gore dolar
                const int bw = 30, bh = 15, bx = rx - btW - 10 - bw - 3, by = H - 12 - bh / 2;
                fillRoundRect(ren, bx, by, bw, bh, 4, {255, 255, 255, 90});
                fillRoundRect(ren, bx + bw, by + 4, 3, bh - 8, 1, {255, 255, 255, 90});
                fillRoundRect(ren, bx + 2, by + 2, bw - 4, bh - 4, 2, {10, 10, 14, 255});
                int fw = (int)((bw - 4) * batPct / 100.f);
                if (fw > 0) fillRoundRect(ren, bx + 2, by + 2, fw < 3 ? 3 : fw, bh - 4, 2, bc);
                if (batChg) {  // simsek (sarj oluyor)
                    capsuleLine(ren, (float)bx + bw / 2 + 2, (float)by + 2, (float)bx + bw / 2 - 3, (float)by + bh / 2 + 1, 2.4f, {20, 20, 26, 255});
                    capsuleLine(ren, (float)bx + bw / 2 - 3, (float)by + bh / 2 + 1, (float)bx + bw / 2 + 3, (float)by + bh / 2 - 1, 2.4f, {20, 20, 26, 255});
                    capsuleLine(ren, (float)bx + bw / 2 + 3, (float)by + bh / 2 - 1, (float)bx + bw / 2 - 2, (float)by + bh - 2, 2.4f, {20, 20, 26, 255});
                }
            }
        }

        SDL_RenderPresent(ren);
    }

    for (auto &e : g_cache)
        if (e.second.t) SDL_DestroyTexture(e.second.t);
    for (auto &e : g_ico)
        if (e.second.tex) SDL_DestroyTexture(e.second.tex);
    if (g_corner) SDL_DestroyTexture(g_corner);
    if (g_walTex) SDL_DestroyTexture(g_walTex);
    if (g_artTex) SDL_DestroyTexture(g_artTex);
    if (g_artPrev) SDL_DestroyTexture(g_artPrev);
    TTF_Quit();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    psmExit();
    timeExit();
    SDL_Quit();
    if (g_sock >= 0) close(g_sock);
    plExit();
    socketExit();
    return 0;
}
