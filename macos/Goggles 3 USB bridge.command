#!/bin/sh
# Double-click to connect the Mac to the goggles over USB. Close with Ctrl+C.
cd "$(dirname "$0")" || exit 1
echo "macOS needs your password to create the USB network."
echo "Nothing appears while you type it. Press Return when done."
exec sudo ./visor-usb-bridge
