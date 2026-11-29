// Flickit's helicopter: New Jersey's helicopter (the one that flew its loop over the level) stands on the ground,
// and Circle beside it gets him in. The left stick tilts it forward and back and turns it, the right trigger takes
// it up and the left one down; once it is down, Triangle gets him out, and it stays where it is.
//
// src/Flickit/heli_game.cpp flies it (the flight is src/Flickit/heli.h's), says when, and answers the
// Flickit_Heli... commands below. These scripts do the rest the game's own way: he rides in the game's own drivable
// car (PlayerVehicle, player_controlled_vehicle.q), hidden, which the DLL keeps where the helicopter is; the way in
// and out is the game's (Switch_OnGroundAI, ToggleUserControlledVehicleMode), as for Flickit's cars (cars.q).
//
// Compiled into src/Flickit/flickit_heli_qb.h by scripts/flickit/qbc.py; the game reads it once.

// The level's helicopter and its rotor are Flickit's now (src/Flickit/heli_game.cpp: body, rotor): their own
// scripts stop (the loop over the level, the rotor's lock to the helicopter and its spin), and the DLL puts them
// where they are from here on.
SCRIPT Flickit_HeliPark
	IF ObjectExists id = <body>
		<body> : Obj_StopMoving
		<body> : Obj_StopRotating
		<body> : Obj_SwitchScript Flickit_HeliStill
	ENDIF
	IF ObjectExists id = <rotor>
		<rotor> : Obj_LockToObject Off
		<rotor> : Obj_StopRotating
		<rotor> : Obj_SwitchScript Flickit_HeliStill
	ENDIF
ENDSCRIPT

SCRIPT Flickit_HeliStill
	Obj_ClearExceptions
	Block
ENDSCRIPT

// Its sound while its rotor turns (src/Flickit/heli_game.cpp: body; vol and pitch, in percent of the loop as it
// starts): Hawaii's helicopter loop, which the joined world loads with Hawaii (following the object as it moves).
// It starts as Hawaii plays it on its own helicopter (vol 250, pitch 100) and goes at once to the level asked for.
SCRIPT Flickit_HeliSoundOn
	IF ObjectExists id = <body>
		<body> : Obj_PlaySound HI_HelicopterLoop vol = 250 pitch = 100 dropoff = 400
		<body> : Obj_AdjustSound HI_HelicopterLoop volumePercent = <vol> volumeStep = 100 pitchPercent = <pitch> pitchStep = 100
	ENDIF
ENDSCRIPT

SCRIPT Flickit_HeliSoundSet
	IF ObjectExists id = <body>
		<body> : Obj_AdjustSound HI_HelicopterLoop volumePercent = <vol> volumeStep = 2 pitchPercent = <pitch> pitchStep = 2
	ENDIF
ENDSCRIPT

SCRIPT Flickit_HeliSoundOff
	IF ObjectExists id = <body>
		<body> : Obj_StopSound HI_HelicopterLoop
	ENDIF
ENDSCRIPT

// Circle beside it (src/Flickit/heli_game.cpp: setup, the setup of the game's drivable car he rides in, model, the
// model of a car of the level that is loaded, pos, where the helicopter is). The car is the game's own, made here as
// createPlayerVehicle makes it but without its engine sound (createPlayerVehicle makes nothing when there is a
// PlayerVehicle), and hidden, and he is hidden in it as in any car. Its camera is the game's own for its car,
// higher and farther back.
SCRIPT Flickit_HeliBoard
	IF Skater : Driving
		RETURN
	ENDIF
	IF ObjectExists id = PlayerVehicle
		RETURN
	ENDIF
	IF ObjectExists id = goal_start_dialog
		speech_box_exit anchor_id = goal_start_dialog
	ENDIF
	Flickit_HeliPromptOff
	IF Skater : Skitching
		Skater : StopSkitch
		Skater : SetState Ground
	ENDIF
	VehicleSetup = ( <setup> + { model = <model> } )
	CreateCompositeObject {
		components = [
			{ component = skeleton skeletonName = car }
			{ component = vehicle }
			{ component = input player = 0 }
			{ component = model UseModelLights }
		]
		params = { name = PlayerVehicle pos = <pos> <VehicleSetup> }
	}
	CreateCompositeObject {
		components = [
			{ component = cameralookaround }
			{ component = vehiclecamera subject = PlayerVehicle vehicleCameraSetup }
			{ component = camera }
			{ component = input player = 0 }
		]
		params = { name = PlayerVehicleCamera }
	}
	MakeSkaterGoto Switch_OnGroundAI params = { NewScript = TransAm VehicleSetup = <VehicleSetup> }
	IF NOT ObjectExists id = PlayerVehicle
		RETURN
	ENDIF
	PlayerVehicle : Hide
	// the car hid him when it was made, and Switch_OnGroundAI showed him again (for a car of the game's it makes the
	// car after that, and the car hides him then)
	Skater : Hide
	// from here the DLL keeps the car where the helicopter is
	IF NOT Flickit_HeliPlace
		MakeSkaterGoto Switch_OnGroundAI params = { NewScript = OnGroundAi }
		RETURN
	ENDIF
	PlayerVehicleCamera : VehicleCamera_Reset offset_height = <camera_height> offset_distance = <camera_distance> alignment_rate = 2.5
	SetActiveCamera id = PlayerVehicleCamera
	create_panel_block id = flickit_heli_help text = "Left stick = Fly\\n\\bh = Up\\n\\bg = Down\\n\\b0 = Get out (on the ground)" rgba = [ 128 128 128 100 ] time = 6000
ENDSCRIPT

// The game's own kind of prompt, as Flickit's cars have it (cars.q), while the helicopter is in reach
// (src/Flickit/heli_game.cpp says when). Only the box: the DLL reads Circle itself. Not over a goal's box.
SCRIPT Flickit_HeliPrompt
	IF ObjectExists id = flickit_heli_prompt
		RETURN
	ENDIF
	IF ObjectExists id = goal_start_dialog
		RETURN
	ENDIF
	create_speech_box {
		anchor_id = flickit_heli_prompt
		text = "Press \\m5 to fly."
		no_pad_choose
		no_pad_start
		bg_rgba = [ 100 100 100 128 ]
		text_rgba = [ 128 128 128 128 ]
		font = small
		z_priority = 5
	}
ENDSCRIPT

SCRIPT Flickit_HeliPromptOff
	IF ObjectExists id = flickit_heli_prompt
		DestroyScreenElement id = flickit_heli_prompt
	ENDIF
ENDSCRIPT

// Triangle in the air
SCRIPT Flickit_HeliLandFirst
	IF ObjectExists id = flickit_heli_help
		DestroyScreenElement id = flickit_heli_help
	ENDIF
	create_panel_block id = flickit_heli_help text = "Set it down first: \\bg" rgba = [ 128 128 128 100 ] time = 2000
ENDSCRIPT

// Triangle once it is down (src/Flickit/heli_game.cpp): out of the car the game's own way, on his board, and beside
// the cabin through the game's own restart, standing, as out of Flickit's cars. The helicopter stays.
SCRIPT Flickit_HeliExit
	IF NOT Skater : Driving
		RETURN
	ENDIF
	IF ObjectExists id = flickit_heli_help
		DestroyScreenElement id = flickit_heli_help
	ENDIF
	IF NOT Flickit_HeliLeave
		RETURN
	ENDIF
	MakeSkaterGoto Switch_OnGroundAI params = { NewScript = OnGroundAi }
	Flickit_HeliOut
	MakeSkaterGoto HandBrake
ENDSCRIPT
