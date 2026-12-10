# Prospero-SK-LSFG v0.1.8

## What's new

- **Steady subtitles in conversations.** Subtitles are drawn over the scene with no depth or motion
  vectors of their own. With a person close to the camera, the character fix's depth mask took them for
  part of that person and moved them with that person's motion, so they shook and ghosted. The mask's
  centre window (`charfix-window`) now ends at 80 % of the screen height, about 84 % with the 48 px the
  mask grows by. The subtitles are left to LSFG, and the player's head and hair keep the fix.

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
