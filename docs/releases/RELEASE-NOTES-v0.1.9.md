# Prospero-SK-LSFG v0.1.9

## What's new

- **HUD from the real frame.** GTA VI draws its whole UI (minimap, compass, text, markers, subtitles)
  into a 4K RGBA8 layer of its own before composing it. The texture search now finds that layer by its
  descriptor, and five compute passes after LSFG turn its alpha into a 1-bit mask of 4×4 blocks (one
  ballot per wave), keep the previous frame's mask, and copy the real frame's blocks over the generated
  frame wherever either mask has UI, grown by one block. A flag per 128×32 tile lets the copy skip the
  screen with no UI near. Minimap, text and subtitles no longer wobble or ghost in generated frames.
  0.17 to 0.24 ms per real frame, measured on the console.
- **Camera cuts.** 16-bin colour histograms of the two real frames (128×72 samples each) tell a cut
  from motion: a pan keeps the colours, a cut replaces them. On a cut (distance above 0.55; normal play
  stays under 0.2) the generated frame shows the previous real frame instead of a blend of two shots.
- **Sharpness** (menu: Off / Low / Medium / High). AMD FidelityFX RCAS, run in place on each real frame
  before LSFG reads it, so real and generated frames come out equally sharp. 64×64 tiles go through
  shared memory with a 2 MB copy of the tile edges instead of a 33 MB copy of the frame. About 0.44 ms.
- **Colour** (menu: Off / Subtle / Vivid / Cinema). Vibrance and an S curve on the luma, in the same
  passes as the sharpness. In HDR the curve stays below about 200 nits, so highlights are never pushed up.
- **New menu look.** Dark glass panel with a sunset rim, a bold sunset title, a state line (real and
  shown FPS, HDR or SDR), every value in a coloured pill and the selected row in a glowing outline.

New optional switch files in `/data/lpz/switches/`: `no-ui-mask`, `no-scene-cuts` and
`ui-mask-debug` (tints what the HUD mask and the cut handling change). See the
[menu reference](https://github.com/sherkovpt/Prospero-SK-LSFG/blob/main/docs/OVERLAY-AND-GAME-PATCHES.md#picture).

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-sk-lsfg.elf` | The payload | `f3f99c1076464e0a868a578df89440cb8a3a6b4f82a4f56f305a826a899ff2af` |
| `prospero-sk-lsfg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. Unchanged since v0.1.4. | `6f090153a38de70f342ea114a169d935d7fc1a76cf19e5c60e5454b769e8c265` |

Setup is in the [README](https://github.com/sherkovpt/Prospero-SK-LSFG#readme). Your settings and
`lossless.pack` stay as they are; Sharpness and Colour start Off.
