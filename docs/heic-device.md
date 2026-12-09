# HEIC device codec

The package isolates a decoder-only build using pinned libheif v1.23.7 and libde265 v1.1.3. Both libraries are external C++ dependencies; the gallery and helper entry point remain C. The main application never links them; the full-feature ZIP includes the isolated helper. The helper handles the primary still only; modern libheif allows decoding independent tiles into the final display buffer without retaining a full camera-resolution RGB image. It prefers a sufficiently large primary-associated thumbnail when available. AVIF is not enabled in this HEVC-only experimental build.

The stock Q2 glibc and libstdc++ ABI, NaN2008 toolchain, code size, QEMU results, and real-device memory behavior are validated in CI against the firmware runtime; actual hardware memory and decoding performance remain beta-test targets. Upstream source and license links:
- https://github.com/strukturag/libheif/tree/12a259a5882dd99d45ec5fc77e296a3b620d1e2e
- https://github.com/strukturag/libde265/tree/ba62bf4cfb3242f3bf0a45617ff09e35236e4d82
