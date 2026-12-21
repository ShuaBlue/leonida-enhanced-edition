# Leonida Enhanced Edition

A payload that patches Grand Theft Auto VI on a jailbroken PS5 while the game runs: 60 fps at 120 Hz, weather and
rain fixes, a radio station with your own music, camera and picture options, and a LEONIDA tab in the game's
settings. A continuation of [VI-Patch](https://github.com/ZiZc3/VI-Patch) by ZiZc3, based on VI-Patch 1.9.5.

**For GTA VI `PPSA38500` version 01.002.001 only.** Do not use it with any other version. 2.0.0, for 01.003.001, is
in the works.

## Install

1. Download `leonida-ee.elf` from the [latest release](https://github.com/lowbit/leonida-enhanced-edition/releases/latest)
   (the release lists its SHA-256).
2. In [PS5 Payload Manager](https://github.com/itsPLK/ps5-payload-manager), upload it and add it to the autoload list
   after kstuff. Or add this source (Settings, Manage Sources) to install and update it from there:
   `https://github.com/lowbit/leonida-enhanced-edition/releases/latest/download/payloads.json`
3. Take VI-Patch out of autoload: only one of the two can run.
4. Reboot, or load it from Payload Manager, then start GTA VI. A notification lists the patches that went in.

Load it before GTA VI starts (autoload does that). Loaded later, 120 Hz and 40 FPS stay off and the Close game fix
comes too late.

## Settings

- In the game: **Settings > LEONIDA**.
- Or `/data/leonida-ee/settings.txt`: `name=1` on, `name=0` off, read every time GTA VI starts.
- Custom radio music: `/data/leonida-ee/radio/` (MP3, FLAC, OGG, WAV). Subfolders are playlists, each with an optional
  `cover.png` or `cover.jpg`. A `radio` folder on a USB drive or extended storage works too.
- Coming from VI-Patch: your settings and music move over by themselves at the first start. `/data/vi-patch/` is kept,
  with a note that says what moved.
- Log: `/data/leonida-ee/payload.log`.

## Features

| Feature | Default | What it does | Tested |
|---|---|---|---|
| 60 FPS | on | Removes the 30 fps cap. | Yes |
| 40 FPS | off | A steady 40 fps. Needs 120 Hz. Use 60 FPS or 40 FPS, not both. | Partly |
| 120 Hz | on | Switches the video output to 120 Hz, so 60 fps is paced evenly. The screen must support it. | Yes |
| 1080p / 720p | off | Renders at a lower resolution for a steadier frame rate. | Partly |
| PS5 Pro preset (TAA / PSSR) | off | The base PS5 graphics preset on a PS5 Pro, for more fps. | Not yet |
| PSSR auto exposure | off | PS5 Pro with PSSR: less sky flashing when driving fast. | Not yet |
| Weather fix | on | The season follows your story chapter, and weather that a mission left stuck starts changing again. It does not make rain: that is the Rain fix. | Partly |
| Rain fix | on | Rain days really rain. Without it the forecast says rain but the sky and roads stay dry, because the season rain types have no rain clouds. | Partly |
| Close game fix | on | Close Game after loading a save no longer hangs with CE-108255-1. | Yes |
| Remote Play vibration fix | off | Controller vibration over Remote Play. | Yes |
| First person | off | R3 + D-pad Right switches first and third person. | Partly |
| Freecam | off | R3 + D-pad Left: a free camera. | Yes |
| Gyro aim | off | Aim by turning the controller while aiming with L2. | Yes |
| FOV | on | Third person field of view from `fov.txt` and a first person zoom row, both live. | Partly |
| Ultrawide 21:9 / 32:9 | off | For ultrawide monitors set to stretch. | Yes |
| Unlock hidden settings | on | The game's hidden settings rows and the LEONIDA tab. | Partly |
| Color filter | tab | Eleven color looks in Settings > LEONIDA > Picture. | Partly |
| No Vignette, No Dark Edges, No depth of field, No lens flare, No Bloom, No Motion Blur, No Camera Shake | off | Picture options, most can be switched live in the tab. | Yes |
| Skip intro logos | off | Skips the Rockstar logo movie. | Yes |
| No criminal profile | off | Crimes no longer lower your criminal profile. | Yes |
| Offline Store notice | off | Offline only: Store shows your text from `store.txt` instead of an empty page and a network error. | Yes |
| Allow recording everywhere | off | The game never pauses PS5 recording or blocks screenshots. | Partly |
| Smooth steering | off | Small stick movements steer more gently in vehicles. | Yes |
| ATM cash steps | off | Fixed amount steps at an ATM: D-pad Left / Right $1, L1 / R1 $100, L2 / R2 $1,000. | Yes |
| Custom radio | off | A Custom station with your own music. In the radio wheel: R2 / L2 skip, L3 next playlist. | Partly |

"Tested" is what was seen working in the game on a base PS5 (FW 13.00) for this release.

`src/PPSA38500.xml` holds most of the same patches for [PS Patch System](https://github.com/illusionyy/ps-patch-system).
It was not tested on the console for this release. Use the XML or the payload, not both.

## Building

`build/build.sh` builds everything in Docker; the output is `src/leonida-ee.elf`. Pushing a `v*` tag builds the
release on GitHub with the ELF and its SHA-256.

## Thanks

Thanks to everyone who contributed to VI-Patch and to Leonida Enhanced Edition. Third-party code and its licences:
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
