# TamaPoke Plus

![A pocket creature on a round screen](docs/img/hero.png)

A virtual pet for the **Waveshare ESP32-S3-Touch-AMOLED-1.75**: a round
466 × 466 touch screen you hold in one hand. Hatch a creature, feed it, train
it, evolve it, and battle the gyms.

I made this edition for my kids. It adds a custom creature line (ELLO), five
player characters named after the family, painted scenes, and a lot of work on
making every screen easy to read and easy to leave.

Every screen image below is the real firmware, run in the desktop emulator
that ships in this repo (`tools/emu/`). They are not mock-ups. Two things are
changed on purpose, and the captions say so: the upstream battle background is
greyed out, and the player characters use the placeholder art.

> **A fork of a fork of a fork.** None of this would exist without:
>
> 1. **[socquique/TamaPoke](https://github.com/socquique/TamaPoke)** by **Quique Tortosa**, the original (MIT).
>    The firmware, the sprite pipeline, the six-language UI, the audio bring-up and the web installer are his.
> 2. **[DylanPDao/TamaPoke](https://github.com/DylanPDao/TamaPoke)** by **Dylan Dao**: Kalos and Alola, and real-hardware save fixes.
> 3. **[reallyjustsomeguy/TamaPokeLANExp](https://github.com/reallyjustsomeguy/TamaPokeLANExp)**: working LAN battles, the Mart, the pedometer and the desktop emulator this README was shot with.
> 4. **This repo**: the changes listed under [My additions](#my-additions).
>
> Please star the original first.

> **Non-commercial fan project.** The code is MIT. The creature sprites are
> fan art from PMD SpriteCollab (CC BY-NC 4.0) of characters owned by Nintendo /
> Game Freak / The Pokémon Company. Nothing here is affiliated with or endorsed by
> them. The original trainer sprites are **not** in this repo: see
> [BUILD.md](BUILD.md#2-the-player-character-sprites). Details in
> [CREDITS.md](CREDITS.md).

---

## My additions

### 1. A bigger pet, in a painted scene

The creature is now drawn 2-3 times larger, at a whole-number scale so the
pixels stay crisp. The flat night sky is replaced by a painted scene.

![Home screen before and after](docs/img/ba_home.png)

The scene follows the clock. There are four, and every label sits on its own
backing so it reads at 4.5:1 contrast or better in all of them.

![Four home scenes](docs/img/time_of_day.png)

### 2. Navigation you can see

The upstream screens moved with hidden swipes and a small "tap: back" line.
My kids had trouble finding where to tap or which way to swipe. Now every
screen has:

- **named side tabs** that say where a swipe goes (the word on the tab is the
  title of the screen it opens);
- **one BACK pill** at the bottom, in the same place on every screen;
- **a sound for every tap and swipe**, and a "NOPE" sound for a tap that does
  nothing.

![Navigation before and after](docs/img/ba_nav.png)

| Swipe or tap a tab | BACK always works |
|---|---|
| ![Swiping between tabs](docs/img/swipe.gif) | ![The BACK pill](docs/img/back.gif) |

The same tabs and the same BACK pill, everywhere:

![Same tabs and BACK on every screen](docs/img/nav_everywhere.png)

### 3. Release asks twice, and moves YES

Upstream, holding the pet for 3 seconds opened "release", and a child could
lose a pet by accident. Now RELEASE lives in the menu, in red. It asks twice,
and the second time **YES moves to the other side**. A double tap in one spot
lands on NO.

![Release asks twice](docs/img/release_steps.png)

<p align="center"><img src="docs/img/release.gif" width="380" alt="The release flow: a second tap in the same spot lands on NO"></p>

Every yes/no dialog uses one style and one colour rule: green does something,
red cannot be undone, neutral cancels.

### 4. Battles

New backgrounds, a BACK pill under the moves, move types spelled out, and
creatures that stay inside the round glass in every animation frame.

![Battle before and after](docs/img/ba_battle.png)

<p align="center"><img src="docs/img/battle.gif" width="380" alt="A battle turn: tap a move; the turn resolves and both HP bars drop; then each move is named in turn"></p>

The twelve battle backgrounds are new, original art. They replace the old set,
whose source was never known. How they were made (model, prompts, seeds and
processing) is in [CREDITS.md](CREDITS.md#battle-and-home-backgrounds).

![12 original battle backgrounds](docs/img/battle_backs.png)

### 5. Five player characters

DENIS, DAMELI, BOM, LEIA and AIDAN, one for each kid. Pick one from the player
card; the name and colour carry through the game.

![Five player characters](docs/img/characters.png)

The art shown here is the repo's **placeholder** set
(`tools/gen_avatars_placeholder.py`, original, MIT). If you want the original
Gen 1 sprites instead, `tools/gen_avatars.py` fetches them on your own machine.
They are never committed. See [BUILD.md](BUILD.md#2-the-player-character-sprites).

### 6. ELLO, a custom creature line

ELLO (#1026) is a round orange bear, based on our family's own drawing. It is the starter on
a new save, and it evolves into ELLOW (#1027) at level 16 and ELLOMEGA (#1028)
at level 36. Its sprites are drawn in code by `tools/make_ello.py`, so they
build with no download.

![The ELLO line](docs/img/ello_line.png)

### 7. Settings, sound and power

![Settings before and after](docs/img/ba_settings.png)

- **Sound**: smooth notes (ramped, no clipping, no pop on the first sound),
  exactly one sound per tap, and a default volume of 3.
- **Battery**: the percentage shows beside the icon. The charger is set up
  for a 1100 mAh cell at 500 mA.
- **Screen-off**: the screen turns off after 2 minutes idle, and a touch wakes
  it. The wake path is tested on the board for both soft and deep sleep.
- **Easier start**: a new game starts with 50 POKE BALLs, 3 POTIONs and $500.

### 8. Tests that look at the screen

The emulator runs 55 headless test suites against the real firmware. New ones
in this edition check things a person would notice:

- `layout_test`: every key, title and battle sprite stays inside the round
  glass (r 233).
- `nav_test`: every screen you can reach has a labelled way out.
- `shots_test`: every screenshot name shows its own screen, with no twins.
- `sound_test`: every tap and swipe makes exactly one sound.

New guards are broken on purpose once, to prove their test can fail.

---

## Build and flash

See **[BUILD.md](BUILD.md)**: libraries, the avatar step, sprites, compiling
with `arduino-cli`, the 4-part flash, and the emulator.

## Credits and licence

- Code: [MIT](LICENSE), © 2026 Quique Tortosa and the contributors of each fork.
- Creature sprites: PMD SpriteCollab, CC BY-NC 4.0. Badges: CC BY 3.0 and a
  credited artist. Backgrounds: original. Everything is listed in
  [CREDITS.md](CREDITS.md).
- Non-commercial use only, for the art.

Built with [Claude Code](https://claude.com/claude-code): every change went
through emulator tests, a visual check of each frame through the round mask,
and a hardware check on the board before it counted as done.
