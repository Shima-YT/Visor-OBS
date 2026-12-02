# Third-party notices

## OBS Studio

The plugin uses the libobs API from OBS Studio 33.0.3. OBS Studio is licensed under GPL-2.0-or-later. OBS source and runtime binaries are supplied by the OBS installation, not by this plugin package.

https://github.com/obsproject/obs-studio/releases/tag/33.0.3

## FFmpeg

The plugin dynamically uses `avcodec`, `avutil`, and `swscale` libraries supplied with OBS Studio 33.0.3. The validated OBS dependency bundle reports FFmpeg n8.1.2. Its runtime identifies the build as GPL-3.0-or-later with GPL and version 3 components enabled. The FFmpeg binaries are not included in this plugin package.

https://ffmpeg.org/releases/ffmpeg-8.1.2.tar.xz
https://github.com/obsproject/obs-deps/tree/2026-10-23

## Platform APIs

The plugin calls the Windows Winsock and GDI+ APIs. It does not bundle Windows system components.

## VISOR feed

The existing feed documentation was used to confirm the TCP endpoint and stream format. No VLC source code or binary is included.
