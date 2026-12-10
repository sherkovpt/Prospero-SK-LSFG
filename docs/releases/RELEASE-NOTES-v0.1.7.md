# Prospero-SK-LSFG v0.1.7

## What's new

- **Lighter on the GPU.** About 0.5 ms less GPU time per real frame than v0.1.6, with the same image,
  measured per pass with GPU timestamps on the console (`gpu-profile` below):
  - LSFG's motion passes: the barrier between two passes now only invalidates the caches
    (GLV/GL1/GL2). The full L2 write-back runs once at the start and once at the end of each frame's
    work, instead of after every pass. 1.09 ms → 0.81 ms.
  - Character fix: the player is looked for inside a centre window, which keeps walls, cars and people
    at the player's distance at the sides out of the mask. The record, fix and depth-save passes run a
    fixed number of thread groups that walk only the box around the grown mask, so with nobody near the
    centre they finish at once. About 0.75 ms → 0.5 ms.
  - The menu's passes are left out of the frame generation command lists (the menu pauses frame
    generation anyway). So are the status bar's when the **Status bar** is Off.
- **Closing the menu.** The panel leaves the screen 120 ms before frame generation resumes, so no trace
  of it is blended into the first generated frame.

For testers (optional files in `/data/lpz/switches/`, read when the game starts):

- `gpu-profile`: GPU time per pass and per part, written to `/data/lpz/mihawk.txt` every 10 seconds.
- `charfix-window`: a text file with `left right top bottom` in thousandths of the screen, the area where
  the character fix looks for the player. The default is `250 750 0 1000`; `0 1000 0 1000` is the whole
  screen, as in v0.1.6.
- `heavy-barriers`: the full cache write-back after every pass, as in v0.1.6.

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-sk-lsfg.elf` | The payload | `2e2355262941cc797274fcc58a5d307dd7f9fa51b45cfd80778f5503e371d5ab` |
| `prospero-sk-lsfg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. Unchanged since v0.1.4. | `6f090153a38de70f342ea114a169d935d7fc1a76cf19e5c60e5454b769e8c265` |

Setup is in the [README](https://github.com/sherkovpt/Prospero-SK-LSFG#readme). Your settings and
`lossless.pack` stay as they are.
