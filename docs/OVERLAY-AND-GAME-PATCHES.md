# In-game overlay menu and game patches

Prospero-SK-LSFG is the tested gk-lzp-lsfg v0.9 profile (2× LSFG, dynamic render scale 40–50 %, HDR auto, 120 Hz) plus:

- an **in-game overlay menu** in an aurora-glass theme and a small see-through **status bar** at the top
  centre of the screen, drawn into the game's frame (see [Theme](#theme));
- **picture passes** of its own: the HUD from the real frame in generated frames, camera cuts, sharpness
  and colour (see [Picture](#picture));
- a **frame-rate target** (30, 40 or 50 real FPS) and an **FPS lock** that holds the game at it;
- **switchable built-in game patches**;
- the player's own **game patches in the PS Patch System's XML format**, applied by this payload
  at launch. The PS Patch System is not needed for them.

The XML parser and the "whole entry or nothing" rules are adapted from
[Swordpdf/ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) (GPL-3.0), which has the same menu and patch
design.

Build it with `build_prospero_sk_lsfg.sh` (same requirements as `build.sh`). It adds `-DGK_MENU -DGK_GAME_PATCHES`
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
| **Main** | Frame generation (On/Off), Frame rate (30 / 60, 40 / 80, 50 / 100), FPS lock (On/Off), Status bar (On/Off), Character fix (On/Off, applies at once), Picture >, Game patches >, Save and close |
| **Picture** | Sharpness (Off / Low / Medium / High), Colour (Off / Subtle / Vivid / Cinema), HUD from the real frame (On/Off), Camera cuts (On/Off). All apply at once |
| **Game patches** | Motion blur off, Weather variation fix, Performance graphics, XML patches (Apply/Ignore), Your XML patches > |
| **XML patches** | One row per entry found at this launch, with On / Off / N/A. Below the list: the entry's state at this launch and its note (or why it was skipped) over two lines, and a warning when it conflicts with another entry that is on |

Files written by the menu:

- `/data/lpz/gk-menu.txt`: `frame_gen=`, `fps_counter=`, `fps_lock=`, `char_fix=`, `sharpness=` (0 to 3),
  `colour=` (0 to 3), `hud_mask=`, `scene_cuts=`. These apply immediately.
- `/data/lpz/gk-patches.txt`: `motion_blur_off=`, `weather_fix=`, `perf_graphics=`, `xml_patches=`,
  `target_fps=` (30, 40 or 50).
- `/data/lpz/switches/xml-<id>`: an empty file means that XML entry is switched on.

Every change is written to these files at once, so a cold reboot with the menu still open keeps it.

Optional files for testing, read when the game starts:

- `/data/lpz/switches/gpu-profile`: GPU time per pass and per part (LSFG motion network, LSFG generate,
  character fix, sharpening and colour, UI mask and scene cuts, status bar), written to
  `/data/lpz/mihawk.txt` every 10 seconds.
- `/data/lpz/switches/no-ui-mask`, `/data/lpz/switches/no-scene-cuts`: leave out the HUD mask or the
  camera cut handling (both: their passes are not added). The Picture page then shows N/A for it.
- `/data/lpz/switches/ui-mask-debug`: tints what they change, cyan where the HUD comes from the real
  frame and magenta on a generated frame replaced at a camera cut.
- `/data/lpz/switches/charfix-window`: a text file with four numbers, `left right top bottom` in
  thousandths of the screen, the area where the character fix looks for the player. Default
  `250 750 0 800` (the middle half of the width, down to 80 % of the height so the subtitles stay out of
  it); `0 1000 0 1000` is the whole screen. Switching the
  character fix off and on in the menu reads it again.
- `/data/lpz/switches/charfix-debug`: tints what the character fix changes, green on the player and
  magenta around her.
- `/data/lpz/switches/heavy-barriers`: the full GPU cache write-back after every pass, as before
  v0.1.7 (slower; only to compare).

**Game patches and the frame-rate target apply at the next game launch.** boot3 writes code only
while the game is stopped at startup. This build allows one game session per boot, so the next
launch comes after a cold reboot.

## Frame rate and FPS lock

| Setting | Real FPS | On screen (2× LSFG) |
| --- | --- | --- |
| Frame rate 40 / 80, lock off (v0.9 default) | 40 or more: the game may run past its target | 80 to 120 |
| Frame rate 30 / 60, lock on | 30 | 60 |
| Frame rate 40 / 80, lock on | 40 | 80 |
| Frame rate 50 / 100, lock on | 50 when the GPU keeps up | 100 |

- **Frame rate** is the game's own frame-time target. boot3 writes it into the same two timing
  instructions as v0.9 (30 is the FPS Unlocker's value, 40 the tested v0.9 value), and
  mihawk sets the matching live frame time. The dynamic render scale aims at the same target
  (it lowers the scale below 96.25 % of it).
- **FPS lock** applies at once. While it is on, the flip hook holds each real frame until a full
  frame time has passed since the previous one (it sleeps, then spins on the CPU clock for the last
  1/16 of the slot). Without it the game's timer floor alone lets real frames run past the target
  while LSFG is on. `mihawk.txt` logs `fps lock: ... waits=... avg_wait=...` every 30 s.
  The lock is only offered at 30 / 60 and 50 / 100: at 40 / 80 the game always runs uncapped (40+),
  as in v0.9, and the menu shows `40+` in place of On/Off.
- 30 and 40 divide 120 Hz evenly. 50 / 100 does not, so without VRR it shows uneven frame pacing.
  On a base PS5 the GPU usually cannot hold 50 FPS, and the render scale drops to 40 %.
- Fewer real FPS (30 / 60) means larger jumps between real frames, so LSFG shows more artefacts
  around moving edges, such as the character's outline when the camera turns quickly.

## Picture

These passes are added to the private pack at load (nothing in the pack file changes). `mihawk.txt` logs
what they do every 10 seconds (`UI mask: ...`).

- **HUD from the real frame.** GTA VI draws its whole UI into a 3840×2160 RGBA8 layer before composing
  it over the picture. The texture search finds that layer by its descriptor (the signature from
  ps5-mvfg's notes; the address differs per console and render profile, and the log shows
  `UI layer: ...`). After LSFG and the character fix, five passes run:
  1. *bits*: the layer's alpha becomes a 1-bit mask of 4×4 blocks (960×540, one ballot per wave of 32
     blocks), and one word per 128×32 tile says whether it has any UI. The last frame's mask is kept.
  2. *hist*: 16-bin colour histograms of the two real frames, 128×72 samples each.
  3. *decide*: the mask is used when it covers under 35 % of the screen (a full-screen menu is not
     taken for HUD); a histogram distance above 0.55 is a camera cut.
  4. *apply*: in the generated frame, every block where this or the last frame's mask has UI, grown by
     one block, takes the real frame's pixels. Groups with no UI tile near leave at once.
  5. *cut*: on a cut, the generated frame becomes the previous real frame, so no blend of two shots is
     shown.

  Together they cost 0.17 to 0.24 ms per real frame on a base PS5. If the layer is not found, the mask
  stays empty and nothing changes.
- **Sharpness.** AMD FidelityFX RCAS (MIT), run in place on each real frame at the start of the list,
  before LSFG reads it. Real and generated frames are then equally sharp, for one sharpening per real
  frame. The frame is cut into 64×64 tiles, each loaded into shared memory with a ring of neighbours
  taken from a 2 MB copy of all tile edges, so no pixel is read after another group wrote it. Low,
  Medium and High take 1, 1.6 and 2.2 times RCAS's step, kept between the darkest and brightest of the
  pixel and its four neighbours (no halo). The HUD is left alone: with the HUD mask on, every 4×4 block
  the last frame's mask marks (grown by one block) keeps its pixels, so text, the minimap and markers
  keep their colours and get no halo; with it off, the compass bar and the minimap's box. About 0.45 ms.
- **Colour.** Subtle, Vivid or Cinema: vibrance (the less saturated colours lifted most; Cinema slightly
  desaturates) and an S curve on the luma, the colour scaled with it so hues stay. Cinema also warms the
  highlights and cools the shadows in SDR. In HDR the curve stays below PQ 0.58 (about 200 nits). It runs
  in the sharpening's passes; with the sharpness Off, each pixel is graded alone.

## Theme

The panel and the status bar are drawn by `source/mihawk/gk/menu_gk.comp` and `overlay_gk.comp`.
At load, mihawk appends their code after the pack's code and points the pack's `menu` and `overlay`
kernel entries at it (`gk/gk_theme.h`). The private pack does not need rebuilding.

- The panel keeps the bindings and the 1472×1088 box of the pack's menu. It is frosted glass: the
  game behind it dimmed, desaturated and tinted, with grain and soft aurora light, a shadow and a rim
  that is warmer at the top. The header has the app's mark (a sunset squircle with a striped sun), the
  name, the page in small type and state chips (real and shown FPS, HDR or SDR). Every row is a card
  with a line icon; On/Off values are toggle switches, the others pills of their colour (with arrows on
  the selected row), and links end in a chevron. The selected card has a sunset gradient and an accent
  bar. Descriptions and the footer are in small type, and the footer shows the controller's buttons.
- What the panel draws comes from the UI buffer mihawk writes (`gk_menu.h`): the low 4 bits of a row's
  style byte are its style (5 title, 8 page, 7 chips, 6 description, 3 dim, 4 notice), the high 4 bits
  its icon (1 to 15); a value's kind 5 or 6 is a switch on or off; bytes 0x80 to 0x84 in the text are
  the controller's buttons. `tools/menu_preview.py` runs the shader on the CPU (Mesa lavapipe) and
  writes a PNG of a page, so a change can be seen without a PS5.
- The bar is drawn in every frame, real and generated. The pack's save/restore of the old counter box
  is dropped: it repainted the frame on screen while the next was generated, and the bar blinked when
  the scan-out reached the top rows during that time. A generated frame therefore already holds the
  bar of the real frames it comes from and gets it drawn again, so every step of the bar gives the same
  pixel whether it is drawn once or twice: the see-through background caps the game's brightness
  instead of blending with it, and the text is drawn with a max. It looks the same in real and
  generated frames and does not flicker.
- The status bar is a 48-pixel pill at the top centre of the 4K frame, as wide as its text, with rounded
  bottom corners and a thin neon rim:
  `GAME 40.1 FPS | LSFG 80.2 FPS | TARGET 40 + | RES 50% | CPU 62°C 35% | GPU 58°C | RAM 4.1 GB`.
  mihawk writes the text once a second. CPU temperature comes from `sceKernelGetCpuTemperature`. GPU
  is the SoC sensor (`sceKernelGetSocSensorTemperature(0)`): the GPU is on that chip, and a payload has
  no GPU-only sensor or GPU load figure. `sysctlbyname` is refused on the console, so CPU use and RAM
  follow [PrefBar](https://github.com/X1NONs/PrefBar)'s telemetry (from etaHEN's shellui): CPU use is
  the average over the eight cores of 100 % minus the time each `SceIdleCpu<n>` idle thread ran
  (`sceKernelGetCpuUsage`), and RAM is `get_page_table_stats(1, 1, ...)`. These are weak imports: a
  value whose function is missing is left out. The first sample is logged in `mihawk.txt`
  (`gk bar metrics:`).
- In HDR the game's frame holds PQ-encoded BT.2020. The panel and the bar then convert their colours
  (sRGB, with white at 203 nits, the BT.2408 graphics white) instead of writing them as SDR values,
  which looked far too bright. mihawk tells the kernels through byte 4 of the UI buffer.
  The counter passes also get the UI buffer, for the menu font.

- The pack's own look stays when `/data/lpz/switches/classic-menu` exists, when its passes do not
  match the layout of the v0.9 converter, or when the code does not fit. The `LSFG pack:` line in
  `mihawk.txt` says which look is used.
- The GAME value is mint at the target, amber a little below it and rose well below it. `LOCK`
  means the FPS lock is on, `+` that the game may run past the target. RES is the dynamic render scale.
- To rebuild the shaders: `bash source/mihawk/gk/compile.sh` in WSL or Linux, then
  `python tools/mk_gk_kernels.py`. The script lists the packages it needs.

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
the game.

Entries that must not be on together are found from their notes, in the wording patch authors use:
"Use this OR *name*, not both" pairs the entry with the one called *name*, and "only one *word*"
groups every entry whose note says the same (e.g. 60 FPS / 40 FPS, 1080p / 720p, the PS5 Pro
presets, the Ultrawide patches). When two are on, the menu shows them as `On !` with the name of the
other one. It warns; it does not stop you. The id is a hash of the entry's name and lines, so an edited entry counts as a new one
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

- Tested on one base PS5 only (firmware 13.60, GTA VI 01.002.001).
- The menu is drawn by passes that the private pack contains. A pack from a converter that left
  those passes out would show no panel; the v0.9 converter keeps them.
