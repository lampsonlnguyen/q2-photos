# First-party Photos integration

Mixtape (DiamondBond/q2-mixtape at 72f24506042740dd0ddc14ee46478bba3943109d) does not imitate firmware list graphics: its C service supplies Q2SPOT/1 rows and Q2 Pod draws them. Photos now follows that model. Native menu, albums, settings and choices use actual firmware widgets, theme assets, bar, font settings and navigation. Screen rows invoke the existing bounded C gallery via Q2_URI/Q2_CONTEXT; Return from gallery ends that screen and returns to the native list. No Go. No private firmware widget calls from the card process.

On standard Q2 Pod with the screen capability, Photos appears in Library → Apps. The fork integration can route Library's existing Photos row to this service and hide its duplicate Apps entry, while keeping the old route as a fallback when the new app isn't installed. Do not reuse .photos: it is a reserved cache. .qphotos remains the app ID. The App Store repo-name mapping is separate.

The image grid, Cover Flow, full-screen viewer and its in-viewer options still render in C to the framebuffer, with the theme compatibility layer; these are not actual native AWTK widgets. The native settings pages avoid duplicating that renderer for lists. Physical hardware testing is needed for screen handoff and visual fidelity.

The native menu starts without scanning; Albums requests the index cooperatively on first open. Settings use the shared persisted state. Malformed percent escapes return a bad reply with the original valid request ID, as required by the client framing.
