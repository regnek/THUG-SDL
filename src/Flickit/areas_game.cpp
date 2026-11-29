// Areas (areas.h) in the game.
//
// The scene draw (0x004BB970, cdecl: the scene, what to draw, the viewport) goes through the scene's list of
// meshes, [scene+1Ch], an array of pointers in four groups: the opaque ones up to [scene+2Ch], the
// semi-transparent ones up to [scene+30h], [scene+34h] that it sorts by distance, and the rest up to
// [scene+20h], the count of all. For each, its flags, the viewport's bit, the sphere test (0x004BA220), the
// occluders, far detail (0x004BB300), then the draw. The level's opaque meshes are drawn from 0x00497C51
// (0x55: the first group, with occluders) and the rest from 0x00497EF0 (0x46: the other three).
//
// Those two calls go through SceneDraw below. For a big scene (the level) it has the areas made once (and
// again when the scene's list changes), and for each call hands the scene draw, in place of the scene's own
// list and counts, a list of the meshes in the areas the camera can see, in the game's order, with the counts
// of that; then puts the scene's own back. The scene draw is not changed. With the whole level's list it
// takes the near/far split of its opaque meshes (flag 10h) away when there are 4096 of them or more; the hook
// does the same, so a shorter list draws as the whole one did.
//
// A mesh the game may move (a matrix of its own, rewritten each frame, colours that wibble) is in no area.
// Every frame drawn 512 of the level's meshes are read again (the joined world's 23613 in under 50 frames),
// and one that has moved out of its area is in none from then on.
//
// What the hook reads for the test is what the game's sphere test reads during the call: the view
// (0x0072DE50), the near plane and the sides (0x0072DF28, 0x0072E058..64) and the scene's move (0x0074580C).
// The level's draw (0x00497670) sets them before each of the two calls (the sides and the near plane at
// 0x00497BC2 and 0x00497EAA, by 0x004B9C70; the move at 0x00497B8A and 0x00497C93, by 0x004BA0C0), and
// nothing the scene draw calls sets them (0x004BAB60 puts the view back as it found it).
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <vector>

#include "areas.h"
#include "areas_game.h"
#include "fardetail_game.h"
#include "frames_game.h"
#include "game.h"
#include "patch.h"
#include "str.h"
#include "Logger/Logger.h"

#define RENDER_SECTION "Render"

namespace AreasGame {
	// The scene
	enum {
		SCENE_FLAGS = 0x00,
		SCENE_LIST = 0x1C,      // the meshes: an array of pointers
		SCENE_TOTAL = 0x20,     // how many
		SCENE_OPAQUE = 0x2C,    // where the opaque ones end
		SCENE_SEMI = 0x30,      // where the semi-transparent ones end
		SCENE_SORTED = 0x34,    // how many after those are sorted by distance
		SCENE_HIDDEN = 0x40,    // byte: the scene is not drawn
	};
	// A mesh of it
	enum {
		MESH_CENTER = 0x04,     // the middle of its sphere (0x004BBA2F: lea edi, [esi+4])
		MESH_RADIUS = 0x10,     // its radius (0x004BBA2B)
		MESH_CLIP = 0x34,       // the high word 0xFFFF: never clipped by distance (far detail leaves it alone)
		MESH_WIBBLE = 0x84,     // nonzero: colours that wibble (camrel_game.cpp)
		MESH_ANIMATED = 0x90,   // nonzero: rewritten from its own copy each frame
		MESH_MATRIX = 0x94,     // -1, or a matrix the draw puts on the world
	};
	// What the calls ask the scene draw for
	enum {
		DRAW_OPAQUE = 0x01,
		DRAW_REST = 0x02,
		DRAW_UNCULLED = 0x08,   // no sphere test at all
		DRAW_SPLIT = 0x10,      // the opaque ones near and far apart (only for fewer than 4096)
		DRAW_OTHER = 0x20,      // another way of drawing (0x004BB1B0)
	};
	static const uint32_t kSplitMost = 0x1000;
	// The level: scenes with fewer meshes go through as they are
	static const uint32_t kLeast = 2048;
	// Meshes read again each frame
	static const uint32_t kRecheck = 512;
	// A scene whose list changes this often is left alone for a while
	static const int kChangesMost = 20;
	static const int kChangesWindow = 600;      // calls
	static const int kRestCalls = 1200;

	typedef void (__cdecl* SceneDrawFn)(uint8_t* scene, uint32_t flags, uint32_t viewport);
	static const SceneDrawFn kSceneDraw = (SceneDrawFn)0x004BB970;
	static uint8_t* const kOpaqueCall = (uint8_t*)0x00497C51;
	static uint8_t* const kRestCall = (uint8_t*)0x00497EF0;

	static const float* const kView = (const float*)0x0072DE50;
	static const float* const kNear = (const float*)0x0072DF28;
	static const float* const kSideX = (const float*)0x0072E058;   // a, then c at +4, b at +8, d at +0Ch
	static const uint8_t* const* const kSceneMove = (const uint8_t* const*)0x0074580C;

	static const Game::Expect kExpect[] = {
		{ 0x00497C4D, 9, { 0x52, 0x6A, 0x55, 0x50, 0xE8, 0x1A, 0x3D, 0x02, 0x00 }, "the call of the scene draw for the opaque meshes" },
		{ 0x00497EEC, 9, { 0x51, 0x6A, 0x46, 0x52, 0xE8, 0x7B, 0x3A, 0x02, 0x00 }, "the call of the scene draw for the rest" },
		{ 0x004BB970, 24, { 0x83, 0xEC, 0x18, 0x8B, 0x4C, 0x24, 0x20, 0xF6, 0xC1, 0x08, 0x53, 0x8B, 0x5C, 0x24, 0x20, 0x0F, 0x97,
			0x44, 0x24, 0x07, 0x80, 0x7B, 0x40, 0x00 }, "the start of the scene draw" },
		{ 0x004BB9AE, 8, { 0x8B, 0x43, 0x2C, 0x3D, 0x00, 0x10, 0x00, 0x00 }, "its opaque meshes against 4096" },
		{ 0x004BB9F0, 6, { 0x8B, 0x53, 0x1C, 0x8B, 0x34, 0x8A }, "its list of meshes" },
		{ 0x004BBAD2, 3, { 0x3B, 0x4B, 0x2C }, "the end of the opaque ones" },
		{ 0x004BBBC9, 6, { 0x8B, 0x43, 0x2C, 0x3B, 0x43, 0x30 }, "the semi-transparent ones" },
		{ 0x004BBCC0, 3, { 0x8B, 0x43, 0x34 }, "the ones sorted by distance" },
		{ 0x004BBCCB, 3, { 0x8B, 0x4B, 0x30 }, "where those start" },
		{ 0x004BBE13, 3, { 0x3B, 0x53, 0x20 }, "the count of all" },
		{ 0x004BA220, 5, { 0xA1, 0x0C, 0x58, 0x74, 0x00 }, "the sphere test's scene move" },
		{ 0x004BA22A, 5, { 0x68, 0x50, 0xDE, 0x72, 0x00 }, "the view it puts the middle into" },
		{ 0x004BA287, 6, { 0xD9, 0x05, 0x28, 0xDF, 0x72, 0x00 }, "its near plane" },
		{ 0x004BA29A, 6, { 0xD9, 0x05, 0x58, 0xE0, 0x72, 0x00 }, "its sides: a" },
		{ 0x004BA2A6, 6, { 0xD9, 0x05, 0x60, 0xE0, 0x72, 0x00 }, "b" },
		{ 0x004BA2D6, 6, { 0xD9, 0x05, 0x5C, 0xE0, 0x72, 0x00 }, "c" },
		{ 0x004BA2E3, 6, { 0xD9, 0x05, 0x64, 0xE0, 0x72, 0x00 }, "d" },
	};

	struct SceneState {
		const uint8_t* scene;
		uintptr_t list;                 // the list the areas were made for, and its counts
		Areas::Groups groups;
		std::vector<uintptr_t> copy;    // and its pointers
		Areas::Grouping grouping;
		uint32_t next;                  // the next mesh to read again
		int changes;                    // the list changed this often in the last kChangesWindow calls
		int calls;
		int restFor;                    // calls left alone (the list changes all the time)
		bool told;
	};

	static Areas::Settings s_settings;
	static bool s_installed = false;
	static bool s_on = false;
	static int s_key = 67;
	static SceneState s_scenes[4];
	static std::vector<uintptr_t> s_out;
	static std::vector<uint8_t> s_keep;
	static std::vector<Areas::Mesh> s_read;
	static uint32_t s_moved = 0;        // meshes found moved out of their area, for the log
	static uint32_t s_movedTold = 0;
	static uint32_t s_builds = 0;

	static inline uint32_t U32(const uint8_t* p, int off) {
		return *(const uint32_t*)(p + off);
	}

	static void Read(const char* configFile) {
		Areas::SetDefaults(s_settings);
		s_settings.size = (int)GetPrivateProfileIntA(RENDER_SECTION, "Areas", s_settings.size, configFile);
		Areas::Sanitize(s_settings);
	}

	void Describe(char* out, size_t size) {
		if (!s_installed) {
			Str::Copy(out, size, "every mesh looked at (the areas are not in)");
		}
		else if (!s_on || s_settings.size <= 0) {
			Str::Copy(out, size, "every mesh looked at (areas switched off)");
		}
		else {
			Str::Format(out, size, "the level in areas of %d units", s_settings.size);
		}
	}

	static void LogSettings(const char* how) {
		char text[120];
		Describe(text, sizeof(text));
		Log::TypedLog(CHN_DLL, "Areas: %s: %s (key %d switches them; [Render] Areas)\n", how, text, s_key);
	}

	static void ReadMesh(const uint8_t* mesh, Areas::Mesh& m) {
		const float* c = (const float*)(mesh + MESH_CENTER);
		m.c[0] = c[0];
		m.c[1] = c[1];
		m.c[2] = c[2];
		m.r = *(const float*)(mesh + MESH_RADIUS);
		m.always = (int32_t)U32(mesh, MESH_MATRIX) != -1 || U32(mesh, MESH_ANIMATED) != 0 || U32(mesh, MESH_WIBBLE) != 0;
		m.exempt = (U32(mesh, MESH_CLIP) & 0xFFFF0000u) == 0xFFFF0000u;
	}

	static Areas::Groups GroupsOf(const uint8_t* scene) {
		Areas::Groups g;
		g.g0 = U32(scene, SCENE_OPAQUE);
		g.g1 = U32(scene, SCENE_SEMI);
		g.g2n = U32(scene, SCENE_SORTED);
		g.total = U32(scene, SCENE_TOTAL);
		return g;
	}

	static bool Same(const Areas::Groups& a, const Areas::Groups& b) {
		return a.g0 == b.g0 && a.g1 == b.g1 && a.g2n == b.g2n && a.total == b.total;
	}

	static SceneState* StateOf(const uint8_t* scene) {
		SceneState* free = 0;
		for (int i = 0; i < 4; i++) {
			if (s_scenes[i].scene == scene) {
				return &s_scenes[i];
			}
			if (!free && !s_scenes[i].scene) {
				free = &s_scenes[i];
			}
		}
		if (!free) {
			// four big scenes at once: the one made longest ago goes
			free = &s_scenes[0];
		}
		free->scene = scene;
		free->list = 0;
		free->groups.g0 = free->groups.g1 = free->groups.g2n = free->groups.total = 0;
		free->copy.clear();
		free->grouping.Clear();
		free->next = 0;
		free->changes = 0;
		free->calls = 0;
		free->restFor = 0;
		free->told = false;
		return free;
	}

	// The areas for the scene's list as it is now
	static void Make(SceneState& st, const uint8_t* scene, uintptr_t list, const Areas::Groups& g) {
		const uintptr_t* meshes = (const uintptr_t*)list;
		st.list = list;
		st.groups = g;
		st.copy.assign(meshes, meshes + g.total);
		s_read.resize(g.total);
		for (uint32_t i = 0; i < g.total; i++) {
			ReadMesh((const uint8_t*)meshes[i], s_read[i]);
		}
		st.grouping.Build(g.total ? &s_read[0] : 0, g.total, s_settings.size);
		st.next = 0;
		s_builds++;
		if (!st.told || st.changes <= 1) {
			Log::TypedLog(CHN_DLL, "Areas: the scene at %08X, %u meshes (%u opaque): %u areas of %d units, %u meshes in none (big, or moved by the game)\n",
				(uint32_t)(uintptr_t)scene, g.total, g.g0, st.grouping.AreaCount(), s_settings.size, st.grouping.Always());
			st.told = true;
		}
	}

	// The view of this call, as the game's sphere test has it
	static void ViewNow(Areas::View& v) {
		for (int i = 0; i < 16; i++) {
			v.m[i] = kView[i];
		}
		v.nearPlane = *kNear;
		v.ax = kSideX[0];
		v.ay = kSideX[1];
		v.bx = kSideX[2];
		v.by = kSideX[3];
		const uint8_t* moved = *kSceneMove;
		if (moved) {
			const float* by = (const float*)(moved + 0x30);
			v.move[0] = by[0];
			v.move[1] = by[1];
			v.move[2] = by[2];
		}
		else {
			v.move[0] = v.move[1] = v.move[2] = 0.0;
		}
	}

	// Everything but the draw itself, for SceneDraw (which the hook check reads, and which is kept short):
	// whether this call gets a shorter list, and if so the list in s_out, its counts, and what to ask for.
	// The counts for the watch on the frames are added here either way.
	static __declspec(noinline) bool Shorten(uint8_t* scene, uint32_t flags, Areas::Groups& whole, Areas::Groups& shorter, uint32_t& asked) {
		if (!scene || (flags & (DRAW_UNCULLED | DRAW_OTHER)) || !(flags & (DRAW_OPAQUE | DRAW_REST)) || scene[SCENE_HIDDEN] != 0) {
			return false;
		}
		const uintptr_t list = (uintptr_t)U32(scene, SCENE_LIST);
		const Areas::Groups g = GroupsOf(scene);
		whole = g;
		const bool opaque = (flags & DRAW_OPAQUE) != 0;
		const bool rest = (flags & DRAW_REST) != 0;
		// (what the watch on the frames counts: the meshes of the groups this call goes through)
		const uint32_t ofGroups = !Areas::Sound(g) ? 0 : (opaque ? g.g0 : 0) + (rest ? g.total - g.g0 : 0);
		FramesGame::g_draw.meshes += ofGroups;
		if (!s_on || s_settings.size <= 0 || !list || g.total < kLeast || !Areas::Sound(g) || g.total > 4000000) {
			FramesGame::g_draw.looked += ofGroups;
			return false;
		}
		SceneState& st = *StateOf(scene);
		if (++st.calls >= kChangesWindow) {
			st.calls = 0;
			st.changes = 0;
		}
		if (st.restFor > 0) {
			st.restFor--;
			FramesGame::g_draw.looked += ofGroups;
			return false;
		}
		if (st.list != list || !Same(st.groups, g) || st.copy.size() != g.total
			|| memcmp(&st.copy[0], (const void*)list, g.total * sizeof(uintptr_t)) != 0) {
			if (st.list && ++st.changes > kChangesMost) {
				Log::TypedLog(CHN_DLL, "Areas: the scene at %08X changes its list all the time (%d times in %d draws): every mesh is looked at for a while\n",
					(uint32_t)(uintptr_t)scene, st.changes, kChangesWindow);
				st.restFor = kRestCalls;
				st.list = 0;
				st.changes = 0;
				FramesGame::g_draw.looked += ofGroups;
				return false;
			}
			Make(st, scene, list, g);
		}
		// Some meshes read again, once a frame (on the opaque call)
		if (opaque) {
			const uintptr_t* meshes = (const uintptr_t*)list;
			for (uint32_t k = 0; k < kRecheck && k < g.total; k++) {
				if (st.next >= g.total) {
					st.next = 0;
				}
				Areas::Mesh m;
				ReadMesh((const uint8_t*)meshes[st.next], m);
				if (st.grouping.Recheck(st.next, m)) {
					s_moved++;
				}
				st.next++;
			}
			if (s_moved != s_movedTold && (s_moved - s_movedTold >= 16 || s_movedTold == 0)) {
				Log::TypedLog(CHN_DLL, "Areas: %u meshes have moved out of their areas so far (they are looked at every frame now)\n", s_moved);
				s_movedTold = s_moved;
			}
		}
		Areas::View v;
		ViewNow(v);
		Areas::Far rule;
		rule.on = FarDetailGame::Rule(rule.s, rule.pps);
		st.grouping.Look(v, rule, s_keep);
		if (s_out.size() < g.total) {
			s_out.resize(g.total);
		}
		const uint32_t n = Areas::Compact((const uintptr_t*)list, g, st.grouping.AreaOf(), s_keep.empty() ? 0 : &s_keep[0],
			opaque, rest, &s_out[0], shorter);
		FramesGame::g_draw.looked += n;
		// The whole list takes the near/far split away: so does the shorter one
		asked = flags;
		if (g.g0 >= kSplitMost) {
			asked &= ~(uint32_t)DRAW_SPLIT;
		}
		return true;
	}

	// In the place of the scene draw's two calls for the level (cdecl, as the scene draw)
	static void __cdecl SceneDraw(uint8_t* scene, uint32_t flags, uint32_t viewport) {
		Areas::Groups whole, shorter;
		uint32_t asked = flags;
		if (!Shorten(scene, flags, whole, shorter, asked)) {
			kSceneDraw(scene, flags, viewport);
			return;
		}
		uint32_t* fields = (uint32_t*)scene;
		const uint32_t list = fields[SCENE_LIST / 4];
		fields[SCENE_LIST / 4] = (uint32_t)(uintptr_t)&s_out[0];
		fields[SCENE_TOTAL / 4] = shorter.total;
		fields[SCENE_OPAQUE / 4] = shorter.g0;
		fields[SCENE_SEMI / 4] = shorter.g1;
		fields[SCENE_SORTED / 4] = shorter.g2n;
		kSceneDraw(scene, asked, viewport);
		fields[SCENE_LIST / 4] = list;
		fields[SCENE_TOTAL / 4] = whole.total;
		fields[SCENE_OPAQUE / 4] = whole.g0;
		fields[SCENE_SEMI / 4] = whole.g1;
		fields[SCENE_SORTED / 4] = whole.g2n;
	}

	void AtStartup(const char* configFile) {
		Read(configFile);
		s_key = (int)GetPrivateProfileIntA(RENDER_SECTION, "AreasKey", 67, configFile);
		for (size_t i = 0; i < sizeof(kExpect) / sizeof(kExpect[0]); i++) {
			if (!Game::Matches(kExpect[i])) {
				Game::Note("Areas: the game's code at %08X (%s) is not what was expected; the game looks at every mesh as it does\n",
					kExpect[i].address, kExpect[i].what);
				return;
			}
		}
		patchCall(kOpaqueCall, (void*)&SceneDraw);
		patchCall(kRestCall, (void*)&SceneDraw);
		s_installed = true;
		s_on = true;
		LogSettings("on");
	}

	void Configure(const char* configFile) {
		if (!s_installed) {
			return;
		}
		const int was = s_settings.size;
		Read(configFile);
		if (s_settings.size != was) {
			for (int i = 0; i < 4; i++) {
				s_scenes[i].list = 0;   // made again on the next frame drawn
			}
		}
		LogSettings("read again");
	}

	int ToggleKey() {
		return s_installed ? s_key : 0;
	}

	void Toggle() {
		if (!s_installed) {
			return;
		}
		FramesGame::Switching();    // (the watch on the frames tells the stretches before and after apart)
		s_on = !s_on;
		LogSettings(s_on ? "switched on" : "switched off");
	}
}
