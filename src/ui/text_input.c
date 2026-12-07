#include "ui/text_input.h"
#include "ui/ui.h"
#include "ui/touch.h"
#include "app.h"
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <vita2d.h>
#include <stdio.h>
#include <string.h>

void vt_sdl_text_input_begin(void);
void vt_sdl_text_input_end(void);
int vt_sdl_text_input_poll(char *out, int out_cap, int *backspace, int *enter, int *escape);

int ui_text_input(const char *title, const char *initial,
                  char *out, size_t out_max) {
    return ui_text_input_ex2(title, initial, out, out_max, NULL, NULL, NULL);
}

int ui_text_input_ex(const char *title, const char *initial,
                     char *out, size_t out_max,
                     UiTextInputBgFn bg_fn, void *bg_arg) {
    return ui_text_input_ex2(title, initial, out, out_max, bg_fn, NULL, bg_arg);
}

int ui_text_input_ex2(const char *title, const char *initial,
                      char *out, size_t out_max,
                      UiTextInputBgFn bg_fn,
                      UiTextInputBgFn post_fn,
                      void *arg) {
    if (!out || out_max == 0) return -1;
    char buf[512] = {0};
    if (initial && initial[0]) {
        snprintf(buf, sizeof(buf), "%s", initial);
    }

    vt_sdl_text_input_begin();
    int result = 0;

    while (1) {
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);

        char chunk[128] = {0};
        int bs = 0, enter = 0, esc = 0;
        int n = vt_sdl_text_input_poll(chunk, sizeof(chunk), &bs, &enter, &esc);
        if (n > 0) {
            size_t cur = strlen(buf);
            size_t add = (size_t)n;
            if (cur + add < sizeof(buf) - 1 && cur + add < out_max - 1) {
                memcpy(buf + cur, chunk, add);
                buf[cur + add] = '\0';
            }
        }
        while (bs > 0) {
            size_t cur = strlen(buf);
            if (cur > 0) buf[cur - 1] = '\0';
            bs--;
        }
        if (esc) {
            result = 0;
            break;
        }
        if (enter) {
            snprintf(out, out_max, "%s", buf);
            result = buf[0] ? 1 : 0;
            break;
        }

        vita2d_start_drawing();
        vita2d_clear_screen();
        if (bg_fn) bg_fn(arg);

        vt_ui_rect(0, 0, VT_SCREEN_W, VT_SCREEN_H, RGBA8(0, 0, 0, 180));
        int bw = 560, bh = 160;
        int bx = (VT_SCREEN_W - bw) / 2;
        int by = (VT_SCREEN_H - bh) / 2;
        vt_ui_rect(bx, by, bw, bh, VT_COLOR_SURFACE);
        vt_ui_rect(bx, by, bw, 3, VT_COLOR_ACCENT);

        vt_ui_text(bx + 20, by + 22, VT_COLOR_TEXT, 1.10f, title ? title : "Input");
        vt_ui_rect(bx + 20, by + 64, bw - 40, 40, VT_COLOR_BG);
        vt_ui_rect(bx + 20, by + 64, bw - 40, 1, VT_COLOR_BORDER);
        vt_ui_text(bx + 30, by + 74, VT_COLOR_TEXT, 1.00f, buf[0] ? buf : "_");
        vt_ui_text(bx + 20, by + 122, VT_COLOR_MUTED, 0.85f, "Enter: Confirm   Esc: Cancel");

        if (post_fn) post_fn(arg);
        vita2d_end_drawing();
        vita2d_wait_rendering_done();
        vita2d_swap_buffers();
        sceKernelDelayThread(16000);
    }

    vt_sdl_text_input_end();
    ui_touch_reset();
    return result;
}
