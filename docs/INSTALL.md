# Install and use Visor Native Video

## Requirements

- Windows x64
- OBS Studio 33.0.3
- Visor Native Video Output enabled on the goggles
- The goggles connected to the computer over USB

The stream allows one viewer at a time. Close FFplay, VLC, and any other viewer before adding the OBS source.

## Install

1. Close OBS.
2. Extract the release ZIP.
3. Copy the complete `visor-obs` folder into `%ProgramData%\obs-studio\plugins`.
4. Start OBS.
5. In the Sources dock, select **Add Source**, find **Visor Native Video**, and add it.
6. Open the source properties and enter the goggles IPv4 address and TCP port if they differ from the defaults: `192.168.60.2` and `9100`.

For portable OBS, copy `visor-obs` into the `plugins` folder beside the portable installation's `bin` and `data` folders.

## Configure overlays

Open the source properties and enable any overlays you want.

- **Bitrate and FPS** displays received bitrate and decoded frame rate.
- **Frame time graph** displays recent picture intervals.
- **Connection status** displays a green dot while video arrives and a red dot while waiting, stalled, or disconnected.

Each overlay has a corner selector, horizontal and vertical insets, a scale control, and an optional background. OBS transforms and crops apply to the source and its overlays together.

## Troubleshooting

- Confirm Native Video Output is enabled in Visor.
- Confirm the goggles are connected and reachable at the configured address.
- Close other viewers because the feed allows one connection at a time.
- Allow a few seconds for the source to connect.
- If the status dot remains red, check the USB network connection and address `192.168.60.2`.

## Uninstall

Close OBS and remove the `visor-obs` folder from the location where you installed it.
