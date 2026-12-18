# Reference replays

Recordings for the game's replay harness. They also run in the fork's CI on every push (`.github/workflows/replays.yml`).

Recordings for the game's replay harness (`--record`, `--replay`, `--headless`, `--expect`), added on 2026-12-12
on the `hires` branch, then called `mac-architecture` (`e5a6069`). Each race has two files:

- `<name>.scr`: the recording. Plain text: a random seed, then the keys and gamepad values with their 50 Hz tick.
- `<name>.sum`: the expected checksum of the game state on every tick (`tick hash`), ending with `end`.

18 races, all driven by the shim's autopilot (`AP=<speed>,16,4,128,1`, the speed is in the file name): every standard
track, every Super League track, Little Ramp a second time at 16000, and `std-1-little-ramp-collisions-17000`
(`AP=17000,16,4,190,1`, steering off-centre), in which the cars are in contact on 72 ticks. Each starts with S, the race and the 4-second
label, and quits after the end-of-race screen. Recorded on Linux (the VM); the Mac gives the same checksums on every tick.
Whether the cars collide depends on the random seed; the collision race took four recordings to get one that does.

The checksums were made again on 2026-12-15 for the restart fixes (the car put back where it can carry on, and rescued from
the gap of a jump). The driving is the same as before to the end in 13 of the 18 races; in the other 5 it is the same up to a
rescue from a gap that didn't happen before. After that the recorded keys drive blind, which still tests the game.

A 19th race, `std-4-big-ramp-gap-8000`, is for those fixes: too slow for the first jump on Big Ramp, so the car falls in the gap
and must be put back before the ramp, then beyond the jump when it fails again.

`wreck-super-7-high-jump-18000` and `wreck-std-4-big-ramp-15000` are the same keys as the races they're named after, with
the line `rules wreck` in the recording (`--wreck`): the car is wrecked by its damage and loses the race. In the second the
damage has to last through the car being put back on the track.

`falls-super-5-ski-jump-18000` is the same keys as that race with the line `rules falls` (`mac-edition` only): the car falls
faster from high up. Its first fall is from 136 m.

`crane-std-1-little-ramp-19000` and `crane-super-4-big-ramp-15000` are the same races with `rules crane` (`--crane`): the
drop start, then the car lifted from both sides of the track. Boost is tapped every 3 seconds, which drops it.

Space and A choose in the menus since 2026-12-16. Two recordings had boosts after the race was over, which would now start
another one; those keys were taken out of the recordings, and the checksums are the same as before.

## Running them

    tests/replays/run_replays.sh build/StuntCarRacer.app/Contents/MacOS/StuntCarRacer   # Mac
    tests/replays/run_replays.sh build/stuntcarracer                                    # Linux (SDL 2 build; uses xvfb-run when there is no display)

On Linux the game reads `Bitmap`, `Tracks`, `Sounds` and `DejaVuSans-Bold.ttf` from the program's folder: link them into
`build/` first, or every race fails (the game crashes when a track file is missing).

The script replays every race headless with `--expect` and prints one line each; it exits with 1 if any race differs.
A difference prints the first tick that differs. To see which variables changed, replay that race with
`--dump file` on the old and the new build and compare the two files: one line per tick, every variable by name.

Run them before committing any change to the main loop, the game state or the renderer (`AGENTS.md`). Headless replays don't draw:
all of them take about 5 s on the M3 and 2 s on the VM.

## Making a new one

Play with `--record file.scr --checksums file.sum` from an SDL2 build, then quit normally (Escape from the menu) so the
recording gets its `end` line. A recording made on one system plays on the other. A new recording is only needed when
the game's behaviour is meant to change (for example a real bug fix in the core): then re-record, and say why in the commit.
