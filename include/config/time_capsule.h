#ifndef GUARD_CONFIG_TIME_CAPSULE_H
#define GUARD_CONFIG_TIME_CAPSULE_H

// Time Capsule (GBA <-> Gen I/II link) configuration.

// Debug logging of TX/RX bytes. Disabled by default; enable with
// `make TIME_CAPSULE_LOG=1` (or define TIME_CAPSULE_DEBUG_LOG to TRUE).
#ifndef TIME_CAPSULE_DEBUG_LOG
#define TIME_CAPSULE_DEBUG_LOG             FALSE
#endif

// Full per-frame TX/RX hex dump of the block exchange.  Keep this off for
// normal debugging builds: several trades produce hundreds of lines.  The
// compact BUILD/OUTNAME/PATCH/PARSE/ERR logs stay enabled with
// TIME_CAPSULE_DEBUG_LOG and are enough to inspect names and patch data.
#ifndef TIME_CAPSULE_TRACE_FRAMES
#define TIME_CAPSULE_TRACE_FRAMES          0
#endif

// Met location used for Pokémon received from the past.
#define TIME_CAPSULE_DEFAULT_MET_LOCATION  0xFE // METLOC_IN_GAME_TRADE

// The Gen I/II link protocol does not transmit the trainer's gender (only the
// name and the trainer ID of the party owner), so the partner in the trade
// room uses a fixed sprite.  Gen II sessions use the Johto protagonists
// (Gold/Kris, from pokehns-expansion); Gen I sessions use the Kanto
// protagonists (Red/Leaf):
//   FALSE -> OBJ_EVENT_GFX_GOLD (Gen II) / OBJ_EVENT_GFX_RED  (Gen I)
//   TRUE  -> OBJ_EVENT_GFX_KRIS (Gen II) / OBJ_EVENT_GFX_LEAF (Gen I)
#define TIME_CAPSULE_PARTNER_IS_FEMALE     FALSE

#endif // GUARD_CONFIG_TIME_CAPSULE_H
