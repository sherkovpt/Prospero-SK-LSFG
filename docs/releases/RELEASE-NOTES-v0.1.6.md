# Prospero-SK-LSFG v0.1.6

## What's new

- **Character fix through explosions, fire and smoke.** These break the game's motion vectors (NaN, or
  over 400 px) over half the screen for seconds, and the fix used to switch off then, so the player's
  head cut again. Now each broken vector is replaced: by the screen's mean good vector for the
  background, and by zero for the player, whom the camera follows. Only a texture that is almost
  entirely broken (a menu, a loading screen) turns the fix off.
- **Character fix is lighter.** About 0.6 ms of GPU time per real frame, down from about 0.8 ms. The head
  fix's depth and vector tests run once per render pixel, in a record pass, instead of for each of the
  four or so output pixels. The 4K pass does only the colour tests, through a hardware bilinear sampler,
  and the depth copy for the next frame is saved inside the mask only. With the menu's **Character fix**
  row Off, its passes leave the command lists and cost nothing.
- **Smaller status bar.** Our own shader replaces the pack's counter with a 48 px see-through pill at the
  top centre, only as wide as its text, so it no longer covers the game's health bar. Generated frames
  already contain the bar and get it drawn again, so every drawing step is idempotent: a brightness cap
  instead of a blend, max for the text, opaque edges. It is never darker in generated frames and never
  flickers.

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-sk-lsfg.elf` | The payload | `f4bd0b8d75dc00024665dc049a6fea3652a68e1baef8941e1942b7c50928c0ec` |
| `prospero-sk-lsfg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. Unchanged since v0.1.4. | `6f090153a38de70f342ea114a169d935d7fc1a76cf19e5c60e5454b769e8c265` |

Setup is in the [README](https://github.com/sherkovpt/Prospero-SK-LSFG#readme). Your settings and `lossless.pack` stay as they are.
