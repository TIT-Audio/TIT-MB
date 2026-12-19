# TIT MB

**Download all TIT Audio plugins / Descarga todos los plugins de TIT Audio: <https://tit-audio.github.io/>**

**Free multiband compressor / expander (VST3, AU)** with up to 6 bands, four kinds of dynamics per band and three phase modes, including a **Dynamic Phase** mode with no latency of its own (only the optional lookahead adds any). Free, open source (AGPLv3), no registration, no ads.

## Phase modes
The button next to the oversampling selector cycles through the three modes; Settings → *On startup* chooses the one that new instances start with (**Dynamic** by default).

- **Dynamic** (default): the signal is not split into bands and added back together. The gain of every band is applied to the whole signal with one filter made of a chain of steps, one per crossover, each with the slope of that crossover. With every band at 0 dB the output is **identical to the input**: no latency, no crossover residue, no phase change. The phase only moves where a band is actually changing the gain, and there is no pre-ringing. Peaks stay at the level of the input signal (measured against minimum phase, which can push them higher). It is not meant for splitting bands apart (mute/solo hide the other bands by gain, not by a true split).
- **Linear**: each band is a symmetric FIR (4096 taps), so the bands add up with no phase shift. Latency is 2048 samples at the base rate (more with oversampling) and it is reported to the host. Steep crossovers can show pre-ringing; that is inherent to linear phase. Works with oversampling.
- **Minimum**: classic IIR Linkwitz-Riley crossovers (24, 48, 72 or 96 dB/oct) with no latency; the bands are phase-rotated around the crossovers, so peaks can go a little higher than the input.

## Features
- Up to 6 bands. Click on the spectrum to create one (one click); drag its handle to move it. Drag the edges to change the crossovers: they **stick to the neighbouring band** (magnet). The **zipper icon** on a shared crossover separates the two bands and leaves a gap (the gap passes through unprocessed); drag the edges back together to join them again.
- Double-click an edge to **type its frequency**; double-click the range curve of a band to **type its range in dB** (for example +3 or -2.5).
- Each edge has its own slope, from 24 to 96 dB/oct (continuous values).
- Four kinds of dynamics per band: compress down, compress up, expand down, expand up. Threshold (-90 to 0 dB), range (0 to 30 dB), ratio (1:1 to infinity), knee (0 to 72 dB), attack, release, output (±30 dB) and lookahead (0 to 20 ms; the **Lookahead** switch turns it on for all bands and the latency is reported).
- Per band: solo, mute, bypass, channels (stereo / L / R / Mid / Side), stereo link, internal or external sidechain, high-pass and low-pass filters on the detector, and **free sidechain** (the detector listens to another frequency). **Audition** plays the detection signal of a band.
- The analyser only looks at the most recent audio when a host or analysis tool renders faster than real time, so the interface stays responsive.
- Live gain curve over the analyser (FFT curve or RTA bars, input, output or both; the external sidechain can be shown next to the input). The dB scale of the graph goes from ±3 to ±36 and can grow by itself while you drag a range (off by default, set in Settings).
- Global Dry/Wet (0 to 100 %), Autogain, output gain, oversampling off / x2 / x4 / x8, presets (save and load), startup preset, A/B, copy and paste between instances, undo and redo.
- 64-bit internal processing. With no bands the plugin passes the signal through untouched.
- English by default, Spanish selectable in Settings. Two background images (v1 classic, v2) selectable in Settings.

## Attack and release
- **Attack**: 0.1 ms to 500 ms. **Release**: 1 ms to 2500 ms. Both knobs show milliseconds; their travel is close to logarithmic, so the short times take the first part of the turn.
- The **A** button (auto release) makes the release adapt by itself: fast after short hits and slow when the action is sustained. With A on, the release knob is dimmed because it is not used.
- **Release floor in the bass.** A very short release on a bass band follows the waveform itself and distorts it. To avoid that, the real release of a band never goes below about 800 ms divided by the centre frequency of the band (a band from 20 to 150 Hz does not go below about 15 ms; above 1 kHz the floor is under 1 ms and is not noticeable). The release knob always shows the real minimum of the band at the bottom of its travel. The attack has no floor.

## Colours
By default by order of creation: red, blue, green, violet, orange and pink. In Settings the colours can be changed and also assigned by frequency range.

## Install
Download a build from the repository's *Actions* (artifacts for Windows, macOS and Linux), copy `TIT MB.vst3` to your VST3 folder (Windows: `C:\Program Files\Common Files\VST3`, macOS: `/Library/Audio/Plug-Ins/VST3`) and rescan in your DAW.
Unsigned macOS builds: `xattr -cr "TIT MB.vst3"` (or `.component`).

## Build from source
`cmake -B build && cmake --build build --config Release --target TITMB_VST3` (JUCE 8 is downloaded automatically; CMake 3.22+ and a C++17 compiler). Core tests (no JUCE): `g++ -std=c++17 -O1 tests/core_test.cpp -o core_test && ./core_test` and `g++ -std=c++17 -O1 tests/dyn_test.cpp -o dyn_test && ./dyn_test` (Dynamic Phase: identity at 0 dB, flat response with equal gains, per-band gains).

## License
Free software under the **GNU AGPLv3** (see `LICENSE`), built with JUCE 8. Source: https://github.com/TIT-Audio/TIT-MB
All trademarks belong to their owners; TIT MB is not affiliated with or endorsed by anyone.

---

## Resumen en español
TIT MB es un compresor/expansor multibanda gratuito (VST3 y AU) con hasta 6 bandas, cuatro tipos de dinámica por banda y tres modos de fase: **Dinámica** (por defecto, sin latencia propia (solo el lookahead opcional la añade), sin restos de crossover y sin subir picos), **Lineal** (FIR simétrico, latencia informada) y **Mínima** (IIR sin latencia). Los crossovers se pegan a las bandas vecinas (imán) y la cremallera los separa; doble clic en un borde para escribir los Hz y en la curva del rango para escribir los dB. Ataque 0,1–500 ms, release 1–2500 ms con auto release y suelo anti-distorsión en graves. Idioma por defecto: inglés (cambiable en Ajustes). Licencia AGPLv3.
