# In-game overlay menu and game patches (v0.10)

v0.10 is the tested v0.9 profile (2× LSFG, dynamic render scale 40–50 %, HDR auto, 120 Hz) plus:

- an **in-game overlay menu**, drawn into the game's frame by the `menu` kernel that the private
  `lossless.pack` already contains, plus the **FPS counter** (`overlay` kernel, top left);
- **switchable built-in game patches**;
- the player's own **game patches in the PS Patch System's XML format**, applied by this payload
  at launch. The PS Patch System is not needed for them.

The XML parser and the "whole entry or nothing" rules are adapted from
[Swordpdf/ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) (GPL-3.0), which has the same menu and patch
design.

Build it with `build_v0.10.sh` (same requirements as `build.sh`). It adds `-DGK_MENU -DGK_GAME_PATCHES`
to the v0.9 flags. Without these two flags every source file builds exactly as before.

## The menu

| Input | Action |
| --- | --- |
| Hold **L1 + R1 + Touchpad** (0.4 s) | Open / close the menu |
| Hold **L1 + R1 + Options** (0.4 s) | Frame generation on / off |
| Up / Down | Select a row |
| Left / Right / Cross | Change the value, or enter a page |
| Circle | Go back; on the main page, save and close |

While the menu is open, the game gets an idle controller and frame generation pauses, so the
panel never flickers between real and generated frames. It starts again when the menu closes.

| Page | Rows |
| --- | --- |
| **Main** | Frame generation (On/Off), FPS counter (On/Off), Game patches >, Save and close |
| **Game patches** | Motion blur off, Weather variation fix, Performance graphics, XML patches (Apply/Ignore), Your XML patches > |
| **XML patches** | One row per entry found at this launch, with On / Off / N/A. The bottom line shows the entry's note or why it was skipped |

Files written by the menu:

- `/data/lpz/gk-menu.txt`: `frame_gen=`, `fps_counter=`. These apply immediately.
- `/data/lpz/gk-patches.txt`: `motion_blur_off=`, `weather_fix=`, `perf_graphics=`, `xml_patches=`.
- `/data/lpz/switches/xml-<id>`: an empty file means that XML entry is switched on.

**Game patches apply at the next game launch.** boot3 writes code only while the game is stopped
at startup. This build allows one game session per boot, so the next launch comes after a cold
reboot.

## Built-in patches

| Switch | What it writes | Default |
| --- | --- | --- |
| Motion blur off | `MB_FIX`: 2 sites | On (as v0.9) |
| Weather variation fix | `WEATHER_FIX`: 7 sites | On (as v0.9) |
| Performance graphics | `GFX_FIX`, the low reflection map and low BVH | On (as v0.9) |
| (always) | `close_fix` (CE-108255-1 on close) | Always on |

With every switch at its default, boot3 writes the same bytes as v0.9.

## Your XML patches

Where boot3 looks, once per launch, before the game starts:

1. `/data/user/patches/xml_prospero/PPSA38500.xml` (the PS Patch System's own file; it is read, never changed);
2. every `*.xml` in `/data/lpz/patches/`, in name order. There is a limit of 16 files of 1 MiB and 64 entries.

The format is the PS Patch System's:

```xml
<Patch>
  <TitleID><ID>PPSA38500</ID></TitleID>
  <Metadata Title="Grand Theft Auto VI" Name="My patch" Note="What it does" Author="me"
            PatchVer="1.0" AppVer="01.002.001" AppElf="eboot.bin">
    <PatchList>
      <Line Type="bytes" Address="0x0abcdef0" Value="9090909090" />
    </PatchList>
  </Metadata>
</Patch>
```

Addresses are the eboot's at its usual base `0x400000`, unless the entry has an `ImageBase`
attribute. Supported line types are `bytes`, `bytes8/16/32/64`, `float32/64` and `utf8`. An entry
with any other type (`mask`, `mask_jump32`, `utf16`, ...) is shown as N/A.

Every entry starts **off**. Switch it on in the menu (XML patches page), then cold reboot and start
the game. The id is a hash of the entry's name and lines, so an edited entry counts as a new one
and starts off again.

### Safety rules

An XML line does not carry the original bytes, so a wrong address cannot be told apart from a
right one. boot3 therefore:

- applies only entries for `01.002.001` / `eboot.bin`, and only after it has verified the game's
  code itself (the FPS-site context hashes, heap immediates and pool constants). A different
  game build never gets this far;
- applies XML entries only when its own patch set was fully applied in the same stopped window;
- checks every line before writing anything. A line must be inside the eboot, readable, and must
  not touch this payload's sites: the third-buffer cave, hook and record, the 120 Hz wrapper,
  the flip and controller hooks, frame generation's code and state, the pool sizes, the FPS and
  render-scale sites, and built-in patches that are on. It must not touch another entry applied at
  this launch either. A line that writes the bytes already there is always allowed;
- refuses entries that set the frame rate, output size or render share, because this payload owns
  those. You can override this by creating `/data/lpz/switches/allow-res-patches`;
- writes an entry whole or not at all. If any write fails, every byte the entry changed is put
  back;
- logs every changed line, with the bytes it replaced, in `/data/lpz/boot3.txt`. It writes the
  result for every entry to `/data/lpz/xml-list.txt`, which is what the menu shows.

To use an XML version of a built-in fix (for example another weather fix), switch the built-in
one off first. Otherwise the XML entry is skipped as overlapping it. Two different weather fixes
active at once on different sites are not detected and are not recommended.

Do not run the PS Patch System at the same time. It would write the same entries again after this
payload has placed its code.

## Known limitations

- Not built or tested on a console yet. Treat v0.10 as a trial build.
- In HDR the panel and counter colours are written into the PQ-encoded frame unchanged, so they look
  brighter than in SDR. Text stays readable.
- The menu is drawn by the private pack's `menu` kernel. A pack from a converter that left those
  passes out would show no panel; the v0.9 converter keeps them.
