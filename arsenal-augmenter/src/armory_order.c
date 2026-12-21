/* The Armory's paint order: the hook (the rule is ao_reorder in armory_order.h). HellForge builds each weapon's customize list on a frame of
 * its own, so the list is put in order inside the game's sort of it (SortArray, game.dll+0x20BE230), on the very array the game just sorted:
 * HellForge copies that array to the screen, and the screen's UI is handed it, afterwards. Only a sort of 0x18-byte entries by the cards'
 * own comparator (game.dll+0x1493700) is touched. SortArray is checked against the reviewed code of game build 25480438 first; the comparator is
 * only compared by address, since HellForge hooks its start itself (a card with no item sorts last). */
#include "hellforge_mod.h"
#include "armory_order.h"
#include <stdio.h>
#include <string.h>

#define SORT_RVA     0x20BE230u
#define COMPARE_RVA  0x1493700u
#define SORT_PIN     "41 54 41 55 41 56 48 81 EC 50 04 00 00 48 8B 05 CC DD 57 00 48 33 C4 48 89 84 24 10 04 00 00 4D 8B E1 4D 8B"
#define MAX_ORDER    16
#define MAX_OTHERS   64
#define MAX_LOGGED   4

typedef void (*SortFn)(void* data, uint64_t count, uint64_t width, const void* compare);

static const HfApi* g_api;
static HfMod* g_mod;
static SortFn g_sort;
static uintptr_t g_game;
static uint32_t g_order[MAX_ORDER];
static int g_order_n;
static uint32_t g_others[MAX_OTHERS];
static int g_others_n;
static int g_logged;

#define LOG(...) g_api->log(g_mod, __VA_ARGS__)

static int safe_read(uintptr_t address, void* buffer, size_t size) { return g_api->read(address, buffer, size); }

void armory_order_set_others(const uint32_t* ids, int count)
{
    g_others_n = 0;
    for (int i = 0; i < count && g_others_n < MAX_OTHERS; i++)
    {
        int known = 0;
        for (int k = 0; k < g_order_n && !known; k++) if (g_order[k] == ids[i]) known = 1;
        for (int k = 0; k < g_others_n && !known; k++) if (g_others[k] == ids[i]) known = 1;
        if (ids[i] && !known) g_others[g_others_n++] = ids[i];
    }
}

static void SortDetour(void* data, uint64_t count, uint64_t width, const void* compare)
{
    g_sort(data, count, width, compare);
    if (width != AO_ENTRY_SIZE || count < 2 || count > AO_MAX_CARDS || !data || (uintptr_t)compare != g_game + COMPARE_RVA) return;
    int moved = ao_reorder((uint8_t*)data, count, g_order, g_order_n, g_others, g_others_n, safe_read);
    if (moved > 0 && g_logged < MAX_LOGGED)
    {
        g_logged++;
        LOG("armory order: %d paint card(s) of a list of %u moved into the pack's order", moved, (unsigned)count);
    }
}

void armory_order_hook(HfMod* mod)
{
    if (!g_api || !g_order_n) return;   /* armory_order_init did not run, or could not */
    g_game = g_api->module_base("game.dll", NULL);
    if (!g_game) { LOG("armory order: game.dll not found: the paints keep the game's order"); return; }
    if (!g_api->code_matches(g_game + SORT_RVA, SORT_PIN))
    {
        LOG("armory order: the game's sort is not the reviewed code (build 25480438): the paints keep the game's order");
        return;
    }
    /* priority 50: below a tool that watches the sort (Arsenal Dump's 100), so that one sees the order made here */
    if (g_api->hook_ex(mod, g_game + SORT_RVA, (void*)SortDetour, (void**)&g_sort, 50))
    {
        LOG("armory order: the card sort could not be hooked (%s): the paints keep the game's order", g_api->last_log ? g_api->last_log(mod) : "");
        return;
    }
    LOG("armory order: the card sort is hooked (game.dll+0x%X): the paints follow the pack's order", SORT_RVA);
}

int armory_order_init(const HfApi* api, HfMod* mod, const uint32_t* camo_ids, int camo_count)
{
    g_api = api;
    g_mod = mod;
    if (api->version < 13 || api->size < offsetof(HfApi, code_matches) + sizeof(void*)) { LOG("armory order: needs HellForge SDK 13 or later: the paints keep the game's order"); return 1; }
    /* Helldiver, Helldiver Camo, Quicksilver, Quicksilver Camo, then the game's own in its own order, Venus and Night last. Default stays first. */
    g_order_n = 0;
    g_order[g_order_n++] = AO_DEFAULT;
    g_order[g_order_n++] = AO_HELLDIVER;
    for (int i = 0; i < camo_count && g_order_n < MAX_ORDER - 10; i++) if (camo_ids[i]) g_order[g_order_n++] = camo_ids[i];
    static const uint32_t kGame[] = {AO_ARCTIC, AO_ARCTIC_CAMO, AO_DESERT, AO_DESERT_CAMO, AO_FOREST, AO_FOREST_CAMO, AO_URBAN, AO_URBAN_CAMO, AO_VENUS, AO_NIGHT};
    for (size_t i = 0; i < sizeof kGame / sizeof kGame[0]; i++) g_order[g_order_n++] = kGame[i];
    return 0;
}
