# Animation timing

Original mode sends every GIF frame from firmware FFmpeg with -vsync 0. The C GIF block reader obtains each image's graphic control delay without decoding pixels. Absent/zero delays default to 100ms, explicit 10ms delays are retained. WebP's C helper sends one 4-byte little-endian duration followed by one RGB24 frame. No Go, no new runtime decoder, no unbounded decoded frame queue. The current frame and one prefetched frame are retained; pipe backpressure applies. The event loop polls input and the decoder together and holds each frame through its deadline, including the last frame before restarting. Late playback rebases rather than flooding overdue frames. Battery Saver uses 10Hz temporal sampling, not per-frame rounding.

The common unrotated/unzoomed framebuffer path writes directly in physical row order without per-pixel scaling or redundant clearing. The settings file accepts Beta 1 and Beta 2 records and defaults old installs to Original.

The Q2's true sustained maximum depends on codec, dimensions, CPU and panel refresh. High source frame rates may not be achievable in real time. Host tests and MIPS firmware decoder tests verify timing protocol, not physical performance.

WebP battery mode skips resizing frames that will not be sampled, while still decoding composition/disposal correctly. Long animations no longer have a 6000-output-frame truncation limit. The MIPS build's `--gif-delays` diagnostic verifies exact source delays on target architecture.
