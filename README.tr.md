# Deckly

Nintendo Switch'inizin dokunmatik ekranını Windows bilgisayarınız için bir kontrol paneline çevirin.

<img width="930" alt="Deckly: akan siyah sıvının üstünde cam tuşlar" src="docs/deckly.png" />

<img width="930" alt="Sözleri kelime kelime parlayan tam ekran oynatıcı" src="docs/lyrics.png" />

<sub>1.2 tasarımının bilgisayarda çizilmiş önizlemeleri. Aşağıdaki video daha eski bir sürümü gösterir.</sub>

[![Deckly tanıtım videosunu izle](https://img.youtube.com/vi/TOHtBe2B-2U/hqdefault.jpg)](https://www.youtube.com/watch?v=TOHtBe2B-2U)

**[▶ Tanıtım videosunu izle](https://www.youtube.com/watch?v=TOHtBe2B-2U)**


Switch'teki bir homebrew uygulaması, yerel Wi‑Fi üzerinden bilgisayardaki küçük bir Python sunucusuyla konuşur. Gerçek uygulama simgeli makro tuşları, sözleri kelime kelime parlayan "şu an çalan" kartı (Spotify, tarayıcı videoları ve diğer oynatıcılar), ses çubukları, OBS kontrolü, canlı sistem göstergeleri, bilgisayar bildirimleri, uygulama bazlı ses mikseri ve hareketli temalar elde edersiniz. Tüm ayarlar Switch'te değil, bilgisayardaki web panelinden yapılır.

> [English](README.md) · **Türkçe**

> ⚠️ Resmî olmayan, hobi amaçlı bir projedir. Nintendo, Elgato, Spotify, OBS Project, Microsoft veya Discord ile bağlantısı yoktur. Homebrew çalıştırabilen (özel yazılımlı) bir Switch gerektirir. Sorumluluk size aittir.

## Özellikler

**Sıvı cam tasarım**
- Tuşlar, ses çubukları, düğmeler ve şarkı kartı kalın, berrak camdır: kenarları arkadaki resmi mercek gibi büker, ışığı yakalar ve parmağınızın altında esner.
- Varsayılan temada camın arkasında yavaşça akan siyah bir sıvı vardır; video dosyası değildir, Switch o anda çizer. Diğer temalar ve kendi duvar kağıdınız da camın içinden görünür.
- Düz görünümü mü seviyorsunuz? Panelde **Görünüm → Switch'te cam tasarım** ayarını kapatın, eski tasarım hemen geri gelir.
- Web paneli de aynı cam görünümündedir; panelin camı ve hareketleri ayrıca kapatılabilir.

**Tuşlar ve sayfalar**
- Sayfa başına en fazla 9 tuş (3×3), istediğiniz kadar sayfa (en fazla 12). Switch'te sağa/sola kaydırarak ya da **L / R** ile sayfa değişir.
- Tuş türleri: klavye kısayolu, metin yazma, komut çalıştırma, uygulama açma (simgesi otomatik alınır), web adresi, yerleşik eylemler, uygulama başına ses, OBS kontrolü, çok adımlı eylem dizileri, canlı sistem göstergeleri, klasör.
- **Klasörler**: klasör tuşu, Switch'te en fazla 8 tuşluk kendi ekranını açar; ilk tuş (ya da **B**) geri döner. Klasörün kendi adı ya da simgesi yoktur; içindeki tuşların küçük önizlemesi görünür.
- İsteğe bağlı simge altı etiketi ve tuş başına **uzun basma** eylemi (0,6 sn).
- Mikrofon / bilgisayar sesi kapatma tuşları durumu anında gösterir (kararmış simge ve kırmızı çizgi).
- Hazır kısayollar: ekran alıntısı, Game Bar klip/kayıt, görev yöneticisi, masaüstünü göster, kilitle, …

**Medya**
- Kapak, ad, sanatçı, süre çubuğu, oynat/duraklat/önceki/sonraki içeren kart. Bilgi Windows medya oturumundan gelir; bu yüzden hem Spotify masaüstü uygulamasıyla hem de Windows'a bilgi veren diğer oynatıcılarla çalışır: Chrome, Edge, Brave ya da Firefox'taki YouTube ve diğer videolar, Windows Media Player, … Kart o an çalanı izler; panelden yalnızca Spotify'a sınırlayabilirsiniz. (VLC 3 kendi başına Windows'a bilgi vermez.)
- Spotify kapakları şarkı adı ve sanatçıyla internetten aranır (önce Deezer, sonra iTunes); diğer oynatıcılarda oynatıcının kendi verdiği resim kullanılır.
- Karta dokununca **sözleri kelime kelime parlayan** tam ekran oynatıcı ([LRCLIB](https://lrclib.net)). LRCLIB yalnızca satırların başlangıcını bilir; kelimelerin zamanını Switch kelime uzunluğundan hesaplar, bu yüzden uzatılan yerlerde biraz kayabilir.
- Çalan uygulamanın ve bilgisayarın ses çubukları (dokunmatik ekranda sürükleyin).

**Diğer**
- **OBS Studio** (WebSocket v5): kayıt/yayın başlat-durdur, duraklat, tekrar kaydet, sahne değiştir, giriş sustur. Tuşlar canlı durumu gösterir.
- **Sistem göstergeleri**: CPU, RAM, GPU (NVIDIA: yük + sıcaklık), ağ hızı, pil.
- **Bildirimler**: seçtiğiniz uygulamaların (örn. Discord) Windows bildirimleri Switch ekranının üstünde belirir.
- **Diller**: English, Türkçe, Deutsch, Português, Português (Brasil), Français, 日本語, العربية – panel için. Switch ekranında Arapça İngilizce gösterilir (Switch'in sistem yazı tiplerinde Arapça harfi yok).
- **Uygulama sesleri sayfası**: PC ses çubuğuna dokununca, ses çalan her uygulama için bir kart içeren tam ekran bir mikser açılır: uygulamanın kendi logosu, dikey kaydırıcı ve susturma düğmesi. Kartlar sırayla kayarak girer. Ses çubuklarının dokunma alanları geniştir.
- **Temalar**: Varsayılan, Neon Sahil (gün batımı ve neon ızgara), Aurora (kuzey ışıkları) ve Yılbaşı (havai fişek ve kar). Web panelinden seçilir; renkleri ve hareketli arka planı Switch çizer.
- **Duvar kağıdı**: web panelinden istediğiniz resmi yükleyin; 16:9 olarak kırpılır ve Switch'in arka planı olur. Temalarla birlikte çalışır.
- **Pil ve saat**: Switch'in pil yüzdesi (şarjda yıldırım simgesiyle) ve sistem saati sağ altta her zaman görünür.
- **Gece ekranı**: Switch'e bir süre dokunulmazsa (varsayılan 5 dakika; panelden değişir ya da kapatılır) ekran kararır, yalnızca büyük saat, tarih, pil ve çalan parça kalır. İlk dokunuş yalnızca uyandırır. Hemen açmak için Switch'te **−** tuşuna ya da panelde **Görünüm** altındaki **Şimdi aç** düğmesine basın. Şarjdayken Deckly konsolun uykuya geçmesini engeller, saat açık kalır.
- **Kaldığınız yeri hatırlar**: bilgisayar son sayfayı saklar, panel bıraktığınız yerde açılır, Switch de açılır açılmaz o bilgisayarın son tuşlarını gösterir (her bilgisayarınki ayrıdır).
- **Akıcı animasyonlar**: tam ekran oynatıcı, uygulama mikseri, sayfa geçişleri, temalar ve bildirimlerde kare hızından bağımsız, yay tabanlı geçişler.
- **Siyah-beyaz simgeler**: web panelindeki tek bir kutuyla tüm tuş simgeleri tek renk olur.
- **IP girmeden bağlanma**: Switch, bilgisayarı yerel ağda kendisi bulur.

## Nasıl çalışır

```
 Nintendo Switch (homebrew .nro)  <──── UDP, yerel Wi‑Fi ────>  PC sunucusu (Python, Windows)
   dokunmatik arayüz, SDL2                                        tuşları çalıştırır, medya/ses/OBS okur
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
2. **`Deckly.exe`** dosyasına (ya da `start-server.bat`) çift tıklayın. Sunucuyu başlatır ve ayar panelini kendi penceresinde gösterir; pencereyi kapatınca sunucu sistem tepsisinde çalışmaya devam eder (simgeye sağ tıklayın: Paneli aç / Başlat / Durdur / Çık). İlk çalıştırmada `server/requirements.txt` içindeki Python paketlerini kurar.
3. Windows Güvenlik Duvarı Python için izin soracak: **özel ağlarda** izin verin (Switch, UDP 5005 portundan bağlanır).
4. Ayar paneli Deckly penceresindedir. Aynı bilgisayardaki tarayıcıda da açılır: <http://localhost:8765> (sunucuyu `start-server.bat` ile açtıysanız bunu kullanın).

Sunucuyu durdurmak için Deckly'de **Durdur**'a basın (ya da `stop-server.bat`). Pencereyi kapatmak yalnızca tepsiye küçültür; tepsi menüsünden **Çık** sunucuyu da durdurur. `Deckly.exe`, `tools/DecklyLauncher.cs` dosyasından `tools/build-launcher.bat` ile derlenir (ek bir program gerekmez).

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

Sunucuyu çalıştıran bilgisayarda Deckly'yi (ya da tarayıcıda <http://localhost:8765> adresini) açın (`localhost` her zaman "bu bilgisayar" demektir, herkes kendi panelini açar; başka cihazlardan açılamaz). Bir tuşu seçip sağdan ayarlayın: ne yapacağı, simgesi ve adı (uzun basma ve renk **Diğer ayarlar** altındadır). Tuşları sürükleyerek sıralayın, **+ Sayfa** ile sayfa ekleyin, hazır tuşa tıklayarak ekleyin. Klasör yapmak için işlev olarak **Klasör**'ü seçin, **Klasörü aç** ile içini doldurun. Her şey kendiliğinden kaydedilir ve Switch'te anında görünür.

| Ayar | Yeri |
|---|---|
| Tuşlar, sayfalar, klasörler, simgeler | **Tuşlar** |
| Tema, cam tasarım, duvar kağıdı, gece ekranı, siyah-beyaz simgeler | **Görünüm** |
| Şu an çalan kartının izlediği uygulama | **Medya** |
| Bildirimler | **Bildirimler** |
| OBS adresi / portu / şifresi | **OBS** |
| Dil | sağ üstteki liste |

Ayarlarınız `server/macros.json`, son sayfa `server/view.json` dosyasında tutulur (git'e hiç eklenmez). Switch, son görünümün küçük bir kopyasını `sd:/switch/Deckly/cache` klasöründe saklar; bu klasörü istediğiniz zaman silebilirsiniz.

## Gizlilik ve güvenlik

- **Hesap, API anahtarı ya da giriş yok.** Deckly; Spotify, Discord ya da başka bir servisin resmî API'sini kullanmaz. Kendi bilgisayarınızla konuşur: Windows medya oturumu (şarkı bilgisi ve kontrolü), Windows ses sistemi (ses seviyeleri), klavye/uygulama/adres eylemleri ve Windows bildirim veritabanı. Yalnızca şunlar bir arayüz kullanır: kendi bilgisayarınızdaki **OBS Studio**'nun yerleşik WebSocket sunucusu (siz açarsanız) ve aşağıdaki herkese açık söz ve kapak servisleri (hesap gerekmez).
- İnternete yalnızca müzik için istek gider: şarkı adı, sanatçı ve süre `lrclib.net`'e (sözler); şarkı adı, sanatçı ve albüm Deezer'a, orada bulunamazsa iTunes'a (kapak). Videoların ve müzik olmayan içeriklerin başlığı hiçbir yere gönderilmez.
- Bildirimler Windows'un bildirim veritabanından yerelde okunur; bilgisayarınızdan dışarı çıkmaz.
- Switch↔PC protokolü **kimlik doğrulamasız** düz UDP'dir: yerel ağınızdaki biri tuşlarınıza basabilir. Güvendiğiniz bir ağda kullanın. Yalnızca tek cihazı kabul etmek için sunucuyu başlatmadan önce `SD_ALLOWED_IP=<switch ip>` ortam değişkenini ayarlayın.
- Web paneli yalnızca `127.0.0.1` üzerinde dinler ve panelin kendisinden gelmeyen istekleri reddeder.
- Tuşlar tasarım gereği bilgisayarınızda komut çalıştırabilir; yalnızca güvendiğiniz komutları ekleyin.

## Sorun giderme

| Sorun | Deneyin |
|---|---|
| Deckly penceresinde panel yerine "Tarayıcıda aç" düğmesi var | Penceredeki panel, Windows 11'de ve çoğu Windows 10'da hazır gelen Microsoft Edge WebView2'yi kullanır. O olmadan da her şey tarayıcıda çalışır; Microsoft'un *WebView2 Runtime* paketini kurarsanız panel pencerenin içine gelir. |
| Switch kendiliğinden bağlanmıyor | Sunucuyu kapatın (`stop-server.bat`), Switch'te Deckly'den çıkın (**+** tuşu), Deckly'yi yeniden açın, sonra sunucuyu yeniden başlatın (`start-server.bat`). |
| Panel açılmıyor ya da sunucu "adres zaten kullanımda" diyor | Başka bir program 8765 portunu kullanıyor. Deckly klasöründe bir Komut İstemi açıp `set SD_WEB_PORT=8800 && start-server.bat` yazın, sonra `http://localhost:8800` adresini açın. |
| Switch sürekli "Ağda aranıyor…" gösteriyor | Sunucu çalışıyor mu? Güvenlik duvarında Python'a özel ağlarda izin verin. İki cihaz da aynı ağda mı? `config.txt`'ye `ip=` yazın. |
| Tuşlar çalışıyor ama şarkı bilgisi yok | Çalmayı başlatın; Spotify için **masaüstü** uygulamasını kullanın. Diğer oynatıcılar için panelde **Medya** ayarı *Otomatik* olmalı. |
| Kapak yer tutucuda kalıyor | Spotify'da kapak, şarkı adı ve sanatçıyla internetten aranır (önce Deezer, sonra iTunes); PC'nin internete erişmesi gerekir, yerel dosya, podcast ya da yayımlanmamış parçalarda eşleşme çıkmayabilir. |
| Switch ekranı takılıyor | Kare hızını görmek için Switch'te **X** tuşuna basın (tekrar basınca gizlenir). En hafif ayar, panelde **Görünüm** altından cam tasarımı kapatmaktır. |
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
