#ifndef NOVA_H
#define NOVA_H
/* Nova's own additions on top of VitaOS: the "Who's playing?" screen, the
 * player profiles, the Play layout (Line or Shelf) and small status helpers. */
#include "ui.h"

void nova_init(void);

/* Profiles: up to NOVA_MAX_PROFILES names, one of them current. */
#define NOVA_MAX_PROFILES 4
int nova_profile_count(void);
const char *nova_profile_name(int i);
int nova_profile_current(void);
unsigned int nova_profile_color(int i);
void nova_profile_initial(int i, char *out, int max);

/* The "Who's playing?" screen: shown once at start unless turned off. */
void nova_avatar_draw(int i, float cx, float cy, float r);
/* Play hands the picker its games' art (cover paths). */
void nova_set_avatar_source(int (*fn)(const char **out, int max));
int nova_who_active(void);
void nova_who_open(void);
void nova_who_frame(const Input *in);
int nova_who_at_start(void);
void nova_set_who_at_start(int on);

/* Play's layout: 0 = Line (row on top), 1 = Shelf (row at the bottom). */
int nova_layout(void);
void nova_set_layout(int l);
/* The focused game's picture behind Play (1) or only its colour (0). */
int nova_bg_art(void);
void nova_set_bg_art(int on);

/* "12.3 GB free" for ux0:, refreshed every few seconds. */
const char *nova_free_text(void);
/* The status corner: avatar, clock (12/24 h as the Vita is set), battery. */
void nova_draw_status(int right, int cy);

#endif
