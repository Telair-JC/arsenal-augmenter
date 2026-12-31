/* Arsenal Augmenter (local.arsenal-augmenter). Written from scratch against the HellForge SDK headers; cJSON (MIT) parses the files.
 *
 * What a weapon offers in the armory is its mastery package: one catalogue row per attachment (itemId the shared
 * attachment card, mixId Child(attachment, weapon)), named by the package as a free reward or as an unlock with a level
 * and a requisition cost. HellForge's local backend serves both files to the game and checks purchases against them.
 *
 * This mod, each time it runs, makes the AR-23 Liberator's rows and package entries match the table below (an entry
 * that is already as it should be is left alone; nothing else in the files is touched). The first time it changes a
 * file it keeps a copy of it next to it (<name>.arsenal-augmenter-original). The backend may already have read the
 * files by the time this runs: the log says when the files changed and HellForge needs a restart to serve them.
 *
 * It also owns the free ones for the session (the game's own add, no popup, no backend request) and gives the two Fast
 * magazine cards their own names: a card's name texts are shared by the plain magazine of the same size, so the two
 * cards get text ids of their own, answered from the game's text function. */
#include "hellforge_mod.h"
#include "hellforge_globals.h"
#include "hellforge_functions.h"
#include "cJSON.h"
#include "hotfixer_camos.h"
#include "armory_order.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include <stdarg.h>
#include <stddef.h>
static void xb_tick(HfMod* mod);
static void xp_snd_drain(HfMod* mod);
static void xp_snd_install(HfMod* mod);
static void xb_on_mission(HfMod* mod, int ended);
static void xb_on_screen(uint32_t presenter, uint32_t last);

#define LIBERATOR 2852344585u           /* AR-23 Liberator */
#define CARBINE 1160920394u             /* AR-23A Liberator Carbine */
#define CONCUSSIVE 376039023u           /* AR-23C Liberator Concussive */
#define PENETRATOR 1676113140u          /* AR-23P Liberator Penetrator */
#define PACIFIER 3623018063u            /* AR-32 Pacifier */
#define SUPPRESSOR 2643754746u          /* AR-59 Suppressor */
#define COYOTE 400301984u               /* AR-2 Coyote */
#define TENDERIZER 1920374015u          /* AR-61 Tenderizer */
#define ADJUDICATOR 2640366401u         /* BR-14 Adjudicator */
#define AMENDMENT 3757606668u           /* R-2 Amendment */
#define DEADEYE 2104346664u             /* R-6 Deadeye */
#define DILIGENCE 2307301438u           /* R-63 Diligence */
#define COUNTER_SNIPER 924530093u       /* R-63CS Diligence Counter Sniper */
#define CENSOR 838686177u               /* R-72 Censor */
#define HYENA 2232169940u               /* R-4 Hyena */
#define KNIGHT 2161995568u              /* MP-98 Knight */
#define GALLANT 539671360u              /* SMG-203 Gallant */
#define DEFENDER 2821209932u            /* SMG-37 Defender */
#define STOKER 2011243293u              /* SMG/FLAM-34 Stoker */
#define REPRIMAND 725205791u            /* SMG-32 Reprimand */
#define PUMMELER 942049262u             /* SMG-72 Pummeler */
#define BREAKER_INCENDIARY 3068666625u  /* SG-225IE Breaker Incendiary */
#define BREAKER 1182300424u             /* SG-225 Breaker */
#define BREAKER_SPRAY 3814689025u       /* SG-225SP Breaker Spray&Pray */
#define DOUBLE_FREEDOM 3417185725u      /* DBS-2 Double Freedom */
#define CROSSBOW 1942567317u            /* CB-9 Exploding Crossbow */
#define ERUPTOR 339272294u              /* R-36 Eruptor */
#define SCYTHE 3866352840u              /* LAS-5 Scythe */
#define TRIDENT 2870692210u             /* LAS-13 Trident */
#define SCORCHER 925809350u             /* PLAS-1 Scorcher */
#define PURIFIER 2887941494u            /* PLAS-101 Purifier */
#define DOMINATOR 2121387072u           /* JAR-5 Dominator */
#define SAI 4101644410u                 /* LAS-12 Sai */
#define REDEEMER 3981773112u            /* P-19 Redeemer (a secondary: no level package, so everything is free for now) */
#define SLUGGER 2246547985u             /* SG-8S Slugger */
#define CE96 0xD279077Du                /* CE-96 Lasgun (HELLDIVERS X DUNE warbond): a weapon HellForge adds at run time, a copy of the Scythe */
#define REQUISITION 3608481516u         /* the currency of every unlock's cost */
#define TEMPLATE_CARD 1271084501u       /* the Liberator's Muzzle Brake: its row is the shape of a new one */

/* 0.21.17 puts the P/40-K Bolt Pistol back (camos only: its unit has no attach_optic joint yet). It is the 65th mastery package
 * (the game's 56 and nine of this mod's), and 0.21.8 and 0.21.9 crashed on start with it; 0 leaves it out again. */
#define WITH_BOLT 1
/* 0.26.29: AA_DIAG 1 keeps the diagnostics (the F4 trace window and its dumps, the mesh / material dumps, the probe lines); the release build sets it to 0 and
 * the diagnostics are compiled out (tracing() is then always 0, F4 does nothing, no dump runs). */
#ifndef AA_DIAG
#define AA_DIAG 0
#endif
#if !AA_DIAG
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
/* 0.22.4: the twelve other secondaries (Falchion, Loyalist, Breacher, Grenade Pistol, Crisper, Bushwhacker, Stim Pistol, Missile Pistol, Mist,
 * SOCOM, Veto, Warrant), packages 65 to 76; 0 leaves them out again if the game crashes on start with that many. */
#define WITH_MORE 1
/* 0.24.0: the primaries the game gives no mastery package (9 of them), packages 77 to 85; 0 leaves them out again. */
#define WITH_PRIMARIES 1
typedef struct Rule { uint32_t card; int free; int level; uint32_t cost; } Rule;

/* free: a reward at `level` (1: owned from the start); else an unlock at `level` for `cost` requisition. */
static const Rule kRules[] = {
    {1912336268u, 0, 15, 7000},      /* Extended Fastreload magazine */
    {3749613112u, 0, 11, 7000},      /* Short Magazine (the game's own, moved from level 14) */
    {1606167690u, 0, 19, 13000},     /* Standard Fastreload magazine (shown as Short Fast Magazine) */
    {1271084501u, 0, 12, 5000},      /* the Liberator's own Muzzle Brake, as the game has it */
    {1713239419u, 0, 6, 5000},       /* 1.5x Tube Red Dot */
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {1820737569u, 0, 12, 7000},      /* 45-Degree Vertical Foregrip */
};
#define RULE_COUNT (sizeof kRules / sizeof kRules[0])

/* Attachments the Liberator's armory no longer offers: their package entries are taken out (the catalogue rows stay, so
 * a pick already saved on one never names a missing item). */
static const uint32_t kHidden[] = {
    3495923668u,   /* 5.5mm Naked muzzle (an earlier version of this mod offered it) */
    4228274624u,   /* Shotgun Risk (no model of its own: it showed as nothing in game) */
    1351960918u,   /* the Penetrator's Muzzle Brake (an earlier version offered it) */
};
#define HIDDEN_COUNT (sizeof kHidden / sizeof kHidden[0])

/* The AR-23A Liberator Carbine gets the Liberator's attachments it does not have yet (its own stay as the game has them). */
static const Rule kCarbineRules[] = {
    {841650739u, 0, 19, 13000},      /* 2x Tube Red Dot */
    {1942625118u, 0, 6, 5000},       /* the Liberator's Extended Magazine */
    {3749613112u, 0, 11, 7000},      /* Short Magazine (the plain one) */
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {1820737569u, 0, 12, 7000},      /* 45-Degree Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
};

/* The Concussive keeps its own Short Magazine, 1.5x Tube Red Dot and Iron Sights (it has them); it has no muzzle slot. */
static const Rule kConcussiveRules[] = {
    {1912336268u, 0, 15, 7000},      /* Extended Fastreload magazine */
    {1606167690u, 0, 19, 13000},     /* Standard Fastreload magazine */
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {1820737569u, 0, 12, 7000},      /* 45-Degree Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
};

/* The Penetrator keeps its own Short Magazine and Iron Sights; it gets the Liberator's Muzzle Brake and 1.5x Tube Red Dot. */
static const Rule kPenetratorRules[] = {
    {1181917201u, 0, 8, 7000},       /* Holographic Sight (the game has it at level 9: moved to the Liberator's level) */
    {1912336268u, 0, 15, 7000},      /* Extended Fastreload magazine */
    {1606167690u, 0, 19, 13000},     /* Standard Fastreload magazine */
    {1271084501u, 0, 12, 5000},      /* the Liberator's Muzzle Brake */
    {1713239419u, 0, 6, 5000},       /* 1.5x Tube Red Dot */
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {1820737569u, 0, 12, 7000},      /* 45-Degree Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
};

/* The other rifles: the Laser Sight, Flashlight and Advanced grips for all of them (the Suppressor has its own Laser Sight),
 * then what was picked for each. Muzzle brakes and magazines name the card of the weapon they are copied from. */
static const Rule kPacifierRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {1713239419u, 0, 7, 5000},       /* 1.5x Tube Red Dot */
    {1271084501u, 0, 3, 5000},       /* the Liberator's Muzzle Brake */
};
static const Rule kSuppressorRules[] = {
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {841650739u, 0, 19, 13000},      /* 2x Tube Red Dot */
    {1606167690u, 0, 19, 7000},      /* the Carbine's Standard Fastreload (Short Fast Magazine) */
    {1912336268u, 0, 14, 7000},      /* Extended Fastreload (Extended Fast Magazine) */
};
static const Rule kCoyoteRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {841650739u, 0, 19, 13000},      /* 2x Tube Red Dot */
    {1271084501u, 0, 7, 5000},       /* the Liberator's Muzzle Brake */
};
static const Rule kTenderizerRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {3694088764u, 0, 3, 5000},       /* the SMG-37 Defender's level 13 Muzzle Brake */
    {1820737569u, 0, 17, 7000},      /* 45-Degree Vertical Foregrip */
};
static const Rule kAdjudicatorRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {3694088764u, 0, 3, 5000},       /* the SMG-37 Defender's level 13 Muzzle Brake */
};

/* The marksman rifles. Cards: 841650739 2x Tube Red Dot (the Liberator's), 1742775424 10x Sniper Scope and 2370477132 Muzzle Brake
 * (the Counter Sniper's own), 1485903299 Iron Sights (the Diligence's), and the Counter Sniper's grips: 3441477456 Vertical
 * Foregrip, 3207983096 Angled Foregrip, 2934027845 Flashlight Vertical Foregrip, 362157 Laser Sight Angled Foregrip. */
static const Rule kAmendmentRules[] = {
    {841650739u, 0, 4, 5000},        /* 2x Tube Red Dot */
};
static const Rule kDeadeyeRules[] = {
    {841650739u, 0, 6, 5000},        /* 2x Tube Red Dot */
};
static const Rule kDiligenceRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {841650739u, 0, 6, 5000},        /* 2x Tube Red Dot */
    {1742775424u, 0, 16, 13000},     /* 10x Sniper Scope (the Counter Sniper's) */
    {2370477132u, 0, 8, 5000},       /* the Counter Sniper's Muzzle Brake */
};
static const Rule kCounterSniperRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {841650739u, 0, 6, 5000},        /* 2x Tube Red Dot */
    {1485903299u, 0, 22, 13000},     /* Iron Sights (the Diligence's) */
};
static const Rule kCensorRules[] = {
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip (it has its own Laser Sight) */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {841650739u, 0, 6, 5000},        /* 2x Tube Red Dot */
};
static const Rule kHyenaRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {2370477132u, 0, 4, 5000},       /* the Counter Sniper's Muzzle Brake */
    {3441477456u, 0, 6, 5000},       /* Vertical Foregrip (the Counter Sniper's) */
    {3207983096u, 0, 13, 7000},      /* Angled Foregrip */
    {2934027845u, 0, 17, 7000},      /* Flashlight Vertical Foregrip */
    {362157u, 0, 23, 7000},          /* Laser Sight Angled Foregrip */
};

/* The submachine guns. A weapon that already has a card keeps its own level and price: no rule for it here. Cards: 3207983096
 * Angled Foregrip and 362157 Laser Sight Angled Foregrip (the Defender's), 1820737569 45-Degree Foregrip (the Liberator's),
 * 1713239419 1.5x Tube Red Dot and 841650739 2x Tube Red Dot (the Defender's). */
static const Rule kKnightRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {3207983096u, 0, 6, 5000},       /* Angled Foregrip */
    {362157u, 0, 19, 7000},          /* Laser Sight Angled Foregrip */
    {1820737569u, 0, 14, 7000},      /* 45-Degree Foregrip */
};
static const Rule kGallantRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {3207983096u, 0, 6, 5000},       /* Angled Foregrip */
    {362157u, 0, 19, 7000},          /* Laser Sight Angled Foregrip */
    {1820737569u, 0, 13, 7000},      /* 45-Degree Foregrip */
};
static const Rule kDefenderRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {1820737569u, 0, 12, 7000},      /* 45-Degree Foregrip (its own Angled and Laser Angled stay as the game has them) */
};
/* The SMG/FLAM-34 Stoker (0.21.24): the SMG-37 Defender's Flash Hider (card 1589856681, the 12mm one; the Stoker's own muzzles are
 * 12mm too) at level 8, 5,000. */
static const Rule kStokerRules[] = {
    {1589856681u, 0, 8, 5000},       /* the SMG-37 Defender's Flash Hider */
};
/* 0.27.2: the Stoker's Combat 4x Scope (card 3905063732, the game has it at level 9) is taken out: hidden removes it from the mastery package. */
static const uint32_t kStokerHidden[] = {3905063732u /* Combat 4x Scope */};
static const Rule kReprimandRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {841650739u, 0, 4, 5000},        /* 2x Tube Red Dot */
    {3207983096u, 0, 6, 5000},       /* Angled Foregrip */
    {362157u, 0, 19, 7000},          /* Laser Sight Angled Foregrip */
    {1820737569u, 0, 14, 7000},      /* 45-Degree Foregrip */
    /* 0.27.1: the muzzles: the Reprimand's own three (the Defender's 12mm Flash Hider, card 381269619, the Defender's level 13 brake) plus the
     * Counter Sniper's Muzzle Brake, spread over levels 1 / 8 / 14 / 21 (5, 10, 15 and 20 are the camo levels). No Muzzle stays free at level 1. */
    {1589856681u, 1, 1, 0},          /* the SMG-37 Defender's 12mm Flash Hider (free at level 1; the game has it at level 2) */
    {381269619u, 0, 8, 5000},        /* the third SMG muzzle (the game has it at level 23) */
    {3694088764u, 0, 14, 7000},      /* the SMG-37 Defender's Muzzle Brake (the game has it at level 13) */
    {2370477132u, 0, 21, 13000},     /* the Counter Sniper's Muzzle Brake */
};
static const Rule kPummelerRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {1713239419u, 0, 4, 5000},       /* 1.5x Tube Red Dot */
};

/* The shotguns. A weapon that already has a card keeps its own level and price. The Breaker and the Spray&Pray already have
 * the Vertical, Angled, Flashlight Vertical and Laser Angled grips; the Incendiary gets the Vertical Foregrip as the SG-225
 * Breaker has it (level 3, 3,000) and the Angled and Laser Angled grips at the levels asked for. */
static const Rule kBreakerRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {1820737569u, 0, 16, 7000},      /* 45-Degree Foregrip */
};
static const Rule kBreakerIncendiaryRules[] = {
    /* 0.22.6: everything the SG-225 Breaker has for the underbarrel, at the Breaker's own levels and prices: its four grips
     * (Vertical L3, Angled L7, the two others L17 and L21) and the five this mod gives the Breaker. The Incendiary's model now has the
     * Breaker's rail and no foregrip of its own (the joint offsets in this mod's data folder), so they sit right. */
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {3441477456u, 0, 3, 3000},       /* Vertical Foregrip (the Breaker's level and price) */
    {3207983096u, 0, 7, 5000},       /* Angled Foregrip */
    {2934027845u, 0, 17, 7000},      /* the Breaker's level-17 grip */
    {362157u, 0, 21, 7000},          /* the Breaker's level-21 grip */
    {1820737569u, 0, 16, 7000},      /* 45-Degree Foregrip */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
};
static const Rule kDoubleFreedomRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
};
static const Rule kSluggerRules[] = {
    {841650739u, 0, 11, 7000},       /* 2x Tube Red Dot */
    {3905063732u, 0, 16, 13000},     /* Combat 4x Scope */
};

/* Explosive, laser, plasma and flame primaries. Cards: 2003229240 No Optics (the Coyote's), A
 * weapon that already has a card keeps its own level and price. The crossbow and the Sai have no underbarrel slot in the
 * game's attachment data, so they get nothing for it. */
static const Rule kCrossbowRules[] = {
    {2003229240u, 1, 1, 0},          /* No Optics */
    {2898351644u, 1, 1, 0},          /* No Underbarrel (its underbarrel slot is opened by hand: see open_underbarrel) */
    {3651359518u, 1, 1, 0},          /* Laser Sight W/ Flashlight */
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {3207983096u, 0, 7, 5000},       /* Angled Foregrip */
    {362157u, 0, 16, 7000},          /* Laser Sight Angled Foregrip */
};
static const Rule kSaiRules[] = {
    {2898351644u, 1, 1, 0},          /* No Underbarrel (its underbarrel slot is opened by hand: see open_underbarrel) */
    {3651359518u, 1, 1, 0},          /* Laser Sight W/ Flashlight */
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {3207983096u, 0, 7, 5000},       /* Angled Foregrip */
    {362157u, 0, 16, 7000},          /* Laser Sight Angled Foregrip */
};
/* The Advanced Angled Foregrip was offered on these two in 0.12.2 and taken out again: hidden removes it from installs that have it. */
static const uint32_t kAdvAngledHidden[] = {4238472878u};
/* The P-19 Redeemer. A secondary has no mastery package in the game's data, so this mod makes one (kNewPackages) and the
 * game builds the weapon's mastery record from it. Level 1 (free): its own optic, magazine and underbarrel, and No Optics,
 * No Muzzle, Laser Sight and the Laser Sight + Flashlight. Cards: 75735786 the 9mm Flash Hider, 2572716802 the 9mm
 * Compensator, 2993266867 the Extended Magazine, 1351960918 the Penetrator's Muzzle Brake, 2370477132 the Counter
 * Sniper's. */
static const Rule kRedeemerRules[] = {
    {1184838873u, 1, 1, 0},          /* Pistol Reflex Sight (its own optic: it had no catalogue row, so it could not be picked again) */
    {2003229240u, 1, 1, 0},          /* No Optics */
    {175121524u, 1, 1, 0},           /* No Muzzle */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2898351644u, 1, 1, 0},          /* No Underbarrel */
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {3651359518u, 1, 1, 0},          /* Laser Sight W/ Flashlight */
    {2993266867u, 1, 1, 0},          /* Extended Magazine (its only magazine) */
    {3885038159u, 0, 3, 3000},       /* Reflex Sight Mk II */
    {75735786u, 0, 6, 5000},         /* 9mm Flash Hider */
    {1713239419u, 0, 8, 7000},       /* 1.5x Tube Sight */
    {1351960918u, 0, 12, 5000},      /* the Penetrator's Muzzle Brake */
    {1181917201u, 0, 14, 7000},      /* Holographic Sight */
    {2572716802u, 0, 16, 7000},      /* 9mm Compensator */
    {841650739u, 0, 18, 7000},       /* 2x Tube Red Dot Sight */
    {2370477132u, 0, 22, 13000},     /* the Counter Sniper's Muzzle Brake */
    /* Camos: the game's 12 weapon paints, at the levels and prices a rifle's paints have (a paint is a catalogue item of the
     * weapon like an attachment; the paint slot, 3, is opened for the Redeemer in kSlotJobs). */
    {2163992125u, 1, 1, 0},          /* Default */
    {3171207820u, 1, 1, 0},          /* Helldiver Classic Solid */
    {2489864848u, 0, 5, 3000},       /* Arctic Solid */
    {1561483157u, 0, 5, 3000},       /* Arctic Camo */
    {2193826825u, 0, 10, 5000},      /* Desert Solid */
    {1184973026u, 0, 10, 5000},      /* Desert Camo */
    {1744913886u, 0, 15, 7000},      /* Forest Solid */
    {2406718068u, 0, 15, 7000},      /* Forest Camo */
    {3320985152u, 0, 20, 13000},     /* Urban Solid */
    {2532555742u, 0, 20, 13000},     /* Urban Camo */
    {3096671213u, 0, 25, 13000},     /* Night Solid */
    {1535866827u, 0, 25, 13000},     /* Venus Solid */
};
static uint8_t g_pkg_fresh[32];   /* a package this launch added to the file: HellForge's backend started before that, so the game was served without it */
/* The Arctic Camo copy 0.21.5 to 0.21.7 tested (HellForge's own pattern): its package entry is taken out again. */
static const uint32_t kRedeemerHidden[] = {3737944571u};

/* The rule lists the other secondaries share. A secondary has no mastery package in the game's data, so each gets one made
 * (kNewPackages), levels and XP copied from the Liberator's. Level 1 entries are free and owned from the start. */
#define PAINT_RULES \
    {2163992125u, 1, 1, 0},          /* Default */ \
    {3171207820u, 1, 1, 0},          /* Helldiver Classic Solid */ \
    {2489864848u, 0, 5, 3000},       /* Arctic Solid */ \
    {1561483157u, 0, 5, 3000},       /* Arctic Camo */ \
    {2193826825u, 0, 10, 5000},      /* Desert Solid */ \
    {1184973026u, 0, 10, 5000},      /* Desert Camo */ \
    {1744913886u, 0, 15, 7000},      /* Forest Solid */ \
    {2406718068u, 0, 15, 7000},      /* Forest Camo */ \
    {3320985152u, 0, 20, 13000},     /* Urban Solid */ \
    {2532555742u, 0, 20, 13000},     /* Urban Camo */ \
    {3096671213u, 0, 25, 13000},     /* Night Solid */ \
    {1535866827u, 0, 25, 13000}      /* Venus Solid */
#define UNDERBARREL_RULES \
    {2898351644u, 1, 1, 0},          /* No Underbarrel */ \
    {3444949128u, 1, 1, 0},          /* Laser Sight */ \
    {3651359518u, 1, 1, 0},          /* Laser Sight W/ Flashlight */ \
    {796607639u, 1, 1, 0}            /* Flashlight */
#define MUZZLE_RULES \
    {175121524u, 1, 1, 0},           /* No Muzzle */ \
    {75735786u, 0, 6, 5000},         /* 9mm Flash Hider */ \
    {1351960918u, 0, 12, 5000},      /* the Penetrator's Muzzle Brake */ \
    {2572716802u, 0, 16, 7000},      /* 9mm Compensator */ \
    {2370477132u, 0, 22, 13000}      /* the Counter Sniper's Muzzle Brake */
#define OPTICS_RULES \
    {2003229240u, 1, 1, 0},          /* No Optics */ \
    {3885038159u, 0, 3, 3000},       /* Reflex Sight Mk II */ \
    {1713239419u, 0, 8, 7000},       /* 1.5x Tube Sight */ \
    {1181917201u, 0, 14, 7000},      /* Holographic Sight */ \
    {841650739u, 0, 18, 7000},       /* 2x Tube Red Dot Sight */ \
    {3905063732u, 0, 22, 13000}      /* Combat 4x Scope */
#define PISTOL_REFLEX {1184838873u, 1, 1, 0}   /* Pistol Reflex Sight */
static const Rule kPeacemakerRules[] = { UNDERBARREL_RULES, MUZZLE_RULES,                    /* P-2 Peacemaker */
    {2003229240u, 1, 1, 0},          /* No Optics */
    PISTOL_REFLEX, PAINT_RULES };
static const Rule kVerdictRules[] = { UNDERBARREL_RULES, MUZZLE_RULES, {2003229240u, 1, 1, 0},
    {3885038159u, 0, 4, 3000}, {1713239419u, 0, 9, 7000}, {1181917201u, 0, 14, 7000}, {841650739u, 0, 19, 7000}, PAINT_RULES };         /* P-113 Verdict */
static const Rule kSenatorRules[] = { UNDERBARREL_RULES, OPTICS_RULES, PAINT_RULES };         /* P-4 Senator */
static const Rule kDaggerRules[] = { UNDERBARREL_RULES, PISTOL_REFLEX, OPTICS_RULES, PAINT_RULES };   /* LAS-7 Dagger: its own optic is the Pistol Reflex Sight */
/* LAS-58 Talon: its own optic is the Pistol Reflex Sight. "No Optics" is not offered (0.28.10): the sight is part of the weapon and
 * "No Optics" left it showing (clear_optics_unit() could not change the weapon's optics_unit). The levels are those of 0.21.11. */
static const Rule kTalonRules[] = {
    UNDERBARREL_RULES,               /* the Dagger's underbarrel options, free at level 1 (0.21.25) */
    PISTOL_REFLEX,
    {3885038159u, 0, 3, 3000},       /* Reflex Sight Mk II */
    {1713239419u, 0, 8, 7000},       /* 1.5x Tube Sight */
    {1181917201u, 0, 14, 7000},      /* Holographic Sight */
    {841650739u, 0, 18, 7000},       /* 2x Tube Red Dot Sight */
    {3905063732u, 0, 22, 13000},     /* Combat 4x Scope */
    PAINT_RULES };
/* taken out and kept in hidden, which removes them from installs that have them: the Reflex Sight (offered by 0.21.13 only) and No Optics (0.28.10) */
static const uint32_t kTalonHidden[] = {3073392033u /* Reflex Sight (0.21.13 only) */, 2003229240u /* No Optics */};
static const Rule kUltimatumRules[] = {                                                        /* GP-20 Ultimatum: its own optic is the Reflex Sight (Mk I) */
    {3073392033u, 1, 1, 0},          /* Reflex Sight (Mk I): free at level 1 */
    {3885038159u, 0, 3, 3000},       /* Reflex Sight Mk II */
    {1713239419u, 0, 8, 7000},       /* 1.5x Tube Sight */
    {1181917201u, 0, 14, 7000},      /* Holographic Sight */
    {841650739u, 0, 18, 7000},       /* 2x Tube Red Dot Sight */
    {3905063732u, 0, 22, 13000},     /* Combat 4x Scope */
    PAINT_RULES };
/* "No Optics" is not offered on the Ultimatum or the Re-Educator (0.21.24): the sight is part of the weapon and "No Optics" left it
 * showing. Earlier versions offered it, so it is taken out of installs that have it. */
static const uint32_t kNoOpticsHidden[] = {2003229240u /* No Optics */};
static const Rule kReEducatorRules[] = {                                                       /* P-35 Re-Educator */
    {2898351644u, 1, 1, 0},          /* No Underbarrel */
    {3444949128u, 1, 1, 0},          /* Laser Sight (its own underbarrel) */
    {3651359518u, 1, 1, 0},          /* Laser Sight W/ Flashlight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {3885038159u, 1, 1, 0},          /* Reflex Sight Mk II (its own optic) */
    {1713239419u, 0, 8, 7000},       /* 1.5x Tube Sight */
    {1181917201u, 0, 14, 7000},      /* Holographic Sight */
    {841650739u, 0, 18, 7000},       /* 2x Tube Red Dot Sight */
    {3905063732u, 0, 22, 13000},     /* Combat 4x Scope */
    PAINT_RULES };

/* 0.22.4: the other secondaries. Camos for all; the new attachment picks at levels spread evenly (4 unlocks: 4/9/14/19 for optics, 5/10/15/20 for muzzles). */
#define OPTICS_RULES_C \
    {2003229240u, 1, 1, 0},          /* No Optics */ \
    {1184838873u, 1, 1, 0},          /* Pistol Reflex Sight */ \
    {3885038159u, 0, 4, 3000},       /* Reflex Sight Mk II */ \
    {1713239419u, 0, 9, 7000},       /* 1.5x Tube Sight */ \
    {1181917201u, 0, 14, 7000},      /* Holographic Sight */ \
    {841650739u, 0, 19, 7000}        /* 2x Tube Red Dot Sight */
#define MUZZLE_RULES_C \
    {175121524u, 1, 1, 0},           /* No Muzzle */ \
    {75735786u, 0, 5, 5000},         /* 9mm Flash Hider */ \
    {1351960918u, 0, 10, 5000},      /* the Penetrator's Muzzle Brake */ \
    {2572716802u, 0, 15, 7000},      /* 9mm Compensator */ \
    {2370477132u, 0, 20, 13000}      /* the Counter Sniper's Muzzle Brake */
/* 0.25.0: muzzles for four primaries (levels spread: 5 / 12 / 20). No Muzzle (card 175121524) is each weapon's own barrel, free. */
#define SHOTGUN_MUZZLE_RULES \
    {175121524u, 1, 1, 0},           /* No Muzzle: the weapon's own barrel */ \
    {1671087940u, 0, 5, 3000},       /* the Punisher's 10g Half Choke */ \
    {118922575u, 0, 12, 5000},       /* the Punisher's 10g Full Choke */ \
    {3865195268u, 0, 20, 13000}      /* the Punisher's 10g Duckbill */
#define RIFLE_MUZZLE_RULES \
    {175121524u, 1, 1, 0},           /* No Muzzle: the weapon's own barrel */ \
    {1271084501u, 0, 5, 3000},       /* the Liberator's 5.5mm Muzzle Brake */ \
    {148015057u, 0, 12, 5000},       /* the Liberator's 5.5mm Flash Hider */ \
    {209531742u, 0, 20, 13000}       /* the Liberator's 5.5mm Compensator */
static const Rule kShotgunMuzzleOnlyRules[] = { SHOTGUN_MUZZLE_RULES };      /* SG-20 Halt, SG-451 Cookout */
/* 0.25.3: the M90A takes the SG-225 Breaker's 12g chokes instead of the Punisher's 10g ones (the Punisher's looked too large on it). */
#define BREAKER_CHOKE_RULES \
    {175121524u, 1, 1, 0},           /* No Muzzle: the M90A's own barrel */ \
    {434373787u, 0, 5, 3000},        /* the Breaker's 12g Half Choke */ \
    {1726804450u, 0, 12, 5000},      /* the Breaker's 12g Full Choke */ \
    {1433662981u, 0, 20, 13000}      /* the Breaker's 12g Duckbill */
static const Rule kM90AMuzzlePaintRules[] = { BREAKER_CHOKE_RULES, PAINT_RULES };   /* M90A */
static const Rule kRifleMuzzlePaintRules[] = { RIFLE_MUZZLE_RULES, PAINT_RULES };       /* MA5C, StA-52 */
static const Rule kPaintOnlyRules[] = { PAINT_RULES };                                         /* camos only */
static const Rule kGrenadePistolRules[] = { PISTOL_REFLEX,      /* no 'No Optics' (0.22.4) */
    {3885038159u, 0, 4, 3000}, {1713239419u, 0, 9, 7000}, {1181917201u, 0, 14, 7000}, {841650739u, 0, 19, 7000}, PAINT_RULES };                    /* GP-31 Grenade Pistol */
static const Rule kSocomRules[] = { {2003229240u, 1, 1, 0}, PISTOL_REFLEX,
    {3885038159u, 0, 4, 3000}, {1181917201u, 0, 14, 7000}, {3905063732u, 0, 22, 13000}, PAINT_RULES };   /* + Reflex Sight Mk II, Holographic Sight, Combat 4x Scope (0.22.5: the 2x Tube Red Dot is out, the 4x is in at level 22) */      /* M6C/SOCOM Pistol: the Redeemer's Pistol Reflex Sight */
static const Rule kMuzzlePaintRules[] = { MUZZLE_RULES_C, PAINT_RULES };                      /* P-44 Mist */
/* 0.26.30: the P-69 Veto's muzzles: the Penetrator's Muzzle Brake is out (hidden removes it from installs that have it) and the other three are spread over
 * levels 1 / 10 / 18 (the Flash Hider at level 1 is a free reward, like the other level 1 entries; the last is the Counter Sniper's Muzzle Brake at 18). */
static const Rule kVetoMuzzlePaintRules[] = {
    {175121524u, 1, 1, 0},           /* No Muzzle */
    {75735786u, 1, 1, 0},            /* 9mm Flash Hider */
    {2572716802u, 0, 10, 7000},      /* 9mm Compensator */
    {2370477132u, 0, 18, 13000},     /* the Counter Sniper's Muzzle Brake */
    PAINT_RULES };
static const uint32_t kVetoHidden[] = {1351960918u /* the Penetrator's Muzzle Brake */};
#if WITH_BOLT
static const Rule kBoltRules[] = { PAINT_RULES };                                      /* P/40-K Bolt Pistol: camos only until its unit has an attach_optic joint */
#endif
/* Weapons that get a mastery package of their own, copied from the Liberator's (levels and XP), and the package's id. A
 * row of such a weapon that the store sells for a price has it taken off, so the package is the one way to get it. */
/* 0.28.11: index is a cross-check only. The row a package is written to is found at every launch from the file the game was served (pos_resolve), so a
 * package that moves, is added or is taken out does not leave a wrong number here: the log says when this number and the file disagree. */
/* primary (XP fix): 1 for the pack's own primaries. The mission report pays the primary of the loadout, and one secondary: a weapon of this
 * list with primary set is never taken for the secondary. */
typedef struct NewPackage { uint32_t weapon, package, index; uint64_t entity; uint8_t primary; } NewPackage;
static const NewPackage kNewPackages[] = {
    {3981773112u, 0xFA57B001u, 56u, 0x3575AABC5F1F9326ull, 0}, /* P-19 Redeemer (index: where the package sits in the file, after the game's 56. 0.26.29 took 0xFA57B016 and 0xFA57B01D out of the file, so the entries after them sit one and two places lower than their ids say: the index is the file's position, not 55 + the id) */
    /* the order is the order of kWeapons: the package of each is appended to the file in that order */
    {0xA7977F98u, 0xFA57B002u, 57u, 0x05E4E5C2DB6E44A2ull, 0}, /* P-2 Peacemaker */
    {0x7386969Fu, 0xFA57B003u, 58u, 0x1A437158E1B8D2A1ull, 0}, /* P-113 Verdict */
    {0x51E62268u, 0xFA57B004u, 59u, 0x8D3D52A3B2F19402ull, 0}, /* P-4 Senator */
    {0x951D05B0u, 0xFA57B005u, 60u, 0x7B06196E90154C88ull, 0}, /* LAS-7 Dagger */
    {0x727AE1EAu, 0xFA57B006u, 61u, 0x416D053372C4E433ull, 0}, /* LAS-58 Talon */
    {0x335B8A1Au, 0xFA57B007u, 62u, 0x9EB160830321BFD6ull, 0}, /* GP-20 Ultimatum */
    {0x41B85816u, 0xFA57B008u, 63u, 0x0B882808C6F498E8ull, 0}, /* P-35 Re-Educator */
#if WITH_BOLT
    {0xC304AEBBu, 0xFA57B009u, 64u, 0xDBB6C961C59FADC1ull, 0}, /* P/40-K Bolt Pistol */
#endif
#if WITH_MORE
    {0x5473151Cu, 0xFA57B00Au, 65u, 0x5473151CAC34A407ull, 0}, /* LAS-23 Falchion */
    {0x7168A1D2u, 0xFA57B00Bu, 66u, 0xAA69A60D74A3EC54ull, 0}, /* PLAS-15 Loyalist */
    {0xEE48242Eu, 0xFA57B00Cu, 67u, 0xE91F569C2AD8AF01ull, 0}, /* P-34 Breacher */
    {0xA6C20EACu, 0xFA57B00Du, 68u, 0x52E4334E6A128CAFull, 0}, /* GP-31 Grenade Pistol */
    {0x8B7D1CAEu, 0xFA57B00Eu, 69u, 0x3F92BA65EF65CCA9ull, 0}, /* P-72 Crisper */
    {0x86F75F90u, 0xFA57B00Fu, 70u, 0x2B28E17FFED05F7Cull, 0}, /* SG-22 Bushwhacker */
    {0x40A0EC6Au, 0xFA57B010u, 71u, 0xD6B1FB05B9109353ull, 0}, /* P-11 Stim Pistol */
    {0x1565C087u, 0xFA57B011u, 72u, 0x14D5D4506056C7A4ull, 0}, /* P-33 Missile Pistol */
    {0x027DEC44u, 0xFA57B012u, 73u, 0x027DEC442CC26A90ull, 0}, /* P-44 Mist */
    {0x7854FEC9u, 0xFA57B013u, 74u, 0x4D58C77087B774C5ull, 0}, /* M6C/SOCOM Pistol */
    {0x4E3F5600u, 0xFA57B014u, 75u, 0xC780BCD79547DA0Full, 0}, /* P-69 Veto */
    {0x0C65CF53u, 0xFA57B015u, 76u, 0xCF8934FF6567A42Dull, 0}, /* P-92 Warrant */
#endif
#if WITH_PRIMARIES
    {0xCB7DB486u, 0xFA57B017u, 77u, 0x90DDC374F4E3D756ull, 1}, /* M90A Shotgun */
    {0x464E4078u, 0xFA57B018u, 78u, 0x4BA41B6F9F405CC2ull, 1}, /* StA-11 SMG */
    {0x4A493DCAu, 0xFA57B019u, 79u, 0xBE70EE0D8D44028Eull, 1}, /* M7S SMG */
    {0xCF5BB183u, 0xFA57B01Au, 80u, 0x30061F91AF477F5Eull, 1}, /* PLAS-39 Accelerator Rifle */
    {0xC7596DC3u, 0xFA57B01Bu, 81u, 0xCDF28BE026BB7D84ull, 1}, /* StA-52 Assault Rifle */
    {0x98DF943Du, 0xFA57B01Cu, 82u, 0x4DBD74F49C8FFC13ull, 1}, /* MA5C Assault Rifle */
    {0xF16B0BCFu, 0xFA57B01Eu, 83u, 0x1ABBFF60D26BA391ull, 1}, /* R/40-K Hot-shot Marksman Rifle */
#endif
};
static const Rule kEruptorRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
};
static const Rule kScytheRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {362157u, 0, 22, 13000},          /* Laser Sight Angled Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
};
static const Rule kTridentRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
};
static const Rule kPlasmaRules[] = {    /* Scorcher and Purifier */
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {841650739u, 0, 16, 13000},      /* 2x Tube Red Dot */
};
static const Rule kDominatorRules[] = {
    {3444949128u, 1, 1, 0},          /* Laser Sight */
    {796607639u, 1, 1, 0},           /* Flashlight */
    {2537525017u, 0, 24, 25000},     /* Advanced Vertical Foregrip */
    {4238472878u, 0, 24, 25000},     /* Advanced Angled Foregrip */
    {841650739u, 0, 16, 13000},      /* 2x Tube Red Dot */
    {1820737569u, 0, 14, 7000},      /* 45-Degree Foregrip */
};

typedef struct WeaponSet
{
    uint32_t weapon;
    const Rule* rules; size_t rule_count;
    const uint32_t* hidden; size_t hidden_count;
} WeaponSet;

/* 0.7.0 offered the Defender's level 3 brake by mistake: a catalogue already patched by it gets that entry taken out. */
static const uint32_t kWrongDefenderBrake[] = {1589856681u};

/* 0.7.2 took the Iron Sights off the Carbine again: a catalogue already patched by an earlier version gets them removed. */
static const uint32_t kCarbineHidden[] = {1485903299u};

static const WeaponSet kWeaponsBase[] = {
    {LIBERATOR, kRules, RULE_COUNT, kHidden, HIDDEN_COUNT},
    {CARBINE, kCarbineRules, sizeof kCarbineRules / sizeof kCarbineRules[0], kCarbineHidden, 1},
    {CONCUSSIVE, kConcussiveRules, sizeof kConcussiveRules / sizeof kConcussiveRules[0], NULL, 0},
    {PENETRATOR, kPenetratorRules, sizeof kPenetratorRules / sizeof kPenetratorRules[0], NULL, 0},
    {PACIFIER, kPacifierRules, sizeof kPacifierRules / sizeof kPacifierRules[0], NULL, 0},
    {SUPPRESSOR, kSuppressorRules, sizeof kSuppressorRules / sizeof kSuppressorRules[0], NULL, 0},
    {COYOTE, kCoyoteRules, sizeof kCoyoteRules / sizeof kCoyoteRules[0], NULL, 0},
    {TENDERIZER, kTenderizerRules, sizeof kTenderizerRules / sizeof kTenderizerRules[0], kWrongDefenderBrake, 1},
    {ADJUDICATOR, kAdjudicatorRules, sizeof kAdjudicatorRules / sizeof kAdjudicatorRules[0], kWrongDefenderBrake, 1},
    {AMENDMENT, kAmendmentRules, sizeof kAmendmentRules / sizeof kAmendmentRules[0], NULL, 0},
    {DEADEYE, kDeadeyeRules, sizeof kDeadeyeRules / sizeof kDeadeyeRules[0], NULL, 0},
    {DILIGENCE, kDiligenceRules, sizeof kDiligenceRules / sizeof kDiligenceRules[0], NULL, 0},
    {COUNTER_SNIPER, kCounterSniperRules, sizeof kCounterSniperRules / sizeof kCounterSniperRules[0], NULL, 0},
    {CENSOR, kCensorRules, sizeof kCensorRules / sizeof kCensorRules[0], NULL, 0},
    {HYENA, kHyenaRules, sizeof kHyenaRules / sizeof kHyenaRules[0], NULL, 0},
    {KNIGHT, kKnightRules, sizeof kKnightRules / sizeof kKnightRules[0], NULL, 0},
    {GALLANT, kGallantRules, sizeof kGallantRules / sizeof kGallantRules[0], NULL, 0},
    {DEFENDER, kDefenderRules, sizeof kDefenderRules / sizeof kDefenderRules[0], NULL, 0},
    {REPRIMAND, kReprimandRules, sizeof kReprimandRules / sizeof kReprimandRules[0], NULL, 0},
    {PUMMELER, kPummelerRules, sizeof kPummelerRules / sizeof kPummelerRules[0], NULL, 0},
    {STOKER, kStokerRules, sizeof kStokerRules / sizeof kStokerRules[0], kStokerHidden, 1},
    {BREAKER_INCENDIARY, kBreakerIncendiaryRules, sizeof kBreakerIncendiaryRules / sizeof kBreakerIncendiaryRules[0], NULL, 0},   /* 0.22.6: the grips are no longer hidden */
    {BREAKER, kBreakerRules, sizeof kBreakerRules / sizeof kBreakerRules[0], NULL, 0},
    {BREAKER_SPRAY, kBreakerRules, sizeof kBreakerRules / sizeof kBreakerRules[0], NULL, 0},
    {DOUBLE_FREEDOM, kDoubleFreedomRules, sizeof kDoubleFreedomRules / sizeof kDoubleFreedomRules[0], NULL, 0},
    {CROSSBOW, kCrossbowRules, sizeof kCrossbowRules / sizeof kCrossbowRules[0], kAdvAngledHidden, 1},
    {ERUPTOR, kEruptorRules, sizeof kEruptorRules / sizeof kEruptorRules[0], NULL, 0},
    {SCYTHE, kScytheRules, sizeof kScytheRules / sizeof kScytheRules[0], NULL, 0},
    {TRIDENT, kTridentRules, sizeof kTridentRules / sizeof kTridentRules[0], NULL, 0},
    {SCORCHER, kPlasmaRules, sizeof kPlasmaRules / sizeof kPlasmaRules[0], NULL, 0},
    {PURIFIER, kPlasmaRules, sizeof kPlasmaRules / sizeof kPlasmaRules[0], NULL, 0},
    {DOMINATOR, kDominatorRules, sizeof kDominatorRules / sizeof kDominatorRules[0], NULL, 0},
    {SAI, kSaiRules, sizeof kSaiRules / sizeof kSaiRules[0], kAdvAngledHidden, 1},
    {SLUGGER, kSluggerRules, sizeof kSluggerRules / sizeof kSluggerRules[0], NULL, 0},
    {0x0753EF3Eu, kShotgunMuzzleOnlyRules, sizeof kShotgunMuzzleOnlyRules / sizeof kShotgunMuzzleOnlyRules[0], NULL, 0},   /* SG-20 Halt (0.25.0) */
    {0x4EBE8680u, kShotgunMuzzleOnlyRules, sizeof kShotgunMuzzleOnlyRules / sizeof kShotgunMuzzleOnlyRules[0], NULL, 0},   /* SG-451 Cookout (0.25.0) */
    {REDEEMER, kRedeemerRules, sizeof kRedeemerRules / sizeof kRedeemerRules[0], kRedeemerHidden, 1},
    {0xA7977F98u, kPeacemakerRules, sizeof kPeacemakerRules / sizeof kPeacemakerRules[0], NULL, 0},
    {0x7386969Fu, kVerdictRules, sizeof kVerdictRules / sizeof kVerdictRules[0], NULL, 0},
    {0x51E62268u, kSenatorRules, sizeof kSenatorRules / sizeof kSenatorRules[0], NULL, 0},
    {0x951D05B0u, kDaggerRules, sizeof kDaggerRules / sizeof kDaggerRules[0], NULL, 0},
    {0x727AE1EAu, kTalonRules, sizeof kTalonRules / sizeof kTalonRules[0], kTalonHidden, sizeof kTalonHidden / sizeof kTalonHidden[0]},
    {0x335B8A1Au, kUltimatumRules, sizeof kUltimatumRules / sizeof kUltimatumRules[0], kNoOpticsHidden, sizeof kNoOpticsHidden / sizeof kNoOpticsHidden[0]},
    {0x41B85816u, kReEducatorRules, sizeof kReEducatorRules / sizeof kReEducatorRules[0], kNoOpticsHidden, sizeof kNoOpticsHidden / sizeof kNoOpticsHidden[0]},
#if WITH_BOLT
    {0xC304AEBBu, kBoltRules, sizeof kBoltRules / sizeof kBoltRules[0], NULL, 0},
#endif
#if WITH_MORE
    {0x5473151Cu, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* LAS-23 Falchion */
    {0x7168A1D2u, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* PLAS-15 Loyalist */
    {0xEE48242Eu, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* P-34 Breacher */
    {0xA6C20EACu, kGrenadePistolRules, sizeof kGrenadePistolRules / sizeof kGrenadePistolRules[0], NULL, 0},   /* GP-31 Grenade Pistol */
    {0x8B7D1CAEu, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* P-72 Crisper */
    {0x86F75F90u, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* SG-22 Bushwhacker */
    {0x40A0EC6Au, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* P-11 Stim Pistol */
    {0x1565C087u, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* P-33 Missile Pistol */
    {0x027DEC44u, kMuzzlePaintRules, sizeof kMuzzlePaintRules / sizeof kMuzzlePaintRules[0], NULL, 0},   /* P-44 Mist */
    {0x7854FEC9u, kSocomRules, sizeof kSocomRules / sizeof kSocomRules[0], NULL, 0},   /* M6C/SOCOM Pistol */
    {0x4E3F5600u, kVetoMuzzlePaintRules, sizeof kVetoMuzzlePaintRules / sizeof kVetoMuzzlePaintRules[0], kVetoHidden, 1},   /* P-69 Veto (0.26.30: own muzzle list) */
    {0x0C65CF53u, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* P-92 Warrant */
#endif
#if WITH_PRIMARIES
    {0xCB7DB486u, kM90AMuzzlePaintRules, sizeof kM90AMuzzlePaintRules / sizeof kM90AMuzzlePaintRules[0], NULL, 0},   /* M90A: levels, XP, the camos and the Punisher's muzzles (0.25.0) */
    {0x464E4078u, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* StA-11: levels, XP and the camos */
    {0x4A493DCAu, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* M7S: levels, XP and the camos */
    {0xCF5BB183u, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* PLAS-39: levels, XP and the camos */
    {0xC7596DC3u, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* StA-52: levels, XP and the camos (muzzles removed again in 0.25.5) */
    {0x98DF943Du, kRifleMuzzlePaintRules, sizeof kRifleMuzzlePaintRules / sizeof kRifleMuzzlePaintRules[0], NULL, 0},   /* MA5C: levels, XP, the camos and the Liberator's muzzles (0.25.0) */
    {0xF16B0BCFu, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0},   /* R/40-K Hot-shot: levels, XP and the camos */
#endif
};
#define WEAPON_COUNT (sizeof kWeaponsBase / sizeof kWeaponsBase[0])
/* 0.28.0: the working copy of the table: a weapon with a package of its own also gets the mod camos (camo_init) */
static WeaponSet kWeapons[sizeof kWeaponsBase / sizeof kWeaponsBase[0]];
/* 0.28.5: the CE-96 Lasgun's profile is the PLAS-39 Accelerator Rifle's: camos only, no attachment of any kind. It is not in kWeapons: the
 * weapon is not in the game's files (HellForge's copy of it is made at run time), so nothing in the files is patched for it. */
static const WeaponSet kCe96Set = {CE96, kPaintOnlyRules, sizeof kPaintOnlyRules / sizeof kPaintOnlyRules[0], NULL, 0};

/* The Arbitrator's loadout package ("assault_rifle_risk"): holds the Shotgun Risk's model, which the Liberator does not
 * load itself. */
#define RISK_PACKAGE 0xF90A06C6E291692Dull

static HfMod* g_mod;
static char g_root[1024];

#define LOG(...) HF_API(g_mod)->log(g_mod, __VA_ARGS__)
/* 0.9.6: a line that only helped while a feature was being built; written by a diagnostics build only (AA_DIAG 1) */
#define DLOG(...) do { if (AA_DIAG) LOG(__VA_ARGS__); } while (0)

/* ---- the catalogue's child ids ------------------------------------------------------------------------------------ */

static uint32_t child_of(uint32_t attachment, uint32_t weapon)
{
    const uint32_t m = 0x5BD1E995u;
    uint32_t k = attachment * m;
    k ^= k >> 24;
    return (k * m) ^ (weapon * m);
}

/* ---- files -------------------------------------------------------------------------------------------------------- */

static char* read_file(const char* path, long* size)
{
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* data = n > 0 ? (char*)malloc((size_t)n + 1) : NULL;
    if (data && fread(data, 1, (size_t)n, f) != (size_t)n) { free(data); data = NULL; }
    fclose(f);
    if (data) { data[n] = 0; *size = n; }
    return data;
}

static int write_file(const char* path, const char* data, size_t size)
{
    char temp[1100];
    snprintf(temp, sizeof temp, "%s.tmp", path);
    FILE* f = fopen(temp, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, size, f) == size;
    ok = fclose(f) == 0 && ok;
    if (!ok) { remove(temp); return 0; }
    /* 0.9.3: one step. Before, the file was deleted first and the new one renamed after: a crash or a refused rename between the two left the install
     * with no catalogue file. Now the file at `path` is the old one or the new one at every moment; when it cannot be replaced (it is open in
     * another program, say) the old one stays as it is. */
    if (!MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        LOG("could not put %s in place (Windows error %lu): the file is left as it was", path, (unsigned long)GetLastError());
        remove(temp);
        return 0;
    }
    return 1;
}

/* The install's folder: the nearest folder above the mod's own that holds catalogue/progression-data.json. */
static int find_root(void)
{
    const char* from = HF_API(g_mod)->mod_folder(g_mod);
    char dir[1024];
    if (!from || strlen(from) > 900) return 0;
    snprintf(dir, sizeof dir, "%s", from);
    for (int depth = 0; depth < 10; depth++)
    {
        char probe[1100];
        snprintf(probe, sizeof probe, "%s/catalogue/progression-data.json", dir);
        FILE* f = fopen(probe, "rb");
        if (f) { fclose(f); snprintf(g_root, sizeof g_root, "%s", dir); return 1; }
        char* cut = NULL;
        for (char* p = dir; *p; p++) if (*p == '/' || *p == '\\') cut = p;
        if (!cut) break;
        *cut = 0;
    }
    return 0;
}

/* A copy of the file as it was, kept once (only when the file is about to change). 1: there is a copy; 0: none could be kept, so the file must not be changed. */
static int keep_original(const char* path, const char* text, long size)
{
    char copy[1200];
    snprintf(copy, sizeof copy, "%s.arsenal-augmenter-original", path);
    FILE* f = fopen(copy, "rb");
    if (f) { fclose(f); return 1; }
    /* A copy kept under the name this mod's files had before the rename (<name>.attachment-access-original) is the file as it was
     * before any patch: it is carried over, instead of the file as it is now (which may already be patched). */
    char old[1200];
    long old_size = 0;
    snprintf(old, sizeof old, "%s.attachment-access-original", path);
    char* older = read_file(old, &old_size);
    if (older)
    {
        int kept = write_file(copy, older, (size_t)old_size);
        if (kept) LOG("kept %s (carried over from %s)", copy, old);
        else LOG("could not keep a copy of %s: the file is left as it is", path);
        free(older);
        return kept;
    }
    if (write_file(copy, text, (size_t)size)) { LOG("kept %s", copy); return 1; }
    LOG("could not keep a copy of %s: the file is left as it is", path);
    return 0;
}

/* ---- JSON helpers ------------------------------------------------------------------------------------------------- */

static double num(const cJSON* o, const char* key)
{
    const cJSON* v = cJSON_GetObjectItemCaseSensitive((cJSON*)o, key);
    return cJSON_IsNumber(v) ? v->valuedouble : -1.0;
}

static int has_number(const cJSON* array, uint32_t value)
{
    const cJSON* x;
    cJSON_ArrayForEach(x, array) if (cJSON_IsNumber(x) && (uint32_t)x->valuedouble == value) return 1;
    return 0;
}

/* The Liberator's mastery package: the weapon package that requires the weapon. */
static cJSON* find_package(cJSON* root, uint32_t weapon)
{
    cJSON* packages = cJSON_GetObjectItemCaseSensitive(root, "progressionPackages");
    cJSON* p;
    cJSON_ArrayForEach(p, packages)
        if (has_number(cJSON_GetObjectItemCaseSensitive(p, "requiredItems"), weapon) && num(p, "type") == 2.0) return p;
    return NULL;
}

/* ---- 0.28.11: where each of this mod's mastery packages sits in the table the game builds ---------------------------------------------- */
/* The game's package-progress table has one row for each package of progression-data.json, in the order of the file the BACKEND served.
 * That is the file as it was when HellForge started: a launch that changes the file (this mod adding or taking out a package) is served
 * the change only by the next one. HellForge keeps that copy for each session (<logs>\catalogue\progression-data.json, made before any mod
 * runs), so a package's row is its position in that copy, found here at every launch: nothing is typed in. NewPackage.index is only a
 * cross-check. A package that is not in the copy has no row this session, and nothing is written for it. Everything here only reads. */
#define POS_MAX   32
#define POS_NONE  0xFFFFFFFFu
#define IDS_MAX   512
enum { POS_UNRESOLVED = 0, POS_SESSION, POS_FILE, POS_NOSOURCE };
static uint32_t g_file_ids[IDS_MAX];     /* the ids of progression-data.json as this launch leaves it, in order */
static size_t   g_file_n;
static int      g_prog_changed;          /* this launch changed progression-data.json (the game was served the file before that) */
static uint32_t g_served_ids[IDS_MAX];   /* the ids of the file the game was served, in order */
static size_t   g_served_n;
static volatile uint32_t g_row[POS_MAX]; /* the row of package n of kNewPackages in the game's table (POS_NONE: none this session) */
static volatile int g_row_source = POS_UNRESOLVED;   /* set last: a reader that sees it set sees the rows */
static char     g_logs[1000];            /* this session's logs folder */

static int pkg_is_mine(uint32_t id) { return (id & 0xFFFFFF00u) == 0xFA57B000u; }

/* the ids of a file's progressionPackages, in order (0 for one without an id32); the count in the file, which is more than cap when ids holds only the first cap */
static size_t pkg_ids_of(const cJSON* root, uint32_t* ids, size_t cap)
{
    const cJSON* all = cJSON_GetObjectItemCaseSensitive((cJSON*)root, "progressionPackages");
    size_t n = 0;
    if (!cJSON_IsArray(all)) return 0;
    for (const cJSON* pk = all->child; pk; pk = pk->next, n++)
        if (n < cap) { double v = num(pk, "id32"); ids[n] = v >= 0.0 ? (uint32_t)v : 0u; }
    return n;
}

static int pkg_ids_of_file(const char* path, uint32_t* ids, size_t cap, size_t* count)
{
    long size = 0;
    char* text = read_file(path, &size);
    if (!text) return 0;
    cJSON* root = cJSON_Parse(text);
    free(text);
    if (!root) return 0;
    *count = pkg_ids_of(root, ids, cap);
    cJSON_Delete(root);
    return *count > 0 && *count <= cap;
}

static uint32_t pkg_pos(const uint32_t* ids, size_t n, uint32_t id)
{
    for (size_t i = 0; i < n; i++) if (ids[i] == id) return (uint32_t)i;
    return POS_NONE;
}

/* Finds each package's row, once, on the game thread after the ship is up (before any record is made). */
static void pos_resolve(void)
{
    if (g_row_source != POS_UNRESOLVED || !g_mod) return;
    const HfApi* api = HF_API(g_mod);
    const char* logs = (api->size >= offsetof(HfApi, logs_folder) + sizeof(void*) && api->logs_folder) ? api->logs_folder(g_mod) : NULL;
    int src = POS_NOSOURCE;
    g_served_n = 0;
    if (logs && logs[0] && strlen(logs) < sizeof g_logs)
    {
        char path[1100];
        size_t n = 0;
        snprintf(g_logs, sizeof g_logs, "%s", logs);
        snprintf(path, sizeof path, "%s/catalogue/progression-data.json", logs);
        if (pkg_ids_of_file(path, g_served_ids, IDS_MAX, &n)) { g_served_n = n; src = POS_SESSION; }
    }
    if (src == POS_NOSOURCE && !g_prog_changed && g_file_n)
    {
        /* no copy of the session's, but this launch left the file as it was: the file is what the backend read */
        memcpy(g_served_ids, g_file_ids, g_file_n * sizeof g_file_ids[0]);
        g_served_n = g_file_n;
        src = POS_FILE;
    }
    for (size_t n = 0; n < POS_MAX; n++) g_row[n] = POS_NONE;
    unsigned found = 0, absent = 0, off = 0;
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0] && n < POS_MAX; n++)
    {
        uint32_t at = src == POS_NOSOURCE ? POS_NONE : pkg_pos(g_served_ids, g_served_n, kNewPackages[n].package);
        g_row[n] = at;
        if (at == POS_NONE) { absent++; continue; }
        found++;
        if (at != kNewPackages[n].index)
        {
            off++;
            if (off <= 8) LOG("package %u (weapon %u): the file the game was served has it at row %u, the table says %u: row %u is used", kNewPackages[n].package, kNewPackages[n].weapon, at, kNewPackages[n].index, at);
        }
    }
    g_row_source = src;
    if (src == POS_NOSOURCE)
        LOG("package rows: this launch changed the file and no copy of the one the game was served is there to read: no level is written to a row and no record is made");
    else
        LOG("package rows: %u of this mod's %zu packages are in the file the game was served (%zu packages, read from %s); %u not in it%s", found,
            (size_t)(sizeof kNewPackages / sizeof kNewPackages[0]), g_served_n, src == POS_SESSION ? "this session's copy" : "the file itself",
            absent, absent ? " (restart HellForge once if this launch added them)" : "");
}

/* the row of package n, once pos_resolve has run; 0 when it has none */
static int pkg_row_known(size_t n, uint32_t* row)
{
    if (g_row_source == POS_UNRESOLVED || n >= POS_MAX || n >= sizeof kNewPackages / sizeof kNewPackages[0] || g_row[n] == POS_NONE) return 0;
    *row = g_row[n];
    return 1;
}

/* The newest session folder other than the current one that holds rel (by the folder's own time); out is the file's path, name the folder's first 8 characters. */
static int pos_prev_session(const char* rel, char* out, size_t cap, char* name, size_t namecap)
{
    char parent[1100], cur[160], pat[1200];
    snprintf(parent, sizeof parent, "%s", g_logs);
    size_t len = strlen(parent);
    while (len && (parent[len - 1] == '/' || parent[len - 1] == '\\')) parent[--len] = 0;
    char* cut = NULL;
    for (char* p = parent; *p; p++) if (*p == '/' || *p == '\\') cut = p;
    if (!cut) return 0;
    snprintf(cur, sizeof cur, "%s", cut + 1);
    *cut = 0;
    snprintf(pat, sizeof pat, "%s\\*", parent);
    WIN32_FIND_DATAA fd;
    FILETIME best = {0, 0};
    int found = 0;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do
    {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.' || strcmp(fd.cFileName, cur) == 0) continue;
        char f[1700];
        WIN32_FILE_ATTRIBUTE_DATA fa;
        snprintf(f, sizeof f, "%s\\%s\\%s", parent, fd.cFileName, rel);
        if (!GetFileAttributesExA(f, GetFileExInfoStandard, &fa)) continue;
        if (!found || CompareFileTime(&fd.ftLastWriteTime, &best) > 0)
        {
            best = fd.ftLastWriteTime;
            snprintf(out, cap, "%s", f);
            snprintf(name, namecap, "%.8s", fd.cFileName);
            found = 1;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return found;
}

/* Says what moved since the last launch: this mod's rows, and the game's own list of packages. */
static void pos_diff_catalogue(void)
{
    if (g_row_source == POS_NOSOURCE || g_row_source == POS_UNRESOLVED || !g_logs[0]) return;
    char path[1800], name[16];
    uint32_t prev[IDS_MAX];
    size_t pn = 0;
    if (!pos_prev_session("catalogue\\progression-data.json", path, sizeof path, name, sizeof name)) { LOG("package rows: no earlier session's copy of the file to compare with"); return; }
    if (!pkg_ids_of_file(path, prev, IDS_MAX, &pn)) { LOG("package rows: the last launch's copy (%s) could not be read: nothing to compare", name); return; }
    unsigned same = 0, moved = 0, fresh = 0, shown = 0;
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0] && n < POS_MAX; n++)
    {
        if (g_row[n] == POS_NONE) continue;
        uint32_t pp = pkg_pos(prev, pn, kNewPackages[n].package);
        if (pp == POS_NONE) fresh++;
        else if (pp == g_row[n]) same++;
        else
        {
            moved++;
            if (shown++ < 6) LOG("  package %u (weapon %u): row %u now, row %u at the last launch", kNewPackages[n].package, kNewPackages[n].weapon, g_row[n], pp);
        }
    }
    unsigned added = 0, removed = 0;
    for (size_t p = 0; p < g_served_n; p++) if (!pkg_is_mine(g_served_ids[p]) && pkg_pos(prev, pn, g_served_ids[p]) == POS_NONE) added++;
    for (size_t p = 0; p < pn; p++) if (!pkg_is_mine(prev[p]) && pkg_pos(g_served_ids, g_served_n, prev[p]) == POS_NONE) removed++;
    LOG("package rows vs the last launch (%s): %zu packages now, %zu then; this mod's: %u unchanged, %u moved, %u not there then; the game's and other mods': %u added, %u removed",
        name, g_served_n, pn, same, moved, fresh, added, removed);
    if (moved || added || removed) LOG("  the list of packages changed since the last launch: the rows above are read again at every launch, so this mod follows");
}

/* Says which weapons mods add now and which the last launch had (from each session's registered-items.json), and which of them copy a weapon this mod gives a track. */
#define REG_MAX 192
typedef struct RegWeapon { uint32_t mix, copy; char mod[48]; } RegWeapon;
static size_t reg_read(const char* path, RegWeapon* out, size_t cap)
{
    long size = 0;
    char* text = read_file(path, &size);
    if (!text) return (size_t)-1;
    cJSON* root = cJSON_Parse(text);
    free(text);
    const cJSON* items = root ? cJSON_GetObjectItemCaseSensitive(root, "items") : NULL;
    if (!cJSON_IsArray(items)) { cJSON_Delete(root); return (size_t)-1; }
    size_t n = 0;
    const cJSON* e;
    cJSON_ArrayForEach(e, items)
    {
        if (n >= cap) break;
        double m = num(e, "mixId"), c = num(e, "copyOf");
        if (m < 0.0) continue;
        out[n].mix = (uint32_t)m;
        out[n].copy = c >= 0.0 ? (uint32_t)c : 0u;
        const cJSON* s = cJSON_GetObjectItemCaseSensitive((cJSON*)e, "mod");
        snprintf(out[n].mod, sizeof out[n].mod, "%.47s", cJSON_IsString(s) && s->valuestring ? s->valuestring : "");
        n++;
    }
    cJSON_Delete(root);
    return n;
}

static int reg_has(const RegWeapon* a, size_t n, uint32_t mix)
{
    for (size_t i = 0; i < n; i++) if (a[i].mix == mix) return 1;
    return 0;
}

static int is_this_mods_weapon(uint32_t weapon)
{
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0]; n++) if (kNewPackages[n].weapon == weapon) return 1;
    return 0;
}

static void pos_diff_weapons(void)
{
    if (!g_logs[0]) return;
    static RegWeapon cur[REG_MAX], prev[REG_MAX];
    char path[1800], name[16];
    snprintf(path, sizeof path, "%s/registered-items.json", g_logs);
    size_t cn = reg_read(path, cur, REG_MAX);
    if (cn == (size_t)-1) { LOG("mod weapons: this session's registered-items.json could not be read: not compared"); return; }
    size_t pn = (size_t)-1;
    if (pos_prev_session("registered-items.json", path, sizeof path, name, sizeof name)) pn = reg_read(path, prev, REG_MAX);
    if (pn == (size_t)-1) LOG("mod weapons: %zu now; no earlier session's list to compare with", cn);
    else
    {
        unsigned added = 0, gone = 0;
        for (size_t i = 0; i < cn; i++) if (!reg_has(prev, pn, cur[i].mix)) { if (added++ < 6) LOG("  + weapon %u (%s) copies %u", cur[i].mix, cur[i].mod, cur[i].copy); }
        for (size_t i = 0; i < pn; i++) if (!reg_has(cur, cn, prev[i].mix)) { if (gone++ < 6) LOG("  - weapon %u (%s) is not there now", prev[i].mix, prev[i].mod); }
        LOG("mod weapons vs the last launch (%s): %zu now, %zu then; %u added, %u gone", name, cn, pn, added, gone);
    }
    unsigned twice = 0;
    for (size_t i = 0; i < cn; i++)
    {
        if (is_this_mods_weapon(cur[i].mix) || !is_this_mods_weapon(cur[i].copy)) continue;
        if (twice++ < 6)
            LOG("weapon %u (%s) copies %u, a weapon this mod gives a track: HellForge adds a track of its own for it (the launcher lists it at level 0) and this mod has none for it", cur[i].mix, cur[i].mod, cur[i].copy);
    }
}

/* One step a tick once the ship is up: the rows, then the comparison with the last launch, then (when the lists are complete) the weapons. */
static void pos_tick(float dt)
{
    static int step;
    static float waited;
    if (step >= 3) return;
    if (step == 0) { pos_resolve(); step = 1; return; }
    if (step == 1) { pos_diff_catalogue(); step = 2; return; }
    waited += dt;
    if (waited < 20.0f) return;
    step = 3;
    pos_diff_weapons();
}

/* Takes id out of every level of the package except where it already is as wanted; 1 when a wanted entry stays. */
static int clear_entries(cJSON* package, uint32_t id, const Rule* rule, int* changed)
{
    int kept = 0;
    cJSON* level;
    cJSON_ArrayForEach(level, cJSON_GetObjectItemCaseSensitive(package, "levels"))
    {
        int at = (int)num(level, "level");
        for (int pass = 0; pass < 2; pass++)
        {
            cJSON* list = cJSON_GetObjectItemCaseSensitive(level, pass == 0 ? "rewards" : "unlockableItems");
            const char* key = pass == 0 ? "id32" : "mixId";
            int index = 0;
            cJSON* e = list ? list->child : NULL;
            while (e)
            {
                cJSON* next = e->next;
                if (num(e, key) == (double)id)
                {
                    int wanted = at == rule->level && (pass == 0) == (rule->free != 0);
                    if (wanted && pass == 1)
                    {
                        const cJSON* cost = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(e, "cost"), 0);
                        wanted = cost && num(cost, "mixId") == (double)REQUISITION && num(cost, "amount") == (double)rule->cost;
                    }
                    if (wanted && !kept) kept = 1;
                    else { cJSON_DeleteItemFromArray(list, index); *changed = 1; e = next; continue; }
                }
                index++;
                e = next;
            }
        }
    }
    return kept;
}

static cJSON* find_level(cJSON* package, int level)
{
    cJSON* l;
    cJSON_ArrayForEach(l, cJSON_GetObjectItemCaseSensitive(package, "levels")) if ((int)num(l, "level") == level) return l;
    return NULL;
}

static int patch_package_for(cJSON* root, const WeaponSet* set)
{
    const uint32_t WEAPON = set->weapon;
    const Rule* kRules = set->rules;
    const size_t RULES_N = set->rule_count;
    const uint32_t* kHidden = set->hidden;
    const size_t HIDDEN_N = set->hidden_count;
    cJSON* package = find_package(root, WEAPON);
    int changed = 0;
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0] && !package; n++)
    {
        if (kNewPackages[n].weapon != WEAPON) continue;
        cJSON* donor = find_package(root, LIBERATOR);
        cJSON* packages = cJSON_GetObjectItemCaseSensitive(root, "progressionPackages");
        if (!donor || !cJSON_IsArray(packages)) break;
        package = cJSON_Duplicate(donor, 1);
        cJSON_ReplaceItemInObjectCaseSensitive(package, "id32", cJSON_CreateNumber(kNewPackages[n].package));
        cJSON* required = cJSON_CreateArray();
        cJSON_AddItemToArray(required, cJSON_CreateNumber(WEAPON));
        cJSON_ReplaceItemInObjectCaseSensitive(package, "requiredItems", required);
        cJSON* lv;
        cJSON_ArrayForEach(lv, cJSON_GetObjectItemCaseSensitive(package, "levels"))
        {
            cJSON_ReplaceItemInObjectCaseSensitive(lv, "rewards", cJSON_CreateArray());
            cJSON_ReplaceItemInObjectCaseSensitive(lv, "unlockableItems", cJSON_CreateArray());
        }
        cJSON_AddItemToArray(packages, package);
        changed = 1;
        LOG("a mastery package (%u) was made for weapon %u", kNewPackages[n].package, WEAPON);
        if (n < 32) g_pkg_fresh[n] = 1;
    }
    if (!package) { LOG("the mastery package of weapon %u was not found: nothing changed", WEAPON); return 0; }
    for (size_t i = 0; i < RULES_N; i++)
    {
        const Rule* r = &kRules[i];
        uint32_t id = child_of(r->card, WEAPON);
        if (clear_entries(package, id, r, &changed)) continue;
        cJSON* level = find_level(package, r->level);
        if (!level) { LOG("attachment %u: the package has no level %d", r->card, r->level); continue; }
        cJSON* e = cJSON_CreateObject();
        if (r->free)
        {
            cJSON_AddNumberToObject(e, "type", 1);
            cJSON_AddNumberToObject(e, "id32", id);
            cJSON_AddNumberToObject(e, "amount", 1);
            cJSON_AddItemToArray(cJSON_GetObjectItemCaseSensitive(level, "rewards"), e);
        }
        else
        {
            cJSON* cost = cJSON_CreateObject();
            cJSON_AddNumberToObject(cost, "mixId", REQUISITION);
            cJSON_AddNumberToObject(cost, "amount", r->cost);
            cJSON* costs = cJSON_CreateArray();
            cJSON_AddItemToArray(costs, cost);
            cJSON_AddNumberToObject(e, "mixId", id);
            cJSON_AddNumberToObject(e, "amount", 1);
            cJSON_AddNumberToObject(e, "sortOrder", 0);
            cJSON_AddItemToObject(e, "cost", costs);
            cJSON_AddItemToArray(cJSON_GetObjectItemCaseSensitive(level, "unlockableItems"), e);
        }
        changed = 1;
        LOG("attachment %u (child %u): %s at level %d%s", r->card, id, r->free ? "free reward" : "unlock", r->level,
            r->free ? "" : ", with a cost");
    }
    for (size_t i = 0; i < HIDDEN_N; i++)
    {
        static const Rule gone = {0, 0, -1, 0};
        int removed = 0;
        clear_entries(package, child_of(kHidden[i], WEAPON), &gone, &removed);
        if (removed) { changed = 1; LOG("attachment %u: no longer offered", kHidden[i]); }
    }
    return changed;
}

/* The catalogue: a row per attachment under the weapon, copied from the weapon's Muzzle Brake row, right after the
 * weapon's last child (a child links to the root before it in the list). */
static int patch_catalogue_for(cJSON* root, const WeaponSet* set)
{
    /* Every walk over the rows follows the list's own links: cJSON_GetArrayItem(i) is a walk from the start, so a loop of it
     * over 3,000 rows is 4.5 million steps, and 0.21.8 ran such a loop for every rule (the mod took 19 seconds to start, long
     * enough for the game to log in before it was ready). */
    const uint32_t WEAPON = set->weapon;
    const Rule* kRules = set->rules;
    const size_t RULES_N = set->rule_count;
    cJSON* items = cJSON_GetObjectItemCaseSensitive(root, "items");
    int changed = 0;
    if (!cJSON_IsArray(items)) { LOG("item-catalog.json has no items: nothing changed"); return 0; }
    if (RULES_N > 64) { LOG("weapon %u has too many rules: nothing changed", WEAPON); return 0; }
    uint32_t ids[64];
    char have[64];
    for (size_t i = 0; i < RULES_N; i++) { ids[i] = child_of(kRules[i].card, WEAPON); have[i] = 0; }
    char has_package = 0;
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0]; n++) if (kNewPackages[n].weapon == WEAPON) has_package = 1;
    const cJSON* template_row = NULL;
    cJSON* root_row = NULL;
    int rootAt = -1, at_index = 0;
    for (cJSON* row = items->child; row; row = row->next, at_index++)
    {
        double id = num(row, "mixId");
        if (id == (double)child_of(TEMPLATE_CARD, LIBERATOR)) template_row = row;
        if (id == (double)WEAPON && !cJSON_GetObjectItemCaseSensitive(row, "parentId")) { root_row = row; rootAt = at_index; }
        for (size_t i = 0; i < RULES_N; i++)
        {
            if (id != (double)ids[i]) continue;
            have[i] = 1;
            cJSON* price = cJSON_GetObjectItemCaseSensitive(row, "buyPrice");
            if (has_package && cJSON_IsArray(price) && price->child)
            {
                cJSON_ReplaceItemInObjectCaseSensitive(row, "buyPrice", cJSON_CreateArray());
                changed = 1;
                LOG("attachment %u: the store price was taken off (the package sells it)", kRules[i].card);
            }
        }
    }
    if (!template_row || rootAt < 0) { LOG("the catalogue rows of weapon %u were not found: nothing changed", WEAPON); return 0; }
    int insert_at = rootAt + 1;
    for (const cJSON* row = root_row->next; row && num(row, "parentId") == (double)WEAPON; row = row->next) insert_at++;
    for (size_t i = 0; i < RULES_N; i++)
    {
        if (have[i]) continue;
        cJSON* row = cJSON_Duplicate(template_row, 1);
        cJSON_ReplaceItemInObjectCaseSensitive(row, "itemId", cJSON_CreateNumber(kRules[i].card));
        cJSON_ReplaceItemInObjectCaseSensitive(row, "mixId", cJSON_CreateNumber(ids[i]));
        cJSON_ReplaceItemInObjectCaseSensitive(row, "parentId", cJSON_CreateNumber(WEAPON));
        cJSON_InsertItemInArray(items, insert_at++, row);
        for (size_t j = i + 1; j < RULES_N; j++) if (ids[j] == ids[i]) have[j] = 1;
        changed = 1;
        LOG("attachment %u: catalogue row %u added", kRules[i].card, ids[i]);
    }
    return changed;
}


/* ---- 0.28.0: the camos other mods add, on every weapon this mod gives a package ------------------------------------------------ */
/* HellForge keeps the patterns mods add (add_pattern) in a list of its own, registered-items.json in each session's log folder, each with the
 * paint it copies ("copyOf"). The newest list is read here at start: every camo of it that copies one of a weapon's paints is added to that
 * weapon's rules at the same level and price as the paint it copies, so the package, the catalogue row and the record all get it like any
 * other paint. A camo that was added last time and is gone now is taken out of the files again (the list of what was added is kept in
 * mod-camos.txt in this mod's folder). Only weapons with a package of their own (kNewPackages) are given them: HellForge does the rest. */
#define MAX_CAMOS 48
typedef struct ModCamo { uint32_t id, copy; } ModCamo;
static ModCamo g_camos[MAX_CAMOS];
static int g_camo_n;
static uint32_t g_camo_old[MAX_CAMOS * 2];
static int g_camo_old_n;
static char g_camo_state[1100];

static int made_weapon(uint32_t weapon)
{
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0]; n++) if (kNewPackages[n].weapon == weapon) return 1;
    return 0;
}
static int camo_listed(uint32_t id) { for (int i = 0; i < g_camo_n; i++) if (g_camos[i].id == id) return 1; return 0; }

static int camo_read_list(int newest_list)
{
    char pat[1200], best[1500] = "", second[1500] = "";
    WIN32_FIND_DATAA fd;
    FILETIME newest = {0, 0}, runner = {0, 0};
    snprintf(pat, sizeof pat, "%s\\logs\\sessions\\*", g_root);
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) { LOG("mod camos: no %s: none added", pat); return 0; }
    do
    {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
        char f[1500];
        WIN32_FILE_ATTRIBUTE_DATA fa;
        snprintf(f, sizeof f, "%s\\logs\\sessions\\%s\\registered-items.json", g_root, fd.cFileName);
        if (!GetFileAttributesExA(f, GetFileExInfoStandard, &fa)) continue;
        if (CompareFileTime(&fa.ftLastWriteTime, &newest) > 0)
        {
            runner = newest; snprintf(second, sizeof second, "%s", best);
            newest = fa.ftLastWriteTime; snprintf(best, sizeof best, "%s", f);
        }
        else if (CompareFileTime(&fa.ftLastWriteTime, &runner) > 0) { runner = fa.ftLastWriteTime; snprintf(second, sizeof second, "%s", f); }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    /* at start the newest list is this launch's own: HellForge writes it before the mods add their patterns, so it is empty then and the one
     * before it is read. Once the ship is up (camo_resync) the newest one is complete and is read. */
    if (!newest_list) snprintf(best, sizeof best, "%s", second);
    if (!best[0]) { LOG("mod camos: no earlier session's registered-items.json yet: none added"); return 0; }
    long size = 0;
    char* text = read_file(best, &size);
    cJSON* root = text ? cJSON_Parse(text) : NULL;
    free(text);
    if (!root) { LOG("mod camos: %s could not be read: none added", best); return 0; }
    cJSON* list = cJSON_GetObjectItemCaseSensitive(root, "patterns");
    cJSON* p;
    cJSON_ArrayForEach(p, list)
    {
        cJSON* kind = cJSON_GetObjectItemCaseSensitive(p, "kind");
        double id = num(p, "mixId"), copy = num(p, "copyOf");
        if (!cJSON_IsString(kind) || strcmp(kind->valuestring, "weapon") != 0 || id <= 0 || copy <= 0 || g_camo_n >= MAX_CAMOS) continue;
        g_camos[g_camo_n].id = (uint32_t)id;
        g_camos[g_camo_n].copy = (uint32_t)copy;
        g_camo_n++;
    }
    cJSON_Delete(root);
    LOG("mod camos: %d weapon pattern(s) in %s", g_camo_n, best);
    /* the Armory's paint order puts the camos of other mods after the game's own (armory_order.c) */
    uint32_t ids[MAX_CAMOS];
    for (int i = 0; i < g_camo_n; i++) ids[i] = g_camos[i].id;
    armory_order_set_others(ids, g_camo_n);
    return 1;
}

static void camo_read_state(void)
{
    if (!g_root[0]) return;
    snprintf(g_camo_state, sizeof g_camo_state, "%s\\catalogue\\arsenal-augmenter-camos.txt", g_root);
    FILE* f = fopen(g_camo_state, "r");
    if (!f) return;
    unsigned v;
    while (g_camo_old_n < MAX_CAMOS * 2 && fscanf(f, "%u", &v) == 1) g_camo_old[g_camo_old_n++] = v;
    fclose(f);
}
static void camo_write_state(void)
{
    if (!g_camo_state[0]) return;
    FILE* f = fopen(g_camo_state, "w");
    if (!f) { LOG("mod camos: %s could not be written", g_camo_state); return; }
    for (int i = 0; i < g_camo_n; i++) fprintf(f, "%u\n", (unsigned)g_camos[i].id);
    fclose(f);
}

/* 0.28.4: the camos of a weapon, as extra rules: each copies the level and price of the paint it copies. They go into the weapon's record in
 * memory only (make_record); the files are not touched, because rows for them in the catalogue made HellForge's backend refuse the patterns. */
static size_t camo_extras(const WeaponSet* set, Rule* out)
{
    size_t n = 0;
    for (int c = 0; c < g_camo_n; c++)
    {
        int have = 0;
        const Rule* base = NULL;
        for (size_t r = 0; r < set->rule_count; r++)
        {
            if (set->rules[r].card == g_camos[c].id) have = 1;
            if (set->rules[r].card == g_camos[c].copy) base = &set->rules[r];
        }
        if (have || !base || n >= MAX_CAMOS) continue;
        out[n].card = g_camos[c].id; out[n].free = base->free; out[n].level = base->level; out[n].cost = base->cost;
        n++;
    }
    return n;
}

static void camo_build_rules(void)
{
    for (size_t i = 0; i < WEAPON_COUNT; i++) kWeapons[i] = kWeaponsBase[i];
    for (size_t i = 0; i < WEAPON_COUNT && g_camo_n; i++)
    {
        WeaponSet* w = &kWeapons[i];
        if (!made_weapon(w->weapon)) continue;
        size_t cap = w->rule_count + (size_t)g_camo_n;
        Rule* rules = (Rule*)calloc(cap, sizeof(Rule));
        if (!rules) continue;
        memcpy(rules, w->rules, w->rule_count * sizeof(Rule));
        size_t n = w->rule_count;
        for (int c = 0; c < g_camo_n && n < 64; c++)
        {
            int have = 0;
            const Rule* base = NULL;
            for (size_t r = 0; r < w->rule_count; r++)
            {
                if (w->rules[r].card == g_camos[c].id) have = 1;
                if (w->rules[r].card == g_camos[c].copy) base = &w->rules[r];
            }
            if (have || !base) continue;
            rules[n].card = g_camos[c].id; rules[n].free = base->free; rules[n].level = base->level; rules[n].cost = base->cost;
            n++;
        }
        if (n > w->rule_count) LOG("mod camos: weapon %u gets %zu camo(s)", w->weapon, n - w->rule_count);
        w->rules = rules;
        w->rule_count = n;
    }
}
static void camo_init(void)
{
    for (size_t i = 0; i < WEAPON_COUNT; i++) kWeapons[i] = kWeaponsBase[i];
    if (!g_root[0]) return;
    camo_read_list(0);
    camo_read_state();
    /* 0.28.3: nothing is added. With the camos' rows in the catalogue HellForge's backend refused the patterns ("its id or a child's is the game's
     * or a paid item's"), so every camo found, and every one a 0.28.0 to 0.28.2 launch added, is taken out of the files again. */
    for (int i = 0; i < g_camo_n && g_camo_old_n < MAX_CAMOS * 2; i++) g_camo_old[g_camo_old_n++] = g_camos[i].id;
    g_camo_n = 0;
    camo_build_rules();
}

/* the camos added last time that are gone now: their package entries and catalogue rows are taken out again */
static int camo_drop_package(cJSON* root)
{
    static const Rule gone = {0, 0, -1, 0};
    int changed = 0;
    for (int o = 0; o < g_camo_old_n; o++)
    {
        if (camo_listed(g_camo_old[o])) continue;
        for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0]; n++)
        {
            cJSON* package = find_package(root, kNewPackages[n].weapon);
            int removed = 0;
            if (package) clear_entries(package, child_of(g_camo_old[o], kNewPackages[n].weapon), &gone, &removed);
            if (removed) { changed = 1; LOG("mod camo %u is gone: taken out of weapon %u's package", g_camo_old[o], kNewPackages[n].weapon); }
        }
    }
    return changed;
}
static int camo_drop_catalogue(cJSON* root)
{
    int changed = 0;
    cJSON* items = cJSON_GetObjectItemCaseSensitive(root, "items");
    if (!cJSON_IsArray(items)) return 0;
    for (int o = 0; o < g_camo_old_n; o++)
    {
        if (camo_listed(g_camo_old[o])) continue;
        for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0]; n++)
        {
            double id = (double)child_of(g_camo_old[o], kNewPackages[n].weapon);
            cJSON* row = items->child;
            while (row)
            {
                cJSON* next = row->next;
                if (num(row, "mixId") == id) { cJSON_Delete(cJSON_DetachItemViaPointer(items, row)); changed = 1; LOG("mod camo %u is gone: catalogue row %.0f taken out", g_camo_old[o], id); }
                row = next;
            }
        }
    }
    return changed;
}

/* ---- 0.9.4: the LAS-22 Shear (the Helldrivers Warbond mod), the files ----------------------------------------------------------------- */
/* HellForge gives a weapon a mod adds a copy of its base's mastery package, and its backend sells the copy what the base's package in
 * progression-data.json sells, at the same level and price, under the copy's own ids. The Shear is a copy of the Scythe. So the Shear's High
 * Capacity and Rapid heat sinks are added to the Scythe's package like any other attachment of this mod (kShearSinks), and the game's memory is
 * put right at the ship (shear_tick): the two are not offered on the Scythe, and the Shear shows each heat sink once.
 * Only with the Helldrivers Warbond mod in this session: HellForge writes the session's mods to <logs>\session-mods.json before it starts any
 * of them. Without that mod the two are taken out of the files again; with a list that cannot be read nothing is changed. */
/* SHEAR_FILES_BEGIN */
#define SHEAR          0x7DE53646u     /* its loadout id */
#define SHEAR_PACKAGE  2944163763u     /* the mastery package HellForge makes for it (the Scythe's, under the Shear's ids) */
#define SHEAR_MOD      "giblett.helldrivers-warbond"
#define SHEAR_STD      1450370231u     /* Standard Heatsink: its default, owned with it */
#define SHEAR_HC       1023838150u     /* High Capacity Heatsink */
#define SHEAR_RAPID    1393691251u     /* Rapid Heatsink */
static const Rule kShearSinks[] = {
    {SHEAR_HC, 0, 13, 7000},
    {SHEAR_RAPID, 0, 24, 25000},
};
#define SHEAR_SINKS (sizeof kShearSinks / sizeof kShearSinks[0])
static const uint32_t kShearSinkIds[SHEAR_SINKS] = {SHEAR_HC, SHEAR_RAPID};
static int g_shear_on = -1;            /* the Helldrivers Warbond mod is in this session: 1 yes, 0 no, -1 not known */

/* 1 when the session's list of mods (session-mods.json) names the mod, 0 when it does not, -1 when it is not such a list */
static int session_has_mod(const char* text, const char* id)
{
    cJSON* root = cJSON_Parse(text);
    const cJSON* mods = root ? cJSON_GetObjectItemCaseSensitive(root, "mods") : NULL;
    int found = cJSON_IsArray(mods) ? 0 : -1;
    const cJSON* m;
    cJSON_ArrayForEach(m, mods)
    {
        const cJSON* name = cJSON_GetObjectItemCaseSensitive(m, "id");
        if (cJSON_IsString(name) && name->valuestring && strcmp(name->valuestring, id) == 0) { found = 1; break; }
    }
    cJSON_Delete(root);
    return found;
}

/* the Scythe's rules for this session: with the two heat sinks, or with them taken out */
static void shear_rules(void)
{
    static Rule rules[24];
    for (size_t w = 0; w < WEAPON_COUNT; w++)
    {
        WeaponSet* set = &kWeapons[w];
        if (set->weapon != SCYTHE) continue;
        if (g_shear_on == 1 && set->rule_count + SHEAR_SINKS <= sizeof rules / sizeof rules[0])
        {
            memcpy(rules, set->rules, set->rule_count * sizeof(Rule));
            memcpy(rules + set->rule_count, kShearSinks, sizeof kShearSinks);
            set->rules = rules;
            set->rule_count += SHEAR_SINKS;
        }
        else if (g_shear_on == 0 && !set->hidden) { set->hidden = kShearSinkIds; set->hidden_count = SHEAR_SINKS; }
    }
}

/* without the Helldrivers Warbond mod: the two catalogue rows go too */
static int shear_drop_catalogue(cJSON* root)
{
    int changed = 0;
    cJSON* items = cJSON_GetObjectItemCaseSensitive(root, "items");
    if (g_shear_on != 0 || !cJSON_IsArray(items)) return 0;
    for (cJSON* row = items->child; row;)
    {
        cJSON* next = row->next;
        for (size_t i = 0; i < SHEAR_SINKS; i++)
            if (num(row, "mixId") == (double)child_of(kShearSinkIds[i], SCYTHE))
            {
                cJSON_Delete(cJSON_DetachItemViaPointer(items, row));
                changed = 1;
                LOG("LAS-22 Shear: the Helldrivers Warbond mod is off: the catalogue row of heat sink %u is taken out", kShearSinkIds[i]);
                break;
            }
        row = next;
    }
    return changed;
}
/* SHEAR_FILES_END */

static void shear_init(const HfApi* api, HfMod* mod)
{
    const char* logs = (api->size >= offsetof(HfApi, logs_folder) + sizeof(void*) && api->logs_folder) ? api->logs_folder(mod) : NULL;
    if (logs && logs[0] && strlen(logs) < 1000)
    {
        char path[1100];
        long size = 0;
        snprintf(path, sizeof path, "%s/session-mods.json", logs);
        char* text = read_file(path, &size);
        if (text) { g_shear_on = session_has_mod(text, SHEAR_MOD); free(text); }
    }
    shear_rules();
    LOG("LAS-22 Shear: %s", g_shear_on == 1 ? "the Helldrivers Warbond mod is on: its heat sinks are sold at levels 13 and 24" :
        g_shear_on == 0 ? "the Helldrivers Warbond mod is off: nothing is made for it" :
        "this session's list of mods could not be read: nothing is changed for it");
}

static int patch_package(cJSON* root)
{
    int changed = 0;
    /* 0.26.29: the SG-8F Punisher and the LAS-22 Shear are not in the game (their mastery packages, from 0.24.x, are taken out of the file again) */
    {
        static const uint32_t kGone[2] = {0xFA57B016u, 0xFA57B01Du};
        cJSON* gp = cJSON_GetObjectItemCaseSensitive(root, "progressionPackages");
        for (int g = 0; g < 2 && cJSON_IsArray(gp); g++)
        {
            int at = 0;
            for (cJSON* pk = gp->child; pk; pk = pk->next, at++)
                if (num(pk, "id32") == (double)kGone[g])
                {
                    cJSON_DeleteItemFromArray(gp, at);
                    changed = 1;
                    LOG("the mastery package %X of a weapon that is not in the game was taken out of the file", (unsigned)kGone[g]);
                    break;
                }
        }
    }
#if !WITH_BOLT
    {
        /* the Bolt Pistol's package from 0.21.8 and 0.21.9: taken out of the file again */
        cJSON* packages = cJSON_GetObjectItemCaseSensitive(root, "progressionPackages");
        int at = 0;
        for (cJSON* pk = cJSON_IsArray(packages) ? packages->child : NULL; pk; pk = pk->next, at++)
            if (num(pk, "id32") == (double)0xFA57B009u)
            {
                cJSON_DeleteItemFromArray(packages, at);
                changed = 1;
                LOG("the Bolt Pistol's mastery package was taken out of the file");
                break;
            }
    }
#endif
    changed |= camo_drop_package(root);
    for (size_t i = 0; i < WEAPON_COUNT; i++) changed |= patch_package_for(root, &kWeapons[i]);
    /* 0.28.11: this launch's list of the file's packages, kept for pos_resolve (nothing is changed here) */
    g_file_n = pkg_ids_of(root, g_file_ids, IDS_MAX);
    if (g_file_n > IDS_MAX) g_file_n = 0;
    return changed;
}

static int patch_catalogue(cJSON* root)
{
    int changed = 0;
    changed |= camo_drop_catalogue(root);
    changed |= shear_drop_catalogue(root);
    for (size_t i = 0; i < WEAPON_COUNT; i++) changed |= patch_catalogue_for(root, &kWeapons[i]);
    return changed;
}

/* One file: parse, apply, and write it (with a copy kept first) only when something changed. 1 when it changed. */
static int patch_file(const char* name, int (*apply)(cJSON*))
{
    char path[1100];
    long size = 0;
    snprintf(path, sizeof path, "%s/catalogue/%s", g_root, name);
    char* text = read_file(path, &size);
    if (!text) { LOG("could not read %s: nothing changed", path); return 0; }
    cJSON* root = cJSON_Parse(text);
    int changed = 0;
    if (!root) LOG("%s did not parse: nothing changed", path);
    else if (apply(root))
    {
        char* out = cJSON_PrintUnformatted(root);
        if (out)
        {
            if (keep_original(path, text, size))   /* 0.9.3: with no copy of the original the file is not changed (the log said so before, and it was changed anyway) */
            {
                changed = write_file(path, out, strlen(out));
                LOG("%s %s", name, changed ? "changed" : "could not be written");
            }
            free(out);
        }
    }
    else LOG("%s is as it should be", name);
    cJSON_Delete(root);
    free(text);
    return changed;
}

/* ---- ownership of the free ones ----------------------------------------------------------------------------------- */

static int g_owned_ticks, g_owned_done, g_risk_done, g_probe_done;
static void mastery_probe(HfMod* mod);
static void sightliner_scrub(HfMod* mod, float dt);
static void level1_tick(HfMod* mod, float dt);
static void level1_early(HfMod* mod, float dt);
static void hide_tick(HfMod* mod, float dt);
static void paint_diag(HfMod* mod, float dt);
typedef uintptr_t (*MasteryLookupFn)(uint32_t);
static MasteryLookupFn g_next_mastery;
static uintptr_t g_made_record[32];
static int g_made_done;

static int make_record(HfMod* mod, size_t n);
/* 0.28.5: the CE-96 Lasgun of the HELLDIVERS X DUNE warbond (see make_ce96; 0.28.6: ce96_repair puts its package id and paint slot back) */
static uintptr_t g_ce96_record;
static uintptr_t g_shear_record;   /* 0.9.4: the LAS-22 Shear's, each heat sink once (shear_make) */
static void shear_tick(HfMod* mod, float dt);
static int g_ce96_done;
static int g_entities_ready;   /* HF_EVENT_ENTITIES_READY has come: the weapons' records can be found */
static int make_ce96(HfMod* mod, uintptr_t* out);
/* 0.28.7: the game's mastery lookup (game.dll+0x11F4F00) faults on an item id it has no weapon for (c0000005 at game.dll+0x11F4F49, reading 0x8),
 * so a weapon another mod adds (the CE-96 Lasgun of the Dune warbond mod, the R-40 Sightliner of Scope of Authority) is asked about only
 * when HellForge says a mod added it: with that mod off, nothing is asked. */
static int modded_weapon_in_game(HfMod* mod, uint32_t weapon)
{
    const HfApi* api = HF_API(mod);
    return g_entities_ready && api->size >= offsetof(HfApi, weapon_entity) + sizeof(void*) && api->weapon_entity && api->weapon_entity(weapon) != 0;
}

/* 0.9.5: the game's "holds this item" check and the function that takes an item away. HellForge moves the game's item table to make room (its
 * 0.6 builds) and rewrites the two places of the table in each of them, and then its own lookup by name does not know them (hf_fn_ gives NULL, so
 * nothing below ran). They are taken by address when every other byte is the reviewed one and both read the same table. */
/* ITEM_FN_BEGIN */
#define AT_HAS_ITEM    0x136FB40u
#define AT_REMOVE_ITEM 0x136F5E0u
#define HAS_ITEM_CODE    "40 53 48 83 EC 20 48 8B D9 85 D2 74 26 44 8B 81 ?? ?? ?? ?? 33 C0 45 85 C0 74 18 4C 8D 89 ?? ?? ?? ??"
#define REMOVE_ITEM_CODE "85 D2 0F 84 91 00 00 00 53 48 83 EC 20 44 8B 91 ?? ?? ?? ?? 45 33 DB 48 8B D9 45 8B CB 45 85 D2 74 72 48 8D 81 ?? ?? ?? ??"
static HfFn_HasCatalogueItem g_has_item;
static HfFn_RemoveItemAmount g_remove_item;
static void item_functions(HfMod* mod)
{
    static int done;
    if (done) return;
    done = 1;
    const HfApi* api = HF_API(mod);
    g_has_item = hf_fn_HasCatalogueItem(mod);
    g_remove_item = hf_fn_RemoveItemAmount(mod);
    if (g_has_item && g_remove_item) return;
    uintptr_t game = api->module_base("game.dll", NULL);
    uint32_t h[2] = {0, 0}, r[2] = {0, 0};
    if (game && api->code_matches(game + AT_HAS_ITEM, HAS_ITEM_CODE) && api->code_matches(game + AT_REMOVE_ITEM, REMOVE_ITEM_CODE) &&
        api->read(game + AT_HAS_ITEM + 16, &h[0], 4) == 0 && api->read(game + AT_HAS_ITEM + 30, &h[1], 4) == 0 &&
        api->read(game + AT_REMOVE_ITEM + 16, &r[0], 4) == 0 && api->read(game + AT_REMOVE_ITEM + 37, &r[1], 4) == 0 &&
        h[0] == r[0] && h[1] == r[1] && h[0] && h[1] > h[0])
    {
        g_has_item = (HfFn_HasCatalogueItem)(game + AT_HAS_ITEM);
        g_remove_item = (HfFn_RemoveItemAmount)(game + AT_REMOVE_ITEM);
        LOG("the game's item functions are taken by address (HellForge moved the item table: its count is at +%X, its index at +%X)", h[0], h[1]);
        return;
    }
    LOG("the game's item functions are not the reviewed ones (check +%X/+%X, take away +%X/+%X)", h[0], h[1], r[0], r[1]);
}
/* ITEM_FN_END */

static void own_free(HfMod* mod)
{
    item_functions(mod);
    HfFn_HasCatalogueItem has = g_has_item;
    HfFn_AddItemAmount add = hf_fn_AddItemAmount(mod);
    void* account = hf_global_ProgressionManager(mod);
    if (!has || !add || !account) { g_owned_done = 1; LOG("the game's item functions are not the reviewed ones: nothing owned"); return; }
    static int owned;
    int pending = 0;
    for (size_t w = 0; w < WEAPON_COUNT; w++)
        for (size_t i = 0; i < kWeapons[w].rule_count; i++)
        {
            const Rule* r = &kWeapons[w].rules[i];
            if (!r->free) continue;
            uint32_t id = child_of(r->card, kWeapons[w].weapon);
            if (has(account, id)) continue;
            add(account, id, 1, 0, NULL, 0);
            if (!has(account, id)) pending++;
            else { owned++; DLOG("attachment %u owned for the session (weapon %u)", r->card, kWeapons[w].weapon); }
        }
    if (!pending) { g_owned_done = 1; LOG("%d free attachment(s) owned for the session", owned); }
    else if (++g_owned_ticks > 600)
    {
        g_owned_done = 1;
        LOG("%d free attachment(s) could not be owned: the catalogue has no row for them (restart HellForge once); %d owned for the session", pending, owned);
    }
}

/* ---- names -------------------------------------------------------------------------------------------------------- */

typedef const char* (*TextFn)(uint32_t id, void* a, void* b, void* c);
typedef struct Rename { uint32_t hash_lo, hash_hi, upper_id, cased_id; const char* upper; const char* cased; } Rename;

#define SLOT_OFFSET 1000u
#define GROUP_COUNT_AT 0x348DA98u
#define GROUP_PTRS_AT  0x37C5B50u
#define CARD_SIZE 88u
#define NAME_UPPER_AT 12u
#define NAME_CASED_AT 16u

static const Rename kNames[] = {
    {0xBCBFE792u, 0x2D761A80u, 0xFA57E001u, 0xFA57E002u, "EXTENDED FAST MAGAZINE", "Extended Fast Magazine"},
    {0x8A1F8058u, 0x344CBD58u, 0xFA57E003u, 0xFA57E004u, "SHORT FAST MAGAZINE", "Short Fast Magazine"},
};
#define NAME_COUNT (sizeof kNames / sizeof kNames[0])
/* A card with no name texts shows nothing in the armory, and other mods that list optics by name leave it out. Cards given
 * names here by id. */
typedef struct IdRename { uint32_t card, upper_id, cased_id; const char* upper; const char* cased; } IdRename;
static const IdRename kIdNames[] = {
    {1184838873u, 0xFA57E005u, 0xFA57E006u, "PISTOL REFLEX SIGHT", "Pistol Reflex Sight"},
};
#define ID_NAME_COUNT (sizeof kIdNames / sizeof kIdNames[0])

static TextFn g_next;
static volatile int g_wrapped, g_edited;

static const char* TextDetour(uint32_t id, void* a, void* b, void* c)
{
    for (size_t i = 0; i < NAME_COUNT; i++)
    {
        if (id == kNames[i].upper_id) return kNames[i].upper;
        if (id == kNames[i].cased_id) return kNames[i].cased;
    }
    for (size_t i = 0; i < ID_NAME_COUNT; i++)
    {
        if (id == kIdNames[i].upper_id) return kIdNames[i].upper;
        if (id == kIdNames[i].cased_id) return kIdNames[i].cased;
    }
    return g_next(id, a, b, c);
}

static int wrap_text(HfMod* mod)
{
    HfEngineApi* api = hf_global_EngineApi(mod);
    if (!api || !api->application) return 0;
    uintptr_t slot = (uintptr_t)api->application + SLOT_OFFSET, current = 0;
    if (HF_API(mod)->read(slot, &current, sizeof current) != 0 || !current) return 0;
    if (current == (uintptr_t)TextDetour) return 1;
    g_next = (TextFn)current;
    void* detour = (void*)TextDetour;
    if (HF_API(mod)->write(slot, &detour, sizeof detour) != 0) { g_next = NULL; return 0; }
    LOG("text function wrapped (was 0x%llx)", (unsigned long long)current);
    return 1;
}

/* Gives each renamed card its own two name texts. 1 when every card was found and is ours. */
static int edit_cards(HfMod* mod)
{
    uintptr_t game = HF_API(mod)->module_base("game.dll", NULL);
    uint32_t groups = 0, done[NAME_COUNT] = {0}, id_seen[ID_NAME_COUNT] = {0};
    if (!game || HF_API(mod)->read(game + GROUP_COUNT_AT, &groups, 4) != 0 || !groups || groups > 32) return 0;
    for (uint32_t g = 0; g < groups; g++)
    {
        uint64_t gp = 0, head[2] = {0, 0};
        if (HF_API(mod)->read(game + GROUP_PTRS_AT + 8u * g, &gp, 8) != 0 || !gp) continue;
        if (HF_API(mod)->read((uintptr_t)gp, head, 16) != 0 || !head[0] || (uint32_t)head[1] > 2000) continue;
        for (uint32_t i = 0; i < (uint32_t)head[1]; i++)
        {
            uintptr_t card = (uintptr_t)head[0] + (uintptr_t)i * CARD_SIZE;
            uint32_t w[22];
            if (HF_API(mod)->read(card, w, sizeof w) != 0) continue;
            for (size_t n = 0; n < ID_NAME_COUNT; n++)
            {
                if (w[2] != kIdNames[n].card) continue;
                if (!id_seen[n]) LOG("card %u: name texts %u / %u (group %u, entry %u)", w[2], w[3], w[4], g, i);
                id_seen[n] = 1;
                if (w[3] == kIdNames[n].upper_id && w[4] == kIdNames[n].cased_id) continue;
                uint32_t up = kIdNames[n].upper_id, cased = kIdNames[n].cased_id;
                if (HF_API(mod)->write(card + NAME_UPPER_AT, &up, 4) == 0 && HF_API(mod)->write(card + NAME_CASED_AT, &cased, 4) == 0)
                    LOG("card %u: named %s", w[2], kIdNames[n].cased);
            }
            for (size_t n = 0; n < NAME_COUNT; n++)
            {
                if (w[8] != kNames[n].hash_lo || w[9] != kNames[n].hash_hi) continue;
                if (w[3] == kNames[n].upper_id && w[4] == kNames[n].cased_id) { done[n] = 1; continue; }
                uint32_t up = kNames[n].upper_id, cased = kNames[n].cased_id;
                if (HF_API(mod)->write(card + NAME_UPPER_AT, &up, 4) == 0 && HF_API(mod)->write(card + NAME_CASED_AT, &cased, 4) == 0)
                {
                    done[n] = 1;
                    LOG("card %u: name texts %u / %u -> %u / %u", w[2], w[3], w[4], up, cased);
                }
            }
        }
    }
    for (size_t n = 0; n < NAME_COUNT; n++) if (!done[n]) return 0;
    for (size_t n = 0; n < ID_NAME_COUNT; n++) if (!id_seen[n]) return 0;
    return 1;
}

/* ---- the mod ------------------------------------------------------------------------------------------------------ */

static void watch_loadout(HfMod* mod, float dt);

/* ---- trace window (0.23.6, diagnostic): F4 opens 20 s of deep logging, F4 again closes it ------------------------------------ */
static volatile ULONGLONG g_trace_until;
static volatile LONG g_trace_lines;
static volatile LONG g_dump_req;
static volatile LONG g_mag_logged;
static uintptr_t g_trace_base;
static int tracing(void)
{
#if !AA_DIAG
    return 0;
#else
    ULONGLONG until = g_trace_until;
    return until && GetTickCount64() < until && g_trace_lines < 20000;
#endif
}
#define TRACE(...) do { if (tracing()) { InterlockedIncrement(&g_trace_lines); LOG(__VA_ARGS__); } } while (0)
static void trace_key(void)
{
#if !AA_DIAG
    return;
#endif
    static int was;
    int down = (GetAsyncKeyState(VK_F4) & 0x8000) != 0;
    if (down && !was)
    {
        if (tracing()) { g_trace_until = 0; LOG("TRACE closed (%ld lines)", (long)g_trace_lines); }
        else { g_trace_lines = 0; g_trace_until = GetTickCount64() + 120000; g_mag_logged = 0; LOG("TRACE open for 120 s: open the Arsenal now"); InterlockedExchange(&g_dump_req, 1); }
        MessageBeep(MB_OK);
    }
    was = down;
}


/* ---- 0.24.4 diagnostic: dump the game's attachment item records (0x58 bytes) for the Carbine's and the Liberator's items ---------- */
static const uint32_t kDumpIds[] = {1606167690u,3073392033u,3746501410u,3495923668u,376739359u,209531742u,1942625118u,2658376194u,392418213u,3441477456u,3749613112u,1713239419u,148015057u,245428325u,796607639u,841650739u,3905063732u,2898351644u,175121524u,2852051241u,3668443147u,1653470706u,1860894566u,2122141422u,3072203841u,1912336268u,1606167690u,1271084501u,1181917201u,3885038159u,3207983096u,362157u,3651359518u,2934027845u,2489864848u,1561483157u,2193826825u,1184973026u,1744913886u,2406718068u,3171207820u,3096671213u,2163992125u,3320985152u,2532555742u,1535866827u,185897552u,859813566u,3444949128u,2537525017u,1820737569u,4238472878u,1742775424u,2760277963u,2357279326u,2652540898u,1600731360u,2501403170u,3593688354u,4031508898u,238411425u,3801749465u,1473310708u,2099761097u,1485903299u};
static uint64_t g_mag_unit[96];
static uint32_t g_mag_item[96];
static int g_mag_n;

static const uint32_t kMixIds[] = {990350326u,695912166u,2549323604u,1438506212u,2312193481u,2611742937u,928519291u,4111884235u,3640419807u,3397462223u,1718957165u,2755362781u,3713820224u,3475057488u,1674917874u,2711321666u,3115856473u,2881847113u,3313444955u,120677355u};
static void hexdump_ptr(const char* tag, uint32_t id, const uint8_t* q)
{
    if (!q || (uintptr_t)q < 0x10000u || IsBadReadPtr(q, 0x60)) { LOG("%s %u: pointer %p not readable", tag, id, (const void*)q); return; }
    char hex[0x60 * 3 + 8]; size_t n = 0;
    for (int b = 0; b < 0x60; b++) n += (size_t)snprintf(hex + n, sizeof hex - n, "%02X%s", q[b], (b % 8 == 7) ? " " : "");
    LOG("%s %u at %p: %s", tag, id, (const void*)q, hex);
}

/* 0.24.15 diagnostic: the readable text of each attachment card of the Liberators, the Punisher, Halt, Cookout, Defender, Breaker and Slugger */
static const uint32_t kNameIds[] = {1713239419u,3207983096u,148015057u,3749613112u,3441477456u,2658376194u,209531742u,1942625118u,3746501410u,1860894566u,2122141422u,3905063732u,841650739u,175121524u,2898351644u,2852051241u,3668443147u,185897552u,859813566u,3444949128u,3651359518u,2537525017u,1820737569u,4238472878u,362157u,1742775424u,1271084501u,1912336268u,2760277963u,2357279326u,2652540898u,1600731360u,2501403170u,3593688354u,4031508898u,238411425u,3801749465u,1473310708u,2099761097u,1181917201u,1485903299u,3073392033u,3885038159u,2934027845u,2489864848u,1561483157u,2193826825u,1184973026u,1744913886u,2406718068u,3171207820u,3096671213u,2163992125u,3320985152u,2532555742u,1535866827u,3495923668u,376739359u,392418213u,245428325u,796607639u,1653470706u,3072203841u,1606167690u,556643180u,1221802001u,2691583777u,3414220837u,966542996u,2869505916u,3054623263u,2479833713u,3975882916u,226891594u,1487281685u,3458542397u,2595538176u,1173597496u,461745248u,1782070767u,3853622893u,3884437754u,3502151907u,2379082403u,3248791512u,2994658197u,4274548231u,5886352u,1476717059u,2962860342u,2484287557u,2862073313u,3865195268u,118922575u,1671087940u,1589856681u,381269619u,145688603u,3554520763u,3836459766u,28539884u,3694088764u,3115496304u,242917037u,723313826u,4239381163u,2417688961u,1299657695u,1227216408u,85232319u,1534689081u,2927341039u,729386491u,3894387290u,1726804450u,1433662981u,434373787u,3396852888u,3243924288u,3870329559u,308839248u,1938888491u,2960812436u,278813976u,3605674268u,953250541u,1141992542u,2603832579u};
static void ascii_of(const uint8_t* q, char* out, size_t cap)
{
    size_t n = 0; out[0] = 0;
    if (!q || (uintptr_t)q < 0x10000u || IsBadReadPtr(q, 0x40)) { snprintf(out, cap, "(unreadable)"); return; }
    for (int b = 0; b < 0x40 && n + 1 < cap; b++) { uint8_t c = q[b]; if (c == 0) break; out[n++] = (c >= 32 && c < 127) ? (char)c : '.'; }
    out[n] = 0;
}
static void dump_names(HfMod* mod)
{
    HfFn_AttachmentItemById fn = hf_fn_AttachmentItemById(mod);
    if (!fn) return;
    for (size_t i = 0; i < sizeof kNameIds / sizeof kNameIds[0]; i++)
    {
        uint8_t* p = fn(kNameIds[i]);
        if (!p) { LOG("NAME %u: none", kNameIds[i]); continue; }
        char a[96], b[96];
        ascii_of(*(uint8_t* const*)(p + 0x00), a, sizeof a);
        ascii_of(*(uint8_t* const*)(p + 0x30), b, sizeof b);
        LOG("NAME %u: cat %08X unit %016llX text0 \"%s\" text30 \"%s\"", kNameIds[i], *(const uint32_t*)(p + 0x14), (unsigned long long)*(const uint64_t*)(p + 0x20), a, b);
    }
    LOG("names done");
}
static int g_mix_keep = 0;
static void dump_attachment_mix(HfMod* mod)
{
    HfFn_AttachmentItemById fn = hf_fn_AttachmentItemById(mod);
    if (!fn) return;
    for (size_t i = 0; i < sizeof kMixIds / sizeof kMixIds[0]; i++)
    {
        uint8_t* p = fn(kMixIds[i]);
        if (!p) { LOG("MIXITEM %u: none", kMixIds[i]); continue; }
        uint64_t u = *(const uint64_t*)(p + 0x20);
        LOG("MIXITEM %u at %p: item id field %u, unit %016llX", kMixIds[i], (void*)p, *(const uint32_t*)(p + 8), (unsigned long long)u);
    }
    static const uint32_t deep[] = {1606167690u, 3749613112u, 1942625118u, 1912336268u};
    for (size_t i = 0; i < sizeof deep / sizeof deep[0]; i++)
    {
        uint8_t* p = fn(deep[i]);
        if (!p) continue;
        hexdump_ptr("DEEP0", deep[i], *(uint8_t* const*)(p + 0x00));
        hexdump_ptr("DEEP30", deep[i], *(uint8_t* const*)(p + 0x30));
        hexdump_ptr("DEEP10", deep[i], *(uint8_t* const*)(p + 0x10));
    }
    LOG("mix dump done");
}

static uintptr_t g_game_base;
/* 0.24.8 diagnostic: the game's own code around the magazine spawn, for offline reading */
static void dump_code_range(HfMod* mod, uint32_t from, uint32_t to)
{
    for (uint32_t a = from; a < to; a += 48)
    {
        uint8_t b[48]; char hex[48 * 2 + 4]; size_t n = 0;
        if (HF_API(mod)->read_code(g_game_base + a, b, sizeof b) != 0) { LOG("CODE %X: unreadable", a); continue; }
        for (int i = 0; i < 48; i++) n += (size_t)snprintf(hex + n, sizeof hex - n, "%02X", b[i]);
        LOG("CODE %X: %s", a, hex);
    }
}
static void dump_game_code(HfMod* mod)
{
    static const uint32_t r[][2] = {{0x6EB3F0u, 0x6EB5E0u}};
    for (size_t i = 0; i < sizeof r / sizeof r[0]; i++) dump_code_range(mod, r[i][0], r[i][1]);
    LOG("code dump done");
}
static void dump_attachment_items(HfMod* mod)
{
    g_mag_n = 0;
    HfFn_AttachmentItemById fn = hf_fn_AttachmentItemById(mod);
    if (!fn) { LOG("dump: no AttachmentItemById"); return; }
    for (size_t i = 0; i < sizeof kDumpIds / sizeof kDumpIds[0]; i++)
    {
        uint8_t* p = fn(kDumpIds[i]);
        if (!p) { LOG("ITEM %u: none", kDumpIds[i]); continue; }
        char hex[0x58 * 3 + 8]; size_t n = 0;
        for (int b = 0; b < 0x58; b++) n += (size_t)snprintf(hex + n, sizeof hex - n, "%02X%s", p[b], (b % 8 == 7) ? " " : "");
        LOG("ITEM %u at %p: %s", kDumpIds[i], (void*)p, hex);
        { uint64_t u = *(const uint64_t*)(p + 0x20); LOG("MAP item %u -> unit %016llX", kDumpIds[i], (unsigned long long)u); if (u && g_mag_n < 96) { g_mag_unit[g_mag_n] = u; g_mag_item[g_mag_n] = kDumpIds[i]; g_mag_n++; } }
    }
    dump_names(mod);
    dump_game_code(mod);
    if (g_mix_keep) dump_attachment_mix(mod);
    LOG("dump: %u items done", (unsigned)(sizeof kDumpIds / sizeof kDumpIds[0]));
}


/* 0.28.2: once the ship is up the newest session's list is complete. A camo mod installed or removed since the files were last patched is
 * applied then, not a launch later: the files are patched again and the record kept. HellForge's backend only reads them at its start, so
 * the armory shows the change from the next launch on (the log says so). */
/* ---- 0.28.6: the CE-96's customization record -------------------------------------------------------------------------------------- */
/* HellForge gives the CE-96 (a copy of the Scythe) a customization record that names its own mastery package (+0x12FC). The HELLDIVERS X DUNE
 * warbond mod then writes the Steam lasgun's values over that record about 3 s later, and its table includes 8 bytes at +0x12F8 whose upper half
 * is that package id: it is set to 0. The game's lookup (MasteryPackageOf) then finds no package for the weapon: no CUSTOMIZE menu, no levels, no
 * camos. The same table zeroes the slots 2 to 5 and sets the defaults, and it runs again whenever the game loads its entities. So for
 * CE96_WINDOW seconds from each HF_EVENT_ENTITIES_READY (the port's overwrite lands 2 to 4 s after it; the game loads its entities once a launch)
 * the weapon's record is looked at once a second, and when it is not as this mod wants it, it is written again (a repair keeps the window open
 * for 10 s more): the package id HellForge gave it
 * (CE96_PACKAGE: its ids come from the weapon's unit, dune/lasgun; checked against the record the game then finds), and the paint slot (3) as
 * the only slot, with the Default paint as its only default (the PLAS-39's layout: camos, and no attachment of any kind). */
#define CE96_PACKAGE   2395419596u
#define WC_DEFAULTS    0x00u    /* u32[20]: {slot, item} pairs */
#define WC_SLOTS       0x50u    /* u32[10] */
#define WC_PACKAGE     0x12FCu  /* u32: the weapon's mastery package id32 */
#define WC_MIN_STRIDE  0x1300u
#define PAINT_SLOT_ID  3u
#define DEFAULT_PAINT  2163992125u
#define CE96_WINDOW    30.0f    /* seconds the record is watched after the game's entities are ready */
#define CE96_EXTEND    10.0f    /* a repair keeps the window open at least this long */

static float g_ce96_window;   /* seconds left of the window: set by HF_EVENT_ENTITIES_READY, 0 when it is closed */
static int g_ce96_fixes;      /* repairs made in this window */
static void ce96_fixed(void)
{
    g_ce96_fixes++;
    if (g_ce96_window < CE96_EXTEND) g_ce96_window = CE96_EXTEND;
}

static void ce96_repair(HfMod* mod, float dt)
{
    static float wait = 1.0f;
    static int said, off, failed, seen;
    if (!g_entities_ready || off || g_ce96_window <= 0) return;
    g_ce96_window -= dt;
    if (g_ce96_window <= 0)
    {
        g_ce96_window = 0;
        LOG("CE-96 Lasgun: its record is not looked at again until the game loads its entities again (%d repair(s) in this window)", g_ce96_fixes);
        return;
    }
    wait += dt;
    if (wait < 1.0f) return;
    wait = 0;
    const HfApi* api = HF_API(mod);
    if (api->size < offsetof(HfApi, weapon_entity) + sizeof(void*) || !api->component_record || !api->weapon_entity || !api->read || !api->write)
    { off = 1; LOG("CE-96 Lasgun: this HellForge cannot find a weapon's record: its customization is not repaired"); return; }
    uint64_t entity = api->weapon_entity(CE96);
    if (!entity) return;                                                       /* it is not in the game */
    uint32_t stride = 0;
    uintptr_t at = api->component_record("WeaponCustomizationComponentData", entity, &stride);
    if (!at || stride < WC_MIN_STRIDE)
    {
        if (!seen) { seen = 1; LOG("CE-96 Lasgun: its customization record was not found (entity %016llX): not repaired yet", (unsigned long long)entity); }
        return;
    }
    uint32_t defaults[20], slots[10], pkg = 0;
    if (api->read(at + WC_DEFAULTS, defaults, sizeof defaults) != 0 || api->read(at + WC_SLOTS, slots, sizeof slots) != 0 ||
        api->read(at + WC_PACKAGE, &pkg, sizeof pkg) != 0) return;
    int log_it = said < 16;

    /* the paint slot only */
    {
        uint32_t want[10] = {PAINT_SLOT_ID};
        if (memcmp(slots, want, sizeof want) != 0)
        {
            if (api->write(at + WC_SLOTS, want, sizeof want) == 0)
            {
                ce96_fixed();
                if (log_it) { said++; LOG("CE-96 Lasgun: slots were %u %u %u %u %u %u %u %u %u %u: now the paint slot only", slots[0], slots[1], slots[2], slots[3],
                                           slots[4], slots[5], slots[6], slots[7], slots[8], slots[9]); }
            }
            else if (log_it) { said++; LOG("CE-96 Lasgun: its slots could not be written"); }
        }
    }
    /* no default attachment: the paint slot's Default paint is the only default. The record's defaults are the Scythe's (the Dune port overwrites
     * only the first five pairs), and the game fills the slots of a weapon that has a mastery package from them: the 2x Tube Red Dot Sight, the Laser
     * Sight W/ Flashlight and the rest came on the weapon the moment its package was found. */
    {
        uint32_t want[20] = {PAINT_SLOT_ID, DEFAULT_PAINT};
        if (memcmp(defaults, want, sizeof want) != 0)
        {
            if (api->write(at + WC_DEFAULTS, want, sizeof want) == 0)
            {
                ce96_fixed();
                if (log_it)
                {
                    said++;
                    LOG("CE-96 Lasgun: defaults were %u/%u %u/%u %u/%u %u/%u %u/%u %u/%u %u/%u %u/%u %u/%u %u/%u: now the Default paint only",
                        defaults[0], defaults[1], defaults[2], defaults[3], defaults[4], defaults[5], defaults[6], defaults[7], defaults[8], defaults[9],
                        defaults[10], defaults[11], defaults[12], defaults[13], defaults[14], defaults[15], defaults[16], defaults[17], defaults[18], defaults[19]);
                }
            }
            else if (log_it) { said++; LOG("CE-96 Lasgun: its defaults could not be written"); }
        }
    }
    /* the mastery package id */
    if (pkg != CE96_PACKAGE && pkg == 0 && failed < 3)
    {
        uint32_t id = CE96_PACKAGE;
        if (api->write(at + WC_PACKAGE, &id, sizeof id) != 0) { if (log_it) { said++; LOG("CE-96 Lasgun: its package id could not be written"); } return; }
        ce96_fixed();
        uintptr_t r = g_next_mastery ? g_next_mastery(CE96) : 0;
        uint32_t head[4] = {0, 0, 0, 0};
        int good = r && api->read(r, head, sizeof head) == 0 && head[0] == CE96_PACKAGE && head[3] == CE96;
        if (g_next_mastery && !good)
        {
            uint32_t none = 0;
            api->write(at + WC_PACKAGE, &none, sizeof none);
            failed++;
            LOG("CE-96 Lasgun: package %u was written to its record but the game's lookup gave %p (package %u, weapon %08X): put back to 0 (%d of 3)",
                CE96_PACKAGE, (void*)r, head[0], head[3], failed);
        }
        else if (log_it)
        {
            said++;
            LOG("CE-96 Lasgun: its package id was 0 (the Dune warbond mod's port had set it): HellForge's %u is back in its record; the game's record is at %p (index %u)",
                CE96_PACKAGE, (void*)r, head[1]);
        }
    }
    else if (pkg != CE96_PACKAGE && pkg != 0 && log_it) { said++; LOG("CE-96 Lasgun: its record names package %u, not %u: left alone", pkg, CE96_PACKAGE); }
}


/* ---- 0.9.1: the Laser DMR mod's LAS-55 Partisan has no muzzle; the CE-96's layout is queued early; what the records say, in the log ---------- */
/* The Laser DMR mod (Giblett) builds the LAS-55 Partisan on the Scythe. In its own handler of HF_EVENT_ENTITIES_READY it writes the Scythe's default
 * attachments over the Partisan's record, packed without a gap, the 10x for the optic and without the heat sink: and the Scythe's own muzzle
 * (slot 4) stays in that list, so the Partisan came with the Scythe's muzzle on its barrel and no muzzle to choose in its menu. The weapon
 * has none of its own: PARTISAN_FROM seconds after the entities are ready (the mod's write is in the same event) the Scythe's muzzle in the
 * slot-4 pair of the Partisan's defaults is replaced by No Muzzle (NO_MUZZLE: the card other weapons get as their own barrel), the pair staying
 * where it is, and nothing else in the record is changed. HellForge's own field edit is tried first (the way the Laser DMR mod wrote its defaults); if the
 * record still holds the pair a second later, the pairs are written into it directly. The record is watched for PARTISAN_WINDOW seconds.
 *
 * The CE-96 (the Dune warbond mod's): its record is created when the game loads its entities, as a copy of the Scythe's, and the game fills a
 * weapon's slots from its defaults then, ahead of the repair above (ce96_repair). The paint-only layout is queued from HF_EVENT_GAME_LOADED
 * (the Dune mod has added the weapon by then, after this mod's own init), so the record is made with it. If HellForge refuses the edit, the log says so
 * and ce96_repair works as before.
 *
 * records_tick (audit_weapon) writes what the CE-96's and the Partisan's records hold into the log at 6, 40, 100 and 240 seconds after the
 * entities are ready (read only): a record that something changes again later shows in it.
 *
 * The Partisan's saved muzzle (0.9.1, third try): the player's own saved picks are applied when the game reads the profile, about 1.5 s
 * before the entities-ready event, while the Partisan's record is still the Scythe's copy. The Scythe's muzzle was saved in slot 4 then (the
 * armory showed it), and neither taking it out of the defaults afterwards, nor taking slot 4 out of the weapon's slots (the second try:
 * the pick stayed), nor asking HellForge to clear the pick (set_item_pick takes an item, and 0 is none: "no customization item has that
 * id") takes it off the weapon. A weapon whose muzzle is plain gets the pick No Muzzle (NO_MUZZLE) in slot 4, as the Peacemaker's and the
 * Breaker's saved picks show. So the Partisan keeps its muzzle slot and No Muzzle becomes its default there: queue_partisan_early queues
 * that for the entity load (the record has it when the game reads the profile), partisan_repair puts it back after the Laser DMR mod's
 * handler has written the Scythe's muzzle, and partisan_pick, once the default is in the record, sets the saved pick to it
 * (set_item_pick: a game item is taken as the weapon's default of the slot). Each says in the log what it did and what HellForge answered. */
#define PARTISAN         0xEA9F8304u            /* LAS-55 Partisan (the Laser DMR mod's): loadout id */
#define PARTISAN_ENTITY  0xEA9F8304BA6BB3DEull  /* its entity (the hash of its name, so the same on every PC) */
#define CE96_ENTITY      0xD279077DE9D2CA75ull  /* the CE-96 Lasgun's entity (the Dune warbond mod's) */
#define MUZZLE_SLOT_ID   4u
#define PARTISAN_FROM    1.5f                   /* seconds after the entities are ready before the Partisan's record is touched: the Laser DMR mod's write is in the same event */
#define PARTISAN_WINDOW  45.0f                  /* seconds it is watched after the entities are ready */
#define PARTISAN_TRIES   6                      /* writes at most in one window */

static float g_partisan_window;                 /* seconds left of the window; set by HF_EVENT_ENTITIES_READY */
static float g_ready_clock;                     /* seconds since HF_EVENT_ENTITIES_READY */
static int g_partisan_stage;                    /* 0 not changed yet, 1 field edit queued, 2 written directly, 3 as wanted */
static int g_partisan_tries;
static int g_audit_next;                        /* the next of kAuditAt to log */
static const float kAuditAt[] = {6.0f, 40.0f, 100.0f, 240.0f};
#define SCYTHE_MUZZLE    3910662043u            /* the Scythe's muzzle (slot 4): what the Partisan inherits and what the profile saved on it */
#define NO_MUZZLE        175121524u             /* 'No Muzzle': the weapon's own barrel; the card this mod gives other weapons as their muzzle slot's default (kSlotEdits), and the pick saved on the Peacemaker, Breaker, Arbitrator, Evictor... */
#define PICK_FROM        2.0f                   /* seconds after the entities are ready before the saved picks are read */
#define PICK_UNTIL       120.0f                 /* and the last second a pick is waited for */
#define PICK_TRIES       3                      /* clearing requests at most */
static int g_pick_state;                        /* 0 looking, 1 clearing asked, 2 done, 3 given up */
static int g_pick_tries;
static float g_pick_wait;

static void text_pairs(const uint32_t* d, int n, char* out, size_t cap)
{
    size_t k = 0;
    out[0] = 0;
    for (int i = 0; i + 1 < n; i += 2)
    {
        if (d[i] == 0 && d[i + 1] == 0) continue;
        int w = snprintf(out + k, cap - k, "%s%u/%u", k ? " " : "", d[i], d[i + 1]);
        if (w < 0 || (size_t)w >= cap - k) break;
        k += (size_t)w;
    }
    if (!k) snprintf(out, cap, "none");
}

static void text_list(const uint32_t* d, int n, char* out, size_t cap)
{
    size_t k = 0;
    out[0] = 0;
    for (int i = 0; i < n; i++)
    {
        if (d[i] == 0) continue;
        int w = snprintf(out + k, cap - k, "%s%u", k ? " " : "", d[i]);
        if (w < 0 || (size_t)w >= cap - k) break;
        k += (size_t)w;
    }
    if (!k) snprintf(out, cap, "none");
}

/* a weapon's customization record: 1 found (*at), 0 not there, -1 this HellForge cannot look. fallback: the entity to use when the
 * game has no loadout id for it (0: none) */
static int wc_record(const HfApi* api, uint32_t weapon, uint64_t fallback, uintptr_t* at)
{
    if (api->size < offsetof(HfApi, weapon_entity) + sizeof(void*) || !api->component_record || !api->weapon_entity || !api->read || !api->write) return -1;
    uint64_t entity = api->weapon_entity(weapon);
    if (!entity) entity = fallback;
    if (!entity) return 0;
    uint32_t stride = 0;
    uintptr_t rec = api->component_record("WeaponCustomizationComponentData", entity, &stride);
    if (!rec || stride < WC_MIN_STRIDE) return 0;
    *at = rec;
    return 1;
}

/* the CE-96's paint-only layout, queued for the game's entity load (HF_EVENT_GAME_LOADED) */
static void queue_ce96_early(const HfApi* api, HfMod* mod)
{
    int queued = 0, refused = 0;
    for (int i = 0; i < 10 && !refused; i++)
    {
        HfField f = HF_FIELD_AT(WeaponCustomization, slots, i);
        HfValue v = HF_U32(i == 0 ? PAINT_SLOT_ID : 0u);
        if (api->set_field(mod, (HfRef)CE96_ENTITY, &f, &v)) refused++; else queued++;
    }
    for (int i = 0; i < 20 && !refused; i++)
    {
        HfField f = HF_FIELD_AT(WeaponCustomization, defaults, i);
        HfValue v = HF_U32(i == 0 ? PAINT_SLOT_ID : (i == 1 ? DEFAULT_PAINT : 0u));
        if (api->set_field(mod, (HfRef)CE96_ENTITY, &f, &v)) refused++; else queued++;
    }
    if (refused) LOG("CE-96 Lasgun: its paint-only slots and defaults were not queued for the entity load (HellForge refused the edit after %d: the weapon is not added yet, or the Dune warbond mod is off); the record is repaired once the entities are ready", queued);
    else LOG("CE-96 Lasgun: its paint-only slots and defaults are queued for the game's entity load (%d edits)", queued);
}

/* the Partisan's defaults with No Muzzle in the muzzle pair, queued for the game's entity load (HF_EVENT_GAME_LOADED) like the CE-96's layout.
 * The record the Laser DMR mod gets from the Scythe holds slots 2 1 4 5 3 (this mod's log, every session; the slots stay as they are). Its
 * defaults, once its own handler has written them (HF_EVENT_ENTITIES_READY, after the game has read the profile), are the pairs below with the
 * Scythe's muzzle 4/3910662043 in the first (this mod's log, every session: the 10x for the optic, the underbarrel's default, the default
 * paint); partisan_repair puts No Muzzle back in that pair afterwards. Queued first, the record has No Muzzle as its muzzle default when the
 * game reads the profile. */
static void queue_partisan_early(const HfApi* api, HfMod* mod)
{
    static const uint32_t defaults[20] = {MUZZLE_SLOT_ID, NO_MUZZLE, 2, 3840270279u, 1, 3651359518u, 3, 2163992125u};
    int queued = 0, refused = 0;
    for (int i = 0; i < 20 && !refused; i++)
    {
        HfField f = HF_FIELD_AT(WeaponCustomization, defaults, i);
        HfValue v = HF_U32(defaults[i]);
        if (api->set_field(mod, (HfRef)PARTISAN_ENTITY, &f, &v)) refused++; else queued++;
    }
    if (refused) LOG("LAS-55 Partisan: its defaults with No Muzzle were not queued for the entity load (HellForge refused the edit after %d: the weapon is not added yet, or the Laser DMR mod is off)", queued);
    else LOG("LAS-55 Partisan: its defaults (4/%u 2/3840270279 1/3651359518 3/2163992125: No Muzzle for the muzzle) are queued for the game's entity load (%d edits)", NO_MUZZLE, queued);
}

static void partisan_repair(HfMod* mod, float dt)
{
    static float wait = 1.0f;
    static int off, clean_said, gave_up;
    if (!g_entities_ready || off || g_partisan_window <= 0) return;
    g_partisan_window -= dt;
    if (g_partisan_window <= 0)
    {
        g_partisan_window = 0;
        LOG("LAS-55 Partisan: its record is not looked at again until the game loads its entities again (stage %d, %d write(s))", g_partisan_stage, g_partisan_tries);
        return;
    }
    wait += dt;
    if (wait < 1.0f) return;
    wait = 0;
    if (g_ready_clock < PARTISAN_FROM || gave_up) return;
    const HfApi* api = HF_API(mod);
    uintptr_t at = 0;
    int have = wc_record(api, PARTISAN, PARTISAN_ENTITY, &at);
    if (have < 0) { off = 1; LOG("LAS-55 Partisan: this HellForge cannot find a weapon's record: its muzzle is not looked at"); return; }
    if (have == 0) return;                                                       /* the Laser DMR mod is off */
    uint32_t defaults[20], slots[10];
    if (api->read(at + WC_DEFAULTS, defaults, sizeof defaults) != 0 || api->read(at + WC_SLOTS, slots, sizeof slots) != 0) return;

    uint32_t want[20];
    memcpy(want, defaults, sizeof want);
    int found = 0, has_pair = 0;
    for (int i = 0; i < 20; i += 2)
    {
        if (want[i] != MUZZLE_SLOT_ID) continue;
        has_pair = 1;
        if (want[i + 1] == NO_MUZZLE) continue;
        want[i + 1] = NO_MUZZLE;                                                 /* the pair stays where it is: only its item changes */
        found++;
    }
    if (!has_pair)
        for (int i = 0; i < 20; i += 2)
            if (want[i] == 0 && want[i + 1] == 0) { want[i] = MUZZLE_SLOT_ID; want[i + 1] = NO_MUZZLE; found++; break; }
    char before[256], after[256], list[96];
    if (!found)
    {
        if (g_partisan_stage == 1 || g_partisan_stage == 2)
        {
            g_partisan_stage = 3;
            text_pairs(defaults, 20, after, sizeof after);
            LOG("LAS-55 Partisan: its defaults are now %s: No Muzzle in slot 4", after);
        }
        else if (g_partisan_stage == 0 && !clean_said)
        {
            clean_said = 1;
            text_pairs(defaults, 20, after, sizeof after);
            LOG("LAS-55 Partisan: its defaults are %s: the muzzle default is No Muzzle already", after);
        }
        return;
    }
    if (g_partisan_tries >= PARTISAN_TRIES)
    {
        gave_up = 1;
        LOG("LAS-55 Partisan: the muzzle default is still not No Muzzle in its record after %d write(s): left as it is", g_partisan_tries);
        return;
    }
    text_pairs(defaults, 20, before, sizeof before);
    text_pairs(want, 20, after, sizeof after);
    text_list(slots, 10, list, sizeof list);
    g_partisan_tries++;
    if (g_partisan_window < 10.0f) g_partisan_window = 10.0f;                  /* a write keeps the window open at least this long */
    if (g_partisan_stage == 0)
    {
        int queued = 0, refused = 0;
        for (int i = 0; i < 20; i++)
        {
            if (want[i] == defaults[i]) continue;
            HfField f = HF_FIELD_AT(WeaponCustomization, defaults, i);
            HfValue v = HF_U32(want[i]);
            if (api->set_field(mod, (HfRef)PARTISAN_ENTITY, &f, &v)) refused++; else queued++;
        }
        g_partisan_stage = 1;
        LOG("LAS-55 Partisan: defaults were %s (slots %s): the Scythe's muzzle becomes No Muzzle, now %s (%d field edit(s) queued, %d refused)", before, list, after, queued, refused);
        return;
    }
    if (api->write(at + WC_DEFAULTS, want, sizeof want) == 0)
    {
        g_partisan_stage = 2;
        LOG("LAS-55 Partisan: the record still had %s: written directly, now %s", before, after);
    }
    else LOG("LAS-55 Partisan: its defaults could not be written");
}

/* once the game has the player's picks and the record's muzzle default is No Muzzle: the Partisan's saved muzzle pick (the Scythe's, or none)
 * is set to No Muzzle (HellForge's set_item_pick, SDK 23: a game item is taken as the weapon's default of the slot) */
static void partisan_pick(HfMod* mod, float dt)
{
    static int said_already;
    if (!g_entities_ready || g_pick_state >= 2) return;
    g_pick_wait += dt;
    if (g_pick_wait < 1.0f || g_ready_clock < PICK_FROM) return;
    g_pick_wait = 0;
    const HfApi* api = HF_API(mod);
    if (api->size < offsetof(HfApi, set_item_pick) + sizeof(void*) || !api->item_pick || !api->set_item_pick)
    {
        g_pick_state = 3;
        LOG("LAS-55 Partisan: this HellForge cannot read or set a weapon's saved picks (it needs SDK 23): its saved muzzle is not looked at");
        return;
    }
    uintptr_t at = 0;
    if (wc_record(api, PARTISAN, PARTISAN_ENTITY, &at) <= 0) { g_pick_state = 2; return; }      /* the Laser DMR mod is off */
    uint32_t paint = api->item_pick(mod, PARTISAN, PAINT_SLOT_ID);
    uint32_t muzzle = api->item_pick(mod, PARTISAN, MUZZLE_SLOT_ID);
    if (muzzle == NO_MUZZLE)
    {
        if (g_pick_state == 1) LOG("LAS-55 Partisan: its saved muzzle pick is No Muzzle now (slot 4 shows %u)", muzzle);
        else if (!said_already) { said_already = 1; LOG("LAS-55 Partisan: its saved muzzle pick is No Muzzle already"); }
        g_pick_state = 2;
        return;
    }
    if (muzzle != 0 && muzzle != SCYTHE_MUZZLE)
    {
        g_pick_state = 2;
        LOG("LAS-55 Partisan: its saved muzzle pick is item %u, neither the Scythe's muzzle nor No Muzzle: left alone", muzzle);
        return;
    }
    if (muzzle == 0 && paint == 0)                                                                /* the game has not shown the picks yet */
    {
        if (g_ready_clock > PICK_UNTIL)
        {
            g_pick_state = 3;
            LOG("LAS-55 Partisan: the game showed none of its saved picks within %.0f s: its muzzle pick is not looked at", (double)PICK_UNTIL);
        }
        return;
    }
    uint32_t defaults[20];
    int has_default = 0;
    if (api->read(at + WC_DEFAULTS, defaults, sizeof defaults) == 0)
        for (int i = 0; i < 20; i += 2)
            if (defaults[i] == MUZZLE_SLOT_ID && defaults[i + 1] == NO_MUZZLE) has_default = 1;
    if (!has_default)                                                                             /* partisan_repair has not written it yet */
    {
        if (g_ready_clock > PICK_UNTIL)
        {
            g_pick_state = 3;
            LOG("LAS-55 Partisan: its record never got No Muzzle as its muzzle default within %.0f s: its saved muzzle pick is left as it is", (double)PICK_UNTIL);
        }
        return;
    }
    if (g_pick_tries >= PICK_TRIES)
    {
        g_pick_state = 3;
        LOG("LAS-55 Partisan: its saved muzzle pick is still %u after %d request(s) to set No Muzzle: left as it is", muzzle, g_pick_tries);
        return;
    }
    g_pick_tries++;
    int rc = api->set_item_pick(mod, PARTISAN, MUZZLE_SLOT_ID, NO_MUZZLE);
    g_pick_state = 1;
    LOG("LAS-55 Partisan: its saved muzzle pick is %s (%u): setting it to No Muzzle (%u), request %d: HellForge answered %d (0 queued, 1 refused)",
        muzzle ? "the Scythe's muzzle" : "none", muzzle, NO_MUZZLE, g_pick_tries, rc);
    if (rc != 0)
    {
        g_pick_state = 3;
        LOG("LAS-55 Partisan: HellForge refused to set slot 4 (its reason is in the lines just before this one): the saved pick stays");
    }
}

static void audit_weapon(HfMod* mod, const char* label, uint32_t weapon, uint64_t fallback, float when)
{
    const HfApi* api = HF_API(mod);
    uintptr_t at = 0;
    int have = wc_record(api, weapon, fallback, &at);
    if (have <= 0) { LOG("%s, %.0f s after the entities were ready: no customization record to read", label, (double)when); return; }
    uint32_t defaults[20], slots[10], pkg = 0;
    if (api->read(at + WC_DEFAULTS, defaults, sizeof defaults) != 0 || api->read(at + WC_SLOTS, slots, sizeof slots) != 0 ||
        api->read(at + WC_PACKAGE, &pkg, sizeof pkg) != 0)
    { LOG("%s, %.0f s after the entities were ready: its record could not be read", label, (double)when); return; }
    char a[256], b[96], raw[96], picks[128];
    text_pairs(defaults, 20, a, sizeof a);
    text_list(slots, 10, b, sizeof b);
    {
        size_t k = 0;
        raw[0] = 0;
        for (int i = 0; i < 10; i++)
        {
            int w = snprintf(raw + k, sizeof raw - k, "%s%u", i ? "," : "", slots[i]);
            if (w < 0 || (size_t)w >= sizeof raw - k) break;
            k += (size_t)w;
        }
    }
    if (api->size >= offsetof(HfApi, item_pick) + sizeof(void*) && api->item_pick)
    {
        size_t k = 0;
        picks[0] = 0;
        for (uint32_t s = 1; s <= 6; s++)
        {
            uint32_t p = api->item_pick(mod, weapon, s);
            if (!p) continue;
            int w = snprintf(picks + k, sizeof picks - k, "%s%u/%u", k ? " " : "", s, p);
            if (w < 0 || (size_t)w >= sizeof picks - k) break;
            k += (size_t)w;
        }
        if (!k) snprintf(picks, sizeof picks, "none");
    }
    else snprintf(picks, sizeof picks, "not readable");
    LOG("%s, %.0f s after the entities were ready: slots %s (raw %s); defaults %s; package %u; saved picks %s", label, (double)when, b, raw, a, pkg, picks);
}

static void records_tick(HfMod* mod, float dt)
{
    if (!g_entities_ready) return;
    g_ready_clock += dt;
    partisan_repair(mod, dt);
    partisan_pick(mod, dt);
    if (g_audit_next < (int)(sizeof kAuditAt / sizeof kAuditAt[0]) && g_ready_clock >= kAuditAt[g_audit_next])
    {
        float when = kAuditAt[g_audit_next++];
        audit_weapon(mod, "CE-96 Lasgun", CE96, 0, when);
        audit_weapon(mod, "LAS-55 Partisan", PARTISAN, PARTISAN_ENTITY, when);
    }
}

static void camo_resync(HfMod* mod, float dt)
{
    static float waited;
    static int done;
    if (done || !g_root[0] || !g_made_done) return;
    waited += dt;
    if (waited < 15.0f) return;
    done = 1;
    ModCamo before[MAX_CAMOS];
    int before_n = g_camo_n;
    memcpy(before, g_camos, sizeof before);
    g_camo_n = 0;
    if (!camo_read_list(1) || g_camo_n == 0) { g_camo_n = before_n; memcpy(g_camos, before, sizeof before); LOG("mod camos: none to add to the records"); return; }
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0] && n < 32; n++)
    {
        uintptr_t old = g_made_record[n];
        g_made_record[n] = 0;
        if (!make_record(mod, n)) g_made_record[n] = old;
    }
    if (g_ce96_record)
    {
        uintptr_t rec = 0;
        if (make_ce96(mod, &rec) > 0) g_ce96_record = rec;
    }
    LOG("mod camos: %d camo(s) added to the weapons' records in memory", g_camo_n);
}

static void tick(HfMod* mod, float dt, void* user)
{
    (void)user;
    trace_key();
    xb_tick(mod);
    xp_snd_drain(mod);
    if (g_dump_req) { InterlockedExchange(&g_dump_req, 0); dump_attachment_items(mod); }
    ce96_repair(mod, dt);
    records_tick(mod, dt);
    level1_early(mod, dt);
    if (HF_API(mod)->game_state(mod) != HF_STATE_SHIP) return;
    pos_tick(dt);
    watch_loadout(mod, dt);
    if (!g_edited)
    {
        if (!g_wrapped) g_wrapped = wrap_text(mod);
        static int tries;
        if (g_wrapped && edit_cards(mod)) g_edited = 1;
        else if (g_wrapped && ++tries > 600) { g_edited = 1; LOG("some card edits were not found in the game's card table: given up"); }
    }
    if (!g_owned_done) own_free(mod);
    if (!g_made_done && g_next_mastery)
    {
        int all = 1;
        for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0] && n < 32; n++) if (!g_made_record[n] && !make_record(mod, n)) all = 0;
        static int tries;
        if (all || ++tries > 300) g_made_done = 1;
    }
    if (!g_ce96_done && g_next_mastery)
    {
        static int tries;
        uintptr_t rec = 0;
        int made = make_ce96(mod, &rec);
        if (made > 0) g_ce96_record = rec;
        if (made != 0) g_ce96_done = 1;
        else if (++tries > 3000)
        {
            g_ce96_done = 1;
            if (HF_API(mod)->size >= offsetof(HfApi, weapon_entity) + sizeof(void*) && HF_API(mod)->weapon_entity && HF_API(mod)->weapon_entity(CE96))
                LOG("CE-96 Lasgun: it is in the game but the game's lookup finds no mastery package for it: no profile made");
            else LOG("CE-96 Lasgun: it is not in the game (the HELLDIVERS X DUNE warbond mod is off): no profile made");
        }
    }
    if (!g_probe_done && g_owned_done && g_made_done) mastery_probe(mod);
    camo_resync(mod, dt);
    paint_diag(mod, dt);
    sightliner_scrub(mod, dt);
    shear_tick(mod, dt);
    level1_tick(mod, dt);
    hide_tick(mod, dt);
    if (!g_risk_done && HF_API(mod)->size >= offsetof(HfApi, load_package) + sizeof(void*))
    {
        static int calls;
        if (calls++ % 60 == 0)
        {
            int state = HF_API(mod)->load_package(mod, RISK_PACKAGE);
            if (state == HF_PACKAGE_RESIDENT) { g_risk_done = 1; LOG("the Arbitrator's package is loaded (for the Shotgun Risk's model)"); }
            else if (!state || calls > 60 * 120) { g_risk_done = 1; LOG("the Arbitrator's package could not be loaded: %s", HF_API(mod)->last_log(mod)); }
        }
    }
}


/* ---- a probe of the game's weapon mastery records (read only) ----------------------------------------------------- */

/* game.dll (build 25480438) 0x11F4F00: weapon item id -> its mastery record, 0 for a weapon without one. The record is 112
 * bytes with its levels at +0x60 (count at +0x68), each level 0x848 bytes. This only reads and logs them, to learn the
 * layout before a secondary weapon is given a mastery of its own. */
#define AT_MASTERY_LOOKUP 0x11F4F00u

static void dump_words(const char* what, const uint8_t* p, size_t n)
{
    char line[400];
    size_t used = 0;
    int count = 0;
    for (size_t off = 0; off + 8 <= n; off += 8)
    {
        uint64_t w;
        memcpy(&w, p + off, 8);
        if (!w) continue;
        used += (size_t)snprintf(line + used, sizeof line - used, " +%zX=%llX", off, (unsigned long long)w);
        if (++count % 6 == 0 || used > 300) { LOG("%s:%s", what, line); used = 0; line[0] = 0; }
    }
    if (used) LOG("%s:%s", what, line);
}

static void probe_one(HfMod* mod, uintptr_t game, uint32_t weapon, const char* name, uint32_t first_levels)
{
    typedef uintptr_t (*MasteryFn)(uint32_t);
    uintptr_t root = ((MasteryFn)(game + AT_MASTERY_LOOKUP))(weapon);
    if (!root) { LOG("probe %s (%08X): no mastery record", name, weapon); return; }
    uint8_t r[112];
    if (HF_API(mod)->read(root, r, sizeof r) != 0) { LOG("probe %s: the record could not be read", name); return; }
    uint64_t levels = 0;
    uint32_t nl = 0;
    memcpy(&levels, r + 0x60, 8);
    memcpy(&nl, r + 0x68, 4);
    LOG("probe %s (%08X): record at %llX, %u level(s) at %llX", name, weapon, (unsigned long long)root, nl, (unsigned long long)levels);
    dump_words("probe record", r, sizeof r);
    if (!levels || !nl || nl > 64) return;
    for (uint32_t L = 0; L < nl; L++)
    {
        if (L >= first_levels && L + 1 != nl) continue;
        static uint8_t lv[0x848];
        if (HF_API(mod)->read((uintptr_t)levels + (uintptr_t)L * 0x848u, lv, sizeof lv) != 0) { LOG("probe %s level %u: not readable", name, L); continue; }
        char tag[64];
        snprintf(tag, sizeof tag, "probe %s level %u", name, L);
        dump_words(tag, lv, sizeof lv);
        /* the arrays the level points to (rewards, unlocks): the first 48 bytes of each */
        for (size_t off = 0; off + 16 <= sizeof lv; off += 8)
        {
            uint64_t ptr = 0;
            uint32_t cnt = 0;
            memcpy(&ptr, lv + off, 8);
            memcpy(&cnt, lv + off + 8, 4);
            if (ptr > 0x10000 && ptr < 0x7FFFFFFFFFFFull && cnt > 0 && cnt <= 64 && (off == 0x828 || off == 0x838))
            {
                uint8_t item[48];
                if (HF_API(mod)->read((uintptr_t)ptr, item, sizeof item) == 0)
                {
                    snprintf(tag, sizeof tag, "probe %s level %u array +%zX (%u)", name, L, off, cnt);
                    dump_words(tag, item, sizeof item);
                }
            }
        }
    }
}

static void mastery_probe(HfMod* mod)
{
    uintptr_t game = HF_API(mod)->module_base("game.dll", NULL);
    g_probe_done = 1;
    if (!AA_DIAG) return;   /* 0.9.6: it only writes log lines */
    if (!game || !HF_API(mod)->code_matches(game + AT_MASTERY_LOOKUP, "48 83 EC 28 E8 57 2C FF FF 8B D0 48 8B 05"))
    { LOG("probe: the mastery lookup is not the reviewed code: nothing read"); return; }
    probe_one(mod, game, 0xAA035309u, "Liberator", 3);
    probe_one(mod, game, 0xED550938u, "Redeemer", 1);
}



/* ---- a mastery record for a secondary ---------------------------------------------------------------------------- */

/* The game's lookup (0x11F4F00, weapon item id -> record) starts from the weapon's category and has records for
 * primaries only: a package in the data does not give a secondary one (the probe said so). So the record is made here, in
 * the game's own layout, from the package this mod puts in the data, and returned by a hook on the lookup for the weapons
 * in kNewPackages. Layout (read from the Liberator's record, see the probe): the record is 112 bytes: +0 package id,
 * +4 the package's index in the data, +8 type (2), +0xC the weapon, +0x60 the levels, +0x68 their count. A level is 0x848
 * bytes: +0 number, +4 XP needed, +8 requirement type, +0x828 free rewards (12 bytes each: type 1, item, amount) and their
 * count at +0x830, +0x838 unlocks (0x30 bytes each: +0 item, +4 amount, +0xC the price's currency, +0x10 its amount) and
 * their count at +0x840. Every level is copied from the Liberator's so that nothing unread is left empty. */
#define LEVEL_BYTES 0x848u
#define REWARD_BYTES 12u
#define UNLOCK_BYTES 0x30u
#define MAX_LEVEL_REWARDS 32u
#define MAX_LEVEL_UNLOCKS 24u
static uintptr_t MasteryDetour(uint32_t weapon)
{
    uintptr_t r = g_next_mastery(weapon);
    if (weapon == SHEAR && r && g_shear_record) { TRACE("MasteryPackageOf(%u) -> %p (this mod's Shear record)", weapon, (void*)g_shear_record); return g_shear_record; }
    if (weapon == CE96 && g_ce96_record) { TRACE("MasteryPackageOf(%u) -> %p (this mod's CE-96 record)", weapon, (void*)g_ce96_record); return g_ce96_record; }
    if (r || !weapon) { TRACE("MasteryPackageOf(%u) -> %p (game's own)", weapon, (void*)r); return r; }
    for (size_t i = 0; i < sizeof kNewPackages / sizeof kNewPackages[0] && i < 32; i++)
        if (kNewPackages[i].weapon == weapon) { TRACE("MasteryPackageOf(%u) -> %p (this mod's record %zu)", weapon, (void*)g_made_record[i], i); return g_made_record[i]; }
    TRACE("MasteryPackageOf(%u) -> none", weapon);
    return r;
}

/* ---- the R-40 Sightliner (Scope of Authority Backport) ------------------------------------------------------------- */

/* Scope of Authority builds the Sightliner's mastery as a copy of the Diligence Counter Sniper's record, so the 2x Tube Red Dot and
 * the Iron Sights this mod gives the Counter Sniper came with it (0.21.24). The copy is made after the game's data is loaded,
 * and Scope of Authority's hook on the lookup sits in front of this mod's, so the record is read back here, through the whole
 * chain, once the Sightliner is in the game, and those two are taken out of it. A second pass 10 s later checks the record Scope of Authority
 * hands out by then (a pass that still takes something out is followed by another, 5 at most). Each HF_EVENT_ENTITIES_READY arms the passes. Each array that loses an entry is
 * rebuilt in memory of this mod's own (the copy may share its arrays with the Counter Sniper's record), and the level's pointer and
 * count are written. The levels' contents are logged so that the Extended Magazine can be found. */
#define SIGHTLINER 0x41F2DEF4u
static void sl_list(const char* tag, const uint8_t* p, uint32_t n, size_t stride, size_t at)
{
    char line[400];
    size_t used = 0;
    for (uint32_t i = 0; i < n && i < 24 && used < 340; i++)
    {
        uint32_t id;
        memcpy(&id, p + (size_t)i * stride + at, 4);
        used += (size_t)snprintf(line + used, sizeof line - used, " %u", id);
    }
    DLOG("%s (%u):%s", tag, n, line);
}
static int sl_filter(HfMod* mod, uintptr_t level, uintptr_t ptr_at, uintptr_t cnt_at, size_t stride, size_t id_at, const uint32_t* banned, size_t nb, uint32_t L, const char* what, const char* who)
{
    uint64_t ptr = 0;
    uint32_t cnt = 0;
    if (HF_API(mod)->read(level + ptr_at, &ptr, 8) != 0 || HF_API(mod)->read(level + cnt_at, &cnt, 4) != 0 || !ptr || !cnt || cnt > 64) return 0;
    uint8_t* copy = (uint8_t*)calloc(cnt + 1u, stride);
    if (!copy) return 0;
    if (HF_API(mod)->read((uintptr_t)ptr, copy, (size_t)cnt * stride) != 0) { free(copy); return 0; }
    uint32_t keep = 0;
    for (uint32_t i = 0; i < cnt; i++)
    {
        uint32_t id;
        memcpy(&id, copy + (size_t)i * stride + id_at, 4);
        int drop = 0;
        for (size_t b = 0; b < nb; b++) if (id == banned[b]) drop = 1;
        if (drop) { LOG("%s level %u: %s %u taken out", who, L + 1, what, id); continue; }
        if (keep != i) memcpy(copy + (size_t)keep * stride, copy + (size_t)i * stride, stride);
        keep++;
    }
    if (keep == cnt) { free(copy); return 0; }
    memset(copy + (size_t)keep * stride, 0, (size_t)(cnt - keep) * stride);
    /* in place, in the array the game allocated: 0.21.20 to 0.21.22 pointed the level at memory of this mod's own, which the game
     * then tried to free when it closed (a crash at every exit). The entries are moved down and the count lowered. */
    if (HF_API(mod)->write((uintptr_t)ptr, copy, (size_t)cnt * stride) != 0 || HF_API(mod)->write(level + cnt_at, &keep, 4) != 0) LOG("%s level %u: the %s array could not be written", who, L + 1, what);
    free(copy);
    return 1;
}
#define SL_VERIFY_AFTER 10.0f   /* seconds from one pass to the next */
#define SL_MAX_PASSES   5
#define SL_GIVE_UP      60.0f    /* seconds from the arming without a record with levels, then the passes stop */
static int g_sl_armed;           /* HF_EVENT_ENTITIES_READY has armed the passes and they are not done */
static int g_sl_passes;
static float g_sl_due, g_sl_elapsed;
static void sightliner_arm(void)
{
    g_sl_passes = 0;
    g_sl_due = 0;
    g_sl_elapsed = 0;
    g_sl_armed = 1;
}

static void sightliner_scrub(HfMod* mod, float dt)
{
    if (!g_sl_armed) return;
    g_sl_elapsed += dt;
    g_sl_due -= dt;
    if (g_sl_due > 0) return;
    g_sl_due = 1.0f;                                            /* until the record has levels: once a second */
    if (!modded_weapon_in_game(mod, SIGHTLINER))                /* 0.28.7: Scope of Authority is off: the game's lookup would fault on its id */
    {
        g_sl_armed = 0;
        LOG("Sightliner mastery: the R-40 Sightliner is not in the game (Scope of Authority is off): nothing to clean");
        return;
    }
    uintptr_t game = HF_API(mod)->module_base("game.dll", NULL);
    if (!game || !HF_API(mod)->code_matches(game + AT_MASTERY_LOOKUP, "48 83 EC 28 E8 57 2C FF FF 8B D0 48 8B 05"))
    {
        g_sl_armed = 0;
        LOG("Sightliner mastery: the game's mastery lookup is not the reviewed code: nothing cleaned");
        return;
    }
    typedef uintptr_t (*MasteryFn)(uint32_t);
    uintptr_t root = ((MasteryFn)(game + AT_MASTERY_LOOKUP))(SIGHTLINER);
    uint8_t r[112];
    uint64_t levels = 0;
    uint32_t nl = 0;
    if (root && HF_API(mod)->read(root, r, sizeof r) == 0)
    {
        memcpy(&levels, r + 0x60, 8);
        memcpy(&nl, r + 0x68, 4);
    }
    if (!root || !levels || !nl || nl > 64)
    {
        if (g_sl_passes || g_sl_elapsed > SL_GIVE_UP)
        {
            g_sl_armed = 0;
            LOG("Sightliner mastery: no record with levels after %.0f s (%d pass(es) made): stopped", g_sl_elapsed, g_sl_passes);
        }
        return;
    }
    g_sl_passes++;
    /* only the ids made for the Sightliner: an array that held the Counter Sniper's own ids might be shared with its record */
    const uint32_t banned[] = {child_of(841650739u, SIGHTLINER), child_of(1485903299u, SIGHTLINER)};
    const uint32_t banned_rewards[] = {banned[1]};
    int changed = 0;
    for (uint32_t L = 0; L < nl; L++)
    {
        uintptr_t lv = (uintptr_t)levels + (uintptr_t)L * LEVEL_BYTES;
        /* the 2x Tube Red Dot Scope of Authority gives the Sightliner as a level 22 reward stays: only the Counter Sniper's unlock goes */
        changed |= sl_filter(mod, lv, 0x828, 0x830, REWARD_BYTES, 4, banned_rewards, 1, L, "reward", "Sightliner");
        changed |= sl_filter(mod, lv, 0x838, 0x840, UNLOCK_BYTES, 0, banned, 2, L, "unlock", "Sightliner");
    }
    /* the first pass cleans the record that exists; the pass after it finds nothing when the record Scope of Authority made from it is clean */
    int last = (g_sl_passes >= 2 && !changed) || g_sl_passes >= SL_MAX_PASSES;
    if (g_sl_passes == 1 || changed || last)
    {
        LOG("Sightliner mastery, pass %d at %.0f s: record %llX, %u level(s)%s", g_sl_passes, g_sl_elapsed, (unsigned long long)root, nl,
            changed ? ", something was taken out" : "");
        for (uint32_t L = 0; L < nl; L++)
        {
            uintptr_t lv = (uintptr_t)levels + (uintptr_t)L * LEVEL_BYTES;
            uint64_t ptr = 0;
            uint32_t cnt = 0;
            uint8_t buf[24 * UNLOCK_BYTES];
            char tag[64];
            if (HF_API(mod)->read(lv + 0x828, &ptr, 8) == 0 && HF_API(mod)->read(lv + 0x830, &cnt, 4) == 0 && ptr && cnt && cnt <= 24 && HF_API(mod)->read((uintptr_t)ptr, buf, (size_t)cnt * REWARD_BYTES) == 0)
            { snprintf(tag, sizeof tag, "  level %u rewards", L + 1); sl_list(tag, buf, cnt, REWARD_BYTES, 4); }
            ptr = 0; cnt = 0;
            if (HF_API(mod)->read(lv + 0x838, &ptr, 8) == 0 && HF_API(mod)->read(lv + 0x840, &cnt, 4) == 0 && ptr && cnt && cnt <= 24 && HF_API(mod)->read((uintptr_t)ptr, buf, (size_t)cnt * UNLOCK_BYTES) == 0)
            { snprintf(tag, sizeof tag, "  level %u unlocks", L + 1); sl_list(tag, buf, cnt, UNLOCK_BYTES, 0); }
        }
    }
    if (last)
    {
        g_sl_armed = 0;
        if (changed) LOG("Sightliner mastery: still being changed after %d passes: stopped", g_sl_passes);
        else LOG("Sightliner mastery: clean after %d pass(es); no further passes until the game loads its entities again", g_sl_passes);
    }
    else g_sl_due = SL_VERIFY_AFTER;
}


static int make_record(HfMod* mod, size_t n)
{
    const NewPackage* np = &kNewPackages[n];
    const WeaponSet* set = NULL;
    if (n < 32 && g_pkg_fresh[n])
    {
        /* The game was served the file as it was before this launch: a record that names a package the game was not given
         * is left out (0.21.8 made nine of them on a first launch and the game crashed on start). Restart HellForge once. */
        LOG("weapon %u: its package was added to the file by this launch, so the game does not have it yet: no record made (restart HellForge once)", np->weapon);
        return 1;
    }
    uint32_t row = 0;
    if (!pkg_row_known(n, &row))
    {
        /* 0.28.11: the package is not in the file the game was served (or no copy of that file could be read): a record that names a package the
         * game was not given is left out, the same as above */
        LOG("weapon %u: its package %u is not in the file the game was served, so the game has no row for it: no record made (restart HellForge once)", np->weapon, np->package);
        return 1;
    }
    for (size_t w = 0; w < WEAPON_COUNT; w++) if (kWeapons[w].weapon == np->weapon) set = &kWeapons[w];
    if (!set) return 0;
    Rule extra[MAX_CAMOS];
    size_t n_extra = camo_extras(set, extra);
    uintptr_t donor = g_next_mastery(LIBERATOR);
    uint8_t root[112];
    uint64_t levels = 0;
    uint32_t nl = 0;
    if (!donor || HF_API(mod)->read(donor, root, sizeof root) != 0) { LOG("mastery record: the Liberator's record could not be read"); return 0; }
    memcpy(&levels, root + 0x60, 8);
    memcpy(&nl, root + 0x68, 4);
    if (!levels || !nl || nl > 64) { LOG("mastery record: unexpected level count %u", nl); return 0; }
    /* the unlock layout, checked on a level with two: the second entry must start where the first ends */
    uint8_t tmpl[UNLOCK_BYTES];
    int have_tmpl = 0, stride_ok = 0;
    for (uint32_t L = 0; L < nl; L++)
    {
        uint64_t ptr = 0;
        uint32_t cnt = 0;
        uintptr_t lv = (uintptr_t)levels + (uintptr_t)L * LEVEL_BYTES;
        if (HF_API(mod)->read(lv + 0x838, &ptr, 8) != 0 || HF_API(mod)->read(lv + 0x840, &cnt, 4) != 0 || !ptr || !cnt) continue;
        uint8_t two[2 * UNLOCK_BYTES];
        if (!have_tmpl && HF_API(mod)->read((uintptr_t)ptr, tmpl, sizeof tmpl) == 0) have_tmpl = 1;
        if (cnt >= 2 && HF_API(mod)->read((uintptr_t)ptr, two, sizeof two) == 0)
        {
            uint32_t a, b, ia, ib;
            memcpy(&a, two + 0xC, 4); memcpy(&b, two + UNLOCK_BYTES + 0xC, 4);
            memcpy(&ia, two, 4); memcpy(&ib, two + UNLOCK_BYTES, 4);
            stride_ok = a == REQUISITION && b == REQUISITION && ia && ib && ia != ib;
            if (stride_ok) break;
        }
    }
    uint32_t tmpl_currency = 0;
    if (have_tmpl) memcpy(&tmpl_currency, tmpl + 0xC, 4);
    if (!have_tmpl || !stride_ok || tmpl_currency != REQUISITION) { LOG("mastery record: the unlock layout is not the one read (entry %d, stride %d): no record made", have_tmpl, stride_ok); return 0; }
    const size_t per_level = LEVEL_BYTES + MAX_LEVEL_REWARDS * REWARD_BYTES + MAX_LEVEL_UNLOCKS * UNLOCK_BYTES;
    uint8_t* block = (uint8_t*)calloc(1, sizeof root + (size_t)nl * per_level);
    if (!block) return 0;
    uint8_t* lvl = block + sizeof root;
    uint8_t* arrays = lvl + (size_t)nl * LEVEL_BYTES;
    for (uint32_t L = 0; L < nl; L++)
    {
        uint8_t* d = lvl + (size_t)L * LEVEL_BYTES;
        if (HF_API(mod)->read((uintptr_t)levels + (uintptr_t)L * LEVEL_BYTES, d, LEVEL_BYTES) != 0) { free(block); LOG("mastery record: level %u could not be read", L + 1); return 0; }
        uint8_t* rew = arrays + (size_t)L * (MAX_LEVEL_REWARDS * REWARD_BYTES + MAX_LEVEL_UNLOCKS * UNLOCK_BYTES);
        uint8_t* unl = rew + MAX_LEVEL_REWARDS * REWARD_BYTES;
        uint32_t nr = 0, nu = 0;
        for (size_t i = 0; i < set->rule_count + n_extra; i++)
        {
            const Rule* r = i < set->rule_count ? &set->rules[i] : &extra[i - set->rule_count];
            if ((uint32_t)r->level != L + 1) continue;
            uint32_t child = child_of(r->card, np->weapon);
            if (r->free && nr < MAX_LEVEL_REWARDS)
            {
                uint32_t e[3] = {1u, child, 1u};
                memcpy(rew + nr * REWARD_BYTES, e, sizeof e);
                nr++;
            }
            else if (!r->free && nu < MAX_LEVEL_UNLOCKS)
            {
                uint8_t* e = unl + nu * UNLOCK_BYTES;
                memcpy(e, tmpl, UNLOCK_BYTES);
                memcpy(e + 0x0, &child, 4);
                memcpy(e + 0x10, &r->cost, 4);
                nu++;
            }
        }
        uint64_t rp = nr ? (uint64_t)(uintptr_t)rew : 0, up = nu ? (uint64_t)(uintptr_t)unl : 0;
        memcpy(d + 0x828, &rp, 8); memcpy(d + 0x830, &nr, 4);
        memcpy(d + 0x838, &up, 8); memcpy(d + 0x840, &nu, 4);
    }
    uint64_t lp = (uint64_t)(uintptr_t)lvl;
    memcpy(root + 0x0, &np->package, 4);
    memcpy(root + 0x4, &row, 4);
    memcpy(root + 0xC, &np->weapon, 4);
    memcpy(root + 0x60, &lp, 8);
    memcpy(block, root, sizeof root);
    g_made_record[n] = (uintptr_t)block;
    DLOG("mastery record made for weapon %u: package %u (row %u), %u levels", np->weapon, np->package, row, nl);
    return 1;
}


/* ---- 0.28.5: the CE-96 Lasgun (HELLDIVERS X DUNE warbond) ---------------------------------------------------------------------------- */
/* The Dune mod adds the CE-96 at run time as a copy of the LAS-5 Scythe, and HellForge gives the copy a mastery record of its own (package
 * 2395419596) that is a copy of the Scythe's, attachments and all. Its profile here is the PLAS-39 Accelerator Rifle's: the same 25 levels and
 * XP, no attachment cards at all, and the weapon patterns at the usual levels, plus the camos other mods add at the level and price of the
 * paint they copy. The weapon is not in the game's files, so nothing is patched: the game's lookup (MasteryDetour) is made to return a copy of
 * HellForge's record in which the rewards and unlocks of every level are rebuilt from kPaintOnlyRules. Every item the record names is first
 * checked against what HellForge's record holds (an id the game's catalogue has no row for crashed the armory's list once), so a rule whose
 * paint the weapon does not have is left out, and with fewer than half of them found nothing is changed. Returns 1 with the record in *out,
 * 0 while the weapon is not in the game yet, -1 when the record is not the layout read (nothing is changed then). */
static int make_ce96(HfMod* mod, uintptr_t* out)
{
    if (!g_next_mastery) return 0;
    if (!modded_weapon_in_game(mod, CE96)) return 0;            /* 0.28.7: with the HELLDIVERS X DUNE warbond mod off the game's lookup would fault */
    uintptr_t donor = g_next_mastery(CE96);
    if (!donor) return 0;
    uint8_t root[112];
    uint64_t levels = 0;
    uint32_t weapon = 0, nl = 0;
    if (HF_API(mod)->read(donor, root, sizeof root) != 0) { LOG("CE-96 Lasgun: its mastery record could not be read: nothing changed"); return -1; }
    memcpy(&weapon, root + 0xC, 4);
    memcpy(&levels, root + 0x60, 8);
    memcpy(&nl, root + 0x68, 4);
    if (weapon != CE96 || !levels || !nl || nl > 64) { LOG("CE-96 Lasgun: its record is not the layout read (weapon %08X, %u level(s)): nothing changed", (unsigned)weapon, nl); return -1; }

    /* what HellForge's record holds now, and the layout of an unlock entry (the second entry of a level starts where the first ends) */
    static uint32_t held[2048];
    size_t nheld = 0;
    uint8_t tmpl[UNLOCK_BYTES];
    int have_tmpl = 0, stride_ok = 0;
    for (uint32_t L = 0; L < nl; L++)
    {
        uintptr_t lv = (uintptr_t)levels + (uintptr_t)L * LEVEL_BYTES;
        uint64_t rp = 0, up = 0;
        uint32_t nr = 0, nu = 0;
        if (HF_API(mod)->read(lv + 0x828, &rp, 8) != 0 || HF_API(mod)->read(lv + 0x830, &nr, 4) != 0 ||
            HF_API(mod)->read(lv + 0x838, &up, 8) != 0 || HF_API(mod)->read(lv + 0x840, &nu, 4) != 0 || nr > 64 || nu > 64)
        { LOG("CE-96 Lasgun: level %u of its record could not be read: nothing changed", L + 1); return -1; }
        for (uint32_t i = 0; rp && i < nr; i++)
        {
            uint32_t e[3] = {0, 0, 0};
            if (HF_API(mod)->read((uintptr_t)rp + (uintptr_t)i * REWARD_BYTES, e, sizeof e) != 0) break;
            if (nheld < sizeof held / sizeof held[0]) held[nheld++] = e[1];
        }
        for (uint32_t i = 0; up && i < nu; i++)
        {
            uint32_t id = 0;
            if (HF_API(mod)->read((uintptr_t)up + (uintptr_t)i * UNLOCK_BYTES, &id, 4) != 0) break;
            if (nheld < sizeof held / sizeof held[0]) held[nheld++] = id;
        }
        if (up && nu)
        {
            uint8_t two[2 * UNLOCK_BYTES];
            if (!have_tmpl && HF_API(mod)->read((uintptr_t)up, tmpl, sizeof tmpl) == 0) have_tmpl = 1;
            if (!stride_ok && nu >= 2 && HF_API(mod)->read((uintptr_t)up, two, sizeof two) == 0)
            {
                uint32_t a, b, ia, ib;
                memcpy(&a, two + 0xC, 4); memcpy(&b, two + UNLOCK_BYTES + 0xC, 4);
                memcpy(&ia, two, 4); memcpy(&ib, two + UNLOCK_BYTES, 4);
                stride_ok = a == REQUISITION && b == REQUISITION && ia && ib && ia != ib;
            }
        }
    }
    if (!have_tmpl || !stride_ok) { LOG("CE-96 Lasgun: the unlock layout of its record is not the one read (entry %d, stride %d): nothing changed", have_tmpl, stride_ok); return -1; }

    /* the rules to use: the paints of the PLAS-39's list that the record has, then the camos other mods add (each at the level and price of
     * the paint it copies) that it has */
    Rule use[64 + MAX_CAMOS];
    size_t nuse = 0, missing = 0, extra_missing = 0;
    for (size_t i = 0; i < kCe96Set.rule_count && nuse < 64; i++)
    {
        uint32_t id = child_of(kCe96Set.rules[i].card, CE96);
        int found = 0;
        for (size_t k = 0; k < nheld && !found; k++) found = held[k] == id;
        if (found) use[nuse++] = kCe96Set.rules[i]; else missing++;
    }
    if (nuse * 2 < kCe96Set.rule_count)
    {
        LOG("CE-96 Lasgun: only %zu of its %zu paint entries are in its record (the ids are not the game's formula, or the paints are not on it): nothing changed", nuse, kCe96Set.rule_count);
        return -1;
    }
    Rule extra[MAX_CAMOS];
    size_t n_extra = camo_extras(&kCe96Set, extra);
    for (size_t i = 0; i < n_extra; i++)
    {
        uint32_t id = child_of(extra[i].card, CE96);
        int found = 0;
        for (size_t k = 0; k < nheld && !found; k++) found = held[k] == id;
        if (found) use[nuse++] = extra[i]; else extra_missing++;
    }

    const size_t per_level = LEVEL_BYTES + MAX_LEVEL_REWARDS * REWARD_BYTES + MAX_LEVEL_UNLOCKS * UNLOCK_BYTES;
    uint8_t* block = (uint8_t*)calloc(1, sizeof root + (size_t)nl * per_level);
    if (!block) return -1;
    uint8_t* lvl = block + sizeof root;
    uint8_t* arrays = lvl + (size_t)nl * LEVEL_BYTES;
    size_t put_rewards = 0, put_unlocks = 0;
    for (uint32_t L = 0; L < nl; L++)
    {
        uint8_t* d = lvl + (size_t)L * LEVEL_BYTES;
        if (HF_API(mod)->read((uintptr_t)levels + (uintptr_t)L * LEVEL_BYTES, d, LEVEL_BYTES) != 0) { free(block); LOG("CE-96 Lasgun: level %u could not be read: nothing changed", L + 1); return -1; }
        uint8_t* rew = arrays + (size_t)L * (MAX_LEVEL_REWARDS * REWARD_BYTES + MAX_LEVEL_UNLOCKS * UNLOCK_BYTES);
        uint8_t* unl = rew + MAX_LEVEL_REWARDS * REWARD_BYTES;
        uint32_t nr = 0, nu = 0;
        for (size_t i = 0; i < nuse; i++)
        {
            const Rule* r = &use[i];
            if ((uint32_t)r->level != L + 1) continue;
            uint32_t child = child_of(r->card, CE96);
            if (r->free && nr < MAX_LEVEL_REWARDS)
            {
                uint32_t e[3] = {1u, child, 1u};
                memcpy(rew + nr * REWARD_BYTES, e, sizeof e);
                nr++;
            }
            else if (!r->free && nu < MAX_LEVEL_UNLOCKS)
            {
                uint8_t* e = unl + nu * UNLOCK_BYTES;
                memcpy(e, tmpl, UNLOCK_BYTES);
                memcpy(e + 0x0, &child, 4);
                memcpy(e + 0x10, &r->cost, 4);
                nu++;
            }
        }
        uint64_t rp = nr ? (uint64_t)(uintptr_t)rew : 0, up = nu ? (uint64_t)(uintptr_t)unl : 0;
        memcpy(d + 0x828, &rp, 8); memcpy(d + 0x830, &nr, 4);
        memcpy(d + 0x838, &up, 8); memcpy(d + 0x840, &nu, 4);
        put_rewards += nr; put_unlocks += nu;
    }
    uint64_t lp = (uint64_t)(uintptr_t)lvl;
    memcpy(root + 0x60, &lp, 8);
    memcpy(block, root, sizeof root);
    *out = (uintptr_t)block;
    LOG("CE-96 Lasgun: profile made from its record (package %u): %u levels, %zu free and %zu purchasable paint(s) (%zu of the weapon's entries were attachments or unlisted and are gone; %zu paint rule(s) and %zu camo(s) not on the weapon were left out)",
        *(uint32_t*)root, nl, put_rewards, put_unlocks, nheld > put_rewards + put_unlocks ? nheld - (put_rewards + put_unlocks) : (size_t)0, missing, extra_missing);
    return 1;
}

/* ---- 0.27.3 diagnostic: what the Liberator's mastery record holds once the mods' patterns are in the game --------------------------- */
/* Logs every free reward and unlock of each level of a mastery record (rewards: +4 the item; unlocks: +0 the item, +0x10 the price), so that
 * the camos other mods add (HellForge puts them at a weapon's first mastery level) can be told from the game's 12 paints. Read-only. */
static void diag_record(HfMod* mod, const char* tag, uintptr_t rec)
{
    uint8_t root[112];
    uint64_t levels = 0;
    uint32_t nl = 0;
    if (!rec || HF_API(mod)->read(rec, root, sizeof root) != 0) { LOG("paint diag %s: record not readable", tag); return; }
    memcpy(&levels, root + 0x60, 8);
    memcpy(&nl, root + 0x68, 4);
    LOG("paint diag %s: record %p package %u, %u levels", tag, (void*)rec, *(uint32_t*)root, nl);
    if (!levels || !nl || nl > 64) return;
    for (uint32_t L = 0; L < nl; L++)
    {
        uintptr_t lv = (uintptr_t)levels + (uintptr_t)L * LEVEL_BYTES;
        uint64_t rp = 0, up = 0;
        uint32_t nr = 0, nu = 0;
        if (HF_API(mod)->read(lv + 0x828, &rp, 8) != 0 || HF_API(mod)->read(lv + 0x830, &nr, 4) != 0 ||
            HF_API(mod)->read(lv + 0x838, &up, 8) != 0 || HF_API(mod)->read(lv + 0x840, &nu, 4) != 0) continue;
        char line[900];
        size_t used = (size_t)snprintf(line, sizeof line, "paint diag %s L%u rewards(%u):", tag, L + 1, nr);
        for (uint32_t i = 0; rp && i < nr && i < 40 && used < 700; i++)
        {
            uint32_t e[3] = {0, 0, 0};
            if (HF_API(mod)->read((uintptr_t)rp + (uintptr_t)i * REWARD_BYTES, e, sizeof e) != 0) break;
            used += (size_t)snprintf(line + used, sizeof line - used, " %u", e[1]);
        }
        used += (size_t)snprintf(line + used, sizeof line - used, " | unlocks(%u):", nu);
        for (uint32_t i = 0; up && i < nu && i < 24 && used < 860; i++)
        {
            uint32_t id = 0, price = 0;
            if (HF_API(mod)->read((uintptr_t)up + (uintptr_t)i * UNLOCK_BYTES, &id, 4) != 0 ||
                HF_API(mod)->read((uintptr_t)up + (uintptr_t)i * UNLOCK_BYTES + 0x10, &price, 4) != 0) break;
            used += (size_t)snprintf(line + used, sizeof line - used, " %u/%u", id, price);
        }
        LOG("%s", line);
    }
}
static void paint_diag(HfMod* mod, float dt)
{
    static float clock;
    static int stage;
    static const float kAt[] = {0.0f, 20.0f, 90.0f};
    if (!AA_DIAG || stage >= 3 || !g_next_mastery || !g_made_done) return;   /* 0.9.6: it only writes log lines */
    clock += dt;
    if (clock < kAt[stage]) return;
    LOG("paint diag: stage %d at %.0f s on the ship", stage, (double)clock);
    diag_record(mod, "Liberator", g_next_mastery(LIBERATOR));
    if (stage == 0) diag_record(mod, "Scythe", g_next_mastery(SCYTHE));
    if (stage != 1 && modded_weapon_in_game(mod, CE96))
    {
        diag_record(mod, "CE-96 (HellForge's)", g_next_mastery(CE96));
        diag_record(mod, "CE-96 (this mod's)", g_ce96_record);
    }
    if (stage == 2)
        for (size_t n = 0; n < 2 && n < sizeof kNewPackages / sizeof kNewPackages[0]; n++)
        {
            char tag[48];
            snprintf(tag, sizeof tag, "made%zu(weapon %u)", n, kNewPackages[n].weapon);
            diag_record(mod, tag, g_made_record[n]);
        }
    stage++;
}

/* ---- the CUSTOMIZE button for secondaries ------------------------------------------------------------------------- */

/* The game shows CUSTOMIZE (and CYCLE WEAPON CONFIG) on the armory's weapon panel only for primaries. A secondary that has
 * a mastery record (its package, above) can show the same button by the game's own function; this mod calls that function
 * for the secondaries in kButtonWeapons, once the panel has updated, and the game opens its own WEAPON CUSTOMIZATION menu.
 * game.dll build 25480438, every address checked against the code's bytes before it is hooked or called.
 *
 * The danger, and why the call is made as it is: with the panel's current-weapon field (+0xBE00C) set, the button also
 * hands the weapon to the customization context, and EQUIP then files a secondary under the loadout's 4th weapon place
 * (+0x9C), where the loadout expects a primary. So the field is zeroed for the one call and put back, and the
 * loadout compare clears a secondary that an earlier copy of this button left in that place. */
#define AT_CATEGORY 0x11E7B60u
#define AT_SHOW_BUTTON 0x191F4A0u
#define AT_PANEL 0x191D040u
#define AT_COMMIT 0x1455A90u
#define PANEL_ITEM 0xBE00Cu
static const uint32_t kButtonWeapons[] = {0xED550938u /* P-19 Redeemer */, 0xA7977F98u /* P-2 Peacemaker */, 0x7386969Fu /* P-113 Verdict */,
    0x51E62268u /* P-4 Senator */, 0x951D05B0u /* LAS-7 Dagger */, 0x727AE1EAu /* LAS-58 Talon */, 0x335B8A1Au /* GP-20 Ultimatum */,
    0x41B85816u /* P-35 Re-Educator */
#if WITH_BOLT
    , 0xC304AEBBu /* P/40-K Bolt Pistol */
#endif
#if WITH_MORE
    , 0x5473151Cu /* LAS-23 Falchion */
    , 0x7168A1D2u /* PLAS-15 Loyalist */
    , 0xEE48242Eu /* P-34 Breacher */
    , 0xA6C20EACu /* GP-31 Grenade Pistol */
    , 0x8B7D1CAEu /* P-72 Crisper */
    , 0x86F75F90u /* SG-22 Bushwhacker */
    , 0x40A0EC6Au /* P-11 Stim Pistol */
    , 0x1565C087u /* P-33 Missile Pistol */
    , 0x027DEC44u /* P-44 Mist */
    , 0x7854FEC9u /* M6C/SOCOM Pistol */
    , 0x4E3F5600u /* P-69 Veto */
    , 0x0C65CF53u /* P-92 Warrant */
#endif
};
static uintptr_t g_game_base;
static int g_button_ready;
typedef void (*PanelFn)(uintptr_t, uintptr_t, uintptr_t, uintptr_t);
typedef void (*CommitFn)(uintptr_t, uint32_t);
typedef void (*ShowFn)(uintptr_t, uint32_t, uint32_t);
typedef uint32_t (*CategoryFn)(uint32_t);
static PanelFn g_next_panel;
static CommitFn g_next_commit;

static int button_weapon(uint32_t weapon)
{
    for (size_t i = 0; i < sizeof kButtonWeapons / sizeof kButtonWeapons[0]; i++)
        if (kButtonWeapons[i] == weapon) return 1;
    return 0;
}

/* The pre-mission loadout screen (the mission equipment screen: presenter 14, menu top 11) lists the weapons with the same panel as the
 * Arsenal, but CUSTOMIZE does nothing there, and the game shows it for no weapon on that screen, primaries included. So the button is
 * added for secondaries on every screen except that one. loadout_screen_open (below) reads the screen when the panel updates, so it
 * is not a frame behind when the screen has only just opened. */
static int loadout_screen_open(void);

static void PanelDetour(uintptr_t panel, uintptr_t item, uintptr_t c, uintptr_t d)
{
    g_next_panel(panel, item, c, d);
    uint32_t weapon = (uint32_t)item;
    if (!weapon || !g_button_ready || !button_weapon(weapon)) return;
    if (loadout_screen_open()) return;                                            /* not on the pre-mission loadout screen */
    if (((CategoryFn)(g_game_base + AT_CATEGORY))(weapon) != 3) return;           /* a secondary */
    if (!((MasteryLookupFn)(g_game_base + AT_MASTERY_LOOKUP))(weapon)) return;    /* with a menu to open */
    uint32_t current = 0, zero = 0;
    if (HF_API(g_mod)->read(panel + PANEL_ITEM, &current, 4) != 0) return;
    if (HF_API(g_mod)->write(panel + PANEL_ITEM, &zero, 4) != 0) return;
    ((ShowFn)(g_game_base + AT_SHOW_BUTTON))(panel, 1, 0);
    HF_API(g_mod)->write(panel + PANEL_ITEM, &current, 4);
}

static uintptr_t g_loadout_seen;   /* the loadout the armory's commit last compared (a temporary: not read again later) */
static uint32_t g_drawn[32];   /* a weapon of kNewPackages the local Helldiver held in this mission (HF_ON_WEAPON, while the game is in the mission): 0 not held, else the order it was last held in */
static uint32_t g_draw_seq;    /* the last order given */
static uint32_t g_equipped_secondary;   /* the secondary that commit left in the secondary place (+0x94) */
/* Loadout events (0.8.1: these replace two polls). Each sets the flags below, and the game-thread tick does the work: the armory's lists are
 * filtered again (hide_tick: weapons left out of the armory) and the profile's loadout is checked (watch_loadout). Both are 1 at the start, for
 * the first ship tick; the armory builder's hook, the armory commit and the closing of the mission equipment screen set them again. */
static volatile LONG g_hide_pending = 1;
static volatile LONG g_profile_dirty = 1;
static int g_hide_builds;
typedef void (*ArmoryBuildFn)(void*);
static ArmoryBuildFn g_next_armory;     /* the armory builder's chain: HellForge's builder, which fills the list (hf_hook_BuildArmoryList) */
static void BuildArmoryDetour(void* list);
static void loadout_changed(void)
{
    InterlockedExchange(&g_hide_pending, 1);
    InterlockedExchange(&g_profile_dirty, 1);
}

static void log_places(const char* what, uintptr_t loadout)
{
    uint32_t w[16];
    if (HF_API(g_mod)->read(loadout + 0x80, w, sizeof w) != 0) { LOG("loadout (%s): could not be read", what); return; }
    DLOG("loadout (%s) at %p, dwords 0x80..0xBC: %08X %08X %08X %08X | %08X %08X %08X %08X | %08X %08X %08X %08X | %08X %08X %08X %08X",
        what, (void*)loadout, w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7], w[8], w[9], w[10], w[11], w[12], w[13], w[14], w[15]);
}

static void CommitDetour(uintptr_t loadout, uint32_t push)
{
    static int shown, after;
    uint32_t fourth = 0, primary = 0, empty = 0;
    int changed = 0;
    g_loadout_seen = loadout;
    {
        uint32_t sec = 0;
        if (HF_API(g_mod)->read(loadout + 0x94, &sec, 4) == 0 && sec != g_equipped_secondary)
        {
            g_equipped_secondary = sec;
            LOG("loadout: secondary place now holds %08X", sec);
        }
    }
    if (shown < 12) { shown++; log_places("before the commit", loadout); }
    /* The 4th place holds the weapon last configured. When that was a secondary, it is the bug: the armory then shows it
     * in the primary slot as well. Set it to the primary instead, the state the log shows after a primary was configured
     * last (that case never showed the bug). */
    if (g_button_ready && HF_API(g_mod)->read(loadout + 0x9C, &fourth, 4) == 0 && fourth &&
        HF_API(g_mod)->read(loadout + 0x90, &primary, 4) == 0 && primary && fourth != primary &&
        ((CategoryFn)(g_game_base + AT_CATEGORY))(fourth) == 3 && HF_API(g_mod)->write(loadout + 0x9C, &empty, 4) == 0)
    {
        LOG("loadout: secondary %08X in the 4th weapon place is emptied at the commit (primary %08X)", fourth, primary);
        changed = 1;
    }
    g_next_commit(loadout, push);
    loadout_changed();
    if (changed && after < 6) { after++; log_places("after the commit", loadout); }

}

/* The mission equipment screen (presenter 14) keeps a weapon lineup of its own: for each of up to 4 players a record of
 * 0x9F0 bytes at screen+0x10, the record in use named by screen+0x27D0, holding the primary at +0x10, the secondary at +0x70
 * and the throwable at +0xD0 (game.dll+0x1470740, its exit routine, hands them to the game's slot setter, and crashes when
 * the primary is a secondary). After a secondary was customized the primary of that record holds the secondary. The whole
 * entry (the id and its attachments: le_repair) is put back to the profile's primary, while the screen is open (when the screen is known) and when it closes. */
typedef void (*ScreenExitFn)(uintptr_t);
static ScreenExitFn g_next_exit;
static uintptr_t g_screen;
static uint32_t g_presenter;
static int fix_screen(uintptr_t screen, const char* when);
static void ScreenExitDetour(uintptr_t screen);
typedef uintptr_t (*ScreenFindFn)(uintptr_t, uintptr_t);
static ScreenFindFn g_next_find;
static uintptr_t ScreenFindDetour(uintptr_t screen, uintptr_t id);
typedef void (*ScreenTickFn)(uintptr_t);
static ScreenTickFn g_next_tick;
static void ScreenTickDetour(uintptr_t screen);

static int hook_checked(HfMod* mod, uint32_t at, const char* pin, void* detour, void** next, const char* what)
{
    if (HF_API(mod)->code_matches(g_game_base + at, pin) && HF_API(mod)->hook_ex(mod, g_game_base + at, detour, next, 0) == 0) return 1;
    LOG("%s (game.dll+0x%X) is not the reviewed code: not hooked", what, at);
    return 0;
}

/* ---- the level on the Arsenal's secondary cards (0.23.0) --------------------------------------------------------------------- */

/* A primary's card shows "LVL 24 *" from the game's own widgets: the layout code (game.dll+0x191A9A0) builds two badge slots on every card
 * (icons at card+0x3C8, level texts at card+0x938, 0x2B8 bytes each, the text being "LVL #LEVEL"), and the card fill (0x191AFC0: card, item
 * id) hides both, then shows one when the weapon's catalogue record links to a level entry. A secondary has no such link, so its card stays
 * bare. This lets the game fill the card, and when it drew no badge on a secondary that has one of this mod's mastery packages, it writes the
 * package's level (from the profile's progression.packageProgress) into the first text with the game's own calls, and shows the icon and the
 * text the way the game showed a primary's badge (alpha and colour copied from the last badge the game drew; a grey default before that). */
#define AT_CARD_FILL   0x191AFC0u
#define AT_SET_ALPHA   0x1448AD0u   /* (element, float alpha) */
#define AT_SET_COLOUR  0x1448690u   /* (element, const float rgb[3]) */
#define CARD_ICONS     0x3C8u
#define CARD_TEXTS     0x938u
#define CARD_STRIDE    0x2B8u
#define LEVEL_VAR      0xDDC8860Fu  /* the text variable #LEVEL: murmur64a("LEVEL") >> 32 */
typedef void (*FillFn)(uintptr_t card, uint32_t item);
typedef void (*AlphaFn)(uintptr_t element, float alpha);
typedef void (*ColourFn)(uintptr_t element, const float* rgb);

#define MAX_LEVELS 512
static uint32_t g_lv_id[MAX_LEVELS], g_lv_val[MAX_LEVELS], g_lv_prog[MAX_LEVELS];   /* 0.9.6: g_lv_prog, the XP into that level */
static int g_lv_n;
static int g_lv_ok;   /* 0.28.8: the profile was read at least once */
/* SHEAR_PROFILE_BEGIN */
static uint32_t g_shear_bought;   /* 0.9.4: a bit for each of kShearSinks the profile holds: bought (heldItems), or granted with its level in the launcher */
static void shear_profile(const cJSON* entry)
{
    double through = num(entry, "grantedThrough");
    const cJSON* e;
    for (size_t i = 0; i < SHEAR_SINKS; i++)
    {
        if (through >= kShearSinks[i].level) g_shear_bought |= 1u << i;
        cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(entry, "heldItems"))
            if (cJSON_IsNumber(e) && e->valuedouble == (double)child_of(kShearSinks[i].card, SHEAR)) g_shear_bought |= 1u << i;
    }
}
/* SHEAR_PROFILE_END */
static ULONGLONG g_lv_at;

/* The profile's package levels, read again at most every 5 s. */
static void refresh_levels(void)
{
    ULONGLONG now = GetTickCount64();
    if (g_lv_at && now - g_lv_at < 5000) return;
    g_lv_at = now;
    if (!g_root[0] && !find_root()) return;
    char profile[64] = "default", path[1300];
    long size = 0;
    snprintf(path, sizeof path, "%s/launcher-settings.json", g_root);
    char* text = read_file(path, &size);
    if (text)
    {
        cJSON* j = cJSON_Parse(text);
        const cJSON* n = j ? cJSON_GetObjectItemCaseSensitive(j, "selectedProfile") : NULL;
        if (cJSON_IsString(n) && n->valuestring && strlen(n->valuestring) < 60 && !strpbrk(n->valuestring, "/\\:.")) snprintf(profile, sizeof profile, "%s", n->valuestring);
        cJSON_Delete(j);
        free(text);
    }
    snprintf(path, sizeof path, "%s/profiles/%s/profile.json", g_root, profile);
    text = read_file(path, &size);
    if (!text) return;
    cJSON* root = cJSON_Parse(text);
    free(text);
    const cJSON* prog = root ? cJSON_GetObjectItemCaseSensitive(root, "progression") : NULL;
    const cJSON* list = prog ? cJSON_GetObjectItemCaseSensitive((cJSON*)prog, "packageProgress") : NULL;
    int n = 0;
    const cJSON* e;
    cJSON_ArrayForEach(e, list)
    {
        double id = num(e, "id32"), lv = num(e, "level");
        if (id < 0 || lv < 0 || n >= MAX_LEVELS) continue;
        g_lv_id[n] = (uint32_t)id; g_lv_val[n] = (uint32_t)lv; g_lv_prog[n] = num(e, "progress") > 0 ? (uint32_t)num(e, "progress") : 0u; n++;
    }
    /* 0.28.8: the levels HellForge keeps for the weapons mods add (the CE-96 Lasgun) are in modPackageProgress */
    const cJSON* modlist = prog ? cJSON_GetObjectItemCaseSensitive((cJSON*)prog, "modPackageProgress") : NULL;
    if (prog && list) g_shear_bought = 0;
    cJSON_ArrayForEach(e, modlist)
    {
        double id = num(e, "id32"), lv = num(e, "level");
        if (id == (double)SHEAR_PACKAGE) shear_profile(e);
        if (id < 0 || lv < 0 || n >= MAX_LEVELS) continue;
        g_lv_id[n] = (uint32_t)id; g_lv_val[n] = (uint32_t)lv; g_lv_prog[n] = num(e, "progress") > 0 ? (uint32_t)num(e, "progress") : 0u; n++;
    }
    if (prog && list) g_lv_ok = 1;
    cJSON_Delete(root);
    if (n != g_lv_n) LOG("card levels: %d package levels read from %s", n, path);
    g_lv_n = n;
}

static int secondary_level(uint32_t item)
{
    uint32_t pkg = 0;
    for (size_t i = 0; i < sizeof kNewPackages / sizeof kNewPackages[0]; i++) if (kNewPackages[i].weapon == item) pkg = kNewPackages[i].package;
    if (!pkg) return 0;
    refresh_levels();
    for (int i = 0; i < g_lv_n; i++) if (g_lv_id[i] == pkg) return (int)g_lv_val[i];
    return 0;
}


/* ---- 0.28.8: level 1 in the profile ---------------------------------------------------------------------------------------------- */
/* A weapon of the game is level 1 from the start (its package's level-1 rewards are its default attachments). The weapons this mod gave a
 * level track have no entry in the profile until their first mission, so the profile has them at level 0. The profile belongs to HellForge's
 * local backend, which keeps it in memory and saves over the file, so the file is never written here. The backend's own request is used:
 * POST /Progression/ProgressionPackage/AcquireLevel {id32, level 1}, which the game sends for a ship module's next level. The backend moves a
 * package to level 1 only when the profile has it at level 0 (a level the profile holds is never changed), gives the level's rewards (the
 * default attachments), and saves. This runs once a session, at the ship, for the packages the profile holds no level of, to the loopback
 * address in the session's backend\ready.json and to no other address. */
#include <winhttp.h>
#define L1_MAX 40
typedef struct L1Job { uint32_t package, weapon; int status; } L1Job;
static L1Job g_l1_jobs[L1_MAX];
static int g_l1_n;
static char g_l1_host[64];
static int g_l1_port;
static volatile LONG g_l1_state;   /* 0 not started, 1 the requests are being sent, 2 finished */

/* L1_PARSE_BEGIN: "urls":["http://127.0.0.1:40297"] -> host and port; only a loopback address is taken */
static int l1_parse_ready(const char* text, char* host, size_t host_size, int* port)
{
    cJSON* j = cJSON_Parse(text);
    const cJSON* urls = j ? cJSON_GetObjectItemCaseSensitive(j, "urls") : NULL;
    const cJSON* first = cJSON_IsArray(urls) ? cJSON_GetArrayItem(urls, 0) : NULL;
    char name[64] = "";
    int number = 0, ok = 0;
    if (cJSON_IsString(first) && first->valuestring && sscanf(first->valuestring, "http://%63[^:/]:%d", name, &number) == 2 &&
        (strcmp(name, "127.0.0.1") == 0 || strcmp(name, "localhost") == 0) && number > 0 && number < 65536 && strlen(name) < host_size)
    {
        snprintf(host, host_size, "%s", name);
        *port = number;
        ok = 1;
    }
    cJSON_Delete(j);
    return ok;
}
/* L1_PARSE_END */

/* 0.28.9: only a weapon that is in the game this session gets level 1. The session's arsenal.tsv (written by the mod loader at the start) lists
 * every armory item the game has loaded, one a line: "loadout_id<TAB>type<TAB>entity<TAB>designation<TAB>name", the id in 8 hex digits. A weapon of
 * a mod that is off is not in it (and weapon_entity() only knows the weapons mods add, so it cannot tell a game weapon from a missing one). */
/* L1_ARSENAL_BEGIN */
static int l1_parse_arsenal(const char* text, uint32_t* ids, int cap)
{
    int n = 0, header = 1;
    const char* p = text;
    while (*p && n < cap)
    {
        const char* end = p;
        while (*end && *end != '\n') end++;
        if (!header)
        {
            char* stop = NULL;
            unsigned long v = strtoul(p, &stop, 16);
            if (stop && stop != p && stop - p <= 8 && *stop == '\t') ids[n++] = (uint32_t)v;
        }
        header = 0;
        p = *end ? end + 1 : end;
    }
    return n;
}
/* L1_ARSENAL_END */
static uint32_t g_l1_arsenal[1024];
static int g_l1_arsenal_n;
static int l1_in_arsenal(uint32_t weapon)
{
    for (int i = 0; i < g_l1_arsenal_n; i++) if (g_l1_arsenal[i] == weapon) return 1;
    return 0;
}

/* the current run's backend: logs\play-session.json names the run's folder, its backend\ready.json the address */
static int l1_find_run(char* run, size_t run_size)
{
    char path[1300];
    long size = 0;
    snprintf(path, sizeof path, "%s/logs/play-session.json", g_root);
    char* text = read_file(path, &size);
    if (!text) return 0;
    cJSON* j = cJSON_Parse(text);
    free(text);
    const cJSON* value = j ? cJSON_GetObjectItemCaseSensitive(j, "run") : NULL;
    int ok = cJSON_IsString(value) && value->valuestring && strlen(value->valuestring) < run_size;
    if (ok) snprintf(run, run_size, "%s", value->valuestring);
    cJSON_Delete(j);
    return ok;
}

static int l1_load_arsenal(const char* run)
{
    char path[1400];
    long size = 0;
    snprintf(path, sizeof path, "%s/arsenal.tsv", run);
    char* text = read_file(path, &size);
    if (!text) return 0;
    g_l1_arsenal_n = l1_parse_arsenal(text, g_l1_arsenal, (int)(sizeof g_l1_arsenal / sizeof g_l1_arsenal[0]));
    free(text);
    return g_l1_arsenal_n > 0;
}

static int l1_find_backend(const char* run)
{
    char ready[1400];
    long size = 0;
    snprintf(ready, sizeof ready, "%s/backend/ready.json", run);
    char* text = read_file(ready, &size);
    if (!text) return 0;
    int ok = l1_parse_ready(text, g_l1_host, sizeof g_l1_host, &g_l1_port);
    free(text);
    return ok;
}

typedef HINTERNET (WINAPI *WhOpenFn)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD);
typedef HINTERNET (WINAPI *WhConnectFn)(HINTERNET, LPCWSTR, INTERNET_PORT, DWORD);
typedef HINTERNET (WINAPI *WhOpenRequestFn)(HINTERNET, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR*, DWORD);
typedef BOOL (WINAPI *WhSendFn)(HINTERNET, LPCWSTR, DWORD, LPVOID, DWORD, DWORD, DWORD_PTR);
typedef BOOL (WINAPI *WhReceiveFn)(HINTERNET, LPVOID);
typedef BOOL (WINAPI *WhQueryFn)(HINTERNET, DWORD, LPCWSTR, LPVOID, LPDWORD, LPDWORD);
typedef BOOL (WINAPI *WhTimeoutsFn)(HINTERNET, int, int, int, int);
typedef BOOL (WINAPI *WhCloseFn)(HINTERNET);

static DWORD WINAPI l1_worker(LPVOID unused)
{
    (void)unused;
    HMODULE lib = LoadLibraryA("winhttp.dll");
    WhOpenFn open = lib ? (WhOpenFn)GetProcAddress(lib, "WinHttpOpen") : NULL;
    WhConnectFn connect = lib ? (WhConnectFn)GetProcAddress(lib, "WinHttpConnect") : NULL;
    WhOpenRequestFn open_request = lib ? (WhOpenRequestFn)GetProcAddress(lib, "WinHttpOpenRequest") : NULL;
    WhSendFn send = lib ? (WhSendFn)GetProcAddress(lib, "WinHttpSendRequest") : NULL;
    WhReceiveFn receive = lib ? (WhReceiveFn)GetProcAddress(lib, "WinHttpReceiveResponse") : NULL;
    WhQueryFn query = lib ? (WhQueryFn)GetProcAddress(lib, "WinHttpQueryHeaders") : NULL;
    WhTimeoutsFn timeouts = lib ? (WhTimeoutsFn)GetProcAddress(lib, "WinHttpSetTimeouts") : NULL;
    WhCloseFn close = lib ? (WhCloseFn)GetProcAddress(lib, "WinHttpCloseHandle") : NULL;
    for (int i = 0; i < g_l1_n; i++) g_l1_jobs[i].status = -1;
    if (open && connect && open_request && send && receive && query && timeouts && close)
    {
        HINTERNET session = open(L"Arsenal Augmenter", WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0);
        WCHAR host[64];
        MultiByteToWideChar(CP_UTF8, 0, g_l1_host, -1, host, 64);
        HINTERNET conn = session ? connect(session, host, (INTERNET_PORT)g_l1_port, 0) : NULL;
        if (session) timeouts(session, 2000, 2000, 3000, 8000);
        for (int i = 0; conn && i < g_l1_n; i++)
        {
            char body[128];
            int len = snprintf(body, sizeof body, "{\"id32\":%u,\"level\":1,\"expectedCost\":[]}", (unsigned)g_l1_jobs[i].package);
            HINTERNET req = open_request(conn, L"POST", L"/Progression/ProgressionPackage/AcquireLevel", NULL, NULL, NULL, 0);
            if (!req) { g_l1_jobs[i].status = -2; continue; }
            DWORD code = 0, size = sizeof code;
            if (send(req, L"Content-Type: application/json\r\n", (DWORD)-1, body, (DWORD)len, (DWORD)len, 0) && receive(req, NULL) &&
                query(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &size, NULL))
                g_l1_jobs[i].status = (int)code;
            else g_l1_jobs[i].status = -3;
            close(req);
        }
        if (conn) close(conn);
        if (session) close(session);
    }
    InterlockedExchange(&g_l1_state, 2);
    return 0;
}

static int package_level(uint32_t package)   /* the profile's level of a package, -1 when it has no entry */
{
    for (int i = 0; i < g_lv_n; i++) if (g_lv_id[i] == package) return (int)g_lv_val[i];
    return -1;
}

static void level1_tick(HfMod* mod, float dt)
{
    static float waited;
    static int begun, reported, primed;
    if (!g_made_done || !g_root[0] || reported) return;
    if (begun)
    {
        if (g_l1_state != 2) return;
        reported = 1;
        int given = 0, refused = 0, silent = 0;
        for (int i = 0; i < g_l1_n; i++)
        {
            const L1Job* j = &g_l1_jobs[i];
            if (j->status == 200) { given++; LOG("level 1: weapon %u (package %u) is at level 1 in the profile", j->weapon, j->package); }
            else if (j->status == 400)
            {
                refused++;
                LOG("level 1: the backend refused package %u (weapon %u): it already has a level, the backend's catalogue does not hold it yet (restart HellForge once), "
                    "or a level-1 reward is an item the profile may not take", j->package, j->weapon);
            }
            else { silent++; LOG("level 1: no answer for package %u (weapon %u): %d", j->package, j->weapon, j->status); }
        }
        LOG("level 1: %d weapon(s) set to level 1 in the profile, %d refused, %d without an answer", given, refused, silent);
        g_lv_at = 0;   /* the card levels are read again at once */
        return;
    }
    waited += dt;
    if (waited < 12.0f) return;   /* the game's own login requests are done */
    if (!primed) { primed = 1; g_lv_at = 0; }
    refresh_levels();
    if (!g_lv_ok)
    {
        if (waited > 120.0f) { begun = reported = 1; LOG("level 1: the profile could not be read: nothing is changed"); }
        return;
    }
    char run[1000];
    if (!l1_find_run(run, sizeof run) || !l1_load_arsenal(run))
    {
        begun = reported = 1;
        LOG("level 1: this session's weapon list (arsenal.tsv) was not found: no weapon can be told to be in the game, so nothing is changed");
        return;
    }
    g_l1_n = 0;
    int fresh = 0, absent = 0;
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0] && n < 32 && g_l1_n < L1_MAX; n++)
    {
        if (!l1_in_arsenal(kNewPackages[n].weapon)) { absent++; continue; }   /* its content is not in the game this session (the mod that adds it is off) */
        if (g_pkg_fresh[n]) { fresh++; continue; }             /* this launch added the package: the backend started before that */
        if (package_level(kNewPackages[n].package) >= 1) continue;
        g_l1_jobs[g_l1_n].package = kNewPackages[n].package;
        g_l1_jobs[g_l1_n].weapon = kNewPackages[n].weapon;
        g_l1_jobs[g_l1_n++].status = 0;
    }
    if (!modded_weapon_in_game(mod, CE96) || !l1_in_arsenal(CE96)) absent++;
    else if (g_l1_n < L1_MAX && package_level(CE96_PACKAGE) < 1)
    {
        g_l1_jobs[g_l1_n].package = CE96_PACKAGE;
        g_l1_jobs[g_l1_n].weapon = CE96;
        g_l1_jobs[g_l1_n++].status = 0;
    }
    if (g_shear_on != 1 || !l1_in_arsenal(SHEAR)) absent++;   /* 0.9.4 */
    else if (g_l1_n < L1_MAX && package_level(SHEAR_PACKAGE) < 1)
    {
        g_l1_jobs[g_l1_n].package = SHEAR_PACKAGE;
        g_l1_jobs[g_l1_n].weapon = SHEAR;
        g_l1_jobs[g_l1_n++].status = 0;
    }
    begun = 1;
    if (absent) LOG("level 1: %d weapon(s) are not in the game this session (the mod that adds them is off): they are left alone", absent);
    if (fresh) LOG("level 1: %d package(s) were added to the catalogue by this launch: the backend does not have them yet, so they get level 1 from the next launch (restart HellForge once)", fresh);
    if (g_l1_n == 0) { reported = 1; if (!fresh) LOG("level 1: every weapon that is in the game already has a level in the profile"); return; }
    if (!l1_find_backend(run)) { reported = 1; LOG("level 1: this session's backend address was not found: the profile is left as it is"); return; }
    g_l1_state = 1;   /* before the thread starts: it sets 2 when it is done */
    HANDLE thread = CreateThread(NULL, 0, l1_worker, NULL, 0, NULL);
    if (!thread) { g_l1_state = 0; reported = 1; LOG("level 1: the request could not be started: the profile is left as it is"); return; }
    CloseHandle(thread);
    LOG("level 1: %d weapon(s) have no level in the profile: asking the backend at %s:%d to give them level 1", g_l1_n, g_l1_host, g_l1_port);
}



/* ---- 0.9.4: the LAS-22 Shear (the Helldrivers Warbond mod), in the game ---------------------------------------------------------------- */
/* HellForge puts the Shear's three heat sinks among its level 1 rewards (the Helldrivers Warbond mod lists them as attachments of a mod), and that
 * mod, whose record the lookup gives, adds the same three to level 1 once more: the customize screen shows each twice, all free. The lookup
 * (MasteryDetour) is made to return a copy of that record in which every item is named once and the High Capacity and the Rapid are only what
 * their level sells (kShearSinks, from the Scythe's package in the file). Every other entry is copied as it is. The record is made again when the
 * lookup gives another one (that mod's own is made some seconds after the ship is reached). When the record sells neither yet (the launch
 * that put them in the file: the backend read it before), the doubles go and nothing else is changed. */
/* SHEAR_GAME_BEGIN */
#define SHEAR_ENTRIES   64u        /* rewards, and unlocks, of one level at most */
#define SHEAR_REMAKES   8
#define SHEAR_SLOT      5u         /* the magazine's slot */
#define SHEAR_TRIES     5
static uintptr_t g_shear_donor;
static int g_shear_sells;          /* the record sells both: they are locked until they are bought */
static int g_shear_made;

static int shear_make(HfMod* mod, uintptr_t donor, uintptr_t* out, int* sells)
{
    static const uint32_t kScytheSinks[3] = {4090552121u /* Standard */, 4191776064u /* High Capacity */, 2272725875u /* High Dissipation */};
    const HfApi* api = HF_API(mod);
    uint8_t root[112];
    uint64_t levels = 0;
    uint32_t weapon = 0, nl = 0;
    if (api->read(donor, root, sizeof root) != 0) return 0;
    memcpy(&weapon, root + 0xC, 4);
    memcpy(&levels, root + 0x60, 8);
    memcpy(&nl, root + 0x68, 4);
    if (weapon != SHEAR || !levels || !nl || nl > 64) { LOG("LAS-22 Shear: its record is not the layout read (weapon %08X, %u level(s)): nothing changed", (unsigned)weapon, nl); return 0; }
    const size_t per_level = LEVEL_BYTES + SHEAR_ENTRIES * (REWARD_BYTES + UNLOCK_BYTES);
    uint8_t* block = (uint8_t*)calloc(1, sizeof root + (size_t)nl * per_level);
    if (!block) return 0;
    uint8_t* lvl = block + sizeof root;
    uint8_t* arrays = lvl + (size_t)nl * LEVEL_BYTES;
    uint32_t sink[SHEAR_SINKS], gone[3];
    for (size_t i = 0; i < SHEAR_SINKS; i++) sink[i] = child_of(kShearSinks[i].card, SHEAR);
    for (size_t i = 0; i < 3; i++) gone[i] = child_of(kScytheSinks[i], SHEAR);
    /* what it sells of the two */
    uint32_t sold = 0;
    for (uint32_t L = 0; L < nl; L++)
    {
        uint64_t up = 0;
        uint32_t nu = 0;
        uint8_t* d = lvl + (size_t)L * LEVEL_BYTES;
        if (api->read((uintptr_t)levels + (uintptr_t)L * LEVEL_BYTES, d, LEVEL_BYTES) != 0) { free(block); LOG("LAS-22 Shear: level %u could not be read: nothing changed", L + 1); return 0; }
        memcpy(&up, d + 0x838, 8);
        memcpy(&nu, d + 0x840, 4);
        for (uint32_t i = 0; up && i < nu && i < SHEAR_ENTRIES; i++)
        {
            uint32_t id = 0;
            if (api->read((uintptr_t)up + (uintptr_t)i * UNLOCK_BYTES, &id, 4) != 0) break;
            for (size_t s = 0; s < SHEAR_SINKS; s++) if (id == sink[s] && L + 1 == (uint32_t)kShearSinks[s].level) sold |= 1u << s;
        }
    }
    int all = sold == (1u << SHEAR_SINKS) - 1u;
    static uint32_t seen[2048];
    size_t nseen = 0, doubles = 0, unfree = 0, kept = 0;
    for (uint32_t L = 0; L < nl; L++)
    {
        uint8_t* d = lvl + (size_t)L * LEVEL_BYTES;
        uint8_t* to[2] = {arrays + (size_t)L * SHEAR_ENTRIES * (REWARD_BYTES + UNLOCK_BYTES), NULL};
        to[1] = to[0] + SHEAR_ENTRIES * REWARD_BYTES;
        for (int pass = 0; pass < 2; pass++)
        {
            const size_t stride = pass ? UNLOCK_BYTES : REWARD_BYTES, id_at = pass ? 0 : 4, ptr_at = pass ? 0x838 : 0x828, cnt_at = pass ? 0x840 : 0x830;
            uint64_t ptr = 0;
            uint32_t cnt = 0, n = 0;
            memcpy(&ptr, d + ptr_at, 8);
            memcpy(&cnt, d + cnt_at, 4);
            if (cnt > SHEAR_ENTRIES) { free(block); LOG("LAS-22 Shear: level %u has %u entries: nothing changed", L + 1, cnt); return 0; }
            for (uint32_t i = 0; ptr && i < cnt; i++)
            {
                uint8_t e[UNLOCK_BYTES];
                uint32_t id;
                int drop = 0;
                if (api->read((uintptr_t)ptr + (uintptr_t)i * stride, e, stride) != 0) { free(block); LOG("LAS-22 Shear: level %u's entries could not be read: nothing changed", L + 1); return 0; }
                memcpy(&id, e + id_at, 4);
                for (size_t s = 0; s < 3; s++) if (id == gone[s]) drop = 1;                                  /* the Scythe's */
                for (size_t s = 0; s < SHEAR_SINKS && !pass && all; s++) if (id == sink[s] && !drop) drop = 2;   /* free, and sold at a later level */
                for (size_t s = 0; s < nseen && !drop; s++) if (seen[s] == id) drop = 3;
                if (drop == 2) unfree++;
                if (drop == 3) doubles++;
                if (drop) continue;
                if (nseen < sizeof seen / sizeof seen[0]) seen[nseen++] = id;
                memcpy(to[pass] + (size_t)n * stride, e, stride);
                n++;
            }
            kept += n;
            ptr = n ? (uint64_t)(uintptr_t)to[pass] : 0;
            memcpy(d + ptr_at, &ptr, 8);
            memcpy(d + cnt_at, &n, 4);
        }
    }
    uint64_t lp = (uint64_t)(uintptr_t)lvl;
    memcpy(root + 0x60, &lp, 8);
    memcpy(block, root, sizeof root);
    *out = (uintptr_t)block;
    *sells = all;
    LOG("LAS-22 Shear: its record made again (package %u, %u levels): %zu entries, %zu double(s) and %zu free High Capacity or Rapid taken out; %s",
        *(uint32_t*)root, nl, kept, doubles, unfree, all ? "both are sold at their level" : "they are not in the file the game was served yet: restart HellForge once");
    return 1;
}

/* The two heat sinks the profile has not bought are taken back (HellForge holds a mod's attachments with their weapon), once a session, by
 * the call HellForge itself makes for the items of a mod that is taken out. The backend does not count them as held when it sells them, and it is not told. */
static void shear_take_back(HfMod* mod)
{
    static uint32_t done;
    static int tries;
    void* account = hf_global_ProgressionManager(mod);
    if (done == (1u << SHEAR_SINKS) - 1u || !account) return;
    item_functions(mod);
    HfFn_HasCatalogueItem has = g_has_item;
    HfFn_RemoveItemAmount take = g_remove_item;
    if (!has || !take) { done = (1u << SHEAR_SINKS) - 1u; LOG("LAS-22 Shear: its heat sinks could not be taken back (no item functions): they stay free this session"); return; }
    refresh_levels();
    if (!g_lv_ok) return;
    tries++;
    for (size_t i = 0; i < SHEAR_SINKS; i++)
    {
        uint32_t bit = 1u << i, id = child_of(kShearSinks[i].card, SHEAR);
        if (done & bit) continue;
        if (g_shear_bought & bit) { done |= bit; LOG("LAS-22 Shear: heat sink %u is the player's: kept", kShearSinks[i].card); continue; }
        if (!has(account, id))
        {
            if (tries > 1) { done |= bit; LOG("LAS-22 Shear: heat sink %u is locked until it is bought (level %d, %d requisition)", kShearSinks[i].card, (int)kShearSinks[i].level, (int)kShearSinks[i].cost); }
            continue;
        }
        if (tries > SHEAR_TRIES) { done |= bit; LOG("LAS-22 Shear: heat sink %u could not be taken back: it stays free this session", kShearSinks[i].card); continue; }
        take(account, id, 1);
    }
}

/* a heat sink the player does not hold, fitted from before: the Standard takes its place */
static void shear_fitted(HfMod* mod)
{
    static int tries;
    const HfApi* api = HF_API(mod);
    if (api->size < offsetof(HfApi, set_item_pick) + sizeof(void*) || !api->item_pick || !api->set_item_pick) return;
    HfFn_HasCatalogueItem has = g_has_item;
    void* account = hf_global_ProgressionManager(mod);
    uint32_t now = api->item_pick(mod, SHEAR, SHEAR_SLOT);
    if (!has || !account || !now) return;
    if ((now != SHEAR_HC && now != SHEAR_RAPID) || has(account, child_of(now, SHEAR))) { tries = 0; return; }
    if (tries >= SHEAR_TRIES) return;
    int rc = api->set_item_pick(mod, SHEAR, SHEAR_SLOT, SHEAR_STD);
    if (++tries == 1 || tries == SHEAR_TRIES) LOG("LAS-22 Shear: heat sink %u is fitted but not bought: the Standard asked for (%d time(s), HellForge answered %d)", now, tries, rc);
}

/* the two entries out of the record of the Scythe, or of another copy of it: they are in its package for the Shear's sake only */
static void shear_scrub(HfMod* mod, uint32_t weapon, const char* who)
{
    uintptr_t rec = g_next_mastery(weapon);
    uint8_t root[112];
    uint64_t levels = 0;
    uint32_t nl = 0, ids[SHEAR_SINKS];
    if (!rec || HF_API(mod)->read(rec, root, sizeof root) != 0) return;
    memcpy(&levels, root + 0x60, 8);
    memcpy(&nl, root + 0x68, 4);
    if (!levels || !nl || nl > 64) return;
    for (size_t i = 0; i < SHEAR_SINKS; i++) ids[i] = child_of(kShearSinks[i].card, weapon);
    for (uint32_t L = 0; L < nl; L++) sl_filter(mod, (uintptr_t)levels + (uintptr_t)L * LEVEL_BYTES, 0x838, 0x840, UNLOCK_BYTES, 0, ids, SHEAR_SINKS, L, "unlock", who);
}

static void shear_tick(HfMod* mod, float dt)
{
    static float wait;
    static int in_arsenal = -1, ran;
    if (!g_next_mastery || !g_entities_ready) return;
    wait -= dt;
    if (wait > 0) return;
    ran += 1;
    wait = ran < 120 ? 1.0f : 5.0f;
    shear_scrub(mod, SCYTHE, "Scythe");
    if (modded_weapon_in_game(mod, PARTISAN)) shear_scrub(mod, PARTISAN, "Partisan");
    if (g_shear_on != 1) return;
    if (in_arsenal != 1)
    {
        /* the lookup faults on an id the game has no weapon for: only with the Shear in the session's list of weapons */
        char run[1000];
        if (in_arsenal == 0 || !l1_find_run(run, sizeof run) || !l1_load_arsenal(run)) return;
        in_arsenal = l1_in_arsenal(SHEAR);
        if (!in_arsenal) { LOG("LAS-22 Shear: it is not in the game this session: nothing is made for it"); return; }
    }
    uintptr_t donor = g_next_mastery(SHEAR);
    if (donor && donor != g_shear_donor && g_shear_made < SHEAR_REMAKES)
    {
        uintptr_t rec = 0;
        int sells = 0;
        g_shear_donor = donor;
        g_shear_made++;
        if (shear_make(mod, donor, &rec, &sells)) { g_shear_sells = sells; g_shear_record = rec; }
        else { g_shear_sells = 0; g_shear_record = 0; }
    }
    if (!g_shear_record || !g_shear_sells) return;
    shear_take_back(mod);
    shear_fitted(mod);
}
/* SHEAR_GAME_END */

/* ---- 0.28.10: level 1 before the game reads the profile ---------------------------------------------------------------------------- */
/* The game reads the profile once a session, in a burst of requests (GET /Progression and the others) that starts about half a second after
 * the title screen comes, and never reads it again. The request at the ship (above) comes long after that, so a weapon that gets its level 1
 * only there shows level 0 until the next launch. This asks for it from the splash screen on instead, the same request to the same loopback
 * address (the backend\ready.json of the logs folder HellForge names), for the weapons whose package the profile holds no level of:
 *  - the weapons of the game this mod gave a level track (every one of kNewPackages but the P-44 Mist and the LAS-23 Falchion), once the
 *    splash screen has been up for L1E_DELAY seconds. The first moments of the splash screen are left alone: that is where the game's
 *    start has been seen to fault while the loader was still putting its hooks in.
 *  - the weapons mods add (the CE-96 Lasgun, the P-44 Mist, the LAS-23 Falchion). HellForge keeps the list of the items the mods registered,
 *    the locked ones left out, in <logs>\registered-items.json. A weapon is asked for only when that list names it, so a mod that is off, or
 *    a warbond that is not owned, gets nothing. When the list is complete it is read at once.
 * A thread of this mod's own waits for the list and sends the requests, so the game's thread is not held. Nothing is started when the
 * profile already holds a level for each of them. A package this launch added to the catalogue is left out: the backend started before that
 * and refuses it, so it is asked for from the next launch. What is not given here is asked for again by the request at the ship, as before. */
#define L1E_DELAY 1.5f      /* seconds of splash screen before the first request */
#define L1E_POLLS 800       /* polls of the list of registered items, 15 ms apart (12 s) */
typedef struct L1Early { uint32_t package, weapon; int mod_item, skip, status; char at[16]; } L1Early;
static L1Early g_e1_jobs[L1_MAX];
static int g_e1_n;
static volatile LONG g_e1_state;    /* 0 not started, 1 the thread runs, 2 it is done */
static volatile LONG g_e1_listed;   /* the list of registered items was read */
static char g_e1_host[64], g_e1_logs[1000];
static int g_e1_port;

static int l1_mod_item(uint32_t weapon)   /* a weapon a mod adds: it is asked for only when HellForge's list names it */
{
    return weapon == 0x027DEC44u /* P-44 Mist */ || weapon == 0x5473151Cu /* LAS-23 Falchion */ || weapon == CE96 || weapon == SHEAR;
}
static void l1_stamp(char* out, size_t cap)
{
    SYSTEMTIME t;
    GetSystemTime(&t);
    snprintf(out, cap, "%02u:%02u:%02u.%03u", (unsigned)t.wHour, (unsigned)t.wMinute, (unsigned)t.wSecond, (unsigned)t.wMilliseconds);
}

/* one connection, one request for each job of this kind (which: 0 the game's weapons, 1 the mods') that has not been asked yet */
static void l1_early_post(int which)
{
    int todo = 0;
    for (int i = 0; i < g_e1_n; i++)
        if (!g_e1_jobs[i].skip && g_e1_jobs[i].mod_item == which && g_e1_jobs[i].status == 0) { g_e1_jobs[i].status = -1; todo++; }
    if (!todo) return;
    HMODULE lib = LoadLibraryA("winhttp.dll");
    WhOpenFn open = lib ? (WhOpenFn)GetProcAddress(lib, "WinHttpOpen") : NULL;
    WhConnectFn connect = lib ? (WhConnectFn)GetProcAddress(lib, "WinHttpConnect") : NULL;
    WhOpenRequestFn open_request = lib ? (WhOpenRequestFn)GetProcAddress(lib, "WinHttpOpenRequest") : NULL;
    WhSendFn send = lib ? (WhSendFn)GetProcAddress(lib, "WinHttpSendRequest") : NULL;
    WhReceiveFn receive = lib ? (WhReceiveFn)GetProcAddress(lib, "WinHttpReceiveResponse") : NULL;
    WhQueryFn query = lib ? (WhQueryFn)GetProcAddress(lib, "WinHttpQueryHeaders") : NULL;
    WhTimeoutsFn timeouts = lib ? (WhTimeoutsFn)GetProcAddress(lib, "WinHttpSetTimeouts") : NULL;
    WhCloseFn close = lib ? (WhCloseFn)GetProcAddress(lib, "WinHttpCloseHandle") : NULL;
    if (!(open && connect && open_request && send && receive && query && timeouts && close)) return;
    HINTERNET session = open(L"Arsenal Augmenter", WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0);
    WCHAR host[64];
    MultiByteToWideChar(CP_UTF8, 0, g_e1_host, -1, host, 64);
    HINTERNET conn = session ? connect(session, host, (INTERNET_PORT)g_e1_port, 0) : NULL;
    if (session) timeouts(session, 2000, 2000, 3000, 8000);
    for (int i = 0; conn && i < g_e1_n; i++)
    {
        L1Early* j = &g_e1_jobs[i];
        if (j->skip || j->mod_item != which || j->status != -1) continue;
        char body[128];
        int len = snprintf(body, sizeof body, "{\"id32\":%u,\"level\":1,\"expectedCost\":[]}", (unsigned)j->package);
        for (int attempt = 0; attempt < 3; attempt++)
        {
            int code = -2;
            HINTERNET req = open_request(conn, L"POST", L"/Progression/ProgressionPackage/AcquireLevel", NULL, NULL, NULL, 0);
            if (req)
            {
                DWORD answer = 0, size = sizeof answer;
                if (send(req, L"Content-Type: application/json\r\n", (DWORD)-1, body, (DWORD)len, (DWORD)len, 0) && receive(req, NULL) &&
                    query(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &answer, &size, NULL))
                    code = (int)answer;
                else code = -3;
                close(req);
            }
            j->status = code;
            if (code > 0) break;   /* any answer of the backend is final */
            Sleep(100);
        }
        l1_stamp(j->at, sizeof j->at);
    }
    if (conn) close(conn);
    if (session) close(session);
}

/* 1 once <logs>\registered-items.json is complete (it parses), with each weapon of a mod marked as listed (skip 0) or not (skip 1) */
static int l1_registry_marks(void)
{
    char path[1400];
    long size = 0;
    snprintf(path, sizeof path, "%s/registered-items.json", g_e1_logs);
    char* text = read_file(path, &size);
    if (!text) return 0;
    cJSON* root = cJSON_Parse(text);
    free(text);
    const cJSON* items = root ? cJSON_GetObjectItemCaseSensitive(root, "items") : NULL;
    if (!cJSON_IsArray(items)) { cJSON_Delete(root); return 0; }
    for (int i = 0; i < g_e1_n; i++)
    {
        if (!g_e1_jobs[i].mod_item) continue;
        int listed = 0;
        const cJSON* e;
        cJSON_ArrayForEach(e, items)
        {
            if (num(e, "mixId") == (double)g_e1_jobs[i].weapon) { listed = 1; break; }
        }
        g_e1_jobs[i].skip = !listed;
    }
    cJSON_Delete(root);
    return 1;
}

static DWORD WINAPI l1_early_worker(LPVOID unused)
{
    (void)unused;
    l1_early_post(0);   /* the game's own weapons: nothing to wait for */
    int mods = 0;
    for (int i = 0; i < g_e1_n; i++) if (g_e1_jobs[i].mod_item) mods = 1;
    if (mods)
    {
        int listed = 0;
        for (int poll = 0; poll < L1E_POLLS && !listed; poll++)
        {
            listed = l1_registry_marks();
            if (!listed) Sleep(15);
        }
        InterlockedExchange(&g_e1_listed, listed);
        if (listed) l1_early_post(1);
        /* 0.9.4: the Helldrivers Warbond mod writes the Shear into the list itself, some time after the list is first complete */
        for (int i = 0; listed && i < g_e1_n; i++)
        {
            if (g_e1_jobs[i].weapon != SHEAR || !g_e1_jobs[i].skip) continue;
            for (int poll = 0; poll < L1E_POLLS && g_e1_jobs[i].skip; poll++) { Sleep(15); l1_registry_marks(); }
            if (!g_e1_jobs[i].skip) l1_early_post(1);
        }
    }
    InterlockedExchange(&g_e1_state, 2);
    return 0;
}

static void l1_early_report(void)
{
    int given = 0, refused = 0, silent = 0, unlisted = 0, unsent = 0;
    for (int i = 0; i < g_e1_n; i++)
    {
        const L1Early* j = &g_e1_jobs[i];
        if (j->skip) { unlisted++; continue; }
        if (j->status == 0) { unsent++; continue; }
        if (j->status == 200) { given++; LOG("level 1 (early): weapon %u (package %u) is at level 1 in the profile, set at %s UTC", j->weapon, j->package, j->at); }
        else if (j->status == 400)
        {
            refused++;
            LOG("level 1 (early): the backend refused package %u (weapon %u): it already has a level, the backend's catalogue does not hold it yet, "
                "or a level-1 reward is an item the profile may not take: the request at the ship asks again", j->package, j->weapon);
        }
        else { silent++; LOG("level 1 (early): no answer for package %u (weapon %u): %d: the request at the ship asks again", j->package, j->weapon, j->status); }
    }
    LOG("level 1 (early): %d weapon(s) set to level 1 in the profile, %d refused, %d without an answer", given, refused, silent);
    if (unlisted) LOG("level 1 (early): %d weapon(s) of mods are not in HellForge's list of registered items (the mod is off or its warbond is not owned): they are left alone", unlisted);
    if (unsent) LOG("level 1 (early): %d weapon(s) of mods were not asked for: HellForge's list of registered items did not come in time: the request at the ship asks for them", unsent);
    g_lv_at = 0;   /* the profile's levels are read again at once */
}

static void level1_early(HfMod* mod, float dt)
{
    static int stage;               /* 0 waiting for the splash screen's delay, 1 the thread runs, 2 done */
    static float on_splash, again;
    static int tries;
    if (stage == 2) return;
    const HfApi* api = HF_API(mod);
    uint32_t state = api->game_state(mod);
    if (stage == 1)
    {
        if (g_e1_state != 2) return;
        stage = 2;
        l1_early_report();
        return;
    }
    if (state == HF_STATE_NONE) return;
    if (state != HF_STATE_SPLASH)   /* past the splash screen: the game's read of the profile is too close to start */
    {
        stage = 2;
        LOG("level 1 (early): the splash screen was over before the first request could be sent: the request at the ship asks for what has no level");
        return;
    }
    on_splash += dt;
    if (on_splash < L1E_DELAY) return;
    again -= dt;
    if (again > 0.0f) return;
    again = 0.3f;
    if (++tries > 4) { stage = 2; LOG("level 1 (early): the profile or this session's backend address could not be read in time: the request at the ship asks for what has no level"); return; }
    if (api->size < offsetof(HfApi, logs_folder) + sizeof(void*) || !api->logs_folder)
    {
        stage = 2;
        LOG("level 1 (early): this HellForge names no logs folder: the request at the ship asks for what has no level");
        return;
    }
    const char* logs = api->logs_folder(mod);
    if (!logs || !logs[0] || strlen(logs) >= sizeof g_e1_logs) return;
    g_lv_at = 0;   /* read the profile now */
    refresh_levels();
    if (!g_lv_ok) return;
    char path[1400];
    long size = 0;
    snprintf(path, sizeof path, "%s/backend/ready.json", logs);
    char* text = read_file(path, &size);
    if (!text) return;   /* the session's backend is not up yet */
    int ok = l1_parse_ready(text, g_e1_host, sizeof g_e1_host, &g_e1_port);
    free(text);
    if (!ok) return;
    snprintf(g_e1_logs, sizeof g_e1_logs, "%s", logs);
    g_e1_n = 0;
    int have = 0, fresh = 0;
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0] && n < 32 && g_e1_n < L1_MAX; n++)
    {
        if (g_pkg_fresh[n]) { fresh++; continue; }                         /* this launch added the package: the backend started before that */
        if (package_level(kNewPackages[n].package) >= 1) { have++; continue; }
        L1Early* j = &g_e1_jobs[g_e1_n++];
        memset(j, 0, sizeof *j);
        j->package = kNewPackages[n].package;
        j->weapon = kNewPackages[n].weapon;
        j->mod_item = l1_mod_item(j->weapon);
    }
    if (package_level(CE96_PACKAGE) >= 1) have++;
    else if (g_e1_n < L1_MAX)
    {
        L1Early* j = &g_e1_jobs[g_e1_n++];
        memset(j, 0, sizeof *j);
        j->package = CE96_PACKAGE;
        j->weapon = CE96;
        j->mod_item = 1;
    }
    if (g_shear_on == 1 && package_level(SHEAR_PACKAGE) >= 1) have++;   /* 0.9.4 */
    else if (g_shear_on == 1 && g_e1_n < L1_MAX)
    {
        L1Early* j = &g_e1_jobs[g_e1_n++];
        memset(j, 0, sizeof *j);
        j->package = SHEAR_PACKAGE;
        j->weapon = SHEAR;
        j->mod_item = 1;
    }
    if (g_e1_n == 0)
    {
        stage = 2;
        LOG("level 1 (early): %d weapon(s) already have a level in the profile and %d package(s) are new this launch: nothing is asked for before the game reads the profile", have, fresh);
        return;
    }
    int base = 0, mods = 0;
    for (int i = 0; i < g_e1_n; i++) { if (g_e1_jobs[i].mod_item) mods++; else base++; }
    g_e1_listed = 0;
    g_e1_state = 1;   /* before the thread starts: it sets 2 when it is done */
    HANDLE thread = CreateThread(NULL, 0, l1_early_worker, NULL, 0, NULL);
    if (!thread) { g_e1_state = 0; stage = 2; LOG("level 1 (early): the request could not be started: the request at the ship asks for what has no level"); return; }
    CloseHandle(thread);
    stage = 1;
    LOG("level 1 (early): %d weapon(s) of the game and %d of mods have no level in the profile: asking the backend at %s:%d for level 1 before the game reads it "
        "(a mod's weapon once HellForge's list of registered items names it); %d package(s) are new this launch", base, mods, g_e1_host, g_e1_port, fresh);
}

/* The real card (0.23.3): game.dll+0x18CC870 (card, shown) draws a weapon card's mastery badge. It takes the weapon's mastery record
 * (MasteryPackageOf, which this mod answers for its secondaries), uses the record's id >> 32 as a row of the game's package-progress
 * table (manager+0x4D9CDE4, 24 bytes a row, the level at +8), writes "LVL n" with that level, picks gold or white by whether it is the
 * last level, and shows the star. A secondary's row is never filled, so the level was 0 and nothing drew. Here the row is filled from the
 * profile's packageProgress just before the game draws the card, and the game does the rest. */
static uintptr_t read_pointer(uintptr_t at);
#define AT_MASTERY_CARD 0x18CC870u
#define CAT_MGR_RVA     0x347CEF8u
#define PROGRESS_ROWS   0x4D9CDE4u
#define PROGRESS_ROW    24u

/* ---- 0.28.11: is the game's table where the file says it is (reads only) ------------------------------------------------------------------ */
/* The rows are found from the file the game was served (pos_resolve). Before the first level is written they are checked against what the
 * game itself put in the rows of the game's own packages: each should hold the profile's level for its package. If a row at the file's place
 * disagrees, and a place a few rows away agrees (90% or more of the rows that have a level, and 30 points better), the game's table is not in
 * the file's order: nothing is written to this mod's rows this session. If nothing agrees anywhere, or too few rows have a level to tell,
 * the file's order is used as it is, and the log says so. */
enum { FRAME_UNCHECKED = 0, FRAME_CONFIRMED, FRAME_WEAK, FRAME_ODD, FRAME_SHIFTED };
#define FRAME_SPAN     4
#define FRAME_MIN_INFO 6
typedef struct FrameVerdict { int state, offset, info0, match0, infoK, matchK; } FrameVerdict;
/* pl[p]: the profile's level of package p of the served file (0 when it has none); mine[p]: it is this mod's; gl[q]: the level in the game's row q */
static FrameVerdict frame_verdict(const uint32_t* pl, const uint8_t* mine, size_t n, const uint32_t* gl, size_t rows)
{
    FrameVerdict v = {FRAME_WEAK, 0, 0, 0, 0, 0};
    int info[2 * FRAME_SPAN + 1] = {0}, hit[2 * FRAME_SPAN + 1] = {0};
    for (int k = -FRAME_SPAN; k <= FRAME_SPAN; k++)
        for (size_t p = 0; p < n; p++)
        {
            long q = (long)p + k;
            if (mine[p] || q < 0 || (size_t)q >= rows) continue;
            if (!pl[p] && !gl[q]) continue;
            info[k + FRAME_SPAN]++;
            if (pl[p] == gl[q]) hit[k + FRAME_SPAN]++;
        }
    v.info0 = info[FRAME_SPAN];
    v.match0 = hit[FRAME_SPAN];
    if (v.info0 < FRAME_MIN_INFO) return v;
    if (v.match0 * 100 >= v.info0 * 90) { v.state = FRAME_CONFIRMED; return v; }
    int rate0 = v.match0 * 100 / v.info0, best = 0, best_rate = -1;
    for (int k = -FRAME_SPAN; k <= FRAME_SPAN; k++)
    {
        if (k == 0 || info[k + FRAME_SPAN] < FRAME_MIN_INFO) continue;
        int rate = hit[k + FRAME_SPAN] * 100 / info[k + FRAME_SPAN];
        if (rate > best_rate) { best_rate = rate; best = k; }
    }
    v.state = FRAME_ODD;
    if (best_rate >= 90 && best_rate - rate0 >= 30)
    {
        v.state = FRAME_SHIFTED;
        v.offset = best;
        v.infoK = info[best + FRAME_SPAN];
        v.matchK = hit[best + FRAME_SPAN];
    }
    return v;
}

static int g_frame, g_frame_tries;

/* 1 when this mod may write to its rows. Checks the table once (when the profile and the list of packages are ready), on the first card. */
static int frame_allows(uintptr_t mgr)
{
    if (g_frame != FRAME_UNCHECKED) return g_frame != FRAME_SHIFTED;
    if (!mgr) return 1;
    if (g_row_source == POS_UNRESOLVED || g_row_source == POS_NOSOURCE || !g_served_n || !g_lv_ok)
    {
        if (++g_frame_tries >= 8) { g_frame = FRAME_ODD; LOG("table check: the profile or the file's list of packages was not ready: not checked"); }
        return 1;
    }
    uint32_t pl[IDS_MAX], gl[IDS_MAX + FRAME_SPAN];
    uint8_t mine[IDS_MAX];
    size_t n = g_served_n, rows = n + FRAME_SPAN;
    for (size_t p = 0; p < n; p++)
    {
        int lv = package_level(g_served_ids[p]);
        mine[p] = (uint8_t)pkg_is_mine(g_served_ids[p]);
        pl[p] = lv > 0 ? (uint32_t)lv : 0u;
    }
    for (size_t q = 0; q < rows; q++)
        if (HF_API(g_mod)->read(mgr + PROGRESS_ROWS + (uintptr_t)q * PROGRESS_ROW + 8, &gl[q], 4) != 0)
        {
            g_frame = FRAME_ODD;
            LOG("table check: row %zu of the game's table could not be read: not checked", q);
            return 1;
        }
    FrameVerdict v = frame_verdict(pl, mine, n, gl, rows);
    g_frame = v.state;
    if (v.state == FRAME_CONFIRMED) LOG("table check: the game's table is in the file's order (%d of %d rows that have a level agree with the profile)", v.match0, v.info0);
    else if (v.state == FRAME_WEAK) LOG("table check: only %d of the game's own rows have a level: too few to tell, the file's order is used as it is", v.info0);
    else if (v.state == FRAME_ODD) LOG("table check: the game's rows do not agree with the profile's levels at any place (%d of %d at the file's order): the file's order is used as it is", v.match0, v.info0);
    else LOG("table check: the game's rows sit %+d places from the file's order (%d of %d rows agree there, %d of %d at the file's order): no level is written to this mod's rows this session",
             v.offset, v.matchK, v.infoK, v.match0, v.info0);
    /* what the game's rows hold, said once (reads only): a row's 24 bytes at the first rows, at this mod's first and last, and at the first rows after the file's list (the
     * rows HellForge's own mod weapons get), so that what a row holds besides its level can be read off the log */
    {
        size_t at[6], na = 0, first_mine = n, last_mine = 0;
        for (size_t p = 0; p < n; p++) if (mine[p]) { if (first_mine == n) first_mine = p; last_mine = p; }
        at[na++] = 0; at[na++] = 1;
        if (first_mine < n) { at[na++] = first_mine; at[na++] = last_mine; }
        at[na++] = n; at[na++] = n + 1;
        for (size_t k = 0; k < na; k++)
        {
            uint32_t w[6];
            if (HF_API(g_mod)->read(mgr + PROGRESS_ROWS + (uintptr_t)at[k] * PROGRESS_ROW, w, sizeof w) != 0) continue;
            DLOG("table row %zu: %08X %08X %08X %08X %08X %08X", at[k], w[0], w[1], w[2], w[3], w[4], w[5]);
        }
    }
    return g_frame != FRAME_SHIFTED;
}
/* The game calls the badge's code with "shown" 0 for two reasons: a card is given a new item that has no badge, or the page is emptied (the
 * item page's other callers, 0x18CC69C and 0x18CDC50), when the card still holds the last page's item. Only the first may be turned into
 * a badge: an emptied card is used again, and a throwable's fill (category 4) never calls this code, so a badge left on it would stay on
 * the grenade's card. The two fills are told by where they return to. */
#define CARD_FILL_RETURN_A 0x18CB0C6u
#define CARD_FILL_RETURN_B 0x18CB905u
static int card_is_filled(void* const* frames, int n, uintptr_t game)
{
    for (int i = 0; i < n; i++)
        if ((uintptr_t)frames[i] == game + CARD_FILL_RETURN_A || (uintptr_t)frames[i] == game + CARD_FILL_RETURN_B) return 1;
    return 0;
}
typedef void (*CardFn)(uintptr_t card, uint8_t shown);
static CardFn g_next_card;
static void CardDetour(uintptr_t card, uint8_t shown)
{
    uint32_t item = 0;
    if (card && g_game_base && HF_API(g_mod)->read(card + 0x2B5C, &item, 4) == 0 && item)
    {
        TRACE("CARD %p item %u shown %u (before the game draws it)", (void*)card, item, (unsigned)shown);
        static volatile LONG seen;
        LONG n = InterlockedIncrement(&seen);
        if (n <= 80)
        {
            int mine = 0;
            for (size_t k = 0; k < sizeof kNewPackages / sizeof kNewPackages[0] && k < 32; k++) mine |= kNewPackages[k].weapon == item;
            DLOG("card call #%ld: item %u (%08X) shown %u, this mod's secondary: %s%s", (long)n, item, item, (unsigned)shown, mine ? "yes" : "no",
                mine ? (secondary_level(item) ? ", level known" : ", level 0 / not in profile") : "");
        }
        for (size_t i = 0; i < sizeof kNewPackages / sizeof kNewPackages[0] && i < 32; i++)
        {
            if (kNewPackages[i].weapon != item) continue;
            int level = secondary_level(item);
            uintptr_t mgr = read_pointer(g_game_base + CAT_MGR_RVA);
            uint32_t row = 0;
            int usable = pkg_row_known(i, &row);   /* 0.28.11: the row is the package's place in the file the game was served, not a typed number */
            if (!usable && level > 0)
            {
                static volatile LONG skipped;
                if (skipped < 12 && InterlockedIncrement(&skipped) <= 12) LOG("card level: weapon %u has no row in the table the game was served: no level is written for it", item);
            }
            if (usable && level > 0 && mgr) usable = frame_allows(mgr);
            if (usable && level > 0 && mgr)
            {
                uint32_t value = (uint32_t)level;
                uintptr_t at = mgr + PROGRESS_ROWS + (uintptr_t)row * PROGRESS_ROW + 8;
                uint32_t have = 0;
                if (HF_API(g_mod)->read(at, &have, 4) == 0 && have != value && HF_API(g_mod)->write(at, &value, 4) == 0)
                {
                    static volatile LONG logged;
                    if (logged < 12 && InterlockedIncrement(&logged) <= 12) LOG("card level: weapon %u (package row %u) set to LVL %u (was %u)", item, row, value, have);
                }
            }
            /* the game calls the card with "shown" 0 for every one of these (it hides the badge); 1 is what a primary gets */
            if (usable && !shown && level > 0)
            {
                void* frames[8];
                int count = (int)RtlCaptureStackBackTrace(0, 8, frames, NULL);
                if (!card_is_filled(frames, count, g_game_base))
                {
                    static volatile LONG emptied;
                    if (emptied < 12 && InterlockedIncrement(&emptied) <= 12) DLOG("card level: weapon %u's card is being emptied: its level is hidden", item);
                    break;
                }
                shown = 1;
                static volatile LONG forced;
                if (forced < 12 && InterlockedIncrement(&forced) <= 12) DLOG("card level: weapon %u shown (LVL %d)", item, level);
            }
            break;
        }
    }
    g_next_card(card, shown);
    if (tracing())
    {
        float ta = -1, ia = -1; uint32_t row = 0xFFFFFFFFu;
        HF_API(g_mod)->read(card + 0x268 + 0x44, &ta, 4);
        HF_API(g_mod)->read(card + 0x520 + 0x44, &ia, 4);
        uintptr_t mgr = read_pointer(g_game_base + CAT_MGR_RVA);
        TRACE("CARD %p after: text alpha %.2f, star alpha %.2f, manager %p", (void*)card, ta, ia, (void*)mgr); (void)row;
    }
}


/* 0.24.3 diagnostic: every distinct unit the game spawns while the F4 trace window is open (the attachments are spawned from their own units) */
/* 0.25.7 diagnostic: the caller chain of a call, as offsets into game.dll, to find the code that spawns and paints the Arsenal's preview. */
static int g_stack_logged;
static void log_stack(const char* tag, unsigned long long what)
{
    if (g_stack_logged >= 160) return;
    g_stack_logged++;
    void* fr[10]; USHORT n = RtlCaptureStackBackTrace(1, 10, fr, NULL);
    char b[10 * 12 + 4]; size_t k = 0; b[0] = 0;
    for (USHORT i = 0; i < n; i++) k += (size_t)snprintf(b + k, sizeof b - k, "%llX ", (unsigned long long)((uintptr_t)fr[i] - g_game_base));
    LOG("STACK %s %016llX: %s", tag, what, b);
}
static HfFn_WorldSpawnUnit g_next_spawn;
static uint64_t g_spawn_seen[8192];
static int g_spawn_n;
static ULONGLONG g_spawn_epoch;
static volatile int g_sen_build; static int g_sen_pendN;
/* 0.26.4: the weapons whose attachment meshes carry the BODY's camo classes (the Senator's barrel, and the parts of the others listed): Senator,
 * Ultimatum, Re-Educator, Breacher, Missile Pistol, SOCOM. Add a unit id here to give another weapon the same treatment.
 * 0.28.10: the P-19 Redeemer (3575AABC5F1F9326), P-113 Verdict (1A437158E1B8D2A1) and P-2 Peacemaker (05E4E5C2DB6E44A2) are added, here and in kMagFixWeapons:
 * their magazines took none of the camo. The log lists what their attachment entities carry (see cf_report_weapon). */
static const uint64_t kCamoFixWeapons[] = {0x8D3D52A3B2F19402ull, 0x9EB160830321BFD6ull, 0x0B882808C6F498E8ull, 0xE91F569C2AD8AF01ull, 0x14D5D4506056C7A4ull, 0x4D58C77087B774C5ull,
                                          0x3575AABC5F1F9326ull, 0x1A437158E1B8D2A1ull, 0x05E4E5C2DB6E44A2ull};
static int camo_fix_weapon(uint64_t u)
{
    for (size_t i = 0; i < sizeof kCamoFixWeapons / sizeof kCamoFixWeapons[0]; i++) if (kCamoFixWeapons[i] == u) return 1;
    return 0;
}
/* 0.26.5: on these four the part that needs the camo is the MAGAZINE, and its mesh does not use the three camo classes the other parts do: it gets every
 * body entry (the 0.25.11 log shows the body's other classes carry the same camo resources). The magazine is told apart by its spawn call coming from
 * the magazine builder (game.dll+0x748C60..0x7497C0; 0.26.5 had the underbarrel builder after it by mistake). */
static const uint64_t kMagFixWeapons[] = {0x9EB160830321BFD6ull, 0xE91F569C2AD8AF01ull, 0x14D5D4506056C7A4ull, 0x4D58C77087B774C5ull,
                                          0x3575AABC5F1F9326ull, 0x1A437158E1B8D2A1ull, 0x05E4E5C2DB6E44A2ull};
static int mag_fix_weapon(uint64_t u)
{
    for (size_t i = 0; i < sizeof kMagFixWeapons / sizeof kMagFixWeapons[0]; i++) if (kMagFixWeapons[i] == u) return 1;
    return 0;
}
static volatile int g_cf_magfix, g_cf_lastmag, g_cf_lastspk;
/* 0.28.10: set while the paint of the Redeemer, Verdict or Peacemaker is applied: those three log what their entities carry (cf_report_pistol) */
static volatile int g_cf_report, g_cf_pistol;
/* 0.28.10: 1 = Redeemer, 2 = Verdict, 3 = Peacemaker, 0 = any other weapon. The magazines of these three are found by material (cf_mat_classes, hex ids
 * from Blender) and painted with table 6 of the weapon's own camo: the entry of class 32090DD1 in that weapon's paint list. The camo's seven colour tables
 * are numbered in the order their resources first appear in the paint list: 1 7C4A4A11, 2 2B80449A, 3 1DB4E620, 4 FD44DA28, 5 B8B409A0, 6 32090DD1,
 * 7 161021F9 and 93A3E21A. */
static int cf_report_weapon(uint64_t u) { return u == 0x3575AABC5F1F9326ull ? 1 : (u == 0x1A437158E1B8D2A1ull ? 2 : (u == 0x05E4E5C2DB6E44A2ull ? 3 : 0)); }
static void* SpawnDetour(void* world, const uint64_t* resource, const uint64_t* name, const float* pose, uint32_t s5, uint64_t s6, uint8_t s7, uint64_t s8)
{
    if (resource && camo_fix_weapon(*resource)) { g_sen_build = 1; g_sen_pendN = 0; g_cf_pistol = cf_report_weapon(*resource); g_cf_magfix = mag_fix_weapon(*resource); g_cf_lastmag = 0; g_cf_lastspk = 0; }
    else if (g_sen_build)
    {
        void* fr[12]; USHORT nf = RtlCaptureStackBackTrace(0, 12, fr, NULL);
        g_cf_lastmag = 0;
        /* 0.26.26: the P-4 Senator's speedloader is unit B96CC3B704A76464 (material db06a03f173fd2fc, shared with the body and the barrel, so it is told apart by unit) */
        g_cf_lastspk = (resource && *resource == 0xB96CC3B704A76464ull) ? 1 : 0;
        for (USHORT f = 0; f < nf; f++)
        {
            uintptr_t o = (uintptr_t)fr[f] - g_game_base;
            if ((uintptr_t)fr[f] >= g_game_base && o >= 0x748C60u && o < 0x7497C0u) g_cf_lastmag = 1;
        }
    }
    if (tracing() && resource)
    {
        if (g_spawn_epoch != g_trace_until) { g_spawn_epoch = g_trace_until; g_spawn_n = 0; }
        uint64_t id = *resource;
        int seen = 0;
        for (int i = 0; i < g_spawn_n; i++) if (g_spawn_seen[i] == id) { seen = 1; break; }
        for (int i = 0; i < g_mag_n; i++) if (g_mag_unit[i] == id && g_mag_logged < 400)
        {
            InterlockedIncrement(&g_mag_logged);
            LOG("MAGAZINE spawn: unit %016llX (item %u) name %016llX", (unsigned long long)id, g_mag_item[i], name ? (unsigned long long)*name : 0ull);
            void* fr[14]; USHORT nf = RtlCaptureStackBackTrace(0, 14, fr, NULL);
            char sb[14 * 20 + 8]; size_t sn = 0;
            for (USHORT f = 0; f < nf; f++) sn += (size_t)snprintf(sb + sn, sizeof sb - sn, "%llX ", (unsigned long long)((uintptr_t)fr[f] >= g_game_base && (uintptr_t)fr[f] < g_game_base + 0x6000000u ? (uintptr_t)fr[f] - g_game_base : 0));
            LOG("   MAGAZINE stack (game.dll offsets, 0 = elsewhere): %s", sb);
        }
        if (!seen && g_spawn_n < 8192) { g_spawn_seen[g_spawn_n++] = id; LOG("SPAWN unit %016llX (new in this trace window, #%d)", (unsigned long long)id, g_spawn_n); log_stack("spawn", (unsigned long long)id); }
    }
    void* sret = g_next_spawn(world, resource, name, pose, s5, s6, s7, s8);
    { static int sr; if (tracing() && resource && sr < 400) { sr++; LOG("SPAWNRET unit %016llX -> handle %X", (unsigned long long)*resource, (unsigned)(uintptr_t)sret); } }
    return sret;
}


/* 0.24.11 diagnostic: the game's "weapon data for these equipped attachments" function (game.dll+0x50EEE0) */
typedef uint8_t (*WeaponDataFn)(const uint32_t* list, void* weapon, void* out);
typedef void* (*AttRecFn)(uint64_t id);
static WeaponDataFn g_next_wdata;
static volatile LONG g_wdata_logged, g_wdata_patch_logged;
static int g_sf_fixed;
static uint64_t g_patch_seen[64];
static int patch_seen(uint64_t id)
{
    for (int i = 0; i < 64 && g_patch_seen[i]; i++) if (g_patch_seen[i] == id) return 1;
    for (int i = 0; i < 64; i++) if (!g_patch_seen[i]) { g_patch_seen[i] = id; break; }
    return 0;
}
/* 0.25.4 diagnostic: the paint apply (game.dll+0x749DD0). The weapon's paint array (record +0xC8) holds up to 10 per-attachment blocks of 0x198
 * bytes whose type word (+0x190: 1 underbarrel, 2 optic, 4 muzzle, 5 magazine) says which part the block paints; this logs those words and the
 * live attachment fields the call reads, per weapon, so the parts that never get paint show up. */
typedef void (*PaintApplyFn)(void* mgr, uint32_t idx, void* paint);
static PaintApplyFn g_next_paint;
static int g_paint_logged;
/* 0.26.2: the live-model path of the Senator barrel. Layout of the paint array (read from the game's own code at 0x749DD0): the first 10 entries
 * (0x28 bytes each: class u32 at +0, resource u64 at +8) are the BODY's and go to the entity named by the weapon's descriptor; then up to 10 typed
 * structs {type word, pad, 10 entries} of 0x198 bytes follow, each painting the live entity of its kind (type 2: live +08, type 4: live +60, type 5:
 * live +0C/+28/+44, type 1: live +64 through a lookup). The Senator's barrel never got the body's camo entries on this path (its struct only holds
 * class 32090DD1). So after the game's own apply, the body's three camo entries are applied to every live attachment entity of the weapon: an entry only
 * touches meshes whose paint class matches, so parts that do not use the body classes are unaffected. */
typedef void (*PaintEntryFn)(void* entry, uint32_t ent);
static PaintEntryFn g_next_pentry;
/* 0.26.7: the ammunition-like models of the Missile Pistol, Breacher and Ultimatum (a missile, a tube, a rocket) are separate entities the game never
 * paints (their ids follow the weapon body's), and the SOCOM's magazine mesh carries only some of the body classes. The paint array (base = the
 * address of the body's first entry) holds the body entries and the typed structs' entries; the engine can say which paint classes a mesh carries
 * (the same calls game.dll+0x6EB330 makes: a function table at [[G]+0x18] with the mesh count at +0x1A8 and the mesh getter at +0x1B8, and one at
 * [[G]+0xE8] with the class lookup at +0x10 and the release at +0x20, G = game.dll+0x3326308). So: probe the entities after the body, and paint every
 * entity with exactly the entries whose class one of its meshes carries. */
typedef int (*EngCountFn)(uint32_t ent);
typedef void* (*EngMeshFn)(uint32_t ent, uint32_t idx);
typedef int (*EngSlotFn)(void* mesh, uint32_t cls);
typedef void (*EngRelFn)(void* mesh);
typedef void* (*EngSlotGetFn)(void* mesh, uint32_t idx);
static EngSlotGetFn g_eng_slotget;
static EngCountFn g_eng_count; static EngMeshFn g_eng_mesh; static EngSlotFn g_eng_slot; static EngRelFn g_eng_rel; static int g_eng_state;
static int cf_engine(void)
{
    if (g_eng_state) return g_eng_state > 0;
    const HfApi* api = HF_API(g_mod);
    uint64_t S = 0, t1 = 0, t2 = 0, f[4] = {0, 0, 0, 0}, sg = 0;
    g_eng_state = -1;
    if (api->read(g_game_base + 0x3326308u, &S, 8) != 0 || !S) return 0;
    if (api->read((uintptr_t)S + 0x18, &t1, 8) != 0 || !t1) return 0;
    if (api->read((uintptr_t)S + 0xE8, &t2, 8) != 0 || !t2) return 0;
    if (api->read((uintptr_t)t1 + 0x1A8, &f[0], 8) != 0 || api->read((uintptr_t)t1 + 0x1B8, &f[1], 8) != 0) return 0;
    if (api->read((uintptr_t)t2 + 0x10, &f[2], 8) != 0 || api->read((uintptr_t)t2 + 0x20, &f[3], 8) != 0) return 0;
    if (!f[0] || !f[1] || !f[2] || !f[3]) return 0;
    if (api->read((uintptr_t)t2 + 0x18, &sg, 8) != 0 || !sg) return 0;
    g_eng_slotget = (EngSlotGetFn)(uintptr_t)sg;
    g_eng_count = (EngCountFn)(uintptr_t)f[0]; g_eng_mesh = (EngMeshFn)(uintptr_t)f[1]; g_eng_slot = (EngSlotFn)(uintptr_t)f[2]; g_eng_rel = (EngRelFn)(uintptr_t)f[3];
    g_eng_state = 1;
    return 1;
}
typedef struct { uint32_t cls; uintptr_t addr; } CfCand;
#define CF_MAXCAND 48
static int cf_gather(uintptr_t base, CfCand* out)
{
    static uint8_t buf[0x198 * 11];
    int n = 0;
    if (HF_API(g_mod)->read(base, buf, sizeof buf) != 0) return 0;
    for (int k = 0; k <= 10; k++)
        for (int e = 0; e < 10; e++)
        {
            uint32_t c; uint64_t r;
            memcpy(&c, buf + 0x198 * k + 0x28 * e, 4); memcpy(&r, buf + 0x198 * k + 0x28 * e + 8, 8);
            if (!c || !r) continue;
            int dup = 0;
            for (int i = 0; i < n; i++) if (out[i].cls == c) dup = 1;
            if (dup || n >= CF_MAXCAND) continue;
            out[n].cls = c; out[n].addr = base + 0x198u * (uintptr_t)k + 0x28u * (uintptr_t)e; n++;
        }
    return n;
}
/* 0.26.8: the engine's mesh calls fault (null read) on an entity id that does not exist (0.26.7 crashed on exactly that while scanning the ids after the
 * Ultimatum's body). The scan is wrapped: a vectored handler, active only on this thread while a probe call runs, restores a context captured just
 * before the calls and the probe reports "nothing" for that entity. */
static CONTEXT g_probe_ctx;
static volatile LONG g_probe_on, g_probe_fault;
static volatile DWORD g_probe_tid;
static void* g_probe_veh;
static LONG CALLBACK cf_veh(PEXCEPTION_POINTERS ep)
{
    if (g_probe_on && g_probe_tid == GetCurrentThreadId() && ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION)
    {
        g_probe_fault = 1; g_probe_on = 0;
        *ep->ContextRecord = g_probe_ctx;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static void cf_forget(uint32_t ent);
/* 0.26.29: the paint of an entity the camo records remember (the attachments and "kids" of a weapon's body) goes through here. An optic changed on a
 * weapon whose body stays leaves the old optic's entity in the record, and the game's paint call reads a null pointer for an entity that is gone
 * (the 15:21 crash of 2026-12-16: the SOCOM's optic, entity 1000F97, a record entry painted again after the swap). The call is guarded like the engine
 * calls above (the vectored handler restores a context captured just before it); an entity whose paint faulted is dropped from every record. */
static void cf_paint_safe(void* entry, uint32_t ent)
{
    if (!g_next_pentry || !entry || !ent) return;
    if (!g_probe_veh) g_probe_veh = AddVectoredExceptionHandler(1, cf_veh);
    if (!g_probe_veh) { g_next_pentry(entry, ent); return; }
    g_probe_fault = 0;
    RtlCaptureContext(&g_probe_ctx);
    if (g_probe_fault)
    {
        static int dropped;
        g_probe_fault = 0;
        cf_forget(ent);
        if (dropped++ < 8) LOG("Camo fix: entity %X is gone (its paint call faulted): it is dropped from the camo records", (unsigned)ent);
        return;
    }
    g_probe_tid = GetCurrentThreadId();
    g_probe_on = 1;
    g_next_pentry(entry, ent);
    g_probe_on = 0;
}
/* bit i set: a mesh of `ent` carries candidate i's class */
static uint64_t cf_ent_mask(uint32_t ent, const CfCand* c, int nc)
{
    volatile uint64_t mask = 0;
    if (!cf_engine() || !ent) return 0;
    if (!g_probe_veh) g_probe_veh = AddVectoredExceptionHandler(1, cf_veh);
    if (!g_probe_veh) return 0;
    g_probe_fault = 0;
    RtlCaptureContext(&g_probe_ctx);
    if (g_probe_fault) { g_probe_fault = 0; return 0; }
    g_probe_tid = GetCurrentThreadId();
    g_probe_on = 1;
    int nm = g_eng_count(ent);
    if (nm > 0 && nm <= 64)
        for (int m = 0; m < nm; m++)
        {
            void* h = g_eng_mesh(ent, (uint32_t)m);
            if (!h) continue;
            for (int i = 0; i < nc; i++)
                if (g_eng_slot(h, c[i].cls) != -1) { mask |= 1ull << i; g_eng_rel(h); }
        }
    g_probe_on = 0;
    return mask;
}
static void cf_mask_str(uint64_t mask, const CfCand* c, int nc, char* out, size_t cap)
{
    size_t n = 0; out[0] = 0;
    for (int i = 0; i < nc; i++) if ((mask >> i) & 1) n += (size_t)snprintf(out + n, cap - n, "%08X ", (unsigned)c[i].cls);
}
static int g_dump_lines;
/* 0.26.11: every paint class the game has applied to any entity so far; each mesh is tested against the whole pool, not only the classes of its own weapon */
#define CF_POOL 600
static uint32_t g_pool[CF_POOL]; static int g_poolN;
static void cf_pool_add(uint32_t c)
{
    for (int i = 0; i < g_poolN; i++) if (g_pool[i] == c) return;
    if (g_poolN < CF_POOL) g_pool[g_poolN++] = c;
}
__attribute__((unused)) static void cf_hex(const char* tag, const void* addr, size_t n)
{
    uint8_t b[0x200]; char hx[0x200 * 2 + 4]; size_t q = 0;
    if (n > sizeof b) n = sizeof b;
    if (HF_API(g_mod)->read((uintptr_t)addr, b, n) != 0) { LOG("%s @%p: unreadable", tag, addr); return; }
    for (size_t z = 0; z < n; z++) q += (size_t)snprintf(hx + q, sizeof hx - q, "%02X", b[z]);
    LOG("%s @%p: %s", tag, addr, hx);
}
/* 0.26.10 diagnostic: each mesh is probed in its own guarded call (0.26.9 stopped at the first fault, so most meshes of most bodies were missing).
 * Logs the mesh object itself and its first slots with more bytes, so the place where a mesh keeps its paint class can be found by comparing a mesh
 * that carries a known class with one that carries none. */
static void cf_dump_mesh(uint32_t ent, int m, const CfCand* c, int nc)
{
    (void)c; (void)nc;
    void* volatile h = 0;
    g_probe_fault = 0;
    RtlCaptureContext(&g_probe_ctx);
    if (g_probe_fault) { g_probe_fault = 0; LOG("   mesh %d: fault", m); return; }
    g_probe_tid = GetCurrentThreadId();
    g_probe_on = 1;
    h = g_eng_mesh(ent, (uint32_t)m);
    g_probe_on = 0;
    if (!h) { LOG("   mesh %d: null handle", m); return; }
    /* the engine's class lookup (read from game memory in 0.26.11) is: count = [mesh+0x58], u32 class array at [mesh+0x60] */
    uint32_t n = 0; uint64_t ap = 0; uint32_t cl[16]; char cs[16 * 9 + 8]; size_t k = 0; cs[0] = 0;
    const HfApi* api = HF_API(g_mod);
    if (api->read((uintptr_t)h + 0x58, &n, 4) != 0 || api->read((uintptr_t)h + 0x60, &ap, 8) != 0 || !ap) { LOG("   mesh %d: class table unreadable", m); return; }
    uint32_t rn = n > 16 ? 16 : n;
    if (rn && api->read((uintptr_t)ap, cl, rn * 4u) == 0)
        for (uint32_t i = 0; i < rn; i++) k += (size_t)snprintf(cs + k, sizeof cs - k, "%08X ", (unsigned)cl[i]);
    LOG("   mesh %d classes (%u): %s", m, (unsigned)n, cs);
}
static void cf_dump_ent(uint32_t ent, const char* label, const CfCand* c, int nc)
{
    if (!AA_DIAG || !cf_engine() || !ent || g_dump_lines > 120) return;
    if (!g_probe_veh) g_probe_veh = AddVectoredExceptionHandler(1, cf_veh);
    if (!g_probe_veh) return;
    static int once;
    if (!once)
    {
        once = 1;
        const HfApi* api = HF_API(g_mod);
        uint64_t S = 0, t1 = 0, t2 = 0, f[5] = {0, 0, 0, 0, 0};
        api->read(g_game_base + 0x3326308u, &S, 8); api->read((uintptr_t)S + 0x18, &t1, 8); api->read((uintptr_t)S + 0xE8, &t2, 8);
        api->read((uintptr_t)t1 + 0x1A8, &f[0], 8); api->read((uintptr_t)t1 + 0x1B8, &f[1], 8);
        api->read((uintptr_t)t2 + 0x10, &f[2], 8); api->read((uintptr_t)t2 + 0x18, &f[3], 8); api->read((uintptr_t)t2 + 0x20, &f[4], 8);
        LOG("ENGINE game base %llX; rva: count %llX mesh %llX lookup %llX slotget %llX release %llX", (unsigned long long)g_game_base,
            (unsigned long long)(f[0] - g_game_base), (unsigned long long)(f[1] - g_game_base), (unsigned long long)(f[2] - g_game_base),
            (unsigned long long)(f[3] - g_game_base), (unsigned long long)(f[4] - g_game_base));
    }
    g_probe_fault = 0;
    RtlCaptureContext(&g_probe_ctx);
    if (g_probe_fault) { g_probe_fault = 0; return; }
    g_probe_tid = GetCurrentThreadId();
    g_probe_on = 1;
    int nm = g_eng_count(ent);
    g_probe_on = 0;
    if (nm > 0 && nm <= 64)
    {
        g_dump_lines++;
        LOG("MESHES %s ent %X: %d mesh(es)", label, (unsigned)ent, nm);
        for (int m = 0; m < nm && m < 14; m++) cf_dump_mesh(ent, m, c, nc);
    }
}
static int g_probe_logged;
/* paints every entity after `body` (up to +16) that is not in skip[] with the entries whose class its meshes carry; returns how many were painted */
static int cf_scan_kids(uintptr_t base, uint32_t body, const uint32_t* skip, int nskip, uint32_t* kids, int kidmax)
{
    CfCand c[CF_MAXCAND];
    int nc = cf_gather(base, c), nk = 0;
    if (nc <= 0) return 0;
    for (uint32_t e = body + 1; e <= body + 16; e++)
    {
        int sk = 0;
        for (int i = 0; i < nskip; i++) if (skip[i] == e) sk = 1;
        if (sk) continue;
        uint64_t mask = cf_ent_mask(e, c, nc);
        if (!mask) continue;
        char cs[CF_MAXCAND * 9 + 4];
        cf_mask_str(mask, c, nc, cs, sizeof cs);
        if (AA_DIAG && g_probe_logged++ < 40) LOG("Camo probe: body %X, entity %X carries classes: %s", (unsigned)body, (unsigned)e, cs);
        for (int i = 0; i < nc; i++) if ((mask >> i) & 1) cf_paint_safe((void*)c[i].addr, e);
        if (kids && nk < kidmax) kids[nk++] = e;
    }
    return nk;
}
typedef void* (*LookupFn)(uint32_t id);
static int g_senlive_logged;
/* 0.26.13: paint classes the 0.26.12 log showed on meshes the game never paints for these weapons (a mesh holds a list of classes; these are on the
 * missile/tube/rocket meshes and on the SOCOM / Ultimatum magazine's round). They are painted with a copy of the camo entry (same resource) under the
 * extra class. Painting a class a mesh does not hold does nothing, so every entity of the weapon gets all of them. */
/* 0.26.14: E9871763 and D687F4C7 are left out: painting E9871763 crashed the game inside its own paint code (those meshes have no paint slot) */
static const uint32_t kCfBodyX[2] = {0x694077A1u, 0x02A53563u};
static volatile int g_extras_off, g_x63_off;
/* 0.26.16: does a mesh of this entity hold this class (class table: count at [mesh+0x58], u32 list at [mesh+0x60]); guarded like the other engine calls */
static int cf_ent_has_material(uint32_t ent, uint64_t hash)
{
    volatile int found = 0;
    if (!cf_engine() || !ent) return 0;
    if (!g_probe_veh) g_probe_veh = AddVectoredExceptionHandler(1, cf_veh);
    if (!g_probe_veh) return 0;
    g_probe_fault = 0;
    RtlCaptureContext(&g_probe_ctx);
    if (g_probe_fault) { g_probe_fault = 0; return 0; }
    g_probe_tid = GetCurrentThreadId();
    g_probe_on = 1;
    int nm = g_eng_count(ent);
    g_probe_on = 0;
    if (nm <= 0 || nm > 64) return 0;
    for (int m = 0; m < nm && !found; m++)
    {
        void* volatile h = 0; void* volatile sp = 0;
        g_probe_fault = 0;
        RtlCaptureContext(&g_probe_ctx);
        if (g_probe_fault) { g_probe_fault = 0; continue; }
        g_probe_on = 1;
        h = g_eng_mesh(ent, (uint32_t)m);
        if (h) sp = g_eng_slotget(h, 0);
        g_probe_on = 0;
        if (!sp) continue;
        uint64_t v = 0;
        if (HF_API(g_mod)->read((uintptr_t)sp + 0x38, &v, 8) == 0 && v == hash) found = 1;
    }
    return found;
}
static void cf_clone_paint(const void* entry, uint32_t cls, uint32_t ent)
{
    uint8_t b[0x28];
    if (!g_next_pentry || !entry || !ent || g_extras_off || (cls == 0x63F5AACDu && g_x63_off)) return;
    if (HF_API(g_mod)->read((uintptr_t)entry, b, sizeof b) != 0) return;
    memcpy(b, &cls, 4);
    if (!g_probe_veh) g_probe_veh = AddVectoredExceptionHandler(1, cf_veh);
    if (!g_probe_veh) return;
    g_probe_fault = 0;
    RtlCaptureContext(&g_probe_ctx);
    if (g_probe_fault) { g_probe_fault = 0; if (cls == 0x63F5AACDu) g_x63_off = 1; else g_extras_off = 1; LOG("Camo extras: class %08X on entity %X faulted inside the game's paint call; the extra painting is switched off for this session", (unsigned)cls, (unsigned)ent); return; }
    g_probe_tid = GetCurrentThreadId();
    g_probe_on = 1;
    g_next_pentry(b, ent);
    g_probe_on = 0;
}
static void cf_paint_extras(const void* entry, uint32_t ent)
{
    for (int i = 0; i < 2; i++) cf_clone_paint(entry, kCfBodyX[i], ent);
    /* 0.26.18: the SOCOM's bronze part is the attachment whose meshes use material 765C598AF07AEE96 (the id found in Blender); the game paints it under the
     * optic class 161021F9 with the optic's resource, so it is painted again with the camo under that class. Matched by material so optics keep their paint. */
    if (cf_ent_has_material(ent, 0x765C598AF07AEE96ull))
    {
        cf_clone_paint(entry, 0x161021F9u, ent);
        static int xm; if (xm++ < 6) LOG("Camo extras: entity %X (material 765C598AF07AEE96) painted under 161021F9", (unsigned)ent);
    }
}
/* 0.26.26: the Senator's speedloader (unit B96CC3B704A76464, found by the spawn hook) is painted by the game under the optic classes only; it is painted again
 * with the camo entry under 161021F9. Only that entity: the body and the barrel share its material. */
/* 0.26.27 diagnostic: every mesh of the entity with its class list and the tag + material hash of its first three slots (each slot read in its own
 * guarded call: a slot a mesh lacks can fault), so the part that stays unpainted can be found by its classes and material. */
static void cf_dump_spk(uint32_t ent)
{
    if (!AA_DIAG || !cf_engine() || !ent) return;
    if (!g_probe_veh) g_probe_veh = AddVectoredExceptionHandler(1, cf_veh);
    if (!g_probe_veh) return;
    g_probe_fault = 0;
    RtlCaptureContext(&g_probe_ctx);
    if (g_probe_fault) { g_probe_fault = 0; return; }
    g_probe_tid = GetCurrentThreadId();
    g_probe_on = 1;
    int nm = g_eng_count(ent);
    g_probe_on = 0;
    if (nm <= 0 || nm > 64) { LOG("SPK entity %X: %d meshes", (unsigned)ent, nm); return; }
    LOG("SPK entity %X: %d mesh(es)", (unsigned)ent, nm);
    const HfApi* api = HF_API(g_mod);
    for (int m = 0; m < nm && m < 14; m++)
    {
        void* volatile h = 0;
        g_probe_fault = 0;
        RtlCaptureContext(&g_probe_ctx);
        if (g_probe_fault) { g_probe_fault = 0; LOG("   mesh %d: fault", m); continue; }
        g_probe_on = 1;
        h = g_eng_mesh(ent, (uint32_t)m);
        g_probe_on = 0;
        if (!h) { LOG("   mesh %d: null handle", m); continue; }
        uint32_t n = 0; uint64_t ap = 0; uint32_t cl[16]; char cs[16 * 9 + 8]; size_t k = 0; cs[0] = 0;
        if (api->read((uintptr_t)h + 0x58, &n, 4) == 0 && api->read((uintptr_t)h + 0x60, &ap, 8) == 0 && ap)
        {
            uint32_t rn = n > 16 ? 16 : n;
            if (rn && api->read((uintptr_t)ap, cl, rn * 4u) == 0)
                for (uint32_t i = 0; i < rn; i++) k += (size_t)snprintf(cs + k, sizeof cs - k, "%08X ", (unsigned)cl[i]);
        }
        char ss[3 * 40 + 8]; size_t q = 0; ss[0] = 0;
        for (int sl = 0; sl < 3; sl++)
        {
            void* volatile sp = 0;
            g_probe_fault = 0;
            RtlCaptureContext(&g_probe_ctx);
            if (g_probe_fault) { g_probe_fault = 0; q += (size_t)snprintf(ss + q, sizeof ss - q, "[%d fault] ", sl); continue; }
            g_probe_on = 1;
            sp = g_eng_slotget(h, (uint32_t)sl);
            g_probe_on = 0;
            if (!sp) { q += (size_t)snprintf(ss + q, sizeof ss - q, "[%d none] ", sl); continue; }
            uint32_t tg = 0; uint64_t mt = 0;
            api->read((uintptr_t)sp + 0x30, &tg, 4); api->read((uintptr_t)sp + 0x38, &mt, 8);
            q += (size_t)snprintf(ss + q, sizeof ss - q, "[%d tag %X mat %016llX] ", sl, (unsigned)tg, (unsigned long long)mt);
        }
        LOG("   mesh %d classes (%u): %s| %s", m, (unsigned)n, cs, ss);
    }
}
static void cf_paint_spk(const void* entry, uint32_t ent)
{
    if (!ent || g_extras_off) return;
    { static uint32_t seen[8]; static int ns; int dup = 0; for (int i = 0; i < ns; i++) if (seen[i] == ent) dup = 1; if (!dup && ns < 8) { seen[ns++] = ent; cf_dump_spk(ent); } }
    /* 0.26.28: the 0.26.27 dump showed the loader is one mesh with the single class 988F5A41 (slot 0: material DB06A03F173FD2FC, tag 6B9F3336); the game
     * paints that class for no weapon, so the loader keeps its default colour. The optic classes the game applies to this entity match nothing on it. */
    cf_clone_paint(entry, 0x988F5A41u, ent);
    static int xh; if (xh++ < 6) DLOG("Camo extras: speedloader entity %X (unit B96CC3B704A76464) painted under 988F5A41", (unsigned)ent);
}
static void cf_live_spk(uint32_t bent, const void* e0);
/* 0.28.10: for the Redeemer, Verdict and Peacemaker: the paint entries the camo offers (class and resource), and for each entity of the weapon that is new
 * to this launch the entries whose class its meshes carry and the classes of each mesh. Logged only so that a magazine that stays plain can be
 * diagnosed from the log; it changes nothing. */
static void cf_report_pistol(const void* mgr, uint32_t idx, uintptr_t paint, const uint32_t* ents, int n)
{
    const HfApi* api = HF_API(g_mod);
    static uint32_t seen[40]; static int ns, narr;
    CfCand c[CF_MAXCAND];
    int nc = cf_gather(paint, c);
    uint32_t bent = 0;
    {
        uint64_t tbl = 0, desc = 0;
        api->read((uintptr_t)mgr + 0x290, &tbl, 8);
        if (tbl) api->read((uintptr_t)tbl + 8u * idx, &desc, 8);
        if (desc) api->read((uintptr_t)desc + 0xC, &bent, 4);
    }
    if (nc > 0 && narr < 3)
    {
        narr++;
        for (int i = 0; i < nc; i += 6)
        {
            char b[6 * 32 + 4]; size_t k = 0; b[0] = 0;
            for (int j = i; j < nc && j < i + 6; j++)
            {
                uint64_t rs = 0;
                api->read(c[j].addr + 8, &rs, 8);
                k += (size_t)snprintf(b + k, sizeof b - k, "%08X=%016llX ", (unsigned)c[j].cls, (unsigned long long)rs);
            }
            LOG("Camo report: paint entries %d to %d of %d: %s", i + 1, (i + 6 < nc ? i + 6 : nc), nc, b);
        }
    }
    uint32_t all[8]; int na = 0;
    if (bent) all[na++] = bent;
    for (int j = 0; j < n && na < 8; j++) all[na++] = ents[j];
    for (int j = 0; j < na; j++)
    {
        int dup = 0;
        for (int i = 0; i < ns; i++) if (seen[i] == all[j]) dup = 1;
        if (dup || ns >= 40) continue;
        seen[ns++] = all[j];
        uint64_t mask = nc > 0 ? cf_ent_mask(all[j], c, nc) : 0;
        char cs[CF_MAXCAND * 9 + 4]; cf_mask_str(mask, c, nc, cs, sizeof cs);
        LOG("Camo report: entity %X (%s) carries these paint entries: %s", (unsigned)all[j], (bent && j == 0) ? "body" : "attachment", cs[0] ? cs : "none");
        cf_dump_ent(all[j], "pistol", c, nc);
    }
}
/* 0.28.10: the paint class list of every mesh of an entity (count at [mesh+0x58], u32 list at [mesh+0x60], as cf_dump_mesh reads it), distinct, guarded like the other engine calls */
static int cf_ent_classes(uint32_t ent, uint32_t* out, int max)
{
    volatile int k = 0;
    if (!cf_engine() || !ent) return 0;
    if (!g_probe_veh) g_probe_veh = AddVectoredExceptionHandler(1, cf_veh);
    if (!g_probe_veh) return 0;
    g_probe_fault = 0;
    RtlCaptureContext(&g_probe_ctx);
    if (g_probe_fault) { g_probe_fault = 0; return 0; }
    g_probe_tid = GetCurrentThreadId();
    g_probe_on = 1;
    int nm = g_eng_count(ent);
    g_probe_on = 0;
    if (nm <= 0 || nm > 64) return 0;
    for (int m = 0; m < nm; m++)
    {
        void* volatile h = 0;
        g_probe_fault = 0;
        RtlCaptureContext(&g_probe_ctx);
        if (g_probe_fault) { g_probe_fault = 0; continue; }
        g_probe_on = 1;
        h = g_eng_mesh(ent, (uint32_t)m);
        g_probe_on = 0;
        if (!h) continue;
        uint32_t n = 0, cl[16]; uint64_t ap = 0;
        const HfApi* api = HF_API(g_mod);
        if (api->read((uintptr_t)h + 0x58, &n, 4) != 0 || api->read((uintptr_t)h + 0x60, &ap, 8) != 0 || !ap) continue;
        uint32_t rn = n > 16 ? 16 : n;
        if (!rn || api->read((uintptr_t)ap, cl, rn * 4u) != 0) continue;
        for (uint32_t i = 0; i < rn; i++)
        {
            int dup = 0;
            for (int q = 0; q < k; q++) if (out[q] == cl[i]) dup = 1;
            if (!dup && k < max) { out[k] = cl[i]; k = k + 1; }
        }
    }
    return k;
}
/* 0.28.10: the magazine of the Redeemer, Verdict and Peacemaker. The camo's paint array has no entry for the classes its meshes carry (the Verdict's
 * carry 093FC934 and 93132D51: the log shows "carries these paint entries: none"), so the game paints it with nothing. A primary's magazine takes the
 * paint's seventh colour table, the one the optic classes 93A3E21A and 161021F9 name (the same resource: "table 7" of the camo). Each class that a mesh of
 * a live attachment entity holds and the engine itself finds a paint slot for, and that the paint array does not cover, is painted with that entry. */
/* 0.28.10: the magazine's own guarded paint. cf_clone_paint switches ALL extra painting off for the session when a call faults (the first test did that on class
 * 093FC934: the game's paint call faulted although the engine reports a slot for it, and the Verdict's other class was then never painted); here a fault
 * only puts that class on a list of classes left alone, and the result is returned so the log says what happened. 093FC934 starts on the list. */
static uint32_t g_magbad[16] = {0x093FC934u};
static int g_magbadN = 1;
static int cf_mag_paint(const void* entry, uint32_t cls, uint32_t ent)
{
    uint8_t b[0x28];
    if (!g_next_pentry || !entry || !ent) return 0;
    for (int i = 0; i < g_magbadN; i++) if (g_magbad[i] == cls) return 0;
    if (HF_API(g_mod)->read((uintptr_t)entry, b, sizeof b) != 0) return 0;
    memcpy(b, &cls, 4);
    if (!g_probe_veh) g_probe_veh = AddVectoredExceptionHandler(1, cf_veh);
    if (!g_probe_veh) return 0;
    g_probe_fault = 0;
    RtlCaptureContext(&g_probe_ctx);
    if (g_probe_fault)
    {
        g_probe_fault = 0;
        if (g_magbadN < 16) g_magbad[g_magbadN++] = cls;
        LOG("Camo magazine: class %08X on entity %X faulted inside the game's paint call: that class is left alone for this session", (unsigned)cls, (unsigned)ent);
        return 0;
    }
    g_probe_tid = GetCurrentThreadId();
    g_probe_on = 1;
    g_next_pentry(b, ent);
    g_probe_on = 0;
    return 1;
}
/* 0.28.10: the magazine parts of the Redeemer, Verdict and Peacemaker, found by material the way the SOCOM's bronze part is (765C598AF07AEE96): the hex ids
 * are from Blender. Each hash is searched in the memory of every mesh of an entity and of its first slots, so a mesh id and a material id both match. */
static const uint64_t kMatRedeemer[] = {0xB29BF98C7C6BEE4Dull, 0xC891ACF9E8DBDA97ull};
static const uint64_t kMatVerdict[] = {0x8088FAF8F456799Full, 0xBD9F55DB44820994ull, 0x005C2262F672CAF4ull};
static const uint64_t kMatPeacemaker[] = {0x25FFC8C620130472ull, 0x4F839E923046E631ull};
static const uint64_t* cf_pistol_mats(int kind, int* n)
{
    switch (kind)
    {
    case 1: *n = (int)(sizeof kMatRedeemer / sizeof kMatRedeemer[0]); return kMatRedeemer;
    case 2: *n = (int)(sizeof kMatVerdict / sizeof kMatVerdict[0]); return kMatVerdict;
    case 3: *n = (int)(sizeof kMatPeacemaker / sizeof kMatPeacemaker[0]); return kMatPeacemaker;
    default: *n = 0; return NULL;
    }
}
/* the paint classes (63F5AACD left out) of the meshes of `ent` whose mesh or slot memory holds one of the hashes; returns how many. With log_it, each entity's
 * meshes are listed once with their classes and the material of their first slots (so a wrong hash can be corrected from the log), and each match is logged. */
static int cf_mat_classes(uint32_t ent, const uint64_t* mats, int nmat, uint32_t* out, int max, int log_it)
{
    int no = 0;
    if (!cf_engine() || !ent || !mats || nmat <= 0) return 0;
    if (!g_probe_veh) g_probe_veh = AddVectoredExceptionHandler(1, cf_veh);
    if (!g_probe_veh) return 0;
    const HfApi* api = HF_API(g_mod);
    static uint32_t seen[48]; static int nseen; static int mlog;
    int first = 1;
    for (int i = 0; i < nseen; i++) if (seen[i] == ent) first = 0;
    if (first) { seen[nseen % 48] = ent; nseen++; }
    g_probe_fault = 0;
    RtlCaptureContext(&g_probe_ctx);
    if (g_probe_fault) { g_probe_fault = 0; return 0; }
    g_probe_tid = GetCurrentThreadId();
    g_probe_on = 1;
    int nm = g_eng_count(ent);
    g_probe_on = 0;
    if (nm <= 0 || nm > 16) return 0;
    for (int m = 0; m < nm; m++)
    {
        void* volatile h = 0;
        g_probe_fault = 0;
        RtlCaptureContext(&g_probe_ctx);
        if (g_probe_fault) { g_probe_fault = 0; continue; }
        g_probe_tid = GetCurrentThreadId();
        g_probe_on = 1;
        h = g_eng_mesh(ent, (uint32_t)m);
        g_probe_on = 0;
        if (!h) continue;
        uint32_t n = 0, cl[16]; uint64_t ap = 0; char cs[16 * 9 + 4]; size_t k = 0; cs[0] = 0;
        if (api->read((uintptr_t)h + 0x58, &n, 4) != 0 || api->read((uintptr_t)h + 0x60, &ap, 8) != 0 || !ap || !n || n > 16 || api->read((uintptr_t)ap, cl, n * 4u) != 0) n = 0;
        for (uint32_t i = 0; i < n; i++) k += (size_t)snprintf(cs + k, sizeof cs - k, "%08X ", (unsigned)cl[i]);
        char hit[200]; size_t hn = 0; hit[0] = 0;
        char mt[3 * 20 + 4]; size_t mn = 0; mt[0] = 0;
        uint8_t mb[0x300];
        if (api->read((uintptr_t)h, mb, sizeof mb) == 0)
            for (size_t o = 0; o + 8 <= sizeof mb; o += 4)
            {
                uint64_t v; memcpy(&v, mb + o, 8);
                for (int q = 0; q < nmat; q++) if (v == mats[q] && hn + 28 < sizeof hit) hn += (size_t)snprintf(hit + hn, sizeof hit - hn, "mesh+%zX=%016llX ", o, (unsigned long long)v);
            }
        for (int sl = 0; sl < 3; sl++)
        {
            void* volatile sp = 0;
            g_probe_fault = 0;
            RtlCaptureContext(&g_probe_ctx);
            if (g_probe_fault) { g_probe_fault = 0; continue; }
            g_probe_tid = GetCurrentThreadId();
            g_probe_on = 1;
            sp = g_eng_slotget(h, (uint32_t)sl);
            g_probe_on = 0;
            if (!sp) continue;
            uint8_t sb[0xC0];
            if (api->read((uintptr_t)sp, sb, sizeof sb) != 0) continue;
            uint64_t m38; memcpy(&m38, sb + 0x38, 8);
            if (mn + 20 < sizeof mt) mn += (size_t)snprintf(mt + mn, sizeof mt - mn, "%016llX ", (unsigned long long)m38);
            for (size_t o = 0; o + 8 <= sizeof sb; o += 4)
            {
                uint64_t v; memcpy(&v, sb + o, 8);
                for (int q = 0; q < nmat; q++) if (v == mats[q] && hn + 30 < sizeof hit) hn += (size_t)snprintf(hit + hn, sizeof hit - hn, "slot%d+%zX=%016llX ", sl, o, (unsigned long long)v);
            }
        }
        if (log_it && first && mlog < 160) { mlog++; DLOG("Camo magazine: entity %X mesh %d classes %s| slot materials %s%s%s", (unsigned)ent, m, cs, mt, hn ? "| MATCH " : "", hit); }
        if (!hn) continue;
        for (uint32_t i = 0; i < n; i++)
        {
            int dup = cl[i] == 0x63F5AACDu;
            for (int q = 0; q < no; q++) if (out[q] == cl[i]) dup = 1;
            if (!dup && no < max) out[no++] = cl[i];
        }
    }
    return no;
}
/* 0.28.10: paints the magazine parts of the Redeemer, Verdict and Peacemaker (kind 1, 2, 3) with table 6 of their own camo: the entry of class 32090DD1 in the
 * paint list at `paint`. Each entity of `ents` is searched for meshes of the listed materials, and the classes those meshes carry are painted with a copy of
 * that entry (cf_mag_paint: a class the game's paint call faults on is left alone from then on). */
static void cf_pistol_magazine(uintptr_t paint, const uint32_t* ents, int n, int kind, int stage)
{
    CfCand c[CF_MAXCAND];
    int nc = cf_gather(paint, c);
    const CfCand* t6 = NULL;
    for (int i = 0; i < nc && !t6; i++) if (c[i].cls == 0x32090DD1u) t6 = &c[i];
    int nmat = 0;
    const uint64_t* mats = cf_pistol_mats(kind, &nmat);
    if (!mats || !cf_engine()) return;
    if (!t6) { static int nl; if (nl++ < 6) LOG("Camo magazine: kind %d: the paint list has no entry of class 32090DD1 (table 6)", kind); return; }
    static int logged;
    for (int j = 0; j < n; j++)
    {
        uint32_t cls[16];
        int nk = cf_mat_classes(ents[j], mats, nmat, cls, 16, stage <= 1);
        for (int i = 0; i < nk; i++)
        {
            CfCand one; one.cls = cls[i]; one.addr = t6->addr;
            if (!cf_ent_mask(ents[j], &one, 1)) continue;
            if (cf_mag_paint((const void*)t6->addr, cls[i], ents[j]) && stage <= 1 && logged < 300)
            {
                uint64_t rs = 0;
                logged++;
                HF_API(g_mod)->read(t6->addr + 8, &rs, 8);
                DLOG("Camo magazine: kind %d, entity %X: class %08X painted with table 6 (resource %016llX)", kind, (unsigned)ents[j], (unsigned)cls[i], (unsigned long long)rs);
            }
        }
    }
}
static void sen_live_paint(void* mgr, uint32_t idx, void* paint, int magfix)
{
    const HfApi* api = HF_API(g_mod);
    if (!g_next_pentry) return;
    static uint8_t body[0x190];
    if (api->read((uintptr_t)paint, body, sizeof body) != 0) return;
    int ce[3] = {-1, -1, -1};
    static const uint32_t camo[3] = {0x7C4A4A11u, 0x2B80449Au, 0x1DB4E620u};
    for (int e = 0; e < 10; e++)
    {
        uint32_t c; memcpy(&c, body + 0x28 * e, 4);
        for (int i = 0; i < 3; i++) if (c == camo[i]) ce[i] = e;
    }
    uint64_t inst = 0; api->read((uintptr_t)mgr + 0x2a0, &inst, 8);
    if (!inst) return;
    uint32_t live[0x20]; memset(live, 0, sizeof live);
    if (api->read((uintptr_t)inst + ((uintptr_t)idx << 7), live, 0x80) != 0) return;
    uint32_t ents[6]; int n = 0;
    static const int off[5] = {0x08 / 4, 0x0C / 4, 0x28 / 4, 0x44 / 4, 0x60 / 4};
    for (int i = 0; i < 5; i++) if (live[off[i]]) ents[n++] = live[off[i]];
    if (live[0x64 / 4])
    {
        LookupFn lk = (LookupFn)(g_game_base + 0xFD9D40u);
        void* r = lk(live[0x64 / 4]);
        uint32_t e2 = 0;
        if (r && api->read((uintptr_t)r + 0xC, &e2, 4) == 0 && e2) ents[n++] = e2;
    }
    if (g_senlive_logged < 12)
    {
        g_senlive_logged++;
        DLOG("Camo live paint: idx %u, %d attachment entities (+08 %X +0C %X +28 %X +44 %X +60 %X +64 %X), camo entries at %d %d %d", (unsigned)idx, n,
            (unsigned)live[2], (unsigned)live[3], (unsigned)live[10], (unsigned)live[17], (unsigned)live[24], (unsigned)live[25], ce[0], ce[1], ce[2]);
    }
    if (AA_DIAG && g_cf_report) cf_report_pistol(mgr, idx, (uintptr_t)paint, ents, n);
    for (int j = 0; j < n; j++)
        for (int i = 0; i < 3; i++)
            if (ce[i] >= 0) cf_paint_safe((void*)((uintptr_t)paint + 0x28u * (uintptr_t)ce[i]), ents[j]);
    if (g_cf_report) cf_pistol_magazine((uintptr_t)paint, ents, n, g_cf_report, 0);
    if (magfix)
    {
        uint64_t tbl = 0, desc = 0; uint32_t bent = 0;
        api->read((uintptr_t)mgr + 0x290, &tbl, 8);
        if (tbl) api->read((uintptr_t)tbl + 8u * idx, &desc, 8);
        if (desc) api->read((uintptr_t)desc + 0xC, &bent, 4);
        if (ce[0] >= 0)
        {
            void* e0 = (void*)((uintptr_t)paint + 0x28u * (uintptr_t)ce[0]);
            if (bent) { cf_paint_extras(e0, bent); cf_clone_paint(e0, 0x161021F9u, bent); }
            for (int j = 0; j < n; j++) cf_paint_extras(e0, ents[j]);
        }
        if (bent) cf_scan_kids((uintptr_t)paint, bent, ents, n, NULL, 0);
    }
    {
        uint64_t tbl = 0, desc = 0; uint32_t bent = 0;
        api->read((uintptr_t)mgr + 0x290, &tbl, 8);
        if (tbl) api->read((uintptr_t)tbl + 8u * idx, &desc, 8);
        if (desc) api->read((uintptr_t)desc + 0xC, &bent, 4);
        if (ce[0] >= 0 && bent)
        {
            void* e0 = (void*)((uintptr_t)paint + 0x28u * (uintptr_t)ce[0]);
            cf_live_spk(bent, e0);
        }
    }
}
static void PaintApplyDetour(void* mgr, uint32_t idx, void* paint)
{
    if (mgr && paint)
    {
        const HfApi* api = HF_API(g_mod);
        uint64_t tbl = 0, desc = 0, res = 0, inst = 0;
        api->read((uintptr_t)mgr + 0x290, &tbl, 8);
        if (tbl) api->read((uintptr_t)tbl + 8u * idx, &desc, 8);
        if (desc) api->read((uintptr_t)desc, &res, 8);
        if (AA_DIAG && g_paint_logged < 400)
        {
            g_paint_logged++;
            api->read((uintptr_t)mgr + 0x2a0, &inst, 8);
            char t[10 * 12 + 4]; size_t n = 0; t[0] = 0;
            for (uint32_t k = 0; k < 10; k++)
            {
                uint32_t w = 0xFFFFFFFFu;
                api->read((uintptr_t)paint + 0x190u + 0x198u * k, &w, 4);
                n += (size_t)snprintf(t + n, sizeof t - n, "%X ", (unsigned)w);
            }
            uint32_t f[8]; static const uint32_t off[8] = {0x08, 0x0C, 0x28, 0x44, 0x60, 0x64, 0x10, 0x2C};
            for (int i = 0; i < 8; i++) { f[i] = 0xFFFFFFFFu; if (inst) api->read((uintptr_t)inst + ((uintptr_t)idx << 7) + off[i], &f[i], 4); }
            LOG("PAINT apply: idx %u type %016llX block types [ %s] live +08 %X +0C %X +28 %X +44 %X +60 %X +64 %X", (unsigned)idx, (unsigned long long)res, t,
                (unsigned)f[0], (unsigned)f[1], (unsigned)f[2], (unsigned)f[3], (unsigned)f[4], (unsigned)f[5]);
        }
    }
    g_next_paint(mgr, idx, paint);
    if (mgr && paint && g_next_paint)
    {
        uint64_t tb = 0, ds = 0, rs = 0;
        HF_API(g_mod)->read((uintptr_t)mgr + 0x290, &tb, 8);
        if (tb) HF_API(g_mod)->read((uintptr_t)tb + 8u * idx, &ds, 8);
        if (ds) HF_API(g_mod)->read((uintptr_t)ds, &rs, 8);
        if (camo_fix_weapon(rs))
        {
            g_cf_report = cf_report_weapon(rs);
            sen_live_paint(mgr, idx, paint, mag_fix_weapon(rs));
            g_cf_report = 0;
        }
    }
}
/* 0.26.0: the per-entity paint entry apply (game.dll+0x6EB330): an entry {class hash +0, resource +8} is applied to every mesh material of
 * entity `ent` whose paint class matches. The game paints each spawned attachment with its own class (32090DD1) only, the weapon body with the
 * camo's body classes. The P-4 Senator's barrel mesh carries the BODY classes (114A4A7C and the other two the camo sets), so it never took the camo.
 * Fix (0.26.0, as it still works): in a Senator build (the weapon unit was spawned just before) every attachment entity of the weapon is remembered and is
 * painted a second time with each of the body's camo entries, as the body is painted; a mesh takes only an entry whose class it holds, so the barrel (which
 * holds the body's camo classes) is the one that changes. It is chosen by class, not by position or unit. */
static int g_pentry_logged;
#define CF_MAXENT 12
typedef struct { uint32_t body; uint32_t ents[CF_MAXENT]; uint8_t mag[CF_MAXENT]; uint8_t xmask[CF_MAXENT]; uint8_t spk[CF_MAXENT]; uint32_t kids[8]; int nkids; int n; int magfix; int used; int pistol; uintptr_t pbase; } CamoRec;
static uint32_t g_sen_pend[CF_MAXENT]; static uint8_t g_sen_pendmag[CF_MAXENT], g_sen_pendspk[CF_MAXENT]; static int g_sen_fixed;
static CamoRec g_camorec[8]; static int g_camorec_next;
/* drops an entity from every camo record (a zero is skipped by every paint call that reads the records) */
static void cf_forget(uint32_t ent)
{
    for (int i = 0; i < 8; i++)
    {
        CamoRec* r = &g_camorec[i];
        if (!r->used) continue;
        for (int j = 0; j < r->n; j++) if (r->ents[j] == ent) { r->ents[j] = 0; r->mag[j] = 0; r->spk[j] = 0; }
        for (int j = 0; j < r->nkids; j++) if (r->kids[j] == ent) r->kids[j] = 0;
    }
}
/* 0.26.26: the live (menu / mission) repaint of the Senator's speedloader, found through the record made when the weapon was built */
static void cf_live_spk(uint32_t bent, const void* e0)
{
    for (int i = 0; i < 8; i++)
        if (g_camorec[i].used && g_camorec[i].body == bent)
            for (int q = 0; q < g_camorec[i].n; q++)
                if (g_camorec[i].spk[q]) cf_paint_spk(e0, g_camorec[i].ents[q]);
}
static int cf_attach_class(uint32_t c) { return c == 0x32090DD1u || c == 0x161021F9u || c == 0x93A3E21Au; }
static int cf_camo_class(uint32_t c) { return c == 0x7C4A4A11u || c == 0x2B80449Au || c == 0x1DB4E620u; }
static const uint32_t kCfExtra[5] = {0xFD44DA28u, 0xB8B409A0u, 0xCFA4781Eu, 0xF4135551u, 0x97AAB472u};
static int cf_extra_class(uint32_t c) { for (int i = 0; i < 5; i++) if (kCfExtra[i] == c) return 1; return 0; }
static int cf_extra_bit(uint32_t c) { for (int i = 0; i < 5; i++) if (kCfExtra[i] == c) return i; return -1; }
/* gives the remembered attachments of body `ent` the entry just painted on it: the camo classes go to every attachment, the other body classes only
 * to the magazines of the magazine-fix weapons */
static void cf_follow(void* entry, uint32_t ent, uint32_t cls)
{
    int xb = cf_extra_bit(cls);
    for (int i = 0; i < 8; i++)
    {
        CamoRec* r = &g_camorec[i];
        if (!r->used || r->body != ent) continue;
        for (int j = 0; j < r->n; j++)
            if (cf_camo_class(cls) || (r->magfix && r->mag[j] && xb >= 0 && ((r->xmask[j] >> xb) & 1))) cf_paint_safe(entry, r->ents[j]);
        for (int j = 0; j < r->nkids; j++) cf_paint_safe(entry, r->kids[j]);
    }
}
/* 0.28.10: the spawn path of the Redeemer, Verdict and Peacemaker magazines. This is the path the armory preview, the camo menu and spawned weapons take: the
 * game paints the body's camo entry here (the loadout slot path in sen_live_paint runs only when the ship loads). The entities looked at are the record's
 * attachments and kids and the six ids after the body (the parts are spawned right after it), so the magazine is found by the paint classes its meshes hold (cf_pistol_magazine), not by a slot. */
static void cf_pistol_magazine_spawn(uintptr_t paint, const CamoRec* r, int stage)
{
    uint32_t list[CF_MAXENT + 8 + 8]; int n = 0;
    for (int i = 0; i < r->n && n < (int)(sizeof list / sizeof list[0]); i++) if (r->ents[i]) list[n++] = r->ents[i];
    for (int i = 0; i < r->nkids && n < (int)(sizeof list / sizeof list[0]); i++) if (r->kids[i]) list[n++] = r->kids[i];
    for (uint32_t e = r->body + 1; e <= r->body + 8 && n < (int)(sizeof list / sizeof list[0]); e++)
    {
        int dup = 0;
        for (int i = 0; i < n; i++) if (list[i] == e) dup = 1;
        if (!dup) list[n++] = e;
    }
    cf_pistol_magazine(paint, list, n, r->pistol, stage);
}
static void PaintEntryDetour(void* entry, uint32_t ent)
{
    uint32_t cls = 0;
    if (entry && HF_API(g_mod)->read((uintptr_t)entry, &cls, 4) == 0 && cls)
    {
        cf_pool_add(cls);
        if (tracing() && g_pentry_logged < 700)
        {
            uint64_t w[3] = {0, 0, 0};
            HF_API(g_mod)->read((uintptr_t)entry + 8, w, sizeof w);
            g_pentry_logged++;
            LOG("PENTRY ent %X class %08X +08 %016llX +10 %016llX +18 %016llX", (unsigned)ent, (unsigned)cls, (unsigned long long)w[0], (unsigned long long)w[1], (unsigned long long)w[2]);
        }
        if (g_sen_build)
        {
            if (cf_attach_class(cls))
            {
                int dup = 0;
                for (int i = 0; i < g_sen_pendN; i++) if (g_sen_pend[i] == ent) dup = 1;
                if (!dup && g_sen_pendN < CF_MAXENT) { g_sen_pendmag[g_sen_pendN] = (uint8_t)g_cf_lastmag; g_sen_pendspk[g_sen_pendN] = (uint8_t)g_cf_lastspk; g_sen_pend[g_sen_pendN++] = ent; g_cf_lastmag = 0; g_cf_lastspk = 0; }
            }
            else if (cf_camo_class(cls) && (g_sen_pendN > 0 || g_cf_magfix))
            {
                int have = 0;
                for (int i = 0; i < 8; i++) if (g_camorec[i].used && g_camorec[i].body == ent) have = 1;
                if (!have)
                {
                    CamoRec* r = &g_camorec[g_camorec_next++ & 7];
                    memset(r, 0, sizeof *r);
                    r->body = ent; r->used = 1; r->n = g_sen_pendN; r->magfix = g_cf_magfix; r->pistol = g_cf_pistol; r->pbase = 0;
                    int nm = 0;
                    for (int i = 0; i < g_sen_pendN; i++) { r->ents[i] = g_sen_pend[i]; r->mag[i] = g_sen_pendmag[i]; r->spk[i] = g_sen_pendspk[i]; nm += g_sen_pendmag[i]; r->xmask[i] = 0x14; }
                    if (r->magfix && cls == 0x7C4A4A11u)
                    {
                        /* probe the attachments: a magazine gets the extra body classes its meshes carry (the plain body colour classes first) */
                        CfCand c[CF_MAXCAND]; int nc = cf_gather((uintptr_t)entry, c);
                        for (int i = 0; i < r->n; i++)
                        {
                            uint64_t mk = cf_ent_mask(r->ents[i], c, nc);
                            char cs[CF_MAXCAND * 9 + 4]; cf_mask_str(mk, c, nc, cs, sizeof cs);
                            if (AA_DIAG && g_probe_logged++ < 40) LOG("Camo probe: body %X, attachment %X%s carries classes: %s", (unsigned)ent, (unsigned)r->ents[i], r->mag[i] ? " (magazine)" : "", cs);
                            if (r->mag[i] && mk)
                            {
                                uint8_t xm = 0;
                                for (int q = 0; q < nc; q++) if ((mk >> q) & 1) { int b = cf_extra_bit(c[q].cls); if (b >= 0) xm |= (uint8_t)(1u << b); }
                                r->xmask[i] = (xm & 0x14) ? (uint8_t)(xm & 0x14) : xm;
                            }
                        }
                        r->nkids = cf_scan_kids((uintptr_t)entry, ent, r->ents, r->n, r->kids, 8);
                        { static int dn; if (dn++ < 40) { cf_dump_ent(ent, "body", c, nc); for (int i = 0; i < r->n; i++) cf_dump_ent(r->ents[i], r->mag[i] ? "magazine" : "attachment", c, nc); } }
                    }
                    if (g_sen_fixed++ < 8) DLOG("Camo fix: body %X, %d attachment entities (%d magazine)%s", (unsigned)ent, r->n, nm, r->magfix ? ", magazine fix on" : "");
                }
            }
        }
        g_next_pentry(entry, ent);
        if (cf_camo_class(cls) || cf_extra_class(cls)) cf_follow(entry, ent, cls);
        if (cls == 0x7C4A4A11u)
        {
            /* the camo menu repaints without spawning: the remembered kids of a magazine-fix weapon also get the attachment entry (its resource changes with the camo) */
            for (int i = 0; i < 8; i++)
                if (g_camorec[i].used && g_camorec[i].magfix && g_camorec[i].body == ent && g_camorec[i].nkids)
                {
                    CfCand c[CF_MAXCAND]; int nc = cf_gather((uintptr_t)entry, c);
                    for (int q = 0; q < nc; q++)
                        if (c[q].cls == 0x32090DD1u) for (int j = 0; j < g_camorec[i].nkids; j++) cf_paint_safe((void*)c[q].addr, g_camorec[i].kids[j]);
                }
        }
        if (cls == 0x7C4A4A11u)
            for (int i = 0; i < 8; i++)
                if (g_camorec[i].used && g_camorec[i].magfix && g_camorec[i].body == ent)
                {
                    CamoRec* r = &g_camorec[i];
                    cf_paint_extras(entry, ent);
                    if (r->pistol) { r->pbase = (uintptr_t)entry; cf_pistol_magazine_spawn((uintptr_t)entry, r, 1); }
                    /* 0.26.17: the Ultimatum's rocket (material m_pistol_cricket_rocket_standard, hash FFBDC427F9046F6A) is on its body meshes under class 161021F9,
                     * which the game only paints on the optic. Body only: the optics carry that class too and must keep their own paint. */
                    cf_clone_paint(entry, 0x161021F9u, ent);
                    for (int j = 0; j < r->n; j++) cf_paint_extras(entry, r->ents[j]);
                    for (int j = 0; j < r->nkids; j++) cf_paint_extras(entry, r->kids[j]);
                    { static int xn; if (xn++ < 8) DLOG("Camo extras: body %X and %d attachment entities painted with the extra classes", (unsigned)ent, r->n); }
                }
        if (cls == 0x7C4A4A11u)
            for (int i = 0; i < 8; i++)
                if (g_camorec[i].used && g_camorec[i].body == ent)
                {
                    CamoRec* r = &g_camorec[i];
                    for (int j = 0; j < r->n; j++) if (r->spk[j]) cf_paint_spk(entry, r->ents[j]);
                }
        /* 0.28.10: the pistol magazines follow the body the way cf_follow makes the SOCOM's parts follow it: they are repainted from inside the stream on every
         * body entry cf_follow reacts to (the camo classes, the extra classes) and at the last body entry, 06FEA65D. The first camo entry, 7C4A4A11, has its own
         * paint above (stage 1). */
        if ((cf_camo_class(cls) && cls != 0x7C4A4A11u) || cf_extra_class(cls) || cls == 0x06FEA65Du)
            for (int i = 0; i < 8; i++)
                if (g_camorec[i].used && g_camorec[i].pistol && g_camorec[i].body == ent && g_camorec[i].pbase &&
                    (uintptr_t)entry >= g_camorec[i].pbase && (uintptr_t)entry < g_camorec[i].pbase + 0x190u)
                    cf_pistol_magazine_spawn(g_camorec[i].pbase, &g_camorec[i], 2);
        if (cls == 0x06FEA65Du && g_sen_build) { g_sen_build = 0; g_sen_pendN = 0; }
        return;
    }
    g_next_pentry(entry, ent);
}
static uint8_t WeaponDataDetour(const uint32_t* list, void* weapon, void* out)
{
    if (tracing() && list && g_wdata_logged < 300)
    {
        { static int ws; if (ws < 24) { ws++; log_stack("wdata", (unsigned long long)(uintptr_t)weapon); } }
        uint32_t n = 0;
        if (HF_API(g_mod)->read((uintptr_t)list, &n, 4) == 0 && n && n < 64)
        {
            InterlockedIncrement(&g_wdata_logged);
            uintptr_t glob = 0, r14 = 0, tab = 0;
            HF_API(g_mod)->read(g_game_base + 0x346BF98u, &glob, 8);
            if (glob) HF_API(g_mod)->read(glob + 0xF12E98u, &r14, 8);
            if (r14) HF_API(g_mod)->read(r14 + 0x20, &tab, 8);
            LOG("WDATA call: %u attachments, weapon %p", n, weapon);
            for (uint32_t i = 0; i < n; i++)
            {
                uint64_t id = 0;
                if (HF_API(g_mod)->read((uintptr_t)list + 8 + 8u * i, &id, 8) != 0) break;
                uint32_t* rec = (uint32_t*)((AttRecFn)(g_game_base + 0x5154C0u))(id);
                uint32_t cnt = 0, start = 0;
                if (rec) { HF_API(g_mod)->read((uintptr_t)rec, &cnt, 4); HF_API(g_mod)->read((uintptr_t)rec + 4, &start, 4); }
                char ent[400]; size_t en = 0; ent[0] = 0;
                for (uint32_t k = 0; rec && tab && k < cnt && k < 12; k++)
                {
                    uint32_t e[3] = {0};
                    HF_API(g_mod)->read(tab + 12u * (start + k), e, 12);
                    en += (size_t)snprintf(ent + en, sizeof ent - en, " [%X %X %X]", e[0], e[1], e[2]);
                    if (e[0] == 0x10F && g_wdata_patch_logged < 60 && !patch_seen(id))
                    {
                        InterlockedIncrement(&g_wdata_patch_logged);
                        uintptr_t p30 = 0, p40 = 0;
                        HF_API(g_mod)->read(r14 + 0x30, &p30, 8); HF_API(g_mod)->read(r14 + 0x40, &p40, 8);
                        for (uint32_t j = 0; j < e[2] && j < 6 && p30 && p40; j++)
                        {
                            uint32_t pt[3] = {0}; uint8_t by[24] = {0}; char hx[60]; size_t hn = 0;
                            HF_API(g_mod)->read(p30 + 12u * (e[1] + j), pt, 12);
                            HF_API(g_mod)->read(p40 + pt[2], by, pt[1] < 24 ? pt[1] : 24);
                            for (uint32_t q = 0; q < (pt[1] < 24 ? pt[1] : 24); q++) hn += (size_t)snprintf(hx + hn, sizeof hx - hn, "%02X", by[q]);
                            LOG("   PATCH id %016llX entry %X.%u: dst %X size %u src %X: %s", (unsigned long long)id, e[1], j, pt[0], pt[1], pt[2], hx);
                        }
                    }
                }
                LOG("   WDATA att %u: id %016llX record %p count %u start %u:%s", i, (unsigned long long)id, (void*)rec, cnt, start, ent);
            }
        }
    }
    uint8_t r = g_next_wdata(list, weapon, out);
    /* 0.24.14: the game's data gives the Short Fast magazine ("Standard Fastreload", unit 344CBD588A1F8058) the plain Short
     * Magazine's unit in its magazine patch (offset 0x80 of the weapon data). Put its own unit there. */
    if (r && list && out)
    {
        uint32_t n = 0;
        if (HF_API(g_mod)->read((uintptr_t)list, &n, 4) == 0 && n && n < 64)
            for (uint32_t i = 0; i < n; i++)
            {
                uint64_t id = 0;
                if (HF_API(g_mod)->read((uintptr_t)list + 8 + 8u * i, &id, 8) != 0) break;
                if (id != 0x344CBD588A1F8058ull) continue;
                uint64_t cur = 0, want = id;
                if (HF_API(g_mod)->read((uintptr_t)out + 0x80, &cur, 8) == 0 && cur == 0xA4FA3EF43A8CECAFull)
                {
                    *(volatile uint64_t*)((uintptr_t)out + 0x80) = want;
                    if (g_sf_fixed++ < 5) LOG("Short Fast magazine: unit set to 344CBD588A1F8058 (was the plain Short Magazine)");
                }
                break;
            }
    }
    return r;
}

static int install_report_cave(HfMod* mod);
static void game_loaded(HfMod* mod, HfEvent event, void* user)
{
    (void)event; (void)user;
    queue_partisan_early(HF_API(mod), mod);   /* 0.9.1, second try: the Partisan's slots without the muzzle's, for the entity load */
    queue_ce96_early(HF_API(mod), mod);   /* 0.9.1: the Dune warbond mod has added the CE-96 by now; its record is made when the game loads its entities */
    g_game_base = HF_API(mod)->module_base("game.dll", NULL);
    armory_order_hook(mod);   /* the paint order: its own checks, whatever the armory code below finds */
    if (!g_game_base ||
        !HF_API(mod)->code_matches(g_game_base + AT_CATEGORY, "48 89 5C 24 08 48 8B 1D 7C EE 13 02 41 BB 01 00 00 00") ||
        !HF_API(mod)->code_matches(g_game_base + AT_MASTERY_LOOKUP, "48 83 EC 28 E8 57 2C FF FF 8B D0 48 8B 05") ||
        !HF_API(mod)->code_matches(g_game_base + AT_SHOW_BUTTON, "40 53 55 56 48 83 EC 20 48 8B 05") ||
        !HF_API(mod)->code_matches(g_game_base + 0x191D68Au, "8B CB E8 6F 78 8D FF 48 85 C0 74 2C") ||
        !HF_API(mod)->code_matches(g_game_base + 0x191D6E9u, "B2 01 45 8B C6 48 8B CD E8 AA 1D 00 00"))
    { LOG("this is not game build 25480438's armory code: no CUSTOMIZE button for secondaries"); return; }
    int panel = hook_checked(mod, AT_PANEL, "48 89 5C 24 10 48 89 6C 24 18 56 57 41 54 41 56 41 57", (void*)PanelDetour,
        (void**)&g_next_panel, "weapon panel update");
    int commit = hook_checked(mod, AT_COMMIT, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56",
        (void*)CommitDetour, (void**)&g_next_commit, "loadout compare");
    int mastery = hook_checked(mod, AT_MASTERY_LOOKUP, "48 83 EC 28 E8 57 2C FF FF 8B D0 48 8B 05", (void*)MasteryDetour,
        (void**)&g_next_mastery, "weapon mastery lookup");
    hook_checked(mod, 0x1470740u, "40 53 48 83 EC 30 BA FB 7F 2F 70 C6 81 FC 27 00 00 01", (void*)ScreenExitDetour, (void**)&g_next_exit,
        "mission equipment screen exit");
    hook_checked(mod, 0x1470650u, "48 89 5C 24 18 56 48 83 EC 20 3B 15 ?? ?? ?? ?? 48 8B F1 74", (void*)ScreenFindDetour, (void**)&g_next_find,
        "mission equipment screen player lookup");
    hook_checked(mod, 0x1470700u, "48 83 EC 38 8B 91 74 28 07 00 C7 81 8C 28 07 00 00 00 80 BF 83 FA FF", (void*)ScreenTickDetour, (void**)&g_next_tick,
        "mission equipment screen reset");
    /* the armory builder: HellForge's builder (the last in this chain) fills the list, then hide_tick filters it at the next ship tick. Without the
     * hook (an older HellForge, or code that is not the reviewed one: g_next_armory stays NULL) hide_tick looks every half second as before. */
    if (hf_hook_BuildArmoryList(mod, (HfFn_BuildArmoryList)BuildArmoryDetour, (HfFn_BuildArmoryList*)&g_next_armory, 0) != 0)
        LOG("the armory builder could not be hooked: the weapons left out of the armory are looked for every half second instead");
    hook_checked(mod, AT_MASTERY_CARD, "48 89 5C 24 20 57 48 83 EC 60 48 8B 05 ?? ?? ?? ?? 48 33 C4", (void*)CardDetour, (void**)&g_next_card, "Arsenal card level");
    g_trace_base = g_game_base;
    /* No hooks on game.dll+0x143CAD0 (SetElementNumber) or +0x191AFC0 (old card fill): they only wrote trace lines. HellForge's stratagem
     * categories and Stratagem Sorter both check the first bytes of 0x143CAD0 before they regroup the picker, and a hook there makes that
     * check fail, so the stratagem menu keeps its vanilla headings. */
    if (hf_hook_WorldSpawnUnit(mod, SpawnDetour, &g_next_spawn, 0) != 0) LOG("the unit spawn call could not be hooked: no unit ids in the trace");
    xp_snd_install(mod);
    hook_checked(mod, 0x6EB330u, "40 57 41 56 48 83 EC 28 83 39 00 8B FA 4C 8B F1 0F 84", (void*)PaintEntryDetour, (void**)&g_next_pentry, "trace: paint entry");
    hook_checked(mod, 0x749DD0u, "48 89 5C 24 10 4C 89 44 24 18 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 20", (void*)PaintApplyDetour, (void**)&g_next_paint, "trace: paint apply");
    hook_checked(mod, 0x50EEE0u, "40 53 55 48 81 EC F8 00 00 00 48 8B 05", (void*)WeaponDataDetour, (void**)&g_next_wdata, "trace: weapon data");
    g_button_ready = panel && commit && mastery;
    LOG(g_button_ready ? "CUSTOMIZE button for secondaries: in place" : "CUSTOMIZE button for secondaries: not in place");
    install_report_cave(mod);
}

/* ---- the profile's weapon loadout --------------------------------------------------------------------------------- */

/* The profile (game.dll+0x347CDD8, a pointer) keeps the weapon loadout ids at +0x40 (primary), +0x44 (secondary) and +0x48
 * (throwable): the same place HellForge's own loadout scrub edits, and the armory's commit (game.dll+0x11F5010) pushes it
 * to the player's history. A secondary that reached the primary place is put back to the last primary seen, and pushed. The profile is checked
 * at the first ship tick, after each armory commit and when the mission equipment screen closes (g_profile_dirty), not on a timer: in 15 logged
 * sessions the check never found a secondary in the primary place, and the commit hook already empties the 4th place that caused it. */
#define LP_PROFILE 0x347CDD8u
#define LP_UI 0x347CE28u
#define LP_MENU 0x347CE38u
#define LP_PUSH 0x11F5010u
#define LP_DEFAULT_PRIMARY 0xAA035309u
static uint32_t g_last_primary, g_profile_seen[3];
static int g_watch_ok = -1;

static uintptr_t read_pointer(uintptr_t at)
{
    uintptr_t v = 0;
    return HF_API(g_mod)->read(at, &v, sizeof v) == 0 ? v : 0;
}

static int profile_weapons(uint32_t out[3])
{
    uintptr_t profile = g_game_base ? read_pointer(g_game_base + LP_PROFILE) : 0;
    return profile && HF_API(g_mod)->read(profile + 0x40, out, 12) == 0;
}

static int loadout_screen_open(void)
{
    uintptr_t ui = read_pointer(g_game_base + LP_UI), menu = read_pointer(g_game_base + LP_MENU);
    uint32_t presenter = 0, top = 0;
    return (ui && HF_API(g_mod)->read(ui + 0x4294, &presenter, 4) == 0 && presenter == 14) ||
           (menu && HF_API(g_mod)->read(menu, &top, 4) == 0 && top == 11);
}

/* ---- weapons left out of the armory ------------------------------------------------------------------------------- */

/* Two weapons the game's data holds that HellForge does not fully support yet are left out of the Armory's lists, so the
 * pack does not show them: the P-41 Ombudsman (an unreleased revolver) and an unlabelled secondary (entity 2EC9CD598E31930F:
 * no name, no level). Each is only taken out of the armory object's list in memory (the object hf_global_Armory gives: per-type
 * starts at +0x1B24 and counts at +0x1B40, entries of 32 bytes with the loadout id at +0 and the type at +16); no game file or profile is
 * changed. HellForge fills that list again when it rebuilds it, so this runs again after each build of the armory (a hook on the builder,
 * game.dll+0x9F1CC0, notes it), after each armory commit and when the mission equipment screen closes: at the first ship tick, and then every half
 * second only until the profile is known and no loadout screen is open. A weapon the profile has equipped (or the last armory commit left equipped) stays in the list until another one is. */
/* HIDE_BEGIN */
#define AH_TYPES 7
#define AH_MAX_END 4096u        /* an entry number past this is not a list of an armory */
#define AH_MAX_COUNT 512u

/* Takes the entries whose loadout id is in hide[] out of one type's list, ent[0..*count), moving the later entries up one place and
 * emptying the place the last one held; an id in held[] stays. Returns how many were taken out (their ids go to gone[], as far as it holds),
 * or -1, with nothing changed, when an entry of the list is not of that type. *kept counts the hidden weapons that stayed for being held. */
static int ah_filter(uint8_t* ent, uint32_t* count, uint32_t type, const uint32_t* hide, int hide_n, const uint32_t* held, int held_n,
                     uint32_t* gone, int gone_cap, int* kept)
{
    int removed = 0;
    uint32_t n = *count;
    for (uint32_t k = 0; k < n; k++)
    {
        uint32_t t;
        memcpy(&t, ent + (size_t)k * 32 + 16, 4);
        if (t != type) return -1;
    }
    for (uint32_t k = 0; k < n;)
    {
        uint32_t id;
        int hidden = 0, kept_here = 0;
        memcpy(&id, ent + (size_t)k * 32, 4);
        for (int h = 0; h < hide_n; h++) if (hide[h] == id) hidden = 1;
        for (int h = 0; h < held_n && hidden; h++) if (held[h] == id) kept_here = 1;
        if (!hidden || kept_here)
        {
            if (kept_here && kept) (*kept)++;
            k++;
            continue;
        }
        if (removed < gone_cap) gone[removed] = id;
        memmove(ent + (size_t)k * 32, ent + (size_t)(k + 1) * 32, (size_t)(n - k - 1) * 32);
        memset(ent + (size_t)(n - 1) * 32, 0, 32);
        n--;
        removed++;
    }
    *count = n;
    return removed;
}
/* HIDE_END */

static const uint32_t kHiddenWeapons[] = {0xC9F609BAu /* P-41 Ombudsman */, 0xB6AD8730u /* unlabelled secondary */};

/* One pass over the armory's lists. Returns 1 when it is done (also when the lists are not as expected: that is logged once and nothing is changed),
 * 0 when it could not run yet (a loadout screen is open, the profile or the armory is not readable): the caller asks again. */
static int hide_pass(HfMod* mod)
{
    static int lines, bad_logged, held_logged[2], total;
    const HfApi* api = HF_API(mod);
    uint32_t held[4], starts[AH_TYPES], counts[AH_TYPES], pw[3];
    uint8_t* armory;
    if (loadout_screen_open() || !g_game_base) return 0;
    armory = (uint8_t*)hf_global_Armory(mod);
    if (!armory) return 0;
    if (!profile_weapons(pw)) return 0;   /* what is equipped is not known: nothing is taken out */
    held[0] = pw[0]; held[1] = pw[1]; held[2] = pw[2]; held[3] = g_equipped_secondary;
    if (api->read((uintptr_t)armory + 0x1B24, starts, sizeof starts) != 0 || api->read((uintptr_t)armory + 0x1B40, counts, sizeof counts) != 0) return 0;
    for (uint32_t t = 0; t < AH_TYPES; t++)
    {
        static uint8_t buffer[AH_MAX_COUNT * 32];
        uint32_t n = counts[t], before = counts[t];
        int kept = 0, removed;
        uint32_t gone[8];
        if (!n) continue;
        if (n > AH_MAX_COUNT || starts[t] > AH_MAX_END || starts[t] + n > AH_MAX_END)
        {
            if (!bad_logged) { bad_logged = 1; LOG("hide: the armory's list of type %u is not as expected (start %u, %u entries): nothing is left out", t, starts[t], n); }
            return 1;
        }
        if (api->read((uintptr_t)armory + (size_t)starts[t] * 32, buffer, (size_t)n * 32) != 0) return 0;
        removed = ah_filter(buffer, &n, t, kHiddenWeapons, (int)(sizeof kHiddenWeapons / sizeof kHiddenWeapons[0]), held, 4, gone, 8, &kept);
        if (removed < 0)
        {
            if (!bad_logged) { bad_logged = 1; LOG("hide: an entry of the armory's type %u list is not of that type: nothing is left out", t); }
            return 1;
        }
        for (int h = 0; h < 2; h++)
            if (kept && !held_logged[h] && (held[1] == kHiddenWeapons[h] || held[3] == kHiddenWeapons[h] || held[0] == kHiddenWeapons[h]))
            {
                held_logged[h] = 1;
                LOG("hide: weapon %08X is equipped, so it stays in the list until another weapon is", kHiddenWeapons[h]);
            }
        if (removed == 0) continue;
        /* the entries first, the count last: a reader never sees a count past the entries it has */
        if (api->write((uintptr_t)armory + (size_t)starts[t] * 32, buffer, (size_t)before * 32) != 0 ||
            api->write((uintptr_t)armory + 0x1B40 + (size_t)t * 4, &n, 4) != 0)
        {
            LOG("hide: the armory's type %u list could not be written: nothing is left out", t);
            return 1;
        }
        total += removed;
        for (int r = 0; r < removed && r < 8 && lines < 12; r++)
        {
            lines++;
            LOG("hide: weapon %08X taken out of the armory's type %u list (%u entries left)", gone[r], t, n);
        }
    }
    (void)total;
    return 1;
}

/* HellForge's builder (the next in the chain) fills the list first. The filter runs at the next game-thread tick, not here. */
static void BuildArmoryDetour(void* list)
{
    g_next_armory(list);
    InterlockedExchange(&g_hide_pending, 1);
    if (g_hide_builds++ < 8) LOG("hide: the armory was built (build %d): its lists are checked at the next ship tick", g_hide_builds);
}

static void hide_tick(HfMod* mod, float dt)
{
    static float wait;
    static int polling_said;
    int event_driven = g_next_armory != NULL;
    if (event_driven)
    {
        if (!g_hide_pending) { wait = 0.5f; return; }              /* nothing to do: the first pass after an event is not delayed */
    }
    else if (!polling_said) { polling_said = 1; LOG("hide: no hook on the armory builder: the armory's lists are checked every half second"); }
    wait += dt;
    if (wait < 0.5f) return;
    wait = 0;
    if (event_driven) InterlockedExchange(&g_hide_pending, 0);      /* before the pass: a build during it sets it again */
    if (!hide_pass(mod) && event_driven) InterlockedExchange(&g_hide_pending, 1);
}

/* Which screen is open: the presenter number of the UI object and the top number of the menu object, logged when either
 * changes (every frame), to learn the values of the mission-prep screen that Enter Hellpod opens. */
static void watch_screens(void)
{
    static uint32_t last_presenter = 0xFFFFFFFFu, last_top = 0xFFFFFFFFu;
    static int lines;
    uintptr_t ui = read_pointer(g_game_base + LP_UI), menu = read_pointer(g_game_base + LP_MENU);
    uint32_t presenter = 0xFFFFFFFEu, top = 0xFFFFFFFEu;
    if (ui) HF_API(g_mod)->read(ui + 0x4294, &presenter, 4);
    if (menu) HF_API(g_mod)->read(menu, &top, 4);
    if ((presenter != last_presenter || top != last_top) && lines < 120)
    {
        lines++;
        DLOG("screen: presenter %u, menu top %u (was %u, %u)", presenter, top, last_presenter, last_top);
    }
    xb_on_screen(presenter, last_presenter);
    last_presenter = presenter;
    last_top = top;
    if (g_presenter == 14 && presenter != 14) g_screen = 0;
    g_presenter = presenter;
}

/* ==== LE BEGIN: a weapon's whole entry in the lineup ==============================================================================
 * An entry is 0x60 bytes: +0 the item id, +4 ten slot numbers (-1: unused), +0x2C the ten attachment ids, +0x54 three more words. When the game
 * leaves a secondary in the primary place, the whole entry is the secondary's. Putting back only the id left the primary with the secondary's
 * attachments: the mission started with them, and on the return to the ship the primary's own attachment packages were unloaded before the ship
 * was built (the purple question mark in place of the Sweeper's half choke). So the whole entry is replaced, with what the game's own lookup
 * gives for the primary: game.dll+0x1036740(customizations, out, item id), which the game's loadout setter (game.dll+0x13656F0) uses too. */
#define LE_SIZE        0x60u
#define LE_SLOTS       10
#define LE_LOOKUP_RVA  0x1036740u
#define LE_LOOKUP_SIG  "66 0F 6F 05 ?? ?? ?? ?? 33 C0 0F 57 C9 4C 8B D1 0F 11 42 04 0F 11 42 14 66 0F D6 42 24"
#define LE_CUSTOM_SLOT 0x347CEF8u    /* read64(game.dll + this) + LE_CUSTOM_OFF = the saved customizations: 0x200 records of 0x94 bytes, the item id first */
#define LE_CUSTOM_OFF  0x178A4ECu
#define LE_RECORDS     0x200u
#define LE_RECORD      0x94u
#define LE_PLAYERS     0x347CE50u    /* read64(game.dll + this) = the players' loadouts: 0x1690 bytes each, the primary's entry at +0xA28 (only read, for the log) */
typedef void* (*LeLookupFn)(uintptr_t customizations, void* out, uint32_t item);
#ifndef LE_CALL_LOOKUP
#define LE_CALL_LOOKUP(c, out, item) ((LeLookupFn)(g_game_base + LE_LOOKUP_RVA))((c), (out), (item))
#endif
typedef struct { uint32_t id, slot[LE_SLOTS], item[LE_SLOTS], more[3]; } LineupEntry;
_Static_assert(sizeof(LineupEntry) == LE_SIZE, "a lineup entry is 0x60 bytes");

static void le_text(const LineupEntry* e, char* out, size_t size)
{
    size_t n = (size_t)snprintf(out, size, "%08X [", e->id);
    for (int i = 0; i < LE_SLOTS && n + 16 < size; i++)
        if (e->slot[i] != 0xFFFFFFFFu) n += (size_t)snprintf(out + n, size - n, " %u:%08X", e->slot[i], e->item[i]);
    if (n + 3 < size) snprintf(out + n, size - n, " ]");
}

static void le_log(const char* what, uintptr_t at)
{
    LineupEntry e;
    char text[260];
    if (HF_API(g_mod)->read(at, &e, sizeof e) != 0) { LOG("lineup entry: %s: could not be read", what); return; }
    le_text(&e, text, sizeof text);
    LOG("lineup entry: %s: %s", what, text);
}

/* the primary's entry as the game would write it. 0: not possible (the code is not the reviewed one, or the weapon has no saved customization) */
static int le_build(uint32_t item, LineupEntry* out)
{
    const HfApi* api = HF_API(g_mod);
    uintptr_t base = read_pointer(g_game_base + LE_CUSTOM_SLOT), table;
    uint32_t id = 0, i;
    if (!base || !item) return 0;
    table = base + LE_CUSTOM_OFF;
    if (!api->code_matches(g_game_base + LE_LOOKUP_RVA, LE_LOOKUP_SIG)) return 0;
    for (i = 0; i < LE_RECORDS; i++)
    {
        if (api->read(table + (uintptr_t)i * LE_RECORD, &id, 4) != 0) return 0;   /* the lookup reads the same records: all of them have to be readable */
        if (id == item) break;
    }
    if (i == LE_RECORDS) return 0;
    memset(out, 0, sizeof *out);
    LE_CALL_LOOKUP(table, out, item);
    return out->id == item;
}

/* 2: the whole entry was replaced; 1: only its id (as before 0.9.2's repair); 0: nothing */
static int le_repair(uintptr_t at, uint32_t item)
{
    const HfApi* api = HF_API(g_mod);
    LineupEntry good, now;
    le_log("the primary place before the repair", at);
    if (le_build(item, &good) && api->write(at, &good, sizeof good) == 0 &&
        api->read(at, &now, sizeof now) == 0 && memcmp(&now, &good, sizeof good) == 0)
    {
        le_log("the primary place after the repair", at);
        return 2;
    }
    if (api->write(at, &item, 4) != 0) return 0;
    LOG("lineup entry: only the id of %08X could be put back: its attachments may be the secondary's", item);
    return 1;
}

/* the local player's entry in the game's own loadouts, for the log only */
static void le_log_player(const char* when)
{
    const HfApi* api = HF_API(g_mod);
    uintptr_t players = read_pointer(g_game_base + LE_PLAYERS);
    uint32_t count = 0;
    char what[96];
    if (!players || api->read(players + 0x2D200u, &count, 4) != 0 || count != 1) return;   /* solo: one player */
    snprintf(what, sizeof what, "the game's loadout, primary (%s)", when);
    le_log(what, players + 0xA28u);
}
/* ==== LE END ================================================================================================================= */

static int fix_screen(uintptr_t screen, const char* when)
{
    static uint32_t last[4];
    static int lines;
    uint32_t index = 99, p = 0, sec = 0, t = 0, pw[3];
    uintptr_t rec;
    CategoryFn category = (CategoryFn)(g_game_base + AT_CATEGORY);
    if (HF_API(g_mod)->read(screen + 0x27D0, &index, 4) != 0 || index > 3) return 0;
    rec = screen + (uintptr_t)index * 0x9F0u;
    if (HF_API(g_mod)->read(rec + 0x10, &p, 4) || HF_API(g_mod)->read(rec + 0x70, &sec, 4) || HF_API(g_mod)->read(rec + 0xD0, &t, 4)) return 0;
    if (p != last[0] || sec != last[1] || t != last[2] || index != last[3])
    {
        if (lines < 30) { lines++; LOG("screen lineup (%s) record %u: primary %08X, secondary %08X, throwable %08X", when, index, p, sec, t); }
        last[0] = p; last[1] = sec; last[2] = t; last[3] = index;
    }
    if (!p || category(p) != 3 || !t || category(t) != 4) return 0;
    if (!profile_weapons(pw) || !pw[0] || category(pw[0]) != 1) return 0;
    le_log_player("before the repair");
    int whole = le_repair(rec + 0x10, pw[0]);
    if (!whole) return 0;
    LOG("screen lineup (%s): the secondary %08X in the primary place is replaced by the primary %08X%s", when, p, pw[0], whole == 2 ? ", with its own attachments" : " (the id only)");
    return 1;
}

static void ScreenTickDetour(uintptr_t screen)
{
    static int shown;
    if (g_presenter == 14 && screen != g_screen)
    {
        if (shown < 8) { shown++; DLOG("mission equipment screen found at %p (reset routine)", (void*)screen); }
        g_screen = screen;
        fix_screen(screen, "found");
    }
    g_next_tick(screen);
}

static uintptr_t ScreenFindDetour(uintptr_t screen, uintptr_t id)
{
    static int shown;
    if (g_presenter == 14 && screen != g_screen)
    {
        if (shown < 6) { shown++; DLOG("mission equipment screen found at %p (player lookup)", (void*)screen); }
        g_screen = screen;
        fix_screen(screen, "found");
    }
    return g_next_find(screen, id);
}

static void ScreenExitDetour(uintptr_t screen)
{
    g_screen = screen;
    fix_screen(screen, "closing");
    {
        uint32_t index = 99;
        if (HF_API(g_mod)->read(screen + 0x27D0, &index, 4) == 0 && index < 4) le_log("the primary place as the screen closes", screen + (uintptr_t)index * 0x9F0u + 0x10);
    }
    le_log_player("as the screen closes");
    g_next_exit(screen);
    loadout_changed();
}

static void watch_loadout(HfMod* mod, float dt)
{
    static int lines, repairs, said_off;
    static float retry;
    if (g_game_base) watch_screens();
    if (g_game_base && g_screen && g_presenter == 14) fix_screen(g_screen, "open");
    if (!g_profile_dirty || !g_game_base) return;
    retry += dt;
    if (retry < 0.25f) return;                                     /* a pass that could not run yet (the profile is not loaded) asks again 4 times a second */
    retry = 0;
    if (g_watch_ok < 0)
        g_watch_ok = HF_API(mod)->code_matches(g_game_base + 0x1751350u,
            "48 89 5C 24 08 57 48 83 EC 20 8B 01 48 8B F9 48 8B 1D ?? ?? ?? ?? 33 D2 41 B8 00 01 00 00 89 43 40 8B 41 60 89 43 44 8B 81 C0 00 00 00 89 43 48") &&
            HF_API(mod)->code_matches(g_game_base + LP_PUSH, "B8 18 14 00 00 E8 ?? ?? ?? ?? 48 2B E0 4C 8B 0D ?? ?? ?? ?? 33 C0 45 8B 81 00 D2 02 00");
    if (!g_watch_ok)
    {
        InterlockedExchange(&g_profile_dirty, 0);
        if (!said_off) { said_off = 1; LOG("loadout: the profile's loadout code is not the reviewed one: it is not checked"); }
        return;
    }
    uint32_t w[3];
    InterlockedExchange(&g_profile_dirty, 0);                      /* before the pass: an event during it sets it again */
    if (!profile_weapons(w)) { InterlockedExchange(&g_profile_dirty, 1); return; }
    if (memcmp(w, g_profile_seen, sizeof w) != 0 && lines < 60)
    {
        lines++;
        LOG("profile loadout: primary %08X, secondary %08X, throwable %08X", w[0], w[1], w[2]);
    }
    memcpy(g_profile_seen, w, sizeof w);
    CategoryFn category = (CategoryFn)(g_game_base + AT_CATEGORY);
    if (w[0] && category(w[0]) == 1) { g_last_primary = w[0]; return; }
    if (!w[0] || category(w[0]) != 3 || repairs >= 20) return;
    if (loadout_screen_open()) { InterlockedExchange(&g_profile_dirty, 1); return; }   /* the screen closes: asked again */
    {
        uint32_t fix = g_last_primary ? g_last_primary : LP_DEFAULT_PRIMARY;
        uintptr_t profile = read_pointer(g_game_base + LP_PROFILE);
        if (!profile || HF_API(mod)->write(profile + 0x40, &fix, 4) != 0) { LOG("loadout: a secondary (%08X) is in the primary place; it could not be put back", w[0]); repairs = 20; return; }
        repairs++;
        LOG("loadout: a secondary (%08X) was in the primary place; the primary is put back to %08X and the loadout pushed", w[0], fix);
        ((void (*)(void))(g_game_base + LP_PUSH))();
    }
}

/* ---- the mission report names the secondary's package too ------------------------------------------------------------ */

/* The game builds a mission report in the function at game.dll+11E9680. For each player it writes "progressedPackages"
 * with one entry: the package of the weapon whose id is the first of the player's loadout ids (the primary). The backend
 * pays XP only to packages named there. This puts a short piece of code (a cave) right after that entry is written: it
 * calls extra_packages, which looks through the player's loadout ids for a weapon of kNewPackages and adds its package
 * as the next entry, the same way the game writes the first one. Only game.dll's own report-writing calls are used. */
#define RVA_REPORT_AFTER_ENTRY 0x11E9D4Du
#define RVA_REPORT_GLOBAL 0x3326308u     /* the game's serializer object */
#define RVA_REPORT_NEXT_NAME 0x2265B68u  /* the text the instructions I replace point at */
#define RVA_NAME_ID32 0x225FF34u
#define RVA_NAME_PROGRESSED 0x2265B78u   /* the text "progressedPackages" the game names the list with (report function +0x5C7) */
#define RVA_NAME_FACTOR 0x226104Cu
typedef void* (*ReportGet)(void* obj, const void* name);
typedef void* (*ReportElem)(void* array, uint32_t index);
typedef void (*ReportU32)(void* obj, const void* name, uint32_t value);

static void log_held_units(HfMod* mod, unsigned long long resource);   /* 0.22.4 */
static void weapon_held(HfMod* mod, const HfWeaponEvent* event, void* user)
{
    static int outside;
    (void)user;
    log_held_units(mod, (unsigned long long)event->resource);
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0] && n < 32; n++)
        if (event->resource == kNewPackages[n].entity)
        {
            static int primaries;
            if (kNewPackages[n].primary)   /* the pack's own primaries are never the secondary (XP fix) */
            {
                if (primaries++ < 6) HF_API(mod)->log(mod, "weapon %u held (a primary of the pack): not a secondary, not counted", kNewPackages[n].weapon);
                continue;
            }
            /* XP fix: only a weapon held while the game is in the mission is marked. The mark used to be set in any
             * state, and the armory's preview of a weapon in the ship (the SOCOM at 17:10:56, five minutes before the mission)
             * stayed set through the mission, so a weapon that was only looked at was reported. */
            uint32_t state = HF_API(mod)->game_state(mod);
            if (state != HF_STATE_MISSION)
            {
                if (outside++ < 6) HF_API(mod)->log(mod, "weapon %u held outside a mission (game state %u): not counted", kNewPackages[n].weapon, state);
                continue;
            }
            if (!g_drawn[n]) HF_API(mod)->log(mod, "weapon %u held in the mission (selection %u): noted, for a report whose loadout is not known", kNewPackages[n].weapon, event->selection);
            g_drawn[n] = ++g_draw_seq;
        }
}

/* The game's state changes are logged (the first 24), nothing more: the sweep of loadout objects that used to run on
 * entering a mission read memory the game was freeing, and crashed it (0.20.17, at the 3 -> 6 change). */
static void state_changed(HfMod* mod, const HfStateEvent* event, void* user)
{
    static int shown;
    (void)user;
    if (shown < 24) { shown++; HF_API(mod)->log(mod, "game state %u -> %u", event->from, event->to); }
}

static void mission_started(HfMod* mod, const HfStateEvent* event, void* user)
{
    (void)event; (void)user;
    memset(g_drawn, 0, sizeof g_drawn);
    g_draw_seq = 0;
    HF_API(mod)->log(mod, "mission started: the held-weapon marks are cleared");
    xb_on_mission(mod, 0);
}

static void mission_ended(HfMod* mod, const HfStateEvent* event, void* user)
{
    (void)event; (void)user;
    memset(g_drawn, 0, sizeof g_drawn);
    g_draw_seq = 0;
    HF_API(mod)->log(mod, "mission over: the held-weapon marks are cleared");
    xb_on_mission(mod, 1);
}

/* The game adds the primary's package to the report only when the primary's weapon data names one (the dword at +0x12FC of
 * what game.dll+0x50ED80 returns for the weapon's table entry). This is the same look-up, and returns that package (0: the
 * weapon is not in the table, has no data, names none, or the table could not be read). */
static uint32_t primary_package(uint32_t id)
{
    uintptr_t table = read_pointer(g_game_base + 0x33269E8u);
    uint32_t count = 0, start = 0, link = 0;
    if (!table || !id) return 0;
    if (HF_API(g_mod)->read(table + 0x1B44u, &count, 4) != 0 || HF_API(g_mod)->read(table + 0x1B28u, &start, 4) != 0) return 0;
    for (uint32_t i = 0; i < count; i++)
    {
        uintptr_t entry = table + ((uintptr_t)start + i) * 32u;
        uint32_t entry_id = 0;
        uint64_t key = 0;
        uintptr_t data;
        if (HF_API(g_mod)->read(entry, &entry_id, 4) != 0) return 0;
        if (entry_id != id) continue;
        if (HF_API(g_mod)->read(entry + 8, &key, 8) != 0) return 0;
        data = ((uintptr_t (*)(uint64_t))(g_game_base + 0x50ED80u))(key);
        if (!data || HF_API(g_mod)->read(data + 0x12FCu, &link, 4) != 0) return 0;
        return link;
    }
    return 0;
}

/* XP fix. Which weapons the report pays, and how they are written:
 *  - the list is asked for by name, as the game does it (report function +0x5C7: the serializer's member getter, v+0x150,
 *    called with the player and the text "progressedPackages"), because r11, which the cave used to pass, is the list only
 *    until the game's own calls overwrite it;
 *  - the primary (the first loadout id) is always paid: its package, read as the game reads it, is written at position 0 (the
 *    same values when the game wrote it, the entry itself when it did not); a primary of kNewPackages is paid with its own
 *    package. A report that had nothing at position 0 and got an entry at position 1 was sent as progressedPackages:
 *    [[null, {secondary}]] (the CE-96 with the SOCOM: neither was paid; the backend reads only the objects directly in the
 *    list);
 *  - exactly one secondary is paid to each player: the one EQUIPPED, from that player's own loadout in the game's loadout records
 *    (report_loadout below), whether it was drawn or not. Its id is looked up in kNewPackages, which names the weapon's own XP
 *    package. A secondary that is not in kNewPackages has no package, and nothing is paid for it. Only when the record cannot be read or
 *    names no secondary is the weapon held last (g_drawn) taken instead, and only for the local player: a joiner is never
 *    given the host's. A primary swapped to in the mission is not paid (only the loadout's primary is). */

/* The game's loadout records: LE_PLAYERS -> 0x1690 bytes a player (their count at +0x2D200), the player's id first, then two loadouts of the
 * same shape: at +0x38 the current one, which the report's own primary comes from (game.dll+0x1361F40, called by the gatherer at 0x62F013), and at
 * +0xA28 the copy whose packages are loaded (only logged here). The primary is a loadout's first dword, the secondary at +0x60, the throwable at +0xC0.
 * The report names a player by the 64-bit id 12 bytes before the loadout ids the cave is handed; it is the id in the record. */
#define RL_COUNT   0x2D200u
#define RL_RECORD  0x1690u
#define RL_CURRENT 0x38u
#define RL_LOADED  0xA28u
#define RL_ENTRY   0x60u
#define RL_MAX     32u
#define RL_PEERS   0x347CEF0u     /* read64(game.dll + this) + RL_SELF = the local player's own id */
#define RL_SELF    0xB398u

typedef struct { uint64_t player; int self, found; uint32_t records, now[3], loaded[3]; } ReportLoadout;

static void report_loadout(const uint32_t* ids, ReportLoadout* out)
{
    const HfApi* api = HF_API(g_mod);
    uintptr_t records = read_pointer(g_game_base + LE_PLAYERS), peers = read_pointer(g_game_base + RL_PEERS);
    uint64_t self = 0;
    memset(out, 0, sizeof *out);
    if (api->read((uintptr_t)ids - 12u, &out->player, 8) != 0) out->player = 0;
    if (records && api->read(records + RL_COUNT, &out->records, 4) != 0) out->records = 0;
    if (peers && api->read(peers + RL_SELF, &self, 8) != 0) self = 0;
    out->self = self ? self == out->player : out->records == 1;   /* alone: the one player there is */
    if (!records || !out->player) return;
    for (uint32_t r = 0; r < out->records && r < RL_MAX; r++)
    {
        uintptr_t at = records + (uintptr_t)r * RL_RECORD;
        uint64_t owner = 0;
        uint32_t now[3], loaded[3] = {0, 0, 0};
        int ok = 1;
        if (api->read(at, &owner, 8) != 0 || owner != out->player) continue;
        for (uint32_t w = 0; w < 3; w++)
        {
            if (api->read(at + RL_CURRENT + (uintptr_t)w * RL_ENTRY, &now[w], 4) != 0) ok = 0;
            if (api->read(at + RL_LOADED + (uintptr_t)w * RL_ENTRY, &loaded[w], 4) != 0) loaded[w] = 0;
        }
        if (!ok) return;
        memcpy(out->now, now, sizeof now);
        memcpy(out->loaded, loaded, sizeof loaded);
        out->found = 1;
        return;
    }
}

/* the secondary of kNewPackages with this id, or -1 */
static int report_secondary(uint32_t weapon)
{
    for (size_t n = 0; weapon && n < sizeof kNewPackages / sizeof kNewPackages[0]; n++)
        if (!kNewPackages[n].primary && kNewPackages[n].weapon == weapon) return (int)n;
    return -1;
}

static void extra_packages(void* player, void* array, const uint32_t* ids)
{
    static int logged;
    void** global = *(void***)(g_game_base + RVA_REPORT_GLOBAL);
    if (!global || !player || !array) return;
    uint8_t* v = *(uint8_t**)((uint8_t*)global + 0x128);
    if (!v) return;
    ReportGet get = *(ReportGet*)(v + 0x150);
    ReportElem elem = *(ReportElem*)(v + 0x158);
    ReportU32 set_u32 = *(ReportU32*)(v + 0xF8);
    if (!get || !elem || !set_u32) return;
    void* list = get(player, (const void*)(g_game_base + RVA_NAME_PROGRESSED));
    if (!list) { LOG("mission report: the game gave no progressedPackages list: nothing added"); return; }
    uint32_t primary = primary_package(ids[0]);
    const char* primary_from = "the game's data";
    /* a primary of kNewPackages is paid with its own package even when the game's data names one: the PLAS-39's names
     * 1287007738, a package that no level table defines, so its XP was dropped */
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0]; n++)
        if (ids[0] && kNewPackages[n].weapon == ids[0] && (kNewPackages[n].primary || !primary)) { primary = kNewPackages[n].package; primary_from = "the pack's own package"; break; }
    /* the weapon of kNewPackages (not the primary) the local Helldiver held last in this mission */
    int held = -1;
    uint32_t best = 0;
    for (size_t n = 0; n < sizeof kNewPackages / sizeof kNewPackages[0] && n < 32; n++)
        if (g_drawn[n] > best && !kNewPackages[n].primary && kNewPackages[n].weapon != ids[0] && kNewPackages[n].package != primary) { best = g_drawn[n]; held = (int)n; }
    /* the secondary: the one this player had equipped */
    ReportLoadout own;
    const char* why;
    int pick;
    report_loadout(ids, &own);
    if (own.found && own.now[1])
    {
        pick = report_secondary(own.now[1]);
        why = pick >= 0 ? "equipped" : "the equipped one has no XP profile of this mod";
        if (pick >= 0 && kNewPackages[pick].package == primary) { pick = -1; why = "it is the primary's own"; }
    }
    else if (own.self) { pick = held; why = held >= 0 ? "their loadout is not known: the one held last" : "their loadout is not known, and none was held"; }
    else { pick = -1; why = "their loadout is not known"; }
    LOG("mission report: player ...%05u (%s), their own loadout (%s, %u record(s)): primary %08X, secondary %08X, throwable %08X; the loaded copy: %08X, %08X, %08X; the report's primary %08X%s",
        (unsigned)(own.player % 100000u), own.self ? "this PC" : "another player", own.found ? "found" : "NOT FOUND", own.records, own.now[0], own.now[1], own.now[2],
        own.loaded[0], own.loaded[1], own.loaded[2], ids[0], own.found && own.now[0] != ids[0] ? " (NOT the loadout's)" : "");
    LOG("mission report: the secondary paid: %08X (XP profile %08X): %s%s%08X%s", pick >= 0 ? kNewPackages[pick].weapon : 0u, pick >= 0 ? kNewPackages[pick].package : 0u, why,
        own.self ? "; held last in the mission on this PC: " : "; (this PC's held one, not used: ", held >= 0 ? kNewPackages[held].weapon : 0u,
        !own.self ? ")" : held < 0 ? " (none)" : pick >= 0 && held == pick ? " (the same)" : " (NOT the same)");
    uint32_t next = 0;
    int first = logged < 3;
    if (first)
    {
        logged++;
        LOG("mission report: the primary in the record %08X (its package: %u, from %s); the secondary of the last armory commit: %08X",
            ids[0], primary, primary ? primary_from : "none", g_equipped_secondary);
        LOG("mission report: the list the cave was handed (%p) %s the game's progressedPackages list (%p)", array, array == list ? "is" : "is not", list);
    }
    if (primary)
    {
        void* e = elem(list, 0);
        if (!e) return;
        set_u32(e, (const void*)(g_game_base + RVA_NAME_ID32), primary);
        set_u32(e, (const void*)(g_game_base + RVA_NAME_FACTOR), 1);
        next = 1;
        LOG("mission report: the primary's package %u is entered at position 0", primary);
    }
    if (pick >= 0)
    {
        void* e = elem(list, next);
        if (!e) return;
        set_u32(e, (const void*)(g_game_base + RVA_NAME_ID32), kNewPackages[pick].package);
        set_u32(e, (const void*)(g_game_base + RVA_NAME_FACTOR), 1);
        LOG("mission report: weapon %u's package %u added to the report at position %u (this player's secondary)",
            kNewPackages[pick].weapon, kNewPackages[pick].package, next);
    }
}

static int install_report_cave(HfMod* mod)
{
#ifdef _WIN32
    if (!HF_API(mod)->code_matches(g_game_base + RVA_REPORT_AFTER_ENTRY, "48 8B 05 B4 C5 13 02 48 8D 15 0D BE 07 01"))
    { LOG("mission report: the game's report code is not the one expected: the secondary's XP is not reported"); return 0; }
    char text[19] = {0};
    if (HF_API(mod)->read(g_game_base + RVA_NAME_PROGRESSED, text, sizeof text) != 0 || memcmp(text, "progressedPackages", 19) != 0)
    { LOG("mission report: the text \"progressedPackages\" is not where expected: the secondary's XP is not reported"); return 0; }
    if (!HF_API(mod)->code_matches(g_game_base + 0x11E9680u, "48 89 5C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 81 EC 80 00 00 00") &&
        !HF_API(mod)->code_matches(g_game_base + 0x11E9680u, "48 89 5C 24 20 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 80"))
    { LOG("mission report: the report function does not start as expected: not changed"); return 0; }
    uint8_t* cave = (uint8_t*)VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!cave) { LOG("mission report: no memory for the cave"); return 0; }
    uint8_t* c = cave;
    uint64_t v;
#define B(...) do { const uint8_t b_[] = {__VA_ARGS__}; memcpy(c, b_, sizeof b_); c += sizeof b_; } while (0)
#define Q(x) do { v = (uint64_t)(x); memcpy(c, &v, 8); c += 8; } while (0)
    B(0x53);                          /* push rbx */
    B(0x48, 0x89, 0xE3);              /* mov rbx, rsp */
    B(0x48, 0x83, 0xE4, 0xF0);        /* and rsp, -16 */
    B(0x48, 0x83, 0xEC, 0x20);        /* sub rsp, 32 */
    B(0x4C, 0x89, 0xF9);              /* mov rcx, r15   (the player) */
    B(0x4C, 0x89, 0xDA);              /* mov rdx, r11   (the progressedPackages array) */
    B(0x49, 0x89, 0xF0);              /* mov r8, rsi    (the player's loadout ids) */
    B(0x48, 0xB8); Q((uintptr_t)extra_packages);  /* mov rax, extra_packages */
    B(0xFF, 0xD0);                    /* call rax */
    B(0x48, 0x89, 0xDC);              /* mov rsp, rbx */
    B(0x5B);                          /* pop rbx */
    B(0x48, 0xB8); Q(g_game_base + RVA_REPORT_GLOBAL);   /* mov rax, &global */
    B(0x48, 0x8B, 0x00);              /* mov rax, [rax]       (the instruction I replaced) */
    B(0x48, 0xBA); Q(g_game_base + RVA_REPORT_NEXT_NAME); /* mov rdx, name        (the other one) */
    B(0xFF, 0x25, 0, 0, 0, 0); Q(g_game_base + RVA_REPORT_AFTER_ENTRY + 14);  /* jmp back */
#undef B
#undef Q
    uint8_t patch[14] = {0xFF, 0x25, 0, 0, 0, 0};
    uint64_t to = (uint64_t)(uintptr_t)cave;
    memcpy(patch + 6, &to, 8);
    if (HF_API(mod)->write(g_game_base + RVA_REPORT_AFTER_ENTRY, patch, sizeof patch) != 0)
    { LOG("mission report: the code could not be changed"); return 0; }
    LOG("mission report: the secondary's package is added to the report (cave at %p)", (void*)cave);
    return 1;
#else
    (void)mod; return 0;
#endif
}

/* ---- the underbarrel slot ----------------------------------------------------------------------------------------- */

/* The armory shows a category only when the weapon's WeaponCustomization record lists its slot (1 underbarrel, 2 optics,
 * 3 paint, 4 muzzle, 5 magazine; 0 empty). The CB-9 and the Sai list no underbarrel: this adds it to the next empty entry
 * of `slots` and gives it No Underbarrel as its default, as a live edit of the weapon's own record (a record other
 * weapons share is left alone, and the log says so). */
#define SLOT_UNDERBARREL 1u
#define NO_UNDERBARREL_CARD 2898351644u
typedef struct SlotJob { HfRef entity; uint32_t slot; uint32_t default_card; } SlotJob;
/* Each job: make sure the entity's own record lists the slot, and give it a default only when the slot was missing. The
 * Redeemer already has these four; the job only reads and logs them, and adds a slot that is missing. */
static const SlotJob kSlotJobs[] = {
    {0xF49227A0630A3F7Full /* CB-9 Exploding Crossbow */, SLOT_UNDERBARREL, NO_UNDERBARREL_CARD},
    {0xC85F576D5E086147ull /* LAS-12 Sai */, SLOT_UNDERBARREL, NO_UNDERBARREL_CARD},
    {0x3575AABC5F1F9326ull /* P-19 Redeemer */, SLOT_UNDERBARREL, NO_UNDERBARREL_CARD},
    {0x3575AABC5F1F9326ull /* P-19 Redeemer */, 2u, 2003229240u},
    {0x3575AABC5F1F9326ull /* P-19 Redeemer */, 4u, 175121524u},
    {0x3575AABC5F1F9326ull /* P-19 Redeemer */, 3u, 2163992125u},   /* the paint slot, with the Default paint */
    {0x05E4E5C2DB6E44A2ull /* Peacemaker */, SLOT_UNDERBARREL, NO_UNDERBARREL_CARD},
    {0x05E4E5C2DB6E44A2ull /* Peacemaker */, 4u, 175121524u},
    {0x05E4E5C2DB6E44A2ull /* Peacemaker */, 3u, 2163992125u},
    {0x1A437158E1B8D2A1ull /* Verdict */, SLOT_UNDERBARREL, NO_UNDERBARREL_CARD},
    {0x1A437158E1B8D2A1ull /* Verdict */, 4u, 175121524u},
    {0x1A437158E1B8D2A1ull /* Verdict */, 3u, 2163992125u},
    {0x8D3D52A3B2F19402ull /* Senator */, SLOT_UNDERBARREL, NO_UNDERBARREL_CARD},
    {0x8D3D52A3B2F19402ull /* Senator */, 2u, 2003229240u},
    {0x8D3D52A3B2F19402ull /* Senator */, 3u, 2163992125u},
#if WITH_PRIMARIES
    {0x90DDC374F4E3D756ull /* M90A */, 3u, 2163992125u},   /* the paint slot, with the Default paint (0.24.1) */
    {0x90DDC374F4E3D756ull /* M90A */, 4u, 175121524u},   /* the muzzle slot, with No Muzzle (0.25.0, applied live: its layout is not in a log yet) */
    {0x4DBD74F49C8FFC13ull /* MA5C */, 4u, 175121524u},
    {0x4E310B1FE4C52B52ull /* SG-20 Halt */, 4u, 175121524u},
    {0xD323DE60855898ACull /* SG-451 Cookout */, 4u, 175121524u},
    {0x4BA41B6F9F405CC2ull /* StA-11 */, 3u, 2163992125u},   /* the paint slot, with the Default paint (0.24.1) */
    {0xBE70EE0D8D44028Eull /* M7S */, 3u, 2163992125u},   /* the paint slot, with the Default paint (0.24.1) */
    {0x30061F91AF477F5Eull /* PLAS-39 */, 3u, 2163992125u},   /* the paint slot, with the Default paint (0.24.1) */
    {0xCDF28BE026BB7D84ull /* StA-52 */, 3u, 2163992125u},   /* the paint slot, with the Default paint (0.24.1) */
    {0x4DBD74F49C8FFC13ull /* MA5C */, 3u, 2163992125u},   /* the paint slot, with the Default paint (0.24.1) */
    {0x1ABBFF60D26BA391ull /* R/40-K Hot-shot */, 3u, 2163992125u},   /* the paint slot, with the Default paint (0.24.1) */
#endif
    {0x7B06196E90154C88ull /* Dagger */, SLOT_UNDERBARREL, NO_UNDERBARREL_CARD},
    {0x7B06196E90154C88ull /* Dagger */, 2u, 2003229240u},
    {0x7B06196E90154C88ull /* Dagger */, 3u, 2163992125u},
    {0x416D053372C4E433ull /* Talon */, SLOT_UNDERBARREL, NO_UNDERBARREL_CARD},
    {0x416D053372C4E433ull /* Talon */, 2u, 1184838873u},   /* its own Pistol Reflex Sight */
    {0x416D053372C4E433ull /* Talon */, 3u, 2163992125u},
    {0x9EB160830321BFD6ull /* Ultimatum */, 2u, 3073392033u},   /* its own Reflex Sight is what it carries */
    {0x9EB160830321BFD6ull /* Ultimatum */, 3u, 2163992125u},
    {0x0B882808C6F498E8ull /* Re-Educator */, SLOT_UNDERBARREL, 3444949128u},   /* its own Laser Sight */
    {0x0B882808C6F498E8ull /* Re-Educator */, 2u, 3885038159u},   /* its own Reflex Sight Mk II */
    {0x0B882808C6F498E8ull /* Re-Educator */, 3u, 2163992125u},
#if WITH_BOLT
    {0xDBB6C961C59FADC1ull /* Bolt Pistol */, 3u, 2163992125u},
#endif
#if WITH_MORE
    {0x5473151CAC34A407ull /* LAS-23 Falchion */, 3u, 2163992125u},
    {0xAA69A60D74A3EC54ull /* PLAS-15 Loyalist */, 3u, 2163992125u},
    {0xE91F569C2AD8AF01ull /* P-34 Breacher */, 3u, 2163992125u},
    {0x52E4334E6A128CAFull /* GP-31 Grenade Pistol */, 3u, 2163992125u},
    {0x3F92BA65EF65CCA9ull /* P-72 Crisper */, 3u, 2163992125u},
    {0x2B28E17FFED05F7Cull /* SG-22 Bushwhacker */, 3u, 2163992125u},
    {0xD6B1FB05B9109353ull /* P-11 Stim Pistol */, 3u, 2163992125u},
    {0x14D5D4506056C7A4ull /* P-33 Missile Pistol */, 3u, 2163992125u},
    {0x027DEC442CC26A90ull /* P-44 Mist */, 3u, 2163992125u},
    {0x4D58C77087B774C5ull /* M6C/SOCOM Pistol */, 3u, 2163992125u},
    {0xC780BCD79547DA0Full /* P-69 Veto */, 3u, 2163992125u},
    {0xCF8934FF6567A42Dull /* P-92 Warrant */, 3u, 2163992125u},
    {0x1A437158E1B8D2A1ull /* Verdict */, 2u, 2003229240u},   /* the Redeemer's optics */
    {0x52E4334E6A128CAFull /* Grenade Pistol */, 2u, 1184838873u},   /* Pistol Reflex Sight is its free default now that No Optics is gone */
    {0x4D58C77087B774C5ull /* SOCOM */, 2u, 2003229240u},   /* needs the attach_optic joint added by the offsets in this mod's data folder */
    {0xC780BCD79547DA0Full /* Veto */, 4u, 175121524u},
    {0x027DEC442CC26A90ull /* Mist */, 4u, 175121524u},
#endif
};

static int read_u32(HfMod* mod, HfRef target, HfField field, uint32_t* out)
{
    HfLiveValue v;
    memset(&v, 0, sizeof v);
    if (!HF_API(mod)->get_live(mod, target, &field, &v)) return 0;
    *out = (uint32_t)v.now.number;
    return 1;
}

/* 0.22.4: the slot layout the mod learned. A slot added live at HF_EVENT_ENTITIES_READY comes too late for a pick saved in the profile (the
 * game reads the profile before that event), so every entry open_slot adds is also written to slot-layout.txt in the mod's folder, and the
 * next launch queues the same edits as the game loads its entities, like kSlotEdits does for the weapons whose layout is known. */
typedef struct CacheEdit { HfRef entity; int defaults; int entry; uint32_t value; } CacheEdit;
static CacheEdit g_cache[256];
static size_t g_cache_n;
static int g_cache_dirty;
static char g_cache_path[1100];
static void cache_add(HfRef entity, int defaults, int entry, uint32_t value)
{
    for (size_t i = 0; i < g_cache_n; i++)
        if (g_cache[i].entity == entity && g_cache[i].defaults == defaults && g_cache[i].entry == entry) { if (g_cache[i].value != value) { g_cache[i].value = value; g_cache_dirty = 1; } return; }
    if (g_cache_n >= sizeof g_cache / sizeof g_cache[0]) return;
    g_cache[g_cache_n].entity = entity; g_cache[g_cache_n].defaults = defaults; g_cache[g_cache_n].entry = entry; g_cache[g_cache_n].value = value;
    g_cache_n++; g_cache_dirty = 1;
}
static void cache_save(void)
{
    if (!g_cache_dirty || !g_cache_path[0]) return;
    FILE* f = fopen(g_cache_path, "w");
    if (!f) { LOG("slot layout: %s could not be written", g_cache_path); return; }
    for (size_t i = 0; i < g_cache_n; i++)
        fprintf(f, "%016llX %d %d %u\n", (unsigned long long)g_cache[i].entity, g_cache[i].defaults, g_cache[i].entry, (unsigned)g_cache[i].value);
    fclose(f);
    g_cache_dirty = 0;
    LOG("slot layout: %zu entries saved to %s (queued from the next launch on)", g_cache_n, g_cache_path);
}
static void cache_load_and_queue(const HfApi* api, HfMod* mod)
{
    const char* dir = api->mod_folder ? api->mod_folder(mod) : NULL;
    if (!dir) { LOG("slot layout: no mod folder"); return; }
    snprintf(g_cache_path, sizeof g_cache_path, "%s\\slot-layout.txt", dir);
    FILE* f = fopen(g_cache_path, "r");
    if (!f) { LOG("slot layout: no %s yet (the first launch learns it)", g_cache_path); return; }
    unsigned long long ent; int d, e; unsigned v; int queued = 0, refused = 0;
    while (fscanf(f, "%llx %d %d %u", &ent, &d, &e, &v) == 4)
    {
        cache_add((HfRef)ent, d, e, (uint32_t)v);
        HfField fld = d ? (HfField)HF_FIELD_AT(WeaponCustomization, defaults, e) : (HfField)HF_FIELD_AT(WeaponCustomization, slots, e);
        HfValue val = HF_U32(v);
        if (api->set_field(mod, (HfRef)ent, &fld, &val)) refused++; else queued++;
    }
    fclose(f);
    g_cache_dirty = 0;
    LOG("slot layout: %d edits queued from %s (%d refused)", queued, g_cache_path, refused);
}

static void open_slot(HfMod* mod, const SlotJob* job)
{
    const HfRef e = job->entity;
    const unsigned long long weapon = (unsigned long long)e;
    uint32_t slots[10];
    int first_empty = -1, has = 0;
    for (int i = 0; i < 10; i++)
    {
        HfField f = HF_FIELD_AT(WeaponCustomization, slots, i);
        if (!read_u32(mod, e, f, &slots[i])) { LOG("weapon %016llX: slots could not be read (entry %d): nothing changed", weapon, i); return; }
        if (slots[i] == job->slot) has = 1;
        if (slots[i] == 0 && first_empty < 0) first_empty = i;
    }
    DLOG("weapon %016llX: slots now %u %u %u %u %u %u %u %u %u %u", weapon, slots[0], slots[1], slots[2], slots[3], slots[4],
        slots[5], slots[6], slots[7], slots[8], slots[9]);
    uint32_t defaults[20];
    int default_at = -1, default_free = -1;
    for (int i = 0; i < 20; i++)
    {
        HfField f = HF_FIELD_AT(WeaponCustomization, defaults, i);
        if (!read_u32(mod, e, f, &defaults[i])) defaults[i] = 0xFFFFFFFFu;
    }
    for (int i = 0; i + 1 < 20; i += 2)
    {
        if (defaults[i] == job->slot) default_at = i;
        if (defaults[i] == 0 && defaults[i + 1] == 0 && default_free < 0) default_free = i;
    }
    DLOG("weapon %016llX: defaults now %u/%u %u/%u %u/%u %u/%u %u/%u", weapon, defaults[0], defaults[1], defaults[2], defaults[3],
        defaults[4], defaults[5], defaults[6], defaults[7], defaults[8], defaults[9]);
    if (has) { DLOG("weapon %016llX: slot %u is already there: nothing changed", weapon, job->slot); return; }
    if (first_empty < 0) { LOG("weapon %016llX: no empty slot entry for slot %u: nothing changed", weapon, job->slot); return; }
    {
        HfField f = HF_FIELD_AT(WeaponCustomization, slots, first_empty);
        HfValue v = HF_U32(job->slot);
        int r = HF_API(mod)->set_live(mod, e, &f, &v, 0);
        LOG("weapon %016llX: slot %u added at entry %d: %s", weapon, job->slot, first_empty,
            r ? "applied" : "refused (a record other weapons share is left alone)");
        if (!r) return;
        cache_add(e, 0, first_empty, job->slot);
    }
    if (default_at < 0 && default_free >= 0)
    {
        HfField f0 = HF_FIELD_AT(WeaponCustomization, defaults, default_free);
        HfField f1 = HF_FIELD_AT(WeaponCustomization, defaults, default_free + 1);
        HfValue v0 = HF_U32(job->slot), v1 = HF_U32(job->default_card);
        int r0 = HF_API(mod)->set_live(mod, e, &f0, &v0, 0);
        int r1 = HF_API(mod)->set_live(mod, e, &f1, &v1, 0);
        LOG("weapon %016llX: default for slot %u set: %s", weapon, job->slot, r0 && r1 ? "applied" : "refused");
        if (r0 && r1) { cache_add(e, 1, default_free, job->slot); cache_add(e, 1, default_free + 1, job->default_card); }
    }
}

/* Closes a slot: takes it out of the entity's `slots` list and moves the later entries up, so the armory no longer shows
 * that category (the weapon's default for it stays, and is what the weapon carries). */
static void close_slot(HfMod* mod, HfRef e, uint32_t slot)
{
    const unsigned long long weapon = (unsigned long long)e;
    uint32_t slots[10];
    for (int i = 0; i < 10; i++)
    {
        HfField f = HF_FIELD_AT(WeaponCustomization, slots, i);
        if (!read_u32(mod, e, f, &slots[i])) { LOG("weapon %016llX: slots could not be read: slot %u left open", weapon, slot); return; }
    }
    int at = -1;
    for (int i = 0; i < 10; i++) if (slots[i] == slot) { at = i; break; }
    if (at < 0) { LOG("weapon %016llX: slot %u is not listed: nothing to close", weapon, slot); return; }
    for (int i = at; i < 9; i++) slots[i] = slots[i + 1];
    slots[9] = 0;
    for (int i = at; i < 10; i++)
    {
        HfField f = HF_FIELD_AT(WeaponCustomization, slots, i);
        HfValue v = HF_U32(slots[i]);
        if (!HF_API(mod)->set_live(mod, e, &f, &v, 0)) { LOG("weapon %016llX: slot %u could not be closed (entry %d refused)", weapon, slot, i); return; }
    }
    LOG("weapon %016llX: slot %u closed", weapon, slot);
}

typedef struct CloseJob { HfRef entity; uint32_t slot; } CloseJob;
/* Magazines are not customizable for now: the Redeemer's magazine section is hidden (its Extended Magazine stays equipped). */
static const CloseJob kCloseJobs[] = {
    {0x3575AABC5F1F9326ull /* P-19 Redeemer */, 5u},
};

/* The Redeemer's paint slot, queued as a deferred edit when the mod starts, not applied live at HF_EVENT_ENTITIES_READY: the
 * game reads the profile's saved customizations about 4 s before that event, and with no paint slot yet on the Redeemer it
 * set the saved paint back to Default at every login (0.21.0). A deferred edit is applied as the game loads its entity data,
 * before that event. The entries are the Redeemer's own (its slots were 5 1 4 2 and its defaults 5/ 1/ 6/ 2/ before the
 * edit, as the log shows); open_slot still runs afterwards and finds slot 3 already there. */
static void queue_paint_slot(const HfApi* api, HfMod* mod)
{
    const HfRef redeemer = 0x3575AABC5F1F9326ull;
    HfField slot = HF_FIELD_AT(WeaponCustomization, slots, 4);
    HfField key = HF_FIELD_AT(WeaponCustomization, defaults, 8);
    HfField card = HF_FIELD_AT(WeaponCustomization, defaults, 9);
    HfValue three = HF_U32(3u), def = HF_U32(2163992125u);
    int a = api->set_field(mod, redeemer, &slot, &three);
    int b = api->set_field(mod, redeemer, &key, &three);
    int c = api->set_field(mod, redeemer, &card, &def);
    LOG("the Redeemer's paint slot is queued to be added as the game loads its entities: %s", !a && !b && !c ? "queued" : "refused");
}

/* Every slot this mod adds, queued as deferred edits when the mod starts (0.21.18), like the Redeemer's paint slot above: the game
 * reads the profile's saved customizations about 1.5 s before HF_EVENT_ENTITIES_READY, and a pick saved for a slot the weapon did not
 * have yet was set back to the default at every login. The entries are the ones open_slot applied live in the 0.21.18 log (this game
 * build never changes): {weapon, field (0 slots, 1 defaults), entry, value}. open_slot still runs afterwards and finds the slots
 * already there. The Bolt Pistol is not in the table: its record's layout is not in a log yet, so open_slot adds its paint slot live.
 * 0.22.6: the layout the 0.22.x launches learned into slot-layout.txt for the other secondaries (and the Talon's underbarrel slot) is baked in
 * below, so a pick on any of them survives a login from the very first launch, not only from the second. */
typedef struct SlotEdit { HfRef entity; int defaults; int entry; uint32_t value; } SlotEdit;
static const SlotEdit kSlotEdits[] = {
    {0x90DDC374F4E3D756ull, 0, 1, 3u},             /* M90A Shotgun: the paint slot (0.24.2, from the 0.24.1 log) */
    {0x90DDC374F4E3D756ull, 1, 2, 3u},
    {0x90DDC374F4E3D756ull, 1, 3, 2163992125u},
    {0xBE70EE0D8D44028Eull, 0, 1, 3u},             /* M7S SMG: the paint slot (0.24.2, from the 0.24.1 log) */
    {0xBE70EE0D8D44028Eull, 1, 2, 3u},
    {0xBE70EE0D8D44028Eull, 1, 3, 2163992125u},
    {0x4DBD74F49C8FFC13ull, 0, 1, 3u},             /* MA5C Assault Rifle: the paint slot (0.24.2, from the 0.24.1 log) */
    {0x4DBD74F49C8FFC13ull, 1, 2, 3u},
    {0x4DBD74F49C8FFC13ull, 1, 3, 2163992125u},
    {0x1ABBFF60D26BA391ull, 0, 0, 3u},             /* R/40-K Hot-shot Marksman Rifle: the paint slot (0.24.2, from the 0.24.1 log) */
    {0x1ABBFF60D26BA391ull, 1, 2, 3u},
    {0x1ABBFF60D26BA391ull, 1, 3, 2163992125u},
    {0xF49227A0630A3F7Full, 0, 2, 1u},
    {0xF49227A0630A3F7Full, 1, 4, 1u},
    {0xF49227A0630A3F7Full, 1, 5, 2898351644u},
    {0xC85F576D5E086147ull, 0, 4, 1u},
    {0xC85F576D5E086147ull, 1, 8, 1u},
    {0xC85F576D5E086147ull, 1, 9, 2898351644u},
    {0x05E4E5C2DB6E44A2ull, 0, 4, 3u},
    {0x05E4E5C2DB6E44A2ull, 1, 10, 3u},
    {0x05E4E5C2DB6E44A2ull, 1, 11, 2163992125u},
    {0x1A437158E1B8D2A1ull, 0, 4, 3u},
    {0x1A437158E1B8D2A1ull, 1, 8, 3u},
    {0x1A437158E1B8D2A1ull, 1, 9, 2163992125u},
    {0x8D3D52A3B2F19402ull, 0, 2, 2u},
    {0x8D3D52A3B2F19402ull, 1, 6, 2u},
    {0x8D3D52A3B2F19402ull, 1, 7, 2003229240u},
    {0x8D3D52A3B2F19402ull, 0, 3, 3u},
    {0x8D3D52A3B2F19402ull, 1, 8, 3u},
    {0x8D3D52A3B2F19402ull, 1, 9, 2163992125u},
    {0x7B06196E90154C88ull, 0, 2, 2u},
    {0x7B06196E90154C88ull, 0, 3, 3u},
    {0x7B06196E90154C88ull, 1, 4, 3u},
    {0x7B06196E90154C88ull, 1, 5, 2163992125u},
    {0x416D053372C4E433ull, 0, 1, 2u},
    {0x416D053372C4E433ull, 0, 2, 3u},
    {0x416D053372C4E433ull, 1, 2, 3u},
    {0x416D053372C4E433ull, 1, 3, 2163992125u},
    {0x9EB160830321BFD6ull, 0, 0, 2u},
    {0x9EB160830321BFD6ull, 1, 0, 2u},
    {0x9EB160830321BFD6ull, 1, 1, 3073392033u},
    {0x9EB160830321BFD6ull, 0, 1, 3u},
    {0x9EB160830321BFD6ull, 1, 2, 3u},
    {0x9EB160830321BFD6ull, 1, 3, 2163992125u},
    {0x0B882808C6F498E8ull, 0, 0, 1u},
    {0x0B882808C6F498E8ull, 1, 0, 1u},
    {0x0B882808C6F498E8ull, 1, 1, 3444949128u},
    {0x0B882808C6F498E8ull, 0, 1, 2u},
    {0x0B882808C6F498E8ull, 1, 2, 2u},
    {0x0B882808C6F498E8ull, 1, 3, 3885038159u},
    {0x0B882808C6F498E8ull, 0, 2, 3u},
    {0x0B882808C6F498E8ull, 1, 4, 3u},
    {0x0B882808C6F498E8ull, 1, 5, 2163992125u},
    {0xDBB6C961C59FADC1ull, 0, 4, 3u},             /* P/40-K Bolt Pistol: the paint slot (0.21.24; the values the 0.21.18 log shows applied live) */
    {0xDBB6C961C59FADC1ull, 1, 6, 3u},
    {0xDBB6C961C59FADC1ull, 1, 7, 2163992125u},
    {0x416D053372C4E433ull, 0, 3, 1u},  /* Talon (0.22.6: baked in from the learned layout) */
    {0x416D053372C4E433ull, 1, 4, 1u},
    {0x416D053372C4E433ull, 1, 5, 2898351644u},
    {0x5473151CAC34A407ull, 0, 2, 3u},  /* Falchion (0.22.6: baked in from the learned layout) */
    {0x5473151CAC34A407ull, 1, 4, 3u},
    {0x5473151CAC34A407ull, 1, 5, 2163992125u},
    {0xAA69A60D74A3EC54ull, 0, 2, 3u},  /* Loyalist (0.22.6: baked in from the learned layout) */
    {0xAA69A60D74A3EC54ull, 1, 2, 3u},
    {0xAA69A60D74A3EC54ull, 1, 3, 2163992125u},
    {0xE91F569C2AD8AF01ull, 0, 4, 3u},  /* Breacher (0.22.6: baked in from the learned layout) */
    {0xE91F569C2AD8AF01ull, 1, 8, 3u},
    {0xE91F569C2AD8AF01ull, 1, 9, 2163992125u},
    {0x52E4334E6A128CAFull, 0, 1, 3u},  /* Grenade Pistol (0.22.6: baked in from the learned layout) */
    {0x52E4334E6A128CAFull, 1, 6, 3u},
    {0x52E4334E6A128CAFull, 1, 7, 2163992125u},
    {0x3F92BA65EF65CCA9ull, 0, 1, 3u},  /* Crisper (0.22.6: baked in from the learned layout) */
    {0x3F92BA65EF65CCA9ull, 1, 0, 3u},
    {0x3F92BA65EF65CCA9ull, 1, 1, 2163992125u},
    {0x2B28E17FFED05F7Cull, 0, 0, 3u},  /* Bushwhacker (0.22.6: baked in from the learned layout) */
    {0x2B28E17FFED05F7Cull, 1, 0, 3u},
    {0x2B28E17FFED05F7Cull, 1, 1, 2163992125u},
    {0xD6B1FB05B9109353ull, 0, 0, 3u},  /* Stim Pistol (0.22.6: baked in from the learned layout) */
    {0xD6B1FB05B9109353ull, 1, 0, 3u},
    {0xD6B1FB05B9109353ull, 1, 1, 2163992125u},
    {0x14D5D4506056C7A4ull, 0, 4, 3u},  /* Missile Pistol (0.22.6: baked in from the learned layout) */
    {0x14D5D4506056C7A4ull, 1, 8, 3u},
    {0x14D5D4506056C7A4ull, 1, 9, 2163992125u},
    {0x027DEC442CC26A90ull, 0, 4, 3u},  /* Mist (0.22.6: baked in from the learned layout) */
    {0x027DEC442CC26A90ull, 1, 2, 3u},
    {0x027DEC442CC26A90ull, 1, 3, 2163992125u},
    {0x4D58C77087B774C5ull, 0, 1, 3u},  /* SOCOM (0.22.6: baked in from the learned layout) */
    {0x4D58C77087B774C5ull, 1, 2, 3u},
    {0x4D58C77087B774C5ull, 1, 3, 2163992125u},
    {0xC780BCD79547DA0Full, 0, 4, 3u},  /* Veto (0.22.6: baked in from the learned layout) */
    {0xC780BCD79547DA0Full, 1, 8, 3u},
    {0xC780BCD79547DA0Full, 1, 9, 2163992125u},
    /* The slots open_slot adds live at HF_EVENT_ENTITIES_READY (the log's "slot N added at entry 5") come too late for a pick saved in the profile: the game
     * reads the profile's saved customizations first, so with no slot yet the saved pick was set back to the weapon's default at every login. The learned
     * layout is written to slot-layout.txt in the mod's folder, which HellForge may keep read-only, so these four are queued here as well: the Redeemer's
     * optic slot, and the muzzle slot of the Peacemaker, the Verdict and the Veto. Their defaults for the slot are already in the weapons' records. */
    {0x3575AABC5F1F9326ull, 0, 5, 2u},  /* Redeemer: the optic slot */
    {0x05E4E5C2DB6E44A2ull, 0, 5, 4u},  /* Peacemaker: the muzzle slot */
    {0x1A437158E1B8D2A1ull, 0, 5, 4u},  /* Verdict: the muzzle slot */
    {0xC780BCD79547DA0Full, 0, 5, 4u},  /* Veto: the muzzle slot */
    {0xCF8934FF6567A42Dull, 0, 4, 3u},  /* Warrant (0.22.6: baked in from the learned layout) */
    {0xCF8934FF6567A42Dull, 1, 8, 3u},
    {0xCF8934FF6567A42Dull, 1, 9, 2163992125u},
    {0x52E4334E6A128CAFull, 0, 2, 2u},  /* Grenade Pistol (0.22.6: baked in from the learned layout) */
    {0x4D58C77087B774C5ull, 0, 2, 2u},  /* SOCOM (0.22.6: baked in from the learned layout) */
    {0x4D58C77087B774C5ull, 1, 4, 2u},
    {0x4D58C77087B774C5ull, 1, 5, 2003229240u},
};

static void queue_slot_edits(const HfApi* api, HfMod* mod)
{
    int refused = 0;
    for (size_t i = 0; i < sizeof kSlotEdits / sizeof kSlotEdits[0]; i++)
    {
        const SlotEdit* e = &kSlotEdits[i];
        HfField f = e->defaults ? (HfField)HF_FIELD_AT(WeaponCustomization, defaults, e->entry)
                                : (HfField)HF_FIELD_AT(WeaponCustomization, slots, e->entry);
        HfValue v = HF_U32(e->value);
        if (api->set_field(mod, e->entity, &f, &v)) { refused++; LOG("weapon %016llX: queued edit %s[%d] refused", (unsigned long long)e->entity, e->defaults ? "defaults" : "slots", e->entry); }
    }
    LOG("%zu slot edits queued for the game's entity load (%d refused)", sizeof kSlotEdits / sizeof kSlotEdits[0], refused);
}

/* Test (0.21.18): the optic unit a weapon spawns at attach_optic when no optic attachment is equipped (WeaponCustomization
 * optics_unit). The Talon showed a sight model with "No Optics"; this logs the record's value and sets it to 0 (none). */
static void clear_optics_unit(HfMod* mod, HfRef e)
{
    const unsigned long long weapon = (unsigned long long)e;
    HfField f = HF_FIELD(WeaponCustomization, optics_unit);
    HfLiveValue now;
    memset(&now, 0, sizeof now);
    if (!HF_API(mod)->get_live(mod, e, &f, &now)) { LOG("weapon %016llX: optics_unit could not be read: nothing changed", weapon); return; }
    LOG("weapon %016llX: optics_unit is %016llX", weapon, (unsigned long long)now.now.u64);
    if (now.now.u64 == 0) { LOG("weapon %016llX: optics_unit is already 0", weapon); return; }
    HfValue v = HF_U64(0);
    int r = HF_API(mod)->set_live(mod, e, &f, &v, 0);
    LOG("weapon %016llX: optics_unit set to 0: %s", weapon, r ? "applied" : "refused (a record other weapons share is left alone)");
}

/* 0.22.4: logs the units a weapon's records name (its own unit and the default magazine, muzzle and optic units), so the camo
 * work can find the models that carry the paint classes. Read only: nothing is changed. */
static int log_units(HfMod* mod, HfRef e)
{
    const unsigned long long weapon = (unsigned long long)e;
    HfField fu = HF_FIELD(Unit, unit), fm = HF_FIELD(WeaponCustomization, magazine_unit), fz = HF_FIELD(WeaponCustomization, muzzle_unit), fo = HF_FIELD(WeaponCustomization, optics_unit);
    HfLiveValue a, b, c, d;
    memset(&a, 0, sizeof a); memset(&b, 0, sizeof b); memset(&c, 0, sizeof c); memset(&d, 0, sizeof d);
    int ra = HF_API(mod)->get_live(mod, e, &fu, &a), rb = HF_API(mod)->get_live(mod, e, &fm, &b);
    int rc = HF_API(mod)->get_live(mod, e, &fz, &c), rd = HF_API(mod)->get_live(mod, e, &fo, &d);
    DLOG("units of weapon %016llX: unit %s%016llX magazine %s%016llX muzzle %s%016llX optic %s%016llX", weapon,
        ra ? "" : "(unread) ", (unsigned long long)a.now.u64, rb ? "" : "(unread) ", (unsigned long long)b.now.u64,
        rc ? "" : "(unread) ", (unsigned long long)c.now.u64, rd ? "" : "(unread) ", (unsigned long long)d.now.u64);
    return (ra != 0) + (rb != 0) + (rc != 0) + (rd != 0);
}

/* 0.22.4: the units are read when a weapon is held in a mission (the startup read of 0.22.3 found every field unread: the game's
 * tables are not loaded then). The first held weapon also logs the listed weapons once. A weapon none of whose fields could be read
 * is tried again at its next event (at most 6 times). */
static const unsigned long long kLogUnits[] = {0x3575AABC5F1F9326ull, 0x8D3D52A3B2F19402ull, 0x0B882808C6F498E8ull, 0x9EB160830321BFD6ull, 0xE91F569C2AD8AF01ull, 0x4D58C77087B774C5ull,
    0xCF8934FF6567A42Dull, 0xAA69A60D74A3EC54ull, 0xC780BCD79547DA0Full, 0x1A437158E1B8D2A1ull, 0x5473151CAC34A407ull, 0x027DEC442CC26A90ull, 0x52E4334E6A128CAFull, 0x05E4E5C2DB6E44A2ull,
    0xEA9F8304BA6BB3DEull /* LAS-55 Partisan (the Laser DMR mod's) */};
static unsigned long long g_unitsDone[64]; static int g_unitsDoneN; static int g_unitsTries[64]; static int g_unitsAll;
static void log_held_units(HfMod* mod, unsigned long long resource)
{
    if (!resource) return;
    int slot = -1;
    for (int i = 0; i < g_unitsDoneN; i++) if (g_unitsDone[i] == resource) { slot = i; break; }
    if (slot < 0) { if (g_unitsDoneN >= 64) return; slot = g_unitsDoneN++; g_unitsDone[slot] = resource; g_unitsTries[slot] = 0; }
    if (g_unitsTries[slot] < 0 || g_unitsTries[slot] >= 6) return;
    g_unitsTries[slot]++;
    int ok = log_units(mod, (HfRef)resource);
    if (ok) g_unitsTries[slot] = -1;
    if (!g_unitsAll && ok)
    {
        g_unitsAll = 1;
        for (size_t i = 0; i < sizeof kLogUnits / sizeof kLogUnits[0]; i++) log_units(mod, (HfRef)kLogUnits[i]);
    }
}

static void entities_ready(HfMod* mod, HfEvent event, void* user)
{
    (void)event; (void)user;
    g_entities_ready = 1;
    g_ce96_fixes = 0;
    g_ce96_window = CE96_WINDOW;   /* the CE-96's record is looked at for 30 s (ce96_repair) */
    g_ready_clock = 0;             /* 0.9.1: the Partisan's record is looked at once the Laser DMR mod has written it (partisan_repair), and both records are logged (records_tick) */
    g_partisan_window = PARTISAN_WINDOW;
    g_partisan_stage = 0;
    g_partisan_tries = 0;
    g_audit_next = 0;
    g_pick_state = 0;              /* 0.9.1, second try: the Partisan's saved muzzle pick is looked at once the game has the player's picks (partisan_pick) */
    g_pick_tries = 0;
    g_pick_wait = 0;
    sightliner_arm();              /* the Sightliner's mastery is cleaned (sightliner_scrub) */
    for (size_t i = 0; i < sizeof kSlotJobs / sizeof kSlotJobs[0]; i++) open_slot(mod, &kSlotJobs[i]);
    for (size_t i = 0; i < sizeof kCloseJobs / sizeof kCloseJobs[0]; i++) close_slot(mod, kCloseJobs[i].entity, kCloseJobs[i].slot);
    clear_optics_unit(mod, 0x416D053372C4E433ull /* Talon */);
    cache_save();
}

/* ==== XB BEGIN: the secondary weapon's XP bar ==================================================================================================
 * After a mission, the game shows the primary weapon's XP bar once (the weapon XP animation widget). This runs the same animation for the
 * loadout's secondary when it is one of this mod's, so its level-up is shown the way the primary's is, with the game's own sounds: the bar's
 * animation asks the game's UI sound request for each sound, in the same states and with the same keys for any weapon.
 *
 * How: the game's XP animation worker (game.dll+0x1A102D0, widget, item id) is called once with the secondary's item id, on the game thread,
 * on the ship, once for each mission end, after the primary's bar has shown and finished and the widget has stayed idle for
 * XB_GAP_MS (half a second). If the primary has no bar this mission (the widget never became active and the post-mission screens have been closed
 * for XB_NOBAR_MS), the same call is made once the widget is idle.
 *
 * The worker finds a weapon's mastery record by scanning the game's list of mastery records (game.dll+0x347CE78: +8 the array of 0x70-byte records,
 * +0x10 their count) for the record whose first dword equals the dword at +0x12FC of the weapon's armory item record. A secondary of this mod has no
 * record in that list, so for the length of that one call (a few microseconds, on the game thread) two temporary changes are made and put back right
 * after it returns, each read back:
 *   - the dword at +0x12FC of the secondary's armory item record is set to this mod's package id for the weapon (if it is not already);
 *   - the list's count is set to 1 and its array pointer to this mod's own record for the weapon (if the list has no record for that package);
 *     the count is written before the pointer on the way in and after it on the way out, so the list is a valid list at every moment.
 * Before anything is written the list is read the way the worker reads it and checked: the primary's own record is found in it (the primary's link at
 * +0x12FC against the records' first dwords); for a primary that has no record there (a weapon of a mod), the first records of the list must have the
 * layout read instead. If either check fails, nothing is written and nothing is called.
 *
 * Co-op (0.9.6): each game runs the bar for its own player only. Alone and as the host, the mission's reply has put the secondary's new XP in its row.
 * For a player who joined, the game is only told about the weapons it knows itself, so the row still holds what it held before the mission, while the
 * player's own HellForge has saved the new XP in the profile. There the row's current pair becomes its previous one and the profile's becomes its
 * current one (xb_joiner_row), which is what the reply does for a host.
 *
 * A primary of this mod (kNewPackages, primary 1): the game finds no mastery record for it either, so it shows no bar for it. This mod then runs the
 * bar twice, by the same call: for the primary first (g_xb_turn), then for the secondary. When the game does show a bar of its own, or the primary's
 * cannot be shown, only the secondary's turn is left.
 *
 * It sends no RPC and never touches the validity byte or the pending byte. Every step is in the log with the tag "XP bar:". */

#define XB_LINES_MAX    400
#define XB_ROOT_SLOT    0x346D538u   /* read64(game.dll + this) = root */
#define XB_CTRL_OFF     0x46D900u    /* controller C = root + this */
#define XB_WIDGET_OFF   0x81950u     /* widget W = C + this */
#define XB_VALID_SLOT   0x347CEE8u   /* S = read64(game.dll + this); the validity byte is S + 0x416A11 */
#define XB_VALID_OFF    0x416A11u
#define XB_WORKER_RVA   0x1A102D0u
#define XB_WORKER_SIG   "40 53 56 48 83 EC 78 48 8B 05 ?? ?? ?? ?? 8B DA"
#define XB_ITEMTAB_SLOT 0x33269E8u   /* read64(game.dll + this) = the item catalogue table: per category c (1..6) the count at +0x1B40+4c, the first entry's index at +0x1B24+4c; entries are 0x20 bytes from table + index*0x20 */
#define XB_CATEGORY_RVA 0x11E7B60u   /* item id -> category 1..6 (0: not in the table): 1 is the primaries, 3 the secondaries */
#define XB_CATEGORY_SIG "48 89 5C 24 08 48 8B 1D ?? ?? ?? ?? 41 BB 01 00 00 00"
#define XB_ITEMREC_RVA  0x50ED80u    /* entry key (the qword at entry+8) -> the armory's item record (0x1308 bytes each; the mastery link is the dword at +0x12FC) */
#define XB_ITEMREC_SIG  "48 85 C9 74 71 48 8B 05 ?? ?? ?? ?? 44 8B C1 4C 8B 90"
#define XB_ITEM_LINK    0x12FCu
#define XB_CATMGR_SLOT  0x347CE78u   /* read64(game.dll + this) = the mastery catalogue manager */
#define XB_CATMGR_ARR   0x8u         /* its array of mastery records (pointer) */
#define XB_CATMGR_CNT   0x10u        /* and their count (u32) */
#define XB_CATREC       0x70u        /* bytes of one mastery record: +0 package id, +4 row, +0x60 levels (pointer), +0x68 level count */
#define XB_CAT_MAX      4096u
#define XB_NONE         0xFFFFFFFFu
#define XB_GAP_MS       500ull       /* the widget idle for this long after the primary's bar before the secondary's bar starts */
#define XB_JOINER_MS    10000ull     /* a player who joined: the host's result can reach the profile this long after the primary's bar */
#define XB_OWN_MS       1000ull      /* the same wait for a primary of this mod: the game has no record of it, so it shows no bar (its bars start about 0.3 s after) */
#define XB_NOBAR_MS     2500ull      /* the screens closed and no bar of the primary's showed within this long: the primary has none this mission */

typedef void (*XbWorkerFn)(void* widget, uint32_t item);
typedef uint32_t (*XbCategoryFn)(uint32_t);
typedef uintptr_t (*XbItemRecFn)(uint64_t);
#ifndef XB_CALL_WORKER
#define XB_CALL_WORKER(widget, item) ((XbWorkerFn)(g_game_base + XB_WORKER_RVA))((widget), (item))
#endif
#ifndef XB_CALL_CATEGORY
#define XB_CALL_CATEGORY(id) ((XbCategoryFn)(g_game_base + XB_CATEGORY_RVA))(id)
#endif
#ifndef XB_CALL_ITEMREC
#define XB_CALL_ITEMREC(key) ((XbItemRecFn)(g_game_base + XB_ITEMREC_RVA))(key)
#endif

typedef struct { int ok; uintptr_t root; uint8_t pending, hidden, valid, defer, cflag; uint32_t state, segn, segi, w0, wa8; } XbWidget;
enum { XB_PRIMARY = 0, XB_SECONDARY = 1 };   /* also their places in the loadout */
enum { XB_OFF = 0, XB_WAIT_START, XB_WAIT_END, XB_WAIT_IDLE, XB_WATCH, XB_DONE };

static int       g_xb_lines, g_xb_phase, g_xb_mission, g_xb_attempts, g_xb_attempted[2], g_xb_marks;
static ULONGLONG g_xb_t0, g_xb_idle_since, g_xb_idle_first, g_xb_call_at, g_xb_note, g_xb_screens_at, g_xb_ended_at;
static uintptr_t g_xb_root;
static uint32_t  g_xb_item[2];         /* the primary and the secondary the mission ended with */
static int       g_xb_turn;            /* whose bar this mod runs next: XB_PRIMARY or XB_SECONDARY */
static uint32_t  g_xb_wait_ms;         /* how long after the screens closed the game's own bar is waited for */
static uint32_t  g_xb_before[32][2];   /* 0.9.6: what each secondary's row held as the mission started: its level and its XP into it */
static uint32_t  g_xb_before_ok;       /* a bit for each that could be read */

static void xb_log(HfMod* mod, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
static void xb_log(HfMod* mod, const char* fmt, ...)
{
    char body[600];
    va_list ap;
    if (g_xb_lines >= XB_LINES_MAX) return;
    va_start(ap, fmt);
    vsnprintf(body, sizeof body, fmt, ap);
    va_end(ap);
    g_xb_lines++;
    HF_API(mod)->log(mod, "XP bar: %s", body);
    if (g_xb_lines == XB_LINES_MAX) HF_API(mod)->log(mod, "XP bar: %d lines written, no more this session", XB_LINES_MAX);
}

static int xb_widget_read(HfMod* mod, XbWidget* w)
{
    const HfApi* api = HF_API(mod);
    uintptr_t root, ctl, wd, sv;
    memset(w, 0, sizeof *w);
    if (!g_game_base) return 0;
    root = read_pointer(g_game_base + XB_ROOT_SLOT);
    if (!root) return 0;
    ctl = root + XB_CTRL_OFF;
    wd = ctl + XB_WIDGET_OFF;
    w->root = root;
    if (api->read(root + 1u, &w->defer, 1) != 0 || api->read(ctl + 4u, &w->pending, 1) != 0 || api->read(ctl + 0x89778u, &w->cflag, 1) != 0 ||
        api->read(wd, &w->w0, 4) != 0 || api->read(wd + 0xA8u, &w->wa8, 4) != 0 || api->read(wd + 0x1988u, &w->hidden, 1) != 0 ||
        api->read(wd + 0x19A4u, &w->state, 4) != 0 || api->read(wd + 0x1BB4u, &w->segn, 4) != 0 || api->read(wd + 0x1BB8u, &w->segi, 4) != 0)
        return 0;
    sv = read_pointer(g_game_base + XB_VALID_SLOT);
    if (!sv) w->valid = 0xFEu;                                                 /* 254: the object is not there */
    else if (api->read(sv + XB_VALID_OFF, &w->valid, 1) != 0) w->valid = 0xFFu;   /* 255: unreadable */
    w->ok = 1;
    return 1;
}

static void xb_widget_text(const XbWidget* w, char* out, size_t cap)
{
    snprintf(out, cap, "pending %u, hidden %u, state %u, segment %u of %u, valid %u | W[0] %08X, W+0xA8 %08X", w->pending, w->hidden, w->state, w->segi, w->segn,
             w->valid, w->w0, w->wa8);
}

/* nothing queued, nothing showing, nothing animating */
static int xb_idle(const XbWidget* w)
{
    return w->ok && w->pending == 0 && w->hidden == 1 && w->state == 0 && w->defer == 0 && (w->w0 & 0x10u) == 0 && (w->wa8 & 0x7FFu) == 0 && w->valid == 1;
}

static const char* xb_who(void) { return g_xb_turn == XB_PRIMARY ? "primary" : "secondary"; }

/* the weapon's place in kNewPackages (-1: not one of this mod's primaries, or secondaries) */
static int xb_own(uint32_t weapon, int turn)
{
    for (size_t i = 0; i < sizeof kNewPackages / sizeof kNewPackages[0]; i++)
        if (weapon && kNewPackages[i].weapon == weapon && (kNewPackages[i].primary != 0) == (turn == XB_PRIMARY)) return (int)i;
    return -1;
}

/* this turn is over, with or without a bar: the secondary's follows the primary's, and nothing follows the secondary's */
static void xb_turn_over(void)
{
    if (g_xb_turn != XB_PRIMARY) { g_xb_phase = XB_DONE; return; }
    g_xb_turn = XB_SECONDARY;
    g_xb_phase = XB_WAIT_IDLE;
    g_xb_idle_since = 0;
    g_xb_idle_first = GetTickCount64();
    g_xb_note = 0;
}

static void xb_note(HfMod* mod, const char* what, int permanent)
{
    char why[220];
    ULONGLONG now = GetTickCount64();
    snprintf(why, sizeof why, "the %s: %s", xb_who(), what);
    if (permanent)
    {
        xb_log(mod, "no bar for %s", why);
        xb_turn_over();
        return;
    }
    if (now - g_xb_note >= 5000ull)
    {
        g_xb_note = now;
        xb_log(mod, "waiting: %s", why);
    }
}

/* the worker's first look-up, made the way it makes it: the item's category (game.dll+0x11E7B60), that category's table of 0x20-byte entries, the entry
 * whose first dword is the item id, and the armory's item record for the entry's key (the qword at +8; game.dll+0x50ED80). Returns the record, or 0
 * when any step fails (the worker itself would fault on an item that is not in its table). */
static uintptr_t xb_item_record(HfMod* mod, uint32_t id, uint32_t* cat_out)
{
    const HfApi* api = HF_API(mod);
    uintptr_t table = read_pointer(g_game_base + XB_ITEMTAB_SLOT);
    uint32_t cat, count = 0, start = 0;
    if (cat_out) *cat_out = 0;
    if (!table || !id) return 0;
    if (!api->code_matches(g_game_base + XB_CATEGORY_RVA, XB_CATEGORY_SIG) || !api->code_matches(g_game_base + XB_ITEMREC_RVA, XB_ITEMREC_SIG)) return 0;
    cat = XB_CALL_CATEGORY(id);
    if (cat_out) *cat_out = cat;
    if (cat < 1 || cat > 6) return 0;
    if (api->read(table + 0x1B40u + (uintptr_t)cat * 4u, &count, 4) != 0 || api->read(table + 0x1B24u + (uintptr_t)cat * 4u, &start, 4) != 0) return 0;
    if (!count || count > 100000u) return 0;
    for (uint32_t i = 0; i < count; i++)
    {
        uintptr_t entry = table + ((uintptr_t)start + i) * 32u;
        uint32_t entry_id = 0;
        uint64_t key = 0;
        if (api->read(entry, &entry_id, 4) != 0) return 0;
        if (entry_id != id) continue;
        if (api->read(entry + 8, &key, 8) != 0 || !key) return 0;
        return XB_CALL_ITEMREC(key);
    }
    return 0;
}

/* the index of the first record of the list whose first dword is pkg (XB_NONE: none, or the list could not be read) */
static uint32_t xb_cat_find(HfMod* mod, uintptr_t arr, uint32_t cnt, uint32_t pkg)
{
    for (uint32_t i = 0; i < cnt; i++)
    {
        uint32_t v = 0;
        if (HF_API(mod)->read(arr + (uintptr_t)i * XB_CATREC, &v, 4) != 0) return XB_NONE;
        if (v == pkg) return i;
    }
    return XB_NONE;
}

/* the list read the way the worker reads it, checked without the primary: of its first records, every one that can be read, and at least two, have a package id,
 * a table of levels and a plausible number of levels */
static int xb_list_sane(HfMod* mod, uintptr_t arr, uint32_t cnt)
{
    uint32_t good = 0, n = cnt < 8u ? cnt : 8u;
    for (uint32_t i = 0; i < n; i++)
    {
        uint32_t pkg = 0, nl = 0;
        uint64_t lv = 0;
        uintptr_t r = arr + (uintptr_t)i * XB_CATREC;
        if (HF_API(mod)->read(r, &pkg, 4) != 0 || HF_API(mod)->read(r + 0x60, &lv, 8) != 0 || HF_API(mod)->read(r + 0x68, &nl, 4) != 0) return 0;
        if (pkg && lv && nl >= 1 && nl <= 64) good++;
    }
    return good >= 2;
}

/* the call: checks everything first, then makes the temporary changes described in the header, calls the worker, and puts everything back.
 * Returns 1 when the worker was called, 0 when it was not (the reason is in the log and nothing was left changed). */
static int xb_worker_call(HfMod* mod, uintptr_t wd, uint32_t item, uint32_t prim_item, size_t idx, uint32_t pk, uint32_t row, uint32_t prev_level)
{
    const HfApi* api = HF_API(mod);
    uint8_t made[XB_CATREC];
    uintptr_t rec = idx < 32 ? g_made_record[idx] : 0, ir, pr, cm, arr = 0;
    uint32_t cat = 0, pcat = 0, link = 0, plink = 0, cnt = 0, m0 = 0, m4 = 0, nl = 0, pidx = XB_NONE, kidx, one = 1, thr = 0, prow = 0;
    uint64_t levels = 0, old_arr = 0, new_arr;
    int need_link, need_arr, w_link = 0, w_cnt = 0, w_arr = 0, bad = 0, called = 0;
    LARGE_INTEGER qf, q0, q1;
    uint32_t back_link = 0, back_cnt = 0;
    uint64_t back_arr = 0;

    if (!rec) { xb_log(mod, "not called: this mod made no mastery record for the weapon (its package was not in the file the game was served?)"); return 0; }
    if (api->read(rec, made, sizeof made) != 0) { xb_log(mod, "not called: this mod's record %llX could not be read", (unsigned long long)rec); return 0; }
    memcpy(&m0, made, 4); memcpy(&m4, made + 4, 4); memcpy(&levels, made + 0x60, 8); memcpy(&nl, made + 0x68, 4);
    if (m0 != pk || m4 != row || !levels || nl < 1 || nl > 64)
    {
        xb_log(mod, "not called: this mod's record is not the layout read (package %08X, wanted %08X; row %u, wanted %u; levels %llX; %u levels)", m0, pk, m4, row,
               (unsigned long long)levels, nl);
        return 0;
    }
    if (prev_level < nl) api->read((uintptr_t)levels + (uintptr_t)prev_level * 0x848u + 4u, &thr, 4);
    ir = xb_item_record(mod, item, &cat);
    if (!ir || api->read(ir + XB_ITEM_LINK, &link, 4) != 0)
    {
        xb_log(mod, "not called: the %s %08X is not found the way the worker finds it (category %u, item record %llX)", xb_who(), item, cat, (unsigned long long)ir);
        return 0;
    }
    cm = read_pointer(g_game_base + XB_CATMGR_SLOT);
    if (!cm || api->read(cm + XB_CATMGR_ARR, &arr, 8) != 0 || api->read(cm + XB_CATMGR_CNT, &cnt, 4) != 0 || !arr || cnt < 1 || cnt > XB_CAT_MAX)
    {
        xb_log(mod, "not called: the record list could not be read (manager %llX, array %llX, count %u)", (unsigned long long)cm, (unsigned long long)arr, cnt);
        return 0;
    }
    pr = xb_item_record(mod, prim_item, &pcat);
    if (pr && api->read(pr + XB_ITEM_LINK, &plink, 4) == 0 && plink) pidx = xb_cat_find(mod, arr, cnt, plink);
    if (pidx != XB_NONE && api->read(arr + (uintptr_t)pidx * XB_CATREC + 4, &prow, 4) == 0)
        xb_log(mod, "the record list: manager %llX, array %llX, %u records; the primary %08X (category %u) has link %08X, which is record %u of the list (row %u): the list is read the way the worker reads it",
               (unsigned long long)cm, (unsigned long long)arr, cnt, prim_item, pcat, plink, pidx, prow);
    else if (xb_list_sane(mod, arr, cnt))
        xb_log(mod, "the record list: manager %llX, array %llX, %u records; the primary %08X has no record in it (category %u, link %08X: a weapon of a mod?), so the list is checked on its first records instead: they have the layout read",
               (unsigned long long)cm, (unsigned long long)arr, cnt, prim_item, pcat, plink);
    else
    {
        xb_log(mod, "not called: the record list is not read the way the worker reads it: the primary %08X (link %08X) is not in its %u records, and its first records do not have the layout read",
               prim_item, plink, cnt);
        return 0;
    }
    kidx = xb_cat_find(mod, arr, cnt, pk);
    need_link = link != pk;
    need_arr = kidx == XB_NONE;
    old_arr = (uint64_t)arr;
    new_arr = (uint64_t)rec;
    xb_log(mod, "the %s %08X is in category %u, item record %llX, package link %08X; this mod's package for it is %08X (row %u), its record %llX (%u levels, the level-%u total the worker will read is %u)",
           xb_who(), item, cat, (unsigned long long)ir, link, pk, row, (unsigned long long)rec, nl, prev_level, thr);
    xb_log(mod, "a record for package %08X in the game's list: %s; so the item's link %s changed and the list %s replaced for the call",
           pk, kidx == XB_NONE ? "none" : "yes (the game's own record is used)", need_link ? "is" : "is not", need_arr ? "is" : "is not");

    QueryPerformanceFrequency(&qf);
    QueryPerformanceCounter(&q0);
    if (need_link) { if (api->write(ir + XB_ITEM_LINK, &pk, 4) == 0) w_link = 1; else bad = 1; }
    if (!bad && need_arr)
    {
        if (api->write(cm + XB_CATMGR_CNT, &one, 4) == 0) w_cnt = 1; else bad = 1;
        if (!bad) { if (api->write(cm + XB_CATMGR_ARR, &new_arr, 8) == 0) w_arr = 1; else bad = 1; }
    }
    if (!bad)
    {
        XB_CALL_WORKER((void*)wd, item);
        called = 1;
    }
    if (w_arr) api->write(cm + XB_CATMGR_ARR, &old_arr, 8);       /* the array first (the count is still 1: a valid list), then the count */
    if (w_cnt) api->write(cm + XB_CATMGR_CNT, &cnt, 4);
    if (w_link) api->write(ir + XB_ITEM_LINK, &link, 4);
    QueryPerformanceCounter(&q1);
    if (api->read(cm + XB_CATMGR_ARR, &back_arr, 8) != 0 || api->read(cm + XB_CATMGR_CNT, &back_cnt, 4) != 0 || api->read(ir + XB_ITEM_LINK, &back_link, 4) != 0
        || back_arr != old_arr || back_cnt != cnt || back_link != link)
    {
        /* one more try */
        if (back_arr != old_arr) api->write(cm + XB_CATMGR_ARR, &old_arr, 8);
        if (back_cnt != cnt) api->write(cm + XB_CATMGR_CNT, &cnt, 4);
        if (back_link != link) api->write(ir + XB_ITEM_LINK, &link, 4);
        api->read(cm + XB_CATMGR_ARR, &back_arr, 8); api->read(cm + XB_CATMGR_CNT, &back_cnt, 4); api->read(ir + XB_ITEM_LINK, &back_link, 4);
        xb_log(mod, "PUT BACK AT THE SECOND TRY: array %llX (was %llX), count %u (was %u), link %08X (was %08X)", (unsigned long long)back_arr, (unsigned long long)old_arr,
               back_cnt, cnt, back_link, link);
    }
    xb_log(mod, "the changes were %s in %.0f microseconds (link %d, count %d, array %d, written and put back); read back: array %s, count %s, link %s",
           called ? "in place for the call" : "NOT made good enough to call", qf.QuadPart ? (double)(q1.QuadPart - q0.QuadPart) * 1e6 / (double)qf.QuadPart : -1.0, w_link, w_cnt, w_arr,
           back_arr == old_arr ? "as before" : "DIFFERENT", back_cnt == cnt ? "as before" : "DIFFERENT", back_link == link ? "as before" : "DIFFERENT");
    if (!called) xb_log(mod, "not called: a write was refused");
    return called;
}

static void xb_call(HfMod* mod, const XbWidget* w, uint32_t prim_item, uint32_t item, size_t idx, uint32_t pk, uint32_t row, const uint32_t rv[6])
{
    uintptr_t wd = w->root + XB_CTRL_OFF + XB_WIDGET_OFF;
    char text[260];
    g_xb_attempts++;
    g_xb_attempted[g_xb_turn] = g_xb_mission;
    xb_log(mod, "mission end %d: calling the XP worker, game.dll+%X(widget %llX, item %08X): the loadout's %s, package %08X, row %u, cur %u/%u prev %u/%u",
           g_xb_mission, XB_WORKER_RVA, (unsigned long long)wd, item, xb_who(), pk, row, rv[2], rv[3], rv[4], rv[5]);
    if (!xb_worker_call(mod, wd, item, prim_item, idx, pk, row, rv[4]))
    {
        g_xb_attempts--;           /* nothing was called: the attempt does not count */
        xb_log(mod, "the worker was NOT called for the %s", xb_who());
        xb_turn_over();
        return;
    }
    g_xb_call_at = GetTickCount64();
    xb_log(mod, "the worker returned");
    {
        XbWidget after;
        if (xb_widget_read(mod, &after)) { xb_widget_text(&after, text, sizeof text); xb_log(mod, "the widget just after the call: %s", text); }
    }
    g_xb_marks = 0;
    g_xb_phase = XB_WATCH;
}

/* a player who joined: the row's four values from the profile, when the profile has more XP than the row. 1: done, 0: the profile has no more (yet) */
static int xb_joiner_row(HfMod* mod, uintptr_t mgr, uint32_t row, uint32_t pk, uint32_t rv[6])
{
    const HfApi* api = HF_API(mod);
    static ULONGLONG read_at;
    ULONGLONG now = GetTickCount64();
    uint32_t next[4], back[4] = {0, 0, 0, 0};
    uintptr_t at = mgr + PROGRESS_ROWS + (uintptr_t)row * PROGRESS_ROW + 8;
    int i;
    if (read_at && now - read_at < 1000ull) return 0;
    read_at = now;
    g_lv_at = 0;   /* the profile as it is saved now */
    refresh_levels();
    for (i = 0; i < g_lv_n; i++) if (g_lv_id[i] == pk) break;
    if (i >= g_lv_n || g_lv_val[i] < rv[2] || (g_lv_val[i] == rv[2] && g_lv_prog[i] <= rv[3])) return 0;
    if (!frame_allows(mgr)) return 0;
    next[0] = g_lv_val[i]; next[1] = g_lv_prog[i]; next[2] = rv[2]; next[3] = rv[3];
    if (api->write(at, next, sizeof next) != 0 || api->read(at, back, sizeof back) != 0 || memcmp(next, back, sizeof next) != 0)
    {
        api->write(at, &rv[2], sizeof next);
        xb_note(mod, "its row could not be written", 1);
        return 0;
    }
    memcpy(&rv[2], next, sizeof next);
    xb_log(mod, "joined session: the %s's row %u takes the XP this player's profile was paid: level %u at %u > level %u at %u", xb_who(), row, next[2], next[3], next[0], next[1]);
    return 1;
}

/* the guards; returns after the call or with the reason it was not made */
static void xb_try(HfMod* mod, const XbWidget* w)
{
    const HfApi* api = HF_API(mod);
    uint32_t loadout[3] = {0, 0, 0}, rv[6] = {0, 0, 0, 0, 0, 0}, row = 0, pk = 0;
    uintptr_t prof = (uintptr_t)hf_global_Profile(mod);
    uintptr_t mgr = g_game_base ? read_pointer(g_game_base + CAT_MGR_RVA) : 0;
    HfSession sess;
    char why[160];
    const int turn = g_xb_turn;
    int idx;
    memset(&sess, 0, sizeof sess);
    if (api->session) api->session(mod, &sess);
    if (api->game_state(mod) != HF_STATE_SHIP) { xb_note(mod, "the game is not on the ship", 0); return; }
    if (g_xb_attempted[turn] == g_xb_mission) { xb_note(mod, "already done for this mission end", 1); return; }
    if (w->root != g_xb_root) { xb_note(mod, "the widget is not the object seen after the mission", 1); return; }
    if (w->valid != 1) { snprintf(why, sizeof why, "the validity byte is %u, not 1", (unsigned)w->valid); xb_note(mod, why, 0); return; }
    if (!prof || api->read(prof + 0x40, loadout, sizeof loadout) != 0) { xb_note(mod, "the profile's loadout could not be read", 0); return; }
    if (loadout[turn] != g_xb_item[turn]) { xb_note(mod, "it is not the one the mission ended with", 1); return; }
    idx = xb_own(loadout[turn], turn);
    if (idx < 0) { xb_note(mod, "it is not one of this mod's, so it has no row of its own", 1); return; }
    pk = kNewPackages[idx].package;
    if (!pkg_row_known((size_t)idx, &row)) { xb_note(mod, "its row is not known this session", 1); return; }
    if (!mgr || api->read(mgr + PROGRESS_ROWS + (uintptr_t)row * PROGRESS_ROW, rv, sizeof rv) != 0) { xb_note(mod, "its row could not be read", 0); return; }
    if (rv[0] != pk) { snprintf(why, sizeof why, "the row's package id is %08X, not %08X", rv[0], pk); xb_note(mod, why, 1); return; }
    if (sess.role == HF_SESSION_JOINER && (!(g_xb_before_ok & (1u << idx)) || (rv[2] == g_xb_before[idx][0] && rv[3] == g_xb_before[idx][1])) &&
        !xb_joiner_row(mod, mgr, row, pk, rv))
    {
        int late = g_xb_idle_first && GetTickCount64() - g_xb_idle_first >= XB_JOINER_MS;
        if (g_xb_turn == turn && g_xb_phase != XB_DONE) xb_note(mod, "this player's profile has no new XP for it", late);
        return;
    }
    if (rv[2] == rv[4] && rv[3] == rv[5]) { xb_note(mod, "its row has no gain to show (current equals previous)", 1); return; }
    if (rv[2] < rv[4]) { xb_note(mod, "its current level is below its previous one", 1); return; }
    if (rv[2] - rv[4] > 8u) { xb_note(mod, "it crossed more than 8 levels: not shown", 1); return; }
    if (rv[2] == rv[4] && rv[3] <= rv[5]) { xb_note(mod, "its progress did not rise", 1); return; }
    if (rv[2] != rv[4]) xb_log(mod, "the %s crossed %u level(s) this mission (level %u at %u > level %u at %u): the crossing path of the worker is used", xb_who(), rv[2] - rv[4], rv[4], rv[5], rv[2], rv[3]);
    if (!api->code_matches(g_game_base + XB_WORKER_RVA, XB_WORKER_SIG)) { xb_note(mod, "the worker's first bytes are not the reviewed ones", 1); return; }
    xb_call(mod, w, loadout[XB_PRIMARY], loadout[turn], (size_t)idx, pk, row, rv);
}

/* after the call: when the bar this mod runs showed, and when it finished */
static void xb_watch(HfMod* mod, const XbWidget* w)
{
    ULONGLONG dt = GetTickCount64() - g_xb_call_at;
    char text[260];
    if (!(g_xb_marks & 1) && dt >= 1000ull)
    {
        g_xb_marks |= 1;
        xb_widget_text(w, text, sizeof text);
        xb_log(mod, "the widget %llu ms after the call: %s", (unsigned long long)dt, text);
        if (w->hidden == 1 && w->state == 0 && w->segn == 0)
        {
            xb_log(mod, "the widget did not show the %s's bar after the call", xb_who());
            xb_turn_over();
            return;
        }
    }
    if ((g_xb_marks & 1) && w->hidden == 1 && w->state == 0 && w->pending == 0)
    {
        xb_log(mod, "the %s's bar finished %llu ms after the call", xb_who(), (unsigned long long)dt);
        xb_turn_over();
        return;
    }
    if (dt >= 30000ull)
    {
        xb_log(mod, "the %s's bar had not finished 30 s after the call: no longer watched", xb_who());
        g_xb_phase = XB_DONE;
    }
}

static void xb_tick(HfMod* mod)
{
    XbWidget w;
    ULONGLONG now = GetTickCount64();
    char text[260];
    if (g_xb_phase == XB_OFF || g_xb_phase == XB_DONE) return;
    if (!xb_widget_read(mod, &w)) return;
    switch (g_xb_phase)
    {
    case XB_WAIT_START:
        if (w.hidden == 0 && w.state >= 1 && w.segn > 0)
        {
            g_xb_root = w.root;
            g_xb_turn = XB_SECONDARY;   /* the game shows the primary's itself */
            g_xb_phase = XB_WAIT_END;
            xb_log(mod, "the primary's bar is showing (state %u, %u segment(s)), %.1f s after the mission ended", w.state, w.segn, (double)(now - g_xb_ended_at) / 1000.0);
        }
        else if (g_xb_screens_at && now - g_xb_screens_at >= g_xb_wait_ms)
        {
            if (xb_idle(&w))
            {
                xb_widget_text(&w, text, sizeof text);
                g_xb_root = w.root;
                g_xb_phase = XB_WAIT_IDLE;
                g_xb_idle_since = 0;
                g_xb_idle_first = now;
                xb_log(mod, "no bar of the primary's showed in %.1f s after the screens closed (%s): the %s's bar follows once the widget has stayed idle for %llu ms",
                       (double)(now - g_xb_screens_at) / 1000.0, text, xb_who(), (unsigned long long)XB_GAP_MS);
            }
            else
            {
                xb_widget_text(&w, text, sizeof text);
                xb_note(mod, text, 0);
            }
        }
        else if (now - g_xb_ended_at > 1800000ull)
        {
            xb_log(mod, "the primary's bar did not show within 30 minutes of the mission end: no bar for the secondary");
            g_xb_phase = XB_DONE;
        }
        break;
    case XB_WAIT_END:
        if (w.root != g_xb_root) { xb_log(mod, "the widget's root changed while the primary's bar ran: no bar for the secondary"); g_xb_phase = XB_DONE; }
        else if (w.hidden == 1 && w.state == 0 && w.pending == 0)
        {
            g_xb_phase = XB_WAIT_IDLE;
            g_xb_idle_since = 0;
            g_xb_idle_first = now;
            xb_log(mod, "the primary's bar finished (hidden, state 0); the secondary's bar follows once the widget has stayed idle for %llu ms", (unsigned long long)XB_GAP_MS);
        }
        else if (now - g_xb_ended_at > 1800000ull) { xb_log(mod, "the primary's bar did not finish: no bar for the secondary"); g_xb_phase = XB_DONE; }
        break;
    case XB_WAIT_IDLE:
        if (w.hidden == 0 && w.state >= 1) { xb_log(mod, "the widget is active again (the primary's bar restarted?): waiting for it to finish"); g_xb_turn = XB_SECONDARY; g_xb_phase = XB_WAIT_END; break; }
        if (!xb_idle(&w)) g_xb_idle_since = 0;
        else if (!g_xb_idle_since) g_xb_idle_since = now;
        if (g_xb_idle_since && now - g_xb_idle_since >= XB_GAP_MS) xb_try(mod, &w);
        else if (now - g_xb_idle_first > 120000ull) { xb_log(mod, "the widget did not stay idle for %llu ms within 120 s: no bar for the secondary", (unsigned long long)XB_GAP_MS); g_xb_phase = XB_DONE; }
        break;
    case XB_WATCH:
        xb_watch(mod, &w);
        break;
    default:
        break;
    }
}

/* the mission started: nothing is armed; the mission ended: armed with the secondary the mission ended with */
static void xb_on_mission(HfMod* mod, int ended)
{
    const HfApi* api = HF_API(mod);
    uint32_t loadout[3] = {0, 0, 0};
    uintptr_t prof;
    if (!ended)
    {
        uintptr_t mgr = g_game_base ? read_pointer(g_game_base + CAT_MGR_RVA) : 0;
        uint32_t row = 0;
        g_xb_phase = XB_OFF;
        g_xb_before_ok = 0;
        for (size_t i = 0; mgr && i < sizeof kNewPackages / sizeof kNewPackages[0] && i < 32; i++)
            if (pkg_row_known(i, &row) && api->read(mgr + PROGRESS_ROWS + (uintptr_t)row * PROGRESS_ROW + 8, g_xb_before[i], 8) == 0) g_xb_before_ok |= 1u << i;
        return;
    }
    g_xb_idle_first = 0;
    prof = (uintptr_t)hf_global_Profile(mod);
    g_xb_mission++;
    g_xb_ended_at = GetTickCount64();
    g_xb_root = 0;
    g_xb_note = 0;
    g_xb_screens_at = 0;
    if (prof && api->read(prof + 0x40, loadout, sizeof loadout) != 0) memset(loadout, 0, sizeof loadout);
    g_xb_item[XB_PRIMARY] = loadout[XB_PRIMARY];
    g_xb_item[XB_SECONDARY] = loadout[XB_SECONDARY];
    g_xb_turn = xb_own(loadout[XB_PRIMARY], XB_PRIMARY) >= 0 ? XB_PRIMARY : XB_SECONDARY;
    g_xb_wait_ms = (uint32_t)(g_xb_turn == XB_PRIMARY ? XB_OWN_MS : XB_NOBAR_MS);
    g_xb_phase = XB_WAIT_START;
    xb_log(mod, "armed for mission end %d (primary item %08X%s, secondary item %08X): it waits for the primary's bar to show and finish, or for the post-mission screens to close with no bar, then shows the %s once",
           g_xb_mission, g_xb_item[XB_PRIMARY], g_xb_turn == XB_PRIMARY ? ", one of this mod's" : "", g_xb_item[XB_SECONDARY],
           g_xb_turn == XB_PRIMARY ? "primary's bar and then the secondary's" : "secondary's bar");
}

/* the screen watcher: a screen closing to none on the ship is the moment the primary's bar starts; one opening cancels the wait for it */
static void xb_on_screen(uint32_t presenter, uint32_t last)
{
    if (presenter != 0) { g_xb_screens_at = 0; return; }
    if (last != 0 && last != 0xFFFFFFFFu && last != 0xFFFFFFFEu && HF_API(g_mod)->game_state(g_mod) == (uint32_t)HF_STATE_SHIP) g_xb_screens_at = GetTickCount64();
}
/* ==== XB END ================================================================================================================================ */

/* ==== XS BEGIN: the XP bar's sound recorder (read only) ======================================================================================
 * The detour reads, calls the original with the very same arguments, stores what came back and returns it unchanged, with one exception:
 * THE BARS THIS MOD RUNS. When this mod runs the bar for a weapon, the bar's own sound requests are accepted by the engine and stay silent (seen in
 * three missions; the reason is not known), while the same request made from this mod's tick is heard. So while that bar is watched (XB_WATCH) its
 * three sounds (the fill, the fill's end, the level-up) are not passed on by the detour: each is asked for once from the next tick (xp_snd_drain),
 * through the same game function. Once, not twice: with both requests the sounds were heard about half as loud again.
 * Its lines start with "xp-probe" and have their own limit (XP_SND_LINES_MAX), so they never use up the "XP bar:" lines.
 *
 * THE SOUNDS OF THE XP BAR. The bar's own code posts its sounds through the game's UI sound request (PlayLoadoutSound, game.dll+0x1327F50; the
 * key -> Wwise event id lookup is game.dll+0x12556E0 and the post itself is the Wwise API's function at +0x338). It is hooked by name through
 * HellForge. A request is recorded while the XP animation widget is in a state from 1 to 7 and for 2.5 s after, with: the key, the Wwise event id the
 * game's own lookup gives for it (read only: a table lookup), the value the engine's post function returned (0 would mean it started nothing),
 * the widget's state, segment, weapon and timer at the call, the game.dll code that asked and how long ago. So the primary's bar and the secondary's
 * can be set side by side: which sounds each one asked for, in which state, and whether the engine took them.
 */
#define XP_SND_LINES_MAX 240
#define XP_SND_Q         128u
#define XP_SND_AFTER_MS  2500ull
#define XP_WWISE_RVA     0x12556E0u
#define XP_WWISE_SIG     "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 44 8B 05 ?? ?? ?? ??"

typedef uint64_t (*XpSndFn)(void* unused, uint32_t key);
typedef uint32_t (*XpWwiseFn)(uint32_t key);
#ifndef XP_CALL_WWISE
#define XP_CALL_WWISE(key) ((XpWwiseFn)(g_game_base + XP_WWISE_RVA))(key)
#endif
typedef struct { ULONGLONG at; uint64_t result; uintptr_t from[3]; uint32_t key, state, hidden, segi, segn, weapon; float timer; int32_t moved, ready; } XpSndEv;
static XpSndFn   g_xp_next_snd;
static XpSndEv   g_xp_sq[XP_SND_Q];
static int32_t   g_xp_sq_w, g_xp_sq_r, g_xp_sq_lost;
static ULONGLONG g_xp_snd_until;
static int       g_xp_snd_lines, g_xp_snd_zero, g_xp_snd_lost_said;
static size_t    g_xp_game_size;

/* a line of the recorder: the same time stamp as the other lines, its own tag, and no use of XB_LINES_MAX */
static void xp_logx(HfMod* mod, const char* tag, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
static void xp_logx(HfMod* mod, const char* tag, const char* fmt, ...)
{
    char body[640];
    SYSTEMTIME t;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(body, sizeof body, fmt, ap);
    va_end(ap);
    GetLocalTime(&t);
    HF_API(mod)->log(mod, "xp-probe %02d:%02d:%02d.%03d %s | %s", (int)t.wHour, (int)t.wMinute, (int)t.wSecond, (int)t.wMilliseconds, tag, body);
}

/* the first `max` return addresses on this thread's stack that lie inside game.dll, as offsets into it (0 where there are fewer) */
static void xp_game_frames(uintptr_t* out, int max, int skip)
{
    void* fr[14];
    USHORT n = RtlCaptureStackBackTrace((DWORD)skip, 14, fr, NULL);
    size_t size = g_xp_game_size ? g_xp_game_size : 0x4744000u;
    int k = 0;
    for (USHORT i = 0; i < n && k < max; i++)
    {
        uintptr_t a = (uintptr_t)fr[i];
        if (g_game_base && a >= g_game_base && a - g_game_base < size) out[k++] = a - g_game_base;
    }
}

/* 1: a sound of a bar this mod runs, to be played from the tick instead */
static int xp_snd_moved(uint32_t key, uint32_t state)
{
    if (g_xb_phase != XB_WATCH || state < 1u || state > 7u) return 0;
    return key == 0xD2C88A71u || key == 0xD93F7C5Au || key == 0x245519E8u;
}

static uint64_t XpSndDetour(void* unused, uint32_t key)
{
    int moved = 0;
    ULONGLONG at = GetTickCount64();
    uint32_t state = 0xFFFFFFFFu, segi = 0, segn = 0, weapon = 0, hidden = 0xFFu;
    float timer = 0.0f;
    uint64_t result;
    int record = 0;
    if (g_mod && g_game_base)
    {
        const HfApi* api = HF_API(g_mod);
        uintptr_t root = read_pointer(g_game_base + XB_ROOT_SLOT);
        if (root)
        {
            uintptr_t wd = root + XB_CTRL_OFF + XB_WIDGET_OFF;
            uint8_t h = 0xFF;
            if (api->read(wd + 0x19A4u, &state, 4) != 0) state = 0xFFFFFFFFu;
            if (api->read(wd + 0x1988u, &h, 1) == 0) hidden = h;
            if (api->read(wd + 0x1BB8u, &segi, 4) != 0) segi = 0;
            if (api->read(wd + 0x1BB4u, &segn, 4) != 0) segn = 0;
            if (api->read(wd + 0x1998u, &weapon, 4) != 0) weapon = 0;
            if (api->read(wd + 0x19A0u, &timer, 4) != 0) timer = 0.0f;
        }
        if (state >= 1u && state <= 7u) g_xp_snd_until = at + XP_SND_AFTER_MS;
        record = at <= g_xp_snd_until;
    }
    moved = record && g_xp_next_snd && xp_snd_moved(key, state);   /* the bar does not use the answer */
    result = g_xp_next_snd && !moved ? g_xp_next_snd(unused, key) : 0;
    if (record)
    {
        int32_t i = __atomic_fetch_add(&g_xp_sq_w, 1, __ATOMIC_SEQ_CST);
        XpSndEv* e = &g_xp_sq[(uint32_t)i % XP_SND_Q];
        __atomic_store_n(&e->ready, 0, __ATOMIC_RELEASE);
        e->at = at;
        e->result = result;
        e->key = key;
        e->state = state;
        e->hidden = hidden;
        e->segi = segi;
        e->segn = segn;
        e->weapon = weapon;
        e->timer = timer;
        e->moved = moved;
        memset(e->from, 0, sizeof e->from);
        xp_game_frames(e->from, 3, 1);
        __atomic_store_n(&e->ready, 1, __ATOMIC_RELEASE);
    }
    return result;
}

static int xp_wwise_ok(HfMod* mod)
{
    static int checked, ok;
    if (!checked) { checked = 1; ok = g_game_base && HF_API(mod)->code_matches(g_game_base + XP_WWISE_RVA, XP_WWISE_SIG); }
    return ok;
}

/* on the game thread, from the tick: writes the lines of the requests the detour stored */
static void xp_snd_drain(HfMod* mod)
{
    int32_t w = __atomic_load_n(&g_xp_sq_w, __ATOMIC_SEQ_CST);
    ULONGLONG now = GetTickCount64();
    if (w - g_xp_sq_r > (int32_t)XP_SND_Q)
    {
        g_xp_sq_lost += w - g_xp_sq_r - (int32_t)XP_SND_Q;
        g_xp_sq_r = w - (int32_t)XP_SND_Q;
    }
    while (g_xp_sq_r < w)
    {
        const XpSndEv* e = &g_xp_sq[(uint32_t)g_xp_sq_r % XP_SND_Q];
        XpSndEv ev;
        char fr[170];
        size_t n = 0;
        uint32_t wid = 0;
        int wid_ok = 0;
        if (!__atomic_load_n(&e->ready, __ATOMIC_ACQUIRE)) break;
        ev = *e;
        g_xp_sq_r++;
        if (ev.moved) ev.result = g_xp_next_snd(NULL, ev.key);   /* the game function ignores its first argument */
        if (ev.result == 0) g_xp_snd_zero++;
        if (g_xp_snd_lines >= XP_SND_LINES_MAX) continue;
        g_xp_snd_lines++;
        fr[0] = 0;
        for (int k = 0; k < 3; k++)
            if (ev.from[k] && n < sizeof fr - 30) n += (size_t)snprintf(fr + n, sizeof fr - n, "%sgame.dll+%llX", n ? ", then " : "", (unsigned long long)ev.from[k]);
        if (!n) snprintf(fr, sizeof fr, "no game.dll frame found");
        if (xp_wwise_ok(mod)) { wid = XP_CALL_WWISE(ev.key); wid_ok = 1; }
        xp_logx(mod, "sound", "UI sound key %08X -> Wwise event %u%s | the engine's post returned %llX%s | widget state %u, hidden %u, segment %u of %u, weapon %08X, timer %.2f | asked from %s | %llu ms before this line%s",
                ev.key, wid, wid_ok ? "" : " (not read)", (unsigned long long)ev.result, ev.result == 0 ? " (0)" : "", ev.state, ev.hidden, ev.segi, ev.segn, ev.weapon,
                (double)ev.timer, fr, (unsigned long long)(now - ev.at), ev.moved ? " | played by this mod in the bar's place" : "");
        if (g_xp_snd_lines == XP_SND_LINES_MAX) xp_logx(mod, "sound", "%d sound lines written, no more this session", XP_SND_LINES_MAX);
    }
    if (g_xp_sq_lost && !g_xp_snd_lost_said) { g_xp_snd_lost_said = 1; xp_logx(mod, "sound", "%d sound request(s) were not stored (the queue was full)", g_xp_sq_lost); }
}

/* at init: hooks the UI sound request by name and says so */
static void xp_snd_install(HfMod* mod)
{
    const HfApi* api = HF_API(mod);
    size_t size = 0;
    int rc;
    if (api->module_base) (void)api->module_base("game.dll", &size);
    g_xp_game_size = size;
    rc = hf_hook_function_(mod, "PlayLoadoutSound", (void*)XpSndDetour, (void**)&g_xp_next_snd, 0);
    LOG("xp-probe: the UI sound request (PlayLoadoutSound, game.dll+1327F50): %s",
        rc == 0 ? "hooked by name, to record the XP bar's sounds and to play the secondary bar's sounds from this mod's tick" : "not hooked: the sound lines will be missing");
}
/* ==== XS END ================================================================================================================================ */

HF_MOD_EXPORT int hellforge_mod_init(const HfApi* api, HfMod* mod)
{
    g_mod = mod;
    if (api->version < 18) { api->log(mod, "needs HellForge SDK 18 or later"); return 1; }
    if (!find_root()) LOG("the install's catalogue folder was not found: the files are not changed");
    uint32_t pack_camos[HOTFIXER_CAMO_COUNT];
    int camos_added = hotfixer_camos_init(api, mod, pack_camos);
    LOG("the pack's camos (Helldiver Camo, Quicksilver, Quicksilver Camo): %d of %d added", camos_added, HOTFIXER_CAMO_COUNT);
    armory_order_init(api, mod, pack_camos, HOTFIXER_CAMO_COUNT);
    camo_init();
    if (g_root[0])
    {
        shear_init(api, mod);
        LOG("install folder: %s", g_root);
        int changed = patch_file("progression-data.json", patch_package);
        g_prog_changed = changed;
        changed += patch_file("item-catalog.json", patch_catalogue);
        if (changed) LOG("the catalogue files changed: restart HellForge once so its backend serves them");
        camo_write_state();
    }
    queue_paint_slot(api, mod);
    queue_slot_edits(api, mod);
    cache_load_and_queue(api, mod);
    if (api->on(mod, HF_EVENT_GAME_LOADED, game_loaded, NULL) != 0) LOG("no game-loaded event: no CUSTOMIZE button for secondaries");
    if (hf_on_weapon(mod, weapon_held, NULL, 0) != 0) LOG("no weapon event: only the secondary of the last armory commit is reported");
    if (hf_on_state(mod, state_changed, NULL, 0) != 0) LOG("no state event: the 4th weapon place is not emptied on entering a mission");
    if (hf_on_mission_start(mod, mission_started, NULL, 0) != 0) LOG("no mission-start event: held-weapon marks are cleared only at the mission's end");
    if (hf_on_mission_end(mod, mission_ended, NULL, 0) != 0) LOG("no mission-end event: held-weapon marks are never cleared");
    if (api->on(mod, HF_EVENT_ENTITIES_READY, entities_ready, NULL) != 0) LOG("no entities event: the underbarrel slots are not opened");
    if (!api->on_game_thread(mod, tick, NULL)) { api->log(mod, "no game-thread callback: nothing renamed or owned"); return 1; }
    LOG("Arsenal Augmenter 0.9.8: ready");
    return 0;
}
