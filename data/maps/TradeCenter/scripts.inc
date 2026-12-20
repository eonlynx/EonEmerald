TradeCenter_MapScripts::
	map_script MAP_SCRIPT_ON_TRANSITION, TradeCenter_OnTransition
	.byte 0

@ Like the Union Room, the link trade rooms never show the player's follower.
@ The flag is a temporary flag, so it is cleared automatically when the player
@ returns to the overworld.
@
@ The friend of the Time Capsule sits at the other console only during a Time
@ Capsule session. Its object event template uses
@ FLAG_HIDE_TRADE_CENTER_TIME_CAPSULE_PARTNER: setting it in OnTransition keeps
@ the object event from being spawned at all in a normal Cable Club trade, so
@ the right-hand chair at (7, 5) stays free instead of being blocked by a
@ hidden-but-active object event (or respawned by TrySpawnObjectEvents).
TradeCenter_OnTransition::
	setflag FLAG_TEMP_HIDE_FOLLOWER
	goto_if_eq VAR_CABLE_CLUB_STATE, USING_TIME_CAPSULE_TRADE, TradeCenter_EventScript_ShowTimeCapsulePartner
	setflag FLAG_HIDE_TRADE_CENTER_TIME_CAPSULE_PARTNER
	end

TradeCenter_EventScript_ShowTimeCapsulePartner::
	clearflag FLAG_HIDE_TRADE_CENTER_TIME_CAPSULE_PARTNER
	special TimeCapsule_ConfigureTradeRoomPartner
	end
