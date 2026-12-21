# Leonida 2.0.0 for GTA VI 01.003.001

**In-game validation is pending.** This is work in progress for
`PPSA38500` 01.003.001 only. Players on 01.002.001 stay on 1.2.0.

Both games have the same title ID. Before applying changes, Leonida compares
three unmodified portions of the game code with the bytes in
[`game_build.h`](../game_build.h). All three must match.

## What is ready for testing

[`PORTED`](../patches.h) lists 25 of 33 settings as test candidates. They cover
frame rates, resolution, graphics, camera options, the profile option, intro
logos, recording, vibration and closing the game. Only 60 FPS, 120 Hz, Close
game fix and FOV default to on.

Eight settings stay off even if an existing settings file enables them.
The shared runtime memory setup still belongs to 01.002.001. Keep all
features requiring it disabled.

* Check weather and rain in the unmodified game before deciding whether to
  carry either fix forward.
* The settings tab has a row for every option: 39 rows in eight sections,
  108 label keys. [tabrows.py](tabrows.py) adds the 19 rows of 2.0.0 to the
  relocated 1.2.0 data. The World weather and time rows stay excluded. Their
  15 donor edits live only in [the test data](world_rows.h). Confirm the menu
  objects and value updates in game.
* Custom radio has updated station rules and shared player data. The wheel
  callback, asset fields, mixer state and song labels still need live checks.
* Gyro aim and Smooth steering need camera and vehicle tests. The offline
  Store notice needs a check of the selection event and time window.
* ATM cash steps needs the current UI classes and picker layout confirmed.
  The old fixed text addresses are disabled. The colour filter also stays
  off until its modifier data and interactions with game effects are verified.

The existing XML belongs to 01.002.001. A new XML comes last and will omit
the settings tab. The [new memory map](caves.map) includes reservations for
unfinished features. External mod overlaps reported by `--compat` apply only
to the [old map](../caves.map).

## Offline checks

Run from the repository root in a Linux build environment with Python 3,
NASM and a C compiler. The optional `--gyro` comparison requires GCC and
binutils matching the project build image.

```sh
python3 -B src/check_caves.py --report
python3 -B src/port/check_asm.py --gyro
for test in src/tests/test_*.c; do
    output="/tmp/$(basename "$test" .c)"
    cc -std=c11 -Wall -Wextra -Werror -O2 -Isrc "$test" -o "$output" && "$output" || exit 1
done
```

For a local comparison, supply the two ELF extracts in **new, old** order.
Use the original scan of the 1.2.0 source for the layout check. Its line
numbers belong to that tag. Keep the game files and scan outside this repository.

```sh
/tmp/test_game_build /path/to/01.003.001/eboot.elf /path/to/01.002.001/eboot.elf
git show v1.2.0:src/patches.h | python3 -B src/port/layout.py - /path/to/sites.csv --verify src/patches.h
python3 -B src/port/check_live.py /path/to/01.003.001/eboot.elf
```

`check_live.py` decodes every code line a LEONIDA row switches while the game runs (with objdump) and checks that
no thread stopped at an instruction boundary can be left inside a changed instruction, in either direction. Add a
group to its `LIVE` table when a row starts switching it live.

After a change to the rows in `tabrows.py`, the same command with `--write src/patches.h` instead of `--verify`
puts the tab data, the row defines and the row list pointer into patches.h and then verifies them.

The comparison covers 133 candidate rows, six pacing rows and two alternate
vignette rows. Of those, 130 have original bytes in the target file. The
remaining 11 expect zero-filled padding at the end of the code segment.
Only a live check can confirm that padding. Some options share addresses,
so the row count includes repeats. The assembly check compares rebuilt bytes
with the header, including some disabled features. These tests cannot confirm
game behavior.

The six deferred settings that use the shared block and the colour filter
have a separate check. Of 137 rows, 17 have file bytes and 120 expect runtime
storage. For the 15 excluded World rows, 13 compare directly and two check
zero placeholders for relocated pointers. The ATM and colour filter tests
use simulated data. Confirm the installed executable matches the offline
extract before relying on these comparisons.
