Indigo_Plateau_MapScripts::
	map_script MAP_SCRIPT_ON_TRANSITION, Indigo_Plateau_OnTransition
	.byte 0

Indigo_Plateau_OnTransition:
	setflag FLAG_VISITED_INDIGO_PLATEAU
	end
