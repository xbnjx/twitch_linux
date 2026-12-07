#include "media/vita_decoder.h"
#include "store.h"
#include "app.h"
#include "log.h"
#include <vita2d.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* Opaque libvlc types */
typedef struct libvlc_instance_t libvlc_instance_t;
typedef struct libvlc_media_t libvlc_media_t;
typedef struct libvlc_media_player_t libvlc_media_player_t;

typedef void *(*libvlc_video_lock_cb)(void *opaque, void **planes);
typedef void (*libvlc_video_unlock_cb)(void *opaque, void *picture, void *const *planes);
typedef void (*libvlc_video_display_cb)(void *opaque, void *picture);

static void *s_vlc_lib = NULL;
static libvlc_instance_t *(*plibvlc_new)(int argc, const char *const *argv);
static void (*plibvlc_release)(libvlc_instance_t *p_instance);
static libvlc_media_t *(*plibvlc_media_new_location)(libvlc_instance_t *p_instance, const char *psz_mrl);
static void (*plibvlc_media_release)(libvlc_media_t *p_md);
static libvlc_media_player_t *(*plibvlc_media_player_new_from_media)(libvlc_media_t *p_md);
static void (*plibvlc_media_player_release)(libvlc_media_player_t *p_mi);
static int (*plibvlc_media_player_play)(libvlc_media_player_t *p_mi);
static void (*plibvlc_media_player_stop)(libvlc_media_player_t *p_mi);
static void (*plibvlc_media_player_set_pause)(libvlc_media_player_t *mp, int do_pause);
static int64_t (*plibvlc_media_player_get_time)(libvlc_media_player_t *p_mi);
static void (*plibvlc_media_player_set_time)(libvlc_media_player_t *p_mi, int64_t i_time);
static int64_t (*plibvlc_media_player_get_length)(libvlc_media_player_t *p_mi);
static int (*plibvlc_media_player_get_state)(libvlc_media_player_t *p_mi);
static int (*plibvlc_audio_set_volume)(libvlc_media_player_t *p_mi, int i_volume);
static void (*plibvlc_video_set_callbacks)(libvlc_media_player_t *mp,
                                          libvlc_video_lock_cb lock,
                                          libvlc_video_unlock_cb unlock,
                                          libvlc_video_display_cb display,
                                          void *opaque);
static void (*plibvlc_video_set_format)(libvlc_media_player_t *mp, const char *chroma,
                                       unsigned width, unsigned height, unsigned pitch);

/* Detected decode modes on this Linux system */
typedef struct {
    const char *label;
    const char *hw_arg;
} DecodeModeInfo;

static DecodeModeInfo s_modes[4];
static int s_mode_count = 0;

#include <unistd.h>

static int file_exists_any(const char *const *paths) {
    for (int i = 0; paths[i]; i++) {
        if (access(paths[i], R_OK) == 0) return 1;
    }
    return 0;
}

static void detect_modes(void) {
    if (s_mode_count > 0) return;

    int is_amd = 0, is_intel = 0, is_nvidia = 0;
    for (int c = 0; c < 4; c++) {
        char path[64], buf[32] = {0};
        snprintf(path, sizeof(path), "/sys/class/drm/card%d/device/vendor", c);
        FILE *f = fopen(path, "r");
        if (f) {
            if (fgets(buf, sizeof(buf), f)) {
                if (strstr(buf, "0x1002")) is_amd = 1;
                else if (strstr(buf, "0x8086")) is_intel = 1;
                else if (strstr(buf, "0x10de")) is_nvidia = 1;
            }
            fclose(f);
        }
    }

    const char *amd_va[] = {
        "/usr/lib/x86_64-linux-gnu/dri/radeonsi_drv_video.so",
        "/usr/lib/i386-linux-gnu/dri/radeonsi_drv_video.so",
        "/usr/lib/dri/radeonsi_drv_video.so",
        "/usr/lib64/dri/radeonsi_drv_video.so", NULL
    };
    const char *intel_va[] = {
        "/usr/lib/x86_64-linux-gnu/dri/iHD_drv_video.so",
        "/usr/lib/x86_64-linux-gnu/dri/i965_drv_video.so",
        "/usr/lib/i386-linux-gnu/dri/iHD_drv_video.so",
        "/usr/lib/i386-linux-gnu/dri/i965_drv_video.so",
        "/usr/lib/dri/iHD_drv_video.so",
        "/usr/lib/dri/i965_drv_video.so",
        "/usr/lib64/dri/iHD_drv_video.so",
        "/usr/lib64/dri/i965_drv_video.so", NULL
    };
    const char *nv_vdpau[] = {
        "/usr/lib/x86_64-linux-gnu/vdpau/libvdpau_nvidia.so.1",
        "/usr/lib/i386-linux-gnu/vdpau/libvdpau_nvidia.so.1",
        "/usr/lib/vdpau/libvdpau_nvidia.so.1",
        "/usr/lib64/vdpau/libvdpau_nvidia.so.1", NULL
    };

    void *va = dlopen("libva.so.2", RTLD_LAZY);
    int has_va_lib = (va != NULL);
    if (va) dlclose(va);
    int has_render_node = (access("/dev/dri/renderD128", R_OK | W_OK) == 0);

    int has_bundled_intel_va = 0;
    const char *va_dir = getenv("LIBVA_DRIVERS_PATH");
    if (va_dir && va_dir[0]) {
        char p1[512], p2[512];
        snprintf(p1, sizeof(p1), "%s/iHD_drv_video.so", va_dir);
        snprintf(p2, sizeof(p2), "%s/i965_drv_video.so", va_dir);
        if (access(p1, R_OK) == 0 || access(p2, R_OK) == 0) has_bundled_intel_va = 1;
    }

    int has_va_amd = has_va_lib && has_render_node && is_amd && file_exists_any(amd_va);
    int has_va_intel = has_va_lib && has_render_node && is_intel && (file_exists_any(intel_va) || has_bundled_intel_va);
    int has_vdpau_nv = is_nvidia && file_exists_any(nv_vdpau);

    if (is_amd) {
        s_modes[s_mode_count++] = (DecodeModeInfo){ "Auto (AMD HW H.264 / H.265)", "--avcodec-hw=any" };
    } else if (is_intel) {
        s_modes[s_mode_count++] = (DecodeModeInfo){ "Auto (Intel HW H.264 / H.265)", "--avcodec-hw=any" };
    } else if (is_nvidia) {
        s_modes[s_mode_count++] = (DecodeModeInfo){ "Auto (NVIDIA HW H.264 / H.265)", "--avcodec-hw=any" };
    } else {
        s_modes[s_mode_count++] = (DecodeModeInfo){ "Auto (HW)", "--avcodec-hw=any" };
    }

    if (has_va_amd) {
        s_modes[s_mode_count++] = (DecodeModeInfo){ "VA-API AMD (H.264 / H.265)", "--avcodec-hw=vaapi" };
    } else if (has_va_intel) {
        s_modes[s_mode_count++] = (DecodeModeInfo){ "VA-API Intel (H.264 / H.265)", "--avcodec-hw=vaapi" };
    }
    if (has_vdpau_nv) {
        s_modes[s_mode_count++] = (DecodeModeInfo){ "VDPAU NVIDIA (H.264 / H.265)", "--avcodec-hw=vdpau" };
    }
    s_modes[s_mode_count++] = (DecodeModeInfo){ "CPU (Software)", "--avcodec-hw=none" };
}

int vt_decoder_mode_count(void) {
    detect_modes();
    return s_mode_count;
}

const char *vt_decoder_mode_label(int idx) {
    detect_modes();
    if (idx < 0 || idx >= s_mode_count) idx = 0;
    return s_modes[idx].label;
}

static int ensure_vlc_init(void) {
    if (s_vlc_lib) return 1;
    s_vlc_lib = dlopen("libvlc.so.5", RTLD_LAZY);
    if (!s_vlc_lib) {
        const char *err = dlerror();
        vt_log("linux_decoder: failed to load libvlc.so.5: %s", err ? err : "unknown");
        return 0;
    }

    #define LOAD_VLC(name) p##name = dlsym(s_vlc_lib, #name); if (!p##name) return 0
    LOAD_VLC(libvlc_new);
    LOAD_VLC(libvlc_release);
    LOAD_VLC(libvlc_media_new_location);
    LOAD_VLC(libvlc_media_release);
    LOAD_VLC(libvlc_media_player_new_from_media);
    LOAD_VLC(libvlc_media_player_release);
    LOAD_VLC(libvlc_media_player_play);
    LOAD_VLC(libvlc_media_player_stop);
    LOAD_VLC(libvlc_media_player_set_pause);
    LOAD_VLC(libvlc_media_player_get_time);
    LOAD_VLC(libvlc_media_player_set_time);
    LOAD_VLC(libvlc_media_player_get_length);
    LOAD_VLC(libvlc_media_player_get_state);
    LOAD_VLC(libvlc_audio_set_volume);
    LOAD_VLC(libvlc_video_set_callbacks);
    LOAD_VLC(libvlc_video_set_format);
    #undef LOAD_VLC
    return 1;
}

struct VtDecoderPlayer {
    VtDecoderPlayerConfig cfg;
    VtDecoderPlayerStatus status;
    libvlc_instance_t *vlc;
    libvlc_media_player_t *mp;
    uint8_t *frame_buf;
    vita2d_texture *tex;
    unsigned int vw;
    unsigned int vh;
    pthread_mutex_t lock;
    int frame_dirty;
};

static void *vlc_lock_cb(void *opaque, void **planes) {
    VtDecoderPlayer *p = (VtDecoderPlayer *)opaque;
    pthread_mutex_lock(&p->lock);
    *planes = p->frame_buf;
    return NULL;
}

static void vlc_unlock_cb(void *opaque, void *picture, void *const *planes) {
    (void)picture; (void)planes;
    VtDecoderPlayer *p = (VtDecoderPlayer *)opaque;
    p->frame_dirty = 1;
    pthread_mutex_unlock(&p->lock);
}

static void vlc_display_cb(void *opaque, void *picture) {
    (void)opaque; (void)picture;
}

void vt_decoder_init(void) {
    detect_modes();
    ensure_vlc_init();
}

void vt_decoder_term(void) {}
VtDecoderBackend vt_decoder_get_backend(void) { return VT_DECODER_BACKEND_HARDWARE; }
const char *vt_decoder_get_last_error(void) { return ""; }

VtDecoderPlayer *vt_decoder_create(void) {
    VtDecoderPlayer *p = (VtDecoderPlayer *)calloc(1, sizeof(VtDecoderPlayer));
    if (p) pthread_mutex_init(&p->lock, NULL);
    return p;
}

void vt_decoder_close(VtDecoderPlayer *player);

void vt_decoder_destroy(VtDecoderPlayer *player) {
    if (!player) return;
    vt_decoder_close(player);
    pthread_mutex_destroy(&player->lock);
    free(player);
}

int vt_decoder_open(VtDecoderPlayer *player, const VtDecoderPlayerConfig *config) {
    if (!player || !config) return -1;
    vt_decoder_close(player);
    player->cfg = *config;
    memset(&player->status, 0, sizeof(player->status));

    VtDecoderStreamHandle h = {0};
    if (config->stream.open && config->stream.open(config->stream.opaque, &h) < 0) {
        return -1;
    }

    char real_url[2048] = {0};
    if (h.url && h.url[0]) {
        if (strncmp(h.url, "file://", 7) == 0) {
            snprintf(real_url, sizeof(real_url), "https://%s", h.url + 7);
        } else {
            snprintf(real_url, sizeof(real_url), "%s", h.url);
        }
    }
    if (h.close) h.close(h.opaque);

    if (!real_url[0] || !ensure_vlc_init()) {
        return -1;
    }

    unsigned int w = config->expected_width ? config->expected_width : 640;
    unsigned int h_px = config->expected_height ? config->expected_height : 360;
    player->vw = w;
    player->vh = h_px;
    player->frame_buf = (uint8_t *)calloc((size_t)w * h_px, 4);
    if (!player->frame_buf) return -1;

    detect_modes();
    int mode = kick_store_get_decode_mode();
    if (mode < 0 || mode >= s_mode_count) mode = 0;

    const char *args[] = {
        "--no-video-title-show",
        "--quiet",
        "--no-xlib",
        "--network-caching=1200",
        s_modes[mode].hw_arg
    };
    player->vlc = plibvlc_new(5, args);
    if (!player->vlc) {
        vt_log("linux_decoder: libvlc_new failed with %s, trying software decode", s_modes[mode].hw_arg);
        const char *fallback_args[] = {
            "--no-video-title-show",
            "--quiet",
            "--no-xlib",
            "--network-caching=1200",
            "--avcodec-hw=none"
        };
        player->vlc = plibvlc_new(5, fallback_args);
    }
    if (!player->vlc) {
        vt_log("linux_decoder: libvlc_new failed with --avcodec-hw=none, trying minimal args");
        const char *min_args[] = {
            "--no-video-title-show",
            "--quiet",
            "--no-xlib",
            "--network-caching=1200"
        };
        player->vlc = plibvlc_new(4, min_args);
    }
    if (!player->vlc) {
        vt_log("linux_decoder: libvlc_new failed completely (VLC_PLUGIN_PATH=%s)",
               getenv("VLC_PLUGIN_PATH") ? getenv("VLC_PLUGIN_PATH") : "<unset>");
        free(player->frame_buf);
        player->frame_buf = NULL;
        return -1;
    }

    libvlc_media_t *m = plibvlc_media_new_location(player->vlc, real_url);
    if (!m) {
        vt_decoder_close(player);
        return -1;
    }
    player->mp = plibvlc_media_player_new_from_media(m);
    plibvlc_media_release(m);
    if (!player->mp) {
        vt_decoder_close(player);
        return -1;
    }

    plibvlc_video_set_callbacks(player->mp, vlc_lock_cb, vlc_unlock_cb, vlc_display_cb, player);
    plibvlc_video_set_format(player->mp, "RV32", w, h_px, w * 4);
    plibvlc_audio_set_volume(player->mp, config->volume_percent > 0 ? config->volume_percent : 100);
    plibvlc_media_player_play(player->mp);

    if (config->start_position_ms > 0) {
        plibvlc_media_player_set_time(player->mp, (int64_t)config->start_position_ms);
    }
    if (config->start_paused) {
        plibvlc_media_player_set_pause(player->mp, 1);
    }

    player->status.opened = 1;
    player->status.paused = config->start_paused;
    player->status.width = w;
    player->status.height = h_px;
    player->status.fps = config->expected_fps ? config->expected_fps : 30;
    return 0;
}

void vt_decoder_close(VtDecoderPlayer *player) {
    if (!player) return;
    if (player->mp) {
        plibvlc_media_player_stop(player->mp);
        plibvlc_media_player_release(player->mp);
        player->mp = NULL;
    }
    if (player->vlc) {
        plibvlc_release(player->vlc);
        player->vlc = NULL;
    }
    if (player->tex) {
        vita2d_free_texture(player->tex);
        player->tex = NULL;
    }
    free(player->frame_buf);
    player->frame_buf = NULL;
    player->status.opened = 0;
}

void vt_decoder_set_paused(VtDecoderPlayer *player, int paused) {
    if (!player) return;
    player->status.paused = paused;
    if (player->mp) plibvlc_media_player_set_pause(player->mp, paused ? 1 : 0);
}

void vt_decoder_set_volume(VtDecoderPlayer *player, int volume_percent) {
    if (!player) return;
    player->cfg.volume_percent = volume_percent;
    if (player->mp) plibvlc_audio_set_volume(player->mp, volume_percent);
}

int vt_decoder_seek(VtDecoderPlayer *player, uint64_t position_ms) {
    if (!player) return -1;
    player->status.position_ms = position_ms;
    if (player->mp) plibvlc_media_player_set_time(player->mp, (int64_t)position_ms);
    return 0;
}

void vt_decoder_get_status(VtDecoderPlayer *player, VtDecoderPlayerStatus *out) {
    if (!player || !out) return;
    if (player->mp) {
        int64_t t = plibvlc_media_player_get_time(player->mp);
        int64_t len = plibvlc_media_player_get_length(player->mp);
        int st = plibvlc_media_player_get_state(player->mp);
        if (t >= 0) player->status.position_ms = (uint64_t)t;
        if (len > 0) player->status.duration_ms = (uint64_t)len;
        /* libvlc_Ended = 6, libvlc_Error = 7 */
        player->status.eof = (st == 6) ? 1 : 0;
        player->status.error = (st == 7) ? 1 : 0;
    }
    *out = player->status;
}

int vt_decoder_present(VtDecoderPlayer *player, int fill_screen) {
    (void)fill_screen;
    if (!player || !player->frame_buf || player->vw == 0 || player->vh == 0) return 0;
    if (!player->tex) {
        player->tex = vita2d_create_empty_texture(player->vw, player->vh);
        if (!player->tex) return 0;
    }

    pthread_mutex_lock(&player->lock);
    if (player->frame_dirty) {
        uint32_t *dst = (uint32_t *)vita2d_texture_get_datap(player->tex);
        const uint32_t *src = (const uint32_t *)player->frame_buf;
        size_t count = (size_t)player->vw * player->vh;
        /* Convert libvlc RV32 (BGRA in memory) to RGBA/ABGR8888 with alpha=255 */
        for (size_t i = 0; i < count; i++) {
            uint32_t px = src[i];
            uint8_t b = (px >> 0) & 0xFF;
            uint8_t g = (px >> 8) & 0xFF;
            uint8_t r = (px >> 16) & 0xFF;
            dst[i] = (255u << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | r;
        }
        player->frame_dirty = 0;
    }
    pthread_mutex_unlock(&player->lock);

    float sx = (float)VT_SCREEN_W / (float)player->vw;
    float sy = (float)VT_SCREEN_H / (float)player->vh;
    float s = (sx < sy) ? sx : sy;
    float dw = player->vw * s;
    float dh = player->vh * s;
    float dx = (VT_SCREEN_W - dw) * 0.5f;
    float dy = (VT_SCREEN_H - dh) * 0.5f;
    vita2d_draw_texture_scale(player->tex, dx, dy, s, s);
    return 1;
}

void vt_decoder_render_complete(VtDecoderPlayer *player) {
    (void)player;
}
