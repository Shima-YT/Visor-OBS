# Third-party notices

## OBS Studio

The plugin uses the libobs API from OBS Studio 33.0.3. OBS Studio is licensed under GPL-2.0-or-later. OBS source and runtime binaries are supplied by the OBS installation, not by this plugin package.

https://github.com/obsproject/obs-studio/releases/tag/33.0.3

## FFmpeg

The plugin dynamically uses `avcodec`, `avutil`, and `swscale` libraries supplied with OBS Studio 33.0.3. The validated OBS dependency bundle reports FFmpeg n8.1.2. Its runtime identifies the build as GPL-3.0-or-later with GPL and version 3 components enabled. The FFmpeg binaries are not included in this plugin package.

https://ffmpeg.org/releases/ffmpeg-8.1.2.tar.xz
https://github.com/obsproject/obs-deps/tree/2026-10-23

## SIMDe (macOS build only)

On Apple Silicon the libobs headers include SIMDe, a header-only library licensed under MIT. Parts of it may be compiled into the plugin.

https://github.com/simd-everywhere/simde

## libusb (macOS build only)

The USB network bridge, `visor-usb-bridge`, is statically linked with libusb, which is licensed under LGPL-2.1-or-later. The license text is in `libusb-LICENSE.txt` in the macOS package. The bridge source and build files are included, so it can be rebuilt with another version of libusb.

https://github.com/libusb/libusb

## Platform APIs

On Windows the plugin calls the Winsock and GDI+ APIs. On macOS it calls the system socket, CoreFoundation, CoreGraphics, and CoreText APIs, and the bridge also uses IOKit and Security. It does not bundle operating system components.

## VISOR feed

The existing feed documentation was used to confirm the TCP endpoint and stream format. No VLC source code or binary is included.
