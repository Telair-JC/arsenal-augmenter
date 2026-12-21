/* Helldiver Camo, Quicksilver and Quicksilver Camo: copies of Arctic Camo (weapon paint 0x5D125795) with the Helldiver Classic Solid colours and the
 * olive-gold camo tones of Venus Solid's 7918 colour table. The recoloured material LUTs are in hellforge-data.json
 * (package telair/arsenal_augmenter/patterns); this file swaps them for Arctic's and adds the patterns. With no weapons given, HellForge offers
 * each on every weapon that offers Arctic Camo; the weapons this mod gives mastery packages get them from its own camo code. */
#include <stdio.h>
#include <stddef.h>
#include "hellforge_mod.h"
#include "hotfixer_camos.h"

#define PATTERN_ROOT "telair/arsenal_augmenter"

static const uint64_t kArcticLuts[] = {
    0xB0BFC364B70A43D4ull,
    0xCDA094196416D7F2ull,
    0xC5305E01494E8621ull,
    0x3E584C6C46903BE8ull,
    0x5F6C25316AFD1837ull,
    0xEF578F5A202FF319ull,
    0xB7A58DB8485A0574ull,
};
#define LUT_COUNT (sizeof kArcticLuts / sizeof kArcticLuts[0])
#define COUNT_OF(a) (sizeof (a) / sizeof (a)[0])

static uint32_t add_one(const HfApi* hf, HfMod* mod, const char* lutPrefix, const char* name, const char* text, const char* desc, const float (*swatch)[3], size_t swatchCount)
{
    HfTextureSwap swaps[LUT_COUNT];
    for (size_t i = 0; i < LUT_COUNT; i++)
    {
        char n[112];
        snprintf(n, sizeof n, PATTERN_ROOT "/patterns/%s_%016llx", lutPrefix, (unsigned long long)kArcticLuts[i]);
        swaps[i] = (HfTextureSwap){kArcticLuts[i], hf->resource_hash(n)};
    }
    HfPattern p = {sizeof p};
    p.base = 0x5D125795u;                        /* Arctic Camo, a weapon paint */
    p.name = name;
    p.name_text = text;
    p.description = desc;
    p.swaps = swaps;
    p.swap_count = LUT_COUNT;
    p.colours = swatch;
    p.colour_count = (uint32_t)swatchCount;
    uint32_t id = hf->add_pattern(mod, &p);     /* weapons NULL: every weapon that offers Arctic Camo */
    hf->log(mod, "%s: add_pattern %s %08x", text, id ? "ok" : "FAILED", id);
    return id;
}

int hotfixer_camos_init(const HfApi* hf, HfMod* mod, uint32_t* ids)
{
    int added = 0;
    for (int i = 0; i < HOTFIXER_CAMO_COUNT; i++) ids[i] = 0;
    if (hf->version < 18 || hf->size < offsetof(HfApi, add_pattern) + sizeof(void*)) { hf->log(mod, "the camos need SDK 18"); return 0; }
    /* The cards' swatches, linear RGB. A card is a square cut into four triangles, each in two halves: eight slices, listed clockwise from the right triangle's
     * upper half (right, right, bottom right, bottom left, left, left, top left, top right). Fewer colours share the slices: 4 colours take two slices each, 2 colours four.
     * Helldiver Camo: Helldiver Classic's two colours (light on the right, dark elsewhere; estimated from the card in game), with the bottom triangle split into
     * yellow (bottom right) and gold (bottom left), the first two of Helldiver Camo's camo tones (sRGB 213,208,122 and 196,179,49) */
    static const float swatchHC[][3] = {{0.606f, 0.560f, 0.547f}, {0.606f, 0.560f, 0.547f}, {0.667969f, 0.628906f, 0.195313f}, {0.550781f, 0.453125f, 0.031250f}, {0.129f, 0.125f, 0.105f}, {0.129f, 0.125f, 0.105f}, {0.129f, 0.125f, 0.105f}, {0.129f, 0.125f, 0.105f}};
    /* Quicksilver has no camo tones, so its card shows its greys and silvers: gunmetal grey, then silvers from its table 1 (sRGB 184,185,186 / 225,221,217 / 158,159,159) */
    static const float swatchQ[][3] = {{0.200f, 0.200f, 0.200f}, {0.480469f, 0.484375f, 0.488281f}, {0.750000f, 0.726562f, 0.691406f}, {0.343750f, 0.347656f, 0.347656f}};
    /* Quicksilver Camo's card: Quicksilver's dark grey on the right and light silver on the left, the whole top triangle in its darker silver, and the bottom triangle
     * split into yellow (bottom right) and gold (bottom left) */
    static const float swatchQC[][3] = {{0.200f, 0.200f, 0.200f}, {0.200f, 0.200f, 0.200f}, {0.667969f, 0.628906f, 0.195313f}, {0.550781f, 0.453125f, 0.031250f},
                                        {0.750000f, 0.726562f, 0.691406f}, {0.750000f, 0.726562f, 0.691406f}, {0.343750f, 0.347656f, 0.347656f}, {0.343750f, 0.347656f, 0.347656f}};
    ids[0] = add_one(hf, mod, "lut", PATTERN_ROOT "/helldiver_camo", "Helldiver Camo",
                     "Arctic Camo shapes in Helldiver grey and olive-gold.", swatchHC, COUNT_OF(swatchHC));
    /* Quicksilver: a copy of Helldiver Camo, edited table by table, without the camo tones (columns 16-19) and with the camo layer
     * (row 1 column 21) switched off */
    ids[1] = add_one(hf, mod, "lutq", PATTERN_ROOT "/quicksilver", "Quicksilver",
                     "Arctic Camo shapes in Helldiver colours, without camo tones.", swatchQ, COUNT_OF(swatchQ));
    /* Quicksilver Camo: Quicksilver with Helldiver Camo's camo tones and camo layer (row 1, columns 16-19 and 21) on tables 1 to 5; its swatch has a yellow and a gold half in the bottom triangle */
    ids[2] = add_one(hf, mod, "lutqc", PATTERN_ROOT "/quicksilver_camo", "Quicksilver Camo",
                     "Quicksilver's silvers with Helldiver Camo's olive-gold camo tones.", swatchQC, COUNT_OF(swatchQC));
    for (int i = 0; i < HOTFIXER_CAMO_COUNT; i++) if (ids[i]) added++;
    return added;
}
