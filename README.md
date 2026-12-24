# Auto Rickshaw Raja — The Streets of Rangpur

**An Indian auto-rickshaw open-world taxi game for the Xbox 360 (homebrew).**

Drive a CNG auto through Rangpur, pick up passengers, dodge holy cows, pull
two-wheel stunts, pay Seth-ji his rent every night, and climb the ranks from
*Naya Driver* to **AUTO RAJA**.

| Day | Night |
|-----|-------|
| ![Day](docs/screenshot_day.png) | ![Night](docs/screenshot_night.png) |

It's a bare-metal game built with the open-source [Free60 libxenon](https://github.com/Free60Project/libxenon)
SDK. It has its own software 3D renderer, a procedural city and a synthesizer
for the engine, horns and two radio stations (*Filmi Sitar FM* and *Bhangra
Beats*). The whole game is a single ~350 KB file.

> **Requires a modded console (JTAG or RGH) with XeLL.** It won't run on a
> stock Xbox 360. It isn't an XEX, so it can't be launched as a title from
> Aurora/FSD.

## ▶ Play in your browser

**[Play Auto Rickshaw Raja now](https://ritkaarsingh30.github.io/auto-rickshaw-raja/)**: no install, keyboard or gamepad, sound on.
The browser version is v1.0 compiled to WebAssembly (source on the [`web-v1.0`](../../tree/web-v1.0) branch).

## Download & play on Xbox 360

Grab `xenon.elf` (or the `.iso`) from the [**Releases**](../../releases) page.

**USB stick (easiest)**
1. Format a USB stick as **FAT32**.
2. Copy `xenon.elf` to the **root** of the stick.
3. Plug it into the console and power on with the **EJECT** button. This boots XeLL.
4. XeLL finds `xenon.elf` and starts the game.

**Disc:** burn the `.iso` as a data disc (ImgBurn → *Write image file to disc*)
and boot XeLL with it in the tray.

**Back to the dashboard:** hold the power button ~5 s to switch off, then power
on normally. A red/green ring while in XeLL/homebrew is normal on JTAG/RGH. It's
not the Red Ring of Death.

## Controls

| Button | Action |
|---|---|
| RT / LT | Accelerate / brake & reverse |
| Left stick | Steer |
| B | Handbrake (drift!) |
| A | Pick up / drop off / refuel / enter garage |
| X | **Horn** (scares cows off the road) |
| Y | Camera (chase / far / driver seat) |
| Right stick | Look around |
| LB / RB | Change radio station |
| BACK | City map |
| START | Pause |

## Gameplay

- **Passengers** wait under floating diamonds. Stop next to them, press A, then drive to the red beam.
  - *Commuter*: normal. *Office Babu*: in a hurry, good tips.
  - *Aunty-ji*: pays well but HATES bumps ("Hai Ram!"). *College Bro*: loves stunts.
  - *Tourist*: pays double. *Film Star*: unlocked later, huge fare, very picky.
- **Stunts:** Near Miss, Two Wheels, Drift King, Airtime, Cow Dodge. Chain them for combos.
- **CNG:** watch your gauge and refill at the blue pumps.
- **Pappu Auto Works:** engine, tyres, horns, bigger tank, soft shocks, and paint jobs including *Tiranga* and the *DISCO AUTO*.
- **Shifts** run 7:00–22:00, with rush hours (fares ×1.5) and monsoon showers (fares +30%).
- **Rent:** Seth-ji wants his auto rent every night, and it goes up every day. Miss it twice and it's game over.
- **Garlands:** 40 marigold garlands are hidden around the city and beach.

## Building from source

1. Build the libxenon toolchain ([instructions](https://github.com/Free60Project/libxenon#manual-build)).
   Easiest is the Docker image: `docker run -it -v $PWD:/app free60/libxenon:latest`.
2. Build the game:
   ```sh
   make DEVKITXENON=/path/to/xenon    # -> out/xenon.elf
   ```
3. Optional: build a disc image (needs `pip install pycdlib`):
   ```sh
   python3 tools/mkiso.py AutoRickshawRaja.iso out/xenon.elf README.txt
   ```

**No 360? Use the PC test build.** `make pc` builds a headless PC harness
(`platform/pc_main.c`). It runs the game with scripted input and dumps
screenshots and audio, which is handy for development.

### Code layout

| File | What it does |
|---|---|
| `src/gfx.c` | Software 3D renderer (flat shaded, z-buffered, patterned surfaces) |
| `src/world.c` | City generation, roads, buildings, collision |
| `src/game.c` | Driving physics, passengers, traffic, cows, stunts, economy, UI |
| `src/audio.c` | Synthesizer: two-stroke engine, horns, SFX, procedural radio |
| `platform/xenon_main.c` | Xbox 360 layer: video, audio, controllers |

## Roadmap

- [ ] True full screen on all TVs + sharper 640×360 multithreaded rendering
- [ ] Voice acting for passengers, Seth-ji and Pappu (Hinglish)
- [ ] Textured, colourful graphics: signboards, painted autos, chai stalls, monsoon reflections
- [ ] Power-off option in the menu, save games to USB

Ideas, bug reports and pull requests are welcome. Open an issue!

## License

MIT, see [LICENSE](LICENSE). The binary includes libxenon and newlib, whose
notices are in [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).

Not affiliated with or endorsed by Microsoft. Xbox 360 is a trademark of Microsoft.
