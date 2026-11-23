# Sound manager files and alias lists

**Source:** `SoundManager::Save` in Ritual's `fgame/soundman.cpp` (sound manager files); `qcommon/alias.h` in Ritual's release and the alias parameter strings in `fakk2.exe` (aliases).

**Sound manager (`maps/<map>.snd`).** Source: `SoundManager::Save` in Ritual's `fgame/soundman.cpp`. A level script the game's sound manager writes: `spawn <class> key value ...` lines for `TriggerSpeaker`, `RandomSpeaker`, `TriggerMusic` and `TriggerReverb`, ending in `end`. At most 4,096 entities and 64 keys each. 34 retail files parse; a speaker's `sound` names an existing file, except named speakers left empty for a script to fill.

**Aliases.** Source: `qcommon/alias.h` in Ritual's release and the parameter strings in `fakk2.exe`. `alias` and `aliascache` lines in TIKI `init` blocks, level scripts and menus: `alias <name> <file> [weight f] [maxuse n] [timeout f] [stop] [global]`. A missing or negative value, or an unknown parameter, was printed and the alias kept, so the parser records the message and keeps the default. A name picks among the aliases named exactly so or so plus digits (`snd_idle` → `snd_idle1`, `snd_idle2`), weighted. Faults in the retail data (five `weight` lines with no value in `models/tyler.tik`, missing files) are reviewed in `tests/golden/audio-report.txt`.
