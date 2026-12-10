# Q2 Photos v0.1.0 Beta 3

## Animation playback
- **Original** (default): removes the 10 fps cap and preserves each GIF and animated WebP source frame's timing, subject to device throughput.
- **Battery Saver**: 10 fps temporal sampling. Fast source frames may be skipped, without intentionally slowing the animation's timeline.
- Settings → Animation toggles the saved preference. Existing installations retain favorites, recently viewed photos, sort, slideshow and gallery preferences.
- One prefetched RGB frame, nonblocking decoder pipe, responsive clickwheel/touch, original per-frame delays and final-frame holds.
- Faster normal full-screen rendering: direct framebuffer writes without per-pixel scaling or redundant clearing.
- GIF uses stock FFmpeg and a small C timing reader; WebP uses the existing C helper. No Go and no additional runtime libraries.

## Validation
Publication requires host regression tests, actual C-renderer captures and MIPS/QEMU tests against the pinned Q2 firmware runtime. Physical-device sustained frame rates, thermal/power impact, panel refresh, and music coexistence are not established by CI.

## Installation
Extract q2-photos.zip to the SD-card root, preserving the hidden .qphotos directory. Open Photos from Library. Do not replace the firmware's reserved .photos cache. Upgrading preserves existing app data. Manual installation is required because the repository name maps to the reserved photos ID.

Beta 2's grid, animated Cover Flow and firmware-inspired theme styling remain included. HEIC remains primary-still-only through the isolated libheif/libde265 helper; its external codec libraries use C++. AVIF is not guaranteed. See docs/animation.md for the timing protocol.
