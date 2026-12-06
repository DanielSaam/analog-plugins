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
- FlowVocalStrip GUI images are rendered from the editor layout. After changing the layout, knob
  styles or switch sizes, re-render: `FlowVocalStripTests --dump-layout /tmp/flow-layout.json`, then
  `blender -b -P tools/gui-render/flow_assets.py -- /tmp/flow-layout.json plugins/FlowVocalStrip/Assets`
  (Ubuntu: `apt install blender`; knobs take ~30 min). A test fails if an image the layout needs is missing.
- BusComp uses the same rendered look (graphite/amber): `analog/gui/ConsoleLookAndFeel.h`, panel theme
  in its editor's `describeLayout()`. Re-render: `BusCompTests --dump-layout /tmp/bus-layout.json`, then
  `blender -b -P tools/gui-render/flow_assets.py -- /tmp/bus-layout.json plugins/BusComp/Assets`
  (panel + its amber hero knob; the other knob strips and the font come from plugins/FlowVocalStrip/Assets).
- EchoDeck uses the same look in racing green/brass with the Flow mark in the header (theme "brand": "flow").
  Re-render: `EchoDeckTests --dump-layout /tmp/echo-layout.json`, then
  `blender -b -P tools/gui-render/flow_assets.py -- /tmp/echo-layout.json plugins/EchoDeck/Assets`
  (panel, brass hero knob, switches; other knob strips and the font come from plugins/FlowVocalStrip/Assets).
- WaterVerb (plate/spring reverb, header "WATERVERB") uses the same look in its own colour (theme block in its editor, logo "plate").
  Re-render: `WaterVerbTests --dump-layout /tmp/water-layout.json`, then
  `blender -b -P tools/gui-render/flow_assets.py -- /tmp/water-layout.json plugins/WaterVerb/Assets`
  (panel, hero knob "alu_verb", switches; the rest comes from plugins/FlowVocalStrip/Assets).
- MasterStrip (mastering strip, wide 1500x600 rack panel) uses the same look in black/gold (theme block in its
  editor, logo "ceiling", hero knob "gold_master"). Re-render: `MasterStripTests --dump-layout /tmp/master-layout.json`, then
  `blender -b -P tools/gui-render/flow_assets.py -- /tmp/master-layout.json plugins/MasterStrip/Assets`
  (panel, hero knob, switches; the rest comes from plugins/FlowVocalStrip/Assets).
- ReelDrive (tape machine, header "REELDRIVE") uses the same look in oxblood/copper (theme block in its editor, logo "reel",
  hero knob "copper_reel"). Re-render: `ReelDriveTests --dump-layout /tmp/reel-layout.json`, then
  `blender -b -P tools/gui-render/flow_assets.py -- /tmp/reel-layout.json plugins/ReelDrive/Assets`
  (panel, hero knob, switches; the rest comes from plugins/FlowVocalStrip/Assets).
- TwinTrack (vocal doubler, header "TWINTRACK") uses the same look in petrol/rose gold (theme block in its editor, logo "twin",
  hero knob "rose_twin"). Re-render: `TwinTrackTests --dump-layout /tmp/twin-layout.json`, then
  `blender -b -P tools/gui-render/flow_assets.py -- /tmp/twin-layout.json plugins/TwinTrack/Assets`
  (panel, hero knob, switches; the rest comes from plugins/FlowVocalStrip/Assets).
- SubVolt (analog synth, the suite's instrument, header "SUBVOLT") uses the same look in olive/signal orange (theme block in its
  editor, logo "volt", hero knob "orange_volt"). Re-render: `SubVoltTests --dump-layout /tmp/subvolt-layout.json`, then
  `blender -b -P tools/gui-render/flow_assets.py -- /tmp/subvolt-layout.json plugins/SubVolt/Assets`
  (panel, hero knob, switches; the rest comes from plugins/FlowVocalStrip/Assets). Its presets are level-matched by a test.
- Every plugin carries the Flow maker's mark (FLOW + wave logo, theme `"brand": "flow"`) with its product name; `"logo"` is the product's own mark.
- FlowVocalStrip presets are loudness-matched by a test; re-tune gains when changing DSP or presets.
- All plugins ship together as "Flow Suite": maker name "Flow" and the suite version are set once in the top-level
  CMakeLists.txt (`project(FlowSuite VERSION ...)`, `JUCE_COMPANY_NAME`). The VST3 class ID comes only from
  PLUGIN_MANUFACTURER_CODE (`Anpl`, keep it) and PLUGIN_CODE; the HostCheck tests pin each plugin's ID.
  New plugins: add them to the suite the same way and pin their ID in tests/plugin/CMakeLists.txt.
- Releases: bump the project version, merge, push tag `vX.Y.Z`; CI attaches FlowSuite-X.Y.Z-Windows-VST3.zip.
