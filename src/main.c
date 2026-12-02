/* Twitch Vita — Native Twitch Client for PlayStation Vita */
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>

#include "app.h"
#include "log.h"
#include "store.h"
#include "twitch/twitch_auth.h"
#include "twitch/twitch_api.h"
#include "media/vita_decoder.h"
#include "net/http.h"
#include "ui/list_screen.h"
#include "ui/login_screen.h"
#include "ui/strings.h"
#include "ui/thumbs.h"
#include "ui/touch.h"
#include "ui/ui.h"

unsigned int _newlib_heap_size_user = 128 * 1024 * 1024;
const volatile char vt_segment_pad[4096] = { 1 };
unsigned int sceUserMainThreadStackSize = 2 * 1024 * 1024;

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <libgen.h>

static int has_host_intel_vaapi(void) {
    const char *paths[] = {
        "/usr/lib/x86_64-linux-gnu/dri/iHD_drv_video.so",
        "/usr/lib/x86_64-linux-gnu/dri/i965_drv_video.so",
        "/usr/lib/i386-linux-gnu/dri/iHD_drv_video.so",
        "/usr/lib/i386-linux-gnu/dri/i965_drv_video.so",
        "/usr/lib/dri/iHD_drv_video.so",
        "/usr/lib/dri/i965_drv_video.so",
        "/usr/lib64/dri/iHD_drv_video.so",
        "/usr/lib64/dri/i965_drv_video.so",
        NULL
    };
    for (int i = 0; paths[i]; i++) {
        if (access(paths[i], R_OK) == 0) return 1;
    }
    return 0;
}

static int is_intel_gpu_present(void) {
    for (int c = 0; c < 4; c++) {
        char path[64], buf[32] = {0};
        snprintf(path, sizeof(path), "/sys/class/drm/card%d/device/vendor", c);
        FILE *f = fopen(path, "r");
        if (f) {
            int found = (fgets(buf, sizeof(buf), f) && strstr(buf, "0x8086") != NULL);
            fclose(f);
            if (found) return 1;
        }
    }
    return 0;
}

static void bootstrap_bundled_deps(int argc, char **argv) {
    (void)argc;
    if (getenv("TWITCH_BUNDLED_READY")) return;

    char exe_path[1024] = {0};
    ssize_t len = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
    if (len <= 0) return;
    exe_path[len] = '\0';

    char exe_dir[1024];
    snprintf(exe_dir, sizeof(exe_dir), "%s", exe_path);
    char *dir = dirname(exe_dir);

#if defined(__x86_64__)
    const char *arch = "x86_64";
#else
    const char *arch = "x86";
#endif

    char candidates[4][1024];
    snprintf(candidates[0], sizeof(candidates[0]), "%s", dir);
    snprintf(candidates[1], sizeof(candidates[1]), "%s/../deps/%s", dir, arch);
    snprintf(candidates[2], sizeof(candidates[2]), "deps/%s", arch);
    snprintf(candidates[3], sizeof(candidates[3]), "/usr/lib/twitch-linux");

    char bundle_root[1024] = {0};
    char probe[1280];
    for (int i = 0; i < 4; i++) {
        snprintf(probe, sizeof(probe), "%s/lib/libvlc.so.5", candidates[i]);
        if (access(probe, R_OK) == 0) {
            snprintf(bundle_root, sizeof(bundle_root), "%s", candidates[i]);
            break;
        }
    }
    if (!bundle_root[0]) return;

    const char *orig_ld = getenv("LD_LIBRARY_PATH");
    if (orig_ld) setenv("TWITCH_ORIG_LD_LIBRARY_PATH", orig_ld, 0);

    char new_ld[2048];
    if (orig_ld && orig_ld[0]) {
        snprintf(new_ld, sizeof(new_ld), "%s/lib:%s", bundle_root, orig_ld);
    } else {
        snprintf(new_ld, sizeof(new_ld), "%s/lib", bundle_root);
    }
    setenv("LD_LIBRARY_PATH", new_ld, 1);

    snprintf(probe, sizeof(probe), "%s/vlc/plugins", bundle_root);
    if (access(probe, R_OK) == 0) {
        setenv("VLC_PLUGIN_PATH", probe, 1);
    }

    snprintf(probe, sizeof(probe), "%s/dri", bundle_root);
    if (access(probe, R_OK) == 0 && !getenv("LIBVA_DRIVERS_PATH") &&
        is_intel_gpu_present() && !has_host_intel_vaapi()) {
        setenv("LIBVA_DRIVERS_PATH", probe, 1);
    }

    if (!getenv("TWITCH_CA_BUNDLE")) {
        char ca_cand[3][1280];
        snprintf(ca_cand[0], sizeof(ca_cand[0]), "%s/ca-certificates.crt", bundle_root);
        snprintf(ca_cand[1], sizeof(ca_cand[1]), "%s/../common/ca-certificates.crt", bundle_root);
        snprintf(ca_cand[2], sizeof(ca_cand[2]), "/usr/share/twitch-linux/ca-certificates.crt");
        for (int i = 0; i < 3; i++) {
            if (access(ca_cand[i], R_OK) == 0) {
                setenv("TWITCH_CA_BUNDLE", ca_cand[i], 1);
                break;
            }
        }
    }

    setenv("TWITCH_BUNDLED_READY", "1", 1);
    execv(exe_path, argv);
}

int main(int argc, char **argv) {
    bootstrap_bundled_deps(argc, argv);
    if (vt_segment_pad[0] == 0) return 0;
    sceIoMkdir(TWITCH_DATA_DIR, 0777);
    vt_log_init();
    vt_log("Twitch Vita " TWITCH_VERSION " starting up");

    if (vt_ui_init() < 0) {
        sceKernelExitProcess(0);
        return 0;
    }
    ui_touch_init();

    kick_store_load();
    twitch_auth_init();

    int network_ready = (http_init() == 0);
    if (network_ready) {
        vt_thumbs_init();
        vt_decoder_init();

        if (!http_connected()) {
            vt_ui_toast(kick_tr("Sin conexión a Internet", "No Internet connection", "Sem conexão à Internet"),
                        kick_tr("Conéctate a una red Wi-Fi", "Connect to a Wi-Fi network", "Conecte-se a uma rede Wi-Fi"),
                        180);
        } else if (twitch_auth_is_logged_in()) {
            const TwitchAuthUser *u = twitch_auth_get_user();
            if (!u->username[0]) {
                twitch_auth_refresh_profile();
            }
            twitch_api_sync_followed_async();
        }

        list_screen_run();

        vt_thumbs_term();
    } else {
        vt_ui_toast(kick_tr("Error al inicializar red", "Network init error", "Erro ao inicializar rede"),
                    kick_tr("Comprueba el estado de red", "Check network status", "Verifique o status da rede"),
                    240);
    }

    http_shutdown();
    ui_touch_term();
    vt_ui_term();
    sceKernelExitProcess(0);
    return 0;
}
