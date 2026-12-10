# Prospero-SK-LSFG v0.1.10

## What's new

- **HUD left out of the sharpness and colour.** The sharpening and colour pass reads the UI mask that the
  HUD passes built for the last frame (its 4×4 blocks, grown by one) and leaves those blocks untouched.
  Text, the minimap and markers keep their own colours and get no sharpening halo. The fixed compass
  and minimap boxes remain the fallback when the mask is off.
- **Picture page in the menu.** Sharpness, Colour, HUD from the real frame (On/Off) and Camera cuts
  (On/Off), all applied at once. The two switches write a control word the passes read every frame, so
  no command list is rebuilt. They are saved in `gk-menu.txt` as `hud_mask=` and `scene_cuts=`; the
  `no-ui-mask` and `no-scene-cuts` switch files still take precedence (the row then shows N/A).

Tested on a base PS5 (firmware 13.60, OnionHEN, kstuff 1.15) at 4K, 120 Hz with VRR.

## Files

| File | What it is | SHA-256 |
| --- | --- | --- |
| `prospero-sk-lsfg.elf` | The payload | `9acda878ca3447180e3806ff56ab13f65be2f60ef8f4de0bbeb898b29d00557a` |
| `prospero-sk-lsfg-dll-converter.zip` | Makes your private `lossless.pack` from your own `Lossless.dll`. It holds no DLL or shader. Unchanged since v0.1.4. | `6f090153a38de70f342ea114a169d935d7fc1a76cf19e5c60e5454b769e8c265` |

Setup is in the [README](https://github.com/sherkovpt/Prospero-SK-LSFG#readme). Your settings and
`lossless.pack` stay as they are.
