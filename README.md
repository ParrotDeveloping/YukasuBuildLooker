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
- **Dokular:** Program açılırken `%APPDATA%\.minecraft\versions` içindeki en yeni Minecraft sürümünü bulur. Dokuları ve blok modellerini o `.jar` dosyasından okur, yani bloklar oyundaki gibi çizilir. Dokular programın içinde gelmez (telifli). Minecraft bulunamazsa ya da başka bir launcher kullanıyorsan **Ctrl+J** ile `.jar` seçebilirsin; seçim `%APPDATA%\YukasuBuildLooker\jar.txt` dosyasına kaydedilir.
- Sandık, yatak, tabela, kafa, bayrak gibi oyunda "entity" olarak çizilen bloklar basit kutu olarak gösterilir.
- Jar yoksa veya **T** ile kapatılırsa bloklar renkli basit şekillerle çizilir.
- `samples/` klasöründe her formattan test dosyası var.
