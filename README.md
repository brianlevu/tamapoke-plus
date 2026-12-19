# TamaPoke Plus

![A pocket creature on a round screen](docs/img/hero.png)

A virtual pet for the **Waveshare ESP32-S3-Touch-AMOLED-1.75**: a round
466 × 466 touch screen you hold in one hand. Hatch a creature, feed it, train
it, evolve it, and battle the gyms.

I made this edition for my kids. It adds a custom creature line (ELLO), five
player characters named after the family, painted scenes, and a lot of work on
making every screen easy to read and easy to leave.

Every screen image below is the real firmware 3.48, run in the desktop
emulator that ships in this repo (`tools/emu/`), then cropped to the round
glass. They are not mock-ups. One thing is changed on purpose: the player
characters use the repo's placeholder art.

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

## What is in it

The newest firmware is **3.48**. See [the release notes](docs/release-notes/v3.48.md).

![ELLO on the home screen](docs/img/hero.png)

### 1. A bigger pet, in a painted scene

The creature is drawn 2-3 times larger, at a whole-number scale so the pixels
stay crisp, in a painted scene that follows the clock: morning, day, sunset
and night. Every label sits on its own backing so it reads at 4.5:1 contrast
or better in all four.

![Four home scenes](docs/img/home_scenes.png)

### 2. Care that feels like care

The FEED tile is one big berry. Tap it and pick a food: Cheri, Oran or Wepear
berries, or a Poke Puff. Each creature has a favourite. It says hello by
name when the screen wakes, goes to bed on its own at 20:00, sulks when hungry
and gets visitors on the ground.

![Food choices, a feeding, a greeting](docs/img/care.png)

![Asleep, hungry, and after a mess](docs/img/life.png)

### 3. Navigation you can see

The upstream screens moved with hidden swipes. My kids could not find where to
tap. Now every screen has named side tabs with page numbers, one BACK strip in
the same place that says where it goes, and a sound for every tap and swipe
(and a "NOPE" for a tap that does nothing). RELEASE lives in the menu, in red,
and asks twice, and the second time **YES moves to the other side**.

![Menu, profile, medals and team](docs/img/me.png)

### 4. Battles and gyms

New backgrounds, centred HP plates, move types as colour dots, a BACK strip
under the moves, and RUN asks first. Gym rematches work, and the ladder opens
on your next unbeaten gym. Medals and badges track the wins.

![Battle, moves, a hit](docs/img/battle.png)

![Gym ladder and a gym fight](docs/img/gyms.png)

The twelve battle backgrounds are new, original art. They replace the old set,
whose source was never known. How they were made (model, prompts, seeds and
processing) is in [CREDITS.md](CREDITS.md#battle-and-home-backgrounds).

![12 original battle backgrounds](docs/img/battle_backs.png)

### 5. Dex, box and moves

A Pokedex like the games: seen is a dark shape, caught is colour, raised gets
a star, and the counter reads caught over total. The box pages with side tabs,
and a creature can always learn at least one move.

![Dex pages and the box](docs/img/dex_players.png)

![Box and move learning](docs/img/more.png)

### 6. Five player characters

DENIS, DAMELI, BOM, LEIA and AIDAN, one for each kid. Pick one from the player
card; the name and colour carry through the game.

![Five player characters](docs/img/characters.png)

The art shown here is the repo's **placeholder** set
(`tools/gen_avatars_placeholder.py`, original, MIT). If you want the original
Gen 1 sprites instead, `tools/gen_avatars.py` fetches them on your own machine.
They are never committed. See [BUILD.md](BUILD.md#2-the-player-character-sprites).

### 7. ELLO, a custom creature line

ELLO (#1026) is a round orange bear, based on our family's own drawing. It is the starter on
a new save, and it evolves into ELLOW (#1027) at level 16 and ELLOMEGA (#1028)
at level 36. Its sprites are drawn in code by `tools/make_ello.py`, so they
build with no download.

![The ELLO line](docs/img/ello_line.png)

### 8. Settings, sound and power

- **Sound**: smooth notes (ramped, no clipping, no pop on the first sound),
  exactly one sound per tap, and a default volume of 3.
- **Battery**: the percentage shows beside the icon. The charger is set up
  for a 1100 mAh cell at 500 mA.
- **Screen-off**: the screen turns off after 2 minutes idle, and a touch wakes
  it. The wake path is tested on the board for both soft and deep sleep.
- **Easier start**: a new game starts with 50 POKE BALLs, 3 POTIONs and $500.

### 9. Tests that look at the screen

The emulator runs 88 headless test suites against the real firmware. New ones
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
