# AROMA-Next-Installer (ANI)

**Next-generation 64-bit Android Touch Installer, Preflight Safety Guard & Rescue Platform** — built for both **Custom Recovery (DRM/KMS)** and **booted Android 10–17 (`BOOTMODE=1` GPU Canvas)** across Magisk, KernelSU, and APatch.

[![Website](https://img.shields.io/badge/Website-IBM%20Carbon%20Portal-0F62FE?style=flat-square)](https://miustone.github.io/AROMA-Next-Installer/)
[![Latest Release](https://img.shields.io/github/v/release/Miustone/AROMA-Next-Installer?style=flat-square&color=0F62FE)](https://github.com/Miustone/AROMA-Next-Installer/releases/latest)
[![Build](https://img.shields.io/github/actions/workflow/status/Miustone/AROMA-Next-Installer/build.yml?branch=main&style=flat-square&label=NDK%20Build)](https://github.com/Miustone/AROMA-Next-Installer/actions/workflows/build.yml)
[![License](https://img.shields.io/badge/License-Apache%202.0-262626?style=flat-square)](LICENSE)

> **Visit the interactive IBM Design Language portal:** **[miustone.github.io/AROMA-Next-Installer](https://miustone.github.io/AROMA-Next-Installer/)**

---

## Key Capabilities

- **Dual-Environment 60–120 Hz Touch GUI:** 32-bit `ARGB8888` + ARM NEON rendering over atomic **DRM/KMS** in Custom Recovery and zero-APK **Hardware GPU Canvas (`AniBridge`)** in booted Android 10–17 (with automatic Volume-Key fallback).
- **5-Phase Live Install & Dry-Run Mode:** `Verify → Backup → Extract → Patch → Finish` timeline with smoothed ETA, live `/proc/<pid>/io` speed, 1-tap collapsible terminal log, safe Abort, and zero-write **Dry-Run Simulation**.
- **Built-In Preflight & Safety Guard:** Pure-C RFC 6234 **SHA-256** verification, battery/free-space checks, automatic `boot` / `init_boot` / `dtbo` mini-snapshots (`manifest.sha256`), and **1-Tap Snapshot Rollback** in ANF.
- **ANF Filemanager & Root Module Deep-Integration:** Magisk / KernelSU / APatch module management, `[WebUI]` & `[Action]` detection, live `action.sh` runner, and cross-module file conflict scanning.
- **Modern UI & Developer Ergonomics:** Persistent top-bar **Settings Gear** + Android Material 3 Settings Hub, Gboard-style Touch Keyboard, **6 slim procedural themes** (AMOLED, Material Dark/Light, High-Contrast, Nord, **IBM Carbon**), `.lang.json` localization (EN/DE), declarative `ani-wizard.json`, TLS + SHA-256-pinned `download_file()`, and **100% legacy Edify backwards compatibility**.

---

## Flashable Packages

| Package | Audience | Direct Download |
|---|---|---|
| **`AROMA-Next-Installer.zip`** | ROM & Kernel Developers | [Download Latest](https://github.com/Miustone/AROMA-Next-Installer/releases/latest/download/AROMA-Next-Installer.zip) |
| **`AROMA-Next-Demo.zip`** | Full Interactive Feature Showcase | [Download Latest](https://github.com/Miustone/AROMA-Next-Installer/releases/latest/download/AROMA-Next-Demo.zip) |
| **`AROMA-Next-Filemanager.zip`** | Standalone ANF & Rescue Toolkit | [Download Latest](https://github.com/Miustone/AROMA-Next-Installer/releases/latest/download/AROMA-Next-Filemanager.zip) |
| **`AROMA-Next-Magisk-Template.zip`** | Magisk / KernelSU / APatch Devs | [Download Latest](https://github.com/Miustone/AROMA-Next-Installer/releases/latest/download/AROMA-Next-Magisk-Template.zip) |

---

## Repository Structure

```text
AROMA-Next-Installer/
├── src/               # Core C Engine (UI, DRM/KMS, ANF, Edify, Preflight/SHA-256)
├── android-bridge/    # Android 10–17 GPU Hardware Canvas Bridge (AniBridge.java)
├── assets/            # Base ZIP payload (6 themes, 7 OFL fonts, sounds, .lang.json)
├── templates/         # All flashable ZIP templates
│   ├── demo/          # AROMA-Next-Demo.zip
│   ├── magisk/        # AROMA-Next-Magisk-Template.zip
│   └── filemanager/   # AROMA-Next-Filemanager.zip
├── docs/              # Developer Wiki (docs/WIKI.md), JSON examples & community docs
├── site/              # IBM Design Language (Carbon v11) GitHub Pages website
├── screenshots/       # Hardware-verified Pixel 7 Pro & Recovery captures
├── tests/             # Host C unit test suite (Edify parser, JSON wizard, memory)
└── .github/workflows/ # NDK r27c CI, combined changelog releases & Pages deploy
```

---

## Documentation & Building

- **Live Project Portal:** [miustone.github.io/AROMA-Next-Installer](https://miustone.github.io/AROMA-Next-Installer/)
- **Complete Developer Wiki:** [docs/WIKI.md](docs/WIKI.md)
- **Declarative JSON Wizard Example:** [docs/examples/ani-wizard.json](docs/examples/ani-wizard.json)
- **Full Release History:** [CHANGELOG.md](CHANGELOG.md)
- **Build Locally:** `ndk-build NDK_PROJECT_PATH=. APP_BUILD_SCRIPT=Android.mk NDK_APPLICATION_MK=Application.mk -j$(nproc)` (or `python3 build.py`)

Licensed under the [Apache License 2.0](LICENSE).
