#pragma once
// Flickit's helicopter in the game (the parts without the game are in heli.h).
//
// New Jersey's helicopter, the one that flew its loop over the level, stands on the ground (HeliPad: by default
// in the wide street ahead and to the right of the Jersey start, its nose toward it). Walk or skate up to it and the
// game's own kind of box says "Press Circle to fly."; Circle gets him in. The left stick tilts it forward and back
// and turns it, the right trigger takes it up and the left one down (on the keyboard: the movement keys, and
// Switch and Nollie); the camera is the game's own camera for its drivable car, behind it and above. Once it is
// down on its skids, Triangle gets him out beside the cabin, and the helicopter stays where it is. A restart (or
// anything else that ends the flight) leaves it to fall to the ground under it.
//
// How: the flight is heli.h's, worked out on every pad update of the skater. He rides in the game's own drivable
// car (PlayerVehicle, made here with the game's components but no engine sound, and hidden; he is hidden in it as
// in any car), so the game treats him as driving and its camera follows. That car gets Flickit's update in
// place of the game's (CVehicleComponent's table, 0x0063058C): it is put where the helicopter is, and he with it.
// The helicopter and its rotor are the level's own objects, their scripts stopped, put where the flight has them.
// Walls come from lines through the level's collision (not its moving objects: the helicopter's own moves with
// it); far detail gets stricter the higher it flies (HeliFarDetail).
//
// The steps are scripts of Flickit's own (scripts/flickit/heli.q, compiled into flickit_heli_qb.h), which the
// game reads with its own scripts. It needs Flickit's hooks in the game (FlickitGame::Installed): the skater's pad
// update is where it looks.
#include <stdint.h>

#include "drive_game.h"

namespace HeliGame {
	// [Flickit] Heli (1 on), HeliSpeed (top speed in units a second, 2600), HeliPad ("x y z heading": the ground it
	// stands on at the start of the level, and the way it faces in degrees), HeliCamera ("height distance" of the
	// camera from it, "260 950"), HeliFarDetail (percent: how much stricter far detail is 3000 units up, 200)
	void Configure(const char* configFile);

	// The script commands the helicopter's scripts use. Before the game makes its table of them (InitPatch).
	void AddCFuncs();

	// Once the game has read its own scripts: the helicopter's scripts go to the game (else in the first level)
	void AtScriptsLoaded();

	// The first player's controller on this poll, when he has one: its movement stick (x right, y forward, -1 to 1)
	// and its triggers (0 to 1). Without it the helicopter reads the game's own picture of the pad.
	void Sticks(float x, float up, float rightTrigger, float leftTrigger);

	// Once a frame after the game has read the local skater's pad, before the cars: the flight, and whether he
	// could get in. Away: how far from the cabin he is if he could (a large number when not).
	void BeforeCars(const DriveGame::Skater& s);
	float Away();

	// After the cars, with how far the nearest other thing Circle is for is (a car, another player): the prompt,
	// and Circle when the helicopter is the nearest
	void AfterCars(const DriveGame::Skater& s, float otherAway);

	// He is in it
	bool Flying();
}
