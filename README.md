<p align="center"><img src="docs/flow-suite-logo.png" alt="Flow Suite" width="600"></p>

<p align="center">
  <a href="../../releases/latest"><b>Download for Windows (VST3)</b></a> ·
  <a href="#plugins">Plugins</a> ·
  <a href="#building-locally">Build</a> ·
  <a href="#licence">Licence</a>
</p>

# Flow Suite

Analog-style audio plugins (VST3, Windows) for vocals, mix bus, mastering and beats, built with
[JUCE](https://juce.com). Rendered console panels with real metering, measured DSP, tested
with pluginval at the highest strictness. In FL Studio and Ableton Live all plugins appear
under the maker **Flow**.

| | |
| --- | --- |
| [![FlowVocalStrip](docs/flowvocalstrip.png)](#flowvocalstrip) | [![BusComp](docs/buscomp.png)](#buscomp) |
| [![EchoDeck](docs/echodeck.png)](#echodeck) | [![WaterVerb](docs/waterverb.png)](#waterverb) |
| [![MasterStrip](docs/masterstrip.png)](#masterstrip) | [![ReelDrive](docs/reeldrive.png)](#reeldrive) |
| [![TwinTrack](docs/twintrack.png)](#twintrack) | [![SubVolt](docs/subvolt.png)](#subvolt) |

## Plugins

| Plugin | Description | Since |
| --- | --- | --- |
| [FlowVocalStrip](plugins/FlowVocalStrip) | Console-style vocal channel for rap vocals: preamp, gate/expander, 4-band EQ, FET + opto compressors with parallel mix, de-esser, output fader, soft clipper | 1.0 |
| [BusComp](plugins/BusComp) | VCA-style stereo bus compressor with stepped attack/release, auto release, sidechain HPF, oversampled output drive and parallel mix | 1.0 |
| [EchoDeck](plugins/EchoDeck) | Tape echo for vocal throws: tempo sync, tape saturation, wow & flutter, tone, ducking, ping-pong, self-oscillating feedback | 1.0 |
| [WaterVerb](plugins/WaterVerb) | Plate and spring reverb for vocals: pre-delay, decay, damping, send EQ, driver saturation, motion, width, ducking | 1.0 |
| [MasterStrip](plugins/MasterStrip) | Mastering strip for the end of the chain: input and tape, passive-style program EQ (L/R, mid or side), glue compressor, width and mono bass, true-peak limiter with clipper, LUFS / true-peak / correlation metering | 1.0 |
| [ReelDrive](plugins/ReelDrive) | Tape machine for buses, drums, 808s and vocals: input drive, bias, three tape speeds with head bump and gap loss, auto gain, mix, two VU meters | 1.0 |
| [TwinTrack](plugins/TwinTrack) | Vocal doubler for rap hooks, doubles and ad-libs: 2 or 4 artificial double-tracks with micro detune, timing offset and analog drift, stereo width, low/high cut on the doubles, mono check, presets | 1.0 |
| [SubVolt](plugins/SubVolt) | Analog-style synth (instrument) for rap beats: 2 oscillators + sub + noise, ladder filter with drive, two envelopes, 808 punch, mono with legato glide or 8-voice poly, tempo-synced LFO, drift, tape, chorus, tape echo, presets | 1.0 |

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

![MasterStrip](docs/masterstrip.png)

### MasterStrip

Signal flow: **Input → Tape → Program EQ → Glue compressor → Stereo → Limiter**, each module with an
illuminated **IN** switch (click-free). Tape and clipper run at 4x oversampling; total latency
206 samples at 48 kHz (oversampling plus the limiter's 1.5 ms lookahead), reported to the host.

- **Input** ±12 dB and **Tape**: a gentle tape stage. Pre-emphasis, asymmetric saturation, de-emphasis
  (highs saturate before lows, like on tape), a small head bump around 80 Hz and a slight top-end loss
  that grow with the drive. Drive 0 is bit-transparent
- **Program EQ** in the manner of the classic tube program equalisers, controls 0…10:
  low **Freq** 20 / 30 / 60 / 100 Hz with separate **Boost** and **Atten** (together they give the
  famous curve: boost 10 + atten 10 at 60 Hz is about +3 dB at 30 Hz and −4.7 dB at 120 Hz),
  high **Boost** (broad bell, 3…16 kHz) and high **Atten** shelf (**Atten Sel** 5 / 10 / 20 kHz).
  **L/R**, **MID** or **SIDE**: work on both channels, only the mid or only the side signal
- **Glue compressor**: the BusComp core. **Threshold** −30…0 dB, **Ratio** 1.5 / 2 / 4, **Attack** 0.3…30 ms,
  **Release** 0.1…1.2 s / **Auto**, **SC HPF** Off / 60 / 90 / 150 Hz, **Makeup**, **Mix** (parallel),
  gain reduction needle
- **Stereo**: **Width** 0…200 % (side level) and **Mono Bass** Off / 60…200 Hz: the side signal below the
  frequency is removed with a 24 dB/oct Linkwitz-Riley high-pass; the mid signal is never filtered
- **True peak limiter**: **Gain** 0…+18 dB into it, **Ceiling** −6…0 dBTP, **Release** 10 ms…1 s, GR LEDs.
  The detector reconstructs the signal between the samples (16x, a longer filter than the 4x of
  BS.1770), so the output stays below the ceiling in dBTP, including the peaks between the samples
  that a DAC or an MP3/AAC encoder will produce (measured against a 32x reference in the tests).
  **CLIP** shaves the transients with an oversampled soft clipper first, so the limiter has less to do
- **Loudness metering** (EBU R 128 / ITU-R BS.1770-4): **momentary**, **short-term** and **integrated** LUFS
  (gated), **true-peak maximum** (red above 0 dBTP), **correlation** (−1…+1), and two **VU meters**
  (left/right; click a face to set 0 VU to −18, −14 or −10 dBFS). **RESET** starts a new integrated
  measurement. Verified with the EBU Tech 3341 test cases
- Typical targets: about −14 LUFS integrated and −1 dBTP for streaming; louder masters get turned down there
- Mono and stereo

![ReelDrive](docs/reeldrive.png)

### ReelDrive

Signal flow: **Input → record pre-emphasis → tape → playback de-emphasis → head bump / gap loss → Auto gain → Mix → Output**.
The tape runs at 4x oversampling (61 samples latency, reported to the host).

- **Input** −12…+24 dB: how hard the signal hits the tape. Calibrated like a machine: 0 VU = −18 dBFS,
  where a 1 kHz tone has about 0.4 % THD; +12 dB above it about 3 %, +18 dB about 10 %. Mostly 3rd
  harmonic with a little 2nd; peaks are rounded off, not clipped
- Highs saturate before lows (record pre-emphasis, exactly undone on playback): cymbals, hi-hats and
  sibilance soften first while kick and 808 stay round
- **Bias**: *Under* is hotter and grittier (more distortion, more 2nd harmonic, a touch brighter),
  *Over* is cleaner and darker (a high shelf down to −4 dB above 8 kHz); *Cal* in the middle
- **Speed** 7.5 / 15 / 30 ips: sets the head bump (45 / 65 / 110 Hz), how early the highs saturate and the gap
  loss (7.5 ips about −7 dB at 14 kHz, 30 ips open). Switching glides, it does not click
- **Head Bump** 0…100 %: the low-end lift of the playback head, up to +4 dB at the speed's frequency, with
  the small dip above it. 15 ips is the classic 808/kick setting, 30 ips tightens the low mids of a bus
- **Auto** (on by default): turns the output down by what the input and the tape add, so a signal at
  0 VU keeps its level at any input setting and you compare colour, not loudness
- **Mix** (parallel tape, phase-aligned with the dry signal), **Output** ±12 dB
- Two **VU meters** show the record level per channel; the lamp lights where the tape is driven hard
  (−6 dBFS after the input, about +12 VU)
- Starting points: drum bus input +6, 15 ips, bump 50 %; 808s input +9…+12, 15 ips, bump 70 %;
  mix bus input 0…+3, 30 ips, bias slightly over; rap vocal input +3, 30 ips, mix 50 %
- Mono and stereo

![TwinTrack](docs/twintrack.png)

### TwinTrack

Signal flow: **Lead (mono sum) → 2 or 4 doubles (detune, time, drift) → pan / width → low cut / high cut → Mix with the dry lead → Output → Mono check**.
No latency: the lead passes untouched, only the doubles are delayed.

- **Voices 2 / 4**: two doubles left and right, or four (two more, half-left and half-right, a little later and less detuned)
- **Detune** 0…50 cents: each double sits that far off the lead, the left one lower, the right one higher. Measured to
  within 1 cent. 5…10 ct is a tight double, 12…18 a wide hook, 25+ turns into a chorus
- **Time** 12…60 ms: how late the doubles come. The second double runs a little earlier (85 %), the outer pair of four
  later (130 / 160 %). The heads of the pitch shifter sweep around this time, so the doubles never sit at one fixed delay
- **Drift** 0…100 %: each double moves on its own, slowly, like a second take: timing ±4 ms, pitch about ±5 cents, level
  ±0.75 dB. 0 % is a static, machine-like double
- **Low Cut** 20…500 Hz and **High Cut** 2…20 kHz (12 dB/oct) on the doubles only: keeps the low end and the sibilance on the lead
- **Width**: 0 % puts every double in the middle (thicker, still mono), 100 % spreads them fully. The doubles carry the
  lead's level at any width and voice count, and lose only 2…3 dB in a mono sum (they do not cancel)
- **Mix**: up to 50 % the lead stays at full level while the doubles come up; above it the lead fades out. 100 % is the
  doubles alone, to print them on their own track
- **MONO** folds the output to mono, to check the hook on a phone speaker or a club system
- Meters: the **doubles level** (VU, 0 VU = −18 dBFS) and the **output phase** (correlation: +1 mono, 0 wide, red below 0)
- Presets: Tight Double, Wide Hook, Ad-Lib Spread, Stack Chorus, Subtle Width, Doubles Only
- Mono, stereo, and mono in / stereo out (a mono vocal track comes out wide)

![SubVolt](docs/subvolt.png)

### SubVolt

An instrument (VST3 synth: load it as a generator in FL Studio, on a MIDI track in Ableton).
Signal flow: **OSC 1 + OSC 2 + SUB + NOISE → ladder filter → amp → tape** (all at 2x oversampling, 3 samples latency, reported
to the host) **→ chorus → tape echo → output**.

- **OSC 1 / OSC 2**: saw, square, triangle, sine (saw and square band-limited with PolyBLEP: aliasing in the audio band
  measured below −50 dB), octave ±2; OSC 2 also semitone ±12 and detune ±50 cents, both with a level
- **SUB** one octave below OSC 1 (sine or square) and **NOISE**
- **VOICE**: **POLY** (8 voices; the same note reuses its voice, then free voices, then the quietest released one, then the
  oldest) or **MONO** (last-note priority; notes held underneath come back). **Glide** 0…2 s: in mono only between
  overlapping notes (legato, no new attack), the way 808 slides are played; in poly from the last note. **Bend** range 1…24
  semitones (12 for 808 slides by pitch bend), **Vel > Filter** (soft notes up to 3 octaves darker), **Vel > Amp**
- **FILTER**: 4-pole transistor-ladder lowpass (24 dB/oct, −12 dB at the cutoff, measured), resonance up to clean
  self-oscillation, half of the bass that resonance takes is given back so 808s stay heavy. **Drive** 0…+24 dB into the
  ladder's saturation, **Key Track** 0…100 %
- **FILTER ENVELOPE** with **Amount** ±6 octaves and **> Pitch** 0…24 semitones: the 808 punch, a pitch drop into the note
- **AMP ENVELOPE**: ADSR. Both envelopes are RC-shaped like analog ones (attack reaches full level at the set time, decay and
  release fall to 1 % in theirs) and restart from where they are, so retriggering never clicks
- **LFO**: sine, triangle, saw, square, sample & hold, 0.05…20 Hz or **SYNC** to the host tempo (1/32 … 4 bars, triplets and
  dotted; locked to the song position while the host plays), to **pitch** (vibrato) and **filter**. The mod wheel adds vibrato
- **CHARACTER**: **Drift** (each voice's oscillators and filter wander slowly, a few cents, and every voice has its own small
  tuning offset; 0 % is exactly in tune), **Tape** (ReelDrive's tape curve, 2x oversampled), **Chorus** (two swept delays,
  wide, keeps its level in mono)
- **TAPE ECHO**: EchoDeck's tape delay, ping-pong, tempo synced (1/16 … 1/2, triplets and dotted), with feedback, wow and flutter
- **OUTPUT** with a VU meter (0 VU = −18 dBFS, peak lamp at −1 dBFS)
- MIDI: velocity, pitch bend, mod wheel, sustain pedal, all notes off
- Presets: *808 Glide*, *808 Distorted*, *Dark Pad*, *Pluck*, *Bell Lead*, *Mono Lead*, *Sub Bass*, *Reese Bass*, *Brass Stab*,
  *Dusty Keys*, *Night Strings*; level-matched by a test, so switching compares sound, not level
- GUI: the Flow console look in olive with signal orange, resizable 60…200 %

## Download and install (Windows)

1. Open the [latest release](../../releases/latest) and download `FlowSuite-<version>-Windows-VST3.zip`.
2. Unzip it and copy the `.vst3` folders from `FlowSuite\VST3` to `C:\Program Files\Common Files\VST3\`.
3. Rescan plugins in your DAW:
   - **FL Studio**: Options → Manage plugins → Find installed plugins
   - **Ableton Live**: Settings → Plug-Ins → enable "Use VST3 Plug-In System Folders" → Rescan
4. The plugins are listed under **Flow**.

Updating: replace the `.vst3` folders and rescan. Sessions keep working: each plugin keeps
its ID and parameters from release to release.

Development builds: every push builds the plugins on GitHub Actions. Open the **Actions** tab,
pick the latest green **Build** run and download the artifact **plugins-windows-vst3**.

## Releases

The suite has one version number, `project(FlowSuite VERSION x.y.z)` in
[CMakeLists.txt](CMakeLists.txt). To release, bump it, merge, then push a matching tag:

```bash
git tag v1.0.0 && git push origin v1.0.0
```

CI builds and validates everything and publishes a GitHub release with
`FlowSuite-x.y.z-Windows-VST3.zip` (all plugins, install notes, licence).

## Building locally

```bash
git clone --recursive https://github.com/DanielSaam/flow-suite
cmake -S flow-suite -B flow-suite/build
cmake --build flow-suite/build --config Release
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
                  gate, soft clipper, VU ballistics, tape machine (saturation with emphasis,
                  head bump, gap loss), synth voice and engine (PolyBLEP oscillators, ladder
                  filter, analog envelopes, LFO, chorus).
                  Unit-tested in tests/.
shared/gui/       JUCE look and feel (console knobs, lit buttons, fader, tape strip),
                  needle, VU and LED meters.
shared/plugin/    JUCE plugin helpers (state restore that keeps every parameter in sync).
plugins/          one folder per plugin.
tests/            DSP unit tests (measured: frequency response, GR curves, THD).
tests/plugin/     processor integration tests and a VST3 host smoke test.
tools/gui-render/ Blender scripts for rendered GUIs: design samples and the plugin
                  assets (flow_assets.py, see the header of the script), README logo.
libs/JUCE         JUCE as a git submodule (pinned release tag).
```

## Licence

Flow Suite is free software under the **GNU Affero General Public License v3** (AGPLv3), see
[LICENSE.md](LICENSE.md). JUCE is used under its AGPLv3 option, so anyone who passes the
plugins on (for free or paid) must pass on the complete source code under the same licence,
for example by linking to this repository. Selling closed-source builds would need a
commercial JUCE licence instead.

The GUI embeds the DejaVu Sans Condensed Bold font (Bitstream Vera licence,
see [plugins/FlowVocalStrip/Assets/DejaVu-LICENSE.txt](plugins/FlowVocalStrip/Assets/DejaVu-LICENSE.txt)).
VST is a trademark of Steinberg Media Technologies GmbH.
