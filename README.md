# YukasuBuildLooker

Minecraft şematik dosyalarını 3D olarak gösteren hızlı, tek dosyalık Windows programı (C++ / Win32 / OpenGL, kurulum gerektirmez).

## Desteklenen formatlar
| Uzantı | Format |
|---|---|
| `.schem` | Sponge Schematic v1 / v2 / v3 (WorldEdit, FAWE) |
| `.litematic` | Litematica (birden fazla bölge dahil) |
| `.bp` | Axiom Blueprint |
| `.schematic` | Eski MCEdit / WorldEdit (sayısal ID'li) |
| `.nbt` | Vanilla yapı bloğu dosyaları |

## Açma
- Program **Ana Sayfa** sekmesiyle açılır: *Şematik aç*, önizlemeli *Son açılanlar*, *Ayarlar*, *Kısayollar*.
- Her şematik kendi **sekmesinde** açılır. Birden fazla dosyayı birlikte seçebilir ya da pencereye bırakabilirsin; sırayla yüklenirler.
- Program zaten açıkken bir şematiğe çift tıklarsan ikinci pencere açılmaz, açık olan öne gelir ve dosya yeni sekmede açılır. Çift tıklamayı *Ayarlar → Şematik dosyalarını bununla aç* ile etkinleştirebilirsin.
- Yapılar arka planda, kameraya yakın parçalardan başlayarak parça parça yüklenir; yükleme sırasında program donmaz.

## FPS modu
**V** tuşuna bas: fare imleci gizlenir, fareyle etrafa bakarsın, **W A S D** ile yürür, **Space / Shift** ile yükselip alçalırsın (**Ctrl** = 3 kat hızlı, **tekerlek** = hız ayarı). **V** veya **Esc** ile çıkılır. Fare hassasiyeti ve hız *Ayarlar*'dan değiştirilebilir.

## Güncelleme
Program açılışta GitHub'daki son sürümü denetler (Ayarlar'dan kapatılabilir). Yeni sürüm varsa sağ altta yeşil bir buton çıkar; **tek tıkla** indirir (SHA256 ile doğrular), kendini değiştirir ve yeniden açılır. Açık sekmeler de yeniden açılır.

## Kalite
*Ayarlar → Kalite* altında Düşük / Orta / Yüksek / Ultra hazır ayarları var. Kenar yumuşatma, doku netliği, çözünürlük ve köşe gölgeleri ayrı ayrı da seçilebilir. Zayıf bilgisayarda *Düşük* en hızlısıdır.

## Kontroller
Aşağıdakiler varsayılan tuşlardır. *Kısayollar* sayfasında (veya *Ayarlar → Tuşları değiştir*) bir tuşa tıklayıp yeni tuşa basarak hepsini değiştirebilirsin; Ctrl, Shift ve Alt'lı birleşimler de olur. Aynı tuş başka bir işlemdeyse ondan alınır. *Varsayılana sıfırla* hepsini geri getirir, satırdaki ok sadece o tuşu. Esc ve fare kontrolleri sabittir.

| Tuş | İşlev |
|---|---|
| Sol tık sürükle | Döndür |
| Sağ / orta tık sürükle (veya Shift + sol tık) | Kaydır |
| Tekerlek | Yakınlaş / uzaklaş |
| W A S D, Space / Shift | Hareket (Ctrl = hızlı) |
| V | FPS modu (fare ile bak, WASD ile yürü) |
| Esc | Ana Sayfa ile yapı arasında geç / FPS modundan çık |
| Ctrl+Tab, Ctrl+Shift+Tab | Sonraki / önceki sekme |
| Ctrl+F4, sekmeye orta tık | Sekmeyi kapat |
| F5 | Dosyayı yeniden yükle |
| PgUp / PgDn, ↑ / ↓ | Katman yukarı / aşağı (Ctrl = 10'ar) |
| L | Tek katman modu (katman katman inşa etmek için) |
| Home / End | Tüm katmanlar / en alt katman |
| M | Malzeme listesi (adet + stack sayısı) |
| F | Kamerayı yapıya sığdır |
| G | Izgara / sınır kutusu |
| B | Temayı değiştir (Koyu / Açık / Siyah) |
| T | Dokuları aç / kapat (renkli mod) |
| Ctrl+J | Dokular için Minecraft .jar dosyası seç |
| F2 | Ekran görüntüsü (.bmp, şematiğin yanına) |
| F11 | Tam ekran |
| H | Yardımı gizle / göster |

## Derleme
MinGW-w64 g++ ile: `build.bat`

## Notlar
- **Dokular:** Bloklar oyundaki doku ve modelleriyle çizilir. Dokular telifli olduğu için programın içinde gelmez, şu sırayla bulunur:
  1. Bilgisayarda Minecraft kuruluysa `%APPDATA%\.minecraft\versions` içindeki en yeni sürüm kullanılır.
  2. Kurulu değilse program dokuları **Mojang'ın resmi sunucusundan** indirmeyi teklif eder (tek tık, ~40 MB, sadece bir kez). Dosya SHA1 ile doğrulanır ve `%APPDATA%\YukasuBuildLooker` klasörüne kaydedilir. Teklifi kapatırsan sonradan **T** tuşuyla indirebilirsin.
  3. Başka bir launcher kullanıyorsan **Ctrl+J** ile `.jar` seçebilirsin.
- Sandık, yatak, tabela, kafa, bayrak gibi oyunda "entity" olarak çizilen bloklar basit kutu olarak gösterilir.
- Jar yoksa veya **T** ile kapatılırsa bloklar renkli basit şekillerle çizilir.
- Ayarlar ve son açılanlar listesi `%APPDATA%\YukasuBuildLooker` içinde saklanır.
- `samples/` klasöründe her formattan test dosyası var.
