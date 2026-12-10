# Q2 Photos v0.1.0 Beta 5

Fixes the visible black flashes and partially painted gallery frames reported in Beta 4. Photos now draws a complete frame in the hidden framebuffer page before issuing FBIOPAN_DISPLAY, matching Arcade and Books. It restores the original framebuffer offset on exit. If hardware panning is unavailable, it renders offscreen then copies the finished frame; single-page devices require a 480,000-byte staging buffer, and their copy is not guaranteed tear-free.

Additional improvements: contiguous framebuffer fills, batched cached thumbnail loads, and coalescing queued input events. All native Q2 menus, formats, GIF timing, Cover Flow and gestures remain. No firmware changes.

Automated host tests include simulated page flip, failed-pan and single-page fallback, padded stride and original-page restoration; MIPS integration tests gate publication. The reported video has not been replayed against this new build on the device or simulator, so visual confirmation is still needed.

Extract q2-photos.zip to the card root; preserve .qphotos state and do not modify .photos. Requires Q2 Pod with the screen capability.
