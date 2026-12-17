#ifndef GUARD_POKEDEX_AREA_SCREEN_H
#define GUARD_POKEDEX_AREA_SCREEN_H

#include "rtc.h"

// Palette 0 is the HGSS select bar, palette 12 is the bottom help bar, and
// palettes 2 and 4 are preserved across Pokedex area screen fades.
#define POKEDEX_AREA_PRESERVED_PALETTES (0x14 | (1 << 0) | (1 << 12))
#define POKEDEX_AREA_FADE_PALETTES (PALETTES_ALL & ~POKEDEX_AREA_PRESERVED_PALETTES)

extern u8 gAreaTimeOfDay;

enum PokedexAreaScreenState
{
    DEX_SHOW_AREA_SCREEN,
    DEX_UPDATE_AREA_SCREEN
};

void DisplayPokedexAreaScreen(enum Species species, u8 *screenSwitchState, enum TimeOfDay timeOfDay, enum PokedexAreaScreenState areaState);

#endif // GUARD_POKEDEX_AREA_SCREEN_H
