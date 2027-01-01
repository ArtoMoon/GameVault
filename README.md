<div align="center">

  <img src="assets/logo.png" width="112" height="112" alt="GameVault Logo" />

  # GameVault

  **Ultra-Lightweight Native C++20 Desktop Gaming Account Manager & Command Center.**

  [![GitHub Release](https://img.shields.io/badge/Release-v0.5.0-6366f1?style=for-the-badge&logo=github)](https://github.com/ArtoMoon/GameVault/releases/latest)
  [![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)](https://isocpp.org/)
  [![Windows](https://img.shields.io/badge/Windows-10%2F11_x64-0078D6?style=for-the-badge&logo=windows&logoColor=white)](https://github.com/ArtoMoon/GameVault/releases/latest)
  [![Setup Size](https://img.shields.io/badge/Setup-1.21_MB-34d399?style=for-the-badge)](https://github.com/ArtoMoon/GameVault/releases/latest)
  [![License](https://img.shields.io/badge/License-MIT-94a3b8?style=for-the-badge)](LICENSE)

  <p align="center">
    Track, filter, sort, and synchronize your gaming accounts across <b>Riot Games</b>, <b>Steam (CS2)</b>, <b>Albion Online</b>, and custom platforms — powered by a single native <b>C++20</b> executable with zero Node.js, zero Electron, and atomic local JSON storage.
  </p>

  <p align="center">
    <a href="https://github.com/ArtoMoon/GameVault/releases/latest"><b>📥 Download v0.5.0 Setup (1.21 MB)</b></a> •
    <a href="#-preview">Preview</a> •
    <a href="#-whats-new-in-v050">What's New</a> •
    <a href="#-build-from-source-c20">Build from Source</a>
  </p>

</div>

---

## 🖼️ Preview

<div align="center">
  <img src="docs/screenshots/dashboard-demo.png" alt="GameVault v0.5.0 Dashboard Preview" width="100%" />
</div>

---

## 🚀 What's New in v0.5.0

- **⚡ Pure C++20 Native Rewrite:** Completely removed Node.js, Next.js, React, and Electron. Ships as a single **1.43 MB** standalone binary (**1.21 MB** NSIS installer) with **39% lower Private RAM** usage.
- **🎨 Modern Obsidian UI:** Per-platform ambient aurora glow, bespoke SVG iconography, Windows 11 dark titlebar (`DWMWA_USE_IMMERSIVE_DARK_MODE`), and **Grid Cards / List** view toggle.
- **🏅 Embedded Rank Emblems & Live Profile Icons:** All 10 official LoL rank emblems (`Iron` → `Challenger`) are embedded inside the `.exe`; live DataDragon + CommunityDragon fallback ensures brand-new summoner icons (`7000+`) always load.
- **🔎 Smart Filtering & Sorting:**
  - Server/Region chips (`TR`, `EUW`, `EUNE`, `NA`, `EUROPE`, etc.) with colored region badges
  - Status tabs (`All / Active / Available / Leveling / Archived`)
  - Category filter & sorting (`Rank`, `Level`, `Name`, `Recent`) + `Ctrl+K` quick search
- **📦 CS2 Weekly Case Center:** Wednesday `01:00 UTC` (`04:00 TRT`) reset countdown, progress bar, and 4-week claim matrix.
- **💾 Atomic Local JSON Store:** Zero-setup portable data stored in `%APPDATA%\GameVault\gamevault.json`.

---

## 📊 Performance Comparison (v0.4.x vs v0.5.0 C++20)

| Metric | Legacy v0.4.x (Tauri + Node + Next.js) | **GameVault v0.5.0 (Native C++20)** | Improvement |
| --- | ---: | ---: | --- |
| **Installed Disk Size** | 158.15 MB | **1.43 MB** (`1.21 MB` Setup) | **~110× smaller** |
| **Background Node.js Server** | 123.1 MB Private RAM | **None (Removed)** | **−123.1 MB** |
| **Total Private RAM** | 415.8 MB | **253.7 MB** | **−39% RAM** |
| **Startup** | Local HTTP server boot | **Instant** | **0 local ports** |

---

## 📥 Download (Windows x64)

Get the latest release directly from GitHub:

- 👉 **[GameVault-Setup-0.5.0.exe](https://github.com/ArtoMoon/GameVault/releases/latest)** *(1.21 MB — Recommended, includes Desktop & Start Menu shortcuts, Uninstaller, and auto-cleans legacy v0.4.x files)*
- 👉 **[GameVault-Portable-0.5.0.exe](https://github.com/ArtoMoon/GameVault/releases/latest)** *(1.43 MB — Standalone portable `.exe`, no installation needed)*

---

## 🛠️ Build from Source (C++20)

### Prerequisites
- Windows 10/11 x64 with Microsoft Edge WebView2 Runtime (pre-installed on Windows 11)
- [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/) (`Desktop development with C++`)
- `CMake` (3.20+) & `Ninja`
- Optional: [NSIS](https://nsis.sourceforge.io/) (`makensis`) to build the Setup `.exe`

### Build Steps
```powershell
# Configure & build release binary (MSVC 2022 x64 Developer Prompt)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build

# Optional: build Windows Setup installer
makensis installer.nsi
```

Outputs:
- Native executable: `build/GameVault.exe`
- Windows Setup installer: `dist/GameVault-Setup-0.5.0.exe`

---

## 📁 Project Structure

```text
├── CMakeLists.txt      # MSVC C++20 + static WebView2 + WinHTTP build config
├── installer.nsi       # NSIS LZMA Windows Setup script (TR / EN)
├── assets/             # App icon, logo, and 10 official LoL rank emblems
├── docs/screenshots/   # Demo screenshots
└── src/
    ├── main.cpp        # Win32 dark window, WebView2 COM host, async API threads
    ├── store.hpp       # Atomic local JSON store (%APPDATA%\GameVault\gamevault.json)
    ├── api.hpp         # Native WinHTTP Riot Games API & Albion Online API client
    ├── app.rc          # Embedded icon, ui.html, and 10 official rank PNG emblems
    └── ui.html         # Self-contained modern Obsidian UI (0 CDN, 0 React)
```

> Legacy Next.js / Tauri v2 source code is archived on the [`eski`](https://github.com/ArtoMoon/GameVault/tree/eski) branch.

---

## ⚖️ Legal Disclaimer

*GameVault is an independent third-party tool and is not affiliated with, endorsed by, or sponsored by Riot Games, Sandbox Interactive (Albion Online), Valve (Steam), or any other game publisher. All trademarks belong to their respective owners.*

## 📝 License

Licensed under the [MIT License](LICENSE).
