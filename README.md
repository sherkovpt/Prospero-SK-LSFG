<p align="center">
  <img src="assets/banner.png" alt="Prospero-SK-LSFG: 2x LSFG frame generation for GTA VI on PS5" width="100%">
</p>

<p align="center">
  <a href="https://github.com/sherkovpt/Prospero-SK-LSFG/releases/latest"><img src="https://img.shields.io/github/v/release/sherkovpt/Prospero-SK-LSFG?style=for-the-badge&color=ff3d99&label=release" alt="Latest release"></a>
  <a href="https://github.com/sherkovpt/Prospero-SK-LSFG/releases"><img src="https://img.shields.io/github/downloads/sherkovpt/Prospero-SK-LSFG/total?style=for-the-badge&color=b373ff" alt="Downloads"></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/sherkovpt/Prospero-SK-LSFG?style=for-the-badge&color=2ed9ff" alt="License: GPL-3.0"></a>
  <br>
  <img src="https://img.shields.io/badge/platform-PS5%20base-1a1033?style=for-the-badge" alt="Platform: base PS5">
  <img src="https://img.shields.io/badge/firmware-13.60-1a1033?style=for-the-badge" alt="Firmware 13.60">
  <img src="https://img.shields.io/badge/GTA%20VI-PPSA38500%2001.002.001-1a1033?style=for-the-badge" alt="GTA VI PPSA38500 01.002.001">
  <img src="https://img.shields.io/badge/output-4K%20%C2%B7%20120%20Hz%20%C2%B7%20VRR-1a1033?style=for-the-badge" alt="4K, 120 Hz, VRR">
</p>

<p align="center">
  <b>2× LSFG frame generation for GTA VI on a jailbroken base PS5</b><br>
  with an in-game menu, a live status bar and PS Patch System XML game patches.
</p>

<p align="center">
  <a href="https://github.com/sherkovpt/Prospero-SK-LSFG/releases/latest"><b>Download</b></a> ·
  <a href="#quick-start"><b>Quick start</b></a> ·
  <a href="#make-your-losslesspack"><b>Make your pack</b></a> ·
  <a href="docs/OVERLAY-AND-GAME-PATCHES.md"><b>Menu reference</b></a>
</p>

---

## What's new

### v0.1.6 · 9 December 2026

- **Character fix works through explosions, fire and smoke:** the player's head no longer cuts there.
- **Lighter:** the character fix costs less GPU time, and none at all when it is off.
- **Smaller status bar:** a small see-through bar at the top centre that no longer covers the health bar.

### v0.1.5 · 9 December 2026

- **Character fix:** no more cuts and flicker on the player's head and hair in generated frames when
  the camera turns fast. On by default; the menu's new **Character fix** row turns it off.

### v0.1.4 · 8 December 2026

- **CPU use and RAM on the status bar.**
- **Correct colours in HDR:** the menu and the status bar are no longer too bright.
- **LSFG starts sooner** after loading into the game.
- **XML patches page:** full descriptions, and a warning when two patches should not be on together.

### v0.1.3 · 8 December 2026

- **Notifications now show the Prospero-SK-LSFG icon.**

### v0.1.2 · 8 December 2026

- **New name: Prospero-SK-LSFG.** The menu and PS5 notifications show the new name, and the payload
  file is now `prospero-sk-lsfg.elf`. Your settings and `lossless.pack` stay as they are.

### v0.1.1 · 8 December 2026

- **Frame generation starts sooner after you load into the game**, up to about 45 seconds sooner.

### v0.1.0 · 8 December 2026

- First stable release: in-game menu, frame rates 30 / 60, 40 / 80 and 50 / 100, FPS lock, status bar,
  settings saved at once, and PS Patch System XML patches.

All versions: [releases page](https://github.com/sherkovpt/Prospero-SK-LSFG/releases).

## Features

| | |
| --- | --- |
| 🎞️ **Frame generation** | One LSFG frame between every two real frames, at a fixed 4K output. The game's render scale moves between 40 % and 50 % to hold the frame rate. |
| 🧍 **Character fix** | In every generated frame the player is taken from the real frame, so her head and hair do not cut or flicker when the camera turns fast. It uses the game's own depth and motion. |
| 🎮 **In-game menu** | Hold **L1 + R1 + Touchpad**. Turn frame generation on and off, pick the frame rate, set the FPS lock, show the status bar, switch the character fix and the game patches. Changes are saved at once. |
| ⏱️ **Frame rate** | **30 / 60**, **40 / 80** or **50 / 100** (real / shown). The FPS lock holds 30 or 50 exactly; 40 / 80 runs uncapped (40+). |
| 📊 **Status bar** | A small see-through bar at the top centre: game and LSFG FPS, target, render scale, CPU temperature and SoC (GPU) temperature. |
| 🧩 **Game patches** | The built-in ones (weather fix, motion blur, graphics) and your own **PS Patch System XML** files, applied at launch. The PS Patch System itself is not needed. |
| 🌈 **HDR and SDR** | The display format is picked from the game's buffers, for PS5 HDR Off or Always On. |

## What you need

| Item | Tested setup |
| --- | --- |
| Console and game | Base PS5, firmware 13.60; GTA VI PPSA38500, version 01.002.001 |
| Jailbreak | OnionHEN with kstuff 1.15; payloads loaded with Web File Manager or Payload Manager |
| Display | 4K output, 120 Hz and VRR |
| Generator | Your own private `lossless.pack`, built from a `Lossless.dll` you own (Lossless Scaling 3.2.2 or newer) |

> [!IMPORTANT]
> Neither the Lossless Scaling DLL nor its shaders are distributed here. You make the pack yourself
> from your own DLL, with the converter below, and you keep it private.

## Make your lossless.pack

1. Install [Lossless Scaling on Steam](https://store.steampowered.com/app/993090/Lossless_Scaling/)
   and find **`Lossless.dll`** in its folder. On Windows this is usually
   `C:\Program Files (x86)\Steam\steamapps\common\Lossless Scaling\Lossless.dll`; on Linux,
   `~/.local/share/Steam/steamapps/common/Lossless Scaling/Lossless.dll`. Do not pick `lsfg-vk.dll`.
2. Download `prospero-sk-lsfg-dll-converter.zip` from the
   [latest release](https://github.com/sherkovpt/Prospero-SK-LSFG/releases/latest), or build it yourself
   (see [Build](#build)). **Extract** it; Python 3 is required.
3. On Windows, double-click `start-builder.bat`. On Linux or macOS, run `sh start-builder.sh` in the
   extracted folder. A page opens in your browser.
4. Select or drop your `Lossless.dll`, wait for **Done**, then click **Download lossless.pack**. The
   DLL is processed in your browser and is not uploaded anywhere. The page loads Pyodide from
   jsDelivr, so it needs internet access.
5. With GTA VI closed, copy the file to the PS5 with Web File Manager or FTP, into the folder
   **`/data/lpz`**. Create the `lpz` folder inside `/data` if it is not there yet. Some FTP servers show
   the same folder as `/user/data/lpz`.

> [!IMPORTANT]
> The pack must end up exactly here, with this name:
>
> ```text
> /data/lpz/lossless.pack
> ```
>
> Keep the name `lossless.pack`, in lower case. If the browser saved it as `lossless (1).pack` or
> similar, rename it. Without the pack, the payload shows *"copy your private lossless.pack to
> /data/lpz first"* and does not start.

A pack made by the gk-lzp-lsfg v0.9 converter works too: the format is the same (no-Guard, ABI 2).
Do not use upstream LPZ Framegen's builder: it makes its Guard pack, not the one Prospero-SK-LSFG needs. If
the pack is missing or invalid, the payload stops before patching the game.

## Quick start

1. Check that your pack is at **`/data/lpz/lossless.pack`** (see [Make your lossless.pack](#make-your-losslesspack)).
2. Cold boot with GTA VI closed. Do not load the FPS Unlocker, the PS Patch System or another
   frame-generation payload: they patch the same code.
3. Set PS5 **120 Hz Output** and **VRR** to Automatic, and keep the output at 4K.
4. Load `prospero-sk-lsfg.elf`, then start GTA VI and load Story Mode. Frame generation starts once
   gameplay is on screen.
5. Open the menu with **L1 + R1 + Touchpad**. The frame rate and game patches apply at the next
   launch; the rest applies at once.
6. After closing the game, cold reboot before playing again (one game session per boot).

Logs are written to `/data/lpz/auto.txt`, `boot3.txt` and `mihawk.txt`. The menu and patch settings
are stored in `/data/lpz/gk-menu.txt` and `/data/lpz/gk-patches.txt`. The full menu reference is in
[docs/OVERLAY-AND-GAME-PATCHES.md](docs/OVERLAY-AND-GAME-PATCHES.md).

### PS5 Payload Manager

In Payload Manager, open **Settings → Manage Sources → Add Source** and enter:

```text
https://raw.githubusercontent.com/sherkovpt/Prospero-SK-LSFG/main/payloads.json
```

The catalog lists the latest stable `prospero-sk-lsfg.elf` with its SHA-256, so Payload Manager can install
and update it. It supplies only the ELF: make your `lossless.pack` as above. Adding the source does not
turn on autoload.

## Build

Build with the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) and LLVM:

```sh
PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk LLVM_BIN=/path/to/llvm/bin bash build_prospero_sk_lsfg.sh
```

This writes `install/payload/prospero-sk-lsfg.elf`. The ELF contains no Lossless Scaling shader.

- `python3 tools/package_pack_builder.py` builds the converter ZIP in `install/release/`. It takes the
  LPZ Framegen builder from this repository's history (checked by SHA-256) and changes it to make the
  no-Guard pack. The ZIP holds no DLL and no shader.
- The menu and status bar shaders are in `source/mihawk/gk/`. `source/mihawk/gk/compile.sh` rebuilds
  them (glslang and Mesa RADV), and `tools/mk_gk_kernels.py` regenerates `gk_kernels.h`.
- `tools/make_banner.py` draws the banner above, and `tools/make_icon.py` the payload icon and `icons.json`,
  the icon catalog Payload Manager reads (numpy and Pillow).

## Credits and license

- [gk-lzp-lsfg](https://github.com/gangouskhan/gk-lzp-lsfg) by gangouskhan provides the v0.9 profile
  this project starts from: dynamic render scale, HDR handling, one-session safeguards and the LSFG-only
  pipeline.
- [LPZ Framegen](https://github.com/Lilpez/LPZ-Framegen) by Lilpez provides the PS5 payload
  architecture, LSFG pack builder, display hook and GPU presentation path, and the Guard method and
  head fix behind the character fix.
- [Lossless Scaling](https://store.steampowered.com/app/993090/Lossless_Scaling/) by THS provides the
  proprietary shaders, which each owner extracts from their own DLL.
- [GTA VI FPS Unlocker](https://github.com/HSgod/ps5-fpsunlocker-gta6) provides reference patch
  locations for timing, graphics, 120 Hz, weather and close fixes.
- [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) inspired the overlay menu and XML patch support;
  the character fix is a port of its LSFG Guard (Arctco's #153).

Licensed under the [GNU GPL v3 or later](LICENSE), as the projects it derives from. Prospero-SK-LSFG is a
fan project and is not affiliated with Sony, Rockstar Games or THS.
