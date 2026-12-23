# Visor Native Video on macOS

For OBS Studio 33.0.3 on a Mac with Apple Silicon. OBS 33 requires macOS 13 or newer.

macOS support is new. Live video from the Goggles 3 has been seen in OBS on one Mac. Latency, long sessions, and H.265 at 120 fps have not been tested yet.

## USB network

The goggles send video from `192.168.60.2:9100` over a USB network connection (RNDIS). macOS has no built-in RNDIS driver, so you need a separate USB-RNDIS bridge that gives the Mac the address `192.168.60.1`. This plugin does not include one.

With the goggles connected and the bridge running, check the connection:

```sh
ping -c 2 192.168.60.2
```

## Build

You need the Xcode command line tools, CMake 3.30 or newer, and the [OBS Studio 33.0.3 source](https://github.com/obsproject/obs-studio/releases/tag/33.0.3). OBS itself does not have to be compiled.

```sh
brew install cmake ffmpeg simde
cmake -S . -B build -DOBS_SOURCE_DIR=/path/to/obs-studio-33.0.3
cmake --build build
```

The result is `build/visor-obs.plugin`, with an ad-hoc signature. The FFmpeg headers must have the same major version as the FFmpeg inside OBS. For OBS 33.0.3 that is FFmpeg 8.

To create a ZIP in `dist`, run `cmake --build build --target release_zip`.

## Install

1. Quit OBS.
2. Copy `visor-obs.plugin` to `~/Library/Application Support/obs-studio/plugins/`. Create the `plugins` folder if needed.
3. Start OBS. In the Sources dock, select **+**, then **Visor Native Video**.
4. Enable **Native Video Output** in Visor. Close VLC or FFplay first because the feed allows one viewer at a time.

If you downloaded the plugin and macOS blocks it, remove the quarantine flag and restart OBS:

```sh
xattr -dr com.apple.quarantine ~/Library/Application\ Support/obs-studio/plugins/visor-obs.plugin
```

To uninstall, quit OBS and delete `visor-obs.plugin` from the same folder.

## Troubleshooting

- **No video.** Run the `ping` command above. If there is no reply, check the USB cable and the bridge. If there is a reply, check that **Native Video Output** is on and that no other viewer is open.
- **The source is not in the list.** Check the plugin path and that OBS is the Apple Silicon version. The OBS log, under **Help → Log Files**, lists plugins that failed to load.
