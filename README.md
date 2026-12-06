# Analog Plugins

Analog-style audio plugins (VST3) built with [JUCE](https://juce.com): console
channel strips, compressors, EQs. One repository, shared DSP and GUI building
blocks, one CI pipeline.

![BusComp](docs/buscomp.png)

## Plugins

| Plugin | Description | Status |
| --- | --- | --- |
| [BusComp](plugins/BusComp) | VCA-style stereo bus compressor with stepped attack/release, auto release, sidechain HPF, oversampled output drive and parallel mix | first version |

### BusComp

- **Threshold** -40…0 dB, **Ratio** 1.5 / 2 / 4 / 10 : 1 (soft knee 2 dB)
- **Attack** 0.1 / 0.3 / 1 / 3 / 10 / 30 ms, **Release** 0.1 / 0.3 / 0.6 / 1.2 s / **Auto**
  (program dependent: fast recovery after transients, slow after sustained compression)
- **SC HPF** Off / 60 / 90 / 150 / 250 Hz: keeps the low end from pumping the compressor
- **Makeup** 0…20 dB, **Drive** (VCA-style saturation, 4x oversampled), **Mix** for parallel compression
- Linked stereo detection, latency reported to the host (61 samples at 4x oversampling)

## Getting the plugins (Windows)

Every push builds the plugins on GitHub Actions:

1. Open the **Actions** tab, pick the latest green **Build** run.
2. Download the artifact **plugins-windows-vst3** and unzip it.
3. Copy `BusComp.vst3` to `C:\Program Files\Common Files\VST3\`.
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
shared/dsp/   plain C++ DSP blocks (no JUCE): TPT/ZDF state variable filter,
              compressor core, saturation. Unit-tested in tests/.
shared/gui/   JUCE look and feel (console knobs) and the needle GR meter.
plugins/      one folder per plugin.
tests/        DSP unit tests (measured: frequency response, GR curves, THD).
tests/plugin/ processor integration tests and a VST3 host smoke test.
libs/JUCE     JUCE as a git submodule (pinned release tag).
```

## Licence

AGPLv3, see [LICENSE.md](LICENSE.md). JUCE is used under its AGPLv3 option. Selling
closed-source builds of these plugins requires a commercial JUCE licence instead.
VST is a trademark of Steinberg Media Technologies GmbH.
