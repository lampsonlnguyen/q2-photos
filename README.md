# Q2 Photos

Lightweight native C gallery for Shanling Q2 Pod. No Go, Java, SDL, or bundled FFmpeg. The main app uses the firmware's existing /usr/bin/ffmpeg, one isolated decoding child at a time.

## Screenshots

<p align="center">
  <img src="docs/screenshots/gallery.png" width="375" alt="Q2 Photos gallery in Classic dark theme">
</p>

*Actual native C renderer capture at 375 × 320, using sample thumbnails from the host renderer test.*

## Installation

**Current release: v0.1.1.** Download from [GitHub Releases](https://github.com/lampsonlnguyen/q2-photos/releases/tag/v0.1.1).

`q2-photos.zip` is the sole distribution package. It installs the canonical `.photos/q2-photos` first-party replacement on compatible firmware.

Extract the ZIP to the SD-card root; keep personal photos in visible folders such as `Photos/`.

Host build tools: clang, lld, cmake, git, MIPS cross C++ headers/compiler, Python 3 with Pillow, DejaVu Sans, zip. Build using a verified Q2 MIPS NaN2008 sysroot with `make SYSROOT=/path/to/sysroot`. Unzip dist/q2-photos.zip at the SD-card root. The package uses the canonical card ID photos: .photos/q2-photos. Install on firmware that supports the replacement Photos card app. Firmware that still has built-in Photos skips the ID photos, so this package cannot launch there. Open Photos in the Library on compatible firmware. Q2 Pod 2.0.0 reserves `.photos`; use firmware with the first-party replacement integration.

## Initial features

Recursive SD-card scan of visible folders, with a 20,000-photo / 4 MiB path budget; no symlinks, hidden files, or system cache folders. Folder albums, all-photos, favorites and recently-viewed browser, 12 lazy thumbnails in a firmware-style 4x3 grid, optional Cover Flow, full-screen viewing, filename and count, two-times higher-resolution decode with pan and rotation, configurable 3–60 second slideshow and optional shuffle. Original photos remain untouched. Only one decoder process, 20-second timeout (60 seconds for HEIC), 96 MiB child virtual-address limit on device, a fixed-size (~9.8 MiB maximum) persistent thumbnail cache, validated by source path/size/timestamp and payload checksum. Music is not claimed by the app.

The native home menu offers Continue Viewing (when history exists), All Photos, Albums, GIFs, Favorites, Recently Viewed, Slideshow and Settings. Wheel: move selection or photo. Centre: open/toggle information. Hold Centre in gallery: switch Grid/Cover Flow. Hold Centre in viewer: photo options (favorite, slideshow, zoom, rotate, info). Return: grid/exit. Touch: select thumbnail, swipe, tap upper viewer area for zoom, tap elsewhere for info.

## Format support

JPEG/JPG/JFIF, PNG, GIF, WebP, BMP, TIFF, ICO, PPM/PGM/PBM, TGA and QOI are recognized. Actual decoding depends on firmware FFmpeg; GIF and animated WebP play in the viewer at their original variable frame timing by default, subject to hardware throughput. Settings → Animation switches to Battery Saver (10 fps temporal sampling). WebP uses a separate pinned C decoder; the main gallery does not link it. Grid previews and zoom use the first image. Pause animation from the viewer options. QOI uses a native streaming C decoder. HEIC/HEIF/HIF use the bundled, separate libheif + libde265 helper. The helper displays only the primary still image (including multi-image HEIF), uses appropriate embedded previews when available, and can sample independent grid tiles without assembling the whole source image. No Live Photo video. Its C entry point invokes pinned external C++ codec libraries; the main gallery remains C. AVIF is indexed but not currently decoded by this HEVC-only helper. HEIC has been confirmed working by the device tester after Beta 14; wider device performance and peak RAM still require measurement.

RGB565/RG565 (little-endian), RGB565BE, RGB8888/RGBX8888 (RGBX byte order), RGBA8888/RG8888 (RGBA byte order), BGRA8888 and RGB888/RGB24 use raw dimensions from the filename (`photo_375x320.rgb565`) or a sidecar `photo.rgb565.size` containing `375 320`. Exact byte length required; dimensions are not guessed. Raw formats use the native row-at-a-time C decoder, not FFmpeg.

## Tests and remaining work

`make check` runs host scanning and format smoke tests. `make` builds the Q2 card ZIP. The viewer reads common image dimensions and JPEG EXIF camera/date/orientation, reuses Toolbox's pinned theme-specific bitmap faces with Latin/Vietnamese fallback, follows all four theme families, theme-specific accents, rounded selection rows and clickwheel sensitivity, and draws its own clock/battery status bar. It is not a native AWTK widget, and CJK glyphs and complete theme-specific layout are not yet implemented. Startup scanning is cooperative and cancellable; browsing begins after indexing. Zoom decodes a bounded 750x640 preview, not the full source. Next: validate hardware, complete theme fidelity, and measure RAM/CPU. See docs/research.md.

### Gallery appearance
Grid uses the built-in Photos geometry. Hold Centre to switch to Cover Flow, which has animated perspective transitions and direct cover touch targets. Exact-size 375×320 raw wallpapers (such as Toolbox exports) can open without a dimension suffix; other raw images require dimensions.

For the current release, see [GitHub Releases](https://github.com/lampsonlnguyen/q2-photos/releases). The build workflow also publishes a `photos-renderer-screenshots` artifact for visual comparison of the C renderer.

## Native Q2 menus and album Cover Flow
Photos now uses the same Q2SPOT/1 native list protocol as Mixtape. The firmware draws the main menu, Albums and Settings, including native switches and choices; Grid/Cover Flow and image viewing use the C screen renderer. Requires Q2 Pod's `screen` capability. The package installs `.photos/q2-photos` and uses the canonical photos card ID. Its visibility is controlled by the compatible firmware. See [integration notes](docs/native-integration.md).

### Viewer gestures
Swipe left/right for neighboring photos, swipe down to return to the gallery (when not zoomed), tap to show/hide the transient photo caption, double-tap for 2× zoom, and hold Centre or long-touch the image for photo options. Grid and Cover Flow retain the built-in four-column geometry and existing preview cache; cached thumbnails appear immediately while a full image decodes. Hold Centre or tap the gallery footer to switch layout.

### Finding GIFs
Open Photos → GIFs to browse only `.gif` files (case-insensitive). GIF thumbnails are labeled in the grid and the centered Cover Flow image. All Photos continues to include GIFs and other supported images. Put personal GIFs in a visible folder such as `Photos/GIFs` on the SD card; hidden system/app directories (including `.photos` and `.qphotos`) are intentionally excluded. The app's `--list-gifs /mnt/mmc` command lists detected GIF paths for troubleshooting. The stock built-in Photos browser is separate and does not support GIFs.

### Upgrade from the retired testing edition
The earlier `.qphotos` package used a provisional ID and is no longer built or distributed in new releases. Back up that folder before upgrading. On compatible firmware, optionally copy its `library-v1.bin` to `.photos/library-v1.bin` **only if no new state file exists**; thumbnails will rebuild. Do not delete existing stock `.photos` contents. Remove the old `.qphotos` application only after confirming the replacement works. Firmware integration is handled by DiamondBond, not this repository.

In Albums or photo Cover Flow, raw wheel travel follows a spring-damped fractional position with acceleration and a curved fast-moving shelf. In the full-screen viewer, rotate the clickwheel forward/backward to browse the next/previous image without returning to the gallery. Adjacent images slide horizontally using the existing preview cache and an on-demand old-frame buffer.

### Lightweight browsing (Beta 10)
Continue Viewing appears once a photo has successfully loaded; it opens the last available recent image in its original album. Completed album collages share the existing 512-slot thumbnail cache and are invalidated by source metadata changes. No extra full-size image buffers or disk cache are introduced. The scanner skips known non-image regular files before stat, and the native menu service drops its album index when leaving that request. The release pipeline enforces a 300,000-byte main binary ceiling. Device RSS and decoder peaks still need physical measurement.

### HEIC troubleshooting (Beta 12)
The gallery tries the installed helper directly, then stages a private executable in `/tmp` if SD execution fails. The temporary helper is removed on completion, cancellation or timeout. HEIC has a 60-second deadline without increasing the 96 MiB decoder address-space limit. Large images prefer their primary-associated embedded preview when suitable. The viewer reports decoder errors. If a particular iPhone HEIC still fails, provide the original file and the displayed error for reproduction. No firmware changes.

### HEIC compatibility (Beta 13)
Retains libheif + libde265 only. Wide tiled panoramas are accepted up to 16,384 pixels per side, while the total image limit remains 64 megapixels and individual tile area is capped at 8 megapixels. Known broken-input quirks are handled by libheif. If a full-resolution HEIC view fails, a valid existing thumbnail can be displayed instead, labeled Preview quality, without another image allocation. CI generates a compatibility report using pinned Ente real camera fixtures; failures are reported individually, not treated as universal support. QEMU timings are not hardware measurements. The 96 MiB worker limit is unchanged.

### HEIC input reliability (Beta 14)
HEIC is read through a bounded seekable C stdio reader, not the C++ filename reader. The original bytes are inspected if a HEIF decode fails, with a short header/size diagnostic. Recognized JPEG, PNG, GIF, WebP, BMP, TIFF or QOI data saved with a `.heic` extension is routed to its still-image decoder. `--identify <file>` reports the actual recognized container/signature. No additional file-sized allocation or decoder dependency. Invalid or truncated HEIF is not fabricated or repaired. Beta 13 real camera report decoded 5 of 6 fixtures; one large image exceeded the libheif memory guard, which remains in effect.

## Firmware-native album shelf

Requires Q2 Pod with the `covers` Q2SPOT/1 capability ([upstream change #743](https://github.com/DiamondBond/q2-pod/commit/2b7cd0ee4c74ee47b36ed63a3e719ddf49f00465)). Albums is a native list returning `covers`, not an app-rendered screen. Each row opens the existing photo gallery for its folder, using its stable folder ID. Album mosaics are exported as atomic 88×76 JPEGs under `/tmp/q2-photos.art/`, with firmware-defined FNV-1a names. A window holds up to 48 albums plus navigation rows; preparation uses a single worker and the existing thumbnail cache, with a 30-second budget and firmware placeholders for unavailable covers. The photo gallery, photo-level Cover Flow, full-screen viewer and settings remain unchanged. There is no older-firmware album-screen fallback in the card-app menu.
