# Visor Native Video for OBS Studio

Visor Native Video is a Windows x64 OBS Studio source for the raw H.264 and H.265 video feed from Visor Native Video Output. It connects over TCP to the goggles, using `192.168.60.2:9100` by default.

The source decodes video on a background thread. It reconnects automatically, clears stale video, and displays black input transparently so lower scene layers remain visible. OBS provides the usual source transforms, position, scale, rotation, and crop.

Optional source properties show received bitrate and frame rate, a frame time graph, and a connection indicator. Each overlay can be enabled, pinned to a corner, positioned, scaled, and shown with or without a background.

## Install

These steps apply to a standard installation of OBS Studio 33.0.3 for Windows x64.

1. Close OBS.
2. Extract the release ZIP.
3. Press **Win + R**, enter `%ProgramData%\obs-studio`, and press **Enter**. Create the `plugins` folder here if needed. Copy the extracted `visor-obs` folder into `plugins`. Check that `%ProgramData%\obs-studio\plugins\visor-obs\visor-obs.dll` exists and has a `data` folder beside it.
4. Start OBS. In the Sources dock, select **Add Source**, then **Visor Native Video**.
5. Connect the goggles over USB and enable **Native Video Output** in Visor.

The default connection is `192.168.60.2:9100`. Open the source properties to change it or enable overlays. Close FFplay or VLC first because the feed allows one viewer at a time.

To uninstall, close OBS and remove `%ProgramData%\obs-studio\plugins\visor-obs`.

## Build

The build uses Visual Studio 2026, the x64 Windows SDK, the official OBS Studio 33.0.3 source and runtime, and the OBS dependency bundle pinned by that release. Build configuration is maintained in `CMakeLists.txt`.

The release ZIP includes the plugin source in `source`. From that directory or the repository root, run these commands in PowerShell with CMake 3.30 or newer and a generator that supports your Visual Studio installation. Adjust the paths to the OBS source tree, x64 import library for `obs.dll`, and extracted OBS dependencies.

```powershell
cmake -S . -B build/plugin -A x64 -DOBS_SOURCE_DIR=C:/sdk/obs-studio-33.0.3 -DOBS_IMPORT_LIBRARY=C:/sdk/obs.lib -DOBS_DEPS_DIR=C:/sdk/obs-deps
cmake --build build/plugin --config Release
```

The ZIP appears in `dist`. The optional Goggles 3 network script is included only when present beside `CMakeLists.txt`. It runs as administrator, replaces IPv4 addresses on the selected RNDIS adapter, sets the network to Private and adds a firewall rule. Check which adapter is connected before running it.

## License

The project is licensed under GPL-3.0-only. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
