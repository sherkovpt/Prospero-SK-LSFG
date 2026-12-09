# Prospero FG v0.1.0

First stable release. 2× LSFG frame generation for GTA VI (PPSA38500, version 01.002.001) on a
jailbroken base PS5, with an in-game menu, a status bar and PS Patch System XML game patches. It is
based on gk-lzp-lsfg v0.9 and LPZ Framegen.

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Features

- **In-game menu**: hold **L1 + R1 + Touchpad**.
  - Frame generation on/off.
  - Frame rate 30 / 60, 40 / 80 or 50 / 100. This applies at the next launch.
  - FPS lock at 30 and 50. At 40 / 80 the game runs uncapped (40+).
  - Status bar on/off.
  - Game patches.
  - Every change is saved at once and kept after a cold boot.
- **Status bar** across the top of the screen: game and LSFG FPS, target, render scale, CPU
  temperature and use, SoC (GPU) temperature and used RAM.
- **Game patches**: the built-in ones, plus your own PS Patch System XML files from
  `/data/lpz/patches/*.xml` and `xml_prospero/PPSA38500.xml`. The PS Patch System itself is not needed.
- **Dynamic render scale** from v0.9, between 40 % and 50 %. It follows the chosen frame rate.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-fg.elf` | The payload | `cbec37fdba92a81be9e1dc29198912e9397b3c277b67c74eedb3696f036ed769` |
| `prospero-fg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. | `6aaefc7f84fc0ab1a385c5bb2810d14f18d5651c7e7d0d44bee050e23399ab3b` |

Setup is in the [README](README.md): make the pack, copy it to `/data/lpz/lossless.pack`, load the ELF,
start GTA VI. Cold reboot between game sessions.
