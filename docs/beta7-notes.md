# Q2 Photos v0.1.0 Beta 7

Corrects the first-party card package to the canonical **.photos/q2-photos** layout. Repository remains q2-photos; firmware card ID is photos. The launcher, browse/input sockets, helper binaries, thumbnail cache and state paths all match that ID. Automated packaging tests inspect the actual ZIP and compiled MIPS binary.

Includes Beta 6 GIF browsing and original-speed animation, Beta 5 double buffering, native Q2 menus, and Grid/Cover Flow.

Requires firmware with support for the replacement Photos application. Firmware that still has built-in Photos skips the card ID photos; that is expected, not an app error. DiamondBond handles firmware integration. No firmware modifications are part of this release.

Extract q2-photos.zip to the SD root on compatible firmware. Back up older .qphotos state before upgrading; copy library-v1.bin only if the new state does not already exist. Do not delete stock .photos data. On-device integration remains to be validated.
