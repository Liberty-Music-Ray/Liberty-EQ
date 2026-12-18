# Building, forking and the open-source parts

## Build on Windows

You need:

- Windows 10 or 11, 64-bit.
- Visual Studio 2022 or newer with the "Desktop development with C++" workload.
- CMake 3.25 or newer.
- Git.

Get the source (new to git? see [GIT_FOR_BEGINNERS.md](GIT_FOR_BEGINNERS.md)), then from the `repo` folder in PowerShell, one command per line:

```
git clone https://github.com/Liberty-Music-Ray/Liberty-EQ.git
cd "Liberty-EQ\Liberty EQ\repo"
cmake -B build
cmake --build build --config Release --target LibertyEQ
```

The first run downloads the Steinberg VST3 SDK (pinned to v3.8.1 build 84). When the build finishes, the SDK's validator runs automatically and the build fails if any validator test fails. The result is `build\VST3\Release\LibertyEQ.vst3`.

To build offline, download the SDK yourself and add `-DFETCHCONTENT_SOURCE_DIR_VST3SDK=C:/path/to/vst3sdk` to the first cmake command.

`scripts\build_vst.ps1` does the build and copies the result into the `VST` folder next to `repo`:

```
powershell -ExecutionPolicy Bypass -File .\scripts\build_vst.ps1
```

## Run the sound tests (optional, Linux or macOS)

```
sh plugins/EQ/tests/run_tests.sh
```

This checks every band shape against its formula, the stereo modes, dynamics, linear phase, clicks, stress with random settings, CPU, and the presets. It needs only g++.

## How the code is laid out

| Folder | What is in it |
|--------|---------------|
| `plugins/EQ/source/dsp` | The sound engine. Standard C++ only, no plugin or Windows code. |
| `plugins/EQ/source/eq_params.h` | Every parameter: ids, ranges, names, which are automatable. |
| `plugins/EQ/source/processor.*`, `controller.*`, `entry.cpp` | The VST3 wrapper. |
| `plugins/EQ/source/ui` | The window. `ui_core` is the logic and drawing, written against a tiny `Canvas` interface. `canvas_d2d` and `ui_win` are the Windows parts (Direct2D and DirectWrite). |
| `plugins/EQ/source/presets.*` | Factory presets and user preset files. |
| `plugins/EQ/tests` | Offline tests, and a preview tool that draws the window to PNG with Cairo. |

Things worth knowing before you change code:

- Some hosts break above 128 automatable parameters on one plugin. `eq_params.h` has a `static_assert` that stops the build above 128. Controls that are not automatable (switches, selectors) do not count.
- Parameter ids must never change once released, or saved projects break. New parameters get new ids.
- The class IDs in `ids.h` identify the plugin to DAWs. If you publish a fork, generate your own.

## Other platforms (macOS, Linux)

Not supported yet. What is portable and what is not:

- The sound engine, parameters, presets and all the window logic (`ui_core`) are plain C++ and portable.
- Missing for macOS: a drawing backend (a new class implementing `Canvas` with CoreGraphics and CoreText), a native view that hosts it (VST3 `IPlugView` with an `NSView`), and a macOS build setup. Plugins for macOS should be built as universal (Apple Silicon and Intel), code-signed and notarized, which needs an Apple Developer account.
- Linux needs the same kind of backend and view (for example Cairo and X11).
- It has to be built and tested on that system. A Windows PC cannot produce a macOS plugin.

Contributions that add a backend are welcome.

## Forking

You may copy, change and redistribute this code under the Apache License 2.0, including for commercial use. What you need to do:

1. **Credit the original.** Keep the `NOTICE` file with your fork (the license requires you to carry it forward) and link to the original repository, https://github.com/Liberty-Music-Ray/Liberty-EQ, in your README. The NOTICE also credits the AI-assisted way this was written.
2. **Rename it.** The Apache license does not give you the right to use the "Liberty EQ" or "Liberty Music Ray" names or the logo as your own brand. Change the plugin name in `ids.h`, the target name in `plugins/EQ/CMakeLists.txt`, the window text, and the vendor name in `entry.cpp`.
3. **New class IDs.** Replace both UIDs in `ids.h`. Two plugins with the same ID will conflict in DAWs.
4. **Keep the license files.** Keep `LICENSE` and `THIRD_PARTY_NOTICES.md` with your source and your download.
5. **Mark your changes.** Apache 2.0 asks that changed files say they were changed.
6. **Steinberg's VST rules.** The VST3 SDK is MIT licensed, but the name "VST" and the VST logo have separate usage guidelines (copies are in `docs/licenses`). In short: do not put "VST" into your product or company name, show the VST logo where you claim compatibility, and add "VST is a registered trademark of Steinberg Media Technologies GmbH." to your documentation.
7. **Fonts and artwork.** The window uses the Segoe UI font that comes with Windows. The small logo in the corner button is the Liberty Music Ray logo: replace it in a fork (`ui/logo_image.h` and the link in `ui_core.cpp`). If you add fonts or images, check their licenses.

This is a plain-language summary, not legal advice.

## Third-party software

- Steinberg VST3 SDK 3.8.1, MIT license. Not copied into this repository; the build downloads it.
- Direct2D, DirectWrite and the Windows API, part of Windows. Nothing to ship.
- No other plugin or UI frameworks.

Full notices are in `THIRD_PARTY_NOTICES.md`.

## Contributing

Issues and pull requests are welcome. Please keep the sound tests passing (`run_tests.sh`) and describe how you tested changes in a DAW.
