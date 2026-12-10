# Prospero-SK-LSFG v0.1.8

## What's new

- **Steady subtitles in conversations.** With the character fix on, the subtitles at the bottom of the
  screen shook and ghosted when people stood close to the camera: they have no depth or motion of their
  own, so the fix took them for part of the person behind. The fix now looks for the player only down to
  80 % of the screen's height, above the subtitles. The player's head and hair stay protected.

If you made `/data/lpz/switches/charfix-window` for testing, delete it to get the new default
(`250 750 0 800`), or put `800` as its last number.

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-sk-lsfg.elf` | The payload | `6c0c24312324376749d8e9229f0f3f1332769fc8491f32357791839fd52828b5` |
| `prospero-sk-lsfg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. Unchanged since v0.1.4. | `6f090153a38de70f342ea114a169d935d7fc1a76cf19e5c60e5454b769e8c265` |

Setup is in the [README](https://github.com/sherkovpt/Prospero-SK-LSFG#readme). Your settings and
`lossless.pack` stay as they are.
