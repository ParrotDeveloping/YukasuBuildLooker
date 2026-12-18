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
- Programı şematiksiz açınca **ana menü** gelir: *Şematik Aç*, *Son açılanlar* (son 10 dosya, 1-9 tuşlarıyla da açılır), *Ayarlar*, *Güncellemeleri denetle*.
- Dosyayı pencereye **sürükle-bırak**
- **Ctrl+O** ile dosya seç
- Veya dosyaya sağ tık → *Birlikte aç* → `YukasuBuildLooker.exe` (varsayılan yapılabilir)
- Şematik açıkken **Esc** menüyü açar/kapatır.

## FPS modu
**V** tuşuna bas: fare imleci gizlenir, fareyle etrafa bakarsın, **W A S D** ile yürür, **Space / Shift** ile yükselip alçalırsın (**Ctrl** = 3 kat hızlı, **tekerlek** = hız ayarı). **V** veya **Esc** ile çıkılır. Fare hassasiyeti ve hız *Ayarlar*'dan değiştirilebilir.

## Güncelleme
Program açılışta GitHub'daki son sürümü denetler (Ayarlar'dan kapatılabilir). Yeni sürüm varsa sağ üstte yeşil bir buton çıkar; **tek tıkla** indirir (SHA256 ile doğrular), kendini değiştirir ve yeniden açılır. Açık olan şematik de yeniden açılır.

## Kontroller
| Tuş | İşlev |
|---|---|
| Sol tık sürükle | Döndür |
| Sağ / orta tık sürükle (veya Shift + sol tık) | Kaydır |
| Tekerlek | Yakınlaş / uzaklaş |
| W A S D, Space / Shift | Hareket (Ctrl = hızlı) |
| V | FPS modu (fare ile bak, WASD ile yürü) |
| Esc | Menü / FPS modundan çık |
| PgUp / PgDn, ↑ / ↓ | Katman yukarı / aşağı (Ctrl = 10'ar) |
| L | Tek katman modu (katman katman inşa etmek için) |
| Home / End | Tüm katmanlar / en alt katman |
| M | Malzeme listesi (adet + stack sayısı) |
| F | Kamerayı yapıya sığdır |
| G | Izgara / sınır kutusu |
| B | Açık / koyu arka plan |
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
  2. Kurulu değilse program ilk açılışta, dokuları **Mojang'ın resmi sunucusundan** indirmeyi teklif eder (tek tık, ~40 MB, sadece bir kez). Dosya SHA1 ile doğrulanır ve `%APPDATA%\YukasuBuildLooker` klasörüne kaydedilir. "Hayır" dersen sonradan **T** tuşuyla indirebilirsin.
  3. Başka bir launcher kullanıyorsan **Ctrl+J** ile `.jar` seçebilirsin.
- Sandık, yatak, tabela, kafa, bayrak gibi oyunda "entity" olarak çizilen bloklar basit kutu olarak gösterilir.
- Jar yoksa veya **T** ile kapatılırsa bloklar renkli basit şekillerle çizilir.
- Ayarlar ve son açılanlar listesi `%APPDATA%\YukasuBuildLooker` içinde saklanır.
- `samples/` klasöründe her formattan test dosyası var.
