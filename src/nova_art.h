#ifndef NOVA_ART_H
#define NOVA_ART_H
/* Game art for Nova: SteamGridDB (with the player's key) and MyShell's cache. */
void nova_art_key(const char *sys, const char *kind, const char *a1, const char *a2, const char *title, char *out, int max);
int nova_art_find(const char *key, char *cover, char *bg, char *logo, int max);   /* how many of the 3 were found */
int nova_art_fetch(volatile int *done, volatile int *got);                       /* network; blocking */
int nova_art_has_key(void);
void nova_art_index_load(void);     /* before nova_art_find: one file read */
void nova_art_reindex(void);
int nova_art_key_state(char *shown, int max, char *full, int fmax);   /* 2 Nova, 1 MyShell, 0 none */
int nova_art_set_key(const char *key);
#endif
