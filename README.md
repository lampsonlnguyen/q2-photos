# Q2 Photos

Experimental native C gallery for Shanling Q2 Pod. No Go, Java, SDL, or bundled FFmpeg. The main app uses the firmware's existing /usr/bin/ffmpeg, one isolated decoding child at a time.

## Installation

Host build tools: clang, lld, cmake, git, Python 3 with Pillow, DejaVu Sans, zip. Build using a verified Q2 MIPS NaN2008 sysroot with `make SYSROOT=/path/to/sysroot`. Unzip dist/q2-photos.zip at the SD-card root. The app folder is .qphotos (not .photos, which belongs to firmware caching). Open Photos in the Library. This is a development build until hardware validation.

## Initial features

Recursive SD-card scan of visible folders, with a 20,000-photo / 4 MiB path budget; no symlinks, hidden files, or system cache folders. Folder albums, all-photos, favorites and recently-viewed browser, 12 lazy thumbnails in a 4x3 grid, full-screen viewing, filename and count, two-times higher-resolution decode with pan and rotation, configurable 3–60 second slideshow and optional shuffle. Original photos remain untouched. Only one decoder process, 20-second timeout, 96 MiB child virtual-address limit on device, a fixed-size (~9.8 MiB maximum) persistent thumbnail cache, validated by source path/size/timestamp and payload checksum. Music is not claimed by the app.

The home menu offers All Photos, Albums, Favorites, Recently Viewed, Slideshow, Settings and Exit. Wheel: move selection or photo. Centre: open/toggle information. Hold Centre in viewer: photo options (favorite, slideshow, zoom, rotate, info). Return: grid/exit. Touch: select thumbnail, swipe, tap upper viewer area for zoom, tap elsewhere for info.

## Format support

JPEG/JPG/JFIF, PNG, GIF, WebP, BMP, TIFF, ICO, PPM/PGM/PBM, TGA and QOI are recognized. Actual decoding depends on firmware FFmpeg; GIF and animated WebP play in the viewer at up to 10 fps. WebP uses a separate pinned C decoder; the main gallery does not link it. Grid previews and zoom use the first image. Pause animation from the viewer options. No promise of QOI on FFmpeg 4.2. HEIC/HEIF/HIF/AVIF are indexed; the optional libheif helper decodes only the primary still image (including multi-image HEIF). No Live Photo video. Without that helper, the viewer tries stock FFmpeg, which may fail on modern HEIC. The default package does not include libheif: build and install the helper with compatible MIPS NaN2008 libheif and codec libraries (`make heif-q2 HEIF_CFLAGS=... HEIF_LIBS=...`); deploy the helper and its required runtime libraries separately. Host helper: `make build/heif-first-host` and set QPHOTOS_HEIF_HELPER to its absolute path when testing. HEIC hardware compatibility is not yet verified.

RGB565/RG565 (little-endian), RGB565BE, RGB8888/RGBX8888 (RGBX byte order), RGBA8888/RG8888 (RGBA byte order), BGRA8888 and RGB888/RGB24 use raw dimensions from the filename (`photo_375x320.rgb565`) or a sidecar `photo.rgb565.size` containing `375 320`. Exact byte length required; dimensions are not guessed. Raw formats use the native row-at-a-time C decoder, not FFmpeg.

## Tests and remaining work

`make check` runs host scanning and format smoke tests. `make` builds the Q2 card ZIP. The viewer reads common image dimensions and JPEG EXIF camera/date/orientation, supports a compact Latin/Vietnamese font subset, follows built-in light/auto and accent settings, and draws its own clock/battery status bar. It is not a native AWTK widget, and CJK glyphs and complete theme-specific layout are not yet implemented. Startup scanning is cooperative and cancellable; browsing begins after indexing. Zoom decodes a bounded 750x640 preview, not the full source. Next: validate hardware, provision HEIC decoder, complete theme fidelity, and measure RAM/CPU. See docs/research.md.
