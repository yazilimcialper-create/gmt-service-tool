# GMT — Ground Maintenance Tool

CAN ve CCP 2.1 kullanan bir yer bakım (servis) aracı. Dahili **sanal ECU** sayesinde bir cihaza bağlı olmadan da çalışır: ECU'ya bağlanır, DAQ ile canlı veri akışı başlatır, kayıt indirir ve anlamlandırır, kalibrasyon ve yazılım güncellemesi yapar.

## Özellikler
- CCP 2.1 master (CONNECT, seed/key, SET_MTA/UPLOAD/DNLOAD, DAQ/ODT, PROGRAM, BUILD_CHKSUM)
- Sanal ECU (Qt `virtualcan` üzerinde): 8 canlı sinyal, sayaçlar, olay kaydı, RTC, flash bellek
- Canlı veri tablosu ve trend grafiği, kalibrasyon, sayaçlar, kayıtlar, bellek ve CAN izleme sekmeleri
- Yetki menüsü: **User** / **Admin** (admin işlemleri: kalibrasyon yazma, sayaç sıfırlama, kayıt silme, yazılım güncelleme)
- RTC güncelleme (PC saatini ECU'ya yazar; GMT'ye özel CCP komutları 0x40–0x44)
- İşlem geçmişi penceresi (`%APPDATA%\GMT\GMT\gmt_gecmis.jsonl`)
- Hakkında penceresi: derleyici, Qt ve CMake sürümleri derleme sırasında otomatik yazılır

> Admin şifresi (`1234`) yalnızca demo amaçlıdır; gerçek kullanımda değiştirilmelidir.

## Gereksinimler
- Qt 6.8.3 + **Qt SerialBus** ve **Qt SerialPort** modülleri
- Derleyicilerden biri:
  - MinGW 13.1 (Qt kiti `mingw_64`)
  - MSVC 2022 (Qt kiti `msvc2022_64`)
  - LLVM-MinGW 17.0.6 (Qt kiti `llvm-mingw_64`)
- CMake 3.16+ ve Ninja

## Derleme
| Derleyici | Komut | Çıktı |
|---|---|---|
| MinGW | `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64` ve `cmake --build build` | `build\gmt.exe` |
| MSVC | `build_msvc.bat` | `build-msvc\gmt.exe` |
| LLVM-MinGW | `build_llvm.bat` | `build-llvm\gmt.exe` |

Betikler derledikten sonra `windeployqt` ile gerekli Qt dosyalarını exe'nin yanına kopyalar.

## Çalıştırma
- `gmt.exe` — normal açılış, "Bağlan" ile sanal ECU'ya bağlanılır
- `gmt.exe --auto` — açılışta sanal ECU'ya bağlanır ve veri akışını başlatır

Aynı anda yalnızca bir GMT'yi `--auto` ile açın (sanal CAN hattı paylaşılır).

## Kurulum dosyaları (setup)
`make_setups.bat` Qt Installer Framework 4.7 ile üç derleme için ayrı offline setup üretir (`setups\`). Setup'lar yönetici izni istemez; kullanıcı klasörüne (`%LOCALAPPDATA%\Programs\GMT\<derleyici>`) kurulur, kısayollar kullanıcının Başlat menüsüne ve masaüstüne eklenir. Yapılandırma `installer\make_setups.ps1` içindedir.

## Klasör yapısı
- `src/ccp` — CCP tanımları, master, ölçüm
- `src/ecu` — sanal ECU, bellek haritası, yazılım paketi (.gmtsw)
- `src/common` — CAN soyutlaması
- `apps/gmt` — arayüz (ana pencere, servis sayfaları, yetki, geçmiş, hakkında)
- `cmake` — derleme bilgisi şablonları
- `installer` — setup üretim betiği
