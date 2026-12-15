# Credits

## Where the code comes from

This is a fork of a fork of a fork. In order:

| # | Project | Author | Licence | What it brought |
|---|---|---|---|---|
| 1 | [socquique/TamaPoke](https://github.com/socquique/TamaPoke) | Quique Tortosa | MIT, © 2026 | The original: firmware, PMD sprite pipeline, six-language UI, ES8311 audio bring-up, web installer |
| 2 | [DylanPDao/TamaPoke](https://github.com/DylanPDao/TamaPoke) | Dylan Dao | MIT, same terms | Kalos and Alola, real-hardware save-corruption fixes, and more |
| 3 | [reallyjustsomeguy/TamaPokeLANExp](https://github.com/reallyjustsomeguy/TamaPokeLANExp) | reallyjustsomeguy | MIT, same terms | Working LAN battles, the Poké Mart, the step counter, the serial debugger, the desktop emulator |
| 4 | This repo | brianlevu | MIT, same terms | The ELLO line, the five characters, visible navigation, the safer release, sound, battery and power work, the v12 visuals and their tests |

The fork chain's history is not carried in this repo's git log: the history
starts fresh because the old history holds unlicensed art. The authorship
above is the record.

Built with [Claude Code](https://claude.com/claude-code).

## Trademarks

Pokémon and all related names, designs and characters are trademarks and ©
of **Nintendo / Game Freak / The Pokémon Company**. This is a non-commercial
fan project. It is not affiliated with or endorsed by any of them, and it
sells nothing.

## Art and data in this repo

| Thing | Source | Licence | Notes |
|---|---|---|---|
| Creature sprites (all species except ELLO) | [PMD SpriteCollab](https://github.com/PMDCollab/SpriteCollab) | CC BY-NC 4.0 | Not in the repo as files: you fetch and pack them (BUILD.md, step 3). Per-sprite credit: SpriteCollab's [tracker.json](https://github.com/PMDCollab/SpriteCollab/blob/master/tracker.json) |
| ELLO, ELLOW, ELLOMEGA | Drawn in code, `tools/make_ello.py`, from the family's own drawing | MIT | Original to this repo |
| Base stats, learnsets | [PokéAPI](https://pokeapi.co) | Data | Facts only, no art |
| Gym leader teams (Johto, Hoenn) | [pret/pokecrystal](https://github.com/pret/pokecrystal), [pret/pokeemerald](https://github.com/pret/pokeemerald) | Data | Team lists only, checked by `tools/verify_rosters.py`; no art taken |
| Gym badges, Kanto to Unova | [SteGriff/pokemon-badges](https://github.com/SteGriff/pokemon-badges), Stephen Griffiths 2011 | **CC BY 3.0** | Packed into `badges.h` by `tools/gen_badges.py`. This credit must travel with any build |
| Gym badges, Kalos | MarillTachiquin, ["Simple Kalos Region Badges"](https://www.deviantart.com/marilltachiquin/art/Simple-Kalos-Region-Badges-Pokemon-X-Y-410369360) | CC BY-NC-ND 3.0 tag, plus the artist's request: "Please credit me if you're going to use them" | `tools/kalos_badges.png` is kept unchanged; this line is the credit |
| Player character art (placeholder) | `tools/gen_avatars_placeholder.py` | MIT | Original to this repo; the default |
| Player character art (optional originals) | [pret/pokered](https://github.com/pret/pokered) `gfx/sprites/red.png`, `girl.png` | **Not licensed** | Nintendo art. `tools/gen_avatars.py` fetches it on your machine. Never committed here, never in a published binary |
| Music notes in `music.h` | [pret/pokered](https://github.com/pret/pokered) (Pokémon Red/Blue disassembly), via `tools/gen_music.py` | **Not licensed** | The music is © Nintendo / Game Freak. Included as in upstream TamaPoke |
| 5 × 7 bitmap font, `tools/emu/font.cpp` | [Adafruit_GFX](https://github.com/adafruit/Adafruit-GFX-Library), © 2012 Adafruit Industries | BSD | Notice at the top of the file |
| 3D-printed case | Remix of "Pokeball" by yoyothechicken, [MakerWorld #839922](https://makerworld.com/es/models/839922-pokeball) | CC BY-NC-SA | Not in this repo; credit kept because the upstream README links the case |

## Battle and home backgrounds

`tools/backs/*.png` (12 battle scenes, 240 × 112, one day and one night per
place) and `tools/home/{morning,day,sunset,night}.png` (466 × 466) are
**original images made for this project** on 2026-12-14. They replace an
earlier set of battle backgrounds whose source was never established.

- **Model:** FLUX.1 [schnell] by Black Forest Labs, through the fal.ai
  endpoint `fal-ai/flux/schnell` (4 steps, safety checker on). Text-to-image
  only: no game art, screenshots or reference images went in, and no img2img
  or LoRA was used.
- **Weights licence:** Apache License 2.0
  ([model card](https://huggingface.co/black-forest-labs/FLUX.1-schnell),
  [licence](https://www.apache.org/licenses/LICENSE-2.0)). It puts no limit on
  using or sharing outputs.
- **Service terms:** [fal.ai Terms of Service](https://fal.ai/legal/terms-of-service):
  outputs belong to the customer.
- **Licence here:** MIT, like the code. AI-generated images may not be
  copyrightable in some places; nothing here limits sharing them.
- **Processing:** deterministic Pillow steps only. Battle: box downscale from
  1440 × 672 to 240 × 112, calmer zones behind the sprites and plates, 40
  colours without dither, snapped to RGB565. Each night scene is the same
  frame re-graded (blue tint, night sky, seeded stars). Home: box downscale
  from 1024 to 233, calmer zones behind the UI, 40 colours, doubled to 466,
  black outside radius 233.
- **Prompts:** every prompt is a "16-bit pixel art landscape" of the place or
  the time of day, and each ends with "no characters, no animals, no people,
  no text".

| File | Seed | Image in batch (from 0) |
|---|---|---|
| `backs/BEACH.png`, `BEACH NIGHT.png` | 1101 | 2 of 4 |
| `backs/CAVE.png`, `CAVE NIGHT.png` | 1102 | 3 of 4 |
| `backs/MOUNTAIN.png`, `MOUNTAIN NIGHT.png` | 1103 | 1 of 4 |
| `backs/PATH.png`, `PATH NIGHT.png` | 1104 | 1 of 4 |
| `backs/SNOW.png`, `SNOW NIGHT.png` | 1105 | 1 of 4 |
| `backs/TALL GRASS.png`, `TALL GRASS NIGHT.png` | 1106 | 0 of 4 |
| `home/morning.png`, `day.png`, `sunset.png`, `night.png` | 2102 | 0 of 1 |

## Software and hardware

| Component | Author / source |
|---|---|
| GFX Library for Arduino | [moononournation](https://github.com/moononournation/Arduino_GFX) |
| SensorLib (CST9217 touch, PCF85063 RTC, QMI8658) | [Lewis He](https://github.com/lewisxhe/SensorLib) |
| XPowersLib (AXP2101 PMU) | [Lewis He](https://github.com/lewisxhe/XPowersLib) |
| Board and pinout | [Waveshare ESP32-S3-Touch-AMOLED-1.75](https://www.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.75) |
| Web installer | [ESP Web Tools](https://esphome.github.io/esp-web-tools/) (Nabu Casa) |

## The screenshots in docs/img

Made with this repo's emulator (`tools/emu/`) from the firmware source. The
"before" frames come from the TamaPokeLANExp source this fork started from,
with its battle background greyed out and, on the explore screen, its ball
logo covered by a plain ring. The creature sprites in them are PMD
SpriteCollab art (CC BY-NC 4.0); the backgrounds are the originals above.
