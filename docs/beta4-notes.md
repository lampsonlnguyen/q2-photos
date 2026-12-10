# Q2 Photos v0.1.0 Beta 4

## Native Q2 experience
- Main menu, Albums and Settings use Q2SPOT/1, the same native firmware menu protocol as Mixtape and Arcade. The firmware supplies menu typography, selection, navigation and theme.
- Stock Photos four-column grid and animated Cover Flow remain in the lightweight C framebuffer renderer.
- Photo Options uses the firmware's Q2_POPUP palette: Classic band, Modern accent bar and Minimal selection dot.
- Rounded-glass-safe gallery captions and title bar, mixed theme/fallback glyphs, system clock format, battery indicator and charging state.
- Cached-thumbnail-first viewing, automatic 2.5-second captions, swipe navigation, swipe down to dismiss, double-tap zoom and long touch for options.
- Original-speed GIF and animated WebP playback and optional 10 FPS Battery Saver remain supported.

## Installation
Extract q2-photos.zip to the microSD root, preserving the hidden .qphotos folder and existing app state. Use a Q2 Pod firmware with the Q2SPOT screen capability. On existing compatible firmware, open Library → Apps → Photos. The reserved .photos folder is not this app and must not be replaced. This release changes only q2-photos; DiamondBond owns first-party firmware integration.

## Validation and limitations
Publication requires passing the automated host tests, renderer captures and MIPS/QEMU tests against the pinned firmware runtime. Physical device testing of native screen handoff, actual visual fidelity, performance, power and music coexistence is still needed. The gallery and viewer are custom C renderers, not native AWTK widgets. HEIC displays the primary still through the existing isolated third-party C++ codec libraries; AVIF is not guaranteed. No Go runtime.
