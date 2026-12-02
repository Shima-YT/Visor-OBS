# Protocol reference

The separate VISOR VLC plugin documents a single-viewer TCP service at `192.168.60.2:9100`. It sends codec parameter sets and then an H.264 or H.265 Annex B elementary stream without a handshake.

TCP can split start codes and NAL units across reads. HEVC pictures can contain multiple slices, and the feed may use gradual decoder refresh instead of beginning at an immediate keyframe. A late-joining decoder therefore needs in-band parameter sets and must keep decoding the arriving pictures to rebuild reference state.

This document records observed protocol behavior only. The OBS plugin implementation is original and does not include VLC plugin code or binaries.
