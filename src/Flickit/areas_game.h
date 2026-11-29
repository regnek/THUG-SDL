#pragma once
#include <stddef.h>
#include <stdint.h>

// Areas (areas.h) in the game: the two calls of the scene draw (0x004BB970) for the level, the opaque
// meshes (0x00497C51) and the rest (0x00497EF0), go through the hook, which hands the scene draw a list of
// the meshes in the areas the camera can see, in the game's order, and puts the scene's own list back
// right after. The scene draw itself is not changed.
namespace AreasGame {
	// Reads [Render] Areas (the side of an area in units, default 2000; 0: off) and AreasKey (67, F10;
	// 0: no key), and puts the hook in when the game's code is what it expects
	void AtStartup(const char* configFile);

	// The size again (the key that re-reads the ini): the areas are made again on the next frame drawn
	void Configure(const char* configFile);

	// The SDL scancode of the key that switches the areas off and on while the game runs (0: none)
	int ToggleKey();
	void Toggle();

	// What it does now in a few words, for the watch on the frames
	void Describe(char* out, size_t size);
}
