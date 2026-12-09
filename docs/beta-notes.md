# Q2 Photos v0.1.0 Beta 1

Initial feature-complete gallery beta for Shanling Q2 Pod. Built and tested against the 1.9.5 firmware runtime (host tests and MIPS/QEMU integration tests). Actual hardware validation, performance and battery measurements remain outstanding.

## Install
1. Download q2-photos.zip and extract it at the root of the SD card, retaining the hidden .qphotos directory.
2. Reinsert the card and open Photos in Library.
3. Do not replace or rename the firmware's existing .photos directory. No firmware flash is required.

This beta installs manually because the repository name's default App Store ID conflicts with the firmware-reserved photos ID.

## Features
- All Photos, folder albums, favorites, recent history and persisted preferences.
- Responsive recursive scanning, lazy thumbnail grid and bounded persistent cache.
- Full-screen viewing, zoom/pan, rotate, metadata, sorting and configurable shuffled/sequential slideshow.
- GIF and WebP animation at up to 10 FPS, HEIC/HEIF primary still only, JPEG EXIF orientation, native RGB565/RGBA8888/RGB888 and QOI decoding.
- Q2-style clock, battery, accent and light mode; compact Latin/Vietnamese font; originals are never changed.

## Limits
- AVIF decoding is not guaranteed, as the bundled HEIF helper uses an HEVC-only codec.
- Raw RGB files require dimensions in the filename or a .size sidecar.
- 20,000 photos / 4 MiB path budget; thumbnail cache limited to about 9.8 MiB; bounded 750x640 zoom preview.
- Large/corrupt images can exceed the decoder's time or memory limits and are skipped. HEIC tiled decoding and primary-image behavior are tested with generated fixtures, not every phone model.
- This is a beta, not a stable release. Please test launch/exit, clickwheel/touch, SD scan, real camera HEIC, animation, slideshow, persistence and music coexistence on physical hardware.
