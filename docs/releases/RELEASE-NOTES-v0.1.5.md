# Prospero-SK-LSFG v0.1.5

## What's new

- **Character fix.** When the camera turns fast, LSFG's generated frames no longer cut or flicker on the
  player's head and hair. In every generated frame the player is taken from the real frame, and the pixels
  LSFG invents around her head are checked against the real frames and replaced when they exist in neither.
  It works at every render scale (40 to 50 %).
- **New menu row: Character fix** (On / Off, applies at once). On by default.

The fix uses the game's own depth and motion vectors and costs about 0.8 ms of GPU time per real frame.
It is a port of ps5-mvfg's LSFG Guard (Arctco's #153), itself built on LPZ Framegen's Guard and its v1.2.1
head fix.

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-sk-lsfg.elf` | The payload | `cfd0ae857269db714ec681a768bb9104febfea7084cd4cb85dceefdfb7cf1710` |
| `prospero-sk-lsfg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. Unchanged since v0.1.4. | `6f090153a38de70f342ea114a169d935d7fc1a76cf19e5c60e5454b769e8c265` |

Setup is in the [README](README.md). Your settings and `lossless.pack` stay as they are.
