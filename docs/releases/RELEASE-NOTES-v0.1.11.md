# Prospero-SK-LSFG v0.1.11

## What's new

- **Aurora glass menu.** The panel is frosted glass: the game behind it dimmed, desaturated and tinted,
  with grain and soft aurora light. The header has the app's mark (a sunset squircle with a striped
  sun), the page in small type and chips for real FPS, shown FPS and HDR or SDR. Each row is a card with
  a line icon; On/Off values are toggle switches, the other values pills, and links end in a chevron.
  The selected card has a sunset gradient and an accent bar. Descriptions and the footer are in small
  type, and the footer shows the controller's buttons. The menu keeps its bindings and box, so the
  private pack does not need rebuilding.
- **New README banner**, drawn with the real menu in it. `tools/menu_preview.py` runs the menu shader on
  the CPU (Mesa lavapipe), so the menu can be seen without a PS5.

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-sk-lsfg.elf` | The payload | `9508478b95bcc23ed41b05563f504133c0b3c76d62840350ea31278d945d1ca7` |
| `prospero-sk-lsfg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. Unchanged since v0.1.4. | `6f090153a38de70f342ea114a169d935d7fc1a76cf19e5c60e5454b769e8c265` |

Setup is in the [README](https://github.com/sherkovpt/Prospero-SK-LSFG#readme). Your settings and
`lossless.pack` stay as they are.
