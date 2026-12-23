# Visor Native Video for OBS Studio

**[Download the latest Windows x64 ZIP](https://github.com/Shima-YT/Visor-OBS/releases/latest/download/Visor-Native-Video-OBS-33.0.3-win-x64.zip)** · [Release notes](https://github.com/Shima-YT/Visor-OBS/releases/latest)

Visor Native Video is an OBS Studio source for the raw H.264 and H.265 video feed from Visor Native Video Output. It runs on Windows x64 and, built from source, on Macs with Apple Silicon. It connects over TCP to the goggles, using `192.168.60.2:9100` by default.

The source decodes video on a background thread. It reconnects automatically, clears stale video, and displays black input transparently so lower scene layers remain visible. OBS provides the usual source transforms, position, scale, rotation, and crop.

Optional source properties show received bitrate and frame rate, a frame time graph, and a connection indicator. Each overlay can be enabled, pinned to a corner, positioned, scaled, and shown with or without a background.

## Install on Windows

These steps apply to a standard installation of OBS Studio 33.0.3 for Windows x64.

1. Close OBS.
2. Extract the release ZIP.
3. Press **Win + R**, enter `%ProgramData%\obs-studio`, and press **Enter**. Create the `plugins` folder here if needed. Copy the extracted `visor-obs` folder into `plugins`. Check that `%ProgramData%\obs-studio\plugins\visor-obs\visor-obs.dll` exists and has a `data` folder beside it.
4. Start OBS. In the Sources dock, select **Add Source**, then **Visor Native Video**.
5. Connect the goggles over USB and enable **Native Video Output** in Visor.

The default connection is `192.168.60.2:9100`. Open the source properties to change it or enable overlays. Close FFplay or VLC first because the feed allows one viewer at a time.

To uninstall, close OBS and remove `%ProgramData%\obs-studio\plugins\visor-obs`.

## Install on macOS

macOS support is new and has no prebuilt package yet. See [INSTALL-macOS.md](INSTALL-macOS.md) to build and install it. macOS has no built-in driver for the goggles' USB network, so a separate USB network (RNDIS) bridge is also required.

## Goggles 3 USB network setup on Windows (optional)

If OBS already receives video, skip this step. If your Goggles 3 are connected over USB but OBS cannot reach them, use the setup script included in the ZIP.

> **Before running the script**, disconnect other USB network devices, including phones using USB tethering. The script automatically selects a Remote NDIS (RNDIS) adapter and can remove its existing IPv4 addresses without asking. It does not verify that the adapter belongs to DJI.

1. Power on the Goggles 3 and connect them to the PC with a USB data cable. Confirm that a Remote NDIS adapter appears in Windows Device Manager under **Network adapters** when you connect the goggles.
2. Open the extracted ZIP folder. Double-click `goggles 3 network setup.cmd` beside the `visor-obs` folder and approve the Windows administrator prompt.
3. Check the printed network configuration. The script assigns `192.168.60.1/24` to the PC adapter, attempts to set its network profile to **Private**, and adds an outbound firewall rule for TCP port `9100` on `192.168.60.2` if missing.
4. Enable **Native Video Output** in Visor and check the OBS source at `192.168.60.2:9100`. Video can work even if the ping test times out.

If the script reports no adapter, check the USB cable and RNDIS driver. If it cannot choose between multiple adapters, disconnect other RNDIS devices and try again.

## Build on Windows

For macOS, see [INSTALL-macOS.md](INSTALL-macOS.md#build). The Windows build uses Visual Studio 2026, the x64 Windows SDK, the official OBS Studio 33.0.3 source and runtime, and the OBS dependency bundle pinned by that release. Build configuration is maintained in `CMakeLists.txt`.

The release ZIP includes the plugin source in `source`. From that directory or the repository root, run these commands in PowerShell with CMake 3.30 or newer and a generator that supports your Visual Studio installation. Adjust the paths to the OBS source tree, x64 import library for `obs.dll`, and extracted OBS dependencies.

```powershell
cmake -S . -B build/plugin -A x64 -DOBS_SOURCE_DIR=C:/sdk/obs-studio-33.0.3 -DOBS_IMPORT_LIBRARY=C:/sdk/obs.lib -DOBS_DEPS_DIR=C:/sdk/obs-deps
cmake --build build/plugin --config Release
```

The ZIP appears in `dist`. The optional Goggles 3 network script is included only when present beside `CMakeLists.txt`.

## License

The project is licensed under GPL-3.0-only. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
