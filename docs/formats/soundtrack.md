# Soundtracks (.mus)

**Source:** the loader `MUSIC_LoadSoundtrackFile` in `fakk2.exe` (its messages are in the executable's strings); the same code survives in openmohaa's `code/client/snd_openal_new.cpp`.

**Grammar.** `path <directory>`; `<mood> <file>` adds a song whose alias is the mood (a lone file name uses its name without extension); `!<mood> <command> [args]` with `volume v`, `fadetime t`, `loop`, `restart`, `interrupt`. Comments are `//`. A command for a song not yet defined, or an unknown command, was printed and skipped; `volume` with no number reads as 0 (`atof`).

**Checks.** At most 16 songs (`MAX_MUSIC_SONGS`); a file with no songs fails.

**Retail data.** 50 files. Two faulty lines (a `volume` without its number, a command commented out mid-line) and songs naming missing files are reviewed in `tests/golden/audio-report.txt`.
