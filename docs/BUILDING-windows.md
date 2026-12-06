# Building on Windows

Build the VST3 plugins on your own PC instead of waiting for GitHub Actions.
The first build takes a few minutes (JUCE is compiled once); after a code change
only the changed files are rebuilt.

## 1. Install the tools (once)

Open **PowerShell** and run:

```powershell
winget install -e --id Git.Git
winget install -e --id Kitware.CMake
winget install -e --id Microsoft.VisualStudio.BuildTools --override "--passive --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

- The last line installs the Visual Studio Build Tools (compiler and Windows SDK,
  no IDE). If you already have Visual Studio 2022 or newer with the
  **Desktop development with C++** workload, skip it.
- You can also use the graphical installer from
  <https://visualstudio.microsoft.com/downloads/> ("Build Tools for Visual Studio",
  then tick **Desktop development with C++**).
- CMake must be **3.22 or newer**; with Visual Studio 2026 it must be **4.2 or newer**
  (older CMake does not know that version). `cmake --version` shows yours.

Close and reopen PowerShell afterwards so `git` and `cmake` are on the `PATH`.

> **MSYS2 / MinGW installed?** JUCE does not build with MinGW. If `where.exe cmake`
> lists `C:\msys64\...` first, PowerShell picks up the MSYS2 CMake, which uses GCC.
> Call the official CMake by its full path instead (the `&` is required):
> `& "$env:LOCALAPPDATA\Microsoft\WinGet\Links\cmake.exe" -S . -B build`
> (installed via winget) or `& "C:\Program Files\CMake\bin\cmake.exe" ...`
> (installed via the .msi from cmake.org). Same for `--build`.
> The configure output must mention *Visual Studio* / *MSVC*.

## 2. Get the code

```powershell
git clone --recursive https://github.com/DanielSaam/analog-plugins
cd analog-plugins
```

`--recursive` also fetches JUCE (`libs/JUCE`). In an existing clone without it,
run `git submodule update --init`.

## 3. Build

```powershell
cmake -S . -B build
cmake --build build --config Release --parallel --target BusComp_VST3
```

- `--target BusComp_VST3` builds only the plugin. Leave it out to build everything
  (standalone app and tests), like CI does.
- Next time, after `git pull` or your own changes, only run the second command.
- For quicker iteration while changing code, use `--config RelWithDebInfo`
  instead of `Release`: it skips link-time optimisation, so linking is much faster.
  Use `Release` for the build you actually keep.

The plugin ends up in:

```
build\plugins\BusComp\BusComp_artefacts\Release\VST3\BusComp.vst3
```

(`RelWithDebInfo` instead of `Release` if you built that config.)

### Tests (optional)

```powershell
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

## 4. Install the plugin

`BusComp.vst3` is a **folder** (a VST3 bundle): copy the whole folder, not the
file inside it. Writing to `Program Files` needs admin rights, so open
**PowerShell as administrator** (right-click → *Run as administrator*) in the
repository folder and run:

```powershell
Copy-Item -Recurse -Force build\plugins\BusComp\BusComp_artefacts\Release\VST3\BusComp.vst3 "C:\Program Files\Common Files\VST3\"
```

**Close FL Studio and Ableton first.** While a DAW has the plugin loaded, Windows
locks the file and the copy fails (or the DAW keeps using the old version).

## 5. Test in the DAW

### FL Studio

1. *Options → Manage plugins*, click **Find installed plugins** (the first time,
   check that `C:\Program Files\Common Files\VST3` is in the search paths).
2. BusComp is listed under *Effects*. Tick the star next to it so it shows up in
   the effect menus.
3. In the Mixer, click an empty slot of a track → BusComp.

### Ableton Live

1. *Options → Settings → Plug-Ins* (Live 11: *Preferences*): turn on
   **Use VST3 Plug-In System Folders**, then click **Rescan**.
2. In the browser: *Plug-Ins → VST3 → Analog Plugins → BusComp*, drag it onto a track.

### What to check

- Plugin loads and the GUI opens without errors.
- Parameters react and are restored after saving and reopening the project.
- No clicks or dropouts at your usual buffer size; latency is compensated
  (BusComp reports 61 samples to the host).

If a DAW still shows the old version after copying, restart the DAW. If the
plugin does not appear at all, check that `C:\Program Files\Common Files\VST3\BusComp.vst3\Contents\x86_64-win\BusComp.vst3`
exists.

## Troubleshooting

| Problem | Fix |
| --- | --- |
| `No CMAKE_CXX_COMPILER could be found` / `could not find any instance of Visual Studio` | Build Tools missing the C++ workload. Rerun the installer and tick **Desktop development with C++**. |
| `Could not create named generator Visual Studio 18 2026` or similar | CMake is too old: `winget upgrade Kitware.CMake`, then delete `build` and configure again. |
| `MinGW is not supported`, or `C:\msys64\...` in the compiler path | The MSYS2 CMake/GCC was used. Delete `build` and configure with the official CMake by its full path (see step 1). |
| `libs/JUCE` is empty / `does not contain a CMakeLists.txt` | `git submodule update --init` |
| Copy fails with "access denied" or "in use" | Run PowerShell as administrator and close all DAWs. |
| Strange errors after switching Visual Studio or CMake versions | Delete the `build` folder and run both commands again. |

Builds from your PC are not checked by pluginval; the CI build still does that on every push.
