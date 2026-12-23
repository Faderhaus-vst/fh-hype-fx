# FH Hype FX

A creative FX toolbox for vocals and instrumentals (VST3, Windows) by Faderhaus.
Grab a phrase from your track, turn it into something new and drag the effect straight into your DAW as a WAV.

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/Z6C22C3YPM)

## Tabs

- **Riser** – reverse-reverb swell that ends exactly where your phrase begins (length in bars, pre-delay, size,
  tone with filter sweep, pitch rise, tempo-synced tremolo, level, with or without the phrase).
- **Stutter** – click a word and it gets chopped and repeated (rate incl. triplets, repeats, speed-up/slow-down ramp,
  pitch step per repeat, gate, fade, gain ramp, dry, replace or insert).
- **Tape** – tape stop at the end, tape start at the beginning, or both (length, curve, darken, crunch).
- **Reverse** – flip the whole clip, a selection or every beat, optional ghost reverb before flipping.
- **Throw** – echo and/or reverb throw on the last word or a selection, with a tempo-synced tail.
- **Glitch** – slices shuffled, repeated, flipped and pitched by seed.
- **Impact** – booms, uplifters, downlifters, cymbal-like swells and hits generated from scratch, synced to the tempo.

## Workflow

1. Play your track. **GRAB** takes the last 1/2/4/8 bars from a rolling buffer (ending on the last bar line while the
   host plays). **REC** is record on play: it waits until sound comes in and then records 1/2/4/8 bars, starting on the
   bar line before the first sound while the host plays. You can also drop an audio file onto the plugin.
2. Pick a tab and shape the result. The big display shows the input (IN) and the result (OUT).
   In **Stutter** drag the slice in IN to where you want it (snaps to the stutter grid, hold Alt for free placement).
   In **Glitch** roll the dice, then drag a marked glitch in OUT onto another slice to move it.
3. **Play** previews the result (starting on the next bar while the host plays), **Loop** repeats it.
   Click in OUT to play from there, drag in OUT to choose the part you want to hear, double-click for all.
4. Drag **Drag to DAW** into a track. You get only the effect (the riser without the phrase, only the stutter repeats,
   only the echo/reverb throw, only the tape stop ...). The file starts on the beat grid, so it snaps into place.
   The WAV is also kept in `Documents\Faderhaus\Hype FX`.

The audio input passes through unchanged (no latency). English by default, German in the settings (gear); light and dark.

## Build

```
cmake -S . -B build -A x64
cmake --build build --config Release
build\PbHypeFxTest_artefacts\Release\PbHypeFxTest.exe
```

`kit/` and `design/` are copies of the shared plugin kit and design system.

