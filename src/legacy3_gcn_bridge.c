#include "global.h"
#include "agb_flash.h"
#include "gba/flash_internal.h"
#include "save.h"
#include "load_save.h"
#include "malloc.h"
#include "legacy3_link_compat.h"
#include "legacy3_gcn_bridge.h"
#include "new_game.h"
#include "constants/game_stat.h"

#define BRIDGE_BACKUP_FIRST_SECTOR 14
#define BRIDGE_BACKUP_SECTORS 14
#define BRIDGE_VIEW_FIRST_SECTOR 0
#define BRIDGE_BACKUP_SIGNATURE 0x4C334247 // "L3BG"
#define BRIDGE_BACKUP_MAGIC 0x4C33474E     // "L3GN"
#define BRIDGE_BACKUP_VERSION 1
#define BRIDGE_BACKUP_HEADER_SIZE 32
#define BRIDGE_BACKUP_SECTOR_SIZE (SECTOR_DATA_SIZE + SAVE_BLOCK_3_CHUNK_SIZE) // 4084
#define BRIDGE_BACKUP_TOTAL_SIZE (BRIDGE_BACKUP_HEADER_SIZE + LEGACY3_EON_RAW_SIZE)
#define BRIDGE_VIEW_SECTOR_COUNT 14

STATIC_ASSERT(sizeof(struct SaveBlock2) == LEGACY3_EON_SB2_SIZE, Legacy3BridgeEonSb2Size);
STATIC_ASSERT(sizeof(struct SaveBlock1) == LEGACY3_EON_SB1_SIZE, Legacy3BridgeEonSb1Size);
STATIC_ASSERT(sizeof(struct PokemonStorage) == LEGACY3_EON_STORAGE_SIZE, Legacy3BridgeEonStorageSize);
STATIC_ASSERT(sizeof(struct SaveBlock3) == LEGACY3_EON_SB3_SIZE, Legacy3BridgeEonSb3Size);
STATIC_ASSERT(offsetof(struct SaveBlock2, gcnLinkFlags) == LEGACY3_EON_SB2_GCN_LINK_FLAGS_OFFSET, Legacy3BridgeEonGcnFlagsOffset);
STATIC_ASSERT(offsetof(struct SaveBlock1, externalEventData) == LEGACY3_EON_SB1_EXTERNAL_EVENT_DATA_OFFSET, Legacy3BridgeEonExternalDataOffset);
STATIC_ASSERT(offsetof(struct SaveBlock1, externalEventFlags) == LEGACY3_EON_SB1_EXTERNAL_EVENT_FLAGS_OFFSET, Legacy3BridgeEonExternalFlagsOffset);
STATIC_ASSERT(offsetof(struct SaveBlock1, externalEventFlags) + offsetof(struct ExternalEventFlags, receivedGCNJirachi) == LEGACY3_EON_SB1_RECEIVED_JIRACHI_OFFSET, Legacy3BridgeEonJirachiOffset);

static u32 UpdateBridgeHash(u32 hash, const u8 *data, u32 size)
{
    u32 i;

    for (i = 0; i < size; i++)
        hash = (hash * 33u) ^ data[i];
    return hash;
}

u32 Legacy3GcnBridge_CalculateChecksum(const void *data, u32 size)
{
    return UpdateBridgeHash(2166136261u, data, size);
}

static u16 CalculateSaveChecksum(const void *data, u16 size)
{
    u16 i;
    u32 checksum = 0;
    const u8 *ptr = data;

    for (i = 0; i < (size / 4); i++)
    {
        u32 word;
        memcpy(&word, ptr, sizeof(word));
        checksum += word;
        ptr += sizeof(word);
    }
    return ((checksum >> 16) + checksum);
}

static void ClearSectorBuffer(void)
{
    memset(&gSaveDataBuffer, 0, SECTOR_SIZE);
}

static bool8 ProgramSector(u16 sector)
{
    return ProgramFlashSectorAndVerify(sector, (u8 *)&gSaveDataBuffer) == 0;
}

static void WriteHeaderU32(u8 *p, u32 value)
{
    p[0] = value;
    p[1] = value >> 8;
    p[2] = value >> 16;
    p[3] = value >> 24;
}

static u32 ReadHeaderU32(const u8 *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24);
}

static bool8 CheckBackupHeader(const u8 *data, u8 *headerData)
{
    u32 magic, version, rawSize;

    if (headerData != NULL)
        memcpy(headerData, data, BRIDGE_BACKUP_HEADER_SIZE);
    magic = ReadHeaderU32(data);
    version = ReadHeaderU32(data + 4);
    rawSize = ReadHeaderU32(data + 8);
    return magic == BRIDGE_BACKUP_MAGIC
        && version == BRIDGE_BACKUP_VERSION
        && rawSize == LEGACY3_EON_RAW_SIZE;
}

bool8 Legacy3GcnBridge_HasPendingBackup(void)
{
    ReadFlash(BRIDGE_BACKUP_FIRST_SECTOR, 0, (u8 *)&gSaveDataBuffer, SECTOR_SIZE);
    if (gSaveDataBuffer.signature != BRIDGE_BACKUP_SIGNATURE
     || gSaveDataBuffer.id != 0
     || gSaveDataBuffer.counter != BRIDGE_BACKUP_MAGIC)
        return FALSE;
    return CheckBackupHeader(gSaveDataBuffer.data, NULL);
}

u16 Legacy3GcnBridge_GetPendingTrainerIdSum(void)
{
    u16 sum = 0;
    u32 i;

    ReadFlash(BRIDGE_BACKUP_FIRST_SECTOR, 0, (u8 *)&gSaveDataBuffer, SECTOR_SIZE);
    for (i = 0; i < TRAINER_ID_LENGTH; i++)
        sum += gSaveDataBuffer.data[BRIDGE_BACKUP_HEADER_SIZE + 0x0A + i];
    return sum;
}

// Copies a section of the conceptual backup stream (header followed by the
// Eon raw save) into a contiguous destination.
static void CopyConceptualBackup(u32 streamOffset, u8 *dst, u32 size, const u8 *header,
                                 const u8 *sb2, const u8 *sb1, const u8 *storage, const u8 *sb3)
{
    u32 pos = streamOffset;
    u32 remaining = size;

    while (remaining > 0)
    {
        const u8 *src = NULL;
        u32 avail;

        if (pos < BRIDGE_BACKUP_HEADER_SIZE)
        {
            avail = BRIDGE_BACKUP_HEADER_SIZE - pos;
            if (avail > remaining)
                avail = remaining;
            src = header + pos;
        }
        else
        {
            u32 rawPos = pos - BRIDGE_BACKUP_HEADER_SIZE;
            if (rawPos < LEGACY3_EON_SB2_SIZE)
            {
                avail = LEGACY3_EON_SB2_SIZE - rawPos;
                src = sb2 + rawPos;
            }
            else if (rawPos < LEGACY3_EON_SB2_SIZE + LEGACY3_EON_SB1_SIZE)
            {
                avail = LEGACY3_EON_SB2_SIZE + LEGACY3_EON_SB1_SIZE - rawPos;
                src = sb1 + (rawPos - LEGACY3_EON_SB2_SIZE);
            }
            else if (rawPos < LEGACY3_EON_SB2_SIZE + LEGACY3_EON_SB1_SIZE + LEGACY3_EON_STORAGE_SIZE)
            {
                avail = LEGACY3_EON_SB2_SIZE + LEGACY3_EON_SB1_SIZE + LEGACY3_EON_STORAGE_SIZE - rawPos;
                src = storage + (rawPos - LEGACY3_EON_SB2_SIZE - LEGACY3_EON_SB1_SIZE);
            }
            else if (rawPos < LEGACY3_EON_RAW_SIZE)
            {
                avail = LEGACY3_EON_RAW_SIZE - rawPos;
                src = sb3 + (rawPos - LEGACY3_EON_SB2_SIZE - LEGACY3_EON_SB1_SIZE - LEGACY3_EON_STORAGE_SIZE);
            }
            else
            {
                avail = remaining;
                src = NULL;
            }
            if (src != NULL && avail > remaining)
                avail = remaining;
        }

        if (src != NULL)
        {
            memcpy(dst, src, avail);
        }
        else
        {
            memset(dst, 0, avail);
        }
        dst += avail;
        pos += avail;
        remaining -= avail;
    }
}

static bool8 WriteEonBackup(const u8 *sb2, const u8 *sb1, const u8 *storage, const u8 *sb3, u32 viewCounter)
{
    u8 header[BRIDGE_BACKUP_HEADER_SIZE];
    u32 hash = 2166136261u;
    u32 i;

    memset(header, 0, sizeof(header));
    hash = UpdateBridgeHash(hash, sb2, LEGACY3_EON_SB2_SIZE);
    hash = UpdateBridgeHash(hash, sb1, LEGACY3_EON_SB1_SIZE);
    hash = UpdateBridgeHash(hash, storage, LEGACY3_EON_STORAGE_SIZE);
    hash = UpdateBridgeHash(hash, sb3, LEGACY3_EON_SB3_SIZE);

    WriteHeaderU32(header + 0, BRIDGE_BACKUP_MAGIC);
    WriteHeaderU32(header + 4, BRIDGE_BACKUP_VERSION);
    WriteHeaderU32(header + 8, LEGACY3_EON_RAW_SIZE);
    WriteHeaderU32(header + 12, hash);
    WriteHeaderU32(header + 16, viewCounter);

    for (i = 0; i < BRIDGE_BACKUP_SECTORS; i++)
    {
        u8 *payload = (u8 *)&gSaveDataBuffer;

        ClearSectorBuffer();
        CopyConceptualBackup(i * BRIDGE_BACKUP_SECTOR_SIZE, payload, BRIDGE_BACKUP_SECTOR_SIZE,
                             header, sb2, sb1, storage, sb3);
        gSaveDataBuffer.id = i;
        gSaveDataBuffer.checksum = (u16)Legacy3GcnBridge_CalculateChecksum(payload, BRIDGE_BACKUP_SECTOR_SIZE);
        gSaveDataBuffer.signature = BRIDGE_BACKUP_SIGNATURE;
        gSaveDataBuffer.counter = BRIDGE_BACKUP_MAGIC;
        if (!ProgramSector(BRIDGE_BACKUP_FIRST_SECTOR + i))
            return FALSE;
    }
    return TRUE;
}

static void EraseEonBackup(void)
{
    u32 i;

    for (i = 0; i < BRIDGE_BACKUP_SECTORS; i++)
        EraseFlashSector(BRIDGE_BACKUP_FIRST_SECTOR + i);
}

static bool8 ReadEonBackup(u8 *eonRawOut, u8 *headerOut, u32 *viewCounterOut)
{
    u32 i;
    u32 filled = 0;

    for (i = 0; i < BRIDGE_BACKUP_SECTORS; i++)
    {
        u32 chunkPos = i * BRIDGE_BACKUP_SECTOR_SIZE;
        u32 chunkLen = BRIDGE_BACKUP_TOTAL_SIZE > chunkPos ? BRIDGE_BACKUP_TOTAL_SIZE - chunkPos : 0;
        const u8 *payload = (const u8 *)&gSaveDataBuffer;
        if (chunkLen > BRIDGE_BACKUP_SECTOR_SIZE)
            chunkLen = BRIDGE_BACKUP_SECTOR_SIZE;

        ReadFlash(BRIDGE_BACKUP_FIRST_SECTOR + i, 0, (u8 *)&gSaveDataBuffer, SECTOR_SIZE);
        if (gSaveDataBuffer.signature != BRIDGE_BACKUP_SIGNATURE
         || gSaveDataBuffer.id != i
         || gSaveDataBuffer.counter != BRIDGE_BACKUP_MAGIC)
            return FALSE;

        // Split the conceptual stream between header and raw data.
        if (chunkPos < BRIDGE_BACKUP_HEADER_SIZE)
        {
            u32 headerPart = BRIDGE_BACKUP_HEADER_SIZE - chunkPos;
            if (headerPart > chunkLen)
                headerPart = chunkLen;
            if (i == 0)
                memcpy(headerOut, payload, headerPart);
            if (chunkLen > headerPart)
            {
                u32 rawPart = chunkLen - headerPart;
                memcpy(eonRawOut + filled, payload + headerPart, rawPart);
                filled += rawPart;
            }
        }
        else
        {
            memcpy(eonRawOut + filled, payload, chunkLen);
            filled += chunkLen;
        }
    }

    if (filled != LEGACY3_EON_RAW_SIZE)
        return FALSE;
    if (!CheckBackupHeader(headerOut, NULL))
        return FALSE;
    if (ReadHeaderU32(headerOut + 12) != Legacy3GcnBridge_CalculateChecksum(eonRawOut, LEGACY3_EON_RAW_SIZE))
        return FALSE;
    *viewCounterOut = ReadHeaderU32(headerOut + 16);
    return TRUE;
}

static void GetVanillaSectorLayout(u32 id, u32 *rawOffset, u32 *size)
{
    static const u16 sOffsets[BRIDGE_VIEW_SECTOR_COUNT] =
    {
        0x0000,
        0x0F2C,
        0x0F2C + 0x0F80,
        0x0F2C + 0x1F00,
        0x0F2C + 0x2E80,
        0x0F2C + 0x3D88 + 0x0000,
        0x0F2C + 0x3D88 + 0x0F80,
        0x0F2C + 0x3D88 + 0x1F00,
        0x0F2C + 0x3D88 + 0x2E80,
        0x0F2C + 0x3D88 + 0x3E00,
        0x0F2C + 0x3D88 + 0x4D80,
        0x0F2C + 0x3D88 + 0x5D00,
        0x0F2C + 0x3D88 + 0x6C80,
        0x0F2C + 0x3D88 + 0x7C00,
    };
    static const u16 sSizes[BRIDGE_VIEW_SECTOR_COUNT] =
    {
        0x0F2C,
        0x0F80, 0x0F80, 0x0F80, 0x0F08,
        0x0F80, 0x0F80, 0x0F80, 0x0F80, 0x0F80, 0x0F80, 0x0F80, 0x0F80, 0x07D0,
    };

    *rawOffset = sOffsets[id];
    *size = sSizes[id];
}

static bool8 WriteVanillaView(const u8 *vanillaRaw, u32 viewCounter)
{
    u32 id;

    for (id = 0; id < BRIDGE_VIEW_SECTOR_COUNT; id++)
    {
        u32 offset, size;

        GetVanillaSectorLayout(id, &offset, &size);
        ClearSectorBuffer();
        memcpy(gSaveDataBuffer.data, vanillaRaw + offset, size);
        gSaveDataBuffer.id = id;
        gSaveDataBuffer.signature = SECTOR_SIGNATURE;
        gSaveDataBuffer.counter = viewCounter;
        gSaveDataBuffer.checksum = CalculateSaveChecksum(gSaveDataBuffer.data, size);
        if (!ProgramSector(BRIDGE_VIEW_FIRST_SECTOR + id))
            return FALSE;
    }
    return TRUE;
}

static bool8 FindValidVanillaView(u8 *physicalSlotOut, u8 sectorMap[BRIDGE_VIEW_SECTOR_COUNT], u32 *counterOut)
{
    s32 slot;
    bool8 anyValid = FALSE;
    u8 bestSlot = 0;
    u32 bestCounter = 0;
    u8 bestMap[BRIDGE_VIEW_SECTOR_COUNT];
    u32 slotIndex;

    memset(bestMap, 0, sizeof(bestMap));

    for (slot = 0; slot < NUM_SAVE_SLOTS; slot++)
    {
        bool8 has[BRIDGE_VIEW_SECTOR_COUNT];
        u8 map[BRIDGE_VIEW_SECTOR_COUNT];
        u32 counter = 0;
        bool8 valid = TRUE;

        memset(has, 0, sizeof(has));
        memset(map, 0, sizeof(map));

        for (slotIndex = 0; slotIndex < BRIDGE_VIEW_SECTOR_COUNT; slotIndex++)
        {
            u32 id, offset, size;
            u16 checksum;

            ReadFlash(slot * BRIDGE_VIEW_SECTOR_COUNT + slotIndex, 0, (u8 *)&gSaveDataBuffer, SECTOR_SIZE);
            if (gSaveDataBuffer.signature != SECTOR_SIGNATURE)
                continue;
            id = gSaveDataBuffer.id;
            if (id >= BRIDGE_VIEW_SECTOR_COUNT)
                continue;
            GetVanillaSectorLayout(id, &offset, &size);
            checksum = CalculateSaveChecksum(gSaveDataBuffer.data, size);
            if (gSaveDataBuffer.checksum != checksum)
                continue;
            has[id] = TRUE;
            map[id] = slotIndex;
            counter = gSaveDataBuffer.counter;
        }
        for (slotIndex = 0; slotIndex < BRIDGE_VIEW_SECTOR_COUNT; slotIndex++)
        {
            if (!has[slotIndex])
            {
                valid = FALSE;
                break;
            }
        }
        if (valid && (!anyValid || counter > bestCounter))
        {
            anyValid = TRUE;
            bestCounter = counter;
            bestSlot = slot;
            memcpy(bestMap, map, sizeof(bestMap));
        }
    }

    if (!anyValid)
        return FALSE;
    *physicalSlotOut = bestSlot;
    *counterOut = bestCounter;
    memcpy(sectorMap, bestMap, sizeof(bestMap));
    return TRUE;
}

static bool8 ReadVanillaView(u8 *vanillaRawOut, u32 *counterOut)
{
    u8 physicalSlot;
    u8 sectorMap[BRIDGE_VIEW_SECTOR_COUNT];
    u32 id;
    u32 counter;

    if (!FindValidVanillaView(&physicalSlot, sectorMap, &counter))
        return FALSE;

    for (id = 0; id < BRIDGE_VIEW_SECTOR_COUNT; id++)
    {
        u32 offset, size;

        GetVanillaSectorLayout(id, &offset, &size);
        ReadFlash(physicalSlot * BRIDGE_VIEW_SECTOR_COUNT + sectorMap[id], 0, (u8 *)&gSaveDataBuffer, SECTOR_SIZE);
        memcpy(vanillaRawOut + offset, gSaveDataBuffer.data, size);
    }
    *counterOut = counter;
    return TRUE;
}

static void GetEonSectorLayout(u32 id, u32 *rawOffset, u32 *size)
{
    static const u16 sOffsets[BRIDGE_VIEW_SECTOR_COUNT] =
    {
        0x0000,
        0x0F2C,
        0x0F2C + 0x0F80,
        0x0F2C + 0x1F00,
        0x0F2C + 0x2E80,
        0x0F2C + 0x3D94 + 0x0000,
        0x0F2C + 0x3D94 + 0x0F80,
        0x0F2C + 0x3D94 + 0x1F00,
        0x0F2C + 0x3D94 + 0x2E80,
        0x0F2C + 0x3D94 + 0x3E00,
        0x0F2C + 0x3D94 + 0x4D80,
        0x0F2C + 0x3D94 + 0x5D00,
        0x0F2C + 0x3D94 + 0x6C80,
        0x0F2C + 0x3D94 + 0x7C00,
    };
    static const u16 sSizes[BRIDGE_VIEW_SECTOR_COUNT] =
    {
        0x0F2C,
        0x0F80, 0x0F80, 0x0F80, 0x0F14,
        0x0F80, 0x0F80, 0x0F80, 0x0F80, 0x0F80, 0x0F80, 0x0F80, 0x0F80, 0x0960,
    };

    *rawOffset = sOffsets[id];
    *size = sSizes[id];
}

static bool8 WriteEonRawToSlot0(const u8 *eonRaw, u32 counter)
{
    u32 id;

    for (id = 0; id < BRIDGE_VIEW_SECTOR_COUNT; id++)
    {
        u32 offset, size;

        GetEonSectorLayout(id, &offset, &size);
        ClearSectorBuffer();
        memcpy(gSaveDataBuffer.data, eonRaw + offset, size);
        if (id == 0)
            memcpy(gSaveDataBuffer.saveBlock3Chunk, eonRaw + LEGACY3_EON_RAW_SB3_OFFSET, LEGACY3_EON_SB3_SIZE);
        gSaveDataBuffer.id = id;
        gSaveDataBuffer.signature = SECTOR_SIGNATURE;
        gSaveDataBuffer.counter = counter;
        gSaveDataBuffer.checksum = CalculateSaveChecksum(gSaveDataBuffer.data, size);
        if (!ProgramSector(BRIDGE_VIEW_FIRST_SECTOR + id))
            return FALSE;
    }
    return TRUE;
}

bool8 Legacy3GcnBridge_PrepareForGcn(void)
{
    u8 *vanillaRaw;
    u32 viewCounter;
    bool8 ok;

    if (gFlashMemoryPresent != TRUE)
        return FALSE;
    if (Legacy3GcnBridge_HasPendingBackup())
        return FALSE;

    SetSaveBlocksPointers(GetSaveBlocksPointersBaseOffset());
    ResetMenuAndMonGlobals();
    Save_ResetSaveCounters();
    LoadGameSave(SAVE_NORMAL);
    if (gSaveFileStatus != SAVE_STATUS_OK)
        return FALSE;

    vanillaRaw = Alloc(LEGACY3_VANILLA_RAW_SIZE);
    if (vanillaRaw == NULL)
        return FALSE;

    Legacy3GcnBridge_BuildVanilla(
        (const u8 *)gSaveBlock2Ptr,
        (const u8 *)gSaveBlock1Ptr,
        (const u8 *)gPokemonStoragePtr,
        (const u8 *)gSaveBlock3Ptr,
        vanillaRaw);

    viewCounter = gSaveCounter | 1u;
    ok = WriteEonBackup((const u8 *)gSaveBlock2Ptr, (const u8 *)gSaveBlock1Ptr,
                        (const u8 *)gPokemonStoragePtr, (const u8 *)gSaveBlock3Ptr, viewCounter);
    if (ok)
        ok = WriteVanillaView(vanillaRaw, viewCounter);
    if (!ok)
        EraseEonBackup();
    Free(vanillaRaw);
    return ok;
}

u8 Legacy3GcnBridge_ImportAndMerge(void)
{
    u8 *eonBuf;
    u8 *vanillaBuf;
    struct Legacy3GcnMergeScratch *scratch;
    u8 header[BRIDGE_BACKUP_HEADER_SIZE];
    u32 backupViewCounter = 0;
    u32 viewCounter = 0;
    u32 newCounter;
    bool8 ok;

    eonBuf = Alloc(LEGACY3_EON_RAW_SIZE);
    vanillaBuf = Alloc(LEGACY3_VANILLA_RAW_SIZE);
    scratch = Alloc(sizeof(struct Legacy3GcnMergeScratch));
    if (eonBuf == NULL || vanillaBuf == NULL || scratch == NULL)
    {
        if (eonBuf != NULL)
            Free(eonBuf);
        if (vanillaBuf != NULL)
            Free(vanillaBuf);
        if (scratch != NULL)
            Free(scratch);
        return SAVE_STATUS_ERROR;
    }

    ok = ReadEonBackup(eonBuf, header, &backupViewCounter);
    if (ok)
        ok = ReadVanillaView(vanillaBuf, &viewCounter);
    if (ok)
        ok = Legacy3GcnBridge_MergeVanilla(eonBuf, vanillaBuf, eonBuf, scratch);
    if (ok)
    {
        memcpy(gSaveBlock2Ptr, eonBuf + LEGACY3_EON_RAW_SB2_OFFSET, LEGACY3_EON_SB2_SIZE);
        memcpy(gSaveBlock1Ptr, eonBuf + LEGACY3_EON_RAW_SB1_OFFSET, LEGACY3_EON_SB1_SIZE);
        memcpy(gPokemonStoragePtr, eonBuf + LEGACY3_EON_RAW_STORAGE_OFFSET, LEGACY3_EON_STORAGE_SIZE);
        memcpy(gSaveBlock3Ptr, eonBuf + LEGACY3_EON_RAW_SB3_OFFSET, LEGACY3_EON_SB3_SIZE);

        newCounter = (viewCounter & ~1u) + 2u;
        ok = WriteEonRawToSlot0(eonBuf, newCounter);
        if (ok)
        {
            EraseEonBackup();
            gSaveCounter = newCounter;
            gLastSaveCounter = newCounter;
            gLastWrittenSector = 0;
            gLastKnownGoodSector = 0;
            gDamagedSaveSectors = 0;
        }
    }

    Free(scratch);
    Free(vanillaBuf);
    Free(eonBuf);
    (void)backupViewCounter;
    return ok ? SAVE_STATUS_OK : SAVE_STATUS_ERROR;
}
