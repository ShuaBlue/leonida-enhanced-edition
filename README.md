# Leonida Enhanced Edition

A payload that patches Grand Theft Auto VI on a jailbroken PS5 while the game runs: a higher frame rate with 120 Hz output, weather and
rain fixes, a radio station with your own music, camera and picture options, and a LEONIDA tab in the game's
settings. A continuation of [VI-Patch](https://github.com/ZiZc3/VI-Patch) by ZiZc3, based on VI-Patch 1.9.5.

**For GTA VI version 01.003.001 only.** Tested on `PPSA38500`. `PPSA01547` and `PPSA29660` are accepted only when
their game code is identical to it (not tested by us). It checks the game first: on any other version, or when another
mod changed the code it checks, it changes nothing and says so in a notification. On 01.002.001 (`PPSA38500`), stay on
[1.2.0](https://github.com/lowbit/leonida-enhanced-edition/releases/tag/v1.2.0) (Payload Manager source:
`https://github.com/lowbit/leonida-enhanced-edition/releases/download/v1.2.0/payloads.json`), and do not run 1.2.0 on
01.003.001.

**Video:** [Leonida Enhanced Edition 2.0.0 on YouTube](https://youtu.be/Dk9AVzvFB3M) (80 s, every main feature)

![Rain fix off and on](images/screens/rain-fix.jpg)

<table>
<tr><td><img src="images/screens/leonida-tab.jpg" alt="The LEONIDA tab"></td><td><img src="images/screens/custom-radio.jpg" alt="Custom radio"></td></tr>
<tr><td><img src="images/screens/color-filters.jpg" alt="Color filters"></td><td><img src="images/screens/atm-cash-steps.jpg" alt="ATM cash steps"></td></tr>
</table>

## Install

1. Download `leonida-ee.elf` from the [latest release](https://github.com/lowbit/leonida-enhanced-edition/releases/latest)
   (the release lists its SHA-256).
2. In [PS5 Payload Manager](https://github.com/itsPLK/ps5-payload-manager), upload it and add it to the autoload list
   after kstuff. Or add this source (Settings, Manage Sources) to install and update it from there:
   `https://github.com/lowbit/leonida-enhanced-edition/releases/latest/download/payloads.json`
3. Take VI-Patch out of autoload: only one of the two can run.
4. Reboot, or load it from Payload Manager, then start GTA VI. A notification says how many patches went in.

Load it before GTA VI starts (autoload does that). Loaded later, 120 Hz and 40 FPS stay off and the Close game fix
comes too late.

## Settings

- Set everything in the game: **Settings > LEONIDA**. Every option has a row. Rows that work live switch at once;
  the others say that they apply at the next game start. Your choices are saved in `/data/leonida-ee/settings.txt`,
  so there is no need to edit it. One exception: with Unlock Hidden Settings off the tab is gone from the next start,
  and `Unlock hidden settings=1` in settings.txt (or Custom radio on) brings it back.
- Custom radio music: `/data/leonida-ee/radio/` (MP3, FLAC, OGG, WAV). Subfolders are playlists, each with an optional
  `cover.png` or `cover.jpg`. A `radio` folder on a USB drive or extended storage works too.
- Coming from VI-Patch: your settings and music move over by themselves at the first start. `/data/vi-patch/` is kept,
  with a note that says what moved.
- Do not run HQ Cash Control together with ATM cash steps: both would step the ATM amount.
- Log: `/data/leonida-ee/payload.log`.

## Features

| Feature | Default | What it does | Tested |
|---|---|---|---|
| 60 FPS | on | Removes the 30 fps cap. On a base PS5 at 1440p the game then runs at about 30 to 40 fps (measured); for a steady rate use 40 FPS. | Partly |
| 40 FPS | off | A steady 40 fps. Needs 120 Hz. Use 60 FPS or 40 FPS, not both. | Yes |
| 120 Hz | on | Switches the video output to 120 Hz so frames are paced evenly; needed for 40 FPS. The screen must support it. | Partly |
| 1080p / 720p | off | Renders at a lower resolution for a steadier frame rate. | Partly |
| PS5 Pro preset (TAA / PSSR) | off | The base PS5 graphics preset on a PS5 Pro, for more fps. | Not yet |
| PSSR auto exposure | off | PS5 Pro with PSSR: less sky flashing when driving fast. | Not yet |
| Weather fix | on | The season follows your story chapter. It also releases weather that a mission left stuck (that part was not seen on 01.003.001). It does not make rain: that is the Rain fix. | Partly |
| Rain fix | on | Rain days really rain. Without it the forecast says rain but the sky and roads stay dry, because the season rain types have no rain clouds. The 01.003 game update did not fix this. | Yes |
| Close game fix | on | Close Game after loading a save no longer hangs with CE-108255-1. | Yes |
| Remote Play vibration fix | off | Controller vibration over Remote Play. | Partly |
| First person | off | R3 + D-pad Right switches first and third person. | Yes |
| Freecam | off | R3 + D-pad Left: a free camera. | Yes |
| Gyro aim | off | Hold L2 on foot and turn the controller to aim. | Partly |
| FOV | on | Third and first person field of view, both live in the tab. | Yes (third person) |
| Ultrawide 21:9 / 32:9 | off | For ultrawide monitors set to stretch. | Yes |
| Unlock hidden settings | on | The LEONIDA tab and the game's hidden settings rows. | Yes (the tab) |
| Color filter | off | Eleven color looks, with a strength row. | Yes |
| No Vignette, No lens flare, No Bloom | off | Picture options, switched live in the tab. | Yes |
| No Dark Edges, No depth of field, No Motion Blur, No Camera Shake | off | Picture options, switched live in the tab. | Partly |
| Skip intro logos | off | Skips the Rockstar logo movie. | Yes |
| No criminal profile | off | Crimes no longer lower your criminal profile. | Partly |
| Offline Store notice | off | Offline only: Store shows your text from `store.txt` instead of an empty page and a network error. | Yes |
| Allow recording everywhere | off | The game never pauses PS5 recording or blocks screenshots. | Partly |
| Smooth steering | off | Small stick movements steer more gently in vehicles. | Partly |
| ATM cash steps | off | Fixed amount steps at an ATM: D-pad Left / Right $1, L1 / R1 $100, L2 / R2 $1,000. | Yes |
| Custom radio | off | A Custom station with your own music, at a steady level. In the radio wheel: R2 / L2 skip, L3 next playlist. | Yes |

"Tested" is for `PPSA38500` 01.003.001 on a base PS5 (FW 13.00). Yes: seen working or measured in the game. Partly:
switched on and checked in the game's memory or the log, not seen on screen.

## Building

`build/build.sh` builds everything in Docker; the output is `src/leonida-ee.elf`. Pushing a `v*` tag builds the
release on GitHub with the ELF and its SHA-256.

## Thanks

Thanks to everyone who contributed to VI-Patch and to Leonida Enhanced Edition. Third-party code and its licences:
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
