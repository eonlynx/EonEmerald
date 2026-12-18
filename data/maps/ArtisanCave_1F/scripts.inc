ArtisanCave_1F_MapScripts::
	map_script MAP_SCRIPT_ON_LOAD, ArtisanCave_1F_OnLoad
	.byte 0

ArtisanCave_1F_OnLoad:
	call_if_unset FLAG_SYS_ARTISAN_CAVE_PUZZLE_COMPLETED, ArtisanCave_1F_EventScript_HideEntrance
	end

ArtisanCave_1F_EventScript_HideEntrance::
	setmetatile 13, 1, METATILE_Cave_EntranceCover, TRUE
	setmetatile 14, 1, METATILE_Cave_EntranceCover, TRUE
	setmetatile 15, 1, METATILE_Cave_EntranceCover, TRUE
	setmetatile 13, 2, METATILE_Cave_SealedChamberBraille_Mid, TRUE
	setmetatile 14, 2, METATILE_Cave_SealedChamberBraille_Mid, TRUE
	setmetatile 15, 2, METATILE_Cave_SealedChamberBraille_Mid, TRUE
	return

ArtisanCave_1F_EventScript_CaveEntranceMiddle::
	lockall
	goto_if_set FLAG_SYS_ARTISAN_CAVE_PUZZLE_COMPLETED, ArtisanCave_1F_EventScript_BigHoleInWall
	braillemsgbox ArtisanCave_1F_Braille_WhenTheEightSymbolsShine
	releaseall
	end

ArtisanCave_1F_EventScript_BigHoleInWall::
	msgbox gText_BigHoleInTheWall, MSGBOX_DEFAULT
	releaseall
	end

ArtisanCave_1F_EventScript_CaveEntranceSide::
	lockall
	braillemsgbox ArtisanCave_1F_Braille_WhenTheEightSymbolsShine
	releaseall
	end

ArtisanCave_1F_EventScript_EntranceTrigger::
	lockall
	goto_if_unset FLAG_SYS_TOWER_SILVER, ArtisanCave_1F_EventScript_ReleaseAll
	goto_if_unset FLAG_SYS_DOME_SILVER, ArtisanCave_1F_EventScript_ReleaseAll
	goto_if_unset FLAG_SYS_PALACE_SILVER, ArtisanCave_1F_EventScript_ReleaseAll
	goto_if_unset FLAG_SYS_ARENA_SILVER, ArtisanCave_1F_EventScript_ReleaseAll
	goto_if_unset FLAG_SYS_FACTORY_SILVER, ArtisanCave_1F_EventScript_ReleaseAll
	goto_if_unset FLAG_SYS_PIKE_SILVER, ArtisanCave_1F_EventScript_ReleaseAll
	goto_if_unset FLAG_SYS_PYRAMID_SILVER, ArtisanCave_1F_EventScript_ReleaseAll
	goto_if_unset FLAG_SYS_HILL_SILVER, ArtisanCave_1F_EventScript_ReleaseAll
	setmetatile 13, 1, METATILE_Cave_SealedChamberEntrance_TopLeft, TRUE
	setmetatile 14, 1, METATILE_Cave_SealedChamberEntrance_TopMid, TRUE
	setmetatile 15, 1, METATILE_Cave_SealedChamberEntrance_TopRight, TRUE
	setmetatile 13, 2, METATILE_Cave_SealedChamberEntrance_BottomLeft, TRUE
	setmetatile 14, 2, METATILE_Cave_SealedChamberEntrance_BottomMid, FALSE
	setmetatile 15, 2, METATILE_Cave_SealedChamberEntrance_BottomRight, TRUE
	special DrawWholeMapView
	playse SE_BANG
	setflag FLAG_SYS_ARTISAN_CAVE_PUZZLE_COMPLETED
ArtisanCave_1F_EventScript_ReleaseAll::
	releaseall
	end

