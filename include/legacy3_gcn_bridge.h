#ifndef GUARD_LEGACY3_GCN_BRIDGE_H
#define GUARD_LEGACY3_GCN_BRIDGE_H

#ifndef GUARD_HOST_STUB_GLOBAL_H
#include "global.h"
#endif

// Canonical raw save images used by the GCN bridge.
//
// Eon raw layout:
//   SaveBlock2 (0x0F2C) | SaveBlock1 (0x3D94) | PokemonStorage (0x8560) | SaveBlock3 (116)
// Vanilla raw layout:
//   SaveBlock2 (0x0F2C) | SaveBlock1 (0x3D88) | PokemonStorage (0x83D0)

#define LEGACY3_EON_SB2_SIZE 0x0F2C
#define LEGACY3_EON_SB1_SIZE 0x3D94
#define LEGACY3_EON_STORAGE_SIZE 0x8560
#define LEGACY3_EON_SB3_SIZE 116
#define LEGACY3_EON_RAW_SIZE (LEGACY3_EON_SB2_SIZE + LEGACY3_EON_SB1_SIZE + LEGACY3_EON_STORAGE_SIZE + LEGACY3_EON_SB3_SIZE)

#define LEGACY3_VANILLA_SB2_SIZE 0x0F2C
#define LEGACY3_VANILLA_SB1_SIZE 0x3D88
#define LEGACY3_VANILLA_STORAGE_SIZE 0x83D0
#define LEGACY3_VANILLA_RAW_SIZE (LEGACY3_VANILLA_SB2_SIZE + LEGACY3_VANILLA_SB1_SIZE + LEGACY3_VANILLA_STORAGE_SIZE)

#define LEGACY3_EON_RAW_SB2_OFFSET 0
#define LEGACY3_EON_RAW_SB1_OFFSET LEGACY3_EON_SB2_SIZE
#define LEGACY3_EON_RAW_STORAGE_OFFSET (LEGACY3_EON_SB2_SIZE + LEGACY3_EON_SB1_SIZE)
#define LEGACY3_EON_RAW_SB3_OFFSET (LEGACY3_EON_SB2_SIZE + LEGACY3_EON_SB1_SIZE + LEGACY3_EON_STORAGE_SIZE)

#define LEGACY3_VANILLA_RAW_SB2_OFFSET 0
#define LEGACY3_VANILLA_RAW_SB1_OFFSET LEGACY3_VANILLA_SB2_SIZE
#define LEGACY3_VANILLA_RAW_STORAGE_OFFSET (LEGACY3_VANILLA_SB2_SIZE + LEGACY3_VANILLA_SB1_SIZE)

// Exact save offsets used by the GCN view and by the Eon merge.
#define LEGACY3_EON_SB2_GCN_LINK_FLAGS_OFFSET 0x00A8
#define LEGACY3_VANILLA_SB2_GCN_LINK_FLAGS_OFFSET 0x00A8
#define LEGACY3_EON_SB1_EXTERNAL_EVENT_DATA_OFFSET 0x31B7
#define LEGACY3_EON_SB1_EXTERNAL_EVENT_FLAGS_OFFSET 0x31CB
#define LEGACY3_EON_SB1_RECEIVED_JIRACHI_OFFSET (LEGACY3_EON_SB1_EXTERNAL_EVENT_FLAGS_OFFSET + 2)
#define LEGACY3_VANILLA_SB1_EXTERNAL_EVENT_DATA_OFFSET 0x31B3
#define LEGACY3_VANILLA_SB1_EXTERNAL_EVENT_FLAGS_OFFSET 0x31C7
#define LEGACY3_VANILLA_SB1_RECEIVED_JIRACHI_OFFSET (LEGACY3_VANILLA_SB1_EXTERNAL_EVENT_FLAGS_OFFSET + 2)

#define LEGACY3_GCN_MON_SLOTS 426 // 6 party + 14 * 30 boxes
#define LEGACY3_GCN_MON_BITSET_BYTES ((LEGACY3_GCN_MON_SLOTS + 7) / 8)

struct Legacy3GcnMergeScratch
{
    u8 nonEmpty[LEGACY3_GCN_MON_BITSET_BYTES];
    u8 compatible[LEGACY3_GCN_MON_BITSET_BYTES];
    u8 claimed[LEGACY3_GCN_MON_BITSET_BYTES];
    u8 finalized[LEGACY3_GCN_MON_BITSET_BYTES];
    s16 destOfBaseline[LEGACY3_GCN_MON_SLOTS];
    s16 outSource[LEGACY3_GCN_MON_SLOTS];
    s16 outVanilla[LEGACY3_GCN_MON_SLOTS];
    u8 outKind[LEGACY3_GCN_MON_SLOTS];
};

// Pure conversion helpers (usable on host and on GBA).
// Builds the temporary vanilla view from the Eon save blocks.
void Legacy3GcnBridge_BuildVanilla(const u8 *eonSb2, const u8 *eonSb1, const u8 *eonStorage, const u8 *eonSb3, u8 *vanillaRawOut);
// Convenience wrappers for the canonical raw layouts.
void Legacy3GcnBridge_BuildVanillaFromRaw(const u8 *eonRaw, u8 *vanillaRawOut);
// Imports the (possibly GCN-modified) vanilla view into the Eon backup.
// eonMerged may alias eonBackup.
bool8 Legacy3GcnBridge_MergeVanilla(const u8 *eonBackupRaw, const u8 *vanillaRaw, u8 *eonMergedRaw, struct Legacy3GcnMergeScratch *scratch);

// GBA flash orchestration (implemented in legacy3_gcn_bridge.c).
u32 Legacy3GcnBridge_CalculateChecksum(const void *data, u32 size);
bool8 Legacy3GcnBridge_HasPendingBackup(void);
u16 Legacy3GcnBridge_GetPendingTrainerIdSum(void);
u8 Legacy3GcnBridge_ImportAndMerge(void);
bool8 Legacy3GcnBridge_PrepareForGcn(void);

#endif // GUARD_LEGACY3_GCN_BRIDGE_H
