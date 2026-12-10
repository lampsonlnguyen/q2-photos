# Q2 Photos v0.1.0 Beta 2

Native C gallery update focused on matching Q2 Pod's own photo browser and Cover Flow. This prerelease is gated on host regression tests, renderer captures, and MIPS/QEMU tests against the pinned 1.9.5 firmware runtime.

## Changes since Beta 1
- Built-in Photos geometry: four columns, 93×80 cells and 85×72 image areas; row-based scrolling retains overlapping previews and selection on return.
- Optional Cover Flow with 240 ms eased perspective transitions, theme-aware reflections and direct hit testing of projected covers. Hold Centre in the gallery or tap its footer to switch modes; the preference persists.
- Minimal, Classic, Modern and Classic Modern themes, firmware-derived accents, rounded selection bars, chevrons, and theme-specific bitmap typography from the Toolbox reference. No Go runtime or private firmware widget calls.
- Firmware-derived clickwheel sensitivity (10–200%) and idle/reversal handling.
- Floating translucent photo caption, favorites badges and native 375×320 raw wallpaper recognition.
- New regression coverage for old settings migration, row reuse, wheel retargeting, touch, and the actual C renderer in all theme/light combinations.

## Installation
Download q2-photos.zip and extract it to the SD-card root, preserving the hidden .qphotos directory. Open Photos from Library. The existing firmware .photos cache is reserved and must not be replaced. Upgrading keeps the app's library history and favorites; no firmware flash is required.

## Known limitations
- Physical Q2 screenshots, Cover Flow frame rate, power consumption, music coexistence and actual camera photo performance still need testing.
- The external renderer reproduces the firmware appearance; it does not use native AWTK widgets. Cover Flow is an independent fixed-point implementation, not the entire upstream 3D renderer. Fast multi-step wheel jumps snap to avoid unnecessary work.
- HEIC shows the primary still only, via isolated libheif/libde265 libraries (external C++ codecs). AVIF is not guaranteed.
- App Store installation is not enabled because the repository name maps to the reserved photos ID. Use manual installation.
