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
- Dosyayı pencereye **sürükle-bırak**
- **Ctrl+O** ile dosya seç
- Veya dosyaya sağ tık → *Birlikte aç* → `YukasuBuildLooker.exe` (varsayılan yapılabilir)

## Kontroller
| Tuş | İşlev |
|---|---|
| Sol tık sürükle | Döndür |
| Sağ / orta tık sürükle (veya Shift + sol tık) | Kaydır |
| Tekerlek | Yakınlaş / uzaklaş |
| W A S D, Space / Shift | Hareket (Ctrl = hızlı) |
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
- `samples/` klasöründe her formattan test dosyası var.
