#ifndef GUARD_TIME_CAPSULE_GB_PROTOCOL_H
#define GUARD_TIME_CAPSULE_GB_PROTOCOL_H

#include "global.h"
#include "time_capsule.h"

#define GB_PROTO_RESULT_ONGOING  0xFF

// Clock role of EonEmerald on the cable.  UNKNOWN is the initial state while
// the link layer probes the peer; SetRole/ResolveRole configure the tables
// for the negotiated role.
#define TIME_CAPSULE_ROLE_UNKNOWN 0
#define TIME_CAPSULE_ROLE_MASTER  1
#define TIME_CAPSULE_ROLE_SLAVE   2

void GbProtocol_Init(u8 room);
void GbProtocol_Update(void);
void GbProtocol_Shutdown(void);

bool8 GbProtocol_IsActive(void);
void GbProtocol_SetRole(u8 role);
void GbProtocol_ResolveRole(bool8 clockedInternally, u8 received);
u8 GbProtocol_GetRole(void);
bool8 GbProtocol_IsMaster(void);
void GbProtocol_SetWaitingAtSeat(bool8 waiting);
void GbProtocol_SetTradeMenuActive(bool8 active);
bool8 GbProtocol_IsReady(void);       // handshake + party exchange complete
bool8 GbProtocol_IsExchangeStarted(void); // the GB started the trade-menu exchange
bool8 GbProtocol_IsLinkEstablished(void); // generation + room selected
bool8 GbProtocol_IsError(void);
bool8 GbProtocol_IsFinished(void);    // clean exit complete
bool8 GbProtocol_IsExiting(void);    // the exit byte is being exchanged
bool8 GbProtocol_PeerLeft(void);     // the other game left the trade room
u8 GbProtocol_GetResult(void);
u8 GbProtocol_GetGeneration(void);

// Trade-menu interface (the GB side presents LINKCMD_* commands to trade.c).
// Called from the slave SIO IRQ: processes the externally clocked byte,
// refreshes the next wire byte and returns it so GbLink can re-arm SIODATA8
// before the GB master clocks the next byte.
u8 GbProtocol_OnSlaveByte(u8 rx);

bool8 GbProtocol_HasTradeCommand(void);
u16 GbProtocol_GetTradeCommand(void);
u16 GbProtocol_GetTradeArg(void);
void GbProtocol_ClearTradeCommand(void);
void GbProtocol_SendTradeCommand(u16 cmd, u16 arg);

// Post-trade handshake / loop.
void GbProtocol_StartSuccess(void);
bool8 GbProtocol_IsSuccessDone(void);
void GbProtocol_StartReexchange(void);
void GbProtocol_RebuildOutBufferIfIdle(void);
void GbProtocol_RequestExit(void);

#endif // GUARD_TIME_CAPSULE_GB_PROTOCOL_H
