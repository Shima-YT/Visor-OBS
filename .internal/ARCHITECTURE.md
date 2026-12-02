# Design overview

The source connects to the goggles over TCP on a worker thread. It accepts raw Annex B H.264 and H.265 video and parses pictures across arbitrary network read boundaries. If it starts during an active stream, it searches for in-band codec parameter sets and keeps the connection while waiting for them.

The worker decodes all pictures to preserve reference state, then converts the latest decoded picture in a read batch to BGRA for OBS. HEVC uses four decoder threads. TCP bytes and decoded pictures are counted independently for the optional bitrate and frame-rate display.

Black input is made transparent. The source clears video after 1.5 seconds without a decoded picture. It reconnects after a socket close or three seconds without received data. The connection requests a 4 MiB receive buffer.

OBS owns scene positioning, scaling, rotation, and crop. Optional overlays are drawn into the video frame and share its transforms.
