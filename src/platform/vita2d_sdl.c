#define _GNU_SOURCE
#include <vita2d.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* Minimal SDL2 ABI definitions for dlopen */
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture SDL_Texture;

typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct { uint32_t type; uint32_t timestamp; uint32_t windowID; uint8_t state; uint8_t repeat; uint8_t padding2; uint8_t padding3; struct { int32_t scancode; int32_t sym; uint16_t mod; uint32_t unused; } keysym; } SDL_KeyboardEvent;
typedef struct { uint32_t type; uint32_t timestamp; uint32_t windowID; uint32_t which; uint8_t button; uint8_t state; uint8_t clicks; uint8_t padding1; int32_t x; int32_t y; } SDL_MouseButtonEvent;
typedef struct { uint32_t type; uint32_t timestamp; uint32_t windowID; uint32_t which; uint32_t state; int32_t x; int32_t y; int32_t xrel; int32_t yrel; } SDL_MouseMotionEvent;
typedef struct { uint32_t type; uint32_t timestamp; uint32_t windowID; uint32_t which; int32_t x; int32_t y; uint32_t direction; } SDL_MouseWheelEvent;
typedef struct { uint32_t type; uint32_t timestamp; uint32_t windowID; char text[32]; } SDL_TextInputEvent;
typedef union {
    uint32_t type;
    SDL_KeyboardEvent key;
    SDL_MouseButtonEvent button;
    SDL_MouseMotionEvent motion;
    SDL_MouseWheelEvent wheel;
    SDL_TextInputEvent text;
    uint8_t padding[56];
} SDL_Event;

#define SDL_INIT_VIDEO          0x00000020u
#define SDL_INIT_AUDIO          0x00000010u
#define SDL_INIT_GAMECONTROLLER 0x00002000u
#define SDL_WINDOWPOS_CENTERED  0x2FFF0000u
#define SDL_WINDOW_RESIZABLE    0x00000020u
#define SDL_WINDOW_FULLSCREEN_DESKTOP 0x00001001u
#define SDL_RENDERER_ACCELERATED  0x00000002u
#define SDL_RENDERER_PRESENTVSYNC 0x00000004u
#define SDL_PIXELFORMAT_ABGR8888  0x16762004u /* RGBA8888 in little-endian memory */
#define SDL_TEXTUREACCESS_STREAMING 1
#define SDL_TEXTUREACCESS_STATIC    0
#define SDL_BLENDMODE_BLEND         1

#define SDL_QUIT           0x100
#define SDL_KEYDOWN        0x300
#define SDL_KEYUP          0x301
#define SDL_TEXTINPUT      0x303
#define SDL_MOUSEMOTION    0x400
#define SDL_MOUSEBUTTONDOWN 0x401
#define SDL_MOUSEBUTTONUP   0x402
#define SDL_MOUSEWHEEL     0x403

#define SDLK_RETURN    13
#define SDLK_ESCAPE    27
#define SDLK_BACKSPACE 8
#define SDLK_TAB       9
#define SDLK_SPACE     32
#define SDLK_RIGHT     (1<<30 | 79)
#define SDLK_LEFT      (1<<30 | 80)
#define SDLK_DOWN      (1<<30 | 81)
#define SDLK_UP        (1<<30 | 82)
#define SDLK_PAGEUP    (1<<30 | 75)
#define SDLK_PAGEDOWN  (1<<30 | 78)
#define SDLK_F1        (1<<30 | 58)
#define SDLK_F2        (1<<30 | 59)
#define SDLK_F11       (1<<30 | 68)

static void *s_sdl_lib = NULL;
static int (*pSDL_Init)(uint32_t flags);
static void (*pSDL_Quit)(void);
static SDL_Window *(*pSDL_CreateWindow)(const char *title, int x, int y, int w, int h, uint32_t flags);
static void (*pSDL_DestroyWindow)(SDL_Window *window);
static void (*pSDL_GetWindowSize)(SDL_Window *window, int *w, int *h);
static void (*pSDL_SetWindowFullscreen)(SDL_Window *window, uint32_t flags);
static void *(*pSDL_CreateRGBSurfaceFrom)(void *pixels, int width, int height, int depth, int pitch,
                                          uint32_t Rmask, uint32_t Gmask, uint32_t Bmask, uint32_t Amask);
static void (*pSDL_FreeSurface)(void *surface);
static void (*pSDL_SetWindowIcon)(SDL_Window *window, void *icon);
static uint32_t (*pSDL_GetWindowFlags)(SDL_Window *window);
static SDL_Renderer *(*pSDL_CreateRenderer)(SDL_Window *window, int index, uint32_t flags);
static void (*pSDL_DestroyRenderer)(SDL_Renderer *renderer);
static int (*pSDL_RenderSetLogicalSize)(SDL_Renderer *renderer, int w, int h);
static int (*pSDL_SetRenderDrawBlendMode)(SDL_Renderer *renderer, int blendMode);
static int (*pSDL_SetRenderDrawColor)(SDL_Renderer *renderer, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
static int (*pSDL_RenderClear)(SDL_Renderer *renderer);
static int (*pSDL_RenderFillRect)(SDL_Renderer *renderer, const SDL_Rect *rect);
static int (*pSDL_RenderDrawLine)(SDL_Renderer *renderer, int x1, int y1, int x2, int y2);
static void (*pSDL_RenderPresent)(SDL_Renderer *renderer);
static int (*pSDL_SetHint)(const char *name, const char *value);
static int (*pSDL_RenderSetClipRect)(SDL_Renderer *renderer, const SDL_Rect *rect);
static SDL_Texture *(*pSDL_CreateTexture)(SDL_Renderer *renderer, uint32_t format, int access, int w, int h);
static void (*pSDL_DestroyTexture)(SDL_Texture *texture);
static int (*pSDL_UpdateTexture)(SDL_Texture *texture, const SDL_Rect *rect, const void *pixels, int pitch);
static int (*pSDL_SetTextureBlendMode)(SDL_Texture *texture, int blendMode);
static int (*pSDL_SetTextureColorMod)(SDL_Texture *texture, uint8_t r, uint8_t g, uint8_t b);
static int (*pSDL_SetTextureAlphaMod)(SDL_Texture *texture, uint8_t alpha);
static int (*pSDL_RenderCopy)(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Rect *srcrect, const SDL_Rect *dstrect);
static int (*pSDL_PollEvent)(SDL_Event *event);
static void (*pSDL_StartTextInput)(void);
static void (*pSDL_StopTextInput)(void);

static SDL_Window *s_win = NULL;
static SDL_Renderer *s_ren = NULL;
static int s_screen_w = 1280;
static int s_screen_h = 720;
static uint32_t s_clear_color = 0xFF100E0Eu;
static int s_clip_enabled = 0;
static SDL_Rect s_clip_rect = {0, 0, 1280, 720};

int vt_sdl_screen_w(void) { return s_screen_w; }
int vt_sdl_screen_h(void) { return s_screen_h; }

static uint32_t s_buttons = 0;
static int s_mouse_down = 0;
static int s_mouse_x = 0;
static int s_mouse_y = 0;
static int s_mouse_moved = 0;
static int s_wheel_delta = 0;

int vt_sdl_wheel_delta(void) {
    int d = s_wheel_delta;
    s_wheel_delta = 0;
    return d;
}

int vt_sdl_mouse_moved(void) {
    int m = s_mouse_moved;
    s_mouse_moved = 0;
    return m;
}

int vt_sdl_is_fullscreen(void) {
    if (!s_win || !pSDL_GetWindowFlags) return 0;
    return (pSDL_GetWindowFlags(s_win) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
}

void vt_sdl_set_fullscreen(int enable) {
    if (!s_win || !pSDL_SetWindowFullscreen) return;
    pSDL_SetWindowFullscreen(s_win, enable ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (pSDL_GetWindowSize) pSDL_GetWindowSize(s_win, &s_screen_w, &s_screen_h);
}

/* Text input ring buffer for text_input.c */
static char s_text_buf[256];
static int s_text_len = 0;
static int s_text_backspace = 0;
static int s_text_enter = 0;
static int s_text_escape = 0;

void vt_sdl_text_input_begin(void) {
    s_text_len = 0;
    s_text_buf[0] = '\0';
    s_text_backspace = 0;
    s_text_enter = 0;
    s_text_escape = 0;
    if (pSDL_StartTextInput) pSDL_StartTextInput();
}

void vt_sdl_text_input_end(void) {
    if (pSDL_StopTextInput) pSDL_StopTextInput();
}

int vt_sdl_text_input_poll(char *out, int out_cap, int *backspace, int *enter, int *escape) {
    if (backspace) { *backspace = s_text_backspace; s_text_backspace = 0; }
    if (enter) { *enter = s_text_enter; s_text_enter = 0; }
    if (escape) { *escape = s_text_escape; s_text_escape = 0; }
    if (s_text_len > 0 && out && out_cap > 1) {
        int n = s_text_len < out_cap - 1 ? s_text_len : out_cap - 1;
        memcpy(out, s_text_buf, n);
        out[n] = '\0';
        s_text_len = 0;
        return n;
    }
    return 0;
}

static void handle_key(int32_t sym, int down) {
    if (sym == SDLK_F11) {
        if (down && s_win && pSDL_GetWindowFlags && pSDL_SetWindowFullscreen) {
            uint32_t f = pSDL_GetWindowFlags(s_win);
            pSDL_SetWindowFullscreen(s_win, (f & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
            if (pSDL_GetWindowSize) pSDL_GetWindowSize(s_win, &s_screen_w, &s_screen_h);
        }
        return;
    }

    if (down) {
        if (sym == SDLK_BACKSPACE) s_text_backspace++;
        else if (sym == SDLK_RETURN || sym == ((1<<30) | 88) /* SDLK_KP_ENTER */) s_text_enter = 1;
        else if (sym == SDLK_ESCAPE) s_text_escape = 1;
    }
}

static void pump_events(void) {
    if (!pSDL_PollEvent) return;
    if (s_win && pSDL_GetWindowSize) {
        pSDL_GetWindowSize(s_win, &s_screen_w, &s_screen_h);
    }
    SDL_Event ev;
    while (pSDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_QUIT:
                exit(0);
                break;
            case 0x200: /* SDL_WINDOWEVENT */
                if (s_win && pSDL_GetWindowSize) {
                    pSDL_GetWindowSize(s_win, &s_screen_w, &s_screen_h);
                }
                break;
            case SDL_KEYDOWN:
                handle_key(ev.key.keysym.sym, 1);
                break;
            case SDL_KEYUP:
                handle_key(ev.key.keysym.sym, 0);
                break;
            case SDL_TEXTINPUT: {
                int len = (int)strlen(ev.text.text);
                if (s_text_len + len < (int)sizeof(s_text_buf) - 1) {
                    memcpy(s_text_buf + s_text_len, ev.text.text, len);
                    s_text_len += len;
                    s_text_buf[s_text_len] = '\0';
                }
                break;
            }
            case SDL_MOUSEBUTTONDOWN:
                if (ev.button.button == 1) {
                    s_mouse_down = 1;
                    s_mouse_x = ev.button.x;
                    s_mouse_y = ev.button.y;
                }
                break;
            case SDL_MOUSEBUTTONUP:
                if (ev.button.button == 1) {
                    s_mouse_down = 0;
                    s_mouse_x = ev.button.x;
                    s_mouse_y = ev.button.y;
                }
                break;
            case SDL_MOUSEMOTION:
                if (ev.motion.x != s_mouse_x || ev.motion.y != s_mouse_y) {
                    s_mouse_moved = 1;
                }
                s_mouse_x = ev.motion.x;
                s_mouse_y = ev.motion.y;
                break;
            case SDL_MOUSEWHEEL:
                if (ev.wheel.y > 0) s_wheel_delta -= 1;
                else if (ev.wheel.y < 0) s_wheel_delta += 1;
                break;
            default:
                break;
        }
    }
}

int sceCtrlPeekBufferPositive(int port, SceCtrlData *pad_data, int count) {
    (void)port; (void)count;
    pump_events();
    if (!pad_data) return -1;
    memset(pad_data, 0, sizeof(*pad_data));
    pad_data->buttons = s_buttons;
    pad_data->lx = 128; pad_data->ly = 128;
    pad_data->rx = 128; pad_data->ry = 128;
    return 1;
}

int sceTouchSetSamplingState(int port, int state) {
    (void)port; (void)state;
    return 0;
}

int sceTouchGetPanelInfo(int port, SceTouchPanelInfo *pPanelInfo) {
    (void)port;
    if (!pPanelInfo) return -1;
    memset(pPanelInfo, 0, sizeof(*pPanelInfo));
    pPanelInfo->minAaX = 0; pPanelInfo->maxAaX = (SceInt16)(s_screen_w - 1);
    pPanelInfo->minAaY = 0; pPanelInfo->maxAaY = (SceInt16)(s_screen_h - 1);
    pPanelInfo->minDispX = 0; pPanelInfo->maxDispX = (SceInt16)(s_screen_w - 1);
    pPanelInfo->minDispY = 0; pPanelInfo->maxDispY = (SceInt16)(s_screen_h - 1);
    pPanelInfo->minForce = 1; pPanelInfo->maxForce = 255;
    return 0;
}

int sceTouchPeek(int port, SceTouchData *pData, SceUInt32 nBufs) {
    (void)port; (void)nBufs;
    if (!pData) return -1;
    memset(pData, 0, sizeof(*pData));
    if (s_mouse_down) {
        pData->reportNum = 1;
        pData->report[0].id = 0;
        pData->report[0].force = 128;
        pData->report[0].x = (SceUInt16)(s_mouse_x < 0 ? 0 : (s_mouse_x >= s_screen_w ? s_screen_w - 1 : s_mouse_x));
        pData->report[0].y = (SceUInt16)(s_mouse_y < 0 ? 0 : (s_mouse_y >= s_screen_h ? s_screen_h - 1 : s_mouse_y));
    }
    return 1;
}

struct vita2d_texture {
    SDL_Texture *tex;
    uint32_t *pixels;
    unsigned int w;
    unsigned int h;
    unsigned int stride;
    int dirty;
};

int vita2d_init(void) {
    s_sdl_lib = dlopen("libSDL2-2.0.so.0", RTLD_LAZY);
    if (!s_sdl_lib) return -1;

    #define LOAD_SYM(name) p##name = dlsym(s_sdl_lib, #name); if (!p##name) return -1
    LOAD_SYM(SDL_Init);
    LOAD_SYM(SDL_Quit);
    LOAD_SYM(SDL_CreateWindow);
    LOAD_SYM(SDL_DestroyWindow);
    LOAD_SYM(SDL_GetWindowSize);
    LOAD_SYM(SDL_SetWindowFullscreen);
    LOAD_SYM(SDL_GetWindowFlags);
    LOAD_SYM(SDL_CreateRenderer);
    LOAD_SYM(SDL_DestroyRenderer);
    LOAD_SYM(SDL_RenderSetLogicalSize);
    LOAD_SYM(SDL_SetRenderDrawBlendMode);
    LOAD_SYM(SDL_SetRenderDrawColor);
    LOAD_SYM(SDL_RenderClear);
    LOAD_SYM(SDL_RenderFillRect);
    LOAD_SYM(SDL_RenderDrawLine);
    LOAD_SYM(SDL_RenderPresent);
    pSDL_SetHint = dlsym(s_sdl_lib, "SDL_SetHint");
    if (pSDL_SetHint) pSDL_SetHint("SDL_RENDER_SCALE_QUALITY", "1");
    LOAD_SYM(SDL_RenderSetClipRect);
    LOAD_SYM(SDL_CreateTexture);
    LOAD_SYM(SDL_DestroyTexture);
    LOAD_SYM(SDL_UpdateTexture);
    LOAD_SYM(SDL_SetTextureBlendMode);
    LOAD_SYM(SDL_SetTextureColorMod);
    LOAD_SYM(SDL_SetTextureAlphaMod);
    LOAD_SYM(SDL_RenderCopy);
    LOAD_SYM(SDL_PollEvent);
    LOAD_SYM(SDL_StartTextInput);
    LOAD_SYM(SDL_StopTextInput);
    #undef LOAD_SYM
    pSDL_CreateRGBSurfaceFrom = dlsym(s_sdl_lib, "SDL_CreateRGBSurfaceFrom");
    pSDL_FreeSurface = dlsym(s_sdl_lib, "SDL_FreeSurface");
    pSDL_SetWindowIcon = dlsym(s_sdl_lib, "SDL_SetWindowIcon");

    if (pSDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0) return -1;
    s_win = pSDL_CreateWindow("Twitch Linux", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              1280, 720, SDL_WINDOW_RESIZABLE);
    if (!s_win) return -1;
    pSDL_GetWindowSize(s_win, &s_screen_w, &s_screen_h);
    s_ren = pSDL_CreateRenderer(s_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!s_ren) s_ren = pSDL_CreateRenderer(s_win, -1, 0);
    if (!s_ren) return -1;
    pSDL_SetRenderDrawBlendMode(s_ren, SDL_BLENDMODE_BLEND);

    if (pSDL_CreateRGBSurfaceFrom && pSDL_FreeSurface && pSDL_SetWindowIcon) {
        vita2d_texture *ico = vita2d_load_PNG_file("twitch-linux.png");
        if (ico && ico->pixels) {
            void *surf = pSDL_CreateRGBSurfaceFrom(ico->pixels, (int)ico->w, (int)ico->h, 32, (int)ico->stride,
                                                   0x000000FFu, 0x0000FF00u, 0x00FF0000u, 0xFF000000u);
            if (surf) {
                pSDL_SetWindowIcon(s_win, surf);
                pSDL_FreeSurface(surf);
            }
            vita2d_free_texture(ico);
        }
    }
    return 1;
}

void vita2d_fini(void) {
    if (s_ren) { pSDL_DestroyRenderer(s_ren); s_ren = NULL; }
    if (s_win) { pSDL_DestroyWindow(s_win); s_win = NULL; }
    if (pSDL_Quit) pSDL_Quit();
    if (s_sdl_lib) { dlclose(s_sdl_lib); s_sdl_lib = NULL; }
}

void vita2d_start_drawing(void) { pump_events(); }
void vita2d_end_drawing(void) {}
void vita2d_wait_rendering_done(void) {}
void vita2d_swap_buffers(void) { if (s_ren) pSDL_RenderPresent(s_ren); }

void vita2d_set_clear_color(uint32_t color) { s_clear_color = color; }

void vita2d_clear_screen(void) {
    if (!s_ren) return;
    pSDL_SetRenderDrawColor(s_ren,
        (s_clear_color >> 0) & 0xFF,
        (s_clear_color >> 8) & 0xFF,
        (s_clear_color >> 16) & 0xFF,
        (s_clear_color >> 24) & 0xFF);
    pSDL_RenderClear(s_ren);
}

void vita2d_enable_clipping(void) {
    s_clip_enabled = 1;
    if (s_ren) pSDL_RenderSetClipRect(s_ren, &s_clip_rect);
}

void vita2d_disable_clipping(void) {
    s_clip_enabled = 0;
    if (s_ren) pSDL_RenderSetClipRect(s_ren, NULL);
}

void vita2d_set_clip_rectangle(int x_min, int y_min, int x_max, int y_max) {
    s_clip_rect.x = x_min;
    s_clip_rect.y = y_min;
    s_clip_rect.w = x_max - x_min;
    s_clip_rect.h = y_max - y_min;
    if (s_clip_enabled && s_ren) pSDL_RenderSetClipRect(s_ren, &s_clip_rect);
}

void vita2d_draw_rectangle(float x, float y, float w, float h, uint32_t color) {
    if (!s_ren) return;
    pSDL_SetRenderDrawColor(s_ren,
        (color >> 0) & 0xFF, (color >> 8) & 0xFF,
        (color >> 16) & 0xFF, (color >> 24) & 0xFF);
    SDL_Rect r = { (int)x, (int)y, (int)w, (int)h };
    pSDL_RenderFillRect(s_ren, &r);
}

void vita2d_draw_line(float x0, float y0, float x1, float y1, uint32_t color) {
    if (!s_ren) return;
    pSDL_SetRenderDrawColor(s_ren,
        (color >> 0) & 0xFF, (color >> 8) & 0xFF,
        (color >> 16) & 0xFF, (color >> 24) & 0xFF);
    pSDL_RenderDrawLine(s_ren, (int)x0, (int)y0, (int)x1, (int)y1);
}

void vita2d_draw_fill_circle(float x, float y, float radius, uint32_t color) {
    if (!s_ren || radius <= 0.0f) return;
    pSDL_SetRenderDrawColor(s_ren,
        (color >> 0) & 0xFF, (color >> 8) & 0xFF,
        (color >> 16) & 0xFF, (color >> 24) & 0xFF);
    int ir = (int)radius;
    for (int dy = -ir; dy <= ir; dy++) {
        int dx = (int)sqrtf((float)(ir * ir - dy * dy));
        pSDL_RenderDrawLine(s_ren, (int)x - dx, (int)y + dy, (int)x + dx, (int)y + dy);
    }
}

vita2d_texture *vita2d_create_empty_texture(unsigned int w, unsigned int h) {
    return vita2d_create_empty_texture_format(w, h, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
}

vita2d_texture *vita2d_create_empty_texture_format(unsigned int w, unsigned int h, SceGxmTextureFormat format) {
    (void)format;
    if (!s_ren || w == 0 || h == 0) return NULL;
    vita2d_texture *t = (vita2d_texture *)calloc(1, sizeof(vita2d_texture));
    if (!t) return NULL;
    t->w = w;
    t->h = h;
    t->stride = w * 4;
    t->pixels = (uint32_t *)calloc((size_t)w * h, 4);
    t->tex = pSDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, (int)w, (int)h);
    if (!t->pixels || !t->tex) {
        vita2d_free_texture(t);
        return NULL;
    }
    pSDL_SetTextureBlendMode(t->tex, SDL_BLENDMODE_BLEND);
    t->dirty = 1;
    return t;
}

void vita2d_free_texture(vita2d_texture *texture) {
    if (!texture) return;
    if (texture->tex) pSDL_DestroyTexture(texture->tex);
    free(texture->pixels);
    free(texture);
}

unsigned int vita2d_texture_get_width(const vita2d_texture *texture) { return texture ? texture->w : 0; }
unsigned int vita2d_texture_get_height(const vita2d_texture *texture) { return texture ? texture->h : 0; }
unsigned int vita2d_texture_get_stride(const vita2d_texture *texture) { return texture ? texture->stride : 0; }
void *vita2d_texture_get_datap(const vita2d_texture *texture) {
    if (!texture) return NULL;
    ((vita2d_texture *)texture)->dirty = 1;
    return texture->pixels;
}

void vita2d_draw_texture_scale(const vita2d_texture *texture, float x, float y, float x_scale, float y_scale) {
    vita2d_draw_texture_tint_scale(texture, x, y, x_scale, y_scale, 0xFFFFFFFFu);
}

void vita2d_draw_texture_tint_scale(const vita2d_texture *texture, float x, float y, float x_scale, float y_scale, uint32_t color) {
    if (!texture || !texture->tex || !s_ren) return;
    vita2d_texture *t = (vita2d_texture *)texture;
    if (t->dirty) {
        pSDL_UpdateTexture(t->tex, NULL, t->pixels, (int)t->stride);
        t->dirty = 0;
    }
    pSDL_SetTextureColorMod(t->tex, (color >> 0) & 0xFF, (color >> 8) & 0xFF, (color >> 16) & 0xFF);
    pSDL_SetTextureAlphaMod(t->tex, (color >> 24) & 0xFF);
    SDL_Rect dst = { (int)x, (int)y, (int)(t->w * x_scale), (int)(t->h * y_scale) };
    pSDL_RenderCopy(s_ren, t->tex, NULL, &dst);
}

/* Real PNG loading via dlopen("libpng16.so.16") */
static void *s_png_lib = NULL;
static void *(*ppng_create_read_struct)(const char *ver, void *err_ptr, void *err_fn, void *warn_fn);
static void *(*ppng_create_info_struct)(void *png_ptr);
static void (*ppng_destroy_read_struct)(void **png_ptr, void **info_ptr, void **end_info_ptr);
static void (*ppng_init_io)(void *png_ptr, FILE *fp);
static void (*ppng_read_png)(void *png_ptr, void *info_ptr, int transforms, void *params);
static unsigned int (*ppng_get_image_width)(void *png_ptr, void *info_ptr);
static unsigned int (*ppng_get_image_height)(void *png_ptr, void *info_ptr);
static unsigned char (*ppng_get_channels)(void *png_ptr, void *info_ptr);
static unsigned char **(*ppng_get_rows)(void *png_ptr, void *info_ptr);

static int ensure_png_init(void) {
    if (s_png_lib) return 1;
    s_png_lib = dlopen("libpng16.so.16", RTLD_LAZY);
    if (!s_png_lib) return 0;
    ppng_create_read_struct = dlsym(s_png_lib, "png_create_read_struct");
    ppng_create_info_struct = dlsym(s_png_lib, "png_create_info_struct");
    ppng_destroy_read_struct = dlsym(s_png_lib, "png_destroy_read_struct");
    ppng_init_io = dlsym(s_png_lib, "png_init_io");
    ppng_read_png = dlsym(s_png_lib, "png_read_png");
    ppng_get_image_width = dlsym(s_png_lib, "png_get_image_width");
    ppng_get_image_height = dlsym(s_png_lib, "png_get_image_height");
    ppng_get_channels = dlsym(s_png_lib, "png_get_channels");
    ppng_get_rows = dlsym(s_png_lib, "png_get_rows");
    return (ppng_create_read_struct && ppng_create_info_struct && ppng_read_png && ppng_get_rows);
}

static FILE *open_asset_file(const char *filename) {
    if (!filename) return NULL;
    const char *rel = filename;
    if (strncmp(filename, "app0:", 5) == 0) rel = filename + 5;
    char path[512];
    const char *env_dir = getenv("TWITCH_ASSET_DIR");
    if (env_dir && env_dir[0]) {
        snprintf(path, sizeof(path), "%s/%s", env_dir, rel);
        FILE *f = fopen(path, "rb");
        if (f) return f;
        snprintf(path, sizeof(path), "%s/icons/%s", env_dir, rel);
        f = fopen(path, "rb");
        if (f) return f;
    }
    const char *dirs[] = { "", "assets/", "assets/icons/", "/usr/share/twitch-linux/assets/", "/usr/share/twitch-linux/assets/icons/", NULL };
    for (int i = 0; dirs[i]; i++) {
        snprintf(path, sizeof(path), "%s%s", dirs[i], rel);
        FILE *f = fopen(path, "rb");
        if (f) return f;
    }
    return NULL;
}

vita2d_texture *vita2d_load_PNG_file(const char *filename) {
    if (!ensure_png_init()) return NULL;
    FILE *fp = open_asset_file(filename);
    if (!fp) return NULL;

    void *png_ptr = ppng_create_read_struct("1.6.0", NULL, NULL, NULL);
    if (!png_ptr) { fclose(fp); return NULL; }
    void *info_ptr = ppng_create_info_struct(png_ptr);
    if (!info_ptr) { ppng_destroy_read_struct(&png_ptr, NULL, NULL); fclose(fp); return NULL; }

    ppng_init_io(png_ptr, fp);
    /* PNG_TRANSFORM_STRIP_16 (0x0001) | PNG_TRANSFORM_PACKING (0x0004) | PNG_TRANSFORM_EXPAND (0x0010) */
    ppng_read_png(png_ptr, info_ptr, 0x0001 | 0x0004 | 0x0010, NULL);

    unsigned int w = ppng_get_image_width(png_ptr, info_ptr);
    unsigned int h = ppng_get_image_height(png_ptr, info_ptr);
    unsigned char ch = ppng_get_channels(png_ptr, info_ptr);
    unsigned char **rows = ppng_get_rows(png_ptr, info_ptr);

    vita2d_texture *tex = vita2d_create_empty_texture(w, h);
    if (tex && rows) {
        uint32_t *dst = (uint32_t *)vita2d_texture_get_datap(tex);
        for (unsigned int y = 0; y < h; y++) {
            unsigned char *src = rows[y];
            for (unsigned int x = 0; x < w; x++) {
                uint8_t r = src[x * ch + 0];
                uint8_t g = (ch >= 3) ? src[x * ch + 1] : r;
                uint8_t b = (ch >= 3) ? src[x * ch + 2] : r;
                uint8_t a = (ch == 4) ? src[x * ch + 3] : ((ch == 2) ? src[x * ch + 1] : 255);
                dst[y * w + x] = ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | r;
            }
        }
    }

    ppng_destroy_read_struct(&png_ptr, &info_ptr, NULL);
    fclose(fp);
    return tex;
}

vita2d_texture *vita2d_load_PNG_buffer(const void *buffer) { (void)buffer; return NULL; }

/* Portable JPEG loading via dlopen("libturbojpeg.so.0") with libjpeg.so.8 fallback */
static void *s_tj_lib = NULL;
static int s_tj_probed = 0;
static void *(*ptjInitDecompress)(void);
static int (*ptjDecompressHeader3)(void *handle, const unsigned char *jpegBuf, unsigned long jpegSize,
                                   int *width, int *height, int *jpegSubsamp, int *jpegColorspace);
static int (*ptjDecompress2)(void *handle, const unsigned char *jpegBuf, unsigned long jpegSize,
                             unsigned char *dstBuf, int width, int pitch, int height, int pixelFormat, int flags);
static int (*ptjDestroy)(void *handle);

static int ensure_tj_init(void) {
    if (s_tj_probed) return (s_tj_lib != NULL);
    s_tj_probed = 1;
    s_tj_lib = dlopen("libturbojpeg.so.0", RTLD_LAZY);
    if (!s_tj_lib) return 0;
    ptjInitDecompress = dlsym(s_tj_lib, "tjInitDecompress");
    ptjDecompressHeader3 = dlsym(s_tj_lib, "tjDecompressHeader3");
    ptjDecompress2 = dlsym(s_tj_lib, "tjDecompress2");
    ptjDestroy = dlsym(s_tj_lib, "tjDestroy");
    if (!ptjInitDecompress || !ptjDecompressHeader3 || !ptjDecompress2 || !ptjDestroy) {
        dlclose(s_tj_lib);
        s_tj_lib = NULL;
        return 0;
    }
    return 1;
}

#if defined(__x86_64__)
struct lj_error_mgr {
    void (*error_exit)(void *cinfo);
    void (*emit_message)(void *cinfo, int msg_level);
    void (*output_message)(void *cinfo);
    void (*format_message)(void *cinfo, char *buffer);
    void (*reset_error_mgr)(void *cinfo);
    int msg_code;
    char msg_parm[80];
    int trace_level;
    long num_warnings;
    const char *const *jpeg_message_table;
    int last_jpeg_message;
    const char *const *addon_message_table;
    int first_addon_message;
    int last_addon_message;
};

static void *s_jpeg_lib = NULL;
static void *(*pjpeg_std_error)(void *err);
static void (*pjpeg_CreateDecompress)(void *cinfo, int version, size_t structsize);
static void (*pjpeg_destroy_decompress)(void *cinfo);
static void (*pjpeg_mem_src)(void *cinfo, const unsigned char *inbuffer, unsigned long insize);
static int (*pjpeg_read_header)(void *cinfo, int require_image);
static int (*pjpeg_start_decompress)(void *cinfo);
static unsigned int (*pjpeg_read_scanlines)(void *cinfo, unsigned char **scanlines, unsigned int max_lines);
static int (*pjpeg_finish_decompress)(void *cinfo);
#endif

vita2d_texture *vita2d_load_JPEG_buffer(const void *buffer, unsigned long buffer_size) {
    if (!buffer || buffer_size == 0) return NULL;

    /* Primary: libturbojpeg.so.0 (100% portable ABI across x86_64 and x86) */
    if (ensure_tj_init()) {
        void *handle = ptjInitDecompress();
        if (!handle) return NULL;
        int w = 0, h = 0, subsamp = 0, colorspace = 0;
        if (ptjDecompressHeader3(handle, (const unsigned char *)buffer, buffer_size,
                                 &w, &h, &subsamp, &colorspace) != 0 ||
            w <= 0 || w > 4096 || h <= 0 || h > 4096) {
            ptjDestroy(handle);
            return NULL;
        }
        vita2d_texture *tex = vita2d_create_empty_texture((unsigned int)w, (unsigned int)h);
        if (tex) {
            unsigned char *dst = (unsigned char *)vita2d_texture_get_datap(tex);
            /* TJPF_RGBA = 7, TJFLAG_FASTDCT = 2048 */
            if (ptjDecompress2(handle, (const unsigned char *)buffer, buffer_size,
                               dst, w, w * 4, h, 7, 2048) != 0) {
                vita2d_free_texture(tex);
                tex = NULL;
            }
        }
        ptjDestroy(handle);
        return tex;
    }

#if defined(__x86_64__)
    if (!s_jpeg_lib) {
        s_jpeg_lib = dlopen("libjpeg.so.8", RTLD_LAZY);
        if (!s_jpeg_lib) return NULL;
        pjpeg_std_error = dlsym(s_jpeg_lib, "jpeg_std_error");
        pjpeg_CreateDecompress = dlsym(s_jpeg_lib, "jpeg_CreateDecompress");
        pjpeg_destroy_decompress = dlsym(s_jpeg_lib, "jpeg_destroy_decompress");
        pjpeg_mem_src = dlsym(s_jpeg_lib, "jpeg_mem_src");
        pjpeg_read_header = dlsym(s_jpeg_lib, "jpeg_read_header");
        pjpeg_start_decompress = dlsym(s_jpeg_lib, "jpeg_start_decompress");
        pjpeg_read_scanlines = dlsym(s_jpeg_lib, "jpeg_read_scanlines");
        pjpeg_finish_decompress = dlsym(s_jpeg_lib, "jpeg_finish_decompress");
        if (!pjpeg_std_error || !pjpeg_CreateDecompress || !pjpeg_mem_src ||
            !pjpeg_read_header || !pjpeg_start_decompress || !pjpeg_read_scanlines) return NULL;
    }

    uint8_t cinfo_buf[1024];
    memset(cinfo_buf, 0, sizeof(cinfo_buf));
    struct lj_error_mgr jerr;
    memset(&jerr, 0, sizeof(jerr));
    *(void **)cinfo_buf = pjpeg_std_error(&jerr);

    pjpeg_CreateDecompress(cinfo_buf, 80 /* JPEG_LIB_VERSION */, 656);
    pjpeg_mem_src(cinfo_buf, (const unsigned char *)buffer, buffer_size);
    if (pjpeg_read_header(cinfo_buf, 1) != 1) {
        pjpeg_destroy_decompress(cinfo_buf);
        return NULL;
    }
    pjpeg_start_decompress(cinfo_buf);

    unsigned int w = *(unsigned int *)(cinfo_buf + 136);
    unsigned int h = *(unsigned int *)(cinfo_buf + 140);
    int ch = *(int *)(cinfo_buf + 148);
    if (w == 0 || w > 4096 || h == 0 || h > 4096 || (ch != 3 && ch != 1)) {
        pjpeg_destroy_decompress(cinfo_buf);
        return NULL;
    }

    vita2d_texture *tex = vita2d_create_empty_texture(w, h);
    unsigned char *row_buf = (unsigned char *)malloc((size_t)w * ch);
    if (tex && row_buf) {
        uint32_t *dst = (uint32_t *)vita2d_texture_get_datap(tex);
        for (unsigned int y = 0; y < h; y++) {
            unsigned char *rp = row_buf;
            if (pjpeg_read_scanlines(cinfo_buf, &rp, 1) != 1) break;
            for (unsigned int x = 0; x < w; x++) {
                uint8_t r = row_buf[x * ch + 0];
                uint8_t g = (ch == 3) ? row_buf[x * ch + 1] : r;
                uint8_t b = (ch == 3) ? row_buf[x * ch + 2] : r;
                dst[y * w + x] = (255u << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | r;
            }
        }
    }
    free(row_buf);
    pjpeg_finish_decompress(cinfo_buf);
    pjpeg_destroy_decompress(cinfo_buf);
    return tex;
#else
    return NULL;
#endif
}

/* Real FreeType2 text rendering via dlopen("libfreetype.so.6") */
typedef void *FT_Library;
typedef struct FT_FaceRec_ {
    long num_faces;
    long face_index;
    long face_flags;
    long style_flags;
    long num_glyphs;
    char *family_name;
    char *style_name;
    int num_fixed_sizes;
    void *available_sizes;
    int num_charmaps;
    void *charmaps;
    struct { void *data; void (*finalizer)(void*); } generic;
    struct { long xMin, yMin, xMax, yMax; } bbox;
    unsigned short units_per_EM;
    short ascender;
    short descender;
    short height;
    short max_advance_width;
    short max_advance_height;
    short underline_position;
    short underline_thickness;
    struct FT_GlyphSlotRec_ *glyph;
} *FT_Face;

typedef struct FT_Bitmap_ {
    unsigned int rows;
    unsigned int width;
    int pitch;
    unsigned char *buffer;
    unsigned short num_grays;
    unsigned char pixel_mode;
    unsigned char palette_mode;
    void *palette;
} FT_Bitmap;

typedef struct FT_GlyphSlotRec_ {
    void *library;
    FT_Face face;
    void *next;
    unsigned int glyph_index;
    struct { void *data; void (*finalizer)(void*); } generic;
    struct { long width, height, horiBearingX, horiBearingY, horiAdvance, vertBearingX, vertBearingY, vertAdvance; } metrics;
    long linearHoriAdvance;
    long linearVertAdvance;
    struct { long x, y; } advance;
    int format;
    FT_Bitmap bitmap;
    int bitmap_left;
    int bitmap_top;
} *FT_GlyphSlot;

static void *s_ft_lib_so = NULL;
static FT_Library s_ft_lib = NULL;
static FT_Face s_ft_face = NULL;
static int (*pFT_Init_FreeType)(FT_Library *alibrary);
static int (*pFT_New_Face)(FT_Library library, const char *filepathname, long face_index, FT_Face *aface);
static int (*pFT_Set_Pixel_Sizes)(FT_Face face, unsigned int pixel_width, unsigned int pixel_height);
static int (*pFT_Load_Char)(FT_Face face, unsigned long char_code, int load_flags);
static unsigned int (*pFT_Get_Char_Index)(FT_Face face, unsigned long char_code);

#define MAX_FALLBACK_FACES 8
static FT_Face s_fb_faces[MAX_FALLBACK_FACES];
static int s_fb_face_count = 0;

static void load_fallback_fonts(void) {
    static const char *fb_paths[] = {
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/noto/NotoSansDevanagari-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSansBengali-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoNaskhArabic-Regular.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
        NULL
    };
    for (int i = 0; fb_paths[i] && s_fb_face_count < MAX_FALLBACK_FACES; i++) {
        FT_Face f = NULL;
        if (pFT_New_Face(s_ft_lib, fb_paths[i], 0, &f) == 0 && f) {
            s_fb_faces[s_fb_face_count++] = f;
        }
    }
}

static FT_Face pick_face_for_cp(uint32_t cp, unsigned int size) {
    if (pFT_Get_Char_Index && pFT_Get_Char_Index(s_ft_face, cp) == 0) {
        for (int i = 0; i < s_fb_face_count; i++) {
            if (pFT_Get_Char_Index(s_fb_faces[i], cp) != 0) {
                pFT_Set_Pixel_Sizes(s_fb_faces[i], 0, size);
                return s_fb_faces[i];
            }
        }
    }
    return s_ft_face;
}

static void ensure_ft_init(void) {
    if (s_ft_face) return;
    if (!s_ft_lib_so) {
        s_ft_lib_so = dlopen("libfreetype.so.6", RTLD_LAZY);
        if (!s_ft_lib_so) return;
        pFT_Init_FreeType = dlsym(s_ft_lib_so, "FT_Init_FreeType");
        pFT_New_Face = dlsym(s_ft_lib_so, "FT_New_Face");
        pFT_Set_Pixel_Sizes = dlsym(s_ft_lib_so, "FT_Set_Pixel_Sizes");
        pFT_Load_Char = dlsym(s_ft_lib_so, "FT_Load_Char");
        pFT_Get_Char_Index = dlsym(s_ft_lib_so, "FT_Get_Char_Index");
        if (!pFT_Init_FreeType || !pFT_New_Face || !pFT_Set_Pixel_Sizes || !pFT_Load_Char) return;
        if (pFT_Init_FreeType(&s_ft_lib) != 0) return;
    }
    const char *env_dir = getenv("TWITCH_ASSET_DIR");
    if (env_dir && env_dir[0]) {
        char env_font[512];
        snprintf(env_font, sizeof(env_font), "%s/fonts/font.ttf", env_dir);
        if (pFT_New_Face(s_ft_lib, env_font, 0, &s_ft_face) == 0) {
            load_fallback_fonts();
            return;
        }
    }
    const char *candidates[] = {
        "assets/fonts/font.ttf",
        "/usr/share/twitch-linux/assets/fonts/font.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        NULL
    };
    for (int i = 0; candidates[i]; i++) {
        if (pFT_New_Face(s_ft_lib, candidates[i], 0, &s_ft_face) == 0) break;
    }
    if (s_ft_face) load_fallback_fonts();
}

static uint32_t utf8_next(const char **p) {
    const unsigned char *s = (const unsigned char *)*p;
    if (!*s) return 0;
    uint32_t cp = *s++;
    if (cp >= 0xF0) { cp = (cp & 0x07) << 18; if (*s) cp |= (*s++ & 0x3F) << 12; if (*s) cp |= (*s++ & 0x3F) << 6; if (*s) cp |= (*s++ & 0x3F); }
    else if (cp >= 0xE0) { cp = (cp & 0x0F) << 12; if (*s) cp |= (*s++ & 0x3F) << 6; if (*s) cp |= (*s++ & 0x3F); }
    else if (cp >= 0xC0) { cp = (cp & 0x1F) << 6; if (*s) cp |= (*s++ & 0x3F); }
    *p = (const char *)s;
    return cp;
}

struct vita2d_font { int dummy; };
struct vita2d_pgf { int dummy; };

vita2d_font *vita2d_load_font_file(const char *filename) {
    (void)filename;
    ensure_ft_init();
    return (vita2d_font *)calloc(1, sizeof(struct vita2d_font));
}
void vita2d_free_font(vita2d_font *font) { free(font); }

int vita2d_font_draw_text(vita2d_font *font, int x, int y, uint32_t color, unsigned int size, const char *text) {
    (void)font;
    if (!text || !text[0] || !s_ren) return 0;
    ensure_ft_init();
    if (!s_ft_face) return 0;
    if (size < 8) size = 16;
    pFT_Set_Pixel_Sizes(s_ft_face, 0, size);

    uint8_t r = (color >> 0) & 0xFF;
    uint8_t g = (color >> 8) & 0xFF;
    uint8_t b = (color >> 16) & 0xFF;
    uint8_t a = (color >> 24) & 0xFF;

    int pen_x = x;
    const char *p = text;
    uint32_t cp;
    while ((cp = utf8_next(&p)) != 0) {
        FT_Face face = pick_face_for_cp(cp, size);
        if (pFT_Load_Char(face, cp, 4 /* FT_LOAD_RENDER */) != 0) continue;
        FT_GlyphSlot slot = face->glyph;
        FT_Bitmap *bm = &slot->bitmap;
        if (bm->width > 0 && bm->rows > 0 && bm->buffer) {
            uint32_t *rgba = (uint32_t *)malloc((size_t)bm->width * bm->rows * 4);
            if (rgba) {
                for (unsigned int row = 0; row < bm->rows; row++) {
                    for (unsigned int col = 0; col < bm->width; col++) {
                        uint8_t alpha = bm->buffer[row * bm->pitch + col];
                        uint8_t fa = (uint8_t)((alpha * a) / 255);
                        rgba[row * bm->width + col] = ((uint32_t)fa << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | r;
                    }
                }
                SDL_Texture *tex = pSDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, (int)bm->width, (int)bm->rows);
                if (tex) {
                    pSDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
                    pSDL_UpdateTexture(tex, NULL, rgba, (int)(bm->width * 4));
                    SDL_Rect dst = { pen_x + slot->bitmap_left, y - slot->bitmap_top, (int)bm->width, (int)bm->rows };
                    pSDL_RenderCopy(s_ren, tex, NULL, &dst);
                    pSDL_DestroyTexture(tex);
                }
                free(rgba);
            }
        }
        pen_x += (int)(slot->advance.x >> 6);
    }
    return pen_x - x;
}

int vita2d_font_text_width(vita2d_font *font, unsigned int size, const char *text) {
    (void)font;
    if (!text || !text[0]) return 0;
    ensure_ft_init();
    if (!s_ft_face) return (int)strlen(text) * (int)(size / 2);
    if (size < 8) size = 16;
    pFT_Set_Pixel_Sizes(s_ft_face, 0, size);
    int w = 0;
    const char *p = text;
    uint32_t cp;
    while ((cp = utf8_next(&p)) != 0) {
        FT_Face face = pick_face_for_cp(cp, size);
        if (pFT_Load_Char(face, cp, 0) == 0) {
            w += (int)(face->glyph->advance.x >> 6);
        }
    }
    return w;
}

vita2d_pgf *vita2d_load_default_pgf(void) { ensure_ft_init(); return (vita2d_pgf *)calloc(1, sizeof(struct vita2d_pgf)); }
void vita2d_free_pgf(vita2d_pgf *font) { free(font); }
int vita2d_pgf_draw_text(vita2d_pgf *font, int x, int y, uint32_t color, float scale, const char *text) {
    (void)font;
    return vita2d_font_draw_text(NULL, x, y, color, (unsigned int)(18.0f * scale), text);
}
int vita2d_pgf_text_width(vita2d_pgf *font, float scale, const char *text) {
    (void)font;
    return vita2d_font_text_width(NULL, (unsigned int)(18.0f * scale), text);
}

void *vita2d_get_context(void) { return s_ren; }
void *vita2d_get_current_fb(void) { return s_ren ? (void *)1 : NULL; }
