# Third-Party Notices

Twitch Linux includes or dynamically loads the following open-source components:

- **Jansson** (`external/jansson/`): MIT License — C library for encoding, decoding, and manipulating JSON data.
- **libwebp** (`external/webp/`): BSD-3-Clause License — WebP image decoder.
- **QR Code generator library** (`src/ui/qrcodegen.c`, `src/ui/qrcodegen.h`): MIT License — Nayuki's C QR Code generator.
- **SDL2** (`libSDL2-2.0.so.0`, bundled in `deps/` and loaded via `dlopen`): zlib License — Cross-platform windowing, rendering, and input.
- **LibVLC** (`libvlc.so.5`, `libvlccore.so.9`, and VLC plugins bundled in `deps/` and loaded via `dlopen`): LGPL-2.1-or-later — Media playback and hardware/software video decoding.
- **libcurl** (`libcurl.so.4`, bundled in `deps/` and loaded via `dlopen`): curl License (MIT-like) — HTTPS/TLS networking.
- **FreeType2** (`libfreetype.so.6`, bundled in `deps/` and loaded via `dlopen`): FreeType License / GPL-2.0 — Font rasterization.
- **libpng** (`libpng16.so.16`, bundled in `deps/` and loaded via `dlopen`): libpng License — PNG image decoding.
- **libjpeg-turbo** (`libturbojpeg.so.0` / `libjpeg.so.8`, bundled in `deps/` and loaded via `dlopen`): IJG / Modified BSD / zlib License — JPEG thumbnail decoding.
- **Intel Media Driver / VA-API** (`iHD_drv_video.so`, `i965_drv_video.so`, `libva.so.2`, bundled in `deps/`): MIT License — Hardware-accelerated video decoding on Intel GPUs.
- **FFmpeg / GnuTLS / OpenSSL / codec & TLS dependencies** (bundled transitive runtime libraries in `deps/x86_64/` and `deps/x86/` from Debian 12): LGPL/GPL/Apache-2.0/MIT/BSD — Codecs and TLS transport used by LibVLC and libcurl.
- **CA Certificates** (`deps/common/ca-certificates.crt`): MPL-2.0 — Root CA bundle for HTTPS verification.
