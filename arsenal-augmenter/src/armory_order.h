/* The Armory's paint order. The game sorts a weapon's customize cards by the item's type and then its level (game.dll+0x1493700), so the
 * paints come out as Default, the solids, the camos, then Night and Venus, and cards that tie (every camo a mod adds is level 1) come out in
 * whatever order the game's quicksort leaves them. This puts the paints in one fixed order instead, right after that sort and before
 * HellForge copies the list to the screen: the paint cards swap places among themselves, every other card stays where it was.
 * ao_reorder is the whole rule and takes no part of the SDK, so it can be tested on its own (armory_order.c has the hook). */
#ifndef ARMORY_ORDER_H
#define ARMORY_ORDER_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define AO_ENTRY_SIZE 0x18u   /* a card entry: {item*, state, level, ...}; the item's id is the u32 at item+8 */
#define AO_MAX_CARDS  127u    /* HellForge's longest customize list */

/* the game's paints, by item id (the same ids Arsenal Augmenter's own paint rules use) */
#define AO_DEFAULT        2163992125u   /* 0x80FBE63D */
#define AO_HELLDIVER      3171207820u   /* 0xBD04CA8C, Helldiver Classic Solid */
#define AO_ARCTIC         2489864848u   /* 0x94685290 */
#define AO_ARCTIC_CAMO    1561483157u   /* 0x5D125795 */
#define AO_DESERT         2193826825u   /* 0x82C32409 */
#define AO_DESERT_CAMO    1184973026u   /* 0x46A140E2 */
#define AO_FOREST         1744913886u   /* 0x680145DE */
#define AO_FOREST_CAMO    2406718068u   /* 0x8F739A74 */
#define AO_URBAN          3320985152u   /* 0xC5F23640 */
#define AO_URBAN_CAMO     2532555742u   /* 0x96F3BBDE */
#define AO_NIGHT          3096671213u   /* 0xB89373ED, Night Solid */
#define AO_VENUS          1535866827u   /* 0x5B8B77CB, Venus Solid */

typedef int (*AoReadFn)(uintptr_t address, void* buffer, size_t size);   /* 0 when read, as HfApi::read */

/* Puts the entries of data[0..count) whose item id is in order[0..order_n) into that order, in the places those entries held; entries whose
 * id is in others[0..others_n) and not in order follow them, in the order they had; every other entry stays where it is. An entry with no item,
 * or whose item cannot be read, is left alone. The entries move whole (all 0x18 bytes), so what they say about being picked or unlocked goes
 * with them. Returns the number of entries that changed place, or -1 for a list it does not touch (too short or too long). */
static inline int ao_reorder(uint8_t* data, uint64_t count, const uint32_t* order, int order_n, const uint32_t* others, int others_n, AoReadFn rd)
{
    int pos[AO_MAX_CARDS], rank[AO_MAX_CARDS], idx[AO_MAX_CARDS];
    uint8_t keep[AO_MAX_CARDS][AO_ENTRY_SIZE];
    int m = 0, moved = 0;
    if (!data || !rd || count < 2 || count > AO_MAX_CARDS) return -1;
    for (uint64_t i = 0; i < count; i++)
    {
        uint64_t item = 0;
        uint32_t id = 0;
        int r = -1;
        memcpy(&item, data + i * AO_ENTRY_SIZE, 8);
        if (item && rd((uintptr_t)item + 8, &id, 4) == 0)
        {
            for (int k = 0; k < order_n && r < 0; k++) if (order[k] == id) r = k;
            for (int k = 0; k < others_n && r < 0; k++) if (others[k] == id) r = order_n;
        }
        if (r >= 0) { pos[m] = (int)i; rank[m] = r; m++; }
    }
    if (m < 2) return 0;
    for (int k = 0; k < m; k++) idx[k] = k;
    for (int a = 1; a < m; a++)   /* a stable insertion sort by rank */
    {
        int v = idx[a], b = a - 1;
        while (b >= 0 && rank[idx[b]] > rank[v]) { idx[b + 1] = idx[b]; b--; }
        idx[b + 1] = v;
    }
    for (int k = 0; k < m; k++) memcpy(keep[k], data + (size_t)pos[k] * AO_ENTRY_SIZE, AO_ENTRY_SIZE);
    for (int k = 0; k < m; k++)
    {
        if (idx[k] != k) moved++;
        memcpy(data + (size_t)pos[k] * AO_ENTRY_SIZE, keep[idx[k]], AO_ENTRY_SIZE);
    }
    return moved;
}

/* armory_order.c: the hook. camo_ids are this mod's camos, in the order they are to follow Helldiver (Helldiver Camo, Quicksilver, Quicksilver
 * Camo); an id of 0 is left out. Call from hellforge_mod_init, after the camos were added. Returns 0, or 1 when the hook cannot be made
 * (the mod's log says why; the order is then the game's own). The hook itself goes in when the game is loaded: call armory_order_hook then. */
struct HfApi;
struct HfMod;
int armory_order_init(const struct HfApi* api, struct HfMod* mod, const uint32_t* camo_ids, int camo_count);
void armory_order_hook(struct HfMod* mod);
/* the ids of the weapon camos other mods added (registered-items.json): they follow Night and Venus, in the order the game gave them */
void armory_order_set_others(const uint32_t* ids, int count);

#endif
