# Roullete for Nintendo 3DS

Roullete is a native 3D football game for Nintendo 3DS. Play as Zidane on the blue team in three-minute 11v11 matches. Use the roulette, through ball, tackle and scissor kick to create chances. The bottom screen has a pitch map and touch controls.

## Install

- **HOME Menu** — Install `Roullete-English.cia` with a title installer on a Nintendo 3DS set up for homebrew. Open **Roullete (EN)** from the HOME Menu.
- **Homebrew Launcher** — Copy `Roullete-English.3dsx` to `/3ds/Roullete-English/` on the SD card.

Both downloads include the game assets. The English CIA has title ID `000400000F8A5300`.

## Controls

| Button | Action |
| --- | --- |
| Circle Pad or D-pad | Move. Point in the direction you want to shoot or pass. |
| R | Hold to sprint. |
| A | Shoot. Near a loose ball in the air, attempt a scissor kick. |
| B | Short pass. |
| X | Play a through ball into space. |
| Y | Perform a roulette while in possession. |
| L | Tackle a nearby opponent in front of you. |
| START | Pause or resume. |

## Build

Use the devkitPro shell with the `3ds-dev` packages and Git installed.

```sh
make deps
make -j4
```

`make` creates `Roullete-English.3dsx`. Install makerom to build the HOME Menu package with `make cia`. The project uses picaGL at commit `39039f3a40d4e5bc6c69aac96668401d121c002b`. Use `PICAGL=/path/to/picaGL` to build with an already prepared copy of that revision. [makerom](https://github.com/3DSGuy/Project_CTR) · [picaGL](https://github.com/masterfeizz/picaGL)

Citro3D draws the pitch, stadium and interface. picaGL draws the players and ball. libctru provides input, touch controls, assets and audio. The game supports audio when the DSP service is available.

The runtime assets are in `romfs/`. The scripts in `tools/` can regenerate them from the original Unity assets.

## Credits

- Original Roullete game and branding by ByBerdev. The Nintendo 3DS port includes code and UI text generated with ChatGPT.
- The HOME Menu sound is `referee-whistle.wav` by Pablo-F, licensed under CC BY 3.0. The audio was converted to the Nintendo 3DS banner format. [Freesound](https://freesound.org/people/Pablo-F/sounds/90743/) · [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)
- Font notices are in `art/`.
