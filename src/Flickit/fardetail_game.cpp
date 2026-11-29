// Far detail (fardetail.h) in the game: the hook in the place of the scene draw's test of each mesh.
//
// The scene draw (0x004BB970) walks every mesh of the level for every frame drawn: its flags, the sphere
// test (0x004BA220), the occluders (0x004B8F60), then "push the game's say / push the material's checksum /
// push the mesh / call 0x004BB300 / add esp, 0Ch" and the mesh is drawn when that gives back nonzero in al.
// 0x004BB300 is 469 NOPs and "mov al, [esp+0Ch] / ret": the game's say, given back (only its low byte: the
// scene draw writes a byte into a dword slot that it pushes whole). A jump at its start to MeshShown below:
// the NOPs are skipped, and a mesh the game would draw is put to the rule.
#include <windows.h>
#include <stdint.h>
#include <math.h>

#include "fardetail.h"
#include "fardetail_game.h"
#include "frames_game.h"
#include "game.h"
#include "patch.h"
#include "str.h"
#include "Logger/Logger.h"

#define RENDER_SECTION "Render"

extern int resY;        // config.cpp: the height the game draws at, in pixels

namespace FarDetailGame {
	// The mesh (the scene draw's esi)
	enum {
		MESH_CENTER = 0x04,     // the middle of its sphere (0x004BBA2F: lea edi, [esi+4])
		MESH_RADIUS = 0x10,     // its radius (0x004BBA2B: fld [esi+10h])
		MESH_CLIP = 0x34,       // the high word 0xFFFF: never clipped by distance (the game's own test, 0x004B5136)
	};

	static const float* const kView = (const float*)0x0072DE50;        // the view the scene is drawn with now
	static const float* const kProj = (const float*)0x0072DE90;        // and its projection
	static const uint8_t* const* const kSceneMove = (const uint8_t* const*)0x0074580C;   // set: the scene is moved by its +30h (0x004BA220)

	static const Game::Expect kExpect[] = {
		{ 0x004BB300, 16, { 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 },
			"the scene draw's test of each mesh (NOPs)" },
		{ 0x004BB4D0, 10, { 0x90, 0x90, 0x90, 0x90, 0x90, 0x8A, 0x44, 0x24, 0x0C, 0xC3 }, "the end of that test: the game's say given back" },
		{ 0x004BBA64, 20, { 0x8B, 0x4C, 0x24, 0x2C, 0x8B, 0x56, 0x14, 0x8B, 0x02, 0x51, 0x50, 0x56, 0xE8, 0x8B, 0xF8, 0xFF, 0xFF,
			0x83, 0xC4, 0x0C }, "the scene draw's call of it (the meshes that are not sorted)" },
		{ 0x004BBC59, 20, { 0x8B, 0x44, 0x24, 0x2C, 0x8B, 0x4E, 0x14, 0x8B, 0x11, 0x50, 0x52, 0x56, 0xE8, 0x96, 0xF6, 0xFF, 0xFF,
			0x83, 0xC4, 0x0C }, "the scene draw's second call of it" },
		{ 0x004BBD73, 20, { 0x8B, 0x46, 0x14, 0x8B, 0x54, 0x24, 0x2C, 0x8B, 0x08, 0x52, 0x51, 0x56, 0xE8, 0x7C, 0xF5, 0xFF, 0xFF,
			0x83, 0xC4, 0x0C }, "the scene draw's third call of it" },
		{ 0x004BBE98, 20, { 0x8B, 0x44, 0x24, 0x2C, 0x8B, 0x4E, 0x14, 0x8B, 0x11, 0x50, 0x52, 0x56, 0xE8, 0x57, 0xF4, 0xFF, 0xFF,
			0x83, 0xC4, 0x0C }, "the scene draw's fourth call of it" },
	};

	static FarDetail::Settings s_base;       // as the ini has them
	static FarDetail::Settings s_settings;   // as they are now: s_base, stricter while the helicopter is high up
	static double s_scale = 1.0;
	static bool s_installed = false;
	static bool s_on = false;
	static int s_key = 65;
	static bool s_toldView = false;

	static double Height() {
		return resY > 0 ? (double)resY : 1080.0;
	}

	static void Read(const char* configFile) {
		FarDetail::SetDefaults(s_base);
		s_base.pixels = (int)GetPrivateProfileIntA(RENDER_SECTION, "FarDetail", s_base.pixels, configFile);
		s_base.nearUnits = (int)GetPrivateProfileIntA(RENDER_SECTION, "FarDetailNear", s_base.nearUnits, configFile);
		s_base.farUnits = (int)GetPrivateProfileIntA(RENDER_SECTION, "DrawDistance", s_base.farUnits, configFile);
		FarDetail::Sanitize(s_base);
		s_settings = FarDetail::Stricter(s_base, s_scale);
	}

	void Describe(char* out, size_t size) {
		if (!s_installed) {
			Str::Copy(out, size, "far detail as the game draws it (the rule is not in)");
		}
		else if (!s_on) {
			Str::Copy(out, size, "far detail as the game draws it (switched off)");
		}
		else if (!FarDetail::Active(s_settings)) {
			Str::Copy(out, size, "far detail as the game draws it (FarDetail=0, no DrawDistance)");
		}
		else {
			size_t n = 0;
			if (s_settings.pixels > 0) {
				n += Str::Format(out + n, size - n, "far meshes under %d pixels left out past %d", s_settings.pixels, s_settings.nearUnits);
			}
			if (s_settings.farUnits > 0) {
				n += Str::Format(out + n, size - n, "%snothing drawn past %d", n ? ", " : "", s_settings.farUnits);
			}
			if (s_scale > 1.0) {
				n += Str::Format(out + n, size - n, " (%.2f times as strict: the helicopter is high up)", s_scale);
			}
		}
	}

	static void LogSettings(const char* how) {
		char text[160];
		Describe(text, sizeof(text));
		Log::TypedLog(CHN_DLL, "FarDetail: %s: %s (key %d switches it; [Render] FarDetail, FarDetailNear, DrawDistance)\n", how, text, s_key);
	}

	// Once, when the rule first meets a view: how far a mesh of a few sizes is drawn, for the log
	static void TellView(double pixelsPerSlope) {
		s_toldView = true;
		const double fov = 2.0 * atan(1.0 / (double)kProj[5]) * 180.0 / 3.14159265358979;
		if (s_settings.pixels > 0) {
			Log::TypedLog(CHN_DLL, "FarDetail: with the view the level is drawn with (%.0f pixels high, %.0f degrees from top to bottom), a mesh of radius 25 is last drawn %.0f away, 100 %.0f, 400 %.0f, 1500 %.0f\n",
				Height(), fov, FarDetail::LastDrawnAt(25.0, pixelsPerSlope, s_settings), FarDetail::LastDrawnAt(100.0, pixelsPerSlope, s_settings),
				FarDetail::LastDrawnAt(400.0, pixelsPerSlope, s_settings), FarDetail::LastDrawnAt(1500.0, pixelsPerSlope, s_settings));
		}
	}

	// In the place of 0x004BB300 (cdecl): the mesh, its material's checksum, the game's say in the low byte
	static bool __cdecl MeshShown(const uint8_t* mesh, uint32_t material, uint32_t visible) {
		(void)material;
		if ((visible & 0xFF) == 0) {
			return false;
		}
		if (!s_on || !mesh) {
			return true;
		}
		if ((*(const uint32_t*)(mesh + MESH_CLIP) & 0xFFFF0000u) == 0xFFFF0000u) {
			return true;
		}
		const float* middle = (const float*)(mesh + MESH_CENTER);
		float c[3] = { middle[0], middle[1], middle[2] };
		const uint8_t* moved = *kSceneMove;
		if (moved) {
			const float* by = (const float*)(moved + 0x30);
			c[0] += by[0];
			c[1] += by[1];
			c[2] += by[2];
		}
		const double pixelsPerSlope = FarDetail::PixelsPerSlope(kProj, Height());
		if (!s_toldView && pixelsPerSlope > 0.0) {
			TellView(pixelsPerSlope);
		}
		if (FarDetail::Shown(c, *(const float*)(mesh + MESH_RADIUS), kView, pixelsPerSlope, s_settings)) {
			return true;
		}
		FramesGame::g_draw.leftOut++;
		return false;
	}

	void AtStartup(const char* configFile) {
		Read(configFile);
		s_key = (int)GetPrivateProfileIntA(RENDER_SECTION, "FarDetailKey", 65, configFile);
		for (size_t i = 0; i < sizeof(kExpect) / sizeof(kExpect[0]); i++) {
			if (!Game::Matches(kExpect[i])) {
				Game::Note("FarDetail: the game's code at %08X (%s) is not what was expected; far detail is drawn as the game does\n",
					kExpect[i].address, kExpect[i].what);
				return;
			}
		}
		patchJump((void*)0x004BB300, (void*)&MeshShown);
		s_installed = true;
		s_on = true;
		LogSettings("on");
	}

	void Configure(const char* configFile) {
		if (!s_installed) {
			return;
		}
		Read(configFile);
		s_toldView = false;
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

	bool On() {
		return s_installed && s_on && FarDetail::Active(s_settings);
	}

	void SetScale(float k) {
		double scale = k > 1.0f ? (double)k : 1.0;
		scale = floor(scale * 20.0 + 0.5) / 20.0;     // in steps of 0.05, so that it changes now and then, not every frame
		if (scale == s_scale) {
			return;
		}
		s_scale = scale;
		s_settings = FarDetail::Stricter(s_base, s_scale);
	}

	bool Rule(FarDetail::Settings& out, double& pixelsPerSlope) {
		out = s_settings;
		pixelsPerSlope = 0.0;
		if (!On()) {
			return false;
		}
		pixelsPerSlope = FarDetail::PixelsPerSlope(kProj, Height());
		return pixelsPerSlope > 0.0;
	}
}
