# Sounds: WAV and MP3

**Source:** Microsoft's RIFF/WAVE format (`fmt `, `data`, `fact`, `cue ` chunks); ISO/IEC 11172-3 and 13818-3 layer III. `fakk2.exe`'s strings ("Microsoft PCM format only", "Missing data chunk") show the retail WAV loader took PCM only; MP3 went through a separate path.

**WAV.** RIFF chunks are walked (at most 256); `fmt ` gives format, channels, rate and bits; `data` the samples; the first `cue ` point is the loop start, as in Quake III. Format 1 (PCM, 8 or 16 bit) decodes to signed 16-bit; format 0x55 (MPEG layer III) decodes its data chunk as MP3.

**MP3.** A bare stream, with leading padding or an ID3v2 tag skipped, decoded by minimp3 (`vendor/minimp3`, CC0) built layer III only and without SIMD so every architecture produces the same samples.

**Checks.** Rate 8,000..48,000 Hz, 1 or 2 channels, ≤ 15 minutes, file ≤ 32 MB; a chunk may not run past the file; the loop start lies inside the sound; an MP3 stream may not change rate or channels.

**Retail data.** 1,691 WAV (all PCM; `sound/misc/null.wav` is empty on purpose) and 1,396 MP3 (880 wrapped in RIFF) decode. Three `fact` chunks state 8× the real length; they are listed in `tests/golden/audio-report.txt`.
