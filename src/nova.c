/* Nova's own additions on top of VitaOS (see nova.h).
 * Files, all in ux0:data/nova/user/:
 *   profiles.txt   one player name a line (up to NOVA_MAX_PROFILES)
 *   profile.txt    the index of the current one
 *   who.off        present: skip "Who's playing?" at start
 *   layout.txt     0 Line, 1 Shelf
 *   bgart.off      present: Play's background is the game's colour only */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/io/devctl.h>
#include <psp2/rtc.h>
#include <psp2/power.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <vita2d.h>
#include "ui.h"
#include "lang.h"
#include "sfx.h"
#include "text.h"
#include "nova.h"
#define WHITE RGBA8(255, 255, 255, 255)

/* Room at the end of the code segment for vita-elf-create (see CMakeLists.txt). */
#ifdef NOVA_PAD
__attribute__((used)) const unsigned char nova_pad[NOVA_PAD] = {1};
#endif

#define USER "ux0:data/nova/user/"
#define PROFILES USER "profiles.txt"
#define CURRENT USER "profile.txt"
#define WHO_OFF USER "who.off"
#define LAYOUT USER "layout.txt"
#define BGART_OFF USER "bgart.off"

static char names[NOVA_MAX_PROFILES][32];
static char avatar[NOVA_MAX_PROFILES][200];      /* a picture, or "" for the initial */
static int nnames, current, layout, bg_art = 1, who_start = 1;
static int who_open, who_sel;

static const unsigned int AVATAR[NOVA_MAX_PROFILES] = {
    RGBA8(59, 130, 246, 255), RGBA8(239, 68, 68, 255), RGBA8(34, 197, 94, 255), RGBA8(168, 85, 247, 255),
};

static int exists(const char *p) { SceIoStat st; return sceIoGetstat(p, &st) >= 0; }

static int read_small(const char *path, char *buf, int max) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return -1;
    int n = sceIoRead(fd, buf, max - 1);
    sceIoClose(fd);
    if (n < 0) n = 0;
    buf[n] = 0;
    return n;
}

static void save_profiles(void) {
    char b[NOVA_MAX_PROFILES * 240];
    int n = 0;
    for (int i = 0; i < nnames; ++i) n += snprintf(b + n, sizeof(b) - n, "%s\t%s\n", names[i], avatar[i]);
    ui_save(PROFILES, b, n, 0);
    char c[8];
    ui_save(CURRENT, c, snprintf(c, sizeof(c), "%d", current), 0);
}

static void set_flag(const char *path, int on) {
    if (on) ui_save(path, "1", 1, 0);
    else sceIoRemove(path);
}

void nova_init(void) {
    char b[NOVA_MAX_PROFILES * 240];
    nnames = 0;
    if (read_small(PROFILES, b, sizeof(b)) > 0) {
        for (char *line = strtok(b, "\r\n"); line && nnames < NOVA_MAX_PROFILES; line = strtok(NULL, "\r\n")) {
            if (!*line) continue;
            char *tab = strchr(line, '\t');
            if (tab) *tab++ = 0;
            snprintf(avatar[nnames], sizeof(avatar[0]), "%s", tab ? tab : "");
            snprintf(names[nnames++], sizeof(names[0]), "%s", line);
        }
    }
    if (!nnames) { snprintf(names[0], sizeof(names[0]), "%s", tr("Player 1")); nnames = 1; }
    current = read_small(CURRENT, b, sizeof(b)) > 0 ? atoi(b) : 0;
    if (current < 0 || current >= nnames) current = 0;
    layout = read_small(LAYOUT, b, sizeof(b)) > 0 && atoi(b) == 1;
    bg_art = !exists(BGART_OFF);
    who_start = !exists(WHO_OFF);
    who_open = who_start;
    who_sel = current;
}

int nova_profile_count(void) { return nnames; }
const char *nova_profile_name(int i) { return i >= 0 && i < nnames ? names[i] : ""; }
int nova_profile_current(void) { return current; }
unsigned int nova_profile_color(int i) { return AVATAR[(i < 0 ? 0 : i) % NOVA_MAX_PROFILES]; }
void nova_profile_initial(int i, char *out, int max) {
    ui_initials(nova_profile_name(i), out, max);
    if (out[0] && out[1] && (unsigned char)out[0] < 0x80) out[1] = 0;   /* one letter in the small circle */
    for (char *c = out; *c; ++c) if (*c >= 'a' && *c <= 'z') *c -= 32;
}

int nova_layout(void) { return layout; }
void nova_set_layout(int l) {
    layout = l ? 1 : 0;
    char c[4];
    ui_save(LAYOUT, c, snprintf(c, sizeof(c), "%d", layout), 0);
}
int nova_bg_art(void) { return bg_art; }
void nova_set_bg_art(int on) { bg_art = on ? 1 : 0; set_flag(BGART_OFF, !bg_art); }
int nova_who_at_start(void) { return who_start; }
void nova_set_who_at_start(int on) { who_start = on ? 1 : 0; set_flag(WHO_OFF, !who_start); }


/* ---------- the avatar picker: your own pictures, then your games' art ---------- */
#define AVATARS "ux0:data/nova/avatars/"
#define MAX_PICKS 160
static char *picks[MAX_PICKS];
static int npicks, picking = -1, pick_sel;
static float pick_top;
static int (*candidates)(const char **out, int max);
void nova_set_avatar_source(int (*fn)(const char **out, int max)) { candidates = fn; }

static void picks_free(void) { for (int i = 0; i < npicks; ++i) free(picks[i]); npicks = 0; }
static void picks_add(const char *p) {
    if (npicks >= MAX_PICKS || !p || !*p) return;
    for (int i = 0; i < npicks; ++i) if (!strcmp(picks[i], p)) return;
    char *d = strdup(p);
    if (d) picks[npicks++] = d;
}
static void picker_open(int who) {
    picks_free();
    picks_add("-");                                     /* "no picture": the initial */
    sceIoMkdir(AVATARS, 0777);
    SceUID d = sceIoDopen(AVATARS);
    if (d >= 0) {
        SceIoDirent e;
        for (;;) {
            memset(&e, 0, sizeof(e));
            if (sceIoDread(d, &e) <= 0) break;
            const char *dot = strrchr(e.d_name, '.');
            if (!dot || (strcasecmp(dot, ".png") && strcasecmp(dot, ".jpg") && strcasecmp(dot, ".jpeg"))) continue;
            char p[200];
            snprintf(p, sizeof(p), AVATARS "%s", e.d_name);
            picks_add(p);
        }
        sceIoDclose(d);
    }
    if (candidates) {
        static const char *c[MAX_PICKS];
        int n = candidates(c, MAX_PICKS);
        for (int i = 0; i < n; ++i) picks_add(c[i]);
    }
    picking = who;
    pick_sel = 0;
    pick_top = 0;
    for (int i = 1; i < npicks; ++i) if (!strcmp(picks[i], avatar[who])) pick_sel = i;
}
static void picker_frame(const Input *in) {
    enum { COLS = 7 };
    unsigned int p = in->pressed;
    if (p & SCE_CTRL_LEFT) pick_sel = pick_sel > 0 ? pick_sel - 1 : 0;
    if (p & SCE_CTRL_RIGHT) pick_sel = pick_sel < npicks - 1 ? pick_sel + 1 : pick_sel;
    if (p & SCE_CTRL_UP) pick_sel = pick_sel >= COLS ? pick_sel - COLS : pick_sel;
    if (p & SCE_CTRL_DOWN) pick_sel = pick_sel + COLS < npicks ? pick_sel + COLS : npicks - 1;
    float cell = 122, x0 = 48, y0 = 110;
    if (in->tapped && in->tap_y > y0 - 10) {
        int c = (int)((in->tap_x - x0 + 10) / cell), r = (int)((in->tap_y - y0 + 10) / cell + pick_top);
        int i = r * COLS + c;
        if (c >= 0 && c < COLS && i >= 0 && i < npicks) { if (i == pick_sel) p |= SCE_CTRL_CROSS; else pick_sel = i; }
    }
    if (p & SCE_CTRL_CIRCLE) { picking = -1; picks_free(); return; }
    if (p & SCE_CTRL_CROSS) {
        snprintf(avatar[picking], sizeof(avatar[0]), "%s", strcmp(picks[pick_sel], "-") ? picks[pick_sel] : "");
        save_profiles();
        sfx_play(SFX_SELECT);
        picking = -1;
        picks_free();
        return;
    }
    float row = (float)(pick_sel / COLS);
    if (row < pick_top) pick_top = row;
    if (row > pick_top + 2) pick_top = row - 2;
    vita2d_draw_rectangle(0, 0, W, H, RGBA8(9, 9, 12, 255));
    draw_soft(ui_glow(), W - 140, 90, 620, 420, (C_ACCENT & 0x00FFFFFF) | 0x30000000u);
    uifont_draw(bold, 40, 54, WHITE, 26, tr("Choose a picture"));
    uifont_draw(font, 40, 78, C_DIM, 13, tr("Your games' art, or your own pictures in ux0:data/nova/avatars"));
    for (int i = 0; i < npicks; ++i) {
        int r = i / COLS, c = i % COLS;
        float y = y0 + (r - pick_top) * cell;
        if (y < y0 - cell || y > H - 40) continue;
        float cx = x0 + c * cell + 50, cy = y + 50, rad = i == pick_sel ? 48 : 42;
        if (i == pick_sel) draw_round_ring(cx - rad - 5, cy - rad - 5, 2 * rad + 10, 2 * rad + 10, rad + 5, 3.5f, C_ACCENT);
        if (!strcmp(picks[i], "-")) {
            char ini[8];
            nova_profile_initial(picking, ini, sizeof(ini));
            draw_round_rect(cx - rad, cy - rad, 2 * rad, 2 * rad, rad, nova_profile_color(picking));
            uifont_draw(bold, cx - uifont_width(bold, 36, ini) / 2, cy + 13, WHITE, 36, ini);
            continue;
        }
        vita2d_texture *t = ui_image(picks[i]);
        if (t) draw_round_cover(t, cx - rad, cy - rad, 2 * rad, rad, RGBA8(255, 255, 255, 255));
        else draw_round_rect(cx - rad, cy - rad, 2 * rad, 2 * rad, rad, RGBA8(255, 255, 255, 20));
    }
    draw_hints(40, H - 24, "X Choose  O Back", C_DIM, W - 40);
}

/* ---------- "Who's playing?" ---------- */

int nova_who_active(void) { return who_open; }
void nova_who_open(void) { who_open = 1; who_sel = current; }

/* A player's circle: their picture, else their initial on their colour. */
void nova_avatar_draw(int i, float cx, float cy, float r) {
    vita2d_texture *t = i >= 0 && i < nnames && avatar[i][0] ? ui_image(avatar[i]) : NULL;
    if (t) { draw_round_cover(t, cx - r, cy - r, 2 * r, r, RGBA8(255, 255, 255, 255)); return; }
    char ini[8];
    nova_profile_initial(i, ini, sizeof(ini));
    draw_round_rect(cx - r, cy - r, 2 * r, 2 * r, r, nova_profile_color(i));
    int fs = (int)(r * 0.9f);
    uifont_draw(bold, cx - uifont_width(bold, fs, ini) / 2, cy + fs * 0.36f, WHITE, fs, ini);
}
static void draw_avatar(int i, float cx, float cy, float r, int on) {
    char ini[8];
    nova_profile_initial(i, ini, sizeof(ini));
    if (on) draw_round_ring(cx - r - 6, cy - r - 6, 2 * r + 12, 2 * r + 12, r + 6, 4, C_ACCENT);
    if (avatar[i][0] && ui_image(avatar[i])) { nova_avatar_draw(i, cx, cy, r); return; }
    draw_round_rect(cx - r, cy - r, 2 * r, 2 * r, r, nova_profile_color(i));
    int fs = (int)(r * 0.9f);
    uifont_draw(bold, cx - uifont_width(bold, fs, ini) / 2, cy + fs * 0.36f, WHITE, fs, ini);
}

void nova_who_frame(const Input *in) {
    if (picking >= 0) { picker_frame(in); return; }
    unsigned int p = in->pressed;
    int slots = nnames + (nnames < NOVA_MAX_PROFILES);      /* the "Add" circle after the names */
    if (p & SCE_CTRL_LEFT) who_sel = (who_sel + slots - 1) % slots;
    if (p & SCE_CTRL_RIGHT) who_sel = (who_sel + 1) % slots;
    /* layout: circles centred in a row */
    float gap = 170, x0 = W / 2 - gap * (slots - 1) / 2.0f, cy = 250;
    if (in->tapped) {
        for (int i = 0; i < slots; ++i)
            if (in->tap_x > x0 + i * gap - 75 && in->tap_x < x0 + i * gap + 75 && in->tap_y > cy - 90 && in->tap_y < cy + 110) {
                if (who_sel == i) p |= SCE_CTRL_CROSS; else who_sel = i;
            }
    }
    int adding = who_sel == nnames;
    if (p & SCE_CTRL_CROSS) {
        if (adding) {
            char name[32] = "";
            if (ui_ask_text(tr("Name"), name, sizeof(name)) && name[0]) {
                snprintf(names[nnames], sizeof(names[0]), "%s", name);
                avatar[nnames][0] = 0;
                current = nnames++;
                who_sel = current;
                save_profiles();
            }
        } else {
            current = who_sel;
            save_profiles();
            who_open = 0;
            sfx_play(SFX_SELECT);
            return;
        }
    }
    if ((p & SCE_CTRL_TRIANGLE) && !adding) { picker_open(who_sel); return; }
    if ((p & SCE_CTRL_START) && !adding) {
        char name[32];
        snprintf(name, sizeof(name), "%s", names[who_sel]);
        if (ui_ask_text(tr("Name"), name, sizeof(name)) && name[0]) {
            snprintf(names[who_sel], sizeof(names[0]), "%s", name);
            save_profiles();
        }
    }
    if ((p & SCE_CTRL_SQUARE) && !adding && nnames > 1 &&
        ui_confirm(tr("Remove this player?"), names[who_sel])) {
        for (int i = who_sel; i < nnames - 1; ++i) { memcpy(names[i], names[i + 1], sizeof(names[0])); memcpy(avatar[i], avatar[i + 1], sizeof(avatar[0])); }
        --nnames;
        if (current >= nnames) current = nnames - 1;
        if (who_sel >= nnames) who_sel = nnames - 1;
        save_profiles();
    }
    if ((p & SCE_CTRL_CIRCLE) && current < nnames) { who_open = 0; return; }

    /* draw */
    vita2d_draw_rectangle(0, 0, W, H, RGBA8(9, 9, 12, 255));
    draw_soft(ui_glow(), W - 140, 90, 620, 420, (C_ACCENT & 0x00FFFFFF) | 0x30000000u);
    const char *title = tr("Who's playing?");
    uifont_draw(bold, W / 2 - uifont_width(bold, 34, title) / 2, 120, WHITE, 34, title);
    for (int i = 0; i < slots; ++i) {
        float cx = x0 + i * gap;
        int on = i == who_sel;
        if (i < nnames) {
            draw_avatar(i, cx, cy, on ? 64 : 54, on);
            text_fit(on ? bold : font, cx - uifont_width(on ? bold : font, 18, names[i]) / 2, cy + 104, on ? WHITE : C_DIM, 18, names[i], 160);
        } else {
            float r = on ? 50 : 44;
            if (on) draw_round_ring(cx - r - 6, cy - r - 6, 2 * r + 12, 2 * r + 12, r + 6, 4, C_ACCENT);
            draw_round_rect(cx - r, cy - r, 2 * r, 2 * r, r, RGBA8(255, 255, 255, 18));
            uifont_draw(font, cx - uifont_width(font, 40, "+") / 2, cy + 14, C_DIM, 40, "+");
            const char *add = tr("Add");
            uifont_draw(font, cx - uifont_width(font, 16, add) / 2, cy + 104, C_DIM, 16, add);
        }
    }
    draw_hints(40, H - 32, adding ? "X Add" : (nnames > 1 ? "X Choose  /\\ Picture  START Name  [] Remove" : "X Choose  /\\ Picture  START Name"), C_DIM, W - 40);
    const char *off = tr("Turn this screen off in the Menu (Triangle)");
    uifont_draw(font, W - 40 - uifont_width(font, 14, off), H - 26, C_FAINT, 14, off);
}

/* ---------- status ---------- */

const char *nova_free_text(void) {
    static char out[48];
    static SceUInt64 at;
    SceUInt64 now = sceKernelGetProcessTimeWide();
    if (!out[0] || now - at > 10000000ULL) {
        at = now;
        SceIoDevInfo info;
        memset(&info, 0, sizeof(info));
        if (sceIoDevctl("ux0:", 0x3001, NULL, 0, &info, sizeof(info)) >= 0 && info.max_size) {
            char fr[32];
            human_size(info.free_size, fr, sizeof(fr));
            snprintf(out, sizeof(out), "%s %s", fr, tr("free"));
        } else snprintf(out, sizeof(out), " ");
    }
    return out;
}

void nova_draw_status(int right, int cy) {
    /* battery: outline, fill, cap, percent */
    int pct = scePowerGetBatteryLifePercent();
    if (pct < 0) pct = 0;
    char ptxt[12];
    snprintf(ptxt, sizeof(ptxt), "%d%%%s", pct, scePowerIsBatteryCharging() ? "+" : "");
    int pw = uifont_width(font, 15, ptxt);
    int x = right - pw;
    uifont_draw(font, x, cy + 5, C_TEXT, 15, ptxt);
    x -= 30;
    unsigned int bc = pct <= 15 && !scePowerIsBatteryCharging() ? C_BAD : C_TEXT;
    draw_round_ring(x, cy - 6, 22, 12, 3, 1.5f, bc);
    vita2d_draw_rectangle(x + 22, cy - 2, 2, 4, bc);
    vita2d_draw_rectangle(x + 3, cy - 3, 16.0f * pct / 100.0f, 6, bc);
    /* clock */
    SceDateTime t;
    sceRtcGetCurrentClockLocalTime(&t);
    char clk[16];
    if (ui_clock_24h()) snprintf(clk, sizeof(clk), "%d:%02d", t.hour, t.minute);
    else snprintf(clk, sizeof(clk), "%d:%02d %s", t.hour % 12 ? t.hour % 12 : 12, t.minute, t.hour < 12 ? "AM" : "PM");
    int cw = uifont_width(bold, 16, clk);
    x -= 14 + cw;
    uifont_draw(bold, x, cy + 6, WHITE, 16, clk);
    /* avatar */
    x -= 14 + 28;
    nova_avatar_draw(current, x + 14, cy, 14);
}
