#ifndef GUARD_TIME_CAPSULE_H
#define GUARD_TIME_CAPSULE_H

#include "global.h"
#include "config/time_capsule.h"
#include "constants/time_capsule.h"

#define TIME_CAPSULE_GEN_NONE     0
#define TIME_CAPSULE_GEN_1        1
#define TIME_CAPSULE_GEN_2        2

// The Time Capsule session is active. trade.c/link.c use this to route the
// link calls through the GB backend instead of the GBA link.
extern bool8 gTimeCapsuleActive;
extern u8 gTimeCapsuleGeneration;
extern u8 gTimeCapsuleRoom;

void TimeCapsule_TryConnect(void);
void TimeCapsule_StartExchange(void);
void TimeCapsule_CloseLink(void);
void TimeCapsule_CheckParty(void);
void TimeCapsule_CheckPartyPreflight(void);
void TimeCapsule_StartBattle(void);
void TimeCapsule_DoWarp(void);
u8 TimeCapsule_GetEntrySpawnX(void);
void TimeCapsule_OnReturnToTradeRoom(void);
u16 TimeCapsule_GetAttendantLocalId(void);
void TimeCapsule_ConfigureTradeRoomPartner(void);
bool8 TimeCapsule_HandlePeerExitInRoom(void);
void TimeCapsule_LinkError(void);
void TimeCapsule_UpdateLink(void);
void TimeCapsule_PollBlocked(void);

#endif // GUARD_TIME_CAPSULE_H
