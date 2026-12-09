# Prospero-SK-LSFG v0.1.7

## What's new

- **Lighter on the GPU.** About 0.5 ms less GPU time per real frame than v0.1.6, with the same image:
  - LSFG's motion passes no longer write back and empty the GPU's whole L2 cache after each pass, only
    at the start and the end of each frame's work: about 0.81 ms, down from 1.09 ms.
  - The character fix looks for the player in the middle half of the screen, and works only inside the
    box around her: about 0.5 ms, down from 0.75 ms, and almost nothing with nobody near the centre.
  - The menu's passes are no longer in the frame generation work (the menu pauses frame generation
    anyway), and with the **Status bar** Off its passes leave it too.
- **Closing the menu:** the panel leaves the screen a moment before frame generation comes back, so no
  trace of it is blended into the first generated frame.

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
