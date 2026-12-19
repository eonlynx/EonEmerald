#ifndef GUARD_VANILLA_SAVE_COMPAT_H
#define GUARD_VANILLA_SAVE_COMPAT_H

#include "global.h"
#include "pokemon_storage_system.h"

void VanillaSave_Convert(struct SaveBlock2 *sb2, struct SaveBlock1 *sb1, struct PokemonStorage *storage);

#endif // GUARD_VANILLA_SAVE_COMPAT_H
