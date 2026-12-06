# Analog Plugins

Analog-style audio plugins (VST3) built with [JUCE](https://juce.com): console
channel strips, compressors, EQs. One repository, shared DSP and GUI building
blocks, one CI pipeline.

![FlowVocalStrip](docs/flowvocalstrip.png)

## Plugins

| Plugin | Description | Status |
| --- | --- | --- |
| [FlowVocalStrip](plugins/FlowVocalStrip) | Console-style vocal channel for rap vocals: preamp, gate/expander, 4-band EQ, FET + opto compressors with parallel mix, de-esser, output fader, soft clipper | first version |
| [BusComp](plugins/BusComp) | VCA-style stereo bus compressor with stepped attack/release, auto release, sidechain HPF, oversampled output drive and parallel mix | first version |
| [EchoDeck](plugins/EchoDeck) | Tape echo for vocal throws: tempo sync, tape saturation, wow & flutter, tone, ducking, ping-pong, self-oscillating feedback | first version |
| [WaterVerb](plugins/WaterVerb) | Plate and spring reverb for vocals: pre-delay, decay, damping, send EQ, driver saturation, motion, width, ducking | first version |

### FlowVocalStrip

Signal flow: **Preamp → Gate → EQ → FET → Opto (parallel mix) → De-Esser → Output → Clipper** (EQ can be moved after the
dynamics with **POST**). Every section has an illuminated **IN** button with a click-free
crossfade. The whole chain runs at 4x oversampling (61 samples latency, reported to the host).

- **Preamp**: gain ±20 dB, phase, HPF (off / 40…200 Hz), drive with three characters:
  *Clean*, *Iron* (transformer: odd harmonics, more in the low end), *Tube* (mostly 2nd harmonic)
- **Gate**: threshold, range (how far it closes, 0…80 dB), release 10 ms…2 s; gate with 6 dB
  hysteresis and 30 ms hold, or **EXP** for a gentler 1:2 downward expander. Open = bit-transparent
- **EQ**: low shelf, two parametric mids with Q, high shelf (±15 dB), console colour coding
- **FET compressor**: fixed threshold driven by Input, attack 20 µs…800 µs, release 50 ms…1.1 s,
  ratio 4 / 8 / 12 / 20 and **Smash** (all-buttons mode: over-compression and extra bite)
- **Opto leveler**: Peak Reduction and Gain; two-stage, program-dependent release with memory
- **De-esser**: dynamic high shelf (only the band above the frequency is turned down),
  threshold, **LISTEN** solos the detected band
- **Parallel**: **DYN MIX** blends FET + opto against their own input (0 % = dynamics out,
  in phase, so no comb filtering)
- **Output** fader with input and output peak LEDs, then the **Clipper**: ceiling −12…0 dB and softness
  (0 % hard, 100 % bends from about 10 dB below the ceiling); the fader drives into it.
  It clips at the 4x rate, so it does not alias; downsampling lets peaks rise up to about
  2 dB over the ceiling on dense, bright material (no hard limit after it, that would alias)
- **Metering**: gain reduction needles for FET and opto, GR LEDs for de-esser, gate and
  clipper, peak LEDs for input and output, and a **VU meter** on the output with real VU
  ballistics (300 ms to 99 %, about 1 % overshoot) and a peak lamp at -1 dBFS. Click the VU
  face to set 0 VU to -18, -14 or -10 dBFS (saved with the session)
- **GUI**: the blue *Flow* console look. Panel, knobs (filmstrips, 128 positions each),
  switches and fader cap are rendered in Blender, with wear: fine scratches, polished spots
  where hands grip the knobs and rest on the panel, grime along edges, worn silkscreen.
  Resizable from 60 % to 200 %; legends and scales are drawn sharp at every size.
- Factory presets: *Rap Lead - Aggressive*, *Rap Lead - Smooth*, *Ad-libs*, *Doubles*, *Hook*,
  *Rap Lead - Rapid Fire* (fast, dense verses), *Rap Lead - Parallel Smash*,
  *Verse - Storytelling*, *Doubles - Tight* (gate cuts the tails of the stack),
  *Ad-libs - Shout*, *Ad-libs - Phone* (lo-fi band), loudness-matched so switching compares sound, not level. They are starting points, set by
  measurement rather than by ear: adjust to your voice and mic.

![BusComp](docs/buscomp.png)

### BusComp

- **Threshold** -40…0 dB, **Ratio** 1.5 / 2 / 4 / 10 : 1 (soft knee 2 dB)
- **Attack** 0.1 / 0.3 / 1 / 3 / 10 / 30 ms, **Release** 0.1 / 0.3 / 0.6 / 1.2 s / **Auto**
  (program dependent: fast recovery after transients, slow after sustained compression)
- **SC HPF** Off / 60 / 90 / 150 / 250 Hz: keeps the low end from pumping the compressor
- **Makeup** 0…20 dB, **Drive** (VCA-style saturation, 4x oversampled), **Mix** for parallel compression
- Linked stereo detection, latency reported to the host (61 samples at 4x oversampling)

![EchoDeck](docs/echodeck.png)

### EchoDeck

- **Time** 10 ms…2 s, or **Sync** to the host tempo with **Note** values 1/32…1/1 (triplet and dotted);
  time changes glide like a tape motor (the pitch bends) instead of clicking
- **Feedback** 0…110 %: above 100 % the echo swells into self-oscillation, held by a soft limiter;
  **Ping-Pong** records on the left track and crosses the repeats over
- **Drive** into the tape (tanh with a little bias, anti-aliased with ADAA, no oversampling latency),
  **Wow** (~0.55 Hz plus random drift, up to ~0.5 % pitch) and **Flutter** (6.3 / 9.7 Hz, up to ~0.3 %)
- **Low Cut** / **High Cut** on the playback head: every repeat gets thinner and darker
- **Duck**: the echoes drop by up to 24 dB while the vocal is loud and bloom in the gaps
- **Send** (automate it for echo throws: open it on the last word, the repeats ring on after it closes),
  **Mix** (dry stays at full level up to 50 %), **Output**; tape **VU** shows the record level (0 VU = -18 dBFS)
- Mono, stereo and mono-in/stereo-out; no latency

![WaterVerb](docs/waterverb.png)

### WaterVerb

- **Plate** / **Spring**: the plate is a figure-of-eight tank (dense, smooth, decorrelated left/right);
  the spring is two dispersive spring lines (one per side) whose repeats arrive as chirps, the
  "boing" of a spring tank, with the band of a real spring (about 110 Hz…4.3 kHz). Switching crossfades
  and lets the old tail ring out
- **Decay** 0.3…10 s, measured as RT60 (plate broadband, spring at 1 kHz); **Damping** 1…20 kHz:
  highs die away faster in the tank, like a damped plate
- **Pre-Delay** 0…250 ms: keeps the words clear before the reverb blooms
- **Send EQ**: **Low Cut** 20 Hz…1 kHz and **High Cut** 1…20 kHz in front of the tank (keeps mud and sibilance
  out of the tail)
- **Drive**: the plate's driver amplifier, clean when quiet, rounds off when pushed (anti-aliased);
  the **VU** shows the level into the tank (0 VU = -18 dBFS)
- **Motion** (slow modulation of the plate tank, against metallic ringing), **Width** (mono…full stereo)
- **Duck**: the reverb drops by up to 24 dB while the vocal is loud and blooms in the gaps
- **Mix** (dry stays at full level up to 50 %; 100 % for use on a send), **Output**
- Mono, stereo and mono-in/stereo-out; no latency

## Getting the plugins (Windows)

Every push builds the plugins on GitHub Actions:

1. Open the **Actions** tab, pick the latest green **Build** run.
2. Download the artifact **plugins-windows-vst3** and unzip it.
3. Copy the `.vst3` folders (e.g. `FlowVocalStrip.vst3`, `BusComp.vst3`, `EchoDeck.vst3`, `WaterVerb.vst3`) to `C:\Program Files\Common Files\VST3\`.
4. Rescan plugins in your DAW:
   - **FL Studio**: Options → Manage plugins → Find installed plugins
   - **Ableton Live**: Settings → Plug-Ins → enable "Use VST3 Plug-In System Folders" → Rescan

## Building locally

```bash
git clone --recursive https://github.com/DanielSaam/analog-plugins
cmake -S analog-plugins -B analog-plugins/build
cmake --build analog-plugins/build --config Release
```

Windows needs Visual Studio 2022 or newer with the "Desktop development with C++"
workload, plus CMake. Step-by-step guide (tools, build, install, testing in FL Studio
and Ableton): [docs/BUILDING-windows.md](docs/BUILDING-windows.md). Linux needs the JUCE dependencies listed in
[`.github/workflows/build.yml`](.github/workflows/build.yml).

Run the tests with `ctest --test-dir build -C Release --output-on-failure`
(on Linux without a display: `xvfb-run -a ctest ...`).

## Layout

```
shared/dsp/       plain C++ DSP blocks (no JUCE): TPT/ZDF state variable filter, console EQ,
                  compressor core, FET and opto compressors, de-esser, preamp, saturation,
                  gate, soft clipper, VU ballistics.
                  Unit-tested in tests/.
shared/gui/       JUCE look and feel (console knobs, lit buttons, fader, tape strip),
                  needle, VU and LED meters.
shared/plugin/    JUCE plugin helpers (state restore that keeps every parameter in sync).
plugins/          one folder per plugin.
tests/            DSP unit tests (measured: frequency response, GR curves, THD).
tests/plugin/     processor integration tests and a VST3 host smoke test.
tools/gui-render/ Blender scripts for rendered GUIs: design samples and the FlowVocalStrip
                  assets (flow_assets.py, see the header of the script).
libs/JUCE         JUCE as a git submodule (pinned release tag).
```

## Licence

The FlowVocalStrip GUI embeds the DejaVu Sans Condensed Bold font (Bitstream Vera licence,
see [plugins/FlowVocalStrip/Assets/DejaVu-LICENSE.txt](plugins/FlowVocalStrip/Assets/DejaVu-LICENSE.txt)).

AGPLv3, see [LICENSE.md](LICENSE.md). JUCE is used under its AGPLv3 option. Selling
closed-source builds of these plugins requires a commercial JUCE licence instead.
VST is a trademark of Steinberg Media Technologies GmbH.
