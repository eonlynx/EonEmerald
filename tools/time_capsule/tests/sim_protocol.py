#!/usr/bin/env python3
"""
Byte-level validation of the Time Capsule Gen II protocol.

This does not need a Crystal ROM.  It models:

  * the GBA master state machine of src/time_capsule/gb_protocol.c
    (check_if_continue / communicate_buffer with the reference tables);
  * pokecrystal's CheckLinkTimeout_Gen2 (actions 5 and 6, including the
    acknowledge frames and the busy wait);
  * pokecrystal's Serial_ExchangeBytes for the three Gen II Trade Center
    chunks (RNG, party, patch list + mail).

Run from the repository root:

    python tools/time_capsule/tests/sim_protocol.py

Exit code 0 means the handshake and all three chunks completed with the exact
payload.  It is intentionally deterministic: a regression in the tables or in
the 0x00 -> 0x76 timing makes it fail.
"""

import sys

SEND_NO_INFO = 0xFE
SYN = 0xFD
START = 0x75

UNK, ENT, WAI, STA, SYN_ST, PAR, DON = range(7)

LINKCMD_READY_TO_TRADE = 0xAABB
LINKCMD_INIT_BLOCK = 0xBBBB
LINKCMD_START_TRADE = 0xCCDD
LINKCMD_SET_MONS_TO_TRADE = 0xDDDD
LINKCMD_REQUEST_CANCEL = 0xEEAA
LINKCMD_BOTH_CANCEL_TRADE = 0xEEBB
LINKCMD_READY_CANCEL_TRADE = 0xBBCC
LINKCMD_PLAYER_CANCEL_TRADE = 0xDDEE
LINKCMD_PARTNER_CANCEL_TRADE = 0xEECC

# Slave (GB master) liveness timers from src/time_capsule/gb_protocol.c.
SLAVE_LEAVE_CONFIRM_FRAMES = 6
SLAVE_ROOM_GRACE_FRAMES = 120
SLAVE_ROOM_SILENT_FRAMES = 7200
SLAVE_MENU_SILENT_FRAMES = 7200
SLAVE_DETACH_BYTE = 0xFF


class Gba:
    def __init__(self, role="master", room=1):
        self.role = role
        self.is_master = role != "slave"
        self.room = room
        self.room_byte = 0xD0 | room
        self.sub = UNK
        self.idx = 0
        self.start_send = []
        self.start_recv = []
        self.enter_send = []
        self.enter_recv = []
        self._configure_tables()
        # Reference start_transfer(): the master preloads 0x01, the slave
        # starts with SEND_NO_INFO and answers 0x02 once it sees the probe.
        self.tx = 0x01 if self.is_master else SEND_NO_INFO
        self.connect_state = not self.is_master
        self.sizes = [10, 444, 587]
        self.size_idx = 0
        self.bc = 0
        self.base = 0
        self.base_pos_out = 0
        self.syn = 0
        self.syn_required = 6
        self.has_syn = False
        self.bcout = 0
        self.in_data = []
        self.out_data = [0x11] * 10 + [0x22] * 444 + [0x33] * 587
        self.block_done = False
        self.established = False
        self.trade_state = 0  # NO_INFO / HAVE_OFFER / HAVE_ACCEPT ...
        self.trade_offer = 0
        self.confirm_out = 1
        self.confirm_valid = False
        self.success_value = 0
        self.last_peer = 0xFF
        self.received_once = False
        self.peer_cancel_pending = False
        self.ignore_peer_cancel = False
        self.cancel_ack_seen = False
        self.local_cancel_peer_seen = False
        self.post_cancel_frames = 0
        self.room_grace = 0
        self.slave_idle = 0
        self.menu_silent = 0
        self.leave_candidate = False
        self.leave_frames = 0
        self.peer_left = False
        self.slave_error = False
        self.waiting_at_seat = False
        self.syn_tx = 0
        self.last_cmd = None
        self.last_arg = None
        self.success_done = False
        self.success_hold = 0
        self.start_guard = 0
        self.accept_pending = False
        self.peer_confirmed = False
        self.ack_frames = 0
        self.selection_hold = 0
        self.gen = 2
        self.gen1_state = None
        self.gen1_error = False
        self.gen1_synced = False
        self.post_trade = False
        self.exiting = False
        self.exit_value = 0x7F
        self.exit_hold_started = False
        self.exit_peer_active = False
        self.exit_idle = 0
        self.exit_frames = 0
        self.finished = False

    def _configure_tables(self):
        """Port of the role tables in communicator.c (and gb_protocol.c)."""
        if self.is_master:
            self.enter_send = [0x01, 0x61, self.room_byte, 0x00]
            self.enter_recv = [0x61, self.room_byte, 0x00, 0x00]
            self.start_send = [START, START, 0x76, SEND_NO_INFO, SEND_NO_INFO]
            self.start_recv = [START, 0x00, SYN, SEND_NO_INFO, SEND_NO_INFO]
        else:
            self.enter_send = [0x02, 0x61, self.room_byte, 0x00]
            self.enter_recv = [0x01, 0x61, self.room_byte, 0x00]
            self.start_send = [START, START, 0x00, 0x76, 0x76]
            self.start_recv = [START, START, 0x76, 0x76, 0x76]

    def set_role(self, role):
        """C GbProtocol_SetRole(): reconfigure tables, keep CONNECT default."""
        self.role = role
        self.is_master = role != "slave"
        self.connect_state = not self.is_master
        self._configure_tables()
        if self.sub == UNK:
            self.tx = 0x01 if self.is_master else SEND_NO_INFO

    def resolve_role(self, clocked_internally, received=0):
        """C GbProtocol_ResolveRole(): clock owner decides master/slave."""
        self.set_role("master" if clocked_internally else "slave")
        if self.sub != UNK:
            return
        if self.is_master:
            self.tx = 0x01
        else:
            self.tx = 0x02
        if received not in (0x00, SEND_NO_INFO, 0x01, 0x02):
            self.process(received)

    def set_waiting_at_seat(self, waiting):
        """C GbProtocol_SetWaitingAtSeat(): gate starting the trade exchange."""
        self.waiting_at_seat = waiting
        if self.sub == WAI:
            if self.is_master:
                self.tx = START if waiting else SEND_NO_INFO
            else:
                self.tx = SEND_NO_INFO

    def check_if_continue(self, data, sends, recvs, size, new_state, new_send):
        if data == recvs[self.idx]:
            self.idx += 1
            if self.idx >= size or sends[self.idx] == SEND_NO_INFO:
                self.idx = 0
                self.sub = new_state
                if self.role == "slave" and new_state == WAI:
                    self.room_grace = SLAVE_ROOM_GRACE_FRAMES
                return new_send
        return sends[self.idx]

    def _reset_between_sync(self):
        self.has_syn = False
        self.syn = 0
        self.syn_required = 6 if self.size_idx == 1 else 3
        self.bc = 0
        self.bcout = 0

    def communicate(self, data):
        """C TcCommunicateBuffer(): master keeps its validated tuning; slave
        follows communicate_buffer(data, is_master=0) literally, including
        base_pos_out and the size - base_pos_out last-chunk completion."""
        ignore = False

        if not self.has_syn:
            if not self.is_master:
                if self.syn > 30:
                    if data == SYN:
                        self.base_pos_out = 0
                        ignore = True
                    else:
                        self.has_syn = True
                else:
                    if self.syn < 3:
                        if data != SEND_NO_INFO and data == SYN:
                            self.syn += 1
                        return SYN
                    if data != SEND_NO_INFO and data != SYN:
                        self.has_syn = True
                        self.base_pos_out = 1
                    else:
                        if data != SEND_NO_INFO:
                            self.syn += 1
                        return SYN
            else:
                if self.syn >= 30:
                    self.syn = 30
                if self.syn < self.syn_required:
                    if data != SEND_NO_INFO and data == SYN:
                        self.syn += 1
                    return SYN
                if data != SEND_NO_INFO and data != SYN:
                    self.has_syn = True
                else:
                    if data != SEND_NO_INFO:
                        self.syn += 1
                    return SYN

        if not ignore and data != SEND_NO_INFO:
            self.in_data.append(data)
            self.bc += 1
            complete = (self.bc == self.sizes[self.size_idx])
            if (not self.is_master
                    and self.size_idx == len(self.sizes) - 1
                    and self.bc == self.sizes[self.size_idx] - self.base_pos_out):
                complete = True
            if complete:
                self.base += self.sizes[self.size_idx]
                self.size_idx += 1
                self._reset_between_sync()
                if self.size_idx >= len(self.sizes):
                    self.block_done = True
                    return SEND_NO_INFO
                if self.bcout < self.sizes[self.size_idx - 1]:
                    return self.out_data[self.base - 1]
                return 0

        self.bcout += 1
        if self.bcout > self.sizes[self.size_idx]:
            self.bcout = self.sizes[self.size_idx]
        return self.out_data[self.bcout - 1 + self.base]

    def process_slave_connect(self, data):
        """C GB_STATE_CONNECT for a clock slave."""
        if data in (0x01, 0x02):
            self.tx = 0x02
            return
        if data == 0x00:
            return
        if data == 0x60:
            self.gen = 1
            self.gen1_state = "sync"
            self.tx = 0x60
            return
        if data in (0xD4, 0xD5):
            self.gen = 1
            self.gen1_state = "room_wait"
            self.tx = data
            self.established = True
            return
        if data in (0x61, 0x62, 0x71, 0x72):
            self.gen = 2
            self.sub = ENT
            self.idx = 1
            self.tx = self.enter_send[1]  # 0x61, first marker not consumed
            return
        if data in (0xD1, 0xD2):
            if data != self.room_byte:
                return
            self.gen = 2
            self.sub = ENT
            self.idx = 2
            self.tx = self.enter_send[2]
            self.established = True
            return
        if data == START:
            self.gen = 2
            self.sub = STA
            self.idx = 0
            self.tx = self.start_send[0]
            return
        if data == 0x7F:
            self.request_exit(data)

    def process_gen1(self, data):
        if self.gen1_state == "sync":
            if data == 0x60:
                self.tx = 0x60
            elif data in (0xD4, 0xD5):
                wanted = 0xD4 if self.room == 1 else 0xD5
                if data != wanted:
                    self.gen1_error = True
                    return
                self.tx = data
                self.established = True
                self.gen1_state = "room_wait"
            elif data == 0xD0:
                self.tx = SEND_NO_INFO
            elif data == 0xD6:
                self.gen1_error = True
        elif self.gen1_state == "room_wait":
            if (data & 0xF0) == 0x60:
                self.tx = 0x60
            elif data == SYN:
                self.gen1_state = "bulk"
                self.gen1_synced = False
                self.tx = SYN
        elif self.gen1_state == "bulk":
            if not self.gen1_synced and data == SYN:
                self.gen1_synced = True
            self.tx = SEND_NO_INFO

    def _init_transfer_data(self):
        self.base = 0
        self.base_pos_out = 0
        self.size_idx = 0
        self.has_syn = False
        self.syn = 0
        self.syn_required = 3
        self.bc = 0
        self.bcout = 0
        self.sub = PAR

    def idle(self, data):
        if not self.is_master:
            # Port of TcProcessIdle() slave branch: wait for the GB master,
            # never start 0x75 proactively.
            if data in (0x01, 0x02):
                self.idx = 0
                self.sub = ENT
                self.tx = self.enter_send[0]
                return
            if data in (0x61, 0x62, 0x71, 0x72):
                self.idx = 1
                self.sub = ENT
                self.tx = self.enter_send[1]
                return
            if (data & 0xF0) == 0xD0:
                if data in (0xD1, 0xD2):
                    if data != self.room_byte:
                        return
                    self.established = True
                self.idx = 2
                self.sub = ENT
                self.tx = self.enter_send[2]
                return
            if data == START:
                if not self.waiting_at_seat:
                    self.tx = SEND_NO_INFO
                    return
                self.idx = 0
                self.sub = STA
                self.tx = self.start_send[0]
                return
            if data == 0x7F:
                self.request_exit(data)
                return
            if data == 0x00:
                # Isolated 0x00: WaitForOtherPlayerToExit unless a 0x75 of a
                # new console exchange follows within the confirm window.
                if self.room_grace == 0:
                    self.leave_candidate = True
                    self.leave_frames = SLAVE_LEAVE_CONFIRM_FRAMES
                self.tx = SEND_NO_INFO
                return
            self.tx = SEND_NO_INFO
            return

        # Gen I markers never run the Gen II handshake.
        if self.gen1_state is None and self.sub == UNK and data == 0x60:
            self.gen = 1
            self.gen1_state = "sync"
            self.tx = 0x60
            return
        if (self.gen1_state is None and self.sub == UNK
                and data in (0xD4, 0xD5)):
            self.gen = 1
            self.gen1_state = "room_wait"
            self.tx = data
            self.established = True
            return
        if data in (0x61, 0x62, 0x71, 0x72):
            self.idx = 0
            self.sub = ENT
            self.tx = 0x01
            return
        if (data & 0xF0) == 0xD0:
            # Link_EnsureSync accepts the whole 0xD0..0xDF range; the GBA
            # answers with its own room byte and waits for the two 0x00 acks.
            if data in (0xD1, 0xD2):
                self.established = True
            self.idx = 2
            self.sub = ENT
            self.tx = self.room_byte
            return
        if data == START:
            if not self.waiting_at_seat:
                self.tx = SEND_NO_INFO
                return
            self.idx = 0
            self.sub = STA
            self.tx = START
            return
        if self.sub == WAI and not self.waiting_at_seat:
            self.tx = SEND_NO_INFO
        else:
            self.tx = 0x01 if self.sub == UNK else START

    def _phase_tx(self):
        """The byte this phase owns; never shared between phases."""
        if self.trade_state == 1:  # selection
            return 0x70 + self.trade_offer
        if self.trade_state == 3:  # selection acknowledge
            return SEND_NO_INFO
        if self.trade_state in (2, 4):  # confirmation
            return 0x70 + self.confirm_out if self.confirm_valid else SEND_NO_INFO
        if self.trade_state in (6, 7):  # local cancel / post-cancel hold
            return 0x7F
        if self.trade_state == 5:  # success
            return 0x70 | self.success_value
        return SEND_NO_INFO

    def _menu_tx(self):
        if self.trade_state == 1 and self.syn_tx < 3:
            return SEND_NO_INFO
        return self._phase_tx()

    def wire(self):
        """The byte on the wire right now, even if no new input arrived."""
        if self.selection_hold and self.trade_state in (1, 3):
            return 0x70 + self.trade_offer
        return self._menu_tx()

    def send_trade_command(self, cmd, arg):
        if cmd == LINKCMD_READY_TO_TRADE:
            self.received_once = False
            self.last_peer = 0xFF
            self.syn_tx = 0
            self.trade_offer = arg & 0xF
            self.confirm_out = 1
            self.confirm_valid = False
            self.trade_state = 1
            self.accept_pending = False
            self.peer_confirmed = False
            self.cancel_ack_seen = False
        elif cmd == LINKCMD_INIT_BLOCK:
            if self.trade_state in (1, 3, 4):
                # The selection exchange or its acknowledgement is still
                # running: hold the accept and keep the phase byte on the
                # wire.
                self.accept_pending = True
            else:
                self.received_once = False
                self.last_peer = 0xFF
                self.syn_tx = 0
                self.peer_cancel_pending = False
                self.ignore_peer_cancel = False
                self.cancel_ack_seen = False
                self.confirm_out = 2
                self.confirm_valid = True
                self.trade_state = 2
                if self.peer_confirmed:
                    self.last_cmd = LINKCMD_INIT_BLOCK
                    self.last_arg = 0
        elif cmd == LINKCMD_READY_CANCEL_TRADE:
            self.received_once = False
            self.last_peer = 0xFF
            self.syn_tx = 0
            self.accept_pending = False
            self.peer_confirmed = False
            self.peer_cancel_pending = False
            self.ignore_peer_cancel = False
            self.cancel_ack_seen = False
            self.confirm_out = 1
            self.confirm_valid = True
            self.trade_state = 2
        elif cmd == LINKCMD_REQUEST_CANCEL:
            # Local player chose Cancel trade? YES: synchronized 0xF action,
            # stay in the trade menu and present the cancel byte.
            self.received_once = False
            self.last_peer = 0xFF
            self.syn_tx = 0
            self.accept_pending = False
            self.peer_confirmed = False
            self.confirm_out = 1
            self.confirm_valid = False
            self.cancel_ack_seen = False
            self.local_cancel_peer_seen = False
            self.trade_state = 6
        elif cmd in (LINKCMD_PLAYER_CANCEL_TRADE,
                     LINKCMD_PARTNER_CANCEL_TRADE):
            # Mixed cancel exchange resolved; stay in the trade menu.
            self.received_once = False
            self.last_peer = 0xFF
            self.syn_tx = 0
            self.accept_pending = False
            self.peer_confirmed = False
            self.peer_cancel_pending = False
            self.ignore_peer_cancel = True
            self.cancel_ack_seen = False
            self.local_cancel_peer_seen = False
            self.confirm_out = 1
            self.confirm_valid = False
            self.trade_state = 0
        elif cmd == LINKCMD_BOTH_CANCEL_TRADE:
            # Both canceled: hold 0xF until Crystal's 0x00 acknowledge, then
            # reset for the next console exchange (stay in the room).
            self.received_once = False
            self.last_peer = 0xFF
            self.syn_tx = 0
            self.accept_pending = False
            self.peer_confirmed = False
            self.peer_cancel_pending = False
            self.ignore_peer_cancel = False
            self.confirm_out = 1
            self.confirm_valid = False
            self.party_ready = False
            self.last_cmd = LINKCMD_BOTH_CANCEL_TRADE
            self.last_arg = 0
            if self.cancel_ack_seen:
                self.reset_for_next_exchange()
                return
            self.trade_state = 7
            self.post_cancel_frames = 0
            self.tx = 0x7F
            return
        elif cmd == LINKCMD_START_TRADE:
            self.success_done = False
            self.success_hold = 0
            self.received_once = False
            self.start_guard = 0
            self.trade_state = 5
            self.accept_pending = False
            self.peer_confirmed = False
            self.peer_cancel_pending = False
            self.ignore_peer_cancel = False
            self.cancel_ack_seen = False
        # SET_MONS_TO_TRADE and other menu-only commands are ignored.
        self.tx = self._phase_tx()

    def reset_for_next_exchange(self):
        """C TcResetForNextExchange: back in the room, wait for console 0x75."""
        self.party_ready = False
        self.trade_state = 0
        self.confirm_out = 1
        self.confirm_valid = False
        self.received_once = False
        self.peer_cancel_pending = False
        self.ignore_peer_cancel = False
        self.cancel_ack_seen = False
        self.local_cancel_peer_seen = False
        self.post_cancel_frames = 0
        self.last_peer = 0xFF
        self.accept_pending = False
        self.peer_confirmed = False
        self.selection_hold = 0
        self.syn_tx = 0
        self.room_grace = SLAVE_ROOM_GRACE_FRAMES
        self.slave_idle = 0
        self.menu_silent = 0
        self.leave_candidate = False
        self.leave_frames = 0
        self.sub = WAI
        self.idx = 0
        self.tx = START if (self.is_master and self.waiting_at_seat) else SEND_NO_INFO

    def _report(self, cmd, arg, data):
        self.last_cmd = cmd
        self.last_arg = arg
        self.last_peer = data
        self.trade_state = 0

    def _process_selection(self, data):
        """C TcProcessSelectionByte for NO_INFO / HAVE_OFFER / LOCAL_CANCEL."""
        if self.trade_state == 7:
            # Only a 0x00 after the peer's cancel 0xF belongs to this cancel
            # exchange; stale acknowledges from an older exchange are ignored.
            if data == 0x00 and self.local_cancel_peer_seen:
                self.reset_for_next_exchange()
            return

        if data == 0x00:
            if self.trade_state == 6 and self.local_cancel_peer_seen:
                self.cancel_ack_seen = True
            if self.ignore_peer_cancel:
                self.ignore_peer_cancel = False
                self.last_peer = 0xFF
                self.received_once = False
            return

        if not ((0x70 <= data < 0x76) or data == 0x7F):
            return

        if self.ignore_peer_cancel:
            if data == 0x7F:
                self.last_peer = data
                return
            if 0x70 <= data < 0x76:
                self.ignore_peer_cancel = False
                self.last_peer = 0xFF
                self.received_once = False
            else:
                return

        if data == self.last_peer:
            return
        if not self.received_once:
            self.received_once = True
            return
        self.received_once = False

        if data == 0x7F:
            # Cancel action, not a room exit: report a cancel request once and
            # keep the phase byte (0xFE / offer / 0x7F) on the wire.
            if self.trade_state == 6:
                self.local_cancel_peer_seen = True
            if not self.peer_cancel_pending:
                # New cancel exchange: an earlier 0x00 was not its ack.
                self.cancel_ack_seen = False
                self.last_cmd = LINKCMD_REQUEST_CANCEL
                self.last_arg = 0
                self.peer_cancel_pending = True
            self.last_peer = data
            return

        if self.trade_state == 0:
            # GBA is still browsing; the GB stays in WAITING..!
            return

        if self.trade_state == 6:
            # Partner selected a Pokemon while we are canceling.
            self.last_cmd = LINKCMD_READY_TO_TRADE
            self.last_arg = data - 0x70
            self.last_peer = data
            return

        # HAVE_OFFER: both selections are known.
        self.last_cmd = LINKCMD_READY_TO_TRADE
        self.last_arg = data - 0x70
        self.last_peer = 0xFF
        self.received_once = False
        self.trade_state = 3  # WAIT_ACK
        self.ack_frames = 0
        self.selection_hold = 1
        self.confirm_valid = False

    def _get_accept(self, data):
        if data in (0x71, 0x72):
            if data != self.last_peer:
                if not self.received_once:
                    self.received_once = True
                else:
                    self.received_once = False
                    if (data == 0x72 and self.confirm_valid
                            and self.confirm_out == 2):
                        self._report(LINKCMD_INIT_BLOCK, 0, data)
                    else:
                        self.confirm_out = 1
                        self.confirm_valid = True
                        self._report(LINKCMD_READY_CANCEL_TRADE, 0, data)

    def trade_menu(self, data):
        # One emulator frame passed since the previous exchange.
        if self.selection_hold:
            self.selection_hold -= 1

        # ProcessByte() drops SERIAL_NO_DATA_BYTE before the trade-menu
        # handler, so a 0xFE must not advance any counter here either.
        if data == SEND_NO_INFO:
            return

        # A 0x75 while the success phase is active is the next
        # CheckLinkTimeout.  Enter the start table, but guard the first 0x00:
        # Crystal's previous acknowledge may still be in flight.
        if self.trade_state == 5 and data == START:
            self.success_done = True
            self.success_hold = 0
            self.sub = STA
            self.idx = 0
            self.start_guard = 1
            self.trade_state = 0
            self.tx = START
            return

        # Selection phases (idle, offer, local cancel, post-cancel) share one
        # exchange.
        if self.trade_state in (0, 1, 6, 7):
            if self.trade_state == 1 and self.syn_tx < 3:
                self.syn_tx += 1
                self.tx = SEND_NO_INFO
                return
            self.tx = self._phase_tx()
            self._process_selection(data)
            return

        # The byte for this exchange belongs to the phase active before the
        # handler runs; the handler only changes the phase.
        self.tx = self._menu_tx()

        if self.trade_state == 3:
            ack_over = False
            # Only 0x00 is meaningful here: Crystal's selection acknowledge.
            # A repeated 0x7X is its selection offer, not a confirmation.
            if data == 0x00:
                ack_over = True
            else:
                self.ack_frames += 1
                if self.ack_frames > 24:
                    ack_over = True
            if ack_over:
                self.trade_state = 4
                self.last_peer = 0xFF
                self.received_once = False
                if self.accept_pending:
                    self.accept_pending = False
                    self.confirm_out = 2
                    self.confirm_valid = True
                    self.trade_state = 2
                    if self.peer_confirmed:
                        self.last_cmd = LINKCMD_INIT_BLOCK
                        self.last_arg = 0
            return

        if self.trade_state == 4:
            if data == 0x71:
                self._report(LINKCMD_READY_CANCEL_TRADE, 0, data)
                self.accept_pending = False
                self.confirm_out = 1
                self.confirm_valid = True
                self.trade_state = 2
                return
            if self.accept_pending:
                self.accept_pending = False
                self.confirm_out = 2
                self.confirm_valid = True
                self.trade_state = 2
                if self.peer_confirmed:
                    self.last_cmd = LINKCMD_INIT_BLOCK
                    self.last_arg = 0
                return
            if data == 0x72:
                self.peer_confirmed = True
            return

        if self.trade_state == 2:
            self._get_accept(data)
        elif self.trade_state == 5:
            # Only our exact success byte completes the handshake.  Crystal's
            # stale confirmation 0x72 must not be counted when the success
            # value is 0 (the common case).
            if data == (0x70 | self.success_value):
                if not self.received_once:
                    self.received_once = True
                else:
                    self.success_done = True
                    self.success_hold = 20

    def success_ready(self):
        return self.success_done and self.success_hold == 0

    def success_tick(self):
        """Success hold: 20 frames, independent of stale peer bytes."""
        if self.success_hold > 0:
            self.success_hold -= 1

    def request_exit(self, value=None):
        """GbProtocol_RequestExit: present the Gen I/II room-leave byte."""
        if value is None:
            value = 0x6F if self.gen == 1 else 0x7F
        self.exiting = True
        self.exit_value = value
        self.tx = value
        self.exit_hold_started = False
        self.exit_peer_active = False
        self.exit_idle = 0
        self.exit_frames = 0
        self.finished = False

    def exit_tick(self):
        """GbProtocol_Update's GB_STATE_EXIT branch, once per frame."""
        if not self.exiting:
            return
        self.exit_frames += 1
        idle_limit = 8 if self.gen == 2 else 4
        if self.exit_frames > 180:
            self.finished = True
        elif self.exit_hold_started:
            if self.exit_peer_active:
                self.exit_peer_active = False
                self.exit_idle = 0
            elif self.exit_idle < 0xFF:
                self.exit_idle += 1
                if self.exit_idle >= idle_limit:
                    self.finished = True

    def slave_frame(self, clocked=False, trade_menu_active=False,
                    data_arrived=False):
        """C TcUpdateFrame's slave liveness bookkeeping for one frame."""
        if self.role != "slave":
            return
        if self.room_grace:
            self.room_grace -= 1
        if self.leave_candidate:
            if self.leave_frames > 0:
                self.leave_frames -= 1
            if self.leave_frames == 0:
                self.leave_candidate = False
                if (not self.peer_left and not self.finished
                        and not self.slave_error):
                    self.peer_left = True
                    self.finished = True
                return
        if (not self.established or self.peer_left or self.finished
                or self.exiting or self.slave_error):
            return
        if self.gen1_state is not None:
            room_waiting = self.gen1_state == "room_wait"
        else:
            room_waiting = self.sub == WAI
        menu_waiting = trade_menu_active and self.sub == DON
        menu_streaming = trade_menu_active and not menu_waiting
        if room_waiting or menu_waiting:
            if clocked:
                self.slave_idle = 0
            else:
                self.slave_idle += 1
                limit = (SLAVE_MENU_SILENT_FRAMES if menu_waiting
                         else SLAVE_ROOM_SILENT_FRAMES)
                if self.slave_idle > limit:
                    if menu_waiting:
                        self.slave_error = True
                    else:
                        self.peer_left = True
                        self.finished = True
                    return
        else:
            self.slave_idle = 0
        if menu_streaming:
            if data_arrived:
                self.menu_silent = 0
            else:
                self.menu_silent += 1
                if self.menu_silent > 90:
                    self.slave_error = True
                    return
        else:
            self.menu_silent = 0

    def process(self, data):
        if self.exiting:
            # GB_STATE_EXIT: the exit byte stays on the wire.  The first echo
            # (or a 0x00/0x01/0x02 probe after the grace period) starts the
            # hold; every non-0xFE byte keeps the peer-active window open.
            if not self.exit_hold_started:
                if data == self.exit_value or (
                        self.exit_frames > 10 and data in (0x00, 0x01, 0x02)):
                    self.exit_hold_started = True
                    self.exit_peer_active = True
                    self.exit_idle = 0
            elif data != SEND_NO_INFO:
                self.exit_peer_active = True
                self.exit_idle = 0
            return
        if self.role == "slave" and data == SLAVE_DETACH_BYTE:
            # Out-of-band completion from the mGBA GBA GBLink driver when the
            # GB core resets/detaches while the GBA slave transfer is armed.
            if (self.gen1_state == "room_wait"
                    or (self.gen1_state is None and self.sub == WAI)):
                self.peer_left = True
                self.finished = True
                return
            if self.gen1_state == "bulk" or (
                    self.gen1_state is None and self.sub == PAR):
                pass  # ordinary block payload byte
            elif self.gen1_state in (None, "sync"):
                self.slave_error = True
                return
        if self.role == "slave" and data != 0x00:
            self.leave_candidate = False
        if self.gen1_state is not None:
            self.process_gen1(data)
            return
        if (not self.is_master and self.sub == UNK and self.connect_state):
            self.process_slave_connect(data)
            return
        if self.sub == ENT:
            if self.is_master and self.established and data == START:
                # A late room-sync retry returned us to ENT after the GB had
                # already started CheckLinkTimeout_Gen2.
                self.idx = 0
                self.sub = STA
                self.tx = START
                return
            if self.idx == 0 and (data & 0xF0) == 0xD0:
                # Link_EnsureSync arrived before the receptionist byte.
                if data in (0xD1, 0xD2):
                    if data != self.room_byte:
                        return
                    self.established = True
                self.idx = 2
                self.tx = self.enter_send[2]
                return
            if self.idx == 0 and data in (0x61, 0x62, 0x71, 0x72):
                data = 0x61
            elif self.idx == 1 and (data & 0xF0) == 0xD0:
                if data in (0xD1, 0xD2):
                    if data != self.room_byte:
                        return
                    self.established = True
                data = self.room_byte
            elif (not self.is_master and self.idx == 2
                  and (data & 0xF0) == 0xD0):
                if data in (0xD1, 0xD2):
                    if data != self.room_byte:
                        return
                    self.established = True
                data = self.room_byte
            new_send = START if (self.is_master and self.waiting_at_seat) else SEND_NO_INFO
            self.tx = self.check_if_continue(data, self.enter_send,
                                             self.enter_recv, 4, WAI, new_send)
        elif self.sub == STA:
            if not self.is_master:
                self.tx = self.check_if_continue(data, self.start_send,
                                                 self.start_recv, 5, SYN_ST,
                                                 SEND_NO_INFO)
                return
            if self.start_guard:
                if data == 0x76:
                    self.start_guard = 0
                    self.idx = 2
                    self.tx = 0x76
                    return
                if data == START:
                    if self.start_guard < 2:
                        self.start_guard += 1
                    self.tx = START
                    return
                if data == 0x00 and self.start_guard >= 2:
                    self.start_guard = 0
                    self.idx = 1
                    # fall through and let the table consume the real ack
                else:
                    self.tx = START
                    return
            # GBA flash waits can block the pump long enough to miss Crystal's
            # ten-frame 0x75 burst.  Its 0x00 acknowledge still proves action 5
            # completed; seeing 0x76 or 0xFD means Crystal is already further
            # along.  Mirror the recovery added to TC_START_STA.
            if self.post_trade:
                if self.idx == 0 and data == 0x00:
                    self.idx = 1
                elif self.idx < 2 and data == 0x76:
                    self.idx = 2
                    self.tx = 0x76
                    return
                elif self.idx < 2 and data == SYN:
                    self.idx = 2
            self.tx = self.check_if_continue(data, self.start_send,
                                             self.start_recv, 5, SYN_ST,
                                             SEND_NO_INFO)
        elif self.sub == SYN_ST:
            if not self.is_master:
                if data == SYN or self.idx == 30:
                    self._init_transfer_data()
                else:
                    self.idx += 1
                self.tx = SEND_NO_INFO
            else:
                self.base = 0
                self.base_pos_out = 0
                self.has_syn = False
                self.syn = 0
                self.syn_required = 3
                self.bc = 0
                self.bcout = 0
                self.size_idx = 0
                self.sub = PAR
                self.tx = SEND_NO_INFO
        elif self.sub == PAR:
            self.tx = self.communicate(data)
        elif self.sub == DON:
            self.trade_menu(data)
        else:
            self.idle(data)


class Gb:
    """The parts of pokecrystal that matter for the protocol."""

    def __init__(self):
        self.sb = SEND_NO_INFO
        self.rx = 0xFF
        self.action = 0xFF
        self.mode = 0xFF
        self.pending = 0x70

    def exchange(self, gba_tx):
        rx = self.sb
        self.rx = gba_tx
        self.sb = SEND_NO_INFO
        return rx

    def link_transfer(self):
        # .Receive (hSerialReceive is the GBA byte of the previous exchange)
        self.mode = self.rx
        if (self.rx & 0xF0) == 0x70:
            self.action = self.rx & 0x0F
        # send wPlayerLinkAction | 0x70
        self.sb = 0x70 | self.pending
        # .Receive again, without a new clock in between
        self.mode = self.rx
        if (self.rx & 0xF0) == 0x70:
            self.action = self.rx & 0x0F

    def pump(self, gba, n=8):
        for _ in range(n):
            gba.process(self.exchange(gba.tx))

    def wait_link_transfer(self, gba, action, timeout_frames=20):
        self.action = 0xFF
        self.pending = action
        frames = 0
        while self.action == 0xFF and frames < timeout_frames:
            self.link_transfer()
            self.pump(gba)
            frames += 1
        # 10 receive frames
        for _ in range(10):
            self.link_transfer()
            self.pump(gba)
        # 10 acknowledge frames (LinkDataReceived writes 0)
        for _ in range(10):
            self.sb = 0x00
            self.pump(gba)
        # WaitLinkTransfer ends with
        # wOtherPlayerLinkMode = wOtherPlayerLinkAction
        self.mode = self.action
        return self.mode

    def busy_wait(self, gba, exchanges=64):
        for _ in range(exchanges):
            gba.process(self.exchange(gba.tx))


class GbTrade:
    """Crystal's LinkTrade selection and confirmation exchanges."""

    def __init__(self, slot=0):
        self.slot = slot
        self.phase = "select_wait"
        self.sb = 0x70 + slot
        self.peer_slot = 0xFF
        self.receive_left = 0
        self.ack_left = 0
        self.confirm_requested = False
        self.peer_confirm = 0xFF
        self.confirm_receive_left = 0
        self.confirm_ack_left = 0
        self.confirm_done = False
        self.accept = False

    def request_confirm(self):
        self.confirm_requested = True

    def step(self, gba_tx):
        # Read the GBA byte.  .Receive only updates the action when the high
        # nibble matches 0x70; 0xFE is ignored.
        if (gba_tx & 0xF0) == 0x70:
            if self.phase in ("select_wait", "select_receive"):
                self.peer_slot = gba_tx & 0x0F
                if self.phase == "select_wait":
                    self.phase = "select_receive"
                    self.receive_left = 10
            elif self.phase == "confirm_receive" or self.phase == "confirm_wait":
                self.peer_confirm = gba_tx & 0x0F
                if self.phase == "confirm_wait":
                    self.phase = "confirm_receive"
                    self.confirm_receive_left = 10

        # Advance the current phase's outgoing byte and frame counters.
        if self.phase == "select_wait":
            self.sb = 0x70 + self.slot
        elif self.phase == "select_receive":
            self.sb = 0x70 + self.slot
            self.receive_left -= 1
            if self.receive_left == 0:
                self.phase = "select_ack"
                self.ack_left = 10
        elif self.phase == "select_ack":
            self.sb = 0x00
            self.ack_left -= 1
            if self.ack_left == 0:
                self.phase = "menu"
        elif self.phase == "menu":
            self.sb = 0x00
            if self.confirm_requested:
                self.phase = "confirm_wait"
                self.peer_confirm = 0xFF
                self.sb = 0x72
        elif self.phase == "confirm_wait":
            self.sb = 0x72
        elif self.phase == "confirm_receive":
            self.sb = 0x72
            self.confirm_receive_left -= 1
            if self.confirm_receive_left == 0:
                self.phase = "confirm_ack"
                self.confirm_ack_left = 10
        elif self.phase == "confirm_ack":
            self.sb = 0x00
            self.confirm_ack_left -= 1
            if self.confirm_ack_left == 0:
                self.phase = "done"
                self.confirm_done = True
                self.accept = self.peer_confirm != 1


class GbMasterGen2:
    """Crystal/GS as the Gen II clock master (GB internal clock).

    EonEmerald runs the clock-slave protocol in this scenario.  The byte
    exchange is simultaneous: the master samples the slave's preloaded byte
    and the slave processes the master byte through Gba.process().
    """

    def __init__(self, room=1, base=0x70):
        self.room = room
        self.room_byte = 0xD0 | room
        self.base = base
        self.tx = SEND_NO_INFO
        self.rx = SEND_NO_INFO
        self.action = 0xFF
        self.mode = 0xFF

    def exchange(self, eon):
        sent = self.tx
        rx = eon.tx
        eon.process(sent)
        self.rx = rx
        return rx

    def connect(self, eon):
        """WaitForLinkedFriend: internal-clock 0x01 probes + two 0x00 acks."""
        established = False
        for _ in range(20):
            self.tx = 0x01
            rx = self.exchange(eon)
            if rx == 0x02:
                established = True
                break
        for _ in range(2):
            self.tx = 0x00
            self.exchange(eon)
        return established

    def receptionist(self, eon):
        """CheckLinkTimeout_Receptionist: action 1 (0x61) until our 0x6X."""
        for _ in range(20):
            self.tx = 0x61
            rx = self.exchange(eon)
            if (rx & 0xF0) == 0x60:
                return True
        return False

    def room_sync(self, eon):
        """Link_EnsureSync + CheckBothSelectedSameRoom byte sequence."""
        got_room = False
        for _ in range(2):
            self.tx = self.room_byte
            rx = self.exchange(eon)
            if (rx & 0xF0) == 0xD0:
                got_room = True
        for _ in range(2):
            self.tx = 0x00
            self.exchange(eon)
        return got_room

    def _receive_action(self):
        self.mode = self.rx
        if (self.rx & 0xF0) == 0x70:
            self.action = self.rx & 0x0F

    def wait_link_transfer(self, eon, action, timeout_frames=20):
        """pokecrystal WaitLinkTransfer as clock master.

        LinkTransfer reads hSerialReceive from the previous exchange before
        clocking the next byte, hence the one-frame action-detection lag.
        """
        self.action = 0xFF
        pending = action
        frames = 0
        while self.action == 0xFF and frames < timeout_frames:
            self._receive_action()
            self.tx = self.base | pending
            self.rx = self.exchange(eon)
            frames += 1
        for _ in range(10):  # .receive loop
            self._receive_action()
            self.tx = self.base | pending
            self.rx = self.exchange(eon)
        for _ in range(10):  # .acknowledge (LinkDataReceived sends 0x00)
            self.tx = 0x00
            self.rx = self.exchange(eon)
        self.mode = self.action
        return self.mode

    def check_link_timeout(self, eon):
        mode5 = self.wait_link_transfer(eon, 5)
        # The GB master busy-waits between action 5 and action 6 without
        # clocking the link.
        mode6 = self.wait_link_transfer(eon, 6)
        return mode5, mode6

    def serial_exchange_bytes(self, eon, source):
        """pokecrystal Serial_ExchangeBytes as master.

        While hSerialIgnoringInitialData is set the source pointer does not
        advance; the byte that finally receives 0xFD is sent once more before
        payload reception begins.
        """
        received = []
        idx = 0
        ignoring = True
        guard = 0
        limit = len(source) * 8 + 1000
        while len(received) < len(source) and guard < limit:
            guard += 1
            self.tx = source[idx] if idx < len(source) else SEND_NO_INFO
            rx = self.exchange(eon)
            if ignoring:
                if rx == SYN:
                    ignoring = False
            else:
                received.append(rx)
                idx += 1
        return received


def test_role_negotiation():
    """Clock ownership resolves master/slave and selects the right tables."""
    # Default build stays master-compatible: tx=0x01 and master tables.
    master = Gba()
    ok = (master.role == "master" and master.is_master
          and master.tx == 0x01
          and master.enter_send == [0x01, 0x61, 0xD1, 0x00]
          and master.start_send == [START, START, 0x76, SEND_NO_INFO,
                                    SEND_NO_INFO])

    # Slave starts with 0xFE preloaded (start_transfer) and answers 0x02 to
    # the master probe; 0x00 acknowledge frames are ignored.
    slave = Gba(role="slave")
    ok = ok and (not slave.is_master and slave.tx == SEND_NO_INFO
                 and slave.enter_send == [0x02, 0x61, 0xD1, 0x00]
                 and slave.enter_recv == [0x01, 0x61, 0xD1, 0x00]
                 and slave.start_send == [START, START, 0x00, 0x76, 0x76]
                 and slave.start_recv == [START, START, 0x76, 0x76, 0x76])
    slave.process(0x01)
    probe_ok = slave.sub == UNK and slave.tx == 0x02
    slave.process(0x00)
    ignore_ok = slave.sub == UNK and slave.tx == 0x02
    # First receptionist byte enters ENT with idx=1 and is not consumed.
    slave.process(0x61)
    entry_ok = (slave.sub == ENT and slave.idx == 1
                and slave.tx == 0x61)
    slave.process(0x61)
    table_ok = slave.idx == 2 and slave.tx == slave.room_byte

    # ResolveRole(): externally clocked -> slave, internally clocked -> master.
    resolved_slave = Gba()
    resolved_slave.resolve_role(False, 0x01)
    rslave_ok = (resolved_slave.role == "slave"
                 and resolved_slave.tx == 0x02)
    resolved_master = Gba(role="slave")
    resolved_master.resolve_role(True, 0x02)
    rmaster_ok = (resolved_master.role == "master"
                  and resolved_master.tx == 0x01)

    ok = (ok and probe_ok and ignore_ok and entry_ok and table_ok
          and rslave_ok and rmaster_ok)
    print("role negotiation: default=%s probe=%s ignore=%s entry=%s "
          "table=%s resolve=%s/%s %s" %
          (master.role == "master", probe_ok, ignore_ok, entry_ok,
           table_ok, rslave_ok, rmaster_ok, "OK" if ok else "FAIL"))
    return ok


def test_slave_gen2_full():
    """Eon (Slave) <-> GB (Master): probe, room, timeout and Gen II chunks."""
    eon = Gba(role="slave")
    master = GbMasterGen2(room=1)

    initial = eon.tx == SEND_NO_INFO
    established = master.connect(eon)
    probe_ok = established and eon.tx == 0x02 and eon.sub == UNK

    receptionist = master.receptionist(eon)
    room = master.room_sync(eon)
    room_ok = (receptionist and room and eon.established
               and eon.sub == WAI and eon.tx == SEND_NO_INFO)

    # The slave must not initiate 0x75; it waits for the master's timeout,
    # and does not answer it until the GBA player has taken a seat.
    waits_ok = eon.tx == SEND_NO_INFO
    master.tx = START
    master.exchange(eon)
    gated_ok = eon.sub == WAI and eon.tx == SEND_NO_INFO and not eon.peer_left
    eon.set_waiting_at_seat(True)
    mode5, mode6 = master.check_link_timeout(eon)
    timeout_ok = (mode5 == 5 and mode6 == 6
                  and eon.sub == SYN_ST and not eon.block_done)
    # Extra two 0x00 clocks after CheckLinkTimeout_Gen2 (internal clock path).
    for _ in range(2):
        master.tx = 0x00
        master.exchange(eon)

    payload = []
    for size in eon.sizes:
        chunk = []
        for i in range(size):
            value = (0x10 + i) & 0xFF
            if value in (SYN, SEND_NO_INFO):
                value = 0x55
            chunk.append(value)
        payload.append(chunk)
    preambles = [7, 6, 3]
    for idx in range(3):
        source = [SYN] * preambles[idx] + payload[idx]
        master.serial_exchange_bytes(eon, source)

    # The slave's last chunk completes one byte early (base_pos_out=1),
    # matching communicate_buffer(data, is_master=0).
    expected = payload[0] + payload[1] + payload[2][:-1]
    chunks_ok = eon.block_done and eon.in_data == expected
    ok = (initial and probe_ok and room_ok and waits_ok and gated_ok
          and timeout_ok and chunks_ok)
    print("slave gen2: init=%s probe=%s room=%s wait=%s gate=%s timeout=%s/%s "
          "chunks=%s/%d/%d %s" %
          (initial, probe_ok, room_ok, waits_ok, gated_ok, mode5, mode6,
           eon.block_done, len(eon.in_data), len(expected),
           "OK" if ok else "FAIL"))
    if not chunks_ok:
        for i, (a, b) in enumerate(zip(eon.in_data, expected)):
            if a != b:
                print("  first difference at %d: %02X != %02X" % (i, a, b))
                break
    return ok


def test_gen1_handshake(role):
    """Gen I clock probe, 0x60 sync, room byte and FD block preamble."""
    gba = Gba(role=role)
    ok = True
    if role == "slave":
        ok = ok and gba.tx == SEND_NO_INFO
        gba.process(0x01)
        ok = ok and gba.tx == 0x02 and gba.gen1_state is None
        gba.process(0x00)
        ok = ok and gba.tx == 0x02 and gba.gen1_state is None
    else:
        ok = ok and gba.tx == 0x01

    gba.process(0x60)
    sync_ok = (gba.gen == 1 and gba.tx == 0x60
               and gba.gen1_state == "sync")
    gba.process(0xD4)  # LinkMenu: Trade Center, A
    room_ok = (gba.tx == 0xD4 and gba.established
               and gba.gen1_state == "room_wait")
    gba.process(0x60)
    nybble_ok = gba.tx == 0x60
    gba.process(SYN)
    bulk_ok = gba.gen1_state == "bulk" and gba.tx == SYN
    ok = ok and sync_ok and room_ok and nybble_ok and bulk_ok
    print("gen1 %s: sync=%s room=%s nybble=%s bulk=%s %s" %
          (role, sync_ok, room_ok, nybble_ok, bulk_ok,
           "OK" if ok else "FAIL"))
    return ok


def test_slave_communicate_variants():
    """Slave base_pos_out and size-base_pos_out for Gen I and Gen II sizes."""
    ok = True
    variants = [
        ("gen1", [10, 418, 197]),
        ("gen2", [10, 444, 587]),
    ]
    for name, sizes in variants:
        gba = Gba(role="slave")
        gba.sizes = sizes
        total = sum(sizes)
        gba.out_data = [((i * 7) + 3) & 0xFF for i in range(total)]
        # Avoid preamble/no-data values in out_data (purely cosmetic for test).
        gba.out_data = [0x11 if v in (SYN, SEND_NO_INFO) else v
                        for v in gba.out_data]
        gba.sub = SYN_ST
        gba.idx = 0
        gba.tx = SEND_NO_INFO

        preambles = [7, 6, 3]
        payload = []
        for size in sizes:
            chunk = []
            for i in range(size):
                v = (0x20 + i) & 0xFF
                if v in (SYN, SEND_NO_INFO):
                    v = 0x66
                chunk.append(v)
            payload.append(chunk)

        for chunk in range(3):
            wire = [SYN] * preambles[chunk] + payload[chunk]
            send_idx = 0
            ignore = True
            done = False
            guard = 0
            while not done and guard < 100000:
                guard += 1
                if ignore:
                    gb_out = wire[0]
                elif send_idx < len(wire):
                    gb_out = wire[send_idx]
                else:
                    gb_out = SEND_NO_INFO
                gba.process(gb_out)
                if ignore:
                    if gba.tx == SYN:
                        ignore = False
                else:
                    send_idx += 1
                if (not ignore and send_idx >= len(wire)
                        and gba.size_idx > chunk) or (
                        not ignore and gba.block_done):
                    done = True

        expected = payload[0] + payload[1] + payload[2][:-1]
        variant_ok = gba.block_done and gba.in_data == expected
        ok = ok and variant_ok
        print("slave communicate %s: done=%s got=%d expected=%d %s" %
              (name, gba.block_done, len(gba.in_data), len(expected),
               "OK" if variant_ok else "FAIL"))
    return ok


def run_trade_order(gba_slot, gba_select_frame, gba_confirm_frame,
                    gb_slot, gb_confirm_frame, frames=100):
    gba = Gba()
    gba.sub = DON
    gb = GbTrade(gb_slot)
    gba_reported = False
    gba_started = False

    for f in range(frames):
        if f == gba_select_frame:
            gba.send_trade_command(LINKCMD_READY_TO_TRADE, gba_slot)
        if f == gba_confirm_frame:
            gba.send_trade_command(LINKCMD_INIT_BLOCK, 0)
        if f == gb_confirm_frame:
            gb.request_confirm()

        gba_tx = gba.tx
        gba.process(gb.sb)
        gb.step(gba_tx)

        if gba.last_cmd == LINKCMD_READY_TO_TRADE and gba.last_arg == gb_slot:
            gba_reported = True
        if gba.last_cmd == LINKCMD_INIT_BLOCK:
            gba_started = True

    ok = (gb.confirm_done and gb.accept
          and gb.peer_slot == gba_slot
          and gba_reported and gba_started)
    print("order: gba@%d/%d gb@%d slot=%d -> gb_slot=%d accept=%s "
          "reported=%s started=%s %s" %
          (gba_select_frame, gba_confirm_frame, gb_confirm_frame, gba_slot,
           gb.peer_slot, gb.accept, gba_reported, gba_started,
           "OK" if ok else "FAIL"))
    return ok


def test_trade_orderings():
    """Every ordering of who selects/confirms first must agree."""
    ok = True
    # slot 1 is the dangerous one: 0x71 is also Crystal's cancel value.
    ok = run_trade_order(1, 2, 4, 0, 50) and ok    # Emerald first
    ok = run_trade_order(1, 2, 50, 0, 4) and ok    # Crystal confirms first
    ok = run_trade_order(1, 20, 22, 0, 50) and ok  # Crystal selects first
    ok = run_trade_order(1, 20, 50, 0, 4) and ok   # Crystal selects+confirms first
    ok = run_trade_order(1, 2, 4, 1, 50) and ok    # both slot 1
    ok = run_trade_order(1, 20, 50, 1, 4) and ok   # both slot 1, Crystal first
    ok = run_trade_order(1, 2, 4, 2, 50) and ok    # Crystal slot 2
    ok = run_trade_order(1, 2, 50, 2, 4) and ok    # Crystal slot 2 confirms first
    ok = run_trade_order(2, 20, 50, 2, 4) and ok   # both slot 2, Crystal first
    return ok


def test_handshake():
    gba = Gba()
    gb = Gb()

    # Receptionist action 1 (0x61), then Link_EnsureSync (0xD1), then the two
    # LinkDataReceived acks (0x00).
    gb.pending = 0x61
    gb.link_transfer()
    gb.pump(gba)
    gb.pending = 0x61
    gb.link_transfer()
    gb.pump(gba)
    for _ in range(4):
        gb.sb = 0xD1
        gb.pump(gba)
    for _ in range(2):
        gb.sb = 0x00
        gb.pump(gba)

    ok = gba.sub == WAI and gba.tx == SEND_NO_INFO
    gba.set_waiting_at_seat(True)
    ok = ok and gba.tx == START

    mode5 = gb.wait_link_transfer(gba, 5)
    ok = ok and mode5 == 5
    gb.busy_wait(gba)
    mode6 = gb.wait_link_transfer(gba, 6)
    ok = ok and mode6 == 6
    ok = ok and gba.established
    print("handshake: check5=%02X check6=%02X tx=%02X established=%u %s" %
          (mode5, mode6, gba.tx, gba.established, "OK" if ok else "FAIL"))
    return ok


def test_room_sync_retry():
    """Link_EnsureSync may retry with 0xD0/0xD4 before selecting 0xD1."""
    gba = Gba()
    gb = Gb()

    gb.pending = 0x61
    gb.link_transfer()
    gb.pump(gba)

    # Crystal retries the sync with the generic bytes (no room selected and
    # EnterTimeCapsule) while the GBA is already waiting for the 0x00 acks.
    for value in (0xD1, 0xD4, 0xD1):
        gb.sb = value
        gb.pump(gba)

    for _ in range(2):
        gb.sb = 0x00
        gb.pump(gba)

    ok = gba.sub == WAI and gba.tx == SEND_NO_INFO and gba.established
    gba.set_waiting_at_seat(True)
    ok = ok and gba.tx == START
    print("room sync retry: sub=%u tx=%02X established=%u %s" %
          (gba.sub, gba.tx, gba.established, "OK" if ok else "FAIL"))
    return ok


def test_late_sync_retry():
    """A late 0xD1 must not leave the GBA stuck in the enter table."""
    gba = Gba()
    gb = Gb()

    gb.pending = 0x61
    gb.link_transfer()
    gb.pump(gba)
    gb.sb = 0xD1
    gb.pump(gba)
    for _ in range(2):
        gb.sb = 0x00
        gb.pump(gba)

    # EonEmerald sits down, then Crystal retries a room byte and moves on to
    # action 5.
    gba.set_waiting_at_seat(True)
    gb.sb = 0xD1
    gb.pump(gba)
    gb.pending = 5
    gb.link_transfer()
    gb.pump(gba)

    ok = gba.sub == STA and gba.tx == START
    print("late sync retry: sub=%u tx=%02X %s" %
          (gba.sub, gba.tx, "OK" if ok else "FAIL"))
    return ok


def test_trade_menu():
    """Leader offer and accept translation (the GB waits for the leader)."""
    gba = Gba()
    gba.sub = DON

    gba.send_trade_command(LINKCMD_READY_TO_TRADE, 2)
    ok = gba.tx == 0x72 and gba.trade_state == 1

    # The GB offers its Pokémon 1.  Three bytes are used by the sync delay,
    # then the two debounce sightings report the offer.
    for _ in range(8):
        gba.process(0x71)
    offer_ok = gba.last_cmd == LINKCMD_READY_TO_TRADE and gba.last_arg == 1

    gba.send_trade_command(LINKCMD_INIT_BLOCK, 0)
    pending_ok = gba.tx == SEND_NO_INFO and gba.trade_state == 3
    gba.process(0x00)  # Crystal's selection acknowledge
    ack_ok = gba.trade_state == 2
    gba.process(0x72)  # first exchange of the new phase presents 0x72
    ack_ok = ack_ok and gba.tx == 0x72

    for _ in range(8):
        gba.process(0x72)
    accept_ok = gba.last_cmd == LINKCMD_INIT_BLOCK
    ok = ok and offer_ok and pending_ok and ack_ok and accept_ok

    print("trade menu: offer=%s pending=%s ack=%s accept=%s %s" %
          (offer_ok, pending_ok, ack_ok, accept_ok, "OK" if ok else "FAIL"))
    return ok


def test_trade_cancel_handshake():
    """0xF is a synchronized cancel action, never an immediate room exit.

    - A GB cancel must not make the GBA echo 0xF/close the menu: the GB stays
      in WAITING..! (tx stays 0xFE) and the menu only reacts when its player
      selects/cancels.
    - Local cancel shows 0x7F and stays in the menu; a partner offer reports
      READY_TO_TRADE while our 0x7F stays on the wire.
    - Both cancel enters the exit exchange; mixed cancel returns to idle 0xFE
      so 0x71 can never leak as party slot 1.
    """
    # GB pressing cancel while EonEmerald is idle must not close/echo.
    gba = Gba()
    gba.sub = DON
    gba.process(0x7F)
    gba.process(0x7F)
    idle_cancel_ok = (gba.last_cmd == LINKCMD_REQUEST_CANCEL
                      and not gba.exiting and gba.tx == SEND_NO_INFO
                      and gba.trade_state == 0)

    # EonEmerald's cancel: present 0x7F, stay in the menu.
    gba = Gba()
    gba.sub = DON
    gba.send_trade_command(LINKCMD_REQUEST_CANCEL, 0)
    local_cancel_ok = (gba.trade_state == 6 and gba.tx == 0x7F
                       and not gba.exiting)
    # Partner picks a Pokemon while we are canceling: report the offer,
    # keep presenting 0x7F so the GB returns to its party menu.
    gba.process(0x71)
    gba.process(0x71)
    offer_ok = (gba.last_cmd == LINKCMD_READY_TO_TRADE
                and gba.last_arg == 1 and gba.tx == 0x7F
                and gba.trade_state == 6 and not gba.exiting)
    # Mixed cancel resolves and returns to idle 0xFE.
    gba.send_trade_command(LINKCMD_PLAYER_CANCEL_TRADE, 0)
    mixed_ok = (gba.trade_state == 0 and gba.tx == SEND_NO_INFO
                and not gba.exiting)

    # Both cancel: hold 0x7F until Crystal's 0x00 acknowledge, then reset for
    # a new console exchange instead of exiting the room.
    gba = Gba()
    gba.sub = DON
    gba.send_trade_command(LINKCMD_REQUEST_CANCEL, 0)
    gba.process(0x7F)
    gba.process(0x7F)
    peer_cancel_ok = (gba.last_cmd == LINKCMD_REQUEST_CANCEL
                      and not gba.exiting and gba.trade_state == 6)
    gba.send_trade_command(LINKCMD_BOTH_CANCEL_TRADE, 0)
    hold_ok = (gba.trade_state == 7 and gba.tx == 0x7F
               and not gba.exiting and not gba.finished)
    gba.process(0x7F)  # still in Crystal's receive frames: keep holding
    gba.process(0x7F)
    still_holding = gba.trade_state == 7 and gba.tx == 0x7F
    gba.process(0x00)  # acknowledge: safe to reset
    reset_ok = (gba.trade_state == 0 and gba.sub == WAI
                and gba.tx == SEND_NO_INFO and not gba.exiting
                and not gba.finished)
    # Until the GBA player sits down, Crystal's 0x75 must not start a trade.
    gba.process(START)
    gated_ok = gba.sub == WAI and gba.tx == SEND_NO_INFO
    # Sitting down and a new console use starts a fresh CheckLinkTimeout.
    gba.set_waiting_at_seat(True)
    gba.process(START)
    reenter_ok = gba.sub == STA and gba.tx == START
    both_ok = hold_ok and still_holding and reset_ok and gated_ok and reenter_ok

    # EonEmerald offered a Pokemon and the GB cancels: report cancel, keep
    # presenting our selection byte, then return to idle after resolution.
    gba = Gba()
    gba.sub = DON
    gba.send_trade_command(LINKCMD_READY_TO_TRADE, 2)
    for _ in range(3):
        gba.process(0x7F)
    gba.process(0x7F)
    gba.process(0x7F)
    cancel_offer_ok = (gba.last_cmd == LINKCMD_REQUEST_CANCEL
                       and not gba.exiting and gba.trade_state == 1
                       and gba.tx == 0x72)
    gba.send_trade_command(LINKCMD_PARTNER_CANCEL_TRADE, 0)
    cancel_mixed_ok = (gba.trade_state == 0 and gba.tx == SEND_NO_INFO
                       and not gba.peer_cancel_pending)

    # After an idle GB cancel was reported, offering a Pokemon resets the
    # offer debounce, but the GB is still repeating the same cancel action:
    # it must not be reported again as a fresh cancel status.
    gba = Gba()
    gba.sub = DON
    gba.process(0x7F)
    gba.process(0x7F)
    idle_reported = gba.last_cmd == LINKCMD_REQUEST_CANCEL
    gba.send_trade_command(LINKCMD_READY_TO_TRADE, 1)
    gba.last_cmd = None
    for _ in range(5):
        gba.process(0x7F)
    no_rereport = (gba.last_cmd is None and gba.trade_state == 1
                   and gba.tx == 0x71)
    gba.send_trade_command(LINKCMD_PARTNER_CANCEL_TRADE, 0)
    gba.process(0x7F)
    gba.process(0x7F)
    leftover_ignored = gba.last_cmd is None
    gba.process(0x00)  # old cancel exchange finished
    gba.process(0x7F)
    gba.process(0x7F)
    fresh_reported = gba.last_cmd == LINKCMD_REQUEST_CANCEL
    dedupe_ok = (idle_reported and no_rereport and leftover_ignored
                 and fresh_reported)

    ok = (idle_cancel_ok and local_cancel_ok and offer_ok and mixed_ok
          and peer_cancel_ok and both_ok and cancel_offer_ok
          and cancel_mixed_ok and dedupe_ok)
    print("trade cancel: idle=%s local=%s offer=%s mixed=%s peer=%s both=%s "
          "offer_cancel=%s mixed2=%s dedupe=%s %s" %
          (idle_cancel_ok, local_cancel_ok, offer_ok, mixed_ok,
           peer_cancel_ok, both_ok, cancel_offer_ok, cancel_mixed_ok,
           dedupe_ok, "OK" if ok else "FAIL"))
    return ok


def test_confirm_first():
    """Crystal confirms first; the GBA must remember it and start."""
    gba = Gba()
    gba.sub = DON

    # Emerald selects party slot 1: our offer is 0x71, the same value
    # Crystal uses for "cancel" on its confirmation screen.
    gba.send_trade_command(LINKCMD_READY_TO_TRADE, 1)
    for _ in range(8):
        gba.process(0x70)
        if gba.last_cmd == LINKCMD_READY_TO_TRADE:
            break
    offer_ok = gba.last_cmd == LINKCMD_READY_TO_TRADE and gba.trade_state == 3

    # Crystal first acknowledges the selection, then confirms before Emerald.
    # The 0x72 is only meaningful in WAIT_CONFIRM; in WAIT_ACK it is still
    # Crystal's repeated selection byte (slot 2).
    gba.process(0x00)
    gba.process(0x72)
    safe = (gba.peer_confirmed and gba.trade_state == 4
            and gba.tx == SEND_NO_INFO)

    # When Emerald confirms, the menu must be told immediately even if
    # Crystal has stopped repeating 0x72.  WAIT_CONFIRM presents the accept on
    # the next received byte.
    gba.send_trade_command(LINKCMD_INIT_BLOCK, 0)
    gba.process(0x72)
    started = (gba.last_cmd == LINKCMD_INIT_BLOCK
               and gba.trade_state == 2 and gba._phase_tx() == 0x72)

    ok = offer_ok and safe and started
    print("confirm first: offer=%s safe=%s started=%s %s" %
          (offer_ok, safe, started, "OK" if ok else "FAIL"))
    return ok


def test_success_handshake():
    """The repeated success byte completes the handshake (not 0x75)."""
    gba = Gba()
    gba.sub = DON
    gba.send_trade_command(LINKCMD_START_TRADE, 0)

    # StartSuccess resets the menu sync counter: the first three bytes are
    # consumed by the sync delay, then two 0x70 sightings complete.
    for _ in range(3):
        gba.process(0x00)
    gba.process(0x70)
    first_ok = not gba.success_done
    gba.process(0x70)
    ok = first_ok and gba.success_done and gba.tx == 0x70
    print("success: first=%s done=%s %s" %
          (first_ok, gba.success_done, "OK" if ok else "FAIL"))
    return ok


def test_post_trade_reexchange():
    """Stale accept/ack bytes must not skip Crystal's action 5 handshake."""
    gba = Gba()
    gba.sub = DON
    gba.send_trade_command(LINKCMD_START_TRADE, 0)

    # The success phase starts at LINKCMD_START_TRADE, while Crystal may still
    # be finishing its confirmation exchange.  0x72 is the accept byte, not
    # the anti-cloning value (0 here), so it must not complete the handshake.
    gba.process(0x72)
    gba.process(0x72)
    stale_ok = not gba.success_done

    # The real success exchange (0x70) is still accepted after the sync delay.
    for _ in range(3):
        gba.process(0x00)
    gba.process(0x70)
    gba.process(0x70)
    success_ok = gba.success_done

    # Fallback path: Crystal starts CheckLinkTimeout while we were still in
    # the success phase.  A stale 0x00 from its acknowledge phase must not
    # advance the start table to 0x76; two action-5 bytes are required.
    gba = Gba()
    gba.sub = DON
    gba.trade_state = 5
    gba.process(START)
    entered = (gba.sub == STA and gba.start_guard == 1
               and gba.idx == 0 and gba.tx == START)
    gba.process(0x00)
    stale_ack_ok = (gba.start_guard == 1 and gba.idx == 0 and gba.tx == START)
    gba.process(START)
    second_75 = (gba.start_guard == 2 and gba.tx == START)
    gba.process(0x00)
    ack_ok = (gba.start_guard == 0 and gba.idx == 2 and gba.tx == 0x76)
    # Crystal action 6 sends 0x76; the table already presents 0x76 while it
    # waits for the block preamble.  The first 0xFD moves it to the stream.
    gba.process(0x76)
    action6_ok = (gba.idx == 2 and gba.tx == 0x76)
    gba.process(SYN)
    stream_ok = (gba.sub == SYN_ST and gba.tx == SEND_NO_INFO)

    # Normal post-trade re-exchange after GbProtocol_StartReexchange():
    # the GBA is already at index 0 sending 0x75.  If a flash write makes it
    # miss Crystal's 0x75 burst, Crystal's action-5 0x00 acknowledge must
    # still advance the table to 0x76 (instead of replying with a stale
    # 0x75 that Crystal's action 6 would misread as action 5).
    gba = Gba()
    gba.sub = STA
    gba.idx = 0
    gba.tx = START
    gba.post_trade = True
    gba.process(0x00)
    missed_75_ack_ok = (gba.idx == 2 and gba.tx == 0x76)
    gba.process(0x76)
    missed_75_action6_ok = (gba.idx == 2 and gba.tx == 0x76)
    gba.process(SYN)
    missed_75_stream_ok = (gba.sub == SYN_ST and gba.tx == SEND_NO_INFO)

    # Missing both the 0x75 burst and the 0x00 acknowledge: seeing action 6's
    # 0x76 directly must also recover and present 0x76.
    gba = Gba()
    gba.sub = STA
    gba.idx = 0
    gba.tx = START
    gba.post_trade = True
    gba.process(0x76)
    missed_both_ok = (gba.idx == 2 and gba.tx == 0x76)
    gba.process(SYN)
    missed_both_stream_ok = (gba.sub == SYN_ST and gba.tx == SEND_NO_INFO)

    ok = (stale_ok and success_ok and entered and stale_ack_ok and second_75
          and ack_ok and action6_ok and stream_ok
          and missed_75_ack_ok and missed_75_action6_ok
          and missed_75_stream_ok and missed_both_ok
          and missed_both_stream_ok)
    print("post-trade: stale=%s success=%s entry=%s stale_ack=%s 75=%s ack=%s action6=%s stream=%s missed75=%s/%s/%s missedboth=%s/%s %s" %
          (stale_ok, success_ok, entered, stale_ack_ok, second_75, ack_ok,
           action6_ok, stream_ok, missed_75_ack_ok, missed_75_action6_ok,
           missed_75_stream_ok, missed_both_ok, missed_both_stream_ok,
           "OK" if ok else "FAIL"))
    return ok


def test_chunks():
    gba = Gba()
    gba.sub = PAR
    gba.in_data = []
    gba.block_done = False

    preambles = [7, 6, 3]
    sizes = gba.sizes
    payload = []
    for size in sizes:
        chunk = []
        for i in range(size):
            v = (0x10 + i) & 0xFF
            if v in (0xFD, 0xFE):
                v = 0x55
            chunk.append(v)
        payload.append(chunk)

    total = 0
    for chunk in range(3):
        wire = [SYN] * preambles[chunk] + payload[chunk]
        send_idx = 0
        ignore = True
        done = False
        while not done and total < 100000:
            if ignore:
                gb_out = wire[0]
            elif send_idx < len(wire):
                gb_out = wire[send_idx]
            else:
                gb_out = SEND_NO_INFO

            gba.process(gb_out)
            total += 1

            if ignore:
                if gba.tx == SYN:
                    ignore = False
            else:
                send_idx += 1

            if not ignore and send_idx >= len(wire) and gba.size_idx > chunk:
                done = True

    expected = payload[0] + payload[1] + payload[2]
    ok = gba.block_done and gba.in_data == expected
    print("chunks: done=%s got=%d expected=%d %s" %
          (gba.block_done, len(gba.in_data), len(expected),
           "OK" if ok else "FAIL"))
    if not ok:
        for i, (a, b) in enumerate(zip(gba.in_data, expected)):
            if a != b:
                print("  first difference at %d: %02X != %02X" % (i, a, b))
                break
    return ok


def test_no_early_accept():
    """The wire must be 0xFE while the GBA waits for its player.

    This is the regression from the real log: Crystal reached its
    confirmation screen while the GBA was still in WAIT_ACK.  Any 0x7X on
    the wire there (including the selection offer) makes Crystal accept on
    its own.
    """
    gba = Gba()
    gba.sub = DON

    # Emerald offers slot 0; Crystal offers slot 2 (0x72).
    gba.send_trade_command(LINKCMD_READY_TO_TRADE, 0)
    for _ in range(8):
        gba.process(0x72)
        if gba.last_cmd == LINKCMD_READY_TO_TRADE:
            break
    offer_ok = (gba.last_cmd == LINKCMD_READY_TO_TRADE
                and gba.last_arg == 2 and gba.trade_state == 3)

    # The phase changed on the detection exchange.  The offer is held for one
    # more full frame so Crystal can sample it; after that the wire must be
    # 0xFE even if Crystal goes silent.
    hold_ok = gba.wire() == 0x70
    gba.process(0x72)
    wire_ok = (gba.wire() == SEND_NO_INFO and gba.tx == SEND_NO_INFO)

    # The trade menu sends SET_MONS_TO_TRADE once both selections are shown.
    # It is a menu-only command and must not reset the Gen I/II phase.
    gba.send_trade_command(LINKCMD_SET_MONS_TO_TRADE, 0)
    menu_ok = gba.trade_state == 3 and gba.tx == SEND_NO_INFO

    # Crystal's confirmation exchange starts while the GBA is still waiting
    # for the selection acknowledge.  0xFE must not make it accept.
    gb = GbTrade(2)
    for _ in range(25):
        gb.step(0x70)  # finish Crystal's selection exchange first
    gb.request_confirm()
    for _ in range(10):
        gb.step(gba.tx)
    no_early_accept = gb.phase == "confirm_wait" and not gb.confirm_done

    # Selection acknowledge, then Emerald confirms.
    gba.process(0x00)
    gba.send_trade_command(LINKCMD_INIT_BLOCK, 0)
    for _ in range(4):
        gba.process(0x72)
    accept_ok = (gba.last_cmd == LINKCMD_INIT_BLOCK
                 and gba.confirm_valid and gba.confirm_out == 2)

    # The 0x72 now releases Crystal's confirmation exchange.
    for _ in range(40):
        gb.step(0x72)
    crystal_ok = gb.confirm_done and gb.accept

    ok = (offer_ok and hold_ok and wire_ok and menu_ok and no_early_accept
          and accept_ok and crystal_ok)
    print("no early accept: offer=%s hold=%s wire=%s menu=%s safe=%s accept=%s crystal=%s %s" %
          (offer_ok, hold_ok, wire_ok, menu_ok, no_early_accept, accept_ok,
           crystal_ok, "OK" if ok else "FAIL"))
    return ok


def test_cancel_wins():
    """A Crystal cancel must not be overridden by a simultaneous GBA yes."""
    gba = Gba()
    gba.sub = DON
    gba.send_trade_command(LINKCMD_READY_TO_TRADE, 0)
    for _ in range(8):
        gba.process(0x72)
        if gba.last_cmd == LINKCMD_READY_TO_TRADE:
            break
    gba.process(0x00)  # selection acknowledge -> WAIT_CONFIRM
    gba.send_trade_command(LINKCMD_INIT_BLOCK, 0)  # local player pressed YES
    gba.process(0x71)  # Crystal pressed NO in the same window
    ok = (gba.last_cmd == LINKCMD_READY_CANCEL_TRADE
          and gba.trade_state == 2
          and gba.confirm_valid and gba.confirm_out == 1
          and gba._phase_tx() == 0x71)
    print("cancel wins: %s %s" % ("OK" if ok else "FAIL",
                                 "" if ok else "state=%u tx=%02X" %
                                 (gba.trade_state, gba._phase_tx())))
    return ok


def test_slave_cancel_and_liveness():
    """Slave both-cancel must ignore stale acks; GB leave/disconnect is detected."""
    # Slave both-cancel with a stale 0x00 acknowledge from the previous
    # exchange arriving while our local cancel is pending.  It must not reset
    # the exchange early and turn Crystal's 0x7F receive frames into a peer exit.
    eon = Gba(role="slave")
    eon.sub = DON
    eon.send_trade_command(LINKCMD_REQUEST_CANCEL, 0)
    local_ok = eon.trade_state == 6 and eon.tx == 0x7F
    eon.process(0x00)
    stale_ok = not eon.cancel_ack_seen and eon.trade_state == 6
    eon.process(0x7F)
    eon.process(0x7F)
    peer_ok = (eon.last_cmd == LINKCMD_REQUEST_CANCEL
               and eon.peer_cancel_pending and eon.local_cancel_peer_seen)
    eon.send_trade_command(LINKCMD_BOTH_CANCEL_TRADE, 0)
    hold_ok = (eon.trade_state == 7 and eon.tx == 0x7F
               and not eon.exiting and not eon.peer_left)
    eon.process(0x7F)  # Crystal's receive frames: keep holding
    still_holding = (eon.trade_state == 7 and eon.tx == 0x7F
                     and not eon.exiting and not eon.peer_left)
    eon.process(0x00)  # cancel acknowledge: reset for the next console use
    reset_ok = (eon.trade_state == 0 and eon.sub == WAI
                and eon.tx == SEND_NO_INFO and not eon.exiting
                and eon.room_grace == SLAVE_ROOM_GRACE_FRAMES)
    # Trailing cancel acknowledges inside the grace window are ignored.
    grace_ok = True
    for i in range(10):
        eon.process(0x00)
        eon.slave_frame(clocked=(i == 0))
        grace_ok = (grace_ok and not eon.peer_left and not eon.exiting
                    and not eon.finished)
    # A new console exchange starts with a stale 0x00 followed by 0x75; that
    # is not WaitForOtherPlayerToExit and must start the start-trade table
    # once the GBA player sits down again.
    eon.room_grace = 0
    eon.process(0x00)
    eon.slave_frame(clocked=True)
    eon.process(START)
    gated_ok = eon.sub == WAI and eon.tx == SEND_NO_INFO and not eon.peer_left
    eon.set_waiting_at_seat(True)
    eon.process(START)
    new_trade_ok = (gated_ok and eon.sub == STA and eon.tx == START
                    and not eon.peer_left and not eon.exiting)

    # Peer cancel already reported while idle, then local cancel, then a
    # stale 0x00 before our 0x7F is clocked by Crystal.
    eon = Gba(role="slave")
    eon.sub = DON
    eon.process(0x7F)
    eon.process(0x7F)
    idle_peer_ok = (eon.last_cmd == LINKCMD_REQUEST_CANCEL
                    and eon.peer_cancel_pending)
    eon.send_trade_command(LINKCMD_REQUEST_CANCEL, 0)
    eon.process(0x00)
    stale_pending_ok = not eon.cancel_ack_seen
    eon.process(0x7F)
    eon.process(0x7F)
    pending_peer_ok = (eon.local_cancel_peer_seen and eon.tx == 0x7F
                       and eon.trade_state == 6)

    # WaitForOtherPlayerToExit: one externally clocked 0x00, then silence.
    eon = Gba(role="slave")
    eon.sub = WAI
    eon.established = True
    eon.tx = SEND_NO_INFO
    eon.process(0x00)
    before_left = True
    for i in range(SLAVE_LEAVE_CONFIRM_FRAMES - 1):
        eon.slave_frame(clocked=(i == 0))
        before_left = before_left and not eon.peer_left
    eon.slave_frame(clocked=False)
    leave_ok = before_left and eon.peer_left and eon.finished

    # Silent GB master in the room: fallback timeout, reset by any clock.
    eon = Gba(role="slave")
    eon.sub = WAI
    eon.established = True
    eon.tx = SEND_NO_INFO
    for _ in range(300):
        eon.slave_frame(clocked=False)
    eon.slave_frame(clocked=True)
    for _ in range(SLAVE_ROOM_SILENT_FRAMES):  # one full window after the clock
        eon.slave_frame(clocked=False)
        assert not eon.peer_left
    eon.slave_frame(clocked=False)
    room_timeout_ok = eon.peer_left and eon.finished

    # Silent GB master in the idle trade menu -> Communication error after
    # the menu idle timeout; streaming phase uses the short 90-frame guard.
    eon = Gba(role="slave")
    eon.sub = DON
    eon.established = True
    for _ in range(SLAVE_MENU_SILENT_FRAMES):
        eon.slave_frame(clocked=False, trade_menu_active=True)
        assert not eon.slave_error
    eon.slave_frame(clocked=False, trade_menu_active=True)
    menu_timeout_ok = eon.slave_error and not eon.peer_left
    eon = Gba(role="slave")
    eon.sub = PAR
    eon.established = True
    for _ in range(90):
        eon.slave_frame(clocked=False, trade_menu_active=True,
                        data_arrived=False)
        assert not eon.slave_error
    eon.slave_frame(clocked=False, trade_menu_active=True, data_arrived=False)
    stream_timeout_ok = eon.slave_error

    ok = (local_ok and stale_ok and peer_ok and hold_ok and still_holding
          and reset_ok and grace_ok and new_trade_ok and idle_peer_ok
          and stale_pending_ok and pending_peer_ok and leave_ok
          and room_timeout_ok and menu_timeout_ok and stream_timeout_ok)
    print("slave cancel/liveness: local=%s stale=%s peer=%s hold=%s still=%s "
          "reset=%s grace=%s new=%s idlepeer=%s stale2=%s peer2=%s leave=%s "
          "room=%s menu=%s stream=%s %s" %
          (local_ok, stale_ok, peer_ok, hold_ok, still_holding, reset_ok,
           grace_ok, new_trade_ok, idle_peer_ok, stale_pending_ok,
           pending_peer_ok, leave_ok, room_timeout_ok, menu_timeout_ok,
           stream_timeout_ok, "OK" if ok else "FAIL"))
    return ok


def test_seat_gate_and_detach():
    """The GB cannot start the trade before EonEmerald sits; detach is 0xFF."""
    # Slave: repeated 0x75 while not seated keeps the protocol waiting.
    eon = Gba(role="slave")
    eon.sub = WAI
    eon.established = True
    eon.tx = SEND_NO_INFO
    for _ in range(4):
        eon.process(START)
        eon.slave_frame(clocked=True)
    slave_gate_ok = (eon.sub == WAI and eon.tx == SEND_NO_INFO
                     and not eon.peer_left)
    eon.set_waiting_at_seat(True)
    eon.process(START)
    slave_start_ok = eon.sub == STA and eon.tx == START

    # Master: before sitting it must present 0xFE and ignore Crystal's start.
    master = Gba()
    master.sub = WAI
    master.established = True
    master.set_waiting_at_seat(False)
    master.process(START)
    master_gate_ok = (master.sub == WAI and master.tx == SEND_NO_INFO)
    master.set_waiting_at_seat(True)
    master_ready_ok = master.tx == START
    master.process(START)
    master_start_ok = master.sub == STA and master.tx == START

    # Bridge detach marker: room wait -> peer left.
    eon = Gba(role="slave")
    eon.sub = WAI
    eon.established = True
    eon.process(SLAVE_DETACH_BYTE)
    detach_room_ok = (eon.peer_left and eon.finished and not eon.slave_error)
    # Trade menu -> Communication error.
    eon = Gba(role="slave")
    eon.sub = DON
    eon.process(SLAVE_DETACH_BYTE)
    detach_menu_ok = eon.slave_error and not eon.peer_left
    # Block payload 0xFF is still ordinary data (not a detach marker).
    eon = Gba(role="slave")
    eon.sub = PAR
    eon.process(SLAVE_DETACH_BYTE)
    detach_payload_ok = not eon.slave_error and not eon.peer_left

    ok = (slave_gate_ok and slave_start_ok and master_gate_ok
          and master_ready_ok and master_start_ok and detach_room_ok
          and detach_menu_ok and detach_payload_ok)
    print("seat gate/detach: slave=%s/%s master=%s/%s/%s detach=%s/%s/%s %s" %
          (slave_gate_ok, slave_start_ok, master_gate_ok, master_ready_ok,
           master_start_ok, detach_room_ok, detach_menu_ok, detach_payload_ok,
           "OK" if ok else "FAIL"))
    return ok


def test_exit_handshake():
    """Exit byte, idle hold, grace period, timeout cap and Gen I."""
    # Gen II: Crystal sends its own 0x7F and then waits through ten receive
    # and ten acknowledge frames.  The GBA must keep clocking 0x7F for all of
    # them instead of shutting the link down on the first echo.
    gba = Gba()
    gba.sub = DON
    gba.request_exit()
    gb = Gb()
    gb.action = 0xFF
    gb.pending = 0x0F

    frames = 0
    while gb.action == 0xFF and frames < 5:
        gb.link_transfer()
        for _ in range(8):
            gba.process(gb.exchange(gba.tx))
        gba.exit_tick()
        frames += 1
    detected = gb.action == 0x0F
    hold_started = gba.exit_hold_started and not gba.finished

    for _ in range(10):  # .receive
        gb.link_transfer()
        for _ in range(8):
            gba.process(gb.exchange(gba.tx))
        gba.exit_tick()
    for _ in range(10):  # .acknowledge (LinkDataReceived sends 0x00)
        gb.sb = 0x00
        for _ in range(8):
            gba.process(gb.exchange(gba.tx))
        gba.exit_tick()
    gb.mode = gb.action

    waited_ok = (gb.mode == 0x0F and not gba.finished
                 and gba.tx == 0x7F and gba.exit_hold_started)

    # Crystal is done: after a short idle window the GBA tears the link down.
    # 0xFE is SERIAL_NO_DATA_BYTE, ignored by ProcessByte before EXIT.
    idle_before = True
    for _ in range(7):
        gba.process(SEND_NO_INFO)
        gba.exit_tick()
        idle_before = idle_before and not gba.finished
    gba.process(SEND_NO_INFO)
    gba.exit_tick()
    finished_ok = idle_before and gba.finished and gba.tx == 0x7F

    # A slower peer that keeps exchanging bytes (for example a delayed
    # receive/acknowledge loop) extends the hold past the old fixed 24 frames.
    slow = Gba()
    slow.sub = DON
    slow.request_exit()
    slow.process(0x7F)
    slow.exit_tick()
    for _ in range(29):
        slow.process(0x00)
        slow.exit_tick()
    slow_alive = not slow.finished and slow.tx == 0x7F
    for _ in range(7):
        slow.process(SEND_NO_INFO)
        slow.exit_tick()
    slow_not_yet = not slow.finished
    slow.process(SEND_NO_INFO)
    slow.exit_tick()
    slow_ok = slow_alive and slow_not_yet and slow.finished

    # Even an endlessly active peer cannot hold the link past the hard cap.
    chatty = Gba()
    chatty.sub = DON
    chatty.request_exit()
    for frame in range(181):
        chatty.process(0x00 if frame % 2 else 0x7F)
        chatty.exit_tick()
        if frame < 180:
            assert not chatty.finished
    cap_ok = chatty.finished and chatty.tx == 0x7F

    # A silent peer (console off / cable pulled) must still finish after the
    # 180-frame exit timeout without ever starting the hold.
    silent = Gba()
    silent.sub = DON
    silent.request_exit()
    for _ in range(180):
        silent.process(SEND_NO_INFO)
        silent.exit_tick()
    timeout_before = (not silent.finished and not silent.exit_hold_started
                      and silent.tx == 0x7F)
    silent.process(SEND_NO_INFO)
    silent.exit_tick()
    timeout_ok = silent.finished and silent.tx == 0x7F

    # A 0x00 during the grace period is part of the previous handshake and
    # must not start the hold; 0x01/0x02 (room probe) after it must.
    grace = Gba()
    grace.sub = DON
    grace.request_exit()
    grace.process(0x00)
    grace_ignored = not grace.exit_hold_started
    for _ in range(11):
        grace.process(SEND_NO_INFO)
        grace.exit_tick()
    grace.process(0x01)
    probe_ok = grace.exit_hold_started and not grace.finished

    # Gen I uses 0x6F and a shorter four-frame idle window.
    gen1 = Gba()
    gen1.gen = 1
    gen1.sub = DON
    gen1.request_exit()
    gen1_byte_ok = gen1.tx == 0x6F
    gen1.process(0x6F)
    gen1.exit_tick()
    gen1_hold_ok = gen1.exit_hold_started and not gen1.finished
    for _ in range(3):
        gen1.process(SEND_NO_INFO)
        gen1.exit_tick()
    gen1_not_yet = not gen1.finished and gen1.tx == 0x6F
    gen1.process(SEND_NO_INFO)
    gen1.exit_tick()
    gen1_ok = gen1.finished and gen1.tx == 0x6F

    ok = (detected and hold_started and waited_ok and finished_ok
          and slow_ok and cap_ok and timeout_before and timeout_ok
          and grace_ignored and probe_ok and gen1_byte_ok and gen1_hold_ok
          and gen1_not_yet and gen1_ok)
    print("exit: detect=%s hold=%s crystal=%s finished=%s slow=%s cap=%s "
          "timeout=%s grace=%s probe=%s gen1=%s %s" %
          (detected, hold_started, waited_ok, finished_ok, slow_ok, cap_ok,
           timeout_ok, grace_ignored, probe_ok,
           gen1_byte_ok and gen1_hold_ok and gen1_not_yet and gen1_ok,
           "OK" if ok else "FAIL"))
    return ok


def test_success_hold():
    """Stale peer bytes must not block the fixed 20-frame success hold."""
    gba = Gba()
    gba.sub = DON
    gba.send_trade_command(LINKCMD_START_TRADE, 0)
    for _ in range(3):
        gba.process(0x00)
    gba.process(0x70)
    gba.process(0x70)
    detected = gba.success_done and not gba.success_ready()

    # Crystal's 10 receive/acknowledge frames plus its save leave stale 0x00/
    # 0x70 bytes on the wire.  The fixed hold must expire after 20 frames even
    # while those bytes keep arriving; otherwise the GBA stays in the success
    # phase and Crystal's post-save CheckLinkTimeout reads 0x70 instead of 0x75.
    for _ in range(19):
        gba.process(0x00)
        gba.success_tick()
        assert not gba.success_ready()
    gba.process(0x00)
    gba.success_tick()
    released = gba.success_ready() and gba.tx == 0x70

    # Even continuous stale traffic after release does not reset readiness.
    for _ in range(5):
        gba.process(0x00)
        gba.success_tick()
    stays_released = gba.success_ready()

    # A 0x75 from Crystal's next CheckLinkTimeout releases immediately.
    early = Gba()
    early.sub = DON
    early.send_trade_command(LINKCMD_START_TRADE, 0)
    for _ in range(3):
        early.process(0x00)
    early.process(0x70)
    early.process(0x70)
    early.process(START)
    fallback = (early.success_ready() and early.sub == STA
                and early.tx == START)

    ok = detected and released and stays_released and fallback
    print("success hold: detect=%s release=%s stays=%s fallback=%s %s" %
          (detected, released, stays_released, fallback,
           "OK" if ok else "FAIL"))
    return ok


def main():
    ok = test_role_negotiation()
    ok = test_slave_gen2_full() and ok
    ok = test_gen1_handshake("master") and ok
    ok = test_gen1_handshake("slave") and ok
    ok = test_slave_communicate_variants() and ok
    ok = test_handshake()
    ok = test_room_sync_retry() and ok
    ok = test_late_sync_retry() and ok
    ok = test_trade_menu() and ok
    ok = test_trade_cancel_handshake() and ok
    ok = test_confirm_first() and ok
    ok = test_no_early_accept() and ok
    ok = test_cancel_wins() and ok
    ok = test_trade_orderings() and ok
    ok = test_success_handshake() and ok
    ok = test_success_hold() and ok
    ok = test_post_trade_reexchange() and ok
    ok = test_exit_handshake() and ok
    ok = test_slave_cancel_and_liveness() and ok
    ok = test_seat_gate_and_detach() and ok
    ok = test_chunks() and ok
    if not ok:
        print("PROTOCOL SIMULATION FAILED")
        return 1
    print("PROTOCOL SIMULATION PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
