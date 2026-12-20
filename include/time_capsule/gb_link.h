#ifndef GUARD_TIME_CAPSULE_GB_LINK_H
#define GUARD_TIME_CAPSULE_GB_LINK_H

#include "global.h"
#include "config/time_capsule.h"

// The Gen I/II link supports both clock roles:
//
//   - master (default): the GBA drives the link clock (normal 8-bit SIO,
//     internal clock), exactly like Pokemon-Gen3-to-GenX's VCOUNT-driven
//     master routine and Poke_Transporter_GB's LinkSPI in MASTER mode;
//   - slave: the GB drives the clock, so the GBA configures normal 8-bit SIO
//     with the external clock (no internal-clock bit) and preloads
//     REG_SIODATA8 before each GB clock pulse.  Once the role is resolved the
//     serial IRQ receives each byte, feeds the protocol and re-arms the next
//     outgoing byte immediately.
//
// The Gen I/II cable runs at 8192 bps, i.e. about one byte per millisecond
// (14 scanlines).  In master mode a transfer is started and collected inside a
// scanline window instead of once per frame: the GB only keeps its outgoing
// byte in SB for a fraction of a frame, so clocking once per frame would
// almost always read the "no data" byte (0xFE) and the handshake would never
// make progress.
//
// Transfers are still asynchronous: a transfer that the GB has not answered
// stays pending, so nothing is ever lost when the GB is a little late.
#define GB_LINK_ROLE_MASTER 0
#define GB_LINK_ROLE_SLAVE  1

void GbLink_Init(void);
void GbLink_Shutdown(void);

// Role switching.  GbLink_Init() starts in master mode for compatibility.
// GbLink_ListenAsSlave() configures external-clock polling without enabling
// the serial IRQ (used only during the initial role negotiation window).
// GbLink_SetRole() reconfigures the SIO registers, cancels any pending
// transfer and, for the slave role, enables the serial IRQ path.
void GbLink_SetRole(u8 role);
void GbLink_ListenAsSlave(void);
u8 GbLink_GetRole(void);
bool8 GbLink_IsSlave(void);

// Drops any half-finished transfer and reinitialises the SIO registers for the
// current role (used by the post-trade re-exchange restart).
void GbLink_ResetTransfer(void);

// TRUE while a started transfer is still waiting for the GB to clock back.
bool8 GbLink_IsBusy(void);

// Starts/arms a transfer.  Does nothing if one is already pending.  In slave
// mode this preloads REG_SIODATA8 and starts waiting for the external clock.
void GbLink_Start(u8 tx);

// Updates the preloaded byte of an already armed slave transfer when the
// protocol phase changes before the GB clocks it.
void GbLink_UpdateSlaveTx(u8 tx);

// Finishes a pending polled transfer.  Returns TRUE and stores the received
// byte when the GB clocked it back.  Not used once the slave serial IRQ path
// is active.
bool8 GbLink_Poll(u8 *rx);

// Masks/unmasks the slave serial IRQ around protocol state updates from the
// main thread.  Nested locks are supported.
void GbLink_LockSlaveIrq(void);
void GbLink_UnlockSlaveIrq(void);

// Spins until `lines` scanlines have elapsed.  Used to pace the master at the
// real 8192 bps byte time (14 scanlines), like `timed_wait_master`.
void GbLink_WaitLines(u16 lines);

// Samples the mGBA bridge's SI arming line for up to `lines` scanlines.
// Returns TRUE as soon as the GB has a byte armed for the next external-clock
// transfer.  Used only as a liveness probe while the session is waiting for
// the GB player (the normal transfer path clocks every slot without waiting).
bool8 GbLink_ProbePeerReady(u16 lines);

#if TIME_CAPSULE_DEBUG_LOG
void GbLink_LogDebug(void);
#endif

#endif // GUARD_TIME_CAPSULE_GB_LINK_H
