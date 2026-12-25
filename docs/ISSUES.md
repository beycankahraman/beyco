# Beyco Roadmap & Issues

Tracking major feature milestones and platform support for **Beyco**.

---

## BEY-1: GNOME Shell Live Wallpaper Bridge
- **Title:** GNOME Shell Wallpaper Bridge Extension (`beyco-desktop-bridge`)
- **Description:** Build a companion GNOME Shell extension that automatically detects the `BeycoCanvas` window in Mutter, places it behind desktop icons and normal application windows (live wallpaper layer), keeps it pinned to the user's selected monitor across all workspaces, hides it from Alt+Tab / Overview / taskbar, and enables mouse click-through onto desktop icons while keeping Beyco's system tray control panel responsive.
- **Status:** Completed
- **CompleteTime:** 2026-12-24 22:34

---

## BEY-2: Ubuntu AppCenter (Snap Store) Publishing
- **Title:** Ubuntu AppCenter (`core26` / `strict` Snap) Packaging & Store Release
- **Description:** Finalize `snap/snapcraft.yaml` for Ubuntu 26.04 (`core26`, `strict` confinement), verify hardware-accelerated OpenGL 3.3 Core and native PipeWire (`audio-record`, `pipewire`) permissions inside the Snap sandbox, register `beyco` on Snap Store, request `audio-record` auto-connection on Snapcraft Forum, prepare AppCenter icons/screenshots/metadata, publish `v1.0.0` to `stable`, and add GitHub Actions automated release workflow.
- **Status:** Completed
- **CompleteTime:** 2026-12-24 23:21 (Snap Store Revision 1 live on `beta`; awaiting Canonical public name & `auto-connect` review to promote to `stable`)

---

## BEY-3: Debian Native Packaging & Multi-Distro Linux Support
- **Title:** Debian (`.deb` / Flatpak) Packaging & Multi-Distro Support
- **Description:** Add Debian packaging (`debian/` / CPack `.deb` generator) and/or Flathub Flatpak manifest so Beyco installs natively on Debian 12/13, Linux Mint, Fedora, and Arch without requiring Snap. Verify compatibility with PipeWire and optional PulseAudio fallback on older Debian environments.
- **Status:** Completed
- **CompleteTime:** 2026-12-24 23:53 (CPack `.deb` packaging with `dpkg-shlibdeps` + automated GitHub Actions Debian 13 & Ubuntu 24.04 `.deb` release workflow)

---

## BEY-4: Windows 10/11 Cross-Platform Support
- **Title:** Windows 10/11 Port (WASAPI Loopback Audio & Desktop Wallpaper Layer)
- **Description:** Split `src/audio/` into platform backends by implementing `AudioCapture_wasapi.cpp` (Windows WASAPI Loopback capture for system speaker output + output device selection), add `#ifdef _WIN32` single-instance support, integrate Windows `WorkerW` desktop background embedding for multi-monitor wallpaper mode, and configure Windows CMake + installer packaging.
- **Status:** Completed
- **CompleteTime:** 2026-12-25 15:14 (Native WASAPI Loopback with live device hotplug, Windows 10/11 24H2+ `WorkerW` wallpaper mode with DPI-exact `MONITORINFOEXW`, `beyco.ico`/`.rc`, and automated `windows-latest` MSVC GitHub Actions portable `.zip` release workflow)
