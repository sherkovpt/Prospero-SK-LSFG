# Prospero-SK-LSFG v0.1.6

## What's new

- **Character fix through explosions, fire and smoke.** An explosion breaks the game's motion vectors
  over much of the screen for a few seconds, and the fix used to stop then, so the player's head cut
  again. Now each broken vector is replaced (by the screen's mean good motion for the background, and by
  none for the player, whom the camera follows), and the fix keeps working.
- **Character fix is lighter.** About 0.6 ms of GPU time per real frame, down from about 0.8 ms. With
  the menu's **Character fix** row Off it now costs nothing: its passes leave the GPU's work list.
- **Smaller status bar.** A 48-pixel see-through bar at the top centre, only as wide as its text, so it
  no longer covers the game's health bar. It looks the same in real and generated frames.

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-sk-lsfg.elf` | The payload | `f4bd0b8d75dc00024665dc049a6fea3652a68e1baef8941e1942b7c50928c0ec` |
| `prospero-sk-lsfg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. Unchanged since v0.1.4. | `6f090153a38de70f342ea114a169d935d7fc1a76cf19e5c60e5454b769e8c265` |

Setup is in the [README](README.md). Your settings and `lossless.pack` stay as they are.
