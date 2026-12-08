# Prospero FG

**2× LSFG frame generation for GTA VI on a jailbroken base PS5, with an in-game menu, a status bar and
PS Patch System XML game patches.** The 4K output stays the same: one generated frame is shown
between every two real frames.

Prospero FG started as a fork of [gk-lzp-lsfg](https://github.com/gangouskhan/gk-lzp-lsfg) v0.9, itself
built on [LPZ Framegen](https://github.com/Lilpez/LPZ-Framegen). It keeps their tested generator path
and adds:

- **an in-game menu**: hold **L1 + R1 + Touchpad**. You can turn frame generation on and off, pick
  the frame rate (30 / 60, 40 / 80 or 50 / 100), set the FPS lock and show the status bar. Changes are
  saved at once.
- **a status bar** across the top of the screen:
  `GAME 40.1 FPS | LSFG 80.2 FPS | TARGET 40 + | RES 50% | CPU 62°C 35% | GPU 58°C | RAM 9.8 GB`.
- **game patches**: the built-in ones (motion blur, weather fix, …) and your own
  **PS Patch System XML** files. They are read from `/data/lpz/patches/*.xml` and from the PS Patch
  System's `xml_prospero/PPSA38500.xml`, and applied at launch, so the PS Patch System itself is not
  needed. This follows [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg).

Prospero FG has not yet completed a supervised console test. The v0.9 base it builds on has (see
[DRS40-TEST-RESULTS.md](DRS40-TEST-RESULTS.md)).

## What you need

| Item | Tested with v0.9 |
| --- | --- |
| Console and game | Base PS5, firmware 13.60; GTA VI PPSA38500, version 01.002.001 |
| Jailbreak | OnionHEN with kstuff 1.15; payloads loaded with Web File Manager or Payload Manager |
| Display | 4K output, 120 Hz and VRR |
| Generator | Your own private `lossless.pack`, built from a `Lossless.dll` you own (Lossless Scaling 3.2.2 or newer) |

Neither the Lossless Scaling DLL nor its shaders are distributed here. Build your pack with the
gk-lzp-lsfg v0.9 converter (steps in [README-gk-lzp-lsfg.md](README-gk-lzp-lsfg.md#convert-your-dll-into-a-private-pack))
and copy it to `/data/lpz/lossless.pack`.

## Run it

1. Cold boot with GTA VI closed. Do not load the FPS Unlocker, the PS Patch System or another
   frame-generation payload: they patch the same code.
2. Set PS5 **120 Hz Output** and **VRR** to Automatic, and keep the output at 4K.
3. Load `prospero-fg.elf`, then start GTA VI and load Story Mode.
4. Open the menu with **L1 + R1 + Touchpad**. The frame rate and game patches apply at the next
   launch; the rest applies at once.
5. After closing the game, cold reboot before playing again (one game session per boot).

Logs are written to `/data/lpz/auto.txt`, `boot3.txt` and `mihawk.txt`. The menu and patch settings
are stored in `/data/lpz/gk-menu.txt` and `/data/lpz/gk-patches.txt`. The full menu reference is in
[docs/OVERLAY-AND-GAME-PATCHES.md](docs/OVERLAY-AND-GAME-PATCHES.md).

## Build

Build with the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) and LLVM:

```sh
PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk LLVM_BIN=/path/to/llvm/bin bash build_prospero.sh
```

This writes `install/payload/prospero-fg.elf`. The menu and status bar shaders are in
`source/mihawk/gk/`. `source/mihawk/gk/compile.sh` rebuilds them (glslang and Mesa RADV), and
`tools/mk_gk_kernels.py` regenerates `gk_kernels.h`. The ELF contains no Lossless Scaling shader.

## Credits and license

- [gk-lzp-lsfg](https://github.com/gangouskhan/gk-lzp-lsfg) by gangouskhan provides the v0.9 profile
  this project starts from: dynamic render scale, HDR handling, one-session safeguards and the LSFG-only
  pipeline.
- [LPZ Framegen](https://github.com/Lilpez/LPZ-Framegen) by Lilpez provides the PS5 payload
  architecture, LSFG pack builder, display hook and GPU presentation path.
- [Lossless Scaling](https://store.steampowered.com/app/993090/Lossless_Scaling/) by THS provides the
  proprietary shaders, which each owner extracts from their own DLL.
- [GTA VI FPS Unlocker](https://github.com/HSgod/ps5-fpsunlocker-gta6) provides reference patch
  locations for timing, graphics, 120 Hz, weather and close fixes.
- [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) inspired the overlay menu and XML patch support.

Licensed under the [GNU GPL v3 or later](LICENSE), as the projects it derives from.
