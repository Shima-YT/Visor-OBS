# Visor Native Video on macOS

For OBS Studio 33.0.3 on a Mac with Apple Silicon. OBS 33 requires macOS 13 or newer.

There are two parts: the OBS plugin, and a small program that connects the Mac to the goggles over USB. macOS cannot use the goggles' USB network by itself, so **you need both**.

## 1. Download

Download `Visor-Native-Video-OBS-33.0.3-macos-arm64.zip` from [Releases](https://github.com/Visor-Mods/Visor-OBS/releases) and extract it in your Downloads folder. You do not need the OBS source code or any developer tools.

If there is no macOS ZIP in the latest release, [build it](#build-from-source) first.

## 2. Install the plugin

Quit OBS. Open Terminal and run these commands. If you extracted the ZIP somewhere else, change the first line.

```sh
cd ~/Downloads/Visor-Native-Video-OBS-33.0.3-macos-arm64
xattr -dr com.apple.quarantine .
mkdir -p ~/Library/Application\ Support/obs-studio/plugins
rm -rf ~/Library/Application\ Support/obs-studio/plugins/visor-obs.plugin
cp -R visor-obs.plugin ~/Library/Application\ Support/obs-studio/plugins/
```

The `xattr` command is needed because the files are not notarized by Apple. Without it, macOS blocks them.

## 3. Connect the goggles

1. Turn on the Goggles 3 and connect them to the Mac with a USB data cable.
2. Quit Visor PC Sim if it is open. Only one program can use the USB network.
3. Double-click `Goggles 3 USB bridge.command` and enter your Mac password. Nothing appears while you type it.
4. Wait for `Connected. The goggles are at 192.168.60.2`. Keep this window open while you use the video.

The bridge installs nothing. It reconnects by itself if the cable is unplugged. To stop it, press **Ctrl+C**.

## 4. Show the video in OBS

1. Enable **Native Video Output** in Visor.
2. Close VLC, FFplay, or any other viewer. The feed allows one viewer at a time.
3. Open OBS. In the Sources dock, select **+**, then **Visor Native Video**.

When video arrives, the bridge window shows `Receiving … Mbps`.

## Troubleshooting

- **The bridge says "Waiting for the goggles".** The Mac does not see the goggles. Check that they are on, and try another cable. Some cables only charge.
- **The bridge says the USB network is in use.** Quit Visor PC Sim and any other bridge.
- **The bridge is connected, but OBS shows no video.** Check that **Native Video Output** is on and no other viewer is open. In **System Settings → Privacy & Security → Local Network**, allow OBS if it is listed.
- **Visor Native Video is not in the list of sources.** Check that `visor-obs.plugin` is in the folder from step 2, and that OBS is version 33.0.3 for Apple Silicon. In OBS, **Help → Log Files** shows plugins that failed to load.

## Uninstall

Quit OBS and delete `visor-obs.plugin` from `~/Library/Application Support/obs-studio/plugins/`.

## Build from source

You need the Xcode command line tools, [Homebrew](https://brew.sh), and the [OBS Studio 33.0.3 source](https://github.com/obsproject/obs-studio/releases/tag/33.0.3). The OBS source is only read. Do not build OBS itself.

Run these commands in the **Visor-OBS** folder, not in the OBS source folder. Change the OBS path to match your Mac.

```sh
brew install cmake ffmpeg simde libusb
cmake -S . -B build -DOBS_SOURCE_DIR="$HOME/Downloads/obs-studio-33.0.3"
cmake --build build --target release_zip
```

The ZIP appears in `dist`. Extract it and continue with step 2. If a build fails, delete the `build` folder before trying again.

## What has been tested

macOS support is new. Live video from the Goggles 3 has been seen in OBS on one Mac. Latency, long sessions, H.265 at 120 fps, and Macs with an Intel processor have not been tested.
