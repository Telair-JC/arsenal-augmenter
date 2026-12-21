/* The pack's three weapon camos: Helldiver Camo, Quicksilver and Quicksilver Camo (hotfixer_camos.c). */
#ifndef HOTFIXER_CAMOS_H
#define HOTFIXER_CAMOS_H

#include <stdint.h>

#define HOTFIXER_CAMO_COUNT 3

struct HfApi;
struct HfMod;
/* Adds the camos (add_pattern, SDK 18; call from hellforge_mod_init). Fills ids[HOTFIXER_CAMO_COUNT] with their item ids in the order
 * Helldiver Camo, Quicksilver, Quicksilver Camo (0 for one that could not be added). Returns how many were added. */
int hotfixer_camos_init(const struct HfApi* hf, struct HfMod* mod, uint32_t* ids);

#endif
