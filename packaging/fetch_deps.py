#!/usr/bin/env python3
"""
Fetch and bundle self-contained Linux runtime dependencies for Twitch Linux
(both x86_64/amd64 and x86/i386) into deps/<arch>/ from Debian 12 (bookworm).

Using Debian 12 (glibc 2.36) ensures:
  - Full availability of both 64-bit (amd64) and 32-bit (i386) packages,
    including libvlc5 and vlc-plugin-base.
  - Zero sudo/root required.
  - Broad cross-distro compatibility (Ubuntu, Debian, Mint, Fedora, Arch, etc.).
"""

import fnmatch
import lzma
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
from pathlib import Path

DEBIAN_MIRROR = os.environ.get("TWITCH_DEBIAN_MIRROR", "https://deb.debian.org/debian")
DEBIAN_SUITE = "bookworm"

ARCH_MAP = {
    "x86_64": ("amd64", "x86_64-linux-gnu"),
    "amd64":  ("amd64", "x86_64-linux-gnu"),
    "x86":    ("i386",  "i386-linux-gnu"),
    "i386":   ("i386",  "i386-linux-gnu"),
}

# Root Debian packages required by Twitch Linux
ROOT_PACKAGES = [
    "libsdl2-2.0-0",
    "libcurl4",
    "libfreetype6",
    "libpng16-16",
    "libturbojpeg0",
    "libjpeg62-turbo",
    "libvlc5",
    "libvlccore9",
    "vlc-plugin-base",
    "libva2",
    "libva-drm2",
    "libva-x11-2",
    "libva-wayland2",
    "intel-media-va-driver",
    "i965-va-driver",
]

# Curated VLC plugins needed for Twitch (Live HLS, VODs, Clips, HTTPS, audio, vmem)
VLC_PLUGIN_PATTERNS = {
    "access": [
        "libhttps_plugin.so",
        "libhttp_plugin.so",
        "libfilesystem_plugin.so",
        "libimem_plugin.so",
        "libidummy_plugin.so",
        "libtimecode_plugin.so",
    ],
    "demux": [
        "libadaptive_plugin.so",
        "libts_plugin.so",
        "libmp4_plugin.so",
        "libes_plugin.so",
        "libmjpeg_plugin.so",
        "librawvid_plugin.so",
        "libplaylist_plugin.so",
        "libavformat_plugin.so",
    ],
    "stream_filter": [
        "libprefetch_plugin.so",
        "libcache_read_plugin.so",
        "libcache_block_plugin.so",
        "libinflate_plugin.so",
        "librecord_plugin.so",
        "libskiptags_plugin.so",
        "libdecomp_plugin.so",
    ],
    "packetizer": [
        "libpacketizer_h264_plugin.so",
        "libpacketizer_hevc_plugin.so",
        "libpacketizer_mpeg4audio_plugin.so",
        "libpacketizer_mpeg4video_plugin.so",
        "libpacketizer_av1_plugin.so",
        "libpacketizer_copy_plugin.so",
        "libpacketizer_mpegaudio_plugin.so",
        "libpacketizer_a52_plugin.so",
        "libpacketizer_flac_plugin.so",
    ],
    "codec": [
        "libavcodec_plugin.so",
        "libfaad_plugin.so",
        "libopus_plugin.so",
        "libdav1d_plugin.so",
        "libvaapi_plugin.so",
        "libvaapi_drm_plugin.so",
        "librawvideo_plugin.so",
        "libaraw_plugin.so",
        "liba52_plugin.so",
        "libmpg123_plugin.so",
        "libvorbis_plugin.so",
        "libflac_plugin.so",
        "libspudec_plugin.so",
    ],
    "video_output": [
        "libvmem_plugin.so",
        "libvdummy_plugin.so",
    ],
    "video_chroma": ["lib*_plugin.so"],
    "video_filter": [
        "libscale_plugin.so",
        "libcanvas_plugin.so",
        "libcroppadd_plugin.so",
        "libdeinterlace_plugin.so",
        "libfps_plugin.so",
    ],
    "audio_output": [
        "libpulse_plugin.so",
        "libalsa_plugin.so",
        "libadummy_plugin.so",
    ],
    "audio_mixer": ["lib*_plugin.so"],
    "audio_filter": [
        "libaudio_format_plugin.so",
        "libtrivial_channel_mixer_plugin.so",
        "libsimple_channel_mixer_plugin.so",
        "libsamplerate_plugin.so",
        "libsoxr_plugin.so",
        "libugly_resampler_plugin.so",
        "libscaletempo_plugin.so",
        "libgain_plugin.so",
        "libequalizer_plugin.so",
        "libnormvol_plugin.so",
        "libremap_plugin.so",
    ],
    "misc": [
        "libgnutls_plugin.so",
        "libxml_plugin.so",
        "libxdg_screensaver_plugin.so",
    ],
    "logger": ["lib*_plugin.so"],
    "keystore": ["libmemory_keystore_plugin.so"],
}

# Core libraries that MUST come from the host OS (AppImage / Linux ABI boundary)
HOST_EXCLUDE_PATTERNS = [
    # glibc & toolchain runtime
    "libc.so.*",
    "libm.so.*",
    "libdl.so.*",
    "librt.so.*",
    "libpthread.so.*",
    "libresolv.so.*",
    "libutil.so.*",
    "libnsl.so.*",
    "libanl.so.*",
    "libcrypt.so.*",
    "ld-linux*.so.*",
    "libgcc_s.so.*",
    "libstdc++.so.*",
    "libnss_*.so.*",
    # Graphics / GPU / Mesa / DRM (must match host kernel & GPU drivers)
    "libGL.so.*",
    "libGLX.so.*",
    "libGLdispatch.so.*",
    "libEGL.so.*",
    "libGLESv2.so.*",
    "libOpenGL.so.*",
    "libdrm.so.*",
    "libdrm_*.so.*",
    "libgbm.so.*",
    "libvulkan.so.*",
    # X11 / Wayland display server client libs
    "libX11.so.*",
    "libX11-xcb.so.*",
    "libxcb.so.*",
    "libxcb-*.so.*",
    "libXext.so.*",
    "libXrender.so.*",
    "libXrandr.so.*",
    "libXi.so.*",
    "libXfixes.so.*",
    "libXcursor.so.*",
    "libXinerama.so.*",
    "libXxf86vm.so.*",
    "libXss.so.*",
    "libXau.so.*",
    "libXdmcp.so.*",
    "libXdamage.so.*",
    "libXcomposite.so.*",
    "libXt.so.*",
    "libSM.so.*",
    "libICE.so.*",
    "libwayland-client.so.*",
    "libwayland-cursor.so.*",
    "libwayland-egl.so.*",
    "libwayland-server.so.*",
    "libxkbcommon.so.*",
    "libdecor-0.so.*",
    # Host audio / IPC / base system libs
    "libasound.so.*",
    "libpulse.so.*",
    "libpulse-simple.so.*",
    "libdbus-1.so.*",
    "libsystemd.so.*",
    "libudev.so.*",
    "libcap.so.*",
    "libuuid.so.*",
    "libexpat.so.*",
    "libfontconfig.so.*",
    "libz.so.*",
    "libglib-2.0.so.*",
    "libgobject-2.0.so.*",
    "libgio-2.0.so.*",
    "libgmodule-2.0.so.*",
    "libgthread-2.0.so.*",
    "libpcre*.so.*",
    "libffi.so.*",
    "libselinux.so.*",
    "libmount.so.*",
    "libblkid.so.*",
    "libcom_err.so.*",
    "libkeyutils.so.*",
]

# Explicit SONAME -> Debian package overrides when automatic lookup is ambiguous
SONAME_PKG_HINTS = {
    "libopencl.so.1": "ocl-icd-libopencl1",
    "libOpenCL.so.1": "ocl-icd-libopencl1",
    "libva.so.2": "libva2",
    "libva-drm.so.2": "libva-drm2",
    "libva-x11.so.2": "libva-x11-2",
    "libva-wayland.so.2": "libva-wayland2",
    "libvdpau.so.1": "libvdpau1",
    "libjack.so.0": "libjack-jackd2-0",
    "libldap-2.5.so.0": "libldap-2.5-0",
    "liblber-2.5.so.0": "libldap-2.5-0",
    "libgssapi_krb5.so.2": "libgssapi-krb5-2",
    "libkrb5.so.3": "libkrb5-3",
    "libk5crypto.so.3": "libk5crypto3",
    "libkrb5support.so.0": "libkrb5support0",
    "libbrotlidec.so.1": "libbrotli1",
    "libbrotlicommon.so.1": "libbrotli1",
    "libbrotlienc.so.1": "libbrotli1",
    "libssl.so.3": "libssl3",
    "libcrypto.so.3": "libssl3",
    "libgnutls.so.30": "libgnutls30",
    "libhogweed.so.6": "libhogweed6",
    "libnettle.so.8": "libnettle8",
    "libgmp.so.10": "libgmp10",
    "libtasn1.so.6": "libtasn1-6",
    "libp11-kit.so.0": "libp11-kit0",
    "libidn2.so.0": "libidn2-0",
    "libunistring.so.2": "libunistring2",
    "libnghttp2.so.14": "libnghttp2-14",
    "librtmp.so.1": "librtmp1",
    "libssh2.so.1": "libssh2-1",
    "libpsl.so.5": "libpsl5",
    "libzstd.so.1": "libzstd1",
    "libsasl2.so.2": "libsasl2-2",
    "libbz2.so.1.0": "libbz2-1.0",
    "liblzma.so.5": "liblzma5",
    "libxml2.so.2": "libxml2",
    "libicuuc.so.72": "libicu72",
    "libicudata.so.72": "libicu72",
    "libdvbpsi.so.10": "libdvbpsi10",
    "libaribb24.so.0": "libaribb24-0",
    "libfaad.so.2": "libfaad2",
    "libopus.so.0": "libopus0",
    "libdav1d.so.6": "libdav1d6",
    "liba52-0.7.4.so": "liba52-0.7.4",
    "libmpg123.so.0": "libmpg123-0",
    "libvorbis.so.0": "libvorbis0a",
    "libvorbisenc.so.2": "libvorbisenc2",
    "libogg.so.0": "libogg0",
    "libFLAC.so.12": "libflac12",
    "libsamplerate.so.0": "libsamplerate0",
    "libsoxr.so.0": "libsoxr0",
    "libgomp.so.1": "libgomp1",
    "libigdgmm.so.12": "libigdgmm12",
    "libgcrypt.so.20": "libgcrypt20",
    "libgpg-error.so.0": "libgpg-error0",
    "libnuma.so.1": "libnuma1",
    "libthai.so.0": "libthai0",
    "libdatrie.so.1": "libdatrie1",
    "libfribidi.so.0": "libfribidi0",
    "libharfbuzz.so.0": "libharfbuzz0b",
    "libgraphite2.so.3": "libgraphite2-3",
    "libcairo.so.2": "libcairo2",
    "libpixman-1.so.0": "libpixman-1-0",
    "librsvg-2.so.2": "librsvg2-2",
    "libgdk_pixbuf-2.0.so.0": "libgdk-pixbuf-2.0-0",
    "libpango-1.0.so.0": "libpango-1.0-0",
    "libpangocairo-1.0.so.0": "libpangocairo-1.0-0",
    "libpangoft2-1.0.so.0": "libpangoft2-1.0-0",
    "libgme.so.0": "libgme0",
    "libopenmpt.so.0": "libopenmpt0",
    "libchromaprint.so.1": "libchromaprint1",
    "libbluray.so.2": "libbluray2",
    "libudfread.so.0": "libudfread0",
    "libssh-gcrypt.so.4": "libssh-gcrypt-4",
    "libsrt-gnutls.so.1.5": "libsrt1.5-gnutls",
    "libzvbi.so.0": "libzvbi0",
    "libcodec2.so.1.0": "libcodec2-1.0",
    "libgsm.so.1": "libgsm1",
    "libmp3lame.so.0": "libmp3lame0",
    "libopenjp2.so.7": "libopenjp2-7",
    "librav1e.so.0": "librav1e0",
    "libshine.so.3": "libshine3",
    "libsnappy.so.1": "libsnappy1v5",
    "libspeex.so.1": "libspeex1",
    "libSvtAv1Enc.so.1": "libsvtav1enc1",
    "libtheoraenc.so.1": "libtheora0",
    "libtheoradec.so.1": "libtheora0",
    "libtwolame.so.0": "libtwolame0",
    "libvpx.so.7": "libvpx7",
    "libwebp.so.7": "libwebp7",
    "libwebpmux.so.3": "libwebpmux3",
    "libx264.so.164": "libx264-164",
    "libx265.so.199": "libx265-199",
    "libxvidcore.so.4": "libxvidcore4",
    "libaom.so.3": "libaom3",
    "libjxl.so.0.7": "libjxl0.7",
    "libhwy.so.1": "libhwy1",
    "liblcms2.so.2": "liblcms2-2",
    "libmfx.so.1": "libmfx1",
    "libblas.so.3": "libblas3",
    "liblapack.so.3": "liblapack3",
    "libgfortran.so.5": "libgfortran5",
    "libquadmath.so.0": "libquadmath0",
    "libnorm.so.1": "libnorm1",
    "libpgm-5.3.so.0": "libpgm-5.3-0",
    "libsodium.so.23": "libsodium23",
    "libzmq.so.5": "libzmq5",
    "librabbitmq.so.4": "librabbitmq4",
    "librist.so.4": "librist4",
    "libcjson.so.1": "libcjson1",
    "libmbedcrypto.so.7": "libmbedcrypto7",
    "libmbedtls.so.14": "libmbedtls14",
    "libmbedx509.so.1": "libmbedx509-1",
    "libudns.so.0": "libudns0",
    "libasyncns.so.0": "libasyncns0",
    "libsndfile.so.1": "libsndfile1",
    "libbsd.so.0": "libbsd0",
    "libmd.so.0": "libmd0",
    "libtinfo.so.6": "libtinfo6",
    "libmpg123.so.0": "libmpg123-0",
    "libswresample.so.4": "libswresample4",
    "libswscale.so.6": "libswscale6",
    "libavcodec.so.59": "libavcodec59",
    "libavformat.so.59": "libavformat59",
    "libavutil.so.57": "libavutil57",
    "libpostproc.so.56": "libpostproc56",
    "libbluray.so.2": "libbluray2",
    "libv4l2.so.0": "libv4l-0",
    "libv4lconvert.so.0": "libv4lconvert0",
}


def is_excluded(soname: str) -> bool:
    return any(fnmatch.fnmatch(soname, pat) for pat in HOST_EXCLUDE_PATTERNS)


def download_file(url: str, dest: Path) -> None:
    if dest.exists() and dest.stat().st_size > 0:
        return
    dest.parent.mkdir(parents=True, exist_ok=True)
    tmp = dest.with_suffix(dest.suffix + ".part")
    req = urllib.request.Request(url, headers={"User-Agent": "TwitchLinux-Bundler/1.0"})
    with urllib.request.urlopen(req, timeout=60) as resp, open(tmp, "wb") as out:
        shutil.copyfileobj(resp, out)
    tmp.replace(dest)


def load_packages_index(deb_arch: str, cache_dir: Path) -> dict:
    """Download and parse Debian Packages.xz for deb_arch."""
    idx_xz = cache_dir / f"Packages-{DEBIAN_SUITE}-{deb_arch}.xz"
    url = f"{DEBIAN_MIRROR}/dists/{DEBIAN_SUITE}/main/binary-{deb_arch}/Packages.xz"
    print(f"[{deb_arch}] Loading package index: {url}")
    download_file(url, idx_xz)

    pkgs = {}
    with lzma.open(idx_xz, "rt", encoding="utf-8", errors="replace") as f:
        cur = {}
        for line in f:
            line = line.rstrip("\n")
            if not line:
                if "Package" in cur and "Filename" in cur:
                    pkgs[cur["Package"]] = cur
                cur = {}
            elif not line.startswith(" ") and ":" in line:
                k, v = line.split(":", 1)
                cur[k.strip()] = v.strip()
        if "Package" in cur and "Filename" in cur:
            pkgs[cur["Package"]] = cur
    return pkgs


def load_contents_index(deb_arch: str, cache_dir: Path) -> dict:
    """Download and parse Debian Contents-<arch>.gz to map SONAME -> Package."""
    import gzip
    cnt_gz = cache_dir / f"Contents-{DEBIAN_SUITE}-{deb_arch}.gz"
    url = f"{DEBIAN_MIRROR}/dists/{DEBIAN_SUITE}/main/Contents-{deb_arch}.gz"
    print(f"[{deb_arch}] Loading Contents index for exact SONAME lookup...")
    download_file(url, cnt_gz)

    soname_to_pkg = {}
    lib_re = re.compile(r"(?:^|/)(?:lib|usr/lib)/(?:[^/]+/)?([^/]+\.so(?:\.[^/]+)*)$")
    with gzip.open(cnt_gz, "rt", encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.strip()
            if not line or ".so" not in line:
                continue
            parts = line.rsplit(None, 1)
            if len(parts) != 2:
                continue
            filepath, pkg_list = parts
            if "/vlc/plugins/" in filepath or "/dri/" in filepath:
                continue
            m = lib_re.search(filepath)
            if not m:
                continue
            soname = m.group(1)
            # Pick first non-debug, non-dev package
            candidates = [p.split("/")[-1] for p in pkg_list.split(",")]
            chosen = None
            for c in candidates:
                if not c.endswith(("-dev", "-dbg", "-dbgsym", "-udeb")):
                    chosen = c
                    break
            if chosen and soname not in soname_to_pkg:
                soname_to_pkg[soname] = chosen
    return soname_to_pkg


def extract_deb(deb_path: Path, stage_dir: Path) -> None:
    subprocess.run(
        ["dpkg-deb", "-x", str(deb_path), str(stage_dir)],
        check=True,
    )


def read_needed_sonames(elf_path: Path) -> list:
    env = os.environ.copy()
    env["LC_ALL"] = "C"
    out = subprocess.check_output(
        ["readelf", "-d", str(elf_path)],
        text=True,
        stderr=subprocess.DEVNULL,
        env=env,
    )
    needed = []
    for line in out.splitlines():
        m = re.search(r"\(NEEDED\)\s+Shared library:\s+\[([^\]]+)\]", line)
        if m:
            needed.append(m.group(1))
    return needed


def find_staged_lib(soname: str, stage_dir: Path, triplet: str) -> Path | None:
    search_dirs = [
        stage_dir / "usr" / "lib" / triplet,
        stage_dir / "lib" / triplet,
        stage_dir / "usr" / "lib" / triplet / "vlc",
        stage_dir / "usr" / "lib" / triplet / "pulseaudio",
        stage_dir / "usr" / "lib" / triplet / "blas",
        stage_dir / "usr" / "lib" / triplet / "lapack",
        stage_dir / "usr" / "lib",
        stage_dir / "lib",
    ]
    for d in search_dirs:
        p = d / soname
        if p.exists() or p.is_symlink():
            return p
    return None


def copy_resolved_so(src: Path, dest_dir: Path, soname: str) -> Path:
    """Copy the real target shared library file directly as dest_dir/soname."""
    real_src = src.resolve()
    dest = dest_dir / soname
    if not dest.exists():
        shutil.copy2(real_src, dest)
        os.chmod(dest, 0o644)
    return dest


def bundle_arch(arch_label: str, repo_root: Path) -> None:
    deb_arch, triplet = ARCH_MAP[arch_label]
    out_arch = "x86_64" if deb_arch == "amd64" else "x86"

    cache_dir = repo_root / "deps" / ".cache"
    debs_dir = cache_dir / f"debs-{deb_arch}"
    out_dir = repo_root / "deps" / out_arch
    lib_dir = out_dir / "lib"
    vlc_plugins_dir = out_dir / "vlc" / "plugins"
    dri_dir = out_dir / "dri"

    pkgs_index = load_packages_index(deb_arch, cache_dir)
    contents_map = load_contents_index(deb_arch, cache_dir)

    if out_dir.exists():
        shutil.rmtree(out_dir)
    lib_dir.mkdir(parents=True, exist_ok=True)
    vlc_plugins_dir.mkdir(parents=True, exist_ok=True)
    dri_dir.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix=f"twitch-stage-{out_arch}-") as tmp:
        stage_dir = Path(tmp)
        extracted_pkgs = set()

        def ensure_pkg(pkg_name: str) -> bool:
            if pkg_name in extracted_pkgs:
                return True
            info = pkgs_index.get(pkg_name)
            if not info:
                print(f"  [WARN] Package not found in Debian {DEBIAN_SUITE}/{deb_arch}: {pkg_name}")
                return False
            filename = info["Filename"]
            deb_file = debs_dir / Path(filename).name
            print(f"  [{out_arch}] Fetch {pkg_name} ({Path(filename).name})")
            download_file(f"{DEBIAN_MIRROR}/{filename}", deb_file)
            extract_deb(deb_file, stage_dir)
            extracted_pkgs.add(pkg_name)
            return True

        # 1. Extract root packages
        for pkg in ROOT_PACKAGES:
            ensure_pkg(pkg)

        # 2. Seed primary shared libraries required by Twitch Linux dlopen()
        seed_sonames = [
            "libSDL2-2.0.so.0",
            "libcurl.so.4",
            "libfreetype.so.6",
            "libpng16.so.16",
            "libturbojpeg.so.0",
            "libjpeg.so.62",
            "libvlc.so.5",
            "libvlccore.so.9",
            "libva.so.2",
            "libva-drm.so.2",
            "libva-x11.so.2",
            "libva-wayland.so.2",
        ]

        elfs_to_scan = []

        for sn in seed_sonames:
            p = find_staged_lib(sn, stage_dir, triplet)
            if p:
                copied = copy_resolved_so(p, lib_dir, sn)
                elfs_to_scan.append(copied)
            else:
                print(f"  [WARN] Seed library missing in staging: {sn}")

        # 3. Copy curated VLC plugins
        stage_vlc_plugins = stage_dir / "usr" / "lib" / triplet / "vlc" / "plugins"
        plugin_count = 0
        for subcat, patterns in VLC_PLUGIN_PATTERNS.items():
            src_sub = stage_vlc_plugins / subcat
            if not src_sub.is_dir():
                continue
            dst_sub = vlc_plugins_dir / subcat
            for item in sorted(src_sub.iterdir()):
                if not item.is_file():
                    continue
                if any(fnmatch.fnmatch(item.name, pat) for pat in patterns):
                    dst_sub.mkdir(parents=True, exist_ok=True)
                    dst_file = dst_sub / item.name
                    shutil.copy2(item, dst_file)
                    os.chmod(dst_file, 0o644)
                    elfs_to_scan.append(dst_file)
                    plugin_count += 1
        print(f"  [{out_arch}] Selected {plugin_count} VLC plugins")

        # 4. Copy Intel VA-API drivers (iHD & i965)
        stage_dri = stage_dir / "usr" / "lib" / triplet / "dri"
        if stage_dri.is_dir():
            for drv_name in ("iHD_drv_video.so", "i965_drv_video.so"):
                drv_src = stage_dri / drv_name
                if drv_src.exists():
                    drv_dst = dri_dir / drv_name
                    shutil.copy2(drv_src.resolve(), drv_dst)
                    os.chmod(drv_dst, 0o644)
                    elfs_to_scan.append(drv_dst)
                    print(f"  [{out_arch}] Bundled Intel VA-API driver: {drv_name}")

        # 5. Recursively resolve all non-excluded DT_NEEDED shared libraries
        scanned = set()
        missing = set()

        while elfs_to_scan:
            elf = elfs_to_scan.pop()
            if elf in scanned:
                continue
            scanned.add(elf)

            for needed in read_needed_sonames(elf):
                if is_excluded(needed):
                    continue
                if (lib_dir / needed).exists():
                    continue

                p = find_staged_lib(needed, stage_dir, triplet)
                if not p:
                    # Find which Debian package provides this SONAME
                    pkg = SONAME_PKG_HINTS.get(needed) or contents_map.get(needed)
                    if pkg and ensure_pkg(pkg):
                        p = find_staged_lib(needed, stage_dir, triplet)
                if p:
                    copied = copy_resolved_so(p, lib_dir, needed)
                    elfs_to_scan.append(copied)
                else:
                    missing.add(needed)

        if missing:
            print(f"  [WARN] Unresolved non-excluded SONAMEs for {out_arch}: {sorted(missing)}")

        # 6. Also fetch ca-certificates.crt once into deps/common/
        ca_dest = repo_root / "deps" / "common" / "ca-certificates.crt"
        if not ca_dest.exists():
            # Copy from host if available, or fetch ca-certificates package
            host_ca = Path("/etc/ssl/certs/ca-certificates.crt")
            if host_ca.exists():
                ca_dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(host_ca, ca_dest)
                os.chmod(ca_dest, 0o644)
                print(f"  [common] Bundled CA certificates from host ({ca_dest.stat().st_size // 1024} KB)")

    # Print summary
    total_bytes = sum(f.stat().st_size for f in out_dir.rglob("*") if f.is_file())
    lib_count = sum(1 for f in lib_dir.iterdir() if f.is_file())
    print(f"[{out_arch}] Done! {lib_count} libraries, {plugin_count} VLC plugins, total {total_bytes / (1024 * 1024):.1f} MB -> {out_dir}")


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    args = sys.argv[1:] or ["all"]
    targets = ["x86_64", "x86"] if "all" in args else args

    for t in targets:
        if t not in ARCH_MAP:
            print(f"Unsupported arch: {t} (use x86_64, x86, or all)", file=sys.stderr)
            return 1
        bundle_arch(t, repo_root)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
