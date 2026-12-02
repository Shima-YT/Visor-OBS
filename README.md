# Visor Native Video for OBS Studio

Visor Native Video is a Windows x64 OBS Studio source for the raw H.264 and H.265 video feed from Visor Native Video Output. It connects over TCP to the goggles, using `192.168.60.2:9100` by default.

The source decodes video on a background thread. It reconnects automatically, clears stale video, and displays black input transparently so lower scene layers remain visible. OBS provides the usual source transforms, position, scale, rotation, and crop.

Optional source properties show received bitrate and frame rate, a frame time graph, and a connection indicator. Each overlay can be enabled, pinned to a corner, positioned, scaled, and shown with or without a background.

## Install

Use OBS Studio 33.0.3 for Windows x64. Follow [the installation guide](docs/INSTALL.md).

## Build

The build uses Visual Studio 2026, the x64 Windows SDK, the official OBS Studio 33.0.3 source and runtime, and the OBS dependency bundle pinned by that release. Build configuration is maintained in `CMakeLists.txt`.

## License

The project is licensed under GPL-3.0-only. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
