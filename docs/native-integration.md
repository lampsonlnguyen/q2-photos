# First-party Photos integration

Mixtape (DiamondBond/q2-mixtape at 72f24506042740dd0ddc14ee46478bba3943109d) does not imitate firmware list graphics: its C service supplies Q2SPOT/1 rows and Q2 Pod draws them. Photos now follows that model. Native menu, albums, settings and choices use actual firmware widgets, theme assets, bar, font settings and navigation. Screen rows invoke the existing bounded C gallery via Q2_URI/Q2_CONTEXT; Return from gallery ends that screen and returns to the native list. No Go. No private firmware widget calls from the card process.

On standard Q2 Pod with the screen capability, Photos appears in Library → Apps. The fork integration can route Library's existing Photos row to this service and hide its duplicate Apps entry, while keeping the old route as a fallback when the new app isn't installed. Do not reuse .photos: it is a reserved cache. .qphotos remains the app ID. The App Store repo-name mapping is separate.

The image grid, Cover Flow, full-screen viewer and its in-viewer options still render in C to the framebuffer, with the theme compatibility layer; these are not actual native AWTK widgets. The native settings pages avoid duplicating that renderer for lists. Physical hardware testing is needed for screen handoff and visual fidelity.

The native menu starts without scanning; Albums requests the index cooperatively on first open. Settings use the shared persisted state. Malformed percent escapes return a bad reply with the original valid request ID, as required by the client framing.

## Specialized graphics
The existing Photos grid uses stock 4×3 geometry and row retention; the perspective shelf follows firmware Cover Flow. The C overlay uses the actual Q2_POPUP six-color payload (Classic strip/band, Modern inset bar, Minimal selection dot), shared paint/hit geometry and the rounded-glass text insets from CrossPod Q2Theme.hpp/MenuLayout.hpp. CrossPod is MIT; its original source and license are linked at https://github.com/lampsonlnguyen/q2-books. The viewer uses a transient 2.5s filename/count caption and explicit touch/wheel navigation. These modern gallery interaction conventions are independently implemented, not a port of Android code. No extra image libraries or runtime language added.

Android references: AOSP Gallery2 (https://android.googlesource.com/platform/packages/apps/Gallery2/) PhotoPage/filmstrip and Fossify Gallery (https://github.com/FossifyOrg/Gallery) zoom and local gallery interaction. Independently implemented in C: display a cached thumbnail while full resolution decodes, horizontal swipe, downward swipe to dismiss, double-tap zoom, long touch to open contextual options, and a transient caption. No Android source or runtime included. The preview uses the existing RGB shot buffer, and zoom remains allocated only on demand.

## Frame presentation
Arcade and Books render to a non-visible framebuffer page, then call FBIOPAN_DISPLAY. Photos uses that same path. If the device exposes only one page, a single 480,000-byte scratch buffer is used; if pan fails on a two-page device the hidden page stays the scratch buffer. The fallback copies a complete frame, so tearing is still possible during the copy but no partial composition or clearing is presented. The original page offset is restored on exit. Cached thumbnail hits are batched before redraw.
