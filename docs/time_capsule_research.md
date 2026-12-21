# Time Capsule GBA ↔ Gen I/II — Research and Implementation Plan

> Research document for adding a **Time Capsule** to `pokeemerald-expansion`:
> a new NPC on the second floor of Pokémon Centers offering **Trade Center**
> and **Colosseum** against Pokémon Red/Blue/Yellow (Gen I) and
> Gold/Silver/Crystal (Gen II), using the GBA link port in Game Boy mode
> (Game Boy Color link cable).

This document does not implement anything by itself. Its purpose is to settle:

- the exact link protocol (handshake, room selection, party exchange, patch
  lists, trade menu, confirmation, exit);
- automatic Gen I vs Gen II detection;
- Pokémon conversion in both directions;
- compatibility checks and player-facing messages;
- concrete integration points in `pokeemerald-expansion`;
- the real feasibility of Colosseum;
- the test plan.

---

## Implementation status (2026-11-13)

The Trade Center is implemented and matches the reference projects:

| Area | Implementation | Reference analogue |
|---|---|---|
| Link/state machine | `src/time_capsule/gb_protocol.c` | `communicator.c`, `sio.c` |
| Wire block / patch list / parser | `src/time_capsule/gb_convert.c` | `sio_buffers.c` |
| Pokémon conversion / validation | `src/time_capsule/gb_mon.c` | `gen_converter.c`, `gen12_methods.c`, `party_handler.c` |
| Low-level GBA SIO | `src/time_capsule/gb_link.c` | `sio.c`, Poke_Transporter_GB `link_handler.cpp` |
| Trade menu ↔ GBA `trade.c` | `src/time_capsule/gb_trade_link.c` | `main.c` trade menu states |
| Generated tables | `src/data/time_capsule/tables.h`, `src/time_capsule/gb_tables.c`, `item_map.h` | `data/*.bin` |
| Table generators | `tools/time_capsule/generate_tables.py`, `generate_item_map.py` | — |
| Protocol simulator | `tools/time_capsule/tests/sim_protocol.py` | — |

The default link driver is a plain clock master: it starts one transfer per
byte slot and treats `0xFE` as "no data", exactly like the reference masters
(`Poke_Transporter_GB`'s `LinkSPI` with wait mode disabled and
`Pokemon-Gen3-to-Gen-X`'s `timed_sio_normal_master`).  Waiting for the GB's
slave-ready line (SI low) was tried and removed: Crystal arms SB only in its
serial IRQ for short windows, so gating on SI stretched every byte to ~5
frames and made the receptionist/start-trade phases intermittently time out.
The mGBA bridge now publishes the GBA's outgoing byte as soon as a transfer is
armed and no longer fakes an armed slave byte for a GB master probe, so the
GB's discovery master probe sees `0x01` immediately instead of relying on
catching a transient arm window.  The GBA also has **no handshake timeout**:
Crystal may spend time saving, walking to the console or waiting for its
player, and the GBA must not show its link error before the GB's own timeout.
Room-sync retries with `0xD0`/`0xD4` are accepted and answered with the GBA's
room byte.

By default EonEmerald starts in the **clock master** role (normal 8-bit SIO,
internal clock) and the GB is the **external-clock slave**, which keeps it
compatible with the mGBA `gblink` bridge in this repository.  The protocol
layer and simulator also support the **clock slave** role: the link driver
negotiates the role by clock ownership (`GbProtocol_ResolveRole()` /
`GbProtocol_SetRole()`) and selects the matching tables from
`Pokemon-Gen3-to-Gen-X/source/communicator.c`.  The SIO driver supports the
externally clocked slave path (external-clock normal 8-bit SIO + serial IRQ
re-arm) and live role negotiation; only the mGBA GB-master -> GBA-slave bridge
path (phase 3) remains.

The byte cadence of the master is paced by software at one exchange per ~12
scanlines (~0.9 ms, 8192 bps).  The master does not wait for SI before
clocking: an unarmed GB answers `0xFE`, the protocol ignores it and retries the
same outgoing byte on the next slot, so the GBA never runs ahead of the
protocol state.

The start-trade tables are the reference tables (master is the default):

```
master enter: send 0x01 0x61 0xD1 0x00      recv 0x61 0xD1 0x00 0x00
master start: send 0x75 0x75 0x76 0xFE 0xFE recv 0x75 0x00 0xFD 0xFE 0xFE
slave  enter: send 0x02 0x61 0xD1 0x00      recv 0x01 0x61 0xD1 0x00
slave  start: send 0x75 0x75 0x00 0x76 0x76 recv 0x75 0x75 0x76 0x76 0x76
```

The critical detail is that the GBA starts presenting `0x76` after receiving
the GB's `0x00` acknowledgement of action 5, not after receiving the GB's own
`0x76`.  `CheckLinkTimeout_Gen2` reads the previous exchange's byte, so the
latter loses the race and Crystal reports "Too much time has elapsed.".

The same one-byte delay exists after the trade.  The GBA enters the
anti-cloning success phase at the start of its trade animation (after the
trade menu has stored the final selection), presents only the exact `0x70|n`
success byte, and keeps it for twenty frames after the second sighting.
Crystal's animation can be shorter than Emerald's; starting the success phase
at the end of the GBA animation instead lets Crystal read the old `0x72` accept
byte as its success value and save before the GBA ever sees `0x70`.  When the
`CheckLinkTimeout` `0x75` arrives while the success phase is still active, a
guard ignores the stale `0x00` acknowledge until two action-5 bytes have been
seen.

---

## 0. Design decisions (summary)

### 0.1 One NPC, automatic detection (recommended)

**A single NPC** named “TIME CAPSULE” with **TRADE CENTER / COLOSSEUM / INFO /
EXIT** is enough for Gen I and Gen II. The protocol already tells us who is on
the other end:

| Byte sent by the GB game | Interpretation | Mode the GBA must use |
|---|---|---|
| `0x60` | Gen I (RBY Cable Club) | **Gen I**: Gen I party format, 151 species / 165 moves, no Eggs, no real held items |
| `0x61` | Gen II (GSC Trade Center) | **Gen II**: Gen II party format, 251 species / 251 moves, Eggs allowed, mail block present |

Therefore:

- **Crystal connects from any Pokémon Center**, using its **normal Trade
  Center**. To Crystal, the GBA looks like **another Gen II game** (another
  Crystal). The Ecruteak Time Capsule receptionist is not needed.
- **Red/Blue/Yellow connect from the Cable Club of any Pokémon Center**. To
  RBY, the GBA looks like **another Gen I game**.
- The strict Gen I rules apply only when the detected peer is Gen I. Crystal
  uses the more permissive Gen II profile.

This avoids asking the player to choose a generation before connecting and
avoids two NPCs. “Time Capsule” is the Emerald-side feature name; underneath it
is a normal GB link using the profile of the detected generation.

### 0.2 Alternative: two NPCs / forced modes

The forced-generation parameter was removed from the final API: the current
`GbProtocol_Init(room)` auto-detects Gen I vs Gen II from the first unambiguous
byte (`0x60`/`0xD4`/`0xD5` vs `0x61`/`0xD1`/`0x75`).  If a second NPC is wanted
later, it can pass a generation flag and restrict the profile; the protocol
itself does not need to change.


### 0.3 Colosseum: phase 2

Trade Center is entirely feasible with the work in this document.
**Colosseum against Gen I/II is a separate project**: the link protocol is not
enough; the GBA would have to reimplement the Gen II battle engine (and another
one for Gen I), because both games simulate the battle locally and only exchange
actions. See §7.

For the first release we can:

- add the `COLOSSEUM` option but show “The COLOSSEUM link to the past is not
  ready yet.”; or
- hide it behind `TIME_CAPSULE_COLOSSEUM_ENABLED` (default `FALSE`).

---

## 1. What each reference project provides

### 1.1 `Pokemon-Gen3-to-Gen-X` (Lorenzooone) — **primary reference**

A GBA homebrew that **already implements the real link against unmodified
Gen I/II cartridges**. It is the best source for the protocol and the SIO layer.

Key files:

| File | Contents |
|---|---|
| `source/sio.c`, `include/sio.h` | Normal 8-bit SIO driver, master/slave, IRQ. |
| `source/communicator.c` | Gen I/Gen II handshake and trade-menu state machine. |
| `source/sio_buffers.c`, `include/sio_buffers.h` | Exact Gen I/II block layouts, patch lists, mail. |
| `source/gen_converter.c` | Gen3 ↔ Gen1/Gen2 conversion (species, moves, items, EVs, IVs, exp, text). |
| `source/gen12_methods.c` | Gender, shininess, Unown, stats, levels, Pokérus, names. |
| `source/pid_iv_tid.c` | Legal PID/IV generation preserving nature, gender, shininess and Unown. |
| `source/text_handler.c` | Gen3 ↔ Gen1/2 charset tables. |
| `data/*.bin` | Tables: Gen1 species, items, text, exp, stats, etc. |

**MIT licensed**, so it can be reused/ported with attribution.

### 1.2 `Poke_Transporter_GB` (GearsProgress / Striaton Lab)

A **one-way** Gen I/II → Gen III transfer based on **ACE payloads** injected
into the GB game. It is not the model for a bidirectional Time Capsule, but it
provides:

- the **PCCS** conversion spec (used by the project);
- the `LinkSPI.hpp` driver from `gba-link-connection`;
- hardware notes (GBC cable, voltages, EZ Flash, multiboot);
- confirmation that a GBA in GBA mode can talk to a GB/GBC through the link
  port using a **Game Boy Color link cable**.

**Do not copy the ACE approach**: it depends on the GB ROM version, does not
work with bootlegs, and is not a normal link. The Time Capsule should use the
standard trade protocol, like `Pokemon-Gen3-to-Gen-X`.

### 1.3 `PokemonGB_Online_Trades_and_Battles`

Python implementation of the Gen I/II link protocol (trade and battle) for
online play. Very useful as a **second source** and to understand:

- `utilities/gsc_trading.py`, `gsc_trading_data_utils.py`;
- `utilities/rby_trading.py`, `rby_trading_data_utils.py`;
- `utilities/gsc_battling.py`, `rby_battling.py`;
- `notes/gsc_trading_notes.txt`, `notes/gsc_battling_notes.txt`.

It confirms sequences such as:
`0x01` first connection, `0xFE` wait, `0x61` saved, `0xD1/0xD2` room,
`0x75/0x76` trade start, `0xFD` sync, `0x70-0x75` Pokémon selection,
`0x71` no trade, `0x72` trade, `0x7F` exit.

### 1.4 `pokecrystal` / `pokered`

The **authoritative source** for the GB side: which bytes the game sends, what
it expects, how the Time Capsule validates Pokémon, and which restrictions it
applies.

Key files:

- `pokecrystal/home/serial.asm` — serial ISR, byte exchange, timeouts.
- `pokecrystal/engine/link/link.asm` — connection, `LinkCommunications`, trade
  menu, success byte, `Gen2ToGen1LinkComms`.
- `pokecrystal/engine/link/link_trade.asm` — trade UI.
- `pokecrystal/engine/link/time_capsule.asm` — `ValidateOTTrademon`,
  `CheckAnyOtherAliveMonsForTrade`.
- `pokecrystal/maps/Pokecenter2F.asm` — `CheckTimeCapsuleCompatibility`,
  rejection messages, Time Capsule NPC.
- `pokered/home/serial.asm` — Gen I byte exchange.
- `pokered/engine/link/cable_club.asm` — Gen I trade.
- `pokered/engine/menus/main_menu.asm` — `LinkMenu` (Gen I room selection).

### 1.5 `gba-link-connection`

Reference for SIO registers and 8-bit/32-bit normal mode. The copy included in
this repo (`gba-link-connection/`) is C++ and designed for tonc/libtonc, not for
`pokeemerald-expansion`. **Do not compile it as-is**; use it as a reference to
write the C driver.

---

## 2. Physical layer: GBA ↔ Game Boy through the link port

### 2.1 Hardware

- **Game Boy Color link cable**. A GBA link cable will not work; the GBA cable
  is wired for the GBA protocol (SD) and not for the GB link.
- The GBA must be running the game in **GBA mode** (not CGB mode). The GBA link
  port in GBA mode can use normal 8-bit SIO, which is compatible with the
  GB/CGB shift register.
- Voltages: GBA 3.3 V, GB 5 V. The community (Goppier, Poke_Transporter)
  confirms that a GBC cable does not damage either system; it is still
  officially unsupported hardware.
- Do not use the GBA Wireless Adapter or a GBA link cable. The game must
  disable RFU/GBA link during the session.

### 2.2 Clock roles: master default and slave protocol support

The GBA normal SIO can run at **8192, 16384, 262144 or 524288 bps** with the
internal clock (SIOCNT bits 1:0), or it can accept an external clock.  The
GB/CGB Gen I/II games use **8192 bps** when they are the clock master.

On real hardware both roles work:

- **GBA slave / GB master**: the GB clocks one byte every ~0.98 ms; this is the
  default role of `Pokemon-Gen3-to-Gen-X` (`master = 0`).
- **GBA master / GB slave**: normal 8-bit mode with the internal clock runs at
  8192 bps (bits 1:0 = 0), i.e. one byte per ~1 ms.  The game software presents
  one byte per ~12 scanlines (~0.9 ms), matching that rate, so the GB has the
  rest of the byte time to service its serial IRQ.  The GB accepts the external
  clock in its normal 8192 bps mode.  This is the `master = 1` role of
  `Pokemon-Gen3-to-Gen-X` and the role currently implemented by the mGBA
  `gblink` bridge in this repository.

The protocol layer (`src/time_capsule/gb_protocol.c`) and the SIO driver
(`src/time_capsule/gb_link.c`) implement both roles:
- `TIME_CAPSULE_ROLE_UNKNOWN` starts a bounded slave-listening negotiation
  window: it arms external-clock polling with `SEND_NO_INFO` for up to 12
  frames and accepts a real externally clocked byte as the GB-master probe.
  If none arrives it falls back to the historical master role (`0x01` probe);
- `GbProtocol_ResolveRole(clockedInternally, received)` selects master when
  the probe was clocked internally, slave when the GB clocked it, and swaps the
  Gen II enter/start tables;
- slave `communicate_buffer()` follows the reference `is_master = 0` path,
  including the one-byte `base_pos_out` offset and the last-chunk completion at
  `size - base_pos_out`;
- in slave mode the protocol never initiates `0x75`; it answers `0x02` to the
  discovery probe and waits for the GB master's `0x75`, Gen I `0x60` and
  room-sync bytes;
- once resolved to slave, `GbLink` configures normal 8-bit SIO with external
  clock, preloads `SIODATA8`, and services each GB clock with the serial IRQ:
  `GbProtocol_OnSlaveByte()` runs the protocol byte and returns the next byte
  that is immediately re-armed for the following GB pulse;
- `GbLink_Shutdown()` masks/clears the serial IRQ, restores the saved serial
  callback/IE state and restores the original `REG_RCNT`/`REG_SIOCNT`/
  `REG_SIODATA8` snapshot, so a clean room exit leaves GBA SIO as it was before
  the Time Capsule session.  The mGBA bridge still auto-completes GBA
  external-clock starts in phase 2; phase 3 will propagate the GB clock pulse
  itself.  The negotiation timeout settles on master when the bridge auto-
  completes the listen transfer too quickly to be a real GB clock.

The software master paces the transfers with `GbLink_WaitLines(12)` (~0.9 ms),
so the GB sees the same effective 8192 bps as with a GB master.  The GB is told
to use the external clock by sending `0x01` as the first establishment byte
(see the discovery sequence in §3.1).

### 2.3 Registers and configuration

For the GBA:

```c
// Master (polled start bit):
REG_RCNT   = 0;                                  // Normal mode
REG_SIOCNT = SIO_8BIT_MODE | 0x0001;             // 8-bit, internal clock (master)
REG_SIODATA8 = tx;
REG_SIOCNT |= SIO_START;                         // one exchange, polled

// Slave (GB master drives the clock):
REG_RCNT   = 0;                                  // Normal mode
REG_SIOCNT = SIO_8BIT_MODE;                      // 8-bit, external clock, no bit 0
REG_SIODATA8 = tx;                               // preload before the GB pulse
REG_SIOCNT = SIO_8BIT_MODE | SIO_INTR_ENABLE | SIO_START;
// serial IRQ: read received SIODATA8, call GbProtocol_OnSlaveByte(),
// write next tx to SIODATA8 and re-arm START|IRQ.
```

- `SIO_8BIT_MODE` = `0x0000`.
- Bit 0 = internal clock (master); cleared for the externally clocked slave.
- Bit 14 (`SIO_INTR_ENABLE`) enables the serial IRQ used by the slave path.
- Bit 2 (`SI`) is the slave-ready line driven by the GB while it has a byte
  armed in `SB`.  It is not used to gate transfers: the GB arms during short
  windows in its serial IRQ and waiting for SI reduced the link to about one
  byte every five frames.  The reference masters (`Poke_Transporter_GB`
  `LinkSPI` with wait mode disabled, `timed_sio_normal_master`) clock
  continuously instead.
- Bit 7 (`SIO_START`) is set to start the transfer; it clears itself after
  8 bits.  The game polls it (`GbLink_Poll`), so no serial IRQ is used and the
  VBlank handler is untouched.
- Each slot waits `GbLink_WaitLines(12)` and starts a transfer.  The GB's IRQ
  arms the next byte in the meantime; an unarmed slot returns `0xFE` and is
  ignored.

`GbLink_Poll` returns `0xFE` (SERIAL_NO_DATA_BYTE) when the GB had not armed a
byte for that exchange; the protocol ignores it exactly like the reference and
keeps presenting the same outgoing byte until a real exchange happens.

### 2.4 Real-time behaviour and VBlank risk

At 8192 bps, one byte takes **≈0.98 ms**.  With the GBA as master the hardware
shift is ~30 µs, but the software intentionally spaces the bytes to ~1 ms so the
GB's game code (which uses `DelayFrame` between exchanges and has a
`wLinkByteTimeout` counter) behaves as on a GB-to-GB link.

Design measures actually used:

- Master mode has no serial IRQ: `GbLink_Poll` polls `SIO_START` from the
  main-loop pump.  Slave mode uses the serial IRQ path to re-arm the next
  outgoing byte immediately; frame-boundary protocol updates mask that IRQ with
  `GbLink_LockSlaveIrq()`/`GbLink_UnlockSlaveIrq()` to avoid races with the
  ISR.  The initial role-negotiation listen window uses polled external-clock
  completion with a two-scanline settle filter so the legacy mGBA bridge's
  ~512-cycle auto-completion cannot masquerade as a GB master clock.
- `TimeCapsule_UpdateLink()` pumps the protocol once per frame from
  `AgbMainLoop`, outside the task system.  Map loads, `InitTradeMenu()` and
  `CB2_LinkTrade()` call `ResetTasks()`; the pump no longer depends on a task
  surviving those resets, so the GB never loses its clock during the warp,
  animation, evolution or save.
- The GBA save is performed while the protocol is paused (`0xFE`), so the GB is
  never streamed during flash writes.
- The GBA clocks every slot without waiting for SI.  In the mGBA bridge an
  armed GB byte and the GBA's outgoing byte are exchanged atomically; unarmed
  slots return `0xFE` without advancing either side's protocol, so the GBA
  cannot run ahead of the GB.  Gating on SI instead missed Crystal's short
  arm windows and reduced throughput to ~1 byte per 5 frames.
- The mGBA bridge latches the GBA's `SIODATA8` as soon as a transfer starts, so
  a GB discovery master probe sees `0x01` immediately.  A GB master probe
  completes locally (the GB does not wait for a GBA clock) and only leaves its
  probe byte pending for the GBA's next slot, so the GBA still sees the
  `0x01`/`0x02` restart byte without the two sides consuming a stale half
  transfer.
- The initial discovery, receptionist, room sync and start-trade phases have
  no GBA-side timeout.  The GB controls those phases (it may be saving, walking
  to the console or waiting for its player) and has its own link timeout; the
  GBA player can always cancel with B.  Only the streaming block exchange is
  guarded for liveness.

### 2.5 Streaming vs. state machine

The implementation follows option 2 of the original plan: the exchange is
polled from the main loop, not from a serial IRQ.  `GbProtocol_Update()` performs
up to six exchanges per frame (`GB_LINK_BYTES_FRAME`, 72 scanlines), each one
paced by 12 scanlines (~0.9 ms, matching the reference's `VCOUNT_WAIT_TIME_NS`).
A 14-exchange burst consumed 168 of 228 scanlines and pushed the game loop
past VBlank, slowing animations/saves relative to Crystal's timeouts; six
leaves 156 scanlines for the rest of the frame.  The state machine and the
stream buffers are in EWRAM; the low-level SIO driver is in `gb_link.c`.


---

## 3. Link protocol

> All sequences are verified against `pokecrystal`/`pokered` and
> `Pokemon-Gen3-to-Gen-X`. Bytes are those travelling over the cable.

### 3.1 Initial connection

The GB game alternates between `0x01` and `0x02` during discovery:

- `0x01` = “use the external clock” (the sender is the clock master),
- `0x02` = “use the internal clock” (the sender asks the other side to be the
  master / the sender is the slave).

The implementation uses the **GBA as clock master**, so the GBA sends **`0x01`**
continuously (the value that tells the GB to use the external clock).  When the
GB is in its internal-clock probe phase, the mGBA GB driver clocks that `0x01`
into the GB, and Crystal sets `hSerialConnectionStatus = USING_EXTERNAL_CLOCK`.
The GBA may receive the GB's `0x02`/`0x01` probes; it ignores them in
`GB_STATE_CONNECT`.

Typical Gen II sequence (`WaitForLinkedFriend`):

```
GB   -> 0x02 (slave probe) ... timeout ...
GB   -> 0x01 (master probe)
GBA  -> 0x01
GB   -> hSerialConnectionStatus = USING_EXTERNAL_CLOCK
GB   -> 0x00, 0x00   (LinkDataReceived x2)
```

Typical Gen I sequence (`CableClubNPC`):

```
GB   -> 0x02 (slave probe) ... timeout ...
GB   -> 0x01 (master probe)
GBA  -> 0x01
GB   -> 0x00, 0x00   (Serial_SendZeroByte x2)
```

When EonEmerald is the **clock slave** (the GB is the master), the discover
exchange is reversed:

```
GB   -> 0x01 (master probe)
GBA  -> 0xFE (initial preload) -> 0x02 (slave response)
GB   -> 0x00, 0x00   (LinkDataReceived / Serial_SendZeroByte x2, ignored)
GB   -> 0x61 (Gen II receptionist action 1)  / 0x60 (Gen I nybble)
```

The first Gen II marker enters the slave enter table at index 1 (the 0x01
establish byte was already consumed by the probe) and is not consumed itself:
the GB repeats `0x61` while its `LinkTransfer` waits.  The slave table then
answers the room byte and the `0x00` ack.

The GBA sends `0xFE` ("no data") when it has nothing to say. The GB ignores
`0xFE` in the sync routines.

### 3.2 Generation detection

After connection and the `0x00` bytes:

| Game | Byte sent | What it expects |
|---|---|---|
| Gen I (RBY) | `0x60` (`Serial_SyncAndExchangeNybble`) | high nibble `0x60` |
| Gen II (GSC) | `0x61` (`CheckLinkTimeout_Receptionist`) | high nibble `0x60` |

The GBA:

- if it receives `0x60` → **Gen I**, reply `0x60`;
- if it receives `0x61` → **Gen II**, reply `0x61`;
- if it receives `0x61` but we want to force GSC's Time Capsule mode (only for
  the two-NPC alternative), reply `0x00`. GSC interprets
  `wOtherPlayerLinkMode == 0` as “linked to a Gen I game” and, if the player is
  at the Time Capsule receptionist, enters Time Capsule mode; at the normal
  Trade Center it shows “You can't link to the past here”.

**For the normal case (Crystal from any Pokémon Center) always reply `0x61`.**
Crystal sees a normal Gen II partner.

### 3.3 Room selection

#### Gen II

`CheckBothSelectedSameRoom` → `Link_EnsureSync(wChosenCableClubRoom)`:

| Room | `wChosenCableClubRoom` | Byte sent/expected |
|---|---|---|
| Trade Center | 1 | `0xD1` |
| Colosseum | 2 | `0xD2` |
| None | 0 | `0xD0` |

The GBA replies with the same room byte. GSC then sends two `0x00`
(`LinkDataReceived` x2); the GBA replies `0x00`.

`Link_EnsureSync` only checks the **high nibble** of the two received bytes
(`and $f0; cp $d0`), and Crystal retries the same call with `0xD0` (no room
selected) and, in `EnterTimeCapsule`, with `0xD4`.  The GBA therefore accepts
any `0xD0..0xDF` byte as a room-sync byte and answers with its own room byte
(`0xD0 | room`).  It only reports `TIME_CAPSULE_ERR_WRONG_ROOM` when a real
`0xD1`/`0xD2` selects a different trade room.

If the rooms differ, GSC shows “Incompatible rooms were chosen.” and closes.

#### Gen I

`LinkMenu` sends `0xD0 + menuItem + (A ? 4 : 8)`:

| Room | Button | Byte |
|---|---|---|
| Trade Center (item 0) | A | `0xD4` |
| Colosseum (item 1) | A | `0xD5` |
| Cancel (item 2) | A | `0xD6` |

The GBA replies `0xD4` or `0xD5`. If the GB is master, its choice wins.

### 3.4 Timeout / “are you ready?” check before the exchange

#### Gen II (Trade Center and Colosseum)

`CheckLinkTimeout_Gen2` (called from `LinkCommunications`):

- `wPlayerLinkAction = 5` → sends `base + 5`
- `wLinkTimeoutFrames = 3` frames → `Link_CheckCommunicationError` →
  `WaitLinkTransfer` (send action 5, receive the peer's action 5)
- busy-wait ~`0xFFFF` cycles
- check `wOtherPlayerLinkMode == 5`
- `wPlayerLinkAction = 6` → sends `base + 6`
- `wLinkTimeoutFrames = 0x0132` frames → `WaitLinkTransfer` (send action 6,
  receive the peer's action 6)
- check `wOtherPlayerLinkMode == 6`

`base` depends on `wLinkMode`:

| Mode | Base | Bytes |
|---|---|---|
| Trade Center (`LINK_TRADECENTER`) | `0x70` | `0x75`, `0x76` |
| Colosseum (`LINK_COLOSSEUM`) | `0x80` | `0x85`, `0x86` |

The master table from `communicator.c` (the GBA is master) is:

```
send 0x75 0x75 0x76 0xFE 0xFE
recv 0x75 0x00 0xFD 0xFE 0xFE
```

The slave row (the GB is master) is shifted by one byte:

```
send 0x75 0x75 0x00 0x76 0x76
recv 0x75 0x75 0x76 0x76 0x76
```

In slave mode `TcStartTrade` waits for the GB master's `0x75` (the slave never
initiates `CheckLinkTimeout`), and the transfer phase keeps the reference
`base_pos_out = 1` offset: after the first non-`0xFD` data byte the last chunk
completes at `size - 1` bytes.  The simulator's `test_slave_gen2_full` and
`test_slave_communicate_variants` cover both Gen II and Gen I chunk sizes.

The key timing detail: the GB's `WaitLinkTransfer` returns as soon as
`wOtherPlayerLinkAction != 0xFF`, and it reads `hSerialReceive` (the byte of the
**previous** exchange, because the GB is the external-clock slave).  If the GBA
waits for the GB's `0x76` before presenting its own, the GB reads the old
`0x75`, fails the action-6 check and restarts `CheckLinkTimeout_Gen2`; Crystal
then reports “Too much time has elapsed.”.

Therefore the GBA must start sending `0x76` when it receives the GB's `0x00`
acknowledgement of action 5 (the `sends[2]` entry), during the acknowledge
phase of the first `WaitLinkTransfer`.  By the time the GB checks action 6,
`hSerialReceive` already contains `0x76`.

#### Gen I

`Serial_SyncAndExchangeNybble` (base `0x60`):

- the GBA sends `0x60`, expects `0x60`;
- then `0x60`, expects `0xFD` (start of the random-number block);
- then the bulk exchange begins.

Gen I never verifies the anti-cloning byte; its re-exchange after a trade jumps
straight back into `Gen2ToGen1LinkComms`, which sends `0x60` and then the `0xFD`
preamble.


### 3.5 Bulk data exchange

After the check, the GB game calls `Serial_ExchangeBytes` for:

1. **Random numbers**: `7 × 0xFD` + **10 random bytes** (< `0xFD`).
2. **Party block** (see §3.6).
3. **Patch list**: `3 × 0xFD` + offsets + `0xFF` + padding up to **200 bytes**.
4. **Mail block** (Gen II Trade Center only): `5 × 0x20` + messages + metadata +
   patch set (see §3.8).

`Serial_ExchangeBytes` ignores received bytes until it sees `0xFD` (preamble).
Therefore the GBA must start each block with the correct `0xFD` bytes.
`0xFE` means “no data”: **it must never appear as real data**. That is what the
**patch list** is for.

The GBA's SYN phase counts the GB's preamble bytes and only starts sending the
payload after the real preamble.  The first chunk keeps the reference's
three-byte minimum (the start table and the SYN state already consume the first
two FD bytes of Crystal's seven-byte RN preamble).  The party chunk requires
its full six bytes, so an idle `0x00` after a partial preamble cannot start the
next chunk early; the patch chunk uses its three bytes.  `StartReexchange` also
stops and restarts the SIO transfer, like the reference's
`stop_transfer`/`start_transfer`, so a stale armed byte from the previous block
is not counted as the first byte of the next one.

#### Sizes and timings

| Block | Gen II | Gen I |
|---|---:|---:|
| RN (7 + 10) | 17 | 17 |
| Party (6 preamble + data) | 450 | 424 |
| Patch list | 200 | 200 |
| Mail (Gen II Trade Center only) | 390 | — |
| **Total Trade Center** | **1057 B** | **641 B** |
| **Total Colosseum** | **667 B** | **641 B** |
| Approx. time at 8192 bps | ~1.0 s | ~0.6 s |

(Cable time only; the GB adds pauses and `DelayFrame`.)

### 3.6 Party block: exact layouts

#### Gen II (444 bytes + 6 preamble)

```
6 × 0xFD
trainer name        11 bytes  (Gen II charset, terminator 0x50)
party count          1 byte
species list         6 bytes  (Gen II index; 0xFD = Egg; 0xFF = empty)
terminator           1 byte   (0xFF)
trainer OT ID        2 bytes  (big-endian)
party mons           6 × 48 bytes
OT names             6 × 11 bytes
nicknames            6 × 11 bytes
padding              3 bytes
```

`struct gen2_mon_data` (48 bytes, big-endian on the wire):

| Offset | Field |
|---:|---|
| 0 | species |
| 1 | item |
| 2-5 | moves[4] |
| 6-7 | OT ID |
| 8-10 | exp[3] (big-endian) |
| 11-20 | stat exp[5] (5 × u16 big-endian) |
| 21-22 | DVs (u16 big-endian) |
| 23-26 | PP[4] |
| 27 | happiness |
| 28 | Pokérus |
| 29-30 | caught data (byte0 = time<<6 \| level; byte1 = gender<<7 \| location) |
| 31 | level |
| 32 | status |
| 33 | unused |
| 34-35 | current HP |
| 36-37 | max HP |
| 38-39 | attack |
| 40-41 | defense |
| 42-43 | speed |
| 44-45 | Sp. Atk |
| 46-47 | Sp. Def |

#### Gen I (418 bytes + 6 preamble)

```
6 × 0xFD
trainer name        11 bytes  (Gen I charset, terminator 0x50)
party count          1 byte
species list         6 bytes  (Gen I internal index; 0xFF = empty)
terminator           1 byte   (0xFF)
party mons           6 × 44 bytes
OT names             6 × 11 bytes
nicknames            6 × 11 bytes
padding              3 bytes
```

`struct gen1_mon_data` (44 bytes, big-endian on the wire):

| Offset | Field |
|---:|---|
| 0 | species (Gen I internal index) |
| 1-2 | current HP |
| 3 | box level |
| 4 | status |
| 5 | type 1 |
| 6 | type 2 |
| 7 | catch rate (reused as “item” for the Gen II↔Gen I trade) |
| 8-11 | moves[4] |
| 12-13 | OT ID |
| 14-16 | exp[3] |
| 17-26 | stat exp[5] |
| 27-28 | DVs |
| 29-32 | PP[4] |
| 33 | level |
| 34-43 | stats[5] (HP, Atk, Def, Spe, Special) |

> **Gen I note:** byte 7 is “catch rate”, not an item. When GSC trades with
> RBY, it copies the Gen II item byte into that field unchanged; on the way
> back, that byte is interpreted as the item again. This is the trick that lets
> items “survive” the Time Capsule. Our converter can do the same.

### 3.7 Patch list

The byte `0xFE` cannot be sent as data (it means “no data”). The GB game:

1. walks the data block;
2. replaces every `0xFE` with `0xFF` and records its offset in the patch list;
3. sends the patch list after the block.

The GBA must:

- **on send**: do the same with its block (replace `0xFE` → `0xFF` and build the
  patch list);
- **on receive**: apply the GB's patch list to restore the `0xFE` bytes.

Patch list format (200 bytes):

```
3 × 0xFD
part 1 offsets (offsets 1..0xFC)
0xFF
part 2 offsets (offsets > 0xFC)
0xFF
padding up to 200 bytes
```

Offsets are 1-based from the start of the data block (after the preamble).
`Pokemon-Gen3-to-Gen-X` has `prepare_patch_set()` and `apply_patch_set()` in
`source/sio_buffers.c`; they can be ported directly.

### 3.8 Mail block (Gen II Trade Center only)

GSC sends mail **only** in `LINK_TRADECENTER` (not Colosseum, not Gen I):

```
5 × 0x20
messages:   6 × 33 bytes  (MAIL_MSG_LENGTH 32 + 1)
metadata:   6 × 14 bytes  (MAIL_STRUCT_LENGTH 0x2F - 33)
patch set:  (6 × 17 + 1) bytes = 103
```

Total: `5 + 198 + 84 + 103 = 390` bytes.

If no Pokémon is holding mail, a valid “empty” block can be sent: messages and
metadata zeroed, patch set starting with `0xFF`. GSC accepts it.

Gen I and Colosseum have **no mail block**.

### 3.9 Trade menu

After the party exchange, the GB game enters the trade menu. It already has the
other side's party; only **indices** are exchanged.

#### Gen II (base `0x70`)

| Action | Byte |
|---|---|
| Offer Pokémon `i` (0-5) | `0x70 + i` |
| No trade / decline | `0x71` |
| Accept trade | `0x72` |
| Exit / cancel session | `0x7F` |
| “No data” / idle | `0xFE` |

#### Gen I (base `0x60`)

| Action | Byte |
|---|---|
| Offer Pokémon `i` (0-5) | `0x60 + i` |
| No trade / decline | `0x61` |
| Accept trade | `0x62` |
| Exit / cancel session | `0x6F` |
| “No data” / idle | `0xFE` |

The GBA must send `0xFE` while the player has not chosen anything. The GB
repeats its byte until it receives a byte with the correct high nibble, so the
menu is not time-critical.

#### Confirmation order and the 0x71/0x72 ambiguity

Crystal records the last `0x7X` byte it reads during its selection exchange as
the partner's party slot, and on its confirmation screen it treats `0x71` as
cancel and every other `0x7X` as accept.  The GBA therefore uses two waiting
states:

- The detection exchange is the **last** one that presents our offer.  As soon
  as the partner's offer has been seen twice, switch the wire to `0xFE`.  If
  the offer (`0x70+slot`) stayed on the wire, Crystal's confirmation exchange
  would read it as an accept and start the trade before the GBA player has
  confirmed.  This was the cause of the "Crystal trades alone" bug: the log
  showed `0x70` being clocked while the GBA was still in `WAIT_ACK`.
- `TC_TRADE_WAIT_ACK`: both offers are known, but Crystal is still in its ten
  receive + ten acknowledge selection frames.  Send `0xFE` and hold any early
  GBA confirmation (`sAcceptPending`) until the first `0x00` acknowledge,
  then switch to `TC_TRADE_WAIT_CONFIRM`.  In this phase **only `0x00` is
  meaningful**: the repeated `0x7X` is still Crystal's selection byte and is
  ignored, so a `0x72` here cannot be mistaken for an accept.  If the `0x00`
  is lost, the bounded byte counter moves on to the confirmation phase, where
  the repeated answer is picked up normally.
- `TC_TRADE_WAIT_CONFIRM`: send `0xFE`, which `WaitLinkTransfer` ignores.
  Crystal may confirm first (`0x72`); remember it (`sPeerConfirmed`) and keep
  waiting.  When our player confirms, send `0x72` and report the partner
  confirmation immediately.  A Crystal cancel (`0x71`) is answered with
  `0x71`.  Only `0x71`/`0x72` are valid answers in this phase.

`sLastPeerAction`/`sReceivedOnce` must be reset when the phase changes: a
Crystal offer for slot 2 is `0x72`, the same value as its accept, so a stale
debounce would hide the confirmation forever.

The receive side is phase-scoped as strictly as the send side:

| Phase | Accepted bytes |
|---|---|
| Selection | `0x70..0x75` (slot), `0x7F` (exit) |
| Selection acknowledge | `0x00` only |
| Confirmation | `0x71` (cancel), `0x72` (accept) |
| Success | any `0x7X` (anti-cloning byte) |

`TcPhaseAccepts()` is the executable version of this table: it is the single
gate before a byte reaches the phase handler.  `TcTradeTxByte()` is its send
counterpart.

`GbTrade_RebuildOutBuffer()` is called after a local trade evolution; it
rebuilds the next party block from the evolved party, but only while the block
stream has not started (`TC_START_STA`/`TC_START_UNK`).

`SET_MONS_TO_TRADE` (and the other menu-only link commands) must not touch the
Gen I/II trade state: it is not a wire action.  Resetting the debounce or
clearing `sPeerConfirmed` there can lose an accept that Crystal has already
sent.

The output values are also separated by phase, not stored in one shared
"trade offer" variable:

| Phase | State variable | TX byte |
|---|---|---|
| Selection | `sSelectionOut` (party slot) | `0x70+slot` |
| Selection acknowledge | — | `0xFE` |
| Confirmation | `sConfirmOut` (accepted/declined) | `0x70+answer` or `0xFE` |
| Success | `sSuccessValue` (anti-cloning nybble) | `0x70+nybble` |

`TcTradeTxByte()` is the only place that turns a phase into a wire byte; the
inbound handlers only change the phase.  It is also re-evaluated before **every**
SIO transfer (`TcRefreshTradeTxByte()`), not only when a non-`0xFE` byte is
received.  This matters because Crystal's `WaitLinkTransfer` inspects the last
received byte when it starts the confirmation exchange: if the GB goes silent
after the selection, a stale `0x7X` left on the wire would be read as the
answer and Crystal would accept without the GBA player confirming.

This is what guarantees that the selection slot cannot be emitted as a
confirmation answer, and it mirrors the one-byte delay of the reference's
`get_offer`/`get_accept` functions.

This covers all four orderings (GBA/Crystal select first, GBA/Crystal confirm
first) and both dangerous slots (1 and 2); the protocol simulator tests them
explicitly, including Crystal entering its confirmation screen while the GBA
is still in `WAIT_ACK`.

The same value has different meanings depending on the phase, so the handlers
are selected by `sStartState` (enter/start/block/menu) and `sTradingState`
(menu sub-state), never by a global byte map:

| Phase | `0x70..0x75` | `0x75/0x76` | `0xFD` | `0xFE` |
|---|---|---|---|---|
| Receptionist / enter | — | `0x75` starts CheckLinkTimeout | — | idle |
| Start-trade table | — | `0x75/0x76` handshake | — | idle |
| Block exchange | party data | party data | chunk preamble | escaped data (patch list) |
| Trade menu selection | `0x70+slot` offer | — | — | idle |
| Trade menu confirm | `0x71` decline, `0x72` accept | — | — | idle |
| Success | `0x70..0x72` anti-cloning | `0x75` next CheckLinkTimeout | — | idle |

In particular `0x71` is a valid party slot during selection but a cancel on
the confirmation screen, and `0x75` is both the start-trade handshake and the
post-trade re-exchange.  The GBA never sends an offer while waiting for the
player's confirmation: `TcGetOffer` reports the partner's offer and moves to
`TC_TRADE_NO_INFO`, which presents `0xFE`; `TcGetAccept` only interprets
`0x71/0x72` after our player has confirmed.

The GB is allowed to answer with delay: `0xFE` is ignored by both
`WaitLinkTransfer` and `CheckLinkTimeout_Gen2`, and the GBA has no timeout
during discovery, the room handshake or the trade menu.  The protocol is
pumped by the main loop through the animation and flash save instead of by a
task that `ResetTasks()` could destroy; the only bounded phase is the streaming
block.

### 3.10 Post-trade confirmation and anti-cloning

#### Gen II

After the trade animation, GSC sends a check byte:

- `0x70` if neither Pokémon is Mew/Celebi,
- `0x71` if either Pokémon is Mew,
- `0x72` if either is Celebi.

If the value is not `0`, GSC **repeats until it receives exactly the same
byte**. The GBA must do the same: send `0x70 + n` and treat **two sightings of
that exact byte** as the success handshake being complete, exactly like the
reference's `get_success()`.

`0x75` is **not** part of that wait: it is the next `CheckLinkTimeout_Gen2`,
i.e. the start of the post-trade re-exchange.

**Order and timing matter.** GSC does, in this order:

1. animation ends;
2. anti-cloning success exchange;
3. `SaveAfterLinkTrade`;
4. `jp Gen2ToGen2LinkComms` → `CheckLinkTimeout_Gen2` (0x75/0x76) and the next
   party block exchange.

The GBA must match that order.  Starting the success exchange only after the
GBA animation (the previous implementation) is too late when Crystal's
animation is shorter: Crystal's success exchange reads the GBA's **old 0x72
accept byte**, treats it as the success value, and goes to `SaveAfterLinkTrade`
before the GBA presents `0x70`.  The GBA then sends `0x70` during Crystal's
save, never sees a success byte, and finally mistakes the next `0x75` for the
success acknowledgement.

The current flow is:

- `CB2_UpdateLinkTrade` enters the success phase at the **start** of the
  animation (after `CB_WaitToStartTrade` has stored the final selection in
  `gSelectedTradeMonPositions`), so the success byte is on the wire for the
  whole trade animation;
- only the **exact** success byte (`0x70|n`) completes the handshake, so the
  stale `0x72` from the confirmation exchange is ignored;
- after the second sighting the protocol keeps presenting the success byte for
  `GB_SUCCESS_HOLD_FRAMES` (20) frames, which covers Crystal's acknowledge
  frames and prevents a `0x75` from overwriting its
  `wOtherPlayerLinkAction`; if Crystal's next `0x75` arrives early, the
  fallback releases immediately with the guarded start table.  The hold must
  be a plain frame countdown: Crystal's save/transition leaves stale `0x00`
  bytes clocking on the wire, so waiting for "peer idle" never finishes and
  makes Crystal's post-save `CheckLinkTimeout_Gen2` read the success byte
  (`0x70`) instead of `0x75`, ending in "Too much time has elapsed.";
- `CB2_TryLinkTradeEvolution` waits for `GbTrade_IsSuccessDone()`, starts the
  re-exchange (`GbTrade_StartReexchange`) before the GBA save, then evolves and
  saves while the main-loop pump keeps answering.

`GbProtocol_StartSuccess()` is idempotent: `CB2_UpdateLinkTrade` also calls it
at the start of the animation as a defensive ensure, but it must not reset an
already-completed handshake.

The protocol pump lives in `AgbMainLoop` (`TimeCapsule_UpdateLink()`), so the
animation, evolution and save are serviced regardless of how many times
`ResetTasks()` runs.  The old `Task_TimeCapsuleLink`/`EnsureLinkTask` scheme
was removed: forgetting one ensure call in a callback was enough to starve
Crystal during a transition.

#### Gen I

There is no check byte. After the animation, GSC does another
`Serial_SyncAndExchangeNybble` with `0x60`, then re-exchanges the whole party.

### 3.11 Re-exchange after every trade

**Very important:** after every trade, both games **re-exchange the whole
party** (RN + party + patch list [+ mail]) to refresh the data.

- Gen II: `SaveAfterLinkTrade` → `jp Gen2ToGen2LinkComms`.
- Gen I: `SavePartyAndDexData` → `jp CableClub_DoBattleOrTradeAgain`.

The GBA must:

1. rebuild its party block from the updated party;
2. pre-fill the TX buffer;
3. stream it when the GB asks for it;
4. return to the trade menu.

For Gen II the re-exchange starts with a fresh `CheckLinkTimeout_Gen2`, not a
full room handshake.  The GBA therefore enters the start table directly at its
first entry (`0x75`), rather than restarting with `0x01`.  Crystal sends
action 5 (`0x75`) for ten receive frames and then `0x00` acknowledge frames
for ten frames; the table changes to `0x76` after a real acknowledge.

There is one timing hazard at this transition.  If the `0x75` arrives while
the GBA was still in the success phase, Crystal's last `0x00` acknowledge of
the success exchange can still be in flight.  Accepting that stale `0x00` as
the action-5 acknowledgement makes the GBA present `0x76` too early; Crystal's
action-5 check then reads `0x76`, fails, and reports “Too much time has
elapsed.”.  `sStartReexchangeGuard` prevents this: after the fallback `0x75`,
the GBA ignores `0x00` until it has seen **two** `0x75` bytes (or until
Crystal has already moved on to `0x76`).

The normal (non-fallback) post-trade re-exchange has the opposite hazard.  The
GBA begins it before its flash save, and the GBA flash erase/program code busy
waits for several emulated frames, so the normal main-loop pump can miss
Crystal's ten-frame action-5 `0x75` burst and its ten-frame `0x00`
acknowledge.  Two safeguards cover this:

- `TimeCapsule_PollBlocked()` is called from the flash write wait loop and
  runs `TimeCapsule_UpdateLink()` once per emulated frame while flash waits
  block the main loop.
- In `TC_START_STA`, only when `sPostTradeReexchange` is set, seeing `0x00`
  at index 0 advances directly to the action-5 ack state (presenting `0x76`),
  seeing `0x76` at index 0/1 jumps to index 2 (still presenting `0x76`), and
  seeing the block preamble `0xFD` at index 0/1 jumps to the stream.  This
  mirrors Crystal's actual progress even if a burst was missed.  Without it
  the GBA stays at index 0 sending `0x75`; Crystal's action 6 reads that stale
  `0x75` as action 5 and aborts with “Too much time has elapsed.”.

`tools/time_capsule/tests/sim_protocol.py` and
`build/host_tc/main.c` cover the stale-ack, missed-`0x75` and missed-both
cases.

### 3.12 Exit

- Gen II: the menu sends `0x7F`; when both send `0x7F`, GSC leaves
  `LinkCommunications` and returns to the Cable Club room.
- Gen I: `0x6F`; when both send it, it exits.
- `0x7F`/`0x6F` is a synchronized **cancel action**, not an immediate room
  exit.  The GBA keeps its trade menu open and:
  - local `Cancel trade? YES` (`LINKCMD_REQUEST_CANCEL`) presents the cancel
    byte (`TC_TRADE_LOCAL_CANCEL`) while staying in the menu, so the GB keeps
    waiting in `WAITING..!`;
  - a GB cancel while the GBA is idle only reports a partner-cancel status
    (`LINKCMD_REQUEST_CANCEL`) and keeps presenting `0xFE`, so the GB stays
    in `WAITING..!` until the GBA player selects or cancels;
  - a partner offer received while canceling reports READY_TO_TRADE (the
    menu shows "Your friend wants to trade POKéMON."); a partner cancel
    received after the GBA offered reports a cancel status (the menu shows
    "The trade has been canceled."); both games stay in their menus;
  - after a mixed cancel resolves, leftover copies of the same `0xF` are
    ignored until Crystal finishes the cancel exchange (its `0x00` acknowledge
    frames), so a later local cancel waits for a *new* GB cancel instead of
    consuming a stale one;
  - `LINKCMD_BOTH_CANCEL_TRADE` holds `0xF` until Crystal's `0x00` acknowledge
    and then resets the protocol for a fresh console exchange (`0x75` Gen II /
    Gen I room sync).  The trade menu closes and returns to the Trade Center
    room without terminating the link, so the player can walk around and sit
    down again for another trade even if the GB cannot be notified.

The GBA waits for the echo and then stops the GB session
(`GbLink_Shutdown`), returning to the map with the normal warp.  It must not
shut the SIO down on the first echo: Crystal's `WaitLinkTransfer` runs ten
receive frames followed by ten acknowledge frames (each with `DelayFrame` and
`LinkTransfer`/`LinkDataReceived`) after it sees the exit byte, and it reports
a broken link if the GBA stops clocking in the middle of them.  `GB_STATE_EXIT`
therefore starts a hold on the first echo: every non-`0xFE` byte from the
peer resets an idle window (`GB_EXIT_IDLE_FRAMES_GEN2`, 8 frames; Gen I uses 4)
and `GbLink_Shutdown` runs only after the peer has been quiet for that whole
window.  The exit byte stays on the wire during the hold, the hold extends for
as long as Crystal keeps exchanging bytes (so a delayed or slower receive/
acknowledge loop is not cut off), and `GB_EXIT_TIMEOUT` (180 frames from the
request) is a hard cap for a peer that never goes quiet.

`0x7F` can arrive while the GBA trade menu is idle (`TC_TRADE_NO_INFO`), not
only during a selection.  It is handled by the selection-phase handler
(`TcProcessSelectionByte`) as a cancel status; it no longer enters
`GB_STATE_EXIT` by itself.  Only `LINKCMD_BOTH_CANCEL_TRADE` (both canceled)
or a real room exit starts the exit handshake.  If Crystal has already gone
back to the Cable Club receptionist, it starts probing with
`0x00`/`0x01`/`0x02` instead of echoing `0x7F`; `GB_STATE_EXIT` treats those
bytes after a short grace period, starts the same hold, and the exit timeout
(`GB_EXIT_TIMEOUT`, 180 frames) bounds a peer that has gone silent, so the GBA
does not sit on "waiting for your friend to finish" or report an error while
Crystal is still finishing the exit exchange.  `TIME_CAPSULE_EXIT_FRAMES`
(240) is the outer guard for the tasks that wait for `GbProtocol_IsFinished()`.

While waiting for the GB player to use the trade console
(`TC_START_WAI` / `GB_STATE_GEN1_ROOM_WAIT`), the GB game may walk out of
the trade room.  Gen I/II has no leave-room message; leaving resets the GB's
serial connection so it stops completing/arming external-clock transfers.
`GbProtocol_Update()` counts frames without a completed transfer and probes
the SI arming line once per frame; after a sustained absence it marks
`sPeerExited` and finishes the protocol so the player sees the Cable Club
"Terminating link..." message and is escorted out.  The Time Capsule trade
menu opens as soon as the GB starts the trade console exchange
(`GbProtocol_IsExchangeStarted()`), showing its own "Communication standby.
Please wait." screen while the party block finishes streaming.  The room's
south arrow warp is intercepted in `ProcessPlayerFieldInput` and runs the
Cable Club confirmation ("The link will be terminated if you leave the room.
Is that okay?") followed by the termination message and room exit, even if
the GB cannot be notified.

The room exchange is **gated by the player's seat** (`sWaitingAtSeat`).  A GB
player that uses its console first stays in `WAITING..!`/`CheckLinkTimeout`
because the GBA presents `SEND_NO_INFO` and ignores `0x75` until
`TimeCapsule_StartExchange` marks the EonEmerald player as seated.  Only then
does the master present `0x75` (or the slave accept the GB master's `0x75`),
so the trade menus open in sync instead of the GB entering its menu alone and
then timing out once EonEmerald sits.

In **slave role** the GB master clocks only while it is inside a link routine
and is silent between exchanges (browsing its trade menu, walking in the
room), so silence cannot be mapped directly to the master's missing-reply
checks.  The slave liveness path in `TcUpdateFrame()` therefore:
- treats one externally clocked `0x00` while idle in `TC_START_WAI` as
  Crystal's `WaitForOtherPlayerToExit` leaving byte, confirmed after 6
  frames if no `0x75` of a new console exchange follows (a new trade's first
  stale `0x00` is followed by `0x75` and clears the candidate); trailing
  cancel/exit acknowledges and Crystal's final `ExitLinkCommunications` byte
  are ignored during a 120-frame grace window after a reset/room return;
- uses the same 90-frame no-data guard while the trade menu is streaming
  (`sTradeMenuActive` and not yet in `TC_START_DON`), because the GB clocks
  every frame there;
- treats the mGBA bridge's out-of-band `0xFF` completion as an immediate
  detach/reset of the GB side (room wait -> `MarkPeerLeft`; trade menu/start
  handshake -> `TIME_CAPSULE_ERR_LINK_LOST`), so closing/resetting the GB core
  gives immediate "Terminating link..." or Communication error feedback even
  while the GB master is idle and not clocking;
- keeps 2-minute silence fallbacks (`GB_SLAVE_ROOM_SILENT_FRAMES` and
  `GB_SLAVE_MENU_SILENT_FRAMES`, both 7200) only for real hardware power-off or
  cable pull where no marker byte can arrive.  This avoids the false
  Communication error after sitting while both players are reading their
  menus.
Both cancel flows share the same stale-ack guard: `sCancelAckSeen` is only set
after Crystal's cancel `0xF` was seen in the current local cancel exchange
(`sLocalCancelPeerSeen`) and is cleared by a fresh peer cancel, so an older
exchange's `0x00` cannot reset the session before Crystal's cancel receive
frames and turn its `0x7F` into a spurious peer exit.  The player enters the
Trade Center at `(5,8)` as clock master and `(6,8)` as clock slave
(`TimeCapsule_GetEntrySpawnX()`), matching the side where the partner console
is configured.

### 3.13 Timeouts

The **protocol-critical** timeouts are the GB's, because it owns the timeout
counters in its link routines:

| Phase | GB timeout | GBA guard |
|---|---|---|
| Initial discovery / player menus | — | none (player-controlled; B cancels) |
| `CheckLinkTimeout_Gen2` action 5 | 3 frames | none (retried until the GB answers or the player cancels) |
| `CheckLinkTimeout_Gen2` action 6 | `0x0132` = 306 frames | none (same) |
| Room sync / `EnterTimeCapsule` | `Serial_ExchangeByte` byte timeout | none (the GB retries) |
| `Serial_ExchangeBytes` block stream | `SERIAL_LINK_BYTE_TIMEOUT = 0x5000` loop iterations | `GB_LINK_ALIVE_TIMEOUT` (3600 frames) |
| `WaitLinkTransfer` in the trade menu | 0 frames (waits forever) | master: 90 frames no reply; slave: immediate 0xFF detach marker, 7200-frame silence fallback |
| GB save after the trade | - | `GB_SUCCESS_TIMEOUT` (3600 frames) |
| GBA save / re-exchange after the trade | - | `GB_REEXCHANGE_TIMEOUT` (3600 frames) |
| Exit exchange (receive + acknowledge frames) | - | `GB_EXIT_TIMEOUT` (180 frames hard cap) or an idle window of `GB_EXIT_IDLE_FRAMES_GEN2` (8) / `GB_EXIT_IDLE_FRAMES_GEN1` (4) frames after peer activity starts |

The GBA guards are liveness checks (console off, cable pulled), not protocol
timers.  Poke Transporter GB uses 2048 transfers for discovery and 180 for the
clock-confirm, but the real GSC games keep their link routines running while
the player saves, walks to the console or reads the receptionist text.  A timer
there aborts valid sessions: the previous 600-frame CONNECT guard fired while
Crystal was still discovering/saving and Emerald showed its link error before
the room was reached, and the 3600-frame room-wait guard fired while the GB
player had not pressed A yet.  The GBA must therefore wait in those phases.
Only the block stream, where both sides are actively sending, is bounded.

The mGBA GB driver also has a watchdog for the armed `SB` byte.  It is **60 s**
rather than the initial 2 s: the 2 s timeout fired while the GBA was still
initialising the trade menu and cleared an armed byte, losing one exchange and
leaving the two counters out of phase.  The watchdog is only a last-resort
cable check; the games' own link timeouts remain the protocol timers.


---

## 4. Detection and generation profiles

### 4.1 Gen II profile (what Crystal sees)

- Gen II party format (48 bytes/mon).
- Species: those present in `pokecrystal/constants/pokemon_constants.asm`
  (1..251); Egg = `0xFD`.
- Moves: those present in `pokecrystal/constants/move_constants.asm`
  (1..251, Struggle = 165 cannot be offered).
- Items: those present in `pokecrystal/data/items/names.asm` (mapped by name,
  see `tools/time_capsule/generate_item_map.py`); Mail forbidden.
- Eggs allowed.
- Mail block present in Trade Center.
- Restrictions:
  - no Bad Egg;
  - no Mail data (the mail block is sent empty);
  - no species > 251 / regional or alternative forms;
  - any move not in pokecrystal rejects the Pokémon (showing the move
    name, like Crystal's `CheckTimeCapsuleCompatibility`); it is not
    silently dropped;
  - any held item not in pokecrystal rejects the Pokémon (showing the
    item name); it is not silently stripped;
  - Unown `?` and `!` (letters 26/27) do not exist in Gen II;
  - shiny Unown only I and V;
  - female shiny with a 7:1 ratio is not representable;
  - Deoxys, Spinda, Shedinja, etc. (>251) blocked.

### 4.2 Gen I profile (what RBY sees)

- Gen I party format (44 bytes/mon).
- Species: Gen I internal index (inverse `gen1_to_3_conv_table.bin`); allowed
  only if present in `pokered/constants/pokemon_constants.asm` (1..151, no
  glitch entries).
- Moves: allowed only if present in `pokered/constants/move_constants.asm`;
  Struggle (165) not allowed.
- No Eggs.
- No Mail.
- Held items: **any held item rejects the trade** (EonEmerald's Gen I rule:
  Gen I has no held-item slot).  Incoming Gen I catch-rate bytes are still
  mapped for the reverse direction through `gTimeCapsuleItemFromGen1`.
  Crystal itself only blocks MAIL and carries other held items in byte 7
  (catch rate); EonEmerald is intentionally stricter for Gen I.
- Types: Gen I has no Dark/Steel. Only Magnemite/Magneton change
  (Electric/Steel in Gen II → Electric in Gen I). The rest of species ≤151 have
  no new types.
- GSC Time Capsule restrictions (`CheckTimeCapsuleCompatibility`):
  1. species ≥ 152 → “Sorry--[MON] can't be taken.”
  2. move > 165 → “You can't take the [MON] with a [MOVE].”
  3. mail → “You can't take the [MON] that has MAIL with you.”
  - Additionally: no Eggs, no Bad Egg, no female shiny 7:1, no Unown (does not
    exist).  EonEmerald also rejects any held item for Gen I.

### 4.3 Recommended messages

Crystal's lines, adapted to the Emerald attendant tone (Emerald uses `Sorry,`
and `undergoing adjustments`; it never uses Crystal's `--` in Cable Club text):

| Situation | Text |
|---|---|
| No Pokédex (2F still closed) | `I'm terribly sorry. The TIME CAPSULE is undergoing adjustments now.` |
| Colosseum selected but unavailable | `It appears to be undergoing adjustments…` |
| Species does not exist in the target gen | `Sorry, {MON} can't be taken to the past. It didn't exist back then.` |
| Move does not exist in the target gen | `You can't take the {MON} with a {MOVE}. It didn't exist back then.` |
| Mail | `You can't take the {MON} that has MAIL with you. Please take the MAIL off first.` |
| Egg (Gen I only) | `Sorry, an EGG can't be taken to the past. Please leave it in the PC first.` |
| Impossible shiny (female 7:1, other Unown) | `Sorry, this POKéMON can't be taken to the past. It couldn't exist back then.` |

The Crystal originals are `Text_TimeCapsuleClosed`, `Text_RejectNewMon`,
`Text_RejectMonWithNewMove` and `Text_RejectMonWithMail` in
`pokecrystal/maps/Pokecenter2F.asm`.

The Pokédex gate is not new: Emerald's Union Room attendant and Direct Corner
attendant also require `FLAG_SYS_POKEDEX_GET` and answer with
`gText_SorryWirelessClubAdjustments` (`The POKéMON WIRELESS CLUB is undergoing
adjustments now.`). The Time Capsule simply uses the same rule with its own
facility name.

---

## 5. Conversion

### 5.1 General strategy

Conversion must be **round-trip** (there and back), not just “legal in Gen 3”.
Anything not representable is lost, but as much as possible must be preserved:

- species, level, exp, moves, PP, PP Ups;
- nature (exp trick, see §5.4);
- gender, shininess, Unown letter;
- IVs/DVs (1-bit loss);
- EVs/stat exp (precision loss);
- item (if it exists in the target; in Gen I it goes in the catch-rate byte);
- friendship, Pokérus;
- name, OT, language.

Lost: exact PID, ribbons, contest stats, mail, ball, detailed met location,
non-representable forms.

### 5.2 Gen3 → Gen2

1. **Validate** (see §4.1).
2. **Species**: national 1..251; regional/alternative forms are rejected. If >
   251 → error.
3. **Moves**: every move must exist in pokecrystal (1..251, not STRUGGLE);
   otherwise the party check rejects the Pokémon.  PP = base PP
   + 20% per PP Up, capped at `40 + 7*bonus` so the six-bit Gen II PP field
   and the two PP-Up bits cannot overflow.
4. **Item**: mapped by name against pokecrystal items (with aliases for
   renamed items such as the Apricorn colours); an item absent from
   pokecrystal rejects the Pokémon.
5. **OT ID**: the low 16 bits of the Gen3 OT ID (TID), big-endian.
6. **Level/exp**: level = Gen3 level (2..100). Exp = the Gen3 exp adjusted so
   the calculated level is the same; the **nature is stored in the exp**
   remainder (see §5.4). Eggs use the level-5 minimum.
7. **EVs → stat exp**: sum the six Gen3 EVs; if ≥ 510 use `65535`, else
   `(total²) >> 2`.  The same value is written to all five Gen I/II stat-exp
   fields (the reference’s `convert_evs_of_gen3`).
8. **IVs → DVs**: `DV = IV >> 1` (0..15), with adjustments for:
   - **Gen II shininess**: atk DV bit 1 = 1, def/spa/spe = 10;
   - **gender**: the Gen II threshold is based on the atk DV;
   - **Unown**: the Gen II letter is based on the DVs.
   If not representable (female shiny 7:1, shiny Unown not I/V), error.
9. **Pokérus**: convert and sanitize (strain 0..8, valid days).
10. **Friendship**: 70 by default; for Eggs, use the hatch cycles.
11. **Met data**: if the OT is female, Gen II caught data with location 1,
    level 1, time 1, OT gender female; if male, all caught data is cleared
    (the reference’s `force_crystal` logic).
12. **Text**: OT name and nickname with the Gen3 → Gen1/2 **international**
    table. Truncate to 10. Japanese is not implemented.
13. **Egg**: if Egg, species list = `0xFD`, `is_egg = 1`, current HP = 0,
    level = 5, friendship = hatch cycles, exp = level-5 minimum.

### 5.3 Gen3 → Gen1

Same as Gen2, with:

- species → Gen I internal index (inverse table);
- moves ≤ 165;
- no Eggs (error);
- no Mail (error);
- Gen I types from `pokemon_types_gen1.bin` (Magnemite/Magneton → Electric);
- Gen I base stats from `pokemon_stats_gen1.bin` (single Special);
- byte 7 = matched pokered item id (the reference calls this field `item`; in
  the Gen I party struct it is the catch-rate byte);
- names/OT converted the same way.


### 5.4 Nature in exp

Gen I/II have no nature. The solution used by PCCS and the official VC
conversion is to **encode the nature in the exp**:

```
nature = exp % 25
adjusted_exp = exp + (desired_nature - nature)   // +/- up to 24
```

On the way back to Gen3, `nature = exp % 25`, then the exp is clamped to its
level range (`ClampGen12Exp`, the `get_proper_exp_pure` analogue). It is
invisible to the player and enables round-tripping.  The reference may adjust
the level slightly at levels < 5 so the remainder fits; the implementation
does the same (`GetGen12ExpWithNature` updates the level pointer).  At level 100
there is no room for the nature (the reference also loses it).

`Pokemon-Gen3-to-Gen-X` does this in `convert_exp_nature_of_gen3()` and
`get_exp_nature()`.

### 5.5 Gen2/Gen1 → Gen3

1. **Validate** (species index, moves, Gen I types, forms, mail, eggs for Gen I).
2. **Create the Pokémon** with `CreateMon` using:
   - national species (Gen2) or the Gen1 → national table;
   - level;
   - the GB OT ID (visible TID, SID = 0);
   - a PID generated so that **nature, gender, shininess and Unown** match;
   - IVs = DV × 2.
3. **Exp**: read the Gen2 exp, extract the nature (`exp % 25`) for the PID, and
   keep the exp clamped to its level range (`ClampGen12Exp`, the
   `get_proper_exp_pure` analogue). The nature is not recalculated from the
   level, so the original exp remainder survives.
4. **EVs**: the reference deliberately sets **0 EVs** when transferring from
   Gen I/II to Gen III (`convert_evs_to_gen3`): a direct stat-exp conversion
   would be atrocious for competitive play.
5. **Moves/PP**: compact valid moves, set the Gen3 base PP, copy the PP-Up bits
   into `pp_bonuses`, and drop moves that do not exist in the target.
6. **Item**: `item_gen12_to_3` via the generated name map.
7. **Friendship**: 70, or the Egg cycles for an Egg.
8. **Pokérus**: sanitize the Gen I/II strain/days.
9. **OT/nickname**: Gen1/2 → Gen3 tables; truncate to 7/10.  Japanese text is
   **not implemented**; the international tables are used.
10. **Met data**: `METLOC_IN_GAME_TRADE` (0xFE), Poke Ball, met level = current
    level, met game = the running game.
11. **Egg**: `isEgg = 1`, friendship = cycles, level 5, exp = level-5 minimum.

### 5.6 PID/IVs: options

**Option A (implemented):** `GetMonPersonality(species, gender, nature,
unownLetter)` from `pokeemerald-expansion`, looping until the Gen II shiny
condition matches.  It reproduces nature, gender, Unown letter and shininess;
the IVs are the DVs × 2, which is legal for a trade-origin Pokémon.

**Option B (not implemented):** port `source/pid_iv_tid.c` from
`Pokemon-Gen3-to-Gen-X` for a fully fabricated Gen3 origin (Egg/static/roamer/
Unown encounter, met location/ball).  It is 1300+ lines and depends on the
encounter tables.  Not needed for a trade whose met location is
`METLOC_IN_GAME_TRADE`.

### 5.7 Required data tables (all generated/committed)

| Table | Source / generation |
|---|---|
| Gen I internal species ↔ national | `gen1_to_3_conv_table.bin` and its inverse |
| Gen II species | national 1..251; Egg `0xFD`; empty `0xFF` |
| Gen3 ↔ Gen2 moves | IDs 1..354 match Gen3; allow list from `pokecrystal/constants/move_constants.asm` (≤251, Struggle invalid) |
| Gen1 moves | allow list from `pokered/constants/move_constants.asm` (Struggle invalid) |
| Gen3 → Gen2 items | `item_gen3_to_12.bin` plus pokecrystal item names (includes Gen II-only items such as Apricorn Balls); matched by name against the expansion's item list |
| Gen2 → Gen3 items | `item_gen12_to_3.bin` plus pokecrystal names matched the same way |
| Gen1 items | any held item rejects the trade; incoming byte 7 still uses `gTimeCapsuleItemFromGen1` |
| Species/item allow lists | `gGen1SpeciesValid`, `gGen2SpeciesValid` (pokered/pokecrystal) and `gTimeCapsuleGen2ItemValid` (pokecrystal) |
| Invalid items | `invalid_held_items.bin` and `LAST_VALID_GEN_3_ITEM = 348` |
| Gen3 ↔ Gen1/2 text INT | `text_gen3_to_gen12_int.bin`, `text_gen12_to_gen3_int.bin` |
| Gen II gender | `pokemon_gender.bin` (per-species thresholds) |
| Gen I/II base stats | `pokemon_stats.bin` (445 × 6), `pokemon_stats_gen1.bin` (256 × 5) |
| Gen I/II/III move PP | `pokemon_moves_pp.bin` (355) |
| Exp | `gExperienceTables` from the expansion |
| Unown | `get_unown_letter_gen2()` / `GET_UNOWN_LETTER()` |

The generators are `tools/time_capsule/generate_tables.py` and
`tools/time_capsule/generate_item_map.py`; both are deterministic and record the
SHA-1 of every source `.bin` in the generated header.

**Moves:** the expansion keeps the Gen3 move IDs for 1..354, so no move table is
needed; only the range filter.

**Species:** the expansion keeps the national dex for 1..251
(`SPECIES_BULBASAUR = 1`, `SPECIES_CELEBI = 251`).  Regional/alternative forms
have different internal IDs and are rejected by the form check.


---

## 6. Integration into `pokeemerald-expansion`

### 6.1 Actual files

```
include/config/time_capsule.h          // build flags
include/time_capsule.h                 // public API
include/time_capsule/gb_link.h         // SIO driver
include/time_capsule/gb_protocol.h     // state machine
include/time_capsule/gb_convert.h      // wire block / parser
include/time_capsule/gb_mon.h          // mon conversion (internal)
include/time_capsule/gb_trade_link.h   // trade backend

src/time_capsule/gb_link.c             // SIO driver (polled)
src/time_capsule/gb_protocol.c         // handshake, room, block stream, trade menu
src/time_capsule/gb_convert.c          // wire block, patch list, parser
src/time_capsule/gb_mon.c              // Gen3 ↔ Gen1/2 mon conversion + validation
src/time_capsule/gb_trade_link.c       // trade.c adapter
src/time_capsule/time_capsule.c        // NPC, connection task, session

src/data/time_capsule/tables.h         // generated character/gender/stats/species tables
src/data/time_capsule/item_map.h       // generated item map
tools/time_capsule/generate_tables.py  // table generator
tools/time_capsule/generate_item_map.py// item-map generator
tools/time_capsule/tests/sim_protocol.py // byte-level protocol simulator
data/scripts/time_capsule.inc          // NPC and room scripts
data/text/time_capsule.inc             // texts
```

The `Makefile` already globs `src/*.c` and `src/*/*.c`, so adding
`gb_mon.c` needs no source-list change (it is picked up automatically).


### 6.2 New NPC and maps

- **16 Hoenn** `*_PokemonCenter_2F` maps (Mauville, Dewford, etc.), all using
  `LAYOUT_POKEMON_CENTER_2F`. The layout is 19 tiles wide and has the
  `METATILE_PokemonCenter_Door_CableClub2` door at `(15, 4)`.
- Time Capsule attendant coordinate: **`(15, 5)`**, elevation **3**, facing down.
  She stands in front of the new door; the entrance script moves her left to
  `(14, 5)` and faces her right so the player can walk up from `(15, 6)`.
- The old Cable Club attendant at `(10, 2)`, barrier at `(9, 2)`/`(9, 3)` and
  warp at `(9, 1)` remain unchanged for `Common_EventScript_DirectCornerAttendant`.
- Sprite: `OBJ_EVENT_GFX_TEALA`, matching the other Cable Club attendants
  (Bill's field sprite is not visible in this context).
- Shared script: `Common_EventScript_TimeCapsuleAttendant`.
- Add the object to each `map.json`:

```json
{
  "graphics_id": "OBJ_EVENT_GFX_TEALA",
  "x": 15,
  "y": 5,
  "elevation": 3,
  "movement_type": "MOVEMENT_TYPE_FACE_DOWN",
  "movement_range_x": 1,
  "movement_range_y": 1,
  "trainer_type": "TRAINER_TYPE_NONE",
  "trainer_sight_or_berry_tree_id": "0",
  "script": "Common_EventScript_TimeCapsuleAttendant",
  "flag": "0"
}
```

- Add a warp event for the new door in each `map.json` (the existing `(9, 1)`
  warp stays for the Direct Corner):

```json
{
  "x": 15,
  "y": 4,
  "elevation": 3,
  "dest_map": "MAP_TRADE_CENTER",
  "dest_warp_id": "0"
}
```

- The entrance uses `opendoor 15, 4` / `closedoor 15, 4` and
  `warp MAP_TRADE_CENTER, 5, 8` (or `MAP_BATTLE_COLOSSEUM_2P, 6, 8` for battles).
- If the player talks to Teala from the left `(14, 5)` or right `(16, 5)`, the
  entrance script first aligns them to `(15, 6)`: down then right when
  `VAR_FACING == DIR_EAST`, or down then left when `VAR_FACING == DIR_WEST`.
- The NPC is **independent** from the Cable Club attendant: its script does not
  call `TryTradeLinkup` or `OpenLink`.

### 6.3 Map states

Add to `include/constants/cable_club.h`:

```c
#define USING_TIME_CAPSULE_TRADE  10
#define USING_TIME_CAPSULE_BATTLE 11
```

And in `data/scripts/cable_club.inc`:

- `CableClub_OnTransition`: call
  `TimeCapsule_EventScript_PositionAttendantOnTransition`. Following the same
  pattern as `TrainerHill_Entrance_OnTransition`, it uses `setobjectxyperm` and
  `setobjectmovementtype` to place Teala's template at `(14, 5)` facing right
  before object events are spawned when `VAR_CABLE_CLUB_STATE` is
  `USING_TIME_CAPSULE_TRADE`, so she is already waiting there while the player
  returns through the `(15, 4)` warp.  `VAR_0x8007` is a temporary script
  variable and is lost on a power cycle/continue, while the saved
  `VAR_CABLE_CLUB_STATE` survives; the transition, the OnWarp turn and the exit
  script therefore refresh it from the map template through the
  `TimeCapsule_GetAttendantLocalId` special so the attendant still moves after
  continuing from a save made during a Time Capsule session.
- `CableClub_OnWarp`: for `USING_TIME_CAPSULE_TRADE`, keep
  `TimeCapsule_EventScript_PositionAttendantOnReturn` as the active-object turn
  (matching `CableClub_EventScript_CheckTurnAttendant`). The battle state can
  mirror this when battles are enabled.
- `CableClub_OnLoad`: do **not** open the Direct Corner barrier for Time
  Capsule. The new `(15, 4)` door is independent of the `(9, 2)`/`(9, 3)`
  Direct Corner barrier, which stays reserved for the old `(9, 1)` warp.
- `CableClub_OnFrame`: add the `USING_TIME_CAPSULE_TRADE` case calling
  `TimeCapsule_EventScript_ExitLinkRoom` (new), **not**
  `CableClub_EventScript_ExitLinkRoom` (which calls `CloseLink` and would reset
  the GBA SIO, killing the GB session).

`TimeCapsule_EventScript_ExitLinkRoom` must:

1. `special TimeCapsule_CloseLink` (send `0x7F`/`0x6F`, wait for echo, turn off
   SIO, restore handlers);
2. `setvar VAR_CABLE_CLUB_STATE, 0`;
3. restore the player and Teala positions: the player returns through the new
   warp at `(15, 4)`, where `FieldCB_DefaultWarpExit` -> `Task_ExitDoor`
   already steps the player down to `(15, 5)`; the script then faces Teala at
   `(14, 5)`, walks down **once** with
   `TimeCapsule_Movement_PlayerExitLinkRoom` to `(15, 6)` and Teala walks right
   to `(15, 5)` and faces down. Do not touch the Direct Corner barrier.

### 6.3.1 Trade Center partner and follower

- The partner object at `(7, 5)` uses
  `FLAG_HIDE_TRADE_CENTER_TIME_CAPSULE_PARTNER` in its map template.
  `TradeCenter_OnTransition` clears that flag only when
  `VAR_CABLE_CLUB_STATE == USING_TIME_CAPSULE_TRADE` and sets it otherwise.
  Because OnTransition runs before object events are spawned, a normal Cable
  Club trade never spawns the partner: there is no hidden-but-active collider
  and no removed event that `TrySpawnObjectEvents` could respawn, so the
  right-hand chair tile is free.
- `TradeCenter_OnTransition` also sets the temporary `FLAG_TEMP_HIDE_FOLLOWER`
  flag, like `UnionRoom_OnTransition`, so the player's following Pokemon is not
  spawned inside the trade room in either mode. The temporary flag is cleared
  on the next map transition back to the overworld.
- `RemoveTradePartner()` only removes localId `LOCALID_TRADE_CENTER_PARTNER`
  when the current map is actually `MAP_TRADE_CENTER`; localId 2 belongs to
  the Wireless Club attendant in the Pokemon Center 2F. Removing the object
  event also sets its template flag through `RemoveObjectEventByLocalIdAndMap`.

### 6.4 NPC script

```asm
Common_EventScript_TimeCapsuleAttendant::
    lock
    faceplayer
    goto_if_unset FLAG_SYS_POKEDEX_GET, TimeCapsule_EventScript_NeedPokedex
    msgbox TimeCapsule_Text_Intro, MSGBOX_DEFAULT
    multichoice 0, 0, MULTI_CABLE_CLUB_NO_RECORD_MIX, FALSE
    switch VAR_RESULT
    case 0, TimeCapsule_EventScript_Trade
    case 1, TimeCapsule_EventScript_Battle
    case 2, TimeCapsule_EventScript_Exit
    case MULTI_B_PRESSED, TimeCapsule_EventScript_Exit
    end

TimeCapsule_EventScript_Trade::
    setvar VAR_0x8005, TIME_CAPSULE_ROOM_TRADE
    goto TimeCapsule_EventScript_Connect

TimeCapsule_EventScript_Battle::
    special TimeCapsule_StartBattle
    msgbox gText_UndergoingAdjustments, MSGBOX_DEFAULT
    goto TimeCapsule_EventScript_Abort

TimeCapsule_EventScript_Connect::
    special TimeCapsule_CheckPartyPreflight
    switch VAR_RESULT
    case TIME_CAPSULE_OK, TimeCapsule_EventScript_SaveAndConnect
    case TIME_CAPSULE_ERR_MOVE, TimeCapsule_EventScript_PreflightBadMove
    case TIME_CAPSULE_ERR_MAIL, TimeCapsule_EventScript_PreflightBadMail
    case TIME_CAPSULE_ERR_EGG, TimeCapsule_EventScript_PreflightBadEgg
    case TIME_CAPSULE_ERR_SHINY, TimeCapsule_EventScript_PreflightBadShiny
    goto TimeCapsule_EventScript_PreflightBadSpecies
    end

TimeCapsule_EventScript_SaveAndConnect::
    call Common_EventScript_SaveGame
    goto_if_eq VAR_RESULT, 0, TimeCapsule_EventScript_Abort
    message gText_PleaseWaitForLink
    waitmessage
    special TimeCapsule_TryConnect          @ waitstate
    switch VAR_RESULT
    case TIME_CAPSULE_LINK_ESTABLISHED, TimeCapsule_EventScript_Confirm
    case TIME_CAPSULE_ERR_NO_LINK, TimeCapsule_EventScript_NoLink
    case TIME_CAPSULE_ERR_TIMEOUT, TimeCapsule_EventScript_Timeout
    case TIME_CAPSULE_ERR_WRONG_ROOM, TimeCapsule_EventScript_WrongRoom
    case TIME_CAPSULE_ERR_SPECIES, TimeCapsule_EventScript_PreflightBadSpecies
    case TIME_CAPSULE_ERR_MOVE, TimeCapsule_EventScript_PreflightBadMove
    case TIME_CAPSULE_ERR_MAIL, TimeCapsule_EventScript_PreflightBadMail
    case TIME_CAPSULE_ERR_EGG, TimeCapsule_EventScript_PreflightBadEgg
    goto TimeCapsule_EventScript_Abort
    end

TimeCapsule_EventScript_EnterRoom::
    messageautoscroll CableClub_Text_PleaseEnter
    waitmessage
    copyvar VAR_0x8007, VAR_LAST_TALKED
    setvar VAR_0x8004, USING_TIME_CAPSULE_TRADE
    call_if_eq VAR_FACING, DIR_EAST, TimeCapsule_EventScript_AlignPlayerFromLeft
    call_if_eq VAR_FACING, DIR_WEST, TimeCapsule_EventScript_AlignPlayerFromRight
    applymovement VAR_LAST_TALKED, TimeCapsule_Movement_AttendantMoveLeftFaceRight
    waitmovement 0
    closemessage
    applymovement LOCALID_PLAYER, TimeCapsule_Movement_PlayerApproachLinkRoom
    waitmovement 0
    opendoor 15, 4
    waitdooranim
    applymovement LOCALID_PLAYER, Movement_PlayerEnterLinkRoom
    waitmovement 0
    hideplayer
    closedoor 15, 4
    waitdooranim
    release
    special SetCableClubWarp
    setwarp MAP_TRADE_CENTER, 5, 8
    special TimeCapsule_DoWarp
    end
```

> `MULTI_CABLE_CLUB_NO_RECORD_MIX` already offers `TRADE CENTER / COLOSSEUM /
> EXIT`. No new multichoice is needed.

**Dialogue flow.** The NPC mirrors the Cable Club attendants, in the same order:

1. welcome + service selection (`message`/`waitmessage`/`delay 28`, like the
   Cable Club welcome);
2. party requirement (`CableClub_Text_NeedTwoMonsToTrade`);
3. **pre-flight party compatibility check** (`TimeCapsule_CheckPartyPreflight`)
   before saving or opening the link.  Since the partner generation is not
   known yet, the party is validated against the more permissive Gen II
   profile; anything that cannot exist in either generation (for example
   Salamence, species 373) is rejected with the same message used inside the
   room.  This is essential because the initial Gen I/II party block is built
   as soon as the generation is detected and is sent *before* the in-room check
   would run; serializing species 373 into the one-byte Gen II species list
   truncated it to `0x75` (Seadra), so Crystal showed a fake Seadra in its
   trade menu while the GBA later rejected it.  The protocol repeats the check
   when the generation is first detected (Gen I is stricter: no Gen II
   species, no Gen II moves, no Eggs), and the block builder refuses to emit
   an invalid party as defense in depth;
4. save;
5. `gText_PleaseWaitForLink` (“Please wait. … … B Button: Cancel”) while the
   generation is detected and the GB picks its room;
6. **after the link is established** (room byte `0xD1/0xD2` or `0xD4/0xD5`
   received), `gText_ConfirmLinkWhenPlayersReady` (`A Button: Confirm` /
   `B Button: Cancel`);
7. `gText_ConfirmStartLinkWithXPlayers` with 2 players (the GBA + the other
   game);
8. `CableClub_Text_PleaseEnter` and the warp into the trade room (both games
   are in their trade room from this point on);
9. in the room, at a chair, `gText_PleaseWaitForLink` (the same text the
   vanilla Cable Club shows while the player takes a seat) while the party
   block is received (`B Button: Cancel`); the sprite turns towards the
   machine; pressing B cancels only the seat wait and returns control to the
   room with the link still alive (no termination prompt); on success the
   trade menu opens; the in-room `TimeCapsule_CheckParty` remains as a final
   generation-specific sanity check;
9. the friend of the other game is already sitting at the other console when
   the player enters the room (`CableClub_EventScript_TooBusyToNotice`);
10. on no link, `CableClub_Text_OtherTrainerNotReady`;
11. on a link error, `Text_LinkErrorPleaseReset`;
12. on a room mismatch, `Text_PlayersMadeDifferentSelections`;
13. on cancel/other aborts, `CableClub_Text_PleaseVisitAgain`;
14. when the link is terminated (the other game left the room or the player
    asked for it), `Text_TerminateLinkPleaseWait` and the player is escorted
    out of the room (`EventScript_DoLinkRoomExit`);
15. when the other console is turned off or the cable is pulled, the vanilla
    black "Communication error" screen (`CB2_LinkError`);
16. when leaving the room, `CableClub_Text_HopeToSeeYouAgain`.

The two confirmation prompts only appear once the GB link is really up, which is
the same point at which the GBA Cable Club shows them.  The protocol keeps
running while they are on screen, so the GB is answered and neither side times
out; the prompt task aborts if the link dies meanwhile.

`TimeCapsule_TryConnect` must be a `special` with `waitstate=1`: it creates a
task that advances the state machine and, when done, writes `gSpecialVar_Result`
and calls `ScriptContext_Enable()` (the `Task_LinkupStart` pattern).

### 6.5 `DoTimeCapsuleWarp`

`DoCableClubWarp` fades and loads the map, but on return it uses
`CB2_ReturnToFieldCableClub`, which resets the multiplayer state. For GB, use a
dedicated warp:

- `LockPlayerFieldControls()`;
- `TryFadeOutOldMapMusic()`;
- `WarpFadeOutScreen()`;
- `CreateTask(Task_DoTimeCapsuleWarp, 10)`;
- in the task: `WarpIntoMap(); SetMainCallback2(CB2_LoadMap);`
  (or a minimal callback that does not touch SIO).

`CB2_ReturnToField` must **not** be used here: it only calls `ResumeMap()`, so
the tilesets and the tilemap of the new map are never loaded and the trade room
shows random tiles. `CB2_LoadMap` runs the full map load (`CB2_DoChangeMap` ->
`CB2_LoadMap2` -> `DoMapLoadLoop` -> `LoadMapInStepsLocal`) and still runs
`gFieldCallback`; the main-loop protocol pump keeps running independently of
the `ResetTasks()` performed during the map load.

### 6.6 Sitting down at the trade console

The Gen I/II trade room (pokecrystal's `maps/TradeCenter.asm` and
`maps/TimeCapsule.asm`) has two consoles in the middle of the room with a seat
on each side of them, and it draws the friend sitting at the other console
(`SPRITE_CHRIS` at (3,4) and (6,4), facing the machine). The GBA trade room
has the same layout: the seats are at (4,5) and (7,5) and the consoles at
(5,5) and (6,5).

The vanilla Cable Club forces the direction the player looks at when it takes
a seat (`GetDirectionForEventScript` in `src/overworld.c`:
`FACING_FORCED_RIGHT` for `EventScript_TradeCenter_Chair0` and
`FACING_FORCED_LEFT` for `EventScript_TradeCenter_Chair1`), so the sprite
faces the machine.

The GBA link can show the other player walking around the room, but the GB
cannot, so the friend is spawned already seated at the other console, as
soon as the player enters the room:

- the side depends on the negotiated clock role
  (`TimeCapsule_ConfigureTradeRoomPartner()`, called from the Trade Center
  script special): as master the friend sits at the right console (7,5)
  facing left, like pokecrystal does for the internal-clock player; as slave
  the friend sits at the left console (4,5) facing right, like pokecrystal's
  `CableClubCheckWhichChris` external-clock branch;
- the player's entry warp follows the same role: `(5,8)` as master and
  `(6,8)` as slave (`TimeCapsule_GetEntrySpawnX()` in the room script);
- the sprite is `OBJ_EVENT_GFX_RED` / `OBJ_EVENT_GFX_LEAF`, the ones the
  expansion already uses for a Gen I/II link partner
  (`GetFRLGAvatarGraphicsIdByGender`). The Gen I/II link protocol does not
  send the trainer's gender, so the sprite is a compile time option
  (`TIME_CAPSULE_PARTNER_IS_FEMALE`);
- it is a normal object event with the vanilla script
  `CableClub_EventScript_TooBusyToNotice` ("This TRAINER is too busy to
  notice…"), which is what the vanilla Cable Club answers when the other
  player is already seated in a trade.

### 6.6 Starting the trade from the room

Both games must be inside their trade room, including in the Time Capsule, so
the GBA warps into `MAP_TRADE_CENTER` right after the confirmation prompts (as
soon as the room byte `0xD1/0xD2` was acknowledged), exactly like the normal
Cable Club. The `0x75/0x76` handshake and the party block are exchanged from
the chairs, which is the GBA equivalent of Crystal pressing A at the console.

The `TimeCapsule_EventScript_AwaitLinkup` script (also used by
`EventScript_TradeCenter_Chair0..3` when `VAR_CABLE_CLUB_STATE ==
USING_TIME_CAPSULE_TRADE`) shows `gText_PleaseWaitForLink`, waits for the block
and validates the GB party. Pressing B at that prompt finishes with
`TIME_CAPSULE_WAIT_CANCELLED` -> `TimeCapsule_EventScript_WaitCancelled`
(`release; end`), leaving the link alive and returning control to the room.
The "The link will be terminated..." confirmation is used only by
`TimeCapsule_EventScript_ConfirmLeaveRoom` on the south exit. On success it
runs `special PlayerEnteredTradeSeat`.

`PlayerEnteredTradeSeat()` in `src/cable_club.c` must check
`gTimeCapsuleActive`:

```c
void PlayerEnteredTradeSeat(void)
{
    if (gTimeCapsuleActive)
        CreateTask(Task_StartTimeCapsuleTrade, 80);
    else if (gWirelessCommType != 0)
        CreateTask_EnterCableClubSeat(Task_StartWirelessTrade);
    else
        CreateTask_EnterCableClubSeat(Task_StartWiredTrade);
}
```

The time capsule path must **not** call `CreateTask_EnterCableClubSeat`:
`Task_EnterCableClubSeat` waits for `GetCableClubPartnersReady()`, which needs
`sPlayerLinkStates[local] == PLAYER_LINK_STATE_READY` and therefore a real Gen 3
link. There is none here, so the task would hang in `CABLE_SEAT_WAITING`.

`Task_StartTimeCapsuleTrade`:

1. freezes controls and fades;
2. does **not** call `OpenLink`/`SetCloseLinkCallback`;
3. `SetMainCallback2(CB2_StartCreateTradeMenu)` (the normal trade menu, with
   `BufferTradeParties` filling `gParties[B_TRAINER_OPPONENT_A]` from the GB
   block).

### 6.7 Trade backend

The implementation uses a small adapter instead of duplicating `trade.c`:

```c
// include/time_capsule/gb_trade_link.h
void GbTrade_Update(void);
bool8 GbTrade_SendBlock(const void *src, u16 size);
void GbTrade_StartSuccess(void);
bool8 GbTrade_IsSuccessDone(void);
void GbTrade_StartReexchange(void);
void GbTrade_RequestExit(void);
```

- `GbTrade_Update` translates the queued GB command into
  `gBlockRecvBuffer[1]` + `gBlockReceivedStatus[1]`, so the vanilla
  `Leader_ReadLinkBuffer` sees a normal partner block.
- `GbTrade_SendBlock` translates `LINKCMD_*` into `0x70+idx` / `0x71` / `0x72` /
  `0x7F` (or `0x60+` for Gen I), and fills `gBlockRecvBuffer[0]` with the
  player's own command (the leader reads its own slot back).
- `GbTrade_StartSuccess` starts the anti-cloning exchange right after the trade
  animation, matching GSC's order.
- `GbTrade_IsSuccessDone` is polled before evolving/saving.
- `GbTrade_StartReexchange` starts `CheckLinkTimeout_Gen2` and rebuilds the next
  party block **before** the GBA flash save; the main-loop pump and
  `TimeCapsule_PollBlocked()` during flash write waits keep servicing it while
  the save runs.

Concrete points touched in `src/trade.c`:

| Location | Change |
|---|---|
| `CB2_CreateTradeMenu` | In GB mode, skip `OpenLink`/`Task_WaitForLinkPlayerConnection`; `gMain.state = 6`. |
| `BufferTradeParties` | In GB mode, wait for `GbProtocol_IsReady()` and use the party already parsed by `GbConvert_ParseTradeBlock`. |
| `CB1_UpdateLink` | In GB mode, call `GbTrade_Update()`; close the menu when `GbProtocol_IsExiting()`. |
| `SetReadyToTrade` | In GB mode, send `LINKCMD_READY_TO_TRADE` with the cursor (the normal Cable Club leader never sends it, so the GB would wait forever for the leader's offer). |
| `Leader_ReadLinkBuffer` | Unchanged: the adapter fills `gBlockRecvBuffer[1]` with `LINKCMD_*`. |
| `CB2_UpdateLinkTrade` | In GB mode, start the success exchange immediately after `TradeMons()`. |
| `CB2_TryLinkTradeEvolution` | In GB mode, wait for `GbTrade_IsSuccessDone()`, then start the re-exchange before the evolution/save. |
| `CB2_SaveAndEndTrade` | In GB mode, rely on the main-loop pump and the flash-wait `TimeCapsule_PollBlocked()` hook during the flash save; the success/re-exchange were already started. |
| `CB2_FreeTradeAnim` | Returns to the normal trade menu; the re-exchange completes there or during the save. |


#### Trade menu bytes (Gen I/II)

The Gen I/II trade menu exchanges two bytes per round with the base `0x70`
(Gen II) or `0x60` (Gen I):

- the index of the selected Pokémon (0-5);
- the answer of the confirm screen: `1` = the trade was canceled, `2` = the
  trade was confirmed.

The index of the second Pokémon is `1` as well and the index of the third
Pokémon is `2` as well, so the screen the partner is on has to be tracked to
tell them apart.  The implementation keeps the reference's `trading_state`
(`HAVE_OFFER` / `HAVE_ACCEPT` / `HAVE_SUCCESS`), `received_once` and
`sLastPeerAction` debounce instead of a separate `sPartnerState`.

| `LINKCMD_*` (Gen 3)              | Gen I/II byte | Meaning |
|---|---|---|
| `LINKCMD_READY_TO_TRADE` (idx)  | `base + idx`  | the selected Pokémon |
| `LINKCMD_INIT_BLOCK`            | `base + 2`    | the trade was confirmed |
| `LINKCMD_READY_CANCEL_TRADE`    | `base + 1`    | the trade was declined, both stay in the room |
| `LINKCMD_PLAYER_CANCEL_TRADE`   | `base + 1`    | idem |
| `LINKCMD_PARTNER_CANCEL_TRADE`  | `base + 1`    | idem |
| `LINKCMD_REQUEST_CANCEL`        | `base + 0xF`  | the player cancels; stays in the menu waiting for the partner |
| `LINKCMD_BOTH_CANCEL_TRADE`     | `base + 0xF`  | both canceled; exchange the exit byte and leave the room |

`0xF` is the byte pokecrystal sends in the CANCEL row of its party menu
(`LinkTradePartymonMenuCheckCancel`): it is a synchronized cancel action.
When both games send it, both leave the trade menu/room; if one selects a
Pokemon instead, both stay in their menus (the canceler receives the offer and
the trader receives the cancel status).  `TimeCapsule_EventScript_ConfirmLeaveRoom`
also routes the room's south arrow warp through the Cable Club confirmation
and termination message even when the GB cannot be notified.

#### The room negotiation

Before the room is selected, the GB's `wLinkMode` is `LINK_NULL`, so its
receptionist action uses the **0x60** high nibble (`0x61` for action 1).  Once
the GB enters the Trade Center, `wLinkMode = LINK_TRADECENTER` and every trade
byte uses the **0x70** high nibble (`0x75`, `0x76`, `0x70+i`, ...).

The GB's `.Receive` only accepts a byte (and only then updates
`wOtherPlayerLinkAction`) when its high nibble matches the mode.  The GBA
therefore answers the receptionist with `0x61`, then the room sync with
`0xD1`:

```
GB: 0x61 (receptionist action 1) -> GBA: 0x61
GB: 0xD1 (Link_EnsureSync, room 1) -> GBA: 0xD1
GB: 0x00 0x00 (LinkDataReceived acks) -> GBA: 0x00 0x00
```

The GBA's enter-room table is the reference master table:

```
send 0x01 0x61 0xD1 0x00
recv 0x61 0xD1 0x00 0x00
```

`0x01` is the establishment byte that tells the GB to use the external clock;
it doubles as the first entry of the table.


#### The trade start handshake (0x75 / 0x76)

The Gen I/II trade does not start with the block directly.  pokecrystal's
`CheckLinkTimeout_Gen2` does two checks and the slave reads the byte of the
**previous** exchange (the slave is one exchange behind, because it queues its
byte in the exchange that follows the one it just received):

1. it sends its action `5` (`0x75`) and waits until the master sends `0x75`;
2. it sends its action `6` (`0x76`) and waits until the master sends `0x76`.

So the master has to send `0x76` **before** the slave reads it, which means it
must not wait for the slave's `0x76`.  The sequence is the one of
Pokemon-Gen3-to-GenX's master table
(`gen2_start_trade_start_trade_procedure`):

```
master: 0x75  ->  waits for 0x75
master: 0x75  ->  waits for 0x00 (the acknowledgement of the slave)
master: 0x76  ->  waits for 0xFD (the preamble of the block)
```

The GBA therefore sends `0x75` when the room sync is acknowledged, and `0x76`
when the GB acknowledges the start-trade byte (the `0x00` that follows its
`0x75`).  A master that only sends `0x76` after receiving the slave's `0x76`
makes pokecrystal read a `0x75` in its second check and report a timeout, so
the trade never starts.

Like a real Gen 3 link, the leader reads its own command back from slot 0
(`gBlockRecvBuffer[0]`), so `GbTrade_SendBlock` fills it in. Without it the
leader would never see that the player canceled the trade.

### 6.8 `gLinkPlayers` and partner data

Before entering the menu, fill:

```c
gLinkPlayers[1].name          = GB trainer name (converted to Gen3)
gLinkPlayers[1].trainerId     = GB OT ID
gLinkPlayers[1].language      = detected language / GBA
gLinkPlayers[1].version       = VERSION_EMERALD
gLinkPlayers[1].progressFlags = 0
```

`GetMultiplayerId()` must return 0 so the menu uses `gLinkPlayers[1]` as the
partner. No real GBA session is needed.

### 6.9 Saving and session order

Required order to keep GSC's post-trade `CheckLinkTimeout_Gen2` alive:

1. handshake + detection + room selection;
2. check party compatibility;
3. save the GBA game (if not already done);
4. warp to the room;
5. the player sits → initial RN + party + patch list + mail exchange;
6. trade menu (offers/accept);
7. animation;
8. **success exchange immediately after the animation**, before the GBA save;
9. start the re-exchange (`CheckLinkTimeout_Gen2` + next party block) **before**
   the evolution/save;
10. evolve and save while the main-loop pump and the flash-wait hook
    (`TimeCapsule_PollBlocked`) answer `0x75`/`0x76` and stream the next block;
11. return to the menu.

GSC saves and then immediately starts the next `CheckLinkTimeout_Gen2`.
Saving before our success byte makes that handshake late and produces “Too
much time has elapsed.” on the GB.  Starting the re-exchange before the save
also means the GB's next party block is already being serviced while the GBA
writes flash.

### 6.10 Configuration

`include/config/time_capsule.h`:

```c
// FALSE by default; `make TIME_CAPSULE_LOG=1` defines it as TRUE.
#define TIME_CAPSULE_DEBUG_LOG           FALSE
#define TIME_CAPSULE_DEFAULT_MET_LOCATION METLOC_IN_GAME_TRADE
#define TIME_CAPSULE_PARTNER_IS_FEMALE   FALSE
```

### 6.11 Specials

Add to `data/specials.inc`:

```asm
def_special TimeCapsule_TryConnect, waitstate=1
def_special TimeCapsule_CloseLink
def_special TimeCapsule_CheckParty
def_special TimeCapsule_GetGeneration
def_special TimeCapsule_StartBattle
```

And declare the functions in `include/time_capsule.h`.

---

## 7. Colosseum: feasibility and approach

### 7.1 What the battle protocol does

In a Gen II link battle:

1. both games exchange RN + party + patch list (same as trade, without mail);
2. `StartBattle` starts the local battle engine;
3. each turn, each game sends an action:
   - `0x80-0x83` = move 1-4,
   - `0x84-0x89` = switch to Pokémon 1-6,
   - `0x8E` = Struggle,
   - `0x8F` = flee/end;
4. the RNGs are synchronised (`wLinkBattleRNs`), so both engines compute the
   same result;
5. no damage or HP is sent: each game simulates the battle from the same inputs.

In Gen I the actions use base `0x60` (according to the
`PokemonGB_Online_Trades_and_Battles` notes), not `0x80`.

### 7.2 Why it is a separate project

The GBA would have to run an **exact Gen II battle engine** (and another Gen I
one) so the two sides do not desynchronise:

- Gen II type chart (Dark/Steel, effectiveness changes),
- damage formula, criticals, STAB, weather, status,
- turn order, priorities, items, abilities (none in Gen II),
- moves with special effects (Metronome, Mimic, Beat Up, Counter, etc.),
- PP management, Struggle, switching, fleeing,
- shared RNG.

The Gen III battle engine cannot be reused: the mechanics do not match.
Porting the `pokecrystal` engine is possible but amounts to months of work and
a huge bug surface.

### 7.3 Recommendation

- **v1:** complete Trade Center for Gen I and Gen II.
- **v1.1:** Colosseum Gen II, if the Gen II engine is accepted.
- **v2:** Colosseum Gen I (separate Gen I engine).

In the meantime, the NPC's COLOSSEUM option can show a clear message or be
hidden by config. Do not promise it for the first release.

### 7.4 Note on battle save order

Colosseum has no trade and no per-battle save; the flow is different. It can be
postponed without affecting Trade Center.

---

## 8. Testing

> The emulation environment is assumed to be able to connect the emulated GBA
> with the GB/GBC emulator. The plan does not depend on real cables.

### 8.1 Unit tests (no link)

In `test/time_capsule.c`, using the `pokeemerald-expansion` harness:

- Gen3 → Gen2 → Gen3 for every species 1..251:
  - species, level, exp, moves, PP, gender, shininess, Unown, friendship,
    Pokérus, item;
- Gen3 → Gen1 → Gen3 for every species 1..151;
- edge cases:
  - Mew/Celebi,
  - Unown A-Z, ?/!,
  - female shiny 7:1,
  - Egg,
  - mail,
  - level 100,
  - 252 EVs,
  - 31 IVs,
  - JP/INT names,
  - unsupported characters;
- patch list: blocks with many `0xFE`, offsets in both parts;
- big-endian serialisation of every Gen I/II field;
- exact block sizes (424/450/200/390/17).

### 8.2 Protocol tests with a simulated peer

The committed simulator is:

```
python tools/time_capsule/tests/sim_protocol.py
```

It models the GBA state machine, `CheckLinkTimeout_Gen2` (action 5 and 6,
including the acknowledge frames and the busy wait) and the three
`Serial_ExchangeBytes` chunks.  It asserts:

- `wOtherPlayerLinkMode == 5` after check 5;
- `wOtherPlayerLinkMode == 6` after check 6 (the 0x00 -> 0x76 timing);
- the 1041 payload bytes of the three chunks arrive exactly;
- the exit handshake: the exit byte is held while Crystal sends its ten
  receive and ten acknowledge frames, a slower peer keeps the idle window
  alive past the old fixed 24 frames, the grace period ignores stale `0x00`
  bytes, the 180 frame hard cap still releases silent and endlessly active
  peers, and Gen I uses `0x6F` with the short idle window;
- the success hold: stale peer `0x00` bytes during Crystal's save do not
  prevent the fixed 20-frame hold from releasing, and an early `0x75` fallback
  releases immediately.

The script exits with a non-zero code on failure, so it can be wired into CI.

### 8.3 Emulator tests

- GBA emulated with the modified `pokeemerald-expansion`;
- GB/GBC emulated with Crystal (Gen II) and Red (Gen I);
- GBA ↔ GB link bridge (the one in the `mgba` folder or whatever the
  environment uses);
- test:
  1. Crystal from any Pokémon Center → Trade Center;
  2. Crystal → Colosseum (when it exists);
  3. Red/Blue/Yellow → Cable Club Trade Center;
  4. wrong room;
  5. cancel in the menu;
  6. two trades in a row;
  7. incompatible Pokémon (species/move/mail/Egg);
  8. disconnect mid-session;
  9. save and re-enter;
  10. clean exit.

### 8.4 Traces and debugging

`TIME_CAPSULE_DEBUG_LOG` is FALSE by default.  Build a logging ROM with
`make TIME_CAPSULE_LOG=1` (it uses a separate `build/emerald-tclog` object
directory and writes `pokeemerald-tclog.gba`, so toggling the flag does not mix
objects or outputs); a normal `make` builds `pokeemerald.gba` without the
trace.  When enabled it emits a complete trace through mGBA's debug
register at `MGBA_LOG_ERROR`, so it is captured even if the emulator log filter
hides info/debug messages.  Every line starts with `TC f=<frame>`; `f` is
`gTcLogFrame`, incremented once per rendered frame by
`TimeCapsule_UpdateLink()`.  Capture the mGBA log and filter for `TC `.

Frame trace line (one line per frame that carried at least one real byte, i.e.
a received byte other than `0xFE`; frames with only `0xFE` no-data clocks and
frames with no transfer are silent):

```
TC f=1234 F56 S4/6/0 idx42 tx14[75 FE ... ] rx14[75 75 75 ... ] x0 e0
```

- `F`: protocol `sFrameCounter`; `S`: `state/startState/tradingState`;
  `idx`: `sBufferCounter`.
- `tx[n][..]` / `rx[m][..]`: every byte actually clocked on the cable in that
  frame.  The line only appears when `rx` contains data, so idle `0xFE`
  retries do not flood the log; when it appears, all bytes (including `FE`)
  are shown so retries and gaps are visible.
- `x`: why the 14-exchange burst stopped: `0` full burst, `2` reply timeout,
  `3` deferred party validation, `4` protocol deactivated mid-burst.
- `e`: `sResult` error code.
- Idle heartbeat (no real bytes that frame, only every 300 frames / 5 s):
  `TC f=... idle F... S.../.../... idx... tx=XX no=.. fe=.. e=.. sh=.. p.. g..`,
  where `no` is `sNoDataFrames`, `fe` the number of `0xFE` replies in that
  frame, `sh` the success hold countdown, `p` = `partyCheckPending` /
  `postTradeReexchange`, `g` = `linkEstablished`.  It is accompanied by
  `TC link: x=... tx=... rx=... siocnt=...`.
- State/sub-state transitions log one `TRANS rx=XX state A->B sub C->D idx N
  tx=XX` line.  Repeated bytes that do not change state/index are not logged
  individually; they are visible in the frame `tx`/`rx` trace.

Milestone lines use the same `TC f=...` frame stamp so delays can be measured
directly by subtracting consecutive frame numbers:

- `TRYCONNECT`, `PREFLIGHT`, `INIT`, `LINK init`, `DETECT gen2 byte=61`,
  `ROOM gen1 byte=D4`, `PEND gen=2`, `BUILD OK gen=2 room=1 party=444`,
  `PARSE count=...`, `REEX start`, `REEX done` / `BULK ready`.
- UI/menu: `CONNECT established`, `CONFIRM ...`, `WARP start`,
  `WARP field loaded`, `EXCHANGE wait start`, `EXCHANGE ready`,
  `MENU parties ready`, `MENU open`, `MENU player offer slot=...`,
  `MENU start trade playerSlot=... partnerSlot=...`.
- Trade/post-trade: `ANIM start`, `SUCC start`, `SUCC saw`, `SUCC hold expired`,
  `SUCC 0x75 fallback`, `ANIM done`, `EVO entry`, `EVO success done ->
  start reexchange`, `EVO check target=...`, `EVO finished`,
  `SAVE state0 standby`, `SAVE standby done`, `SAVE start`, `SAVE init`,
  `SAVE sectors done`, `SAVE replace last sector`, `SAVE delay done`,
  `SAVE signature`, `SAVE post-delay done`, `SAVE fade start/done`,
  `SAVE bgm stopped`, `SAVE done -> trade menu`, `FREETRADE`.
- Errors/exit: `ERR code=...`, `EXITREQ`, `EXIT begin`, `EXIT finish`,
  `CLOSE requested`, `CLOSE done`, `MENU error/finish trigger`,
  `MENU exit trigger`, `MENU exit canceled trade`.

Compare the `tx` stream with Crystal's `home/serial.asm` (`WaitLinkTransfer`,
`LinkTransfer`) and `engine/link/link.asm` (`CheckLinkTimeout_Gen2` actions 5
and 6 and the post-save `Gen2ToGen2LinkComms` sequence), and with
`Pokemon-Gen3-to-Gen-X/source/communicator.c` / `Poke_Transporter_GB` for the
master table.  Keep traces of good sessions for regression tests and measure
VBlank time during the session to confirm no bytes are lost.

---

## 9. Risks and open questions

Implemented and no longer open:

- ~~GBA slave/VBlank bit loss~~: the implementation polls the SIO transfer from
  the main loop (no serial IRQ) and paces one byte per ~12 scanlines.  The
  earlier SI-ready gate was removed because it reduced throughput to ~1 byte
  per five frames; unarmed slots return `0xFE` and are ignored.
- ~~Item mapping~~: generated by name from `item_gen3_to_12.bin` /
  `item_gen12_to_3.bin`, with `invalid_held_items.bin` applied.
- ~~EV/stat exp~~: total-EV collapse (`convert_evs_of_gen3`) and zero EVs in
  the reverse direction, exactly like the reference.
- ~~PP~~: base PP + PP Ups with the six-bit cap.
- ~~Base stats~~: Gen I/II tables from the reference, not the expansion's
  modern values.
- ~~PID legality~~: Option A is in use; it reproduces nature, gender, Unown
  and shininess.  Fully fabricated Gen3 origins remain optional.
- ~~Mew/Celebi~~: the anti-cloning byte is sent after the GBA save and the
  re-handshake is caught from the GB's `0x75`.
- ~~Mail~~: blocked; the outgoing mail block is empty.
- ~~Save order~~: the stream is paused (`0xFE`) while the GBA writes flash.
- ~~Exit~~: dedicated `0x7F` exchange, not the GBA `CloseLink`.

Still open / intentionally out of scope:

1. **Japanese text**: the JP charset/name length differ (6 bytes); the
   international tables are always used.  A JP mode needs separate party
   struct sizes and language selection.
2. **Regional/alternative forms**: rejected; no Gen I/II equivalent.
3. **Nature at level 100**: there is no room to encode it in the exp (the
   reference also loses it at level 100).  Levels 2-4 with an exp range < 25
   are the other edge case.
4. **Special met data** (`special_encounters_gen2_bin`): not used; it is the
   reference's table of event-Pokémon met data (met location, level and a
   `force_crystal` flag).  Normal trades use the in-game-trade met data
   (location/level/time 1 for a female OT, cleared for a male OT), like the
   reference's `force_crystal` logic.
5. **Colosseum**: still a separate battle-engine project.
6. **GBA-master/slave on real hardware**: the protocol, simulator and SIO
   driver (`gb_link.c/.h`, external-clock slave + serial IRQ + bounded role
   negotiation + SIO state restore) support both clock roles.  The mGBA bridge
   still auto-completes external-clock GBA transfers and only drives
   GBA-master transfers, so phase 3 (mGBA `gblink.c`/`gbalink.c` GB-master ->
   GBA-slave clock propagation) is still pending.


---

## 10. Phased roadmap (status)

| Phase | Status |
|---|---|
| 0 — Skeleton and data | **Done** (polled SIO, generated tables, simulator) |
| 1 — Handshake and detection | **Done** (0x01/0x61/0xD1/0x00, 0x75/0x76, Gen I) |
| 1b — Dynamic master/slave protocol | **Protocol, simulator and SIO driver done** (role API, slave tables, Gen I/II, partner seat, external-clock IRQ path, live negotiation/fallback, SIO restore; mGBA bridge path pending phase 3) |
| 2 — Party block and patch list | **Done** (444/418 payloads, patch list, empty mail) |
| 3 — Trade menu | **Done** (offers 0x70+i/0x60+i, accept, success, re-exchange, exit) |
| 4 — Full conversion | **Done** (items, EVs, PP, stats, exp, validation) |
| 5 — NPC, maps and polish | **Done** (attendant, Trade Center warp, saves, messages) |
| 6 — Colosseum | **Pending** (battle engine + 0x85/0x86 protocol) |

Remaining work is concentrated in the “Still open” list of §9.  Colosseum is
explicitly not part of this implementation; the NPC shows the “under
adjustments” message.


---

## 11. Quick reference

### Sequences

```
CONNECTION
  GBA -> 0x01 (internal-clock master request, repeated until 0x61)
  GB  -> 0x02 / 0x01 (discovery probes, alternates)
  GB  -> 0x61 (receptionist action 1 for the Trade Center)

DETECTION
  Gen I  -> 0x60   ; GBA -> 0x60
  Gen II -> 0x61   ; GBA -> 0x01 until the next 0x61, then 0x61
  (force GSC Time Capsule mode: GBA -> 0x00)

ROOM
  Gen II: 0xD1 trade / 0xD2 colosseum
  Gen I : 0xD4 trade / 0xD5 colosseum

PRE-TRADE
  Gen II trade: 0x75 until 0x75, 0x75 until 0x00, then 0x76 until 0xFD
  Gen II battle: 0x85, 0x86 (not implemented)
  Gen I: 0x60, 0x60

BLOCKS
  RN: 7×0xFD + 10 bytes
  Party: 6×0xFD + 444 (Gen II) / 418 (Gen I)
  Patch: 3×0xFD + offsets + 0xFF (200 B)
  Mail: 5×0x20 + 198 + 84 + 103 (390 B, Gen II Trade Center only)

TRADE MENU
  Gen II: 0x70+i offer, 0x71 decline, 0x72 accept, 0x7F exit
  Gen I : 0x60+i offer, 0x61 decline, 0x62 accept, 0x6F exit
  idle: 0xFE

SUCCESS
  Gen II: 0x70+n (n=0 normal, 1 Mew, 2 Celebi); the trade is complete when the
          GB starts its next CheckLinkTimeout (0x75)
  Gen I : 0x60+n; then the GB returns with 0x60/0xFD

EXIT
  Gen II: 0x7F
  Gen I : 0x6F
```

### Reference files

- `Pokemon-Gen3-to-Gen-X/source/sio.c`
- `Pokemon-Gen3-to-Gen-X/source/communicator.c`
- `Pokemon-Gen3-to-Gen-X/source/sio_buffers.c`
- `Pokemon-Gen3-to-Gen-X/source/gen_converter.c`
- `Pokemon-Gen3-to-Gen-X/source/gen12_methods.c`
- `Pokemon-Gen3-to-Gen-X/source/party_handler.c`
- `Pokemon-Gen3-to-Gen-X/source/pid_iv_tid.c`
- `Poke_Transporter_GB/source/link_handler.cpp`
- `Poke_Transporter_GB/include/libraries/gba-link-connection/LinkSPI.hpp`
- `pokecrystal/home/serial.asm`
- `pokecrystal/engine/link/link.asm`
- `pokecrystal/engine/link/link_trade.asm`
- `pokecrystal/maps/Pokecenter2F.asm`
- `pokered/engine/link/cable_club.asm`
- `pokered/home/serial.asm`
- `pokered/engine/menus/main_menu.asm`
- `PokemonGB_Online_Trades_and_Battles/notes/gsc_trading_notes.txt`
- `PokemonGB_Online_Trades_and_Battles/utilities/gsc_trading.py`
- `PokemonGB_Online_Trades_and_Battles/utilities/gsc_battling.py`
- PCCS: https://github.com/Striaton-Lab-Team/Pokemon-Community-Conversion-Standard

Implementation files: `gb_protocol.c` (communicator.c), `gb_convert.c`
(sio_buffers.c), `gb_mon.c` (gen_converter.c/gen12_methods.c/party_handler.c),
`gb_link.c` (sio.c), `gb_trade_link.c` (main.c trade states).

