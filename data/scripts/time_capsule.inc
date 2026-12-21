Common_EventScript_TimeCapsuleAttendant::
	lock
	faceplayer
	goto_if_unset FLAG_SYS_POKEDEX_GET, TimeCapsule_EventScript_Closed
	message TimeCapsule_Text_Intro
	waitmessage
	message CableClub_Text_WhichService
	waitmessage
	delay 28
	multichoice 0, 0, MULTI_CABLE_CLUB_NO_RECORD_MIX, FALSE
	switch VAR_RESULT
	case 0, TimeCapsule_EventScript_Trade
	case 1, TimeCapsule_EventScript_Battle
	case 2, TimeCapsule_EventScript_Exit
	case MULTI_B_PRESSED, TimeCapsule_EventScript_Exit
	end

TimeCapsule_EventScript_Closed::
	msgbox TimeCapsule_Text_Closed, MSGBOX_DEFAULT
	release
	end

TimeCapsule_EventScript_Exit::
	msgbox CableClub_Text_PleaseVisitAgain, MSGBOX_DEFAULT
	release
	end

TimeCapsule_EventScript_Battle::
	special TimeCapsule_StartBattle
	msgbox gText_UndergoingAdjustments, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_Abort

TimeCapsule_EventScript_Trade::
	setvar VAR_0x8005, TIME_CAPSULE_ROOM_TRADE
	goto TimeCapsule_EventScript_Connect

TimeCapsule_EventScript_Connect::
	specialvar VAR_RESULT, CalculatePlayerPartyCount
	goto_if_lt VAR_RESULT, 2, TimeCapsule_EventScript_NeedTwoMons
	@ Check the party before even attempting the link: an incompatible
	@ Pok�mon must never be serialized into the initial Gen I/II party block.
	special TimeCapsule_CheckPartyPreflight
	switch VAR_RESULT
	case TIME_CAPSULE_OK, TimeCapsule_EventScript_SaveAndConnect
	case TIME_CAPSULE_ERR_MOVE, TimeCapsule_EventScript_PreflightBadMove
	case TIME_CAPSULE_ERR_ITEM, TimeCapsule_EventScript_PreflightBadItem
	case TIME_CAPSULE_ERR_MAIL, TimeCapsule_EventScript_PreflightBadMail
	case TIME_CAPSULE_ERR_EGG, TimeCapsule_EventScript_PreflightBadEgg
	case TIME_CAPSULE_ERR_BAD_EGG, TimeCapsule_EventScript_PreflightBadEgg
	case TIME_CAPSULE_ERR_SHINY, TimeCapsule_EventScript_PreflightBadShiny
	goto TimeCapsule_EventScript_PreflightBadSpecies
	end

TimeCapsule_EventScript_SaveAndConnect::
	call Common_EventScript_SaveGame
	goto_if_eq VAR_RESULT, 0, TimeCapsule_EventScript_Abort
	message gText_PleaseWaitForLink
	waitmessage
	special TimeCapsule_TryConnect
	closemessage
	switch VAR_RESULT
	case TIME_CAPSULE_LINK_ESTABLISHED, TimeCapsule_EventScript_EnterRoom
	case TIME_CAPSULE_ERR_CANCELLED, TimeCapsule_EventScript_Abort
	case TIME_CAPSULE_ERR_NO_LINK, TimeCapsule_EventScript_NoLink
	case TIME_CAPSULE_ERR_TIMEOUT, TimeCapsule_EventScript_Timeout
	case TIME_CAPSULE_ERR_WRONG_ROOM, TimeCapsule_EventScript_WrongRoom
	case TIME_CAPSULE_ERR_SPECIES, TimeCapsule_EventScript_PreflightBadSpecies
	case TIME_CAPSULE_ERR_MOVE, TimeCapsule_EventScript_PreflightBadMove
	case TIME_CAPSULE_ERR_ITEM, TimeCapsule_EventScript_PreflightBadItem
	case TIME_CAPSULE_ERR_MAIL, TimeCapsule_EventScript_PreflightBadMail
	case TIME_CAPSULE_ERR_EGG, TimeCapsule_EventScript_PreflightBadEgg
	case TIME_CAPSULE_ERR_BAD_EGG, TimeCapsule_EventScript_PreflightBadEgg
	case TIME_CAPSULE_ERR_SHINY, TimeCapsule_EventScript_PreflightBadShiny
	goto TimeCapsule_EventScript_Abort
	end

TimeCapsule_EventScript_AwaitLinkup::
	@ The player sits down at the console and waits for the other player, so
	@ the exchange task shows "PLEASE WAIT FOR LINK..." (like the Cable Club)
	@ and turns the sprite towards the machine.
	special TimeCapsule_StartExchange
	closemessage
	switch VAR_RESULT
	case TIME_CAPSULE_OK, TimeCapsule_EventScript_CheckParty
	case TIME_CAPSULE_WAIT_CANCELLED, TimeCapsule_EventScript_WaitCancelled
	case TIME_CAPSULE_ERR_CANCELLED, TimeCapsule_EventScript_Abort
	case TIME_CAPSULE_ERR_NO_LINK, TimeCapsule_EventScript_NoLink
	case TIME_CAPSULE_ERR_TIMEOUT, TimeCapsule_EventScript_Timeout
	case TIME_CAPSULE_ERR_WRONG_ROOM, TimeCapsule_EventScript_WrongRoom
	case TIME_CAPSULE_ERR_SPECIES, TimeCapsule_EventScript_Timeout
	case TIME_CAPSULE_ERR_MOVE, TimeCapsule_EventScript_Timeout
	case TIME_CAPSULE_ERR_ITEM, TimeCapsule_EventScript_Timeout
	case TIME_CAPSULE_ERR_MAIL, TimeCapsule_EventScript_Timeout
	case TIME_CAPSULE_ERR_EGG, TimeCapsule_EventScript_Timeout
	case TIME_CAPSULE_ERR_BAD_EGG, TimeCapsule_EventScript_Timeout
	case TIME_CAPSULE_ERR_SHINY, TimeCapsule_EventScript_Timeout
	goto TimeCapsule_EventScript_Abort
	end

@ The friend of the other game, sitting at the other console of the trade
@ room.  It is busy with its own trade, so the vanilla Cable Club message for
@ a busy partner is used.
TimeCapsule_EventScript_Partner::
	goto_if_ne VAR_CABLE_CLUB_STATE, USING_TIME_CAPSULE_TRADE, TimeCapsule_EventScript_PartnerNone
	msgbox CableClub_Text_TooBusyToNotice, MSGBOX_DEFAULT
	closemessage
	end

TimeCapsule_EventScript_PartnerNone:
	end

@ B was pressed at the seat prompt: just cancel the wait and return control
@ to the field, exactly like the vanilla Cable Club trade room.  The link is
@ not terminated and the player can walk around the room or sit again.
TimeCapsule_EventScript_WaitCancelled::
	release
	end

@ The player tried to walk out through the south arrow warp of the trade
@ room.  Exactly like the vanilla Cable Club, ask for confirmation first; on
@ YES the termination message is shown and the room is exited even when the
@ other game cannot be notified (Gen I/II has no leave-room notification).
TimeCapsule_EventScript_ConfirmLeaveRoom::
	lock
	msgbox Text_TerminateLinkConfirmation, MSGBOX_YESNO
	goto_if_eq VAR_RESULT, YES, TimeCapsule_EventScript_TerminateLink
	erasebox 0, 0, 29, 19
	release
	end

@ The link is terminated: the other game left the room or the player asked
@ for it.  The other game is told with the Gen I/II exit byte (0xF) and the
@ player is escorted out of the room, like the vanilla Cable Club does.
TimeCapsule_EventScript_TerminateLink::
	messageautoscroll Text_TerminateLinkPleaseWait
	waitmessage
	special TimeCapsule_CloseLink
	goto EventScript_DoLinkRoomExit

TimeCapsule_EventScript_CheckParty::
	special TimeCapsule_CheckParty
	switch VAR_RESULT
	case TIME_CAPSULE_OK, TimeCapsule_EventScript_TakeSeat
	case TIME_CAPSULE_ERR_SPECIES, TimeCapsule_EventScript_BadSpecies
	case TIME_CAPSULE_ERR_MOVE, TimeCapsule_EventScript_BadMove
	case TIME_CAPSULE_ERR_ITEM, TimeCapsule_EventScript_BadItem
	case TIME_CAPSULE_ERR_MAIL, TimeCapsule_EventScript_BadMail
	case TIME_CAPSULE_ERR_EGG, TimeCapsule_EventScript_BadEgg
	case TIME_CAPSULE_ERR_BAD_EGG, TimeCapsule_EventScript_BadEgg
	case TIME_CAPSULE_ERR_SHINY, TimeCapsule_EventScript_BadShiny
	goto TimeCapsule_EventScript_BadSpecies
	end

// The player has walked to one of the chairs in the trade room.  This is the
// GBA equivalent of pressing A at the Cable Club console on the GB side: from
// here the trade menu takes over, exactly like in a normal Cable Club trade.
TimeCapsule_EventScript_TakeSeat::
	special PlayerEnteredTradeSeat
	end

TimeCapsule_EventScript_BadSpecies::
	special TimeCapsule_CloseLink
TimeCapsule_EventScript_PreflightBadSpecies::
	msgbox TimeCapsule_Text_RejectSpecies, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_Abort

TimeCapsule_EventScript_BadMove::
	special TimeCapsule_CloseLink
TimeCapsule_EventScript_PreflightBadMove::
	msgbox TimeCapsule_Text_RejectMove, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_Abort

TimeCapsule_EventScript_BadItem::
	special TimeCapsule_CloseLink
TimeCapsule_EventScript_PreflightBadItem::
	msgbox TimeCapsule_Text_RejectItem, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_Abort

TimeCapsule_EventScript_BadMail::
	special TimeCapsule_CloseLink
TimeCapsule_EventScript_PreflightBadMail::
	msgbox TimeCapsule_Text_RejectMail, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_Abort

TimeCapsule_EventScript_BadEgg::
	special TimeCapsule_CloseLink
TimeCapsule_EventScript_PreflightBadEgg::
	msgbox TimeCapsule_Text_RejectEgg, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_Abort

TimeCapsule_EventScript_BadShiny::
	special TimeCapsule_CloseLink
TimeCapsule_EventScript_PreflightBadShiny::
	msgbox TimeCapsule_Text_RejectShiny, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_Abort

TimeCapsule_EventScript_NoLink::
	msgbox CableClub_Text_OtherTrainerNotReady, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_LeaveRoomOrEnd

TimeCapsule_EventScript_Timeout::
	msgbox Text_LinkErrorPleaseReset, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_LeaveRoomOrEnd

TimeCapsule_EventScript_WrongRoom::
	msgbox Text_PlayersMadeDifferentSelections, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_LeaveRoomOrEnd

TimeCapsule_EventScript_NeedTwoMons::
	msgbox CableClub_Text_NeedTwoMonsToTrade, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_Abort

TimeCapsule_EventScript_Abort::
	msgbox CableClub_Text_PleaseVisitAgain, MSGBOX_DEFAULT
	goto TimeCapsule_EventScript_LeaveRoomOrEnd

// Once the player is inside the trade room a failure must warp back to the
// Cable Club and close the barrier, exactly like the normal Cable Club exit.
// Before the warp the NPC script simply releases the player.
TimeCapsule_EventScript_LeaveRoomOrEnd::
	goto_if_ne VAR_CABLE_CLUB_STATE, USING_TIME_CAPSULE_TRADE, TimeCapsule_EventScript_ReleaseAndEnd
	special CleanupLinkRoomState
	special ReturnFromLinkRoom
	end

TimeCapsule_EventScript_ReleaseAndEnd::
	release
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
	specialvar VAR_0x8004, TimeCapsule_GetEntrySpawnX
	setwarp MAP_TRADE_CENTER, VAR_0x8004, 8
	special TimeCapsule_DoWarp
	end

@ The time capsule attendant stands in front of the Cable Club 2 door at
@ (15, 4). She steps left to free the tile at (15, 5) and faces right while the
@ player walks up from (15, 6) into the door.
TimeCapsule_Movement_PlayerApproachLinkRoom:
	walk_up
	step_end

TimeCapsule_EventScript_AlignPlayerFromLeft::
	applymovement LOCALID_PLAYER, TimeCapsule_Movement_PlayerAlignFromLeft
	waitmovement 0
	return

TimeCapsule_EventScript_AlignPlayerFromRight::
	applymovement LOCALID_PLAYER, TimeCapsule_Movement_PlayerAlignFromRight
	waitmovement 0
	return

@ The player lines up below Teala before she steps left, whether they talked
@ from her left (DIR_EAST) or her right (DIR_WEST).
TimeCapsule_Movement_PlayerAlignFromLeft:
	walk_down
	walk_right
	step_end

TimeCapsule_Movement_PlayerAlignFromRight:
	walk_down
	walk_left
	step_end

TimeCapsule_Movement_AttendantMoveLeftFaceRight:
	walk_left
	face_right
	step_end

@ The link is over: the other game left the room or the player asked for it.
@ The player returns through the new door warp at (15, 4), with the attendant
@ already at (14, 5) facing right. The door exit itself steps the player down
@ to (15, 5); TimeCapsule_Movement_PlayerExitLinkRoom walks one more tile to
@ (15, 6), and the attendant returns to (15, 5) facing down.
TimeCapsule_EventScript_ExitLinkRoom::
	lockall
	call TimeCapsule_EventScript_PlayerExitTradeCenter
	erasebox 0, 0, 29, 19
	releaseall
	end

@ Runs from CableClub_OnTransition, before the map's object events are spawned.
@ Just like Trainer Hill's OnTransition places the receptionist for the warp
@ the player is returning from, the Time Capsule attendant's template has to be
@ moved to (14, 5) facing right while the player returns through the (15, 4)
@ door. The active object events are then spawned directly in that position.
TimeCapsule_EventScript_PositionAttendantOnTransition::
	goto_if_ne VAR_CABLE_CLUB_STATE, USING_TIME_CAPSULE_TRADE, TimeCapsule_EventScript_AttendantTransitionDone
	specialvar VAR_0x8007, TimeCapsule_GetAttendantLocalId
	goto_if_eq VAR_0x8007, 0, TimeCapsule_EventScript_AttendantTransitionDone
	setobjectxyperm VAR_0x8007, 14, 5
	setobjectmovementtype VAR_0x8007, MOVEMENT_TYPE_FACE_RIGHT
TimeCapsule_EventScript_AttendantTransitionDone::
	end

@ Keep the OnWarp turn as well (like CableClub_EventScript_CheckTurnAttendant),
@ so a fresh object event also faces the player while they step out.
TimeCapsule_EventScript_PositionAttendantOnReturn::
	specialvar VAR_0x8007, TimeCapsule_GetAttendantLocalId
	goto_if_eq VAR_0x8007, 0, TimeCapsule_EventScript_AttendantPositioned
	setobjectxy VAR_0x8007, 14, 5
	turnobject VAR_0x8007, DIR_EAST
TimeCapsule_EventScript_AttendantPositioned::
	end

TimeCapsule_EventScript_PlayerExitTradeCenter::
	special TimeCapsule_CloseLink
	setvar VAR_CABLE_CLUB_STATE, 0
	specialvar VAR_0x8007, TimeCapsule_GetAttendantLocalId
	goto_if_eq VAR_0x8007, 0, TimeCapsule_EventScript_PlayerExitLinkRoom
	applymovement LOCALID_PLAYER, Movement_PlayerFaceAttendantLeft
	waitmovement 0
	message CableClub_Text_TrainerCardDataOverwritten
	waitmessage
	playse SE_PIN
	delay 60
	message CableClub_Text_HopeToSeeYouAgain
	waitmessage
	applymovement LOCALID_PLAYER, TimeCapsule_Movement_PlayerExitLinkRoom
	waitmovement 0
	applymovement VAR_0x8007, TimeCapsule_Movement_AttendantReturn
	waitmovement 0
	call TimeCapsule_EventScript_RestoreAttendantTemplate
	return

@ The transition temporarily moved the template; restore her usual place in
@ front of the door so the next map entrance spawns her at (15, 5) facing down.
TimeCapsule_EventScript_RestoreAttendantTemplate::
	goto_if_eq VAR_0x8007, 0, TimeCapsule_EventScript_AttendantTemplateRestored
	setobjectxyperm VAR_0x8007, 15, 5
	setobjectmovementtype VAR_0x8007, MOVEMENT_TYPE_FACE_DOWN
TimeCapsule_EventScript_AttendantTemplateRestored::
	return

TimeCapsule_Movement_AttendantReturn:
	walk_right
	face_down
	step_end

@ FieldCB_DefaultWarpExit already steps the player down from the door warp at
@ (15, 4) to (15, 5).  One more step leaves them at (15, 6), directly below
@ the attendant back at (15, 5); the vanilla two-step movement would end at
@ (15, 7).
TimeCapsule_Movement_PlayerExitLinkRoom:
	walk_down
	step_end

TimeCapsule_EventScript_PlayerExitLinkRoom::
	message CableClub_Text_HopeToSeeYouAgain
	waitmessage
	applymovement LOCALID_PLAYER, TimeCapsule_Movement_PlayerExitLinkRoom
	waitmovement 0
	return
