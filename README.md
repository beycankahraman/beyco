# Beyco

A lightweight, hardware-accelerated, real-time system audio spectrum visualizer for **Linux (Ubuntu / Debian)** and **Windows 10/11** written in **C++20**, **Qt 6**, **OpenGL 3.3 Core**, native **PipeWire** (Linux), and native **WASAPI Loopback** (Windows).

## Features
- **28 Hardware-Accelerated OpenGL 3.3 Core Styles:**
  - *Classic & Glow Bars:* Fire, Aurora, Aurora Neon, Classic VU + Peak, Neon Prism, Glass Pillars + Peak, Mirror Aurora 70/30
  - *GPU Particle Sparks:* Ice Sparks, Volcano Sparks
  - *LED Matrix & Horizontal:* LED Matrix, Mirror LED Matrix, Horizontal Mirror Wave
  - *True Stereo (L/R Independent FFT):* Stereo Horizontal (L ⇄ R), Stereo Dual-Wing + Mirror, Winamp Scope Ribbons, 3D Rotating Bars
  - *Circular, Lightning & Organic:* Lightning Ring, Circular Spectrum, Radial Dotted Wave, Kick Pump & Stars, Shockwave Rings, Spectral Mandala
  - *3D Perspective, Wireframe & Retro Winamp:* 3D Wave Terrain, 3D Rotating Bars, 3D Radial Disc, Spiral Vortex Mesh, Neon Tunnel Warp, Hyperspace Lasers, Cyber Core Cylinder, Winamp Scope Ribbons
- **Native System Audio Capture:**
  - *Linux:* Native PipeWire (`libpipewire-0.3`, `stream.capture.sink = true`) with live speaker/headphone output selection.
  - *Windows 10/11:* Native WASAPI Loopback (`IMMDeviceEnumerator` + `AUDCLNT_STREAMFLAGS_LOOPBACK`) with live output device selection and hotplug support.
- **Adaptive Per-Band Normalization:** 4096-point FFT (KissFFT on Linux, built-in radix-2 FFT on Windows) with smooth EMA (99%/1%) per-band ceiling adaptation so bars remain lively across volume changes within 1–2 seconds.
- **Ultra-Low CPU & GPU Footprint:** Direct-to-swapchain `QOpenGLWindow` (zero pixel copies), VSync-locked rendering, pre-allocated GPU buffers, and automatic silence sleep mode.
- **Compact Floating Control Panel (System Tray & Click-Outside Dismiss):**
  1. Style (`◀ / ▶`, 28 styles, hold-to-repeat)
  2. Bar Count (`◀ / ▶`, 8–50 bars, default 20, hold-to-repeat)
  3. Opacity (`◀ / ▶`, 20%–100% pure black background, default 80%, hold-to-repeat)
  4. Audio Output (`◀ / ▶`, automatic or any connected audio output device)
  5. Display (`◀ / ▶`, multi-monitor switching)
  6. Mode (`◀ / ▶`, toggle live between Live Wallpaper (GNOME / Windows) and Desktop Window)
  7. Quit Beyco
- **Persistent Settings:** Automatically saved per user (`$XDG_CONFIG_HOME/beyco/config.json` on Linux, `%APPDATA%\Beycan.Net\Beyco\config.json` on Windows).
- **MIT Licensed** with **Windows 10/11 portable builds**, **Ubuntu AppCenter** (`core26` / `strict` Snap), and **Debian/Ubuntu (`.deb`)** packaging.

## Installation

### Windows 10 / 11 (Portable `.zip`)
Download `Beyco-v*-win64.zip` from [GitHub Releases](https://github.com/beycankahraman/beyco/releases), extract it anywhere, and launch `beyco.exe`. Beyco automatically embeds into the Windows desktop wallpaper layer (`WorkerW`) behind your desktop icons and places a control icon in the system tray (switch live between **Wallpaper (Windows)** and **Desktop Window** anytime).

### Debian, Ubuntu, Linux Mint, Pop!_OS (`.deb`)
Download the latest `.deb` package for your distribution from [GitHub Releases](https://github.com/beycankahraman/beyco/releases) and install it with:

```bash
sudo apt install ./beyco_*.deb
```

### Ubuntu AppCenter (Snap)
```bash
sudo snap install beyco
```
*(During beta testing, if audio permissions are not yet auto-connected: `sudo snap connect beyco:audio-record && sudo snap connect beyco:pipewire`.)*

## Build from Source (Ubuntu / Debian)

```bash
sudo apt update && sudo apt install -y \
  cmake g++ pkg-config \
  qt6-base-dev qt6-wayland libgl-dev libpipewire-0.3-dev libkissfft-dev

cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j"$(nproc)"
./build/beyco
```

## Build from Source (Windows 10 / 11 — MSVC + Qt 6)

```powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="C:\Qt\6.8.3\msvc2022_64"
cmake --build build --parallel
.\build\beyco.exe
```

## Build & Install Debian (`.deb`) Package

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j"$(nproc)"
cpack --config build/CPackConfig.cmake -G DEB
sudo apt install ./beyco_*.deb
```

## GNOME Shell Live Wallpaper Mode (Optional — Ubuntu 26.04 / GNOME 46–50)
To place Beyco permanently behind desktop icons and normal windows on GNOME Wayland with full mouse click-through:

```bash
./gnome-extension/install.sh
```

Log out and log back in once so GNOME Shell discovers the new extension, then enable it:

```bash
gnome-extensions enable beyco-desktop-bridge@beycan.net
```

Beyco automatically detects the active bridge over session D-Bus (`net.beycan.BeycoBridge`), switches to full-monitor click-through wallpaper mode, and hides itself from Overview and Alt+Tab.

## Roadmap & Issues
See [docs/ISSUES.md](docs/ISSUES.md) for tracked milestones (`BEY-1`..`BEY-4`).

## License
MIT License — see [LICENSE](LICENSE) and [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).
