# Prospero FG v0.1.1

## What's new

- **Frame generation starts sooner after you load into the game.** It used to wait for the game's
  depth texture as well as its motion vectors, which could add about 45 seconds. Prospero FG never
  uses the depth texture, so now it only waits for the motion vectors and a steady display.
- `mihawk.txt` now shows how many seconds the start-up wait took
  (`gameplay display settled (+Ns)`), and why the CPU use and RAM readings fail on the console.

Known limit: the status bar shows the CPU and SoC (GPU) temperatures. CPU use and RAM are left out,
because the console refuses the system calls that read them.

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-fg.elf` | The payload | `fa2e309e23080fee2c85218bc9b566089811a9510d5da8ba99f4cc6851c715fe` |
| `prospero-fg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. | `2c07b63e2e20e3186328dcaf6cfc90bfd50d6f16e6608468798e031c9ba58bfb` |

Setup is in the [README](README.md). If you update from v0.1.0, your settings and `lossless.pack`
stay as they are.
