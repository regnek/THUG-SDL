#pragma once
#include <stdint.h>

// Far detail: which of the level's meshes are drawn far away (fardetail_game.cpp puts the rule in the game).
//
// The game draws every mesh of the level that its sphere test finds in the view (0x004BA220: the near plane
// and the four sides, no far plane), however far away; THUG-SDL moved the far plane out to 96000 for Hawaii's
// backdrop. One level that was fine. In the joined world a look down a street toward the other districts
// puts thousands of meshes in the view that are a few pixels on screen, and each costs the processor as much
// as one up close: the game's own work for it, Direct3D's and the driver's (in Kevin's notes of 2026-11-28,
// 3000 to 7000 a frame in the slow places against 600 where it ran smooth).
//
// The rule: a mesh whose nearest point is within `nearUnits` of the camera is drawn; past that, it is drawn
// when its radius covers `pixels` pixels of the screen or more (big buildings far off stay, a bench or a sign
// goes); past `farUnits`, when that is set, nothing is. A mesh that the level marks as never clipped by
// distance (the game's own mark for its distance clipping) is drawn whatever this says.
namespace FarDetail {
	struct Settings {
		int pixels;         // a mesh past nearUnits smaller than this on screen (its radius, in pixels) is not drawn; 0: all are
		int nearUnits;      // within this every mesh is drawn
		int farUnits;       // past this nothing of the level is drawn; 0: no limit
	};

	inline void SetDefaults(Settings& s) {
		s.pixels = 8;
		s.nearUnits = 8000;
		s.farUnits = 0;
	}

	inline int ClampInt(int v, int lo, int hi) {
		return v < lo ? lo : (v > hi ? hi : v);
	}

	inline void Sanitize(Settings& s) {
		s.pixels = ClampInt(s.pixels, 0, 200);
		s.nearUnits = ClampInt(s.nearUnits, 0, 1000000);
		s.farUnits = ClampInt(s.farUnits, 0, 1000000);
	}

	// The settings made stricter by k (1 or more: the helicopter high up, heli_game.h): a mesh has to be k times as
	// big on screen, and only within nearUnits / k is every mesh drawn. 1 (or less, or not a number): as they are.
	inline Settings Stricter(const Settings& s, double k) {
		if (!(k > 1.0)) {
			return s;
		}
		k = k > 8.0 ? 8.0 : k;
		Settings out = s;
		if (s.pixels > 0) {
			out.pixels = ClampInt((int)(s.pixels * k + 0.5), 1, 200);
		}
		out.nearUnits = ClampInt((int)(s.nearUnits / k + 0.5), 0, 1000000);
		return out;
	}

	// Whether the rule leaves anything out at all
	inline bool Active(const Settings& s) {
		return s.pixels > 0 || s.farUnits > 0;
	}

	// How many pixels of the screen a radius makes at a distance of one, from the projection (Direct3D's way:
	// row vectors, [1][1] the height's scale) and the screen's height in pixels; 0 when the projection is not a
	// perspective one or the numbers are not numbers (then the rule leaves nothing out)
	inline double PixelsPerSlope(const float proj[16], double height) {
		const double scale = proj[5];
		if (!(proj[15] == 0.0f) || !(scale > 0.0) || !(scale < 1.0e6) || !(height > 0.0)) {
			return 0.0;
		}
		return 0.5 * height * scale;
	}

	// Whether a mesh (the middle of its sphere in the world and its radius) is drawn, with the view's matrix
	// (world to camera: Direct3D's way, the translation in the last row) and PixelsPerSlope. Not numbers, a
	// view that is not a perspective one: drawn, as the game would.
	inline bool Shown(const float c[3], float r, const float view[16], double pixelsPerSlope, const Settings& s) {
		if (!(pixelsPerSlope > 0.0) || !Active(s)) {
			return true;
		}
		const double x = (double)c[0] * view[0] + (double)c[1] * view[4] + (double)c[2] * view[8] + view[12];
		const double y = (double)c[0] * view[1] + (double)c[1] * view[5] + (double)c[2] * view[9] + view[13];
		const double z = (double)c[0] * view[2] + (double)c[1] * view[6] + (double)c[2] * view[10] + view[14];
		const double d2 = x * x + y * y + z * z;
		const double radius = r;
		if (!(d2 < 1.0e30) || !(radius >= 0.0) || !(radius < 1.0e15)) {
			return true;
		}
		if (s.farUnits > 0) {
			const double farReach = (double)s.farUnits + radius;
			if (d2 > farReach * farReach) {
				return false;
			}
		}
		if (s.pixels <= 0) {
			return true;
		}
		const double nearReach = (double)s.nearUnits + radius;
		if (d2 <= nearReach * nearReach) {
			return true;
		}
		// radius / distance * pixelsPerSlope >= pixels, without the root
		const double size = radius * pixelsPerSlope;
		return size * size >= (double)s.pixels * (double)s.pixels * d2;
	}

	// The distance in units at which a mesh of a radius stops being drawn (past nearUnits), for the log; 0 when
	// the rule leaves no mesh out by its size
	inline double LastDrawnAt(double radius, double pixelsPerSlope, const Settings& s) {
		if (s.pixels <= 0 || !(pixelsPerSlope > 0.0)) {
			return 0.0;
		}
		const double bySize = radius * pixelsPerSlope / s.pixels;
		const double nearReach = (double)s.nearUnits + radius;
		double at = bySize > nearReach ? bySize : nearReach;
		if (s.farUnits > 0 && at > (double)s.farUnits + radius) {
			at = (double)s.farUnits + radius;
		}
		return at;
	}
}
