# Beyco

Ubuntu 26.04 LTS (Wayland / GNOME) için **C++20 + Qt 6 + OpenGL 3.3 Core** ile geliştirilen, düşük CPU/GPU tüketimli, gerçek zamanlı sistem sesi görselleştiricisi.

## Özellikler
- **3 Donanım Hızlandırmalı OpenGL 3.3 Stili:** Ateş (`StyleGL1`), Aurora (`StyleGL2`), Aurora Neon (`StyleGL3`) — sıfır piksel kopyalı (`QOpenGLWindow`), VSync kilitli ve sessizlikte otomatik uyku modlu.
- **Adaptif Ses Ölçekleme:** PipeWire / PulseAudio sistem ses çıkışı (`monitor`) yakalama, son ~90 karelik (1–2 sn) kayan pencere min/max normalizasyonu.
- **6 Satırlı Kompakt Kontrol Menüsü (Tray & Dışarı Tıkla-Kapat):**
  1. Stil (`◀ / ▶`)
  2. Bar Sayısı (`8 – 25`, `◀ / ▶`)
  3. Opaklık (`%0 – %90`, `◀ / ▶`)
  4. Ses Çıkış Cihazı (`Otomatik` veya belirli hoparlör/kulaklık, `◀ / ▶`)
  5. Ekran (`Ekran 1..N`, `◀ / ▶`)
  6. Uygulamayı Kapat
- **Kalıcı Ayarlar:** `$XDG_CONFIG_HOME/beyco/config.json` dosyasında otomatik saklanır.
- **MIT Lisansı:** Özgür, açık kaynaklı ve Ubuntu AppCenter (Snap `core26`) uyumlu.

## Derleme (Ubuntu 26.04)

```bash
sudo apt update && sudo apt install -y \
  cmake g++ pkg-config \
  qt6-base-dev qt6-wayland libgl-dev libpulse-dev libkissfft-dev

cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
./build/beyco
```

## Dokümantasyon
- Mimari tasarım, yol haritası ve AppCenter yayınlama rehberi: `docs/Beyco_Proje_Plani_ve_Yol_Haritasi.pdf`
