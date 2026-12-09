# Prospero-SK-LSFG v0.1.2

## What's new

- **New name: Prospero-SK-LSFG.** The payload is now `prospero-sk-lsfg.elf` and the converter
  `prospero-sk-lsfg-dll-converter.zip`. The menu and PS5 notifications show the new name. Nothing
  else changed: your settings and `lossless.pack` stay as they are. If you used the old
  `prospero-fg.elf`, delete it so you do not load both.
- The repository moved to [sherkovpt/Prospero-SK-LSFG](https://github.com/sherkovpt/Prospero-SK-LSFG);
  old links redirect. In Payload Manager, replace the old source with
  `https://raw.githubusercontent.com/sherkovpt/Prospero-SK-LSFG/main/payloads.json`.

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-sk-lsfg.elf` | The payload | `68047c79504246f762833f0b5ae9b5d0e3fbecbd2f6ca2f12948458759bd6a03` |
| `prospero-sk-lsfg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. | `ebdeb092bbc6a0e5aea4c938e3922838fd30f69af70f6d0a41fb5b6dc0121596` |

Setup is in the [README](README.md).
