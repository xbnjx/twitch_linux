/* Kick Vita — Fullscreen video player implementation */
#include "ui/player_screen.h"
#include "app.h"
#include "log.h"
#include "store.h"
#include "media/vita_decoder.h"
#include "ui/player_quality_switch.h"
#include "ui/touch.h"
#include "ui/ui.h"
#include "ui/strings.h"
#include "twitch/twitch_api.h"
#include "twitch/twitch_auth.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <psp2/ctrl.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <psp2/kernel/processmgr.h>

int vt_sdl_mouse_moved(void);
int vt_sdl_is_fullscreen(void);
void vt_sdl_set_fullscreen(int enable);

typedef struct {
    int xbx, xbw;
    int fsx, fsw;
    int qbx, qbw;
    int fbx, fbw;
} TopBarLayout;

static TopBarLayout calc_top_bar_layout(void) {
    TopBarLayout l;
    const char *exit_txt = kick_tr("Salir", "Exit", "Sair");
    int etw = vt_ui_text_width(0.85f, exit_txt);
    l.xbw = etw + 28;
    if (l.xbw < 72) l.xbw = 72;
    l.xbx = VT_SCREEN_W - 14 - l.xbw;

    l.fsw = 42;
    l.fsx = l.xbx - 10 - l.fsw;

    l.qbw = 92;
    l.qbx = l.fsx - 10 - l.qbw;

    l.fbw = 145;
    l.fbx = l.qbx - 10 - l.fbw;
    return l;
}

static void draw_play_icon_centered(int bx, int by, int bw, int bh, unsigned int col) {
    int cx = bx + bw / 2;
    int cy = by + bh / 2;
    /* Draw crisp triangle pointing right */
    for (int dx = -8; dx <= 10; dx++) {
        int half_h = (10 - dx) * 11 / 18;
        if (half_h < 1) half_h = 1;
        vita2d_draw_rectangle((float)(cx + dx), (float)(cy - half_h), 1.0f, (float)(half_h * 2), col);
    }
}

static void draw_pause_icon_centered(int bx, int by, int bw, int bh, unsigned int col) {
    int cx = bx + bw / 2;
    int cy = by + bh / 2;
    vita2d_draw_rectangle((float)(cx - 10), (float)(cy - 12), 7.0f, 24.0f, col);
    vita2d_draw_rectangle((float)(cx + 3), (float)(cy - 12), 7.0f, 24.0f, col);
}

static void draw_reload_icon_centered(int bx, int by, int bw, int bh, unsigned int col) {
    int cx = bx + bw / 2;
    int cy = by + bh / 2;
    /* Clean circular reload ring + arrowhead */
    vita2d_draw_fill_circle((float)cx, (float)cy, 13.0f, col);
    vita2d_draw_fill_circle((float)cx, (float)cy, 8.5f, RGBA8(10, 14, 20, 255));
    /* Gap at top-right */
    vita2d_draw_rectangle((float)(cx + 2), (float)(cy - 14), 12.0f, 10.0f, RGBA8(10, 14, 20, 255));
    /* Arrowhead pointing down-right */
    vita2d_draw_rectangle((float)(cx + 6), (float)(cy - 12), 7.0f, 7.0f, col);
}

#define HUD_TIMEOUT_US (4000ULL * 1000ULL)
#define MAX_VOD_DURATION_MS 172799000ULL /* 47h 59m 59s */

typedef struct {
    const KickStream *stream;
    int quality;
    int volume;
    int start_paused;
    uint64_t start_position_ms;
    volatile int *cancel;
    PlayerSource *source;
    VtDecoderPlayer **player;
    int result;
} OpenTask;

typedef struct {
    VtDecoderPlayer *player;
    uint64_t target_ms;
    int result;
} SeekTask;

static int open_task_fn(void *arg) {
    OpenTask *t = arg;
    t->result = open_source_blocking(t->stream, t->quality, t->volume,
                                     t->start_paused, t->start_position_ms,
                                     t->cancel, t->source, t->player);
    return t->result;
}

static int seek_task_fn(void *arg) {
    SeekTask *t = arg;
    t->result = vt_decoder_seek(t->player, t->target_ms);
    return t->result;
}

static void format_time_ms(uint64_t ms, char *out, size_t cap) {
    unsigned total_s = (unsigned)(ms / 1000);
    unsigned h = total_s / 3600;
    unsigned m = (total_s % 3600) / 60;
    unsigned s = total_s % 60;
    if (h > 0) {
        snprintf(out, cap, "%02u:%02u:%02u", h, m, s);
    } else {
        snprintf(out, cap, "%02u:%02u", m, s);
    }
}

void player_screen_run(const KickStream *stream) {
    if (!stream) return;

    /* Enforce 47h:59m:59s VOD limit */
    if (!stream->is_live && !stream->is_clip && stream->duration_ms > MAX_VOD_DURATION_MS) {
        vt_ui_toast(kick_tr("No se puede reproducir este VOD porque supera el limite del reproductor",
                            "Cannot play this VOD because it exceeds the player limit",
                            "Nao e possivel reproduzir este VOD pois excede o limite do player"),
                    stream->username, 120);
        return;
    }

    /* Add to history */
    kick_store_history_add(stream);

    volatile int cancel = 0;
    PlayerSource sources[2] = {0};
    int current_source_idx = 0;
    VtDecoderPlayer *player = NULL;

    int current_quality = kick_store_get_quality();
    if (current_quality <= 0 || (current_quality != 1080 && current_quality != 720 && current_quality != 480 && current_quality != 360 && current_quality != 240 && current_quality != 144)) {
        current_quality = 360;
    }

    int volume = 100;

    OpenTask task = {
        .stream = stream,
        .quality = current_quality,
        .volume = volume,
        .start_paused = 0,
        .start_position_ms = 0,
        .cancel = &cancel,
        .source = &sources[current_source_idx],
        .player = &player,
        .result = -1
    };

    vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), open_task_fn, &task, &cancel);
    if (cancel || !player || task.result < 0) {
        if (!cancel) {
            vt_ui_toast("No se pudo reproducir el contenido", stream->username, 90);
        }
        player_source_term(&sources[current_source_idx]);
        return;
    }

    /* Re-verify VOD duration from playlist/container in case API duration was 0 */
    if (!stream->is_live && !stream->is_clip) {
        VtDecoderPlayerStatus init_st = {0};
        vt_decoder_get_status(player, &init_st);
        uint64_t check_dur = stream->duration_ms > 0 ? stream->duration_ms : init_st.duration_ms;
        if (check_dur > MAX_VOD_DURATION_MS) {
            vt_decoder_destroy(player);
            player = NULL;
            player_source_term(&sources[current_source_idx]);
            vt_ui_toast(kick_tr("No se puede reproducir este VOD porque supera el limite del reproductor",
                                "Cannot play this VOD because it exceeds the player limit",
                                "Nao e possivel reproduzir este VOD pois excede o limite do player"),
                        stream->username, 120);
            return;
        }
    }

    int hud_visible = 1;
    uint64_t last_hud_active_us = sceKernelGetProcessTimeWide();
    SceCtrlData old_pad = {0};
    int paused = 0;
    const char *follow_slug = stream->channel_slug[0] ? stream->channel_slug : stream->username;
    int is_following = kick_auth_is_logged_in() ? kick_api_is_channel_followed(follow_slug) : 0;

    /* Check if viewing own channel/stream */
    const KickAuthUser *me = kick_auth_get_user();
    int is_me = 0;
    if (me && me->username[0]) {
        if (strcasecmp(me->username, stream->channel_slug) == 0 ||
            strcasecmp(me->username, stream->username) == 0) {
            is_me = 1;
        }
    }

    /* Scrubber state for 1:1 finger tracking (commits seek only on true finger release) */
    int is_scrubbing = 0;
    int scrub_releasing = 0;
    uint64_t scrub_release_us = 0;
    uint64_t scrub_preview_ms = 0;

    int quality_menu_open = 0;
    static const int q_values[] = { 1080, 720, 480, 360, 240, 144 };
    #define QUALITY_OPTION_COUNT 6
    int quality_sel = 1;
    for (int i = 0; i < QUALITY_OPTION_COUNT; i++) {
        if (q_values[i] == current_quality) { quality_sel = i; break; }
    }

    while (1) {
        /* Prevent sleep during playback */
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);

        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);
        UiTouchEvent ev;
        unsigned int ev_flags = ui_touch_poll(&ev);

        unsigned int pressed = pad.buttons & ~old_pad.buttons;
        old_pad = pad;

        uint64_t now_us = sceKernelGetProcessTimeWide();

        /* Show HUD automatically when cursor moves */
        if (vt_sdl_mouse_moved() && !quality_menu_open) {
            hud_visible = 1;
            last_hud_active_us = now_us;
        }

        TopBarLayout tbl = calc_top_bar_layout();

        VtDecoderPlayerStatus status = {0};
        if (player) {
            vt_decoder_get_status(player, &status);
        }
        uint64_t dur_ms = stream->duration_ms > 0 ? stream->duration_ms : status.duration_ms;

        /* 1. Touch Events Handling */
        if (quality_menu_open) {
            if (ev_flags & UI_TOUCH_EVENT_UP) {
                last_hud_active_us = now_us;
                int mw = 440, mh = 55 + QUALITY_OPTION_COUNT * 44 + 15;
                int mx = (VT_SCREEN_W - mw) / 2;
                int my = (VT_SCREEN_H - mh) / 2;
                if (ev.x >= mx && ev.x <= mx + mw && ev.y >= my + 55 && ev.y <= my + 55 + QUALITY_OPTION_COUNT * 44) {
                    int clicked_sel = (ev.y - (my + 55)) / 44;
                    if (clicked_sel >= 0 && clicked_sel < QUALITY_OPTION_COUNT) {
                        quality_sel = clicked_sel;
                        pressed |= SCE_CTRL_CROSS;
                    }
                } else if (ev.x < mx || ev.x > mx + mw || ev.y < my || ev.y > my + mh) {
                    quality_menu_open = 0;
                }
            }
        } else {
            int sb_track_x = 200;
            int sb_track_w = VT_SCREEN_W - 25 - sb_track_x;
            if (sb_track_w < 100) sb_track_w = 100;

            if (ev_flags & UI_TOUCH_EVENT_DOWN) {
                /* Seekbar drag start (for VOD / Clips, only when HUD is visible) */
                if (hud_visible && !stream->is_live && dur_ms > 0 &&
                    ev.y >= VT_SCREEN_H - 56 && ev.y <= VT_SCREEN_H &&
                    ev.x >= sb_track_x - 15 && ev.x <= sb_track_x + sb_track_w + 15) {
                    is_scrubbing = 1;
                    scrub_releasing = 0;
                    int rel_x = ev.x - sb_track_x;
                    if (rel_x < 0) rel_x = 0;
                    if (rel_x > sb_track_w) rel_x = sb_track_w;
                    scrub_preview_ms = (uint64_t)rel_x * dur_ms / (uint64_t)sb_track_w;
                    hud_visible = 1;
                    last_hud_active_us = now_us;
                }
            }
            else if (ev_flags & (UI_TOUCH_EVENT_MOVE | UI_TOUCH_EVENT_HOLD)) {
                if (is_scrubbing && dur_ms > 0) {
                    scrub_releasing = 0;
                    int rel_x = ev.x - sb_track_x;
                    if (rel_x < 0) rel_x = 0;
                    if (rel_x > sb_track_w) rel_x = sb_track_w;
                    scrub_preview_ms = (uint64_t)rel_x * dur_ms / (uint64_t)sb_track_w;
                    hud_visible = 1;
                    last_hud_active_us = now_us;
                }
            }
            else if (ev_flags & UI_TOUCH_EVENT_UP) {
                if (is_scrubbing && dur_ms > 0) {
                    int rel_x = ev.x - sb_track_x;
                    if (rel_x < 0) rel_x = 0;
                    if (rel_x > sb_track_w) rel_x = sb_track_w;
                    scrub_preview_ms = (uint64_t)rel_x * dur_ms / (uint64_t)sb_track_w;
                    scrub_releasing = 1;
                    scrub_release_us = now_us - 100000ULL;
                    hud_visible = 1;
                    last_hud_active_us = now_us;
                }
            }

            /* Commit seek only after the finger has genuinely been lifted */
            int finished_scrub = 0;
            if (is_scrubbing && scrub_releasing && dur_ms > 0 &&
                (now_us - scrub_release_us >= 85000ULL)) {
                uint64_t seek_target = scrub_preview_ms;
                if (!stream->is_clip && sources[current_source_idx].is_hls) {
                    seek_target = vt_hls_segment_start_ms(&sources[current_source_idx].hls_video, seek_target);
                }
                if (dur_ms > 0 && seek_target > dur_ms) seek_target = dur_ms;
                is_scrubbing = 0;
                scrub_releasing = 0;
                finished_scrub = 1;
                SeekTask stask = { .player = player, .target_ms = seek_target, .result = -1 };
                vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), seek_task_fn, &stask, &cancel);
                ui_touch_reset();
                if (cancel) break;
                last_hud_active_us = sceKernelGetProcessTimeWide();
            }

            if ((ev_flags & UI_TOUCH_EVENT_UP) && !is_scrubbing && !finished_scrub) {
                last_hud_active_us = now_us;

                if (hud_visible) {
                    /* Exit button */
                    if (ev.x >= tbl.xbx && ev.x <= tbl.xbx + tbl.xbw && ev.y >= 0 && ev.y <= 60) {
                        break;
                    }
                    /* Fullscreen button */
                    else if (ev.x >= tbl.fsx && ev.x <= tbl.fsx + tbl.fsw && ev.y >= 0 && ev.y <= 60) {
                        vt_sdl_set_fullscreen(!vt_sdl_is_fullscreen());
                    }
                    /* Follow / Unfollow button - only if not own channel */
                    else if (!is_me && ev.x >= tbl.fbx && ev.x <= tbl.fbx + tbl.fbw && ev.y >= 0 && ev.y <= 60) {
                        if (!kick_auth_is_logged_in()) {
                            vt_ui_toast(kick_tr("Inicia sesión para seguir", "Sign in to follow", "Inicie sessão para seguir"), stream->username, 60);
                        } else if (!is_following) {
                            kick_api_follow_channel_async(follow_slug);
                            is_following = 1;
                            vt_ui_toast(kick_tr("Siguiendo a", "Following", "Seguindo"), stream->username, 45);

                            /* Reconnect stream to refresh session state (only for live streams) */
                            if (stream->is_live) {
                                if (player) {
                                    vt_decoder_destroy(player);
                                    player = NULL;
                                }
                                player_source_term(&sources[current_source_idx]);
                                task.quality = current_quality;
                                task.start_position_ms = 0;
                                task.start_paused = 0;
                                task.result = -1;
                                vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), open_task_fn, &task, &cancel);
                                if (cancel || !player || task.result < 0) {
                                    player_source_term(&sources[current_source_idx]);
                                    return;
                                }
                                last_hud_active_us = sceKernelGetProcessTimeWide();
                            }
                        } else {
                            kick_api_unfollow_channel_async(follow_slug);
                            is_following = 0;
                            vt_ui_toast(kick_tr("Dejaste de seguir a", "Unfollowed", "Deixou de seguir"), stream->username, 45);

                            /* Reconnect stream to refresh session state (only for live streams) */
                            if (stream->is_live) {
                                if (player) {
                                    vt_decoder_destroy(player);
                                    player = NULL;
                                }
                                player_source_term(&sources[current_source_idx]);
                                task.quality = current_quality;
                                task.start_position_ms = 0;
                                task.start_paused = 0;
                                task.result = -1;
                                vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), open_task_fn, &task, &cancel);
                                if (cancel || !player || task.result < 0) {
                                    player_source_term(&sources[current_source_idx]);
                                    return;
                                }
                                last_hud_active_us = sceKernelGetProcessTimeWide();
                            }
                        }
                    }
                    /* Quality button */
                    else if (ev.x >= tbl.qbx && ev.x <= tbl.qbx + tbl.qbw && ev.y >= 0 && ev.y <= 60) {
                        quality_menu_open = 1;
                        for (int i = 0; i < QUALITY_OPTION_COUNT; i++) {
                            if (q_values[i] == current_quality) { quality_sel = i; break; }
                        }
                        hud_visible = 1;
                    }
                    /* Live stream touch controls: Play/Pause and Reload buttons */
                    else if (stream->is_live && ev.x >= VT_SCREEN_W / 2 - 114 && ev.x <= VT_SCREEN_W / 2 - 24 && ev.y >= (VT_SCREEN_H - 84) / 2 && ev.y <= (VT_SCREEN_H + 84) / 2) {
                        paused = !paused;
                        vt_decoder_set_paused(player, paused);
                    }
                    else if (stream->is_live && ev.x >= VT_SCREEN_W / 2 + 24 && ev.x <= VT_SCREEN_W / 2 + 114 && ev.y >= (VT_SCREEN_H - 84) / 2 && ev.y <= (VT_SCREEN_H + 84) / 2) {
                        if (player) {
                            vt_decoder_destroy(player);
                            player = NULL;
                        }
                        player_source_term(&sources[current_source_idx]);
                        task.quality = current_quality;
                        task.start_position_ms = 0;
                        task.start_paused = 0;
                        task.result = -1;
                        vt_ui_run_task(kick_tr("Recargando señal...", "Reloading stream...", "Recarregando sinal..."), open_task_fn, &task, &cancel);
                        if (cancel || !player || task.result < 0) {
                            if (!cancel) vt_ui_toast(kick_tr("Error al recargar stream", "Error reloading stream", "Erro ao recarregar stream"), stream->username, 60);
                            player_source_term(&sources[current_source_idx]);
                            return;
                        }
                        last_hud_active_us = sceKernelGetProcessTimeWide();
                        vt_ui_toast(kick_tr("Señal recargada", "Stream reloaded", "Sinal recarregado"), stream->username, 40);
                    }
                    /* VOD / Clip Center play/pause button */
                    else if (!stream->is_live && ev.x >= VT_SCREEN_W / 2 - 45 && ev.x <= VT_SCREEN_W / 2 + 45 && ev.y >= (VT_SCREEN_H - 84) / 2 && ev.y <= (VT_SCREEN_H + 84) / 2) {
                        paused = !paused;
                        vt_decoder_set_paused(player, paused);
                    }
                    /* Seekbar tap */
                    else if (!stream->is_live && ev.y >= VT_SCREEN_H - 56 && ev.y <= VT_SCREEN_H && ev.x >= sb_track_x - 15 && ev.x <= sb_track_x + sb_track_w + 15 && dur_ms > 0) {
                        hud_visible = 1;
                        last_hud_active_us = now_us;
                    }
                    else {
                        hud_visible = !hud_visible;
                    }
                } else {
                    hud_visible = 1;
                }
            }
        }

        /* 2. Physical Buttons Handling */
        if (quality_menu_open) {
            if (pressed & SCE_CTRL_UP) {
                quality_sel = (quality_sel > 0) ? quality_sel - 1 : QUALITY_OPTION_COUNT - 1;
                last_hud_active_us = now_us;
            } else if (pressed & SCE_CTRL_DOWN) {
                quality_sel = (quality_sel < QUALITY_OPTION_COUNT - 1) ? quality_sel + 1 : 0;
                last_hud_active_us = now_us;
            } else if (pressed & (SCE_CTRL_CIRCLE | SCE_CTRL_TRIANGLE)) {
                quality_menu_open = 0;
                last_hud_active_us = now_us;
            } else if (pressed & SCE_CTRL_CROSS) {
                int target_q = (quality_sel >= 0 && quality_sel < QUALITY_OPTION_COUNT) ? q_values[quality_sel] : 360;
                quality_menu_open = 0;
                if (target_q != current_quality) {
                    current_quality = target_q;
                    kick_store_set_quality(current_quality);

                    uint64_t current_pos_ms = 0;
                    if (player) {
                        VtDecoderPlayerStatus cur_st = {0};
                        vt_decoder_get_status(player, &cur_st);
                        current_pos_ms = cur_st.position_ms;
                        if (dur_ms > 0 && current_pos_ms > dur_ms) current_pos_ms = dur_ms;
                        vt_decoder_destroy(player);
                        player = NULL;
                    }
                    player_source_term(&sources[current_source_idx]);
                    memset(&sources[current_source_idx], 0, sizeof(PlayerSource));

                    task.quality = current_quality;
                    task.volume = volume;
                    task.start_paused = paused;
                    task.start_position_ms = stream->is_live ? 0 : current_pos_ms;
                    task.result = -1;

                    char qmsg[64];
                    if (stream->is_live) {
                        snprintf(qmsg, sizeof qmsg, "Reconectando en %dp...", current_quality);
                    } else {
                        snprintf(qmsg, sizeof qmsg, kick_tr("Cambiando a %dp...", "Switching to %dp...", "Mudando para %dp..."), current_quality);
                    }

                    vt_ui_run_task(qmsg, open_task_fn, &task, &cancel);
                    if (cancel || !player || task.result < 0) {
                        if (!cancel) vt_ui_toast(kick_tr("Error al cambiar resolución", "Error changing resolution", "Erro ao mudar resolução"), stream->username, 60);
                        player_source_term(&sources[current_source_idx]);
                        return;
                    }
                    last_hud_active_us = sceKernelGetProcessTimeWide();
                }
            }
        } else {
            if (pressed & SCE_CTRL_CIRCLE) {
                break;
            }

            if (!is_me && (pressed & SCE_CTRL_SQUARE)) {
                hud_visible = 1;
                last_hud_active_us = now_us;
                if (!kick_auth_is_logged_in()) {
                    vt_ui_toast(kick_tr("Inicia sesión para seguir", "Sign in to follow", "Inicie sessão para seguir"), stream->username, 60);
                } else if (!is_following) {
                    kick_api_follow_channel_async(follow_slug);
                    is_following = 1;
                    vt_ui_toast(kick_tr("Siguiendo a", "Following", "Seguindo"), stream->username, 45);

                    /* Reconnect stream to refresh session state (only for live streams) */
                    if (stream->is_live) {
                        if (player) {
                            vt_decoder_destroy(player);
                            player = NULL;
                        }
                        player_source_term(&sources[current_source_idx]);
                        task.quality = current_quality;
                        task.start_position_ms = 0;
                        task.start_paused = 0;
                        task.result = -1;
                        vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), open_task_fn, &task, &cancel);
                        if (cancel || !player || task.result < 0) {
                            player_source_term(&sources[current_source_idx]);
                            return;
                        }
                        last_hud_active_us = sceKernelGetProcessTimeWide();
                    }
                } else {
                    kick_api_unfollow_channel_async(follow_slug);
                    is_following = 0;
                    vt_ui_toast(kick_tr("Dejaste de seguir a", "Unfollowed", "Deixou de seguir"), stream->username, 45);

                    /* Reconnect stream to refresh session state (only for live streams) */
                    if (stream->is_live) {
                        if (player) {
                            vt_decoder_destroy(player);
                            player = NULL;
                        }
                        player_source_term(&sources[current_source_idx]);
                        task.quality = current_quality;
                        task.start_position_ms = 0;
                        task.start_paused = 0;
                        task.result = -1;
                        vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), open_task_fn, &task, &cancel);
                        if (cancel || !player || task.result < 0) {
                            player_source_term(&sources[current_source_idx]);
                            return;
                        }
                        last_hud_active_us = sceKernelGetProcessTimeWide();
                    }
                }
            }

            if (pressed & (SCE_CTRL_CROSS | SCE_CTRL_START)) {
                if (!stream->is_live && status.eof) {
                    paused = 0;
                    vt_decoder_set_paused(player, 0);
                    SeekTask stask = { .player = player, .target_ms = 0, .result = -1 };
                    vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), seek_task_fn, &stask, &cancel);
                    ui_touch_reset();
                    if (cancel) break;
                    last_hud_active_us = sceKernelGetProcessTimeWide();
                } else {
                    paused = !paused;
                    vt_decoder_set_paused(player, paused);
                    last_hud_active_us = now_us;
                }
                hud_visible = 1;
            }

            if (!stream->is_live && (pressed & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT | SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER))) {
                uint64_t cur = status.position_ms;
                if (dur_ms > 0 && cur > dur_ms) cur = dur_ms;
                int64_t new_pos = (int64_t)cur;
                int do_seek = 0;
                if (pressed & SCE_CTRL_LEFT) { new_pos -= (stream->is_clip ? 5000 : 10000); do_seek = 1; }
                else if (pressed & SCE_CTRL_RIGHT) { new_pos += (stream->is_clip ? 5000 : 10000); do_seek = 1; }
                else if (!stream->is_clip && (pressed & SCE_CTRL_LTRIGGER)) { new_pos -= 60000; do_seek = 1; }
                else if (!stream->is_clip && (pressed & SCE_CTRL_RTRIGGER)) { new_pos += 60000; do_seek = 1; }
                if (do_seek) {
                    if (new_pos < 0) new_pos = 0;
                    if (dur_ms > 0 && (uint64_t)new_pos > dur_ms) new_pos = dur_ms;
                    uint64_t seek_target = (uint64_t)new_pos;
                    if (!stream->is_clip && sources[current_source_idx].is_hls) {
                        seek_target = vt_hls_segment_start_ms(&sources[current_source_idx].hls_video, seek_target);
                    }
                    if (dur_ms > 0 && seek_target > dur_ms) seek_target = dur_ms;
                    SeekTask stask = { .player = player, .target_ms = seek_target, .result = -1 };
                    vt_ui_run_task(kick_tr("Cargando...", "Loading...", "Carregando..."), seek_task_fn, &stask, &cancel);
                    ui_touch_reset();
                    if (cancel) break;
                    hud_visible = 1;
                    last_hud_active_us = sceKernelGetProcessTimeWide();
                }
            }

            if ((pressed & SCE_CTRL_SELECT) && stream->is_live) {
                if (player) {
                    vt_decoder_destroy(player);
                    player = NULL;
                }
                player_source_term(&sources[current_source_idx]);
                task.quality = current_quality;
                task.start_position_ms = 0;
                task.start_paused = 0;
                task.result = -1;
                vt_ui_run_task(kick_tr("Recargando señal...", "Reloading stream...", "Recarregando sinal..."), open_task_fn, &task, &cancel);
                if (cancel || !player || task.result < 0) {
                    if (!cancel) vt_ui_toast(kick_tr("Error al recargar stream", "Error reloading stream", "Erro ao recarregar stream"), stream->username, 60);
                    player_source_term(&sources[current_source_idx]);
                    return;
                }
                last_hud_active_us = sceKernelGetProcessTimeWide();
                vt_ui_toast(kick_tr("Señal recargada", "Stream reloaded", "Sinal recarregado"), stream->username, 40);
                hud_visible = 1;
            }

            if (pressed & SCE_CTRL_TRIANGLE) {
                quality_menu_open = 1;
                for (int i = 0; i < QUALITY_OPTION_COUNT; i++) {
                    if (q_values[i] == current_quality) { quality_sel = i; break; }
                }
                hud_visible = 1;
                last_hud_active_us = now_us;
            }
        }

        /* Auto-hide HUD after inactivity */
        if (!quality_menu_open && hud_visible && !paused && !is_scrubbing && (now_us - last_hud_active_us > HUD_TIMEOUT_US)) {
            hud_visible = 0;
        }

        /* 3. Present Video Frame */
        vita2d_start_drawing();
        vita2d_clear_screen();

        if (player) {
            vt_decoder_present(player, 1);
        }

        /* 4. Render Overlay */
        if (quality_menu_open) {
            int mw = 440, mh = 55 + QUALITY_OPTION_COUNT * 44 + 15;
            int mx = (VT_SCREEN_W - mw) / 2;
            int my = (VT_SCREEN_H - mh) / 2;

            vt_ui_rect(0, 0, VT_SCREEN_W, VT_SCREEN_H, RGBA8(0, 0, 0, 180));
            vt_ui_rect(mx, my, mw, mh, VT_COLOR_SURFACE);
            vt_ui_rect(mx, my, 4, mh, VT_COLOR_ACCENT);
            vt_ui_text(mx + 25, my + 20, VT_COLOR_ACCENT, 1.0f,
                       kick_tr("Seleccionar Calidad", "Select Quality", "Selecionar Qualidade"));

            static const char *labels[] = { "1080p", "720p", "480p", "360p", "240p", "144p" };
            for (int i = 0; i < QUALITY_OPTION_COUNT; i++) {
                int row_y = my + 55 + i * 44;
                if (i == quality_sel) {
                    vt_ui_rect(mx + 15, row_y, mw - 30, 38, VT_COLOR_FOCUS);
                    vt_ui_rect(mx + 15, row_y, 3, 38, VT_COLOR_ACCENT);
                }
                unsigned int col = (i == quality_sel) ? VT_COLOR_TEXT : VT_COLOR_MUTED;
                vt_ui_text(mx + 30, row_y + 9, col, 0.90f, labels[i]);
            }
        } else if (hud_visible) {
            /* Top bar */
            vt_ui_rect(0, 0, VT_SCREEN_W, 60, RGBA8(10, 12, 16, 230));
            vt_ui_rect(0, 59, VT_SCREEN_W, 1, VT_COLOR_BORDER);

            /* LIVE badge, CLIP badge, or VOD badge */
            if (stream->is_live) {
                vt_ui_rect(16, 17, 50, 26, VT_COLOR_DANGER);
                vt_ui_text(24, 20, VT_COLOR_TEXT, 0.80f, "LIVE");
            } else if (stream->is_clip) {
                vt_ui_rect(16, 17, 50, 26, VT_COLOR_SURFACE);
                vt_ui_rect(16, 17, 3, 26, RGBA8(160, 110, 255, 255));
                vt_ui_text(22, 20, RGBA8(160, 110, 255, 255), 0.80f, "CLIP");
            } else {
                vt_ui_rect(16, 17, 50, 26, VT_COLOR_SURFACE);
                vt_ui_rect(16, 17, 3, 26, VT_COLOR_ACCENT);
                vt_ui_text(23, 20, VT_COLOR_ACCENT, 0.80f, "VOD");
            }

            /* Exit Button (top right) */
            const char *exit_txt = kick_tr("Salir", "Exit", "Sair");
            int etw = vt_ui_text_width(0.85f, exit_txt);
            int xby = 12, xbh = 36;
            vt_ui_rect(tbl.xbx, xby, tbl.xbw, xbh, VT_COLOR_SURFACE);
            vt_ui_text(tbl.xbx + (tbl.xbw - etw) / 2, xby + 9, VT_COLOR_TEXT, 0.85f, exit_txt);

            /* Fullscreen Button (left of Exit) */
            int fsby = 12, fsbh = 36;
            int is_fs = vt_sdl_is_fullscreen();
            vt_ui_rect(tbl.fsx, fsby, tbl.fsw, fsbh, is_fs ? VT_COLOR_ACCENT : VT_COLOR_SURFACE);
            unsigned int fsc = is_fs ? RGBA8(0, 0, 0, 255) : VT_COLOR_TEXT;
            /* Draw crisp [ ] fullscreen corners */
            int fx = tbl.fsx + (tbl.fsw - 18) / 2;
            int fy = fsby + (fsbh - 14) / 2;
            vt_ui_rect(fx, fy, 6, 2, fsc); vt_ui_rect(fx, fy, 2, 5, fsc);
            vt_ui_rect(fx + 12, fy, 6, 2, fsc); vt_ui_rect(fx + 16, fy, 2, 5, fsc);
            vt_ui_rect(fx, fy + 12, 6, 2, fsc); vt_ui_rect(fx, fy + 9, 2, 5, fsc);
            vt_ui_rect(fx + 12, fy + 12, 6, 2, fsc); vt_ui_rect(fx + 16, fy + 9, 2, 5, fsc);

            /* Quality Selector Button (left of Fullscreen) */
            int qby = 12, qbh = 36;
            vt_ui_rect(tbl.qbx, qby, tbl.qbw, qbh, VT_COLOR_SURFACE);
            char qbtn[32];
            snprintf(qbtn, sizeof qbtn, "%dp", current_quality);
            int qtw = vt_ui_text_width(0.82f, qbtn);
            vt_ui_text(tbl.qbx + (tbl.qbw - qtw) / 2, qby + 9, VT_COLOR_TEXT, 0.82f, qbtn);

            /* Follow Button (hidden if viewing own stream, left of Quality) */
            int fby = 12, fbh = 36;
            if (!is_me) {
                if (is_following) {
                    vt_ui_rect(tbl.fbx, fby, tbl.fbw, fbh, VT_COLOR_SURFACE);
                    vt_ui_rect(tbl.fbx, fby, 3, fbh, VT_COLOR_ACCENT);
                    const char *fol_txt = kick_tr("Siguiendo", "Following", "Seguindo");
                    int ftw = vt_ui_text_width(0.82f, fol_txt);
                    vt_ui_text(tbl.fbx + (tbl.fbw - ftw) / 2, fby + 9, VT_COLOR_ACCENT, 0.82f, fol_txt);
                } else {
                    vt_ui_rect(tbl.fbx, fby, tbl.fbw, fbh, VT_COLOR_ACCENT);
                    const char *fol_txt = kick_tr("Seguir", "Follow", "Seguir");
                    int ftw = vt_ui_text_width(0.85f, fol_txt);
                    vt_ui_text(tbl.fbx + (tbl.fbw - ftw) / 2, fby + 9, RGBA8(0, 0, 0, 255), 0.85f, fol_txt);
                }
            }

            /* Stream title & channel (clipped cleanly to avoid overlapping buttons) */
            int avail_title_w = (is_me ? tbl.qbx : tbl.fbx) - 76 - 12;
            if (avail_title_w < 180) avail_title_w = 180;
            const char *title = stream->session_title[0] ? stream->session_title : stream->username;
            vt_ui_text_clipped(76, 10, VT_COLOR_TEXT, 0.95f, avail_title_w, title);

            char subline[128];
            char qname[32];
            if (current_quality == 1080) snprintf(qname, sizeof qname, "1080p");
            else if (current_quality == 720) snprintf(qname, sizeof qname, "720p");
            else snprintf(qname, sizeof qname, "%dp", current_quality);
            snprintf(subline, sizeof subline, "%s  •  %s", stream->username, qname);
            vt_ui_text_clipped(76, 34, VT_COLOR_ACCENT, 0.78f, avail_title_w, subline);

            /* Live stream on-screen touch buttons: Play/Pause (START) and Reload (SELECT) */
            if (stream->is_live) {
                int btn_w = 90, btn_h = 84;
                int p_x = VT_SCREEN_W / 2 - btn_w - 24;
                int r_x = VT_SCREEN_W / 2 + 24;
                int btn_y = (VT_SCREEN_H - btn_h) / 2;

                /* --- Play/Pause Button (START) --- */
                vt_ui_rect(p_x, btn_y, btn_w, btn_h, RGBA8(10, 14, 20, 220));
                vt_ui_rect(p_x, btn_y, btn_w, 2, RGBA8(60, 70, 85, 255));
                vt_ui_rect(p_x, btn_y + btn_h - 2, btn_w, 2, RGBA8(60, 70, 85, 255));
                vt_ui_rect(p_x, btn_y, 2, btn_h, RGBA8(60, 70, 85, 255));
                vt_ui_rect(p_x + btn_w - 2, btn_y, 2, btn_h, RGBA8(60, 70, 85, 255));
                vt_ui_rect(p_x + 2, btn_y + btn_h - 4, btn_w - 4, 3, paused ? VT_COLOR_DANGER : VT_COLOR_ACCENT);

                if (paused) {
                    draw_play_icon_centered(p_x, btn_y, btn_w, btn_h, VT_COLOR_TEXT);
                } else {
                    draw_pause_icon_centered(p_x, btn_y, btn_w, btn_h, VT_COLOR_TEXT);
                }

                /* --- Reload Button --- */
                vt_ui_rect(r_x, btn_y, btn_w, btn_h, RGBA8(10, 14, 20, 220));
                vt_ui_rect(r_x, btn_y, btn_w, 2, RGBA8(60, 70, 85, 255));
                vt_ui_rect(r_x, btn_y + btn_h - 2, btn_w, 2, RGBA8(60, 70, 85, 255));
                vt_ui_rect(r_x, btn_y, 2, btn_h, RGBA8(60, 70, 85, 255));
                vt_ui_rect(r_x + btn_w - 2, btn_y, 2, btn_h, RGBA8(60, 70, 85, 255));
                vt_ui_rect(r_x + 2, btn_y + btn_h - 4, btn_w - 4, 3, VT_COLOR_ACCENT);

                draw_reload_icon_centered(r_x, btn_y, btn_w, btn_h, VT_COLOR_ACCENT);
            } else {
                /* VOD / Clip centered Play/Pause Button (same style as Live) */
                int btn_w = 90, btn_h = 84;
                int p_x = (VT_SCREEN_W - btn_w) / 2;
                int btn_y = (VT_SCREEN_H - btn_h) / 2;

                vt_ui_rect(p_x, btn_y, btn_w, btn_h, RGBA8(10, 14, 20, 220));
                vt_ui_rect(p_x, btn_y, btn_w, 2, RGBA8(60, 70, 85, 255));
                vt_ui_rect(p_x, btn_y + btn_h - 2, btn_w, 2, RGBA8(60, 70, 85, 255));
                vt_ui_rect(p_x, btn_y, 2, btn_h, RGBA8(60, 70, 85, 255));
                vt_ui_rect(p_x + btn_w - 2, btn_y, 2, btn_h, RGBA8(60, 70, 85, 255));
                vt_ui_rect(p_x + 2, btn_y + btn_h - 4, btn_w - 4, 3, paused ? VT_COLOR_DANGER : VT_COLOR_ACCENT);

                if (paused) {
                    draw_play_icon_centered(p_x, btn_y, btn_w, btn_h, VT_COLOR_TEXT);
                } else {
                    draw_pause_icon_centered(p_x, btn_y, btn_w, btn_h, VT_COLOR_TEXT);
                }
            }

            /* Bottom Bar / Seekbar for VOD & Clips (no pause button in timeline) */
            if (!stream->is_live) {
                int bbar_h = 56;
                int bbar_y = VT_SCREEN_H - bbar_h;
                vt_ui_rect(0, bbar_y, VT_SCREEN_W, bbar_h, RGBA8(10, 12, 16, 230));

                /* Time display */
                uint64_t cur_pos = is_scrubbing ? scrub_preview_ms : status.position_ms;
                if (dur_ms > 0 && cur_pos > dur_ms) cur_pos = dur_ms;
                char pos_str[32], dur_str[32], tline[128];
                format_time_ms(cur_pos, pos_str, sizeof pos_str);
                if (dur_ms > 0) {
                    format_time_ms(dur_ms, dur_str, sizeof dur_str);
                    snprintf(tline, sizeof tline, "%s / %s", pos_str, dur_str);
                } else {
                    snprintf(tline, sizeof tline, "%s / --:--", pos_str);
                }
                vt_ui_text(20, bbar_y + 18, VT_COLOR_TEXT, 0.85f, tline);

                /* Seekbar Track */
                int track_x = 200;
                int track_w = VT_SCREEN_W - 25 - track_x;
                if (track_w < 100) track_w = 100;
                int track_y = bbar_y + 24;
                int track_h = 8;
                vt_ui_rect(track_x, track_y, track_w, track_h, RGBA8(50, 55, 65, 255));

                /* Played fill */
                int fill_w = 0;
                if (dur_ms > 0) {
                    fill_w = (int)((uint64_t)track_w * cur_pos / dur_ms);
                    if (fill_w > track_w) fill_w = track_w;
                    if (fill_w < 0) fill_w = 0;
                }
                vt_ui_rect(track_x, track_y, fill_w, track_h, VT_COLOR_ACCENT);

                /* Scrubber Knob (Circle or Rounded Box) */
                int knob_sz = 18;
                int knob_center_x = track_x + fill_w;
                int knob_x = knob_center_x - knob_sz / 2;
                int knob_y = track_y + (track_h - knob_sz) / 2;
                vt_ui_rect(knob_x, knob_y, knob_sz, knob_sz, RGBA8(255, 255, 255, 255));
                vt_ui_rect(knob_x + 3, knob_y + 3, knob_sz - 6, knob_sz - 6, VT_COLOR_ACCENT);

                /* Floating time preview tooltip above knob while scrubbing */
                if (is_scrubbing) {
                    int tip_w = vt_ui_text_width(0.80f, pos_str) + 16;
                    if (tip_w < 74) tip_w = 74;
                    int tip_h = 24;
                    int tip_x = knob_center_x - tip_w / 2;
                    if (tip_x < 10) tip_x = 10;
                    if (tip_x > VT_SCREEN_W - tip_w - 10) tip_x = VT_SCREEN_W - tip_w - 10;
                    int tip_y = track_y - 34;
                    vt_ui_rect(tip_x, tip_y, tip_w, tip_h, RGBA8(10, 12, 16, 245));
                    vt_ui_rect(tip_x, tip_y, 2, tip_h, VT_COLOR_ACCENT);
                    vt_ui_text(tip_x + 8, tip_y + 4, VT_COLOR_ACCENT, 0.80f, pos_str);
                }
            }
        }

        vita2d_end_drawing();
        vita2d_wait_rendering_done();
        vita2d_swap_buffers();

        if (player) {
            vt_decoder_render_complete(player);
        }
    }

    /* Cleanup */
    vt_sdl_set_fullscreen(0);
    if (player) {
        vt_decoder_destroy(player);
        player = NULL;
    }
    player_source_term(&sources[0]);
    player_source_term(&sources[1]);
}
