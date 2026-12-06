# Notes for Claude

- Target: Windows VST3 for FL Studio and Ableton Live. Linux builds here are for tests only;
  Windows binaries come from GitHub Actions (`.github/workflows/build.yml`), which also runs pluginval.
- JUCE is pinned as a submodule in `libs/JUCE` (currently 9.0.6). Check `libs/JUCE/BREAKING_CHANGES.md`
  before relying on older JUCE knowledge.
- `shared/dsp` must stay plain C++ without JUCE, so it can be unit-tested in `tests/`.
  New DSP blocks get measured tests (frequency response, GR, THD, transparency), not just "it runs".
- Parameter IDs in `plugins/*/Source/Parameters.h` are part of users' saved sessions: never rename or remove.
  Plugin codes (PLUGIN_CODE) must stay unique and never change once released.
- No real product or brand names (consoles, hardware units) in plugin names, UI or docs.
- Build and test (Linux):
  `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build && xvfb-run -a ctest --test-dir build --output-on-failure`
- GUI snapshots: `xvfb-run -a ./build/tests/plugin/<Plugin>Tests --snapshot docs/<plugin>.png`
- FlowVocalStrip presets are loudness-matched by a test; re-tune gains when changing DSP or presets.
