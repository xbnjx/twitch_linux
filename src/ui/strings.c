/* Kick Vita — interface language catalog and persistent choice */
#include "ui/strings.h"
#include "store.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <string.h>

#include "app.h"
#include "log.h"

extern const char *kick_tr_lookup(VtLangChoice lang, const char *en);

static VtLangChoice g_choice = VT_LANG_EN;

/* Ordered alphabetically (ABC) by native language name for easy identification. */
static const VtLangChoice s_lang_order[] = {
    VT_LANG_ID,    /* Bahasa Indonesia */
    VT_LANG_DE,    /* Deutsch */
    VT_LANG_EN,    /* English (default) */
    VT_LANG_ES,    /* Español */
    VT_LANG_FR,    /* Français */
    VT_LANG_IT,    /* Italiano */
    VT_LANG_PT,    /* Português */
    VT_LANG_RU,    /* Русский */
    VT_LANG_AR,    /* العربية */
    VT_LANG_UR,    /* اردو */
    VT_LANG_HI,    /* हिन्दी */
    VT_LANG_BN,    /* বাংলা */
    VT_LANG_JA,    /* 日本語 */
    VT_LANG_ZH_CN, /* 简体中文 */
    VT_LANG_ZH_TW, /* 繁體中文 */
    VT_LANG_KO,    /* 한국어 */
};
#define LANG_ORDER_COUNT ((int)(sizeof(s_lang_order) / sizeof(s_lang_order[0])))

static VtLangChoice effective(void) {
    for (int i = 0; i < LANG_ORDER_COUNT; i++) {
        if (s_lang_order[i] == g_choice) return g_choice;
    }
    return VT_LANG_EN;
}

int kick_is_en(void) {
    return effective() == VT_LANG_EN;
}

int kick_is_pt(void) {
    return effective() == VT_LANG_PT;
}

const char *kick_tr(const char *es, const char *en, const char *pt) {
    VtLangChoice lang = effective();
    if (lang == VT_LANG_ES) return es ? es : (en ? en : "");
    if (lang == VT_LANG_EN) return en ? en : (es ? es : "");
    if (lang == VT_LANG_PT) return pt ? pt : (en ? en : (es ? es : ""));
    const char *found = kick_tr_lookup(lang, en);
    if (found) return found;
    return en ? en : (es ? es : "");
}

const char *vt_str(VtStringId id) {
    const char *s = vt_str_in(effective(), id);
    if (!s) s = vt_str_in(VT_LANG_EN, id);
    return s ? s : "";
}

/* Interface language display labels (in each language's own script/name) */
const char *vt_lang_label(VtLangChoice choice) {
    switch (choice) {
    case VT_LANG_ID:    return "Bahasa Indonesia";
    case VT_LANG_DE:    return "Deutsch";
    case VT_LANG_EN:    return "English";
    case VT_LANG_ES:    return "Español";
    case VT_LANG_FR:    return "Français";
    case VT_LANG_IT:    return "Italiano";
    case VT_LANG_PT:    return "Português";
    case VT_LANG_RU:    return "Русский";
    case VT_LANG_AR:    return "العربية";
    case VT_LANG_UR:    return "اردو";
    case VT_LANG_HI:    return "हिन्दी";
    case VT_LANG_BN:    return "বাংলা";
    case VT_LANG_JA:    return "日本語";
    case VT_LANG_ZH_CN: return "简体中文";
    case VT_LANG_ZH_TW: return "繁體中文";
    case VT_LANG_KO:    return "한국어";
    default:            return "English";
    }
}

const char *vt_lang_effective_label(void) {
    return vt_lang_label(effective());
}

VtLangChoice vt_lang_choice(void) { return effective(); }

VtLangChoice vt_lang_cycle(VtLangChoice cur, int dir) {
    int idx = 2; /* English */
    for (int i = 0; i < LANG_ORDER_COUNT; i++) {
        if (s_lang_order[i] == cur) {
            idx = i;
            break;
        }
    }
    int step = (dir < 0) ? -1 : 1;
    idx = (idx + step + LANG_ORDER_COUNT) % LANG_ORDER_COUNT;
    return s_lang_order[idx];
}

void vt_lang_load(void) {
    kick_store_load();
    const char *al = kick_store_get_app_lang();
    g_choice = VT_LANG_EN;
    if (al && al[0]) {
        for (int i = 0; i < LANG_ORDER_COUNT; i++) {
            const char *code = vt_lang_code(s_lang_order[i]);
            if (code && strcmp(al, code) == 0) {
                g_choice = s_lang_order[i];
                break;
            }
        }
    }
    vt_log("lang: choice=%s effective=%s", vt_lang_code(g_choice),
           vt_lang_code(effective()));
}

void vt_lang_set_choice(VtLangChoice choice) {
    g_choice = VT_LANG_EN;
    for (int i = 0; i < LANG_ORDER_COUNT; i++) {
        if (s_lang_order[i] == choice) {
            g_choice = choice;
            break;
        }
    }

    kick_store_set_app_lang(vt_lang_code(g_choice));

    vt_io_lock();
    sceIoMkdir(KICK_DATA_DIR, 0777);
    SceUID fd = sceIoOpen(KICK_LANG_PATH,
                          SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd >= 0) {
        char c = (char)('0' + (int)g_choice);
        sceIoWrite(fd, &c, 1);
        sceIoClose(fd);
    }
    vt_io_unlock();
    vt_log("lang set: choice=%s effective=%s", vt_lang_code(g_choice),
           vt_lang_code(effective()));
}
