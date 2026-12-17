/* Nova's game art: backgrounds, covers and logos.
 *
 * Where it looks, for each game (first found wins):
 *   1. ux0:data/nova/art/<key>/{cover,bg,logo}.{png,jpg}   (what Nova downloaded)
 *   2. MyShell's cache, ux0:data/MyShell/cache/downloaded_{covers,backgrounds,logos}/<key>.{png,jpg}
 * <key> is the title ID for Vita games, the disc ID for PSP ISOs, else
 * "<system>_<cleaned title>" for ROMs.
 *
 * nova_art_fetch() fills (1) from SteamGridDB, the way MyShell does, with the
 * player's own API key: ux0:data/nova/user/steamgriddb.key, or MyShell's
 * ux0:data/MyShell/config/steamgriddb.key when Nova has none. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>
#include <curl/curl.h>
#include <psp2/kernel/threadmgr.h>
#include "nova_art.h"

#define ART "ux0:data/nova/art/"
#define GAMES "ux0:data/nova/games/"
#define MYSHELL "ux0:data/MyShell/cache/"
#define KEY_NOVA "ux0:data/nova/user/steamgriddb.key"
#define KEY_MYSHELL "ux0:data/MyShell/config/steamgriddb.key"
#define API "https://www.steamgriddb.com/api/v2/"

static int exists(const char *p) { SceIoStat st; return sceIoGetstat(p, &st) >= 0 && st.st_size > 0; }

/* "Pokémon Let´s Go Pikachu GBA 8.0" -> "Pokémon Let s Go Pikachu" style search
 * text: no extension, no (...) or [...], no trademarks, no version numbers. */
static void clean_title(const char *in, char *out, int max) {
    int n = 0, depth = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && n < max - 1; ++p) {
        if (*p == '(' || *p == '[') { depth++; continue; }
        if (*p == ')' || *p == ']') { if (depth) depth--; continue; }
        if (depth) continue;
        if (p[0] == 0xE2 && p[1] == 0x84 && p[2] == 0xA2) { p += 2; continue; }   /* ™ */
        if (p[0] == 0xC2 && (p[1] == 0xAE || p[1] == 0xA9)) { p += 1; continue; }  /* ® © */
        out[n++] = *p;
    }
    out[n] = 0;
    char *dot = strrchr(out, '.');
    if (dot && strlen(dot) <= 4 && !strchr(dot, ' ')) *dot = 0;                  /* .gba .gbc .iso */
    /* drop trailing words that are versions or tags: "v1.6", "8.0", "Esp", "Demo", "Complete" */
    for (;;) {
        while (n && out[n - 1] == ' ') out[--n] = 0;
        n = strlen(out);
        char *sp = strrchr(out, ' ');
        if (!sp) break;
        const char *w = sp + 1;
        int ver = (w[0] == 'v' || w[0] == 'V') && isdigit((unsigned char)w[1]);
        if (!ver && strchr(w, '.')) { ver = 1; for (const char *c = w; *c; ++c) if (!isdigit((unsigned char)*c) && *c != '.') ver = 0; }
        if (ver || !strcasecmp(w, "Esp") || !strcasecmp(w, "Espa\xC3\xB1ol") || !strcasecmp(w, "Spanish") ||
            !strcasecmp(w, "Demo") || !strcasecmp(w, "Complete") || !strcasecmp(w, "GBA") || !strcasecmp(w, "Cheats") || !strcasecmp(w, "Beta")) {
            *sp = 0; n = sp - out;
        } else break;
    }
}

/* Spanish names of the originals, as SteamGridDB lists them in English. */
static const char *const ALIAS[][2] = {
    {"Pokemon Esmeralda", "Pokemon Emerald Version"}, {"Pok\xC3\xA9mon Esmeralda", "Pokemon Emerald Version"},
    {"Pokemon Cristal", "Pokemon Crystal Version"}, {"Pok\xC3\xA9mon Cristal", "Pokemon Crystal Version"},
    {"Pokemon Amarillo", "Pokemon Yellow Version"}, {"Pok\xC3\xA9mon Amarillo", "Pokemon Yellow Version"},
    {"Pokemon Rojo Fuego", "Pokemon FireRed Version"}, {"Pokemon Verde Hoja", "Pokemon LeafGreen Version"},
    {"Pokemon Rubi", "Pokemon Ruby Version"}, {"Pokemon Zafiro", "Pokemon Sapphire Version"},
    {"Pokemon Mundo Misterioso", "Pokemon Mystery Dungeon: Red Rescue Team"},
    {"Pokemon Pinball RZ", "Pokemon Pinball: Ruby & Sapphire"},
    {"Dragon Quest Monster Cobi", "Dragon Warrior Monsters 2"},
    {"Pokemon Ligth Platinum", "Pokemon Light Platinum"}, {"Pokemon Inclemet Emerald", "Pokemon Inclement Emerald"},
};

void nova_art_key(const char *sys, const char *kind, const char *a1, const char *a2, const char *title, char *out, int max) {
    if (kind && !strcmp(kind, "app") && a1 && strlen(a1) == 9) { snprintf(out, max, "%s", a1); return; }
    if (kind && !strcmp(kind, "psp") && a1) {
        const char *f = strrchr(a1, '/');
        f = f ? f + 1 : a1;
        char stem[64];
        snprintf(stem, sizeof(stem), "%s", f);
        char *dot = strrchr(stem, '.');
        if (dot) *dot = 0;
        if (strlen(stem) == 9 && isalpha((unsigned char)stem[0]) && isdigit((unsigned char)stem[8])) { snprintf(out, max, "%s", stem); return; }
    }
    char t[160];
    clean_title(a2 && *a2 && kind && !strcmp(kind, "ra") ? (strrchr(a2, '/') ? strrchr(a2, '/') + 1 : a2) : (title ? title : ""), t, sizeof(t));
    int n = snprintf(out, max, "%s_", sys ? sys : "x");
    for (const char *c = t; *c && n < max - 1; ++c) out[n++] = isalnum((unsigned char)*c) ? tolower((unsigned char)*c) : '_';
    out[n] = 0;
}


/* ---------- the index: every picture Nova can use, in one file ----------
 * Looking each game up with sceIoGetstat cost ~12 checks a game at start-up
 * (hundreds in all, slow on the memory card). Instead the names are read once
 * from ux0:data/nova/art/index.txt ("<key>/<file>" a line, MyShell's as
 * "@<dir>/<file>"), rebuilt after each download pass or when it is missing. */
#define INDEX ART "index.txt"
static char *ix_blob;            /* the file, lines split in place */
static char **ix;                /* sorted */
static int nix;

static int ix_cmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static void ix_free(void) { free(ix); free(ix_blob); ix = NULL; ix_blob = NULL; nix = 0; }

static int ix_parse(char *blob) {
    int lines = 1;
    for (char *c = blob; *c; ++c) if (*c == '\n') ++lines;
    ix = malloc(sizeof(char *) * lines);
    if (!ix) return -1;
    nix = 0;
    for (char *line = blob; line && *line;) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        if (*line) ix[nix++] = line;
        line = nl ? nl + 1 : NULL;
    }
    qsort(ix, nix, sizeof(char *), ix_cmp);
    return 0;
}

static void list_dir_into(const char *dir, const char *prefix, char **buf, int *len, int *cap) {
    SceUID d = sceIoDopen(dir);
    if (d < 0) return;
    SceIoDirent e;
    for (;;) {
        memset(&e, 0, sizeof(e));
        if (sceIoDread(d, &e) <= 0) break;
        if (e.d_name[0] == '.') continue;
        const char *dot = strrchr(e.d_name, '.');
        if (SCE_S_ISDIR(e.d_stat.st_mode)) {
            if (prefix) continue;
            char sub[200];
            snprintf(sub, sizeof(sub), ART "%s", e.d_name);
            SceUID d2 = sceIoDopen(sub);
            if (d2 < 0) continue;
            SceIoDirent f;
            for (;;) {
                memset(&f, 0, sizeof(f));
                if (sceIoDread(d2, &f) <= 0) break;
                const char *fd = strrchr(f.d_name, '.');
                if (!fd || (strcmp(fd, ".png") && strcmp(fd, ".jpg")) || !f.d_stat.st_size) continue;
                int need = (int)strlen(e.d_name) + (int)strlen(f.d_name) + 3;
                if (*len + need >= *cap) { int nc = (*cap + need) * 2; char *nb = realloc(*buf, nc); if (!nb) break; *buf = nb; *cap = nc; }
                *len += snprintf(*buf + *len, *cap - *len, "%s/%s\n", e.d_name, f.d_name);
            }
            sceIoDclose(d2);
            continue;
        }
        if (!prefix || !dot || (strcmp(dot, ".png") && strcmp(dot, ".jpg")) || !e.d_stat.st_size) continue;
        int need = (int)strlen(prefix) + (int)strlen(e.d_name) + 4;
        if (*len + need >= *cap) { int nc = (*cap + need) * 2; char *nb = realloc(*buf, nc); if (!nb) break; *buf = nb; *cap = nc; }
        *len += snprintf(*buf + *len, *cap - *len, "@%s/%s\n", prefix, e.d_name);
    }
    sceIoDclose(d);
}

/* Lists the folders again and writes the index (a background thread, or once
 * at start when there is no index yet). */
void nova_art_reindex(void) {
    int cap = 16384, len = 0;
    char *buf = malloc(cap);
    if (!buf) return;
    buf[0] = 0;
    list_dir_into("ux0:data/nova/art", NULL, &buf, &len, &cap);
    list_dir_into(MYSHELL "downloaded_covers", "downloaded_covers", &buf, &len, &cap);
    list_dir_into(MYSHELL "downloaded_backgrounds", "downloaded_backgrounds", &buf, &len, &cap);
    list_dir_into(MYSHELL "downloaded_logos", "downloaded_logos", &buf, &len, &cap);
    sceIoMkdir("ux0:data/nova/art", 0777);
    SceUID fd = sceIoOpen(INDEX ".part", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd >= 0) {
        sceIoWrite(fd, buf, len);
        sceIoClose(fd);
        sceIoRemove(INDEX);
        sceIoRename(INDEX ".part", INDEX);
    }
    free(buf);
}

/* Reads the index into memory: call before a pass of nova_art_find. */
void nova_art_index_load(void) {
    ix_free();
    SceUID fd = sceIoOpen(INDEX, SCE_O_RDONLY, 0);
    if (fd < 0) { nova_art_reindex(); fd = sceIoOpen(INDEX, SCE_O_RDONLY, 0); }
    if (fd < 0) return;
    int size = (int)sceIoLseek(fd, 0, SCE_SEEK_END);
    sceIoLseek(fd, 0, SCE_SEEK_SET);
    ix_blob = size >= 0 && size < 8 * 1024 * 1024 ? malloc(size + 1) : NULL;
    int n = ix_blob ? sceIoRead(fd, ix_blob, size) : 0;
    sceIoClose(fd);
    if (!ix_blob) return;
    ix_blob[n > 0 ? n : 0] = 0;
    if (ix_parse(ix_blob) < 0) ix_free();
}

static int ix_has(const char *name) {
    if (!ix) return -1;                                     /* no index: ask the card */
    char *key = (char *)name;
    return bsearch(&key, ix, nix, sizeof(char *), ix_cmp) != NULL;
}

static int find(int use_ix, const char *key, const char *nova_name, const char *myshell_dir, char *out, int max) {
    static const char *const ext[] = {"png", "jpg"};
    char name[200];
    for (int e = 0; e < 2; ++e) {
        snprintf(name, sizeof(name), "%s/%s.%s", key, nova_name, ext[e]);
        int h = use_ix ? ix_has(name) : -1;
        snprintf(out, max, ART "%s", name);
        if (h > 0 || (h < 0 && exists(out))) return 1;
    }
    for (int e = 0; e < 2; ++e) {
        snprintf(name, sizeof(name), "@%s/%s.%s", myshell_dir, key, ext[e]);
        int h = use_ix ? ix_has(name) : -1;
        snprintf(out, max, MYSHELL "%s/%s.%s", myshell_dir, key, ext[e]);
        if (h > 0 || (h < 0 && exists(out))) return 1;
    }
    out[0] = 0;
    return 0;
}

static int find_all(int use_ix, const char *key, char *cover, char *bg, char *logo, int max) {
    int n = 0;
    n += find(use_ix, key, "cover", "downloaded_covers", cover, max);
    n += find(use_ix, key, "bg", "downloaded_backgrounds", bg, max);
    n += find(use_ix, key, "logo", "downloaded_logos", logo, max);
    return n;
}
/* UI thread only (the index is the UI's); the download thread asks the card. */
int nova_art_find(const char *key, char *cover, char *bg, char *logo, int max) { return find_all(1, key, cover, bg, logo, max); }

/* ---------- SteamGridDB ---------- */

typedef struct { char *p; size_t len, cap; } Buf;
static size_t buf_write(char *p, size_t s, size_t n, void *u) {
    Buf *b = u;
    size_t k = s * n;
    if (b->len + k + 1 > b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 16384;
        while (cap < b->len + k + 1) cap *= 2;
        if (cap > 2 * 1024 * 1024) return 0;
        char *q = realloc(b->p, cap);
        if (!q) return 0;
        b->p = q; b->cap = cap;
    }
    memcpy(b->p + b->len, p, k);
    b->len += k;
    b->p[b->len] = 0;
    return k;
}
static FILE *file_out;
static size_t file_write(char *p, size_t s, size_t n, void *u) { (void)u; return fwrite(p, s, n, file_out); }

static char auth[96];

static int get_json(CURL *c, const char *url, Buf *b) {
    b->len = 0;
    if (b->p) b->p[0] = 0;
    struct curl_slist *h = curl_slist_append(NULL, auth);
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, buf_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, b);
    long code = 0;
    int ok = curl_easy_perform(c) == CURLE_OK;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, NULL);
    curl_slist_free_all(h);
    return ok && code == 200 && b->len ? 0 : -1;
}

static int get_file(CURL *c, const char *url, const char *dest) {
    char tmp[300];
    snprintf(tmp, sizeof(tmp), "%s.part", dest);
    file_out = fopen(tmp, "wb");
    if (!file_out) return -1;
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, NULL);           /* the CDN takes no key */
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, file_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, NULL);
    long code = 0;
    int ok = curl_easy_perform(c) == CURLE_OK;
    fclose(file_out);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    if (!ok || code != 200) { sceIoRemove(tmp); return -1; }
    sceIoRemove(dest);
    return sceIoRename(tmp, dest) < 0 ? -1 : 0;
}

/* The first "key":"value" (or number) after `from`, JSON's \/ undone. */
static int json_field(const char *from, const char *key, char *out, int max) {
    char k[40];
    snprintf(k, sizeof(k), "\"%s\":", key);
    const char *p = strstr(from, k);
    if (!p) return 0;
    p += strlen(k);
    while (*p == ' ') ++p;
    int n = 0;
    if (*p == '"') {
        for (++p; *p && *p != '"' && n < max - 1; ++p) {
            if (*p == '\\' && p[1]) ++p;
            out[n++] = *p;
        }
    } else while (*p && *p != ',' && *p != '}' && n < max - 1) out[n++] = *p++;
    out[n] = 0;
    return n > 0;
}

static void url_escape(const char *in, char *out, int max) {
    int n = 0;
    for (; *in && n < max - 4; ++in) {
        unsigned char c = (unsigned char)*in;
        if (isalnum(c) || strchr("-_.~", c)) out[n++] = c;
        else n += snprintf(out + n, max - n, "%%%02X", c);
    }
    out[n] = 0;
}

static int sgdb_game_id(CURL *c, Buf *b, const char *title) {
    char t[160], e[480], url[600];
    clean_title(title, t, sizeof(t));
    for (unsigned i = 0; i < sizeof(ALIAS) / sizeof(ALIAS[0]); ++i)
        if (!strcasecmp(t, ALIAS[i][0])) { snprintf(t, sizeof(t), "%s", ALIAS[i][1]); break; }
    if (!t[0]) return -1;
    url_escape(t, e, sizeof(e));
    snprintf(url, sizeof(url), API "search/autocomplete/%s", e);
    if (get_json(c, url, b) < 0 || !strstr(b->p, "\"success\":true")) return -1;
    const char *d = strstr(b->p, "\"data\":[{");
    char id[24];
    if (!d || !json_field(d, "id", id, sizeof(id))) return -1;
    return atoi(id);
}

/* One kind of picture: the first result's thumbnail, saved as <name>.png/.jpg. */
static int sgdb_one(CURL *c, Buf *b, int gid, const char *what, const char *query, const char *dir, const char *name) {
    char url[300], thumb[400], dest[200];
    snprintf(url, sizeof(url), API "%s/game/%d%s", what, gid, query);
    if (get_json(c, url, b) < 0) return -1;
    const char *d = strstr(b->p, "\"data\":[{");
    if (!d || !json_field(d, "thumb", thumb, sizeof(thumb))) return -1;
    const char *ext = strstr(thumb, ".jpg") || strstr(thumb, ".jpeg") ? "jpg" : "png";
    if (strstr(thumb, ".webp")) return -1;                    /* the Vita can't show WebP */
    snprintf(dest, sizeof(dest), "%s/%s.%s", dir, name, ext);
    return get_file(c, thumb, dest);
}

static int read_key(void) {
    const char *paths[2] = {KEY_NOVA, KEY_MYSHELL};
    for (int i = 0; i < 2; ++i) {
        SceUID fd = sceIoOpen(paths[i], SCE_O_RDONLY, 0);
        if (fd < 0) continue;
        char k[64] = {0};
        int n = sceIoRead(fd, k, sizeof(k) - 1);
        sceIoClose(fd);
        while (n > 0 && (k[n - 1] == '\n' || k[n - 1] == '\r' || k[n - 1] == ' ')) k[--n] = 0;
        if (n >= 16) { snprintf(auth, sizeof(auth), "Authorization: Bearer %s", k); return 1; }
    }
    return 0;
}

int nova_art_has_key(void) { return read_key(); }

int nova_art_fetch(volatile int *done, volatile int *got) {
    if (!read_key()) return -1;
    sceKernelDelayThread(4 * 1000 * 1000);              /* let start-up finish first */
    CURL *c = curl_easy_init();
    if (!c) return -1;
    curl_easy_setopt(c, CURLOPT_CAINFO, "app0:assets/cacert.pem");
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Nova/0.2 (PS Vita)");
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 25L);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    sceIoMkdir("ux0:data/nova/art", 0777);
    Buf b = {0};
    SceUID d = sceIoDopen(GAMES);
    if (d < 0) { curl_easy_cleanup(c); return -1; }
    SceIoDirent ent;
    for (;;) {
        memset(&ent, 0, sizeof(ent));
        if (sceIoDread(d, &ent) <= 0) break;
        char *dot = strrchr(ent.d_name, '.');
        if (!dot || strcmp(dot, ".tsv")) continue;
        char sys[40], path[200];
        snprintf(sys, sizeof(sys), "%.*s", (int)(dot - ent.d_name), ent.d_name);
        snprintf(path, sizeof(path), GAMES "%s", ent.d_name);
        SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
        if (fd < 0) continue;
        int size = (int)sceIoLseek(fd, 0, SCE_SEEK_END);
        sceIoLseek(fd, 0, SCE_SEEK_SET);
        char *text = size > 0 && size < 4 * 1024 * 1024 ? malloc(size + 1) : NULL;
        int n = text ? sceIoRead(fd, text, size) : 0;
        sceIoClose(fd);
        if (!text) continue;
        text[n > 0 ? n : 0] = 0;
        char *save = NULL;
        for (char *line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
            if (line[0] == '#') continue;
            char *f[5] = {0};
            int k = 0;
            for (char *q = line; k < 5 && q; ++k) { f[k] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
            if (k < 3) continue;
            char key[96], cover[200], bg[200], logo[200];
            nova_art_key(sys, f[1], f[2], k > 3 ? f[3] : "", f[0], key, sizeof(key));
            int have = find_all(0, key, cover, bg, logo, sizeof(cover));
            if (done) ++*done;
            if (have == 3) continue;
            char dir[160], tried[200];
            snprintf(dir, sizeof(dir), ART "%s", key);
            snprintf(tried, sizeof(tried), "%s/none", dir);
            if (exists(tried)) continue;                      /* not on SteamGridDB: don't ask every time */
            sceIoMkdir(dir, 0777);
            int gid = sgdb_game_id(c, &b, f[0]);
            int saved = 0;
            if (gid > 0) {
                if (!cover[0] && sgdb_one(c, &b, gid, "grids", "?dimensions=512x512,1024x1024&mimes=image/png,image/jpeg", dir, "cover") == 0) ++saved;
                if (!cover[0] && !saved && sgdb_one(c, &b, gid, "grids", "?mimes=image/png,image/jpeg", dir, "cover") == 0) ++saved;
                if (!bg[0] && sgdb_one(c, &b, gid, "heroes", "?mimes=image/png,image/jpeg", dir, "bg") == 0) ++saved;
                if (!logo[0] && sgdb_one(c, &b, gid, "logos", "?mimes=image/png", dir, "logo") == 0) ++saved;
            }
            if (got && saved) ++*got;
            if (gid <= 0) { SceUID nf = sceIoOpen(tried, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666); if (nf >= 0) sceIoClose(nf); }
        }
        free(text);
    }
    sceIoDclose(d);
    free(b.p);
    curl_easy_cleanup(c);
    nova_art_reindex();                                 /* the next start reads one file */
    return 0;
}

/* ---------- the key, for Settings ---------- */
static int read_one(const char *path, char *k, int max) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return 0;
    int n = sceIoRead(fd, k, max - 1);
    sceIoClose(fd);
    if (n < 0) n = 0;
    k[n] = 0;
    while (n > 0 && (k[n - 1] == '\n' || k[n - 1] == '\r' || k[n - 1] == ' ')) k[--n] = 0;
    return n >= 16;
}
/* 2: Nova's own key, 1: MyShell's, 0: none. `shown` gets "••••1a2b". */
int nova_art_key_state(char *shown, int max, char *full, int fmax) {
    char k[64];
    int st = read_one(KEY_NOVA, k, sizeof(k)) ? 2 : read_one(KEY_MYSHELL, k, sizeof(k)) ? 1 : 0;
    if (shown) snprintf(shown, max, st ? "\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2%s" : "", st ? k + strlen(k) - 4 : "");
    if (full) snprintf(full, fmax, "%s", st == 2 ? k : "");
    return st;
}
/* Saves the key typed in Settings ("" removes it). 1 when it looks like a key. */
int nova_art_set_key(const char *key) {
    char k[64];
    int n = 0;
    for (const char *c = key; *c && n < (int)sizeof(k) - 1; ++c) if (!isspace((unsigned char)*c)) k[n++] = *c;
    k[n] = 0;
    if (!n) { sceIoRemove(KEY_NOVA); return 1; }
    if (n < 16) return 0;
    sceIoMkdir("ux0:data/nova/user", 0777);
    SceUID fd = sceIoOpen(KEY_NOVA, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return 0;
    sceIoWrite(fd, k, n);
    sceIoClose(fd);
    return 1;
}
