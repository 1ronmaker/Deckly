# Deckly

Nintendo Switch'inizin dokunmatik ekranını Windows bilgisayarınız için bir kontrol paneline çevirin.

<img width="930" height="536" alt="Deckly on the Switch" src="https://github.com/user-attachments/assets/5b6f18f6-b938-4751-9835-a5b0227c98e0" />

[![Deckly tanıtım videosunu izle](https://img.youtube.com/vi/TOHtBe2B-2U/hqdefault.jpg)](https://www.youtube.com/watch?v=TOHtBe2B-2U)

**[▶ Tanıtım videosunu izle](https://www.youtube.com/watch?v=TOHtBe2B-2U)**


Switch'teki bir homebrew uygulaması, yerel Wi‑Fi üzerinden bilgisayardaki küçük bir Python sunucusuyla konuşur. Gerçek uygulama simgeli makro tuşları, senkron sözlü Spotify "şu an çalan" kartı, ses çubukları, OBS kontrolü, canlı sistem göstergeleri, bilgisayar bildirimleri, uygulama bazlı ses mikseri ve hareketli temalar elde edersiniz. Tüm ayarlar Switch'te değil, bilgisayardaki web panelinden yapılır.

> [English](README.md) · **Türkçe**

> ⚠️ Resmî olmayan, hobi amaçlı bir projedir. Nintendo, Elgato, Spotify, OBS Project, Microsoft veya Discord ile bağlantısı yoktur. Homebrew çalıştırabilen (özel yazılımlı) bir Switch gerektirir. Sorumluluk size aittir.

## Özellikler

**Tuşlar ve sayfalar**
- Sayfa başına en fazla 9 tuş (3×3), istediğiniz kadar sayfa (en fazla 12). Switch'te sağa/sola kaydırarak ya da **L / R** ile sayfa değişir.
- Tuş türleri: klavye kısayolu, metin yazma, komut çalıştırma, uygulama açma (simgesi otomatik alınır), web adresi, yerleşik eylemler, uygulama başına ses, OBS kontrolü, çok adımlı eylem dizileri, canlı sistem göstergeleri.
- İsteğe bağlı simge altı etiketi ve tuş başına **uzun basma** eylemi (0,6 sn).
- Mikrofon / bilgisayar sesi kapatma tuşları durumu anında gösterir (kararmış simge ve kırmızı çizgi).
- Hazır kısayollar: ekran alıntısı, Game Bar klip/kayıt, görev yöneticisi, masaüstünü göster, kilitle, …

**Spotify**
- Kapak, şarkı adı, sanatçı, süre çubuğu, oynat/duraklat/önceki/sonraki içeren kart. Şarkı bilgisi ve çalma durumu Windows medya oturumundan gelir (Spotify masaüstü uygulamasıyla çalışır); kapak, şarkı adı ve sanatçıyla internetten aranır (önce Deezer, sonra iTunes).
- Karta dokununca **zamanla senkron şarkı sözleri** olan tam ekran oynatıcı ([LRCLIB](https://lrclib.net)).
- Spotify ve bilgisayar ses çubukları (dokunmatik ekranda sürükleyin).

**Diğer**
- **OBS Studio** (WebSocket v5): kayıt/yayın başlat-durdur, duraklat, tekrar kaydet, sahne değiştir, giriş sustur. Tuşlar canlı durumu gösterir.
- **Sistem göstergeleri**: CPU, RAM, GPU (NVIDIA: yük + sıcaklık), ağ hızı, pil.
- **Bildirimler**: seçtiğiniz uygulamaların (örn. Discord) Windows bildirimleri Switch ekranının üstünde belirir.
- **Diller**: English, Türkçe, Deutsch, Português, Português (Brasil), Français, 日本語, العربية – panel için. Switch ekranında Arapça İngilizce gösterilir (Switch'in sistem yazı tiplerinde Arapça harfi yok).
- **Uygulama sesleri sayfası**: PC ses çubuğuna dokununca, ses çalan her uygulama için bir kart içeren tam ekran bir mikser açılır: uygulamanın kendi logosu, dikey kaydırıcı ve susturma düğmesi. Kartlar sırayla kayarak girer. Ses çubuklarının dokunma alanları geniştir.
- **Temalar**: Varsayılan, Neon Sahil (gün batımı ve neon ızgara), Aurora (kuzey ışıkları) ve Yılbaşı (havai fişek ve kar). Web panelinden seçilir; renkleri ve hareketli arka planı Switch çizer.
- **Duvar kağıdı**: web panelinden istediğiniz resmi yükleyin; 16:9 olarak kırpılır ve Switch'in arka planı olur. Temalarla birlikte çalışır.
- **Pil ve saat**: Switch'in pil yüzdesi (şarjda yıldırım simgesiyle) ve sistem saati sağ altta her zaman görünür.
- **Akıcı animasyonlar**: tam ekran oynatıcı, uygulama mikseri, sayfa geçişleri, temalar ve bildirimlerde kare hızından bağımsız, yay tabanlı geçişler.
- **Siyah-beyaz simgeler**: web panelindeki tek bir kutuyla tüm tuş simgeleri tek renk olur.
- **IP girmeden bağlanma**: Switch, bilgisayarı yerel ağda kendisi bulur.

## Nasıl çalışır

```
 Nintendo Switch (homebrew .nro)  <──── UDP, yerel Wi‑Fi ────>  PC sunucusu (Python, Windows)
   dokunmatik arayüz, SDL2                                        tuşları çalıştırır, Spotify/ses/OBS okur
                                                                  web paneli: http://localhost:8765
```

Paket biçimi için [docs/PROTOCOL.md](docs/PROTOCOL.md).

## Gereksinimler

- Windows 10/11 bilgisayar ve **aynı yerel ağdaki** Switch
- Özel yazılımlı Switch ve Homebrew Menu
- Bilgisayarda Python 3.10 veya üstü
- İsteğe bağlı: Spotify masaüstü uygulaması, OBS Studio 28+ (WebSocket sunucusu açık)

## Kurulum

### 1. PC sunucusu

1. Bu depoyu indirin ya da klonlayın.
2. **`start-server.bat`** dosyasına çift tıklayın. İlk çalıştırmada `server/requirements.txt` içindeki Python paketlerini kurar.
3. Windows Güvenlik Duvarı Python için izin soracak: **özel ağlarda** izin verin (Switch, UDP 5005 portundan bağlanır).
4. Ayar panelini açın: <http://localhost:8765>

Sunucuyu durdurmak için `stop-server.bat` (ya da penceresini kapatın).

### 2. Switch uygulaması

1. `Deckly.nro` dosyasını [Releases](../../releases) sayfasından alın (ya da [kendiniz derleyin](#kaynaktan-derleme)).
2. SD karta `sd:/switch/Deckly/Deckly.nro` olarak kopyalayın.
3. **Homebrew Menu** → **Deckly**'yi açın. Sunucu çalışırken Switch bilgisayarı bulur ve sol alttaki durum satırı yeşile döner: *PC bağlı*.

### Otomatik bulma yerine sabit adres

İlk açılışta `sd:/switch/Deckly/config.txt` oluşur:

```
ip=auto
port=5005
```

Ağınızda otomatik bulma çalışmıyorsa (bazı modemler Wi‑Fi cihazları arasındaki yayını engeller) `auto` yerine bilgisayarın adresini yazın (örn. `ip=192.168.1.50`). Bu durumda modemden bilgisayara sabit adres verin.

## Kullanım

<http://localhost:8765> adresini sunucuyu çalıştıran bilgisayarda açın (`localhost` her zaman "bu bilgisayar" demektir, herkes kendi panelini açar; başka cihazlardan açılamaz). Bir tuşu seçip simgesini, etiketini, işlevini ve isteğe bağlı uzun basma eylemini ayarlayın; tuşları sürükleyerek sıralayın; **+ Sayfa** ile sayfa ekleyin; hazır kısayola tıklayarak ekleyin. Her şey kendiliğinden kaydedilir ve Switch'te anında görünür.

Ayarlarınız `server/macros.json` dosyasında tutulur (git'e hiç eklenmez).

## Gizlilik ve güvenlik

- **Hesap, API anahtarı ya da giriş yok.** Deckly; Spotify, Discord ya da başka bir servisin resmî API'sini kullanmaz. Kendi bilgisayarınızla konuşur: Windows medya oturumu (Spotify bilgisi ve kontrolü), Windows ses sistemi (ses seviyeleri), klavye/uygulama/adres eylemleri ve Windows bildirim veritabanı. Yalnızca iki şey bir arayüz kullanır: kendi bilgisayarınızdaki **OBS Studio**'nun yerleşik WebSocket sunucusu (siz açarsanız) ve herkese açık söz servisi **LRCLIB** (hesap gerekmez).
- Dışarı giden tek internet isteği söz aramasıdır: şarkı adı, sanatçı ve süre `lrclib.net`'e gönderilir.
- Bildirimler Windows'un bildirim veritabanından yerelde okunur; bilgisayarınızdan dışarı çıkmaz.
- Switch↔PC protokolü **kimlik doğrulamasız** düz UDP'dir: yerel ağınızdaki biri tuşlarınıza basabilir. Güvendiğiniz bir ağda kullanın. Yalnızca tek cihazı kabul etmek için sunucuyu başlatmadan önce `SD_ALLOWED_IP=<switch ip>` ortam değişkenini ayarlayın.
- Web paneli yalnızca `127.0.0.1` üzerinde dinler ve panelin kendisinden gelmeyen istekleri reddeder.
- Tuşlar tasarım gereği bilgisayarınızda komut çalıştırabilir; yalnızca güvendiğiniz komutları ekleyin.

## Sorun giderme

| Sorun | Deneyin |
|---|---|
| Switch kendiliğinden bağlanmıyor | Sunucuyu kapatın (`stop-server.bat`), Switch'te Deckly'den çıkın (**+** tuşu), Deckly'yi yeniden açın, sonra sunucuyu yeniden başlatın (`start-server.bat`). |
| Panel açılmıyor ya da sunucu "adres zaten kullanımda" diyor | Başka bir program 8765 portunu kullanıyor. Deckly klasöründe bir Komut İstemi açıp `set SD_WEB_PORT=8800 && start-server.bat` yazın, sonra `http://localhost:8800` adresini açın. |
| Switch sürekli "Ağda aranıyor…" gösteriyor | Sunucu çalışıyor mu? Güvenlik duvarında Python'a özel ağlarda izin verin. İki cihaz da aynı ağda mı? `config.txt`'ye `ip=` yazın. |
| Tuşlar çalışıyor ama Spotify bilgisi yok | Spotify **masaüstü** uygulamasını kullanın ve çalmayı başlatın. |
| Kapak yer tutucuda kalıyor | Kapak, şarkı adı ve sanatçıyla internetten aranır (önce Deezer, sonra iTunes); PC'nin internete erişmesi gerekir, yerel dosya, podcast ya da yayımlanmamış parçalarda eşleşme çıkmayabilir. |
| OBS tuşları çalışmıyor | OBS'te WebSocket sunucusunu açın, paneldeki şifre alanını doldurun, "Bağlantıyı dene"ye basın. |
| Bildirim gelmiyor | Windows bildirimi gerçekten göstermeli (Odak Yardımı/Rahatsız Etmeyin gizler); uygulamayı panelde listeye ekleyin. |

## Kaynaktan derleme

[devkitPro](https://devkitpro.org/wiki/Getting_Started) ve Switch araç zinciri gerekir:

```bash
sudo dkp-pacman -S --needed switch-dev switch-sdl2 switch-sdl2_ttf
export DEVKITPRO=/opt/devkitpro
make            # -> Deckly.nro
```

Ayrıca isteğe bağlı, elle başlatılan bir GitHub Actions iş akışı ("Build Switch app (manual)") `.nro` dosyasını derler. devkitPro paket sunucusuna bağlıdır ve bu sunucu bazen CI makinelerini reddeder; güvenilir yol yerelde derlemektir.

## Lisans

[MIT](LICENSE). Üçüncü taraf bileşenler kendi lisanslarını korur (lisans dosyasına bakın).
