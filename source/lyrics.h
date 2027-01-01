// Sarki sozleri: LRC metnini satirlara ve kelimelere ayirir, her kelimeye zaman verir, calma anini hizla bulur.
// LRCLIB yalnizca satir basini bildirir; kelime zamanlari harf sayisindan hesaplanir. Butun sureler milisaniyedir.
// SDL/libnx kullanmaz: LYR_FN "constexpr" yapilinca kurallar derleyicinin icinde denenebilir.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

#ifndef LYR_FN
#define LYR_FN inline
#endif

namespace lyr {

struct Options {
    double fill = 0.88;       // satir suresinin kelimelere dagitilan kismi; kalani satir sonundaki es
    double lastMs = 3500;     // son satirin suresi (sarki daha once bitiyorsa bitisine kadar)
    double songMs = 0;        // sarkinin toplam suresi (0: bilinmiyor)
    double maxStretch = 2.5;  // uzun calgi arasinda kelimeler surunmesin: harf basina sure, sarkinin ortancasinin
                              // en cok bu kati olur (0: sinir yok)
};

struct Word {
    double startTime = 0, endTime = 0;
    std::string word;    // noktalamasiyla
    int letters = 0;     // agirlik: noktalama haric harf ve rakam sayisi
    bool space = false;  // onceki kelimeyle arasinda bosluk var mi (Japonca/Cince'de yok)
};

struct Line {
    double startTime = 0, endTime = 0;  // bitis: sonraki satirin basi (es dahil)
    std::vector<Word> words;            // bossa calgi arasi
};

struct Cursor {
    int line = -1, word = -1;  // -1: henuz baslamadi / satirda kelime yok
    float progress = 0.f;      // kelimenin 0..1 kadari soylendi
};

// ---------------------------------------------------------------- harfler
LYR_FN char32_t nextCp(const std::string &s, size_t &i) {  // UTF-8; bozuk bayt tek basina gecilir
    const unsigned char c = (unsigned char)s[i++];
    const int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (!n || i + n > s.size()) return c < 0x80 ? c : 0xFFFD;
    char32_t cp = c & (0x3F >> n);
    for (int k = 0; k < n; k++) {
        const unsigned char d = (unsigned char)s[i + k];
        if ((d & 0xC0) != 0x80) return 0xFFFD;
        cp = (cp << 6) | (d & 0x3F);
    }
    i += n;
    return cp;
}

LYR_FN bool isSpace(char32_t c) { return c == ' ' || (c >= 9 && c <= 13) || c == 0xA0 || c == 0x3000 || c == 0xFEFF; }

LYR_FN bool isLetter(char32_t c) {  // noktalama, simge, emoji ve harfe binen isaretler sayilmaz
    if (c < 0x80) return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    constexpr char32_t no[][2] = {
        {0x80, 0xA9},     {0xAB, 0xB4},     {0xB6, 0xB9},     {0xBB, 0xBF},     {0xD7, 0xD7},     {0xF7, 0xF7},
        {0x2B0, 0x36F},   {0x37E, 0x37E},   {0x387, 0x387},   {0x55A, 0x55F},   {0x589, 0x5CF},   {0x5F3, 0x61F},
        {0x640, 0x640},   {0x64B, 0x65F},   {0x66A, 0x66D},   {0x670, 0x670},   {0x6D4, 0x6D4},   {0x6D6, 0x6ED},
        {0x2000, 0x2BFF}, {0x2E00, 0x2E7F}, {0x3000, 0x3004}, {0x3008, 0x3020}, {0x302A, 0x3030}, {0x303D, 0x303F},
        {0x3099, 0x309C}, {0x30A0, 0x30A0}, {0x30FB, 0x30FB}, {0xE000, 0xF8FF}, {0xFE00, 0xFE6F}, {0xFEFF, 0xFEFF},
        {0xFF00, 0xFF0F}, {0xFF1A, 0xFF20}, {0xFF3B, 0xFF40}, {0xFF5B, 0xFF65}, {0xFFE0, 0xFFFF}, {0x1F000, 0x1FAFF},
        {0xE0000, 0x10FFFF}};
    for (const auto &r : no)
        if (c >= r[0] && c <= r[1]) return false;
    return true;
}

LYR_FN bool isCjk(char32_t c) {  // bosluksuz yazilan harfler: her biri ayri kelime sayilir
    return (c >= 0x3005 && c <= 0x3007) || (c >= 0x3041 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x4DBF) ||
           (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF66 && c <= 0xFF9F) ||
           (c >= 0x20000 && c <= 0x3FFFF);
}

LYR_FN bool joinsPrev(char32_t c) {  // kucuk kana, uzatma ve yineleme isareti oncekinden ayrilmaz
    if (c == 0x30FC || c == 0x3005 || c == 0x30F5 || c == 0x30F6) return true;
    const char32_t h = c >= 0x30A1 && c <= 0x30F6 ? c - 0x60 : c;  // katakana -> hiragana
    return (h <= 0x3049 && h >= 0x3041 && h % 2) || h == 0x3063 || h == 0x3083 || h == 0x3085 || h == 0x3087 || h == 0x308E;
}

LYR_FN bool opens(char32_t c) {  // acilan ayrac/tirnak sonraki kelimeye yapisir
    return c == '(' || c == '[' || c == '{' || c == 0xAB || c == 0x201C || c == 0x2018 || c == 0x3008 || c == 0x300A ||
           c == 0x300C || c == 0x300E || c == 0x3010 || c == 0xFF08 || c == 0xFF3B;
}

LYR_FN std::vector<Word> splitWords(const std::string &s) {
    std::vector<Word> out;
    Word cur;
    bool gap = false, lastCjk = false;
    auto flush = [&] {
        if (!cur.word.empty()) out.push_back(cur);
        cur = Word();
    };
    for (size_t i = 0; i < s.size();) {
        const size_t at = i;
        const char32_t c = nextCp(s, i);
        if (isSpace(c)) {
            flush();
            gap = true;
            continue;
        }
        const bool let = isLetter(c), cjk = let && isCjk(c), open = opens(c);
        if (cur.letters > 0 && ((let && (cjk || lastCjk) && !joinsPrev(c)) || (open && lastCjk))) flush();
        if (cur.word.empty()) {
            cur.space = gap && !out.empty();
            gap = false;
        }
        cur.word.append(s, at, i - at);
        cur.letters += let;
        if (let) lastCjk = cjk;
    }
    flush();
    return out;
}

// ---------------------------------------------------------------- zamanlama
// Satirin suresini kelimelere harf sayisiyla orantili dagitir. maxPerLetter > 0 ise harf basina sure sinirlanir.
LYR_FN void timeWords(Line &ln, double fill, double maxPerLetter) {
    int total = 0;
    for (const Word &w : ln.words) total += w.letters;
    const bool even = total == 0;  // yalnizca noktalama/simge ("...", "♪"): esit paylasir
    if (even) total = (int)ln.words.size();
    double span = (ln.endTime - ln.startTime) * fill;
    if (!even && maxPerLetter > 0) span = std::min(span, maxPerLetter * total);
    int sum = 0;
    for (Word &w : ln.words) {  // toplamdan hesaplanir: yuvarlama hatasi birikmez, kelimeler arasinda bosluk kalmaz
        w.startTime = ln.startTime + span * sum / total;
        sum += even ? 1 : w.letters;
        w.endTime = ln.startTime + span * sum / total;
    }
}

LYR_FN bool readNum(const std::string &s, size_t &i, double &v) {
    const size_t b = i;
    for (v = 0; i < s.size() && s[i] >= '0' && s[i] <= '9' && i - b < 9; i++) v = v * 10 + (s[i] - '0');
    return i > b;
}

// "[dd:ss.xx]" ya da Deckly sunucusunun gonderdigi "ms|"
LYR_FN bool readStamp(const std::string &s, size_t &pos, double &ms) {
    size_t i = pos;
    double a = 0, b = 0, f = 0;
    if (i < s.size() && s[i] != '[') {
        if (!readNum(s, i, ms) || i >= s.size() || s[i] != '|') return false;
        pos = i + 1;
        return true;
    }
    if (++i >= s.size() || !readNum(s, i, a) || i >= s.size() || s[i++] != ':' || !readNum(s, i, b)) return false;
    if (i < s.size() && (s[i] == '.' || s[i] == ':')) {
        const size_t d = ++i;
        if (!readNum(s, i, f)) return false;
        for (size_t k = d; k < i; k++) f /= 10;
    }
    if (i >= s.size() || s[i] != ']') return false;
    ms = (a * 60 + b + f) * 1000;
    pos = i + 1;
    return true;
}

LYR_FN std::vector<Line> parse(const std::string &src, const Options &opt = Options()) {
    std::vector<Line> out;
    double offset = 0;  // [offset:+ms]: sozler bu kadar erken gelir
    for (size_t i = 0; i < src.size();) {
        const size_t e = std::min(src.find('\n', i), src.size());
        const std::string row = src.substr(i, e - i);
        i = e + 1;
        size_t p = row.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
        auto skip = [&] {
            while (p < row.size() && (row[p] == ' ' || row[p] == '\t')) p++;
        };
        std::vector<double> at;  // ayni satir birkac yerde soylenebilir: [00:10.00][01:20.00]Nakarat
        double ms = 0;
        for (skip(); p < row.size() && readStamp(row, p, ms);) {
            const bool tag = row[p - 1] == ']';
            at.push_back(ms);
            if (!tag) break;  // "ms|" bir tanedir, gerisi sozdur
            skip();
        }
        if (at.empty()) {
            if (row.compare(p, 8, "[offset:") == 0) {
                size_t q = p + 8;
                while (q < row.size() && row[q] == ' ') q++;
                const bool neg = q < row.size() && row[q] == '-';
                if (q < row.size() && (neg || row[q] == '+')) q++;
                if (readNum(row, q, ms)) offset = neg ? -ms : ms;
            }
            continue;  // [ar:...] gibi etiketler ve zamansiz satirlar
        }
        Line ln;
        ln.words = splitWords(row.substr(p));
        for (double t : at) {
            ln.startTime = t;
            out.insert(std::upper_bound(out.begin(), out.end(), t, [](double v, const Line &l) { return v < l.startTime; }), ln);
        }
    }
    const double fill = std::min(1.0, std::max(0.05, opt.fill));
    std::vector<double> pace;  // satirlarin harf basina dusen suresi
    for (size_t k = out.size(); k-- > 0;) {
        Line &l = out[k];
        l.startTime = std::max(0.0, l.startTime - offset);
        if (k + 1 == out.size()) {
            l.endTime = l.startTime + opt.lastMs;
            if (opt.songMs > l.startTime) l.endTime = std::min(l.endTime, opt.songMs);
            continue;
        }
        // ayni anda baslayan satirlar (iki ses) birlikte surer
        l.endTime = out[k + 1].startTime > l.startTime ? out[k + 1].startTime : out[k + 1].endTime;
        int n = 0;
        for (const Word &w : l.words) n += w.letters;
        if (n > 0) pace.push_back((l.endTime - l.startTime) * fill / n);
    }
    double cap = 0;
    if (opt.maxStretch > 0 && pace.size() >= 4) {
        std::nth_element(pace.begin(), pace.begin() + pace.size() / 2, pace.end());
        cap = pace[pace.size() / 2] * opt.maxStretch;
    }
    for (Line &l : out) timeWords(l, fill, cap);
    return out;
}

// ---------------------------------------------------------------- calma ani
// Satirdaki etkin kelime (yoksa -1) ve ne kadari soylendi. Es sirasinda son kelime 1.0'da kalir.
LYR_FN int wordAt(const Line &ln, double t, float &progress) {
    progress = 0.f;
    const auto it = std::upper_bound(ln.words.begin(), ln.words.end(), t, [](double v, const Word &w) { return v < w.startTime; });
    if (it == ln.words.begin()) return -1;
    const Word &w = *(it - 1);
    progress = t >= w.endTime ? 1.f : (float)((t - w.startTime) / (w.endTime - w.startTime));
    return (int)(it - ln.words.begin()) - 1;
}

// Iki ikili arama: 200 satirlik sarkida bile karede ~11 karsilastirma, bellek ayirmaz
LYR_FN Cursor find(const std::vector<Line> &v, double t) {
    Cursor c;
    const auto it = std::upper_bound(v.begin(), v.end(), t, [](double x, const Line &l) { return x < l.startTime; });
    if (it == v.begin()) return c;
    c.line = (int)(it - v.begin()) - 1;
    c.word = wordAt(v[c.line], t, c.progress);
    return c;
}

}  // namespace lyr
