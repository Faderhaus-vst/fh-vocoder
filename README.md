# FH Vocoder

A classic channel vocoder (VST3, Windows) by Faderhaus. Your voice on the insert is the modulator; the carrier
is the built-in synth (play notes or chords via MIDI) or any instrument routed to the sidechain input.

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/Z6C22C3YPM)

- **Carrier:** Synth (Saw, Square, Noise, Supersaw with detune, octave, 8 voices) or Sidechain. Noise runs without MIDI (whisper).
- **Filter bank:** 8-40 bands, log/mel/linear spacing, low/high range, band width, formant shift (±12 st).
- **Envelope & output:** attack, release, sibilance (lets S/T through and adds noise to the carrier), stereo spread, mix, output.
- **Display:** LED filter bank with the voice per band, carrier as shadow, held notes and an S/T lamp.
- **Presets:** Classic Robot, Deep Robot, French Touch, Choir Pad, Glass Choir, Sidechain Pad, Whisper, Radio Robot.
- No latency. English by default, German in Faderhaus; light and dark; scalable window.

## Routing in FL Studio

Put the plugin on the vocal mixer track. To play the internal synth, add a **MIDI Out** channel in the Channel Rack,
set its port to the one shown in the plugin's wrapper (Settings → MIDI input port) and write notes in its piano roll.
For the sidechain: route the instrument's mixer track to the vocal track with **Sidechain to this track**, then pick
it as input 2 in the wrapper's Processing tab (or in the plugin's sidechain input).

## Build

```
cmake -S . -B build -A x64
cmake --build build --config Release
build\PbVocoderTest_artefacts\Release\PbVocoderTest.exe
```

`kit/` and `design/` are copies of the shared plugin kit and design system.
