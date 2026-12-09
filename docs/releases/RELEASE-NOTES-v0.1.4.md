# Prospero-SK-LSFG v0.1.4

## What's new

- **CPU use and RAM on the status bar**, next to the CPU and GPU temperatures.
- **Correct colours in HDR.** The menu and the status bar are no longer too bright when the game runs in HDR.
- **LSFG starts sooner** after you load into the game.
- **XML patches page:** each patch shows its full description, and patches that should not be on together
  (60 FPS and 40 FPS, 1080p and 720p, the Ultrawide patches, ...) are marked with a warning.

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-sk-lsfg.elf` | The payload | `160ab707a4d4ff542cd33431babecf8ffa2718cff21cd5c5840e30cd53eedea9` |
| `prospero-sk-lsfg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. | `6f090153a38de70f342ea114a169d935d7fc1a76cf19e5c60e5454b769e8c265` |

Setup is in the [README](README.md). Your settings and `lossless.pack` stay as they are.
