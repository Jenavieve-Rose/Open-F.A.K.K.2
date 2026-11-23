# Lip-sync data (.lip)

**Source:** the output of Ritual's lipsync tool (`fakk2-master/source/utils/lipsync`, a project file only) as found in the retail data.

**Layout.** Text with CRLF line ends: the sound's length in seconds as a float, then one integer mouth amplitude per line, sampled 20 to 27 times a second.

**Checks.** At most 65,536 samples, a length in (0, 600] seconds, levels 0..65535.

**Retail data.** 1,137 files parse. Each length matches its sound's within 0.1 s, apart from one reviewed exception; 120 have no sound of the same name. Both are listed in `tests/golden/audio-report.txt`.
