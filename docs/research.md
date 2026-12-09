# Design references

- [Q2 Pod photos.c](https://github.com/DiamondBond/q2-pod/blob/main/patch/photos.c): existing JPG/PNG gallery, one-level albums, screen-sized copies, worker, EXIF orientation and adjacent-photo caching. New app avoids the existing .photos cache folder.
- [Q2 Pod addon.c](https://github.com/DiamondBond/q2-pod/blob/main/patch/addon.c): full-screen card app protocol, rotated framebuffer coordinates, input datagrams, row=library and game=1. No audio ownership.
- [Android 4.2 Gallery2 LocalImage](https://android.googlesource.com/platform/packages/apps/Gallery2/+/android-4.2.2_r1/src/com/android/gallery3d/data/LocalImage.java): thumbnails and image metadata loaded separately; use bounded, lazy thumbnails, not a Java/Android port.
- [Rockbox image viewer](https://github.com/Rockbox/rockbox/blob/master/apps/plugins/imageviewer/imageviewer.c): display-sized rendering, memory-aware downscaling, slideshow and navigation; use the design rather than copying its decoder.
- [HEIF grid support in FFmpeg](https://ffmpeg.org/pipermail/ffmpeg-cvslog/2024-February/141015.html): stock FFmpeg 4.2 cannot be assumed to handle modern HEIC. Optional isolated libheif helper uses primary image only.
