#pragma once
#include <stddef.h>

#include "fardetail.h"

// Far detail (fardetail.h) in the game: the rule takes the place of a test the game's scene draw makes of
// every mesh of the level, every frame drawn (0x004BB300, called from four places in 0x004BB970 with the
// mesh, its material's checksum and the game's own say from its sphere test). In this exe that test is 469
// NOPs and then the game's say given back; the hook skips the NOPs whether or not the rule leaves anything out.
namespace FarDetailGame {
	// Reads [Render] FarDetail (pixels, default 8; 0: no mesh left out by its size), FarDetailNear (8000),
	// DrawDistance (0: no limit) and FarDetailKey (65, F8; 0: no key), and puts the hook in when the game's
	// code is what it expects.
	void AtStartup(const char* configFile);

	// The three numbers again (the key that re-reads the ini)
	void Configure(const char* configFile);

	// The SDL scancode of the key that switches the rule off and on while the game runs (0: none)
	int ToggleKey();
	void Toggle();

	// The rule is in, switched on and leaves something out
	bool On();

	// How much stricter the rule is now (FarDetail::Stricter): 1 as the ini has it; the helicopter sets it from its
	// height while he flies it (heli_game.h)
	void SetScale(float k);

	// What it does now in a few words, for the watch on the frames
	void Describe(char* out, size_t size);

	// The rule as it is now, for the areas (areas.h): its settings, and how many pixels a unit makes at a
	// distance of one. False when it leaves nothing out (not in, switched off, nothing set, no perspective).
	bool Rule(FarDetail::Settings& out, double& pixelsPerSlope);
}
