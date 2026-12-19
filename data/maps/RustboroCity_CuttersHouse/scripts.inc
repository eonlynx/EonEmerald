RustboroCity_CuttersHouse_MapScripts::
	.byte 0

RustboroCity_CuttersHouse_EventScript_Cutter::
	lock
	faceplayer
	goto_if_set FLAG_RECEIVED_HM_CUT, RustboroCity_CuttersHouse_EventScript_AskForBerries
	msgbox RustboroCity_CuttersHouse_Text_YouCanPutThisHMToGoodUse, MSGBOX_DEFAULT
	giveitem ITEM_HM_CUT
	setflag FLAG_RECEIVED_HM_CUT
	msgbox RustboroCity_CuttersHouse_Text_ExplainCut, MSGBOX_DEFAULT
	msgbox RustboroCity_CuttersHouse_Text_StartedMakingBalls, MSGBOX_DEFAULT
	release
	end

RustboroCity_CuttersHouse_EventScript_AskForBerries::
	msgbox RustboroCity_CuttersHouse_Text_AskYouHaveBerries, MSGBOX_DEFAULT
	closemessage
	special CreateCutterBallShop
	waitstate
	goto_if_eq VAR_RESULT, FALSE, RustboroCity_CuttersHouse_EventScript_CutterCancel
	playse SE_BANG
	applymovement VAR_LAST_TALKED, RustboroCity_CuttersHouse_Movement_MakingBall
	waitmovement 0
	playse SE_BANG
	applymovement VAR_LAST_TALKED, RustboroCity_CuttersHouse_Movement_MakingBall
	waitmovement 0
	goto_if_eq VAR_0x8005, 1, RustboroCity_CuttersHouse_EventScript_CutterSingularBall
	bufferitemname STR_VAR_1, VAR_0x8004
	buffernumberstring STR_VAR_2, VAR_0x8005
	msgbox RustboroCity_CuttersHouse_Text_FinishedPlural, MSGBOX_DEFAULT
	message RustboroCity_CuttersHouse_Text_ObtainedPlural
	waitmessage
	playfanfare MUS_OBTAIN_ITEM
	waitfanfare
	additem VAR_0x8004, VAR_0x8005
	msgbox RustboroCity_CuttersHouse_Text_TurnedOutGreat, MSGBOX_DEFAULT
	closemessage
	release
	end

RustboroCity_CuttersHouse_EventScript_CutterSingularBall::
	bufferitemname STR_VAR_1, VAR_0x8004
	msgbox RustboroCity_CuttersHouse_Text_FinishedSingular, MSGBOX_DEFAULT
	message RustboroCity_CuttersHouse_Text_ObtainedSingular
	waitmessage
	playfanfare MUS_OBTAIN_ITEM
	waitfanfare
	additem VAR_0x8004, VAR_0x8005
	msgbox RustboroCity_CuttersHouse_Text_TurnedOutGreat, MSGBOX_DEFAULT
	closemessage
	release
	end

RustboroCity_CuttersHouse_EventScript_CutterCancel::
	closemessage
	release
	end

RustboroCity_CuttersHouse_EventScript_Lass::
	msgbox RustboroCity_CuttersHouse_Text_DadHelpedClearLandOfTrees, MSGBOX_NPC
	end

RustboroCity_CuttersHouse_Movement_MakingBall:
	face_up
	walk_in_place_fast_up
	delay_8
	walk_in_place_fast_up
	delay_8
	walk_in_place_fast_up
	step_end

RustboroCity_CuttersHouse_Text_YouCanPutThisHMToGoodUse:
	.string "That determined expression…\n"
	.string "That limber way you move…\l"
	.string "And your well-trained POKéMON…\p"
	.string "You're obviously a skilled TRAINER!\p"
	.string "No, wait, don't say a word.\n"
	.string "I can tell just by looking at you.\p"
	.string "I'm sure that you can put this\n"
	.string "HIDDEN MACHINE to good use.\p"
	.string "No need to be modest or shy.\n"
	.string "Go on, take it!$"

RustboroCity_CuttersHouse_Text_ExplainCut:
	.string "That HIDDEN MACHINE, or HM for\n"
	.string "short, is CUT.\p"
	.string "An HM move is one that can be used\n"
	.string "by POKéMON outside of battle.\p"
	.string "Any POKéMON that's learned CUT can\n"
	.string "chop down thin trees if the TRAINER\l"
	.string "has earned the STONE BADGE.\p"
	.string "And, unlike a TM, an HM can be used\n"
	.string "more than once.$"

RustboroCity_CuttersHouse_Text_DadHelpedClearLandOfTrees:
	.string "My dad used to clear land around\n"
	.string "RUSTBORO with CUT.\p"
	.string "Now he carves POKé BALLS from BERRIES\n"
	.string "instead of cutting down trees.$"

RustboroCity_CuttersHouse_Text_StartedMakingBalls:
	.string "CUTTER: I've taken up a new craft.\n"
	.string "I carve POKé BALLS from BERRIES.\p"
	.string "Collect BERRIES from trees and bring\n"
	.string "them to me.\p"
	.string "I'll make POKé BALLS out of them.$"

RustboroCity_CuttersHouse_Text_AskYouHaveBerries:
	.string "CUTTER: You have BERRIES for me?\p"
	.string "Fine! I'll turn them into POKé BALLS.$"

RustboroCity_CuttersHouse_Text_FinishedPlural:
	.string "CUTTER: {PLAYER}!\n"
	.string "Your {STR_VAR_1}s are done. Here!$"

RustboroCity_CuttersHouse_Text_ObtainedPlural:
	.string "{PLAYER} obtained\n"
	.string "{STR_VAR_2} {STR_VAR_1}s!$"

RustboroCity_CuttersHouse_Text_FinishedSingular:
	.string "CUTTER: {PLAYER}!\n"
	.string "Your {STR_VAR_1} is done. Here!$"

RustboroCity_CuttersHouse_Text_ObtainedSingular:
	.string "{PLAYER} obtained\n"
	.string "the {STR_VAR_1}!$"

RustboroCity_CuttersHouse_Text_TurnedOutGreat:
	.string "CUTTER: That turned out great.\p"
	.string "Try catching POKéMON with it.$"

