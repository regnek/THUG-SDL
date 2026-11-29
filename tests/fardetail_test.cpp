// Tests for fardetail.h: the settings, the projection's scale, which meshes the rule draws, and the
// distances it tells the log.
// g++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined -I src/Flickit tests/fardetail_test.cpp -o fardetail_test

#include "fardetail.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

static int s_checks = 0;
static int s_failed = 0;

static void Check(bool ok, const char* what) {
	s_checks++;
	if (!ok) {
		s_failed++;
		std::printf("FAILED: %s\n", what);
	}
}

// A projection like the game's: a vertical field of view, Direct3D's left-handed perspective
static void Perspective(float m[16], double fovDegrees, double aspect) {
	std::memset(m, 0, 16 * sizeof(float));
	const double y = 1.0 / std::tan(fovDegrees * 3.14159265358979 / 360.0);
	m[0] = (float)(y / aspect);
	m[5] = (float)y;
	m[10] = 96000.0f / (96000.0f - 2.0f);
	m[11] = 1.0f;
	m[14] = -2.0f * m[10];
}

// The view of a camera at eye, turned about the upright axis by yaw (0: looking along +z) and tipped down by
// pitch: world to camera, row vectors
static void ViewOf(float m[16], const double eye[3], double yaw, double pitch = 0.0) {
	const double c = std::cos(yaw), s = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
	// the camera's axes in the world (the view's columns): right, up, forward
	const double right[3] = { c, 0.0, -s };
	const double fwd[3] = { s * cp, -sp, c * cp };
	const double up[3] = { fwd[1] * right[2] - fwd[2] * right[1], fwd[2] * right[0] - fwd[0] * right[2], fwd[0] * right[1] - fwd[1] * right[0] };
	std::memset(m, 0, 16 * sizeof(float));
	for (int i = 0; i < 3; i++) {
		m[i * 4 + 0] = (float)right[i];
		m[i * 4 + 1] = (float)up[i];
		m[i * 4 + 2] = (float)fwd[i];
	}
	m[12] = (float)-(eye[0] * right[0] + eye[1] * right[1] + eye[2] * right[2]);
	m[13] = (float)-(eye[0] * up[0] + eye[1] * up[1] + eye[2] * up[2]);
	m[14] = (float)-(eye[0] * fwd[0] + eye[1] * fwd[1] + eye[2] * fwd[2]);
	m[15] = 1.0f;
}

static void TestSettings() {
	FarDetail::Settings s;
	FarDetail::SetDefaults(s);
	Check(s.pixels == 8 && s.nearUnits == 8000 && s.farUnits == 0 && FarDetail::Active(s), "settings: the defaults leave the small far meshes out");
	s.pixels = -3;
	s.nearUnits = -1;
	s.farUnits = 5000000;
	FarDetail::Sanitize(s);
	Check(s.pixels == 0 && s.nearUnits == 0 && s.farUnits == 1000000, "settings: kept within their ranges");
	s.pixels = 900;
	FarDetail::Sanitize(s);
	Check(s.pixels == 200, "settings: pixels at most 200");
	s.pixels = 0;
	s.farUnits = 0;
	Check(!FarDetail::Active(s), "settings: 0 and no draw distance: nothing left out");
	s.farUnits = 30000;
	Check(FarDetail::Active(s), "settings: a draw distance alone leaves meshes out");
}

static void TestScale() {
	float p[16];
	Perspective(p, 57.2, 1.6);
	const double pps = FarDetail::PixelsPerSlope(p, 1920.0);
	Check(std::fabs(pps - 960.0 * p[5]) < 1e-6 && pps > 1750.0 && pps < 1770.0, "scale: half the height times the projection's [1][1]");
	float ortho[16];
	std::memset(ortho, 0, sizeof(ortho));
	ortho[0] = ortho[5] = 0.001f;
	ortho[10] = 0.0001f;
	ortho[15] = 1.0f;
	Check(FarDetail::PixelsPerSlope(ortho, 1920.0) == 0.0, "scale: no perspective, no rule");
	float bad[16];
	std::memcpy(bad, p, sizeof(bad));
	bad[5] = std::numeric_limits<float>::quiet_NaN();
	Check(FarDetail::PixelsPerSlope(bad, 1920.0) == 0.0, "scale: not a number, no rule");
	bad[5] = -1.0f;
	Check(FarDetail::PixelsPerSlope(bad, 1920.0) == 0.0, "scale: upside down, no rule");
	Check(FarDetail::PixelsPerSlope(p, 0.0) == 0.0, "scale: no height, no rule");
}

static void TestShown() {
	FarDetail::Settings s;
	FarDetail::SetDefaults(s);
	float p[16], v[16];
	Perspective(p, 57.2, 1.6);
	const double pps = FarDetail::PixelsPerSlope(p, 1920.0);
	const double eye[3] = { 20000.0, 100.0, 10000.0 };
	ViewOf(v, eye, 0.0);
	// straight ahead along +z from the eye
	auto at = [&](double ahead, double r) {
		const float c[3] = { (float)eye[0], (float)eye[1], (float)(eye[2] + ahead) };
		return FarDetail::Shown(c, (float)r, v, pps, s);
	};
	Check(at(5000.0, 1.0), "shown: a tiny mesh within the near distance");
	Check(25.0 * pps / 8.0 < 8000.0 && at(8000.0 + 24.0, 25.0) && !at(8000.0 + 26.0, 25.0), "shown: a bench is drawn to the near distance (its nearest point) and no further");
	const double last100 = 100.0 * pps / 8.0;     // about 22000
	Check(last100 > 21800.0 && last100 < 22200.0, "shown: a mesh of radius 100 reaches 8 pixels at about 22000");
	Check(at(last100 - 10.0, 100.0) && !at(last100 + 10.0, 100.0), "shown: radius 100 is drawn up to there, not past it");
	Check(at(85000.0, 1500.0), "shown: a big building at the far end of the world");
	Check(at(85000.0, 400.0) && !at(90000.0, 400.0), "shown: a house at 85000 is 8 pixels, at 90000 it is not");
	Check(at(60000.0, 50000.0), "shown: a mesh bigger than the near distance far out");
	// the same distance in any direction: the camera turned, the mesh beside it or behind it
	ViewOf(v, eye, 1.1);
	{
		const float side[3] = { (float)(eye[0] + 23000.0), (float)eye[1], (float)eye[2] };
		const float back[3] = { (float)eye[0], (float)eye[1], (float)(eye[2] - 21000.0) };
		Check(!FarDetail::Shown(side, 100.0f, v, pps, s) && FarDetail::Shown(back, 100.0f, v, pps, s), "shown: by the distance, whichever way the camera looks");
	}
	// a camera turned and tipped down: the distance is the same in the camera's terms, up, across or along
	ViewOf(v, eye, 0.7, 0.35);
	{
		// (radius 100 is drawn to about 22000: these are just inside it and just past it)
		const double in = last100 - 100.0, out = last100 + 100.0;
		const float above[3] = { (float)eye[0], (float)(eye[1] + in), (float)eye[2] };
		const float higher[3] = { (float)eye[0], (float)(eye[1] + out), (float)eye[2] };
		const double k = in / std::sqrt(3.0), l = out / std::sqrt(3.0);
		const float slant[3] = { (float)(eye[0] + k), (float)(eye[1] - k), (float)(eye[2] + k) };
		const float slantFar[3] = { (float)(eye[0] - l), (float)(eye[1] + l), (float)(eye[2] - l) };
		Check(FarDetail::Shown(above, 100.0f, v, pps, s) && !FarDetail::Shown(higher, 100.0f, v, pps, s), "shown: straight up, by the distance");
		Check(FarDetail::Shown(slant, 100.0f, v, pps, s) && !FarDetail::Shown(slantFar, 100.0f, v, pps, s), "shown: on a slant, by the distance");
	}
	ViewOf(v, eye, 0.0);
	// FarDetail=0: everything, the game's way
	s.pixels = 0;
	Check(at(80000.0, 1.0), "shown: pixels 0, a tiny mesh far off");
	// a draw distance: nothing past it, big or small
	s.farUnits = 30000;
	Check(at(30000.0, 1.0) && at(30500.0, 600.0) && !at(30002.0, 1.0) && !at(40000.0, 1500.0), "shown: the draw distance, by the mesh's nearest point");
	s.pixels = 8;
	Check(!at(29000.0, 25.0) && at(25000.0, 400.0) && !at(31000.0, 400.0), "shown: the draw distance and the size together");
	s.farUnits = 0;
	// what the game's say is not: numbers that are not numbers, no perspective
	{
		const float nan = std::numeric_limits<float>::quiet_NaN();
		const float c[3] = { nan, 0.0f, 0.0f };
		const float far[3] = { (float)eye[0], (float)eye[1], (float)(eye[2] + 50000.0) };
		Check(FarDetail::Shown(c, 1.0f, v, pps, s), "shown: a middle that is not a number is drawn");
		Check(FarDetail::Shown(far, nan, v, pps, s) && FarDetail::Shown(far, -1.0f, v, pps, s), "shown: a radius that is not one is drawn");
		Check(FarDetail::Shown(far, 1.0f, v, 0.0, s), "shown: no perspective, drawn");
		const float huge[3] = { 3.0e30f, 0.0f, 0.0f };
		Check(FarDetail::Shown(huge, 1.0f, v, pps, s), "shown: out past what a distance is, drawn");
	}
}

static void TestLastDrawnAt() {
	FarDetail::Settings s;
	FarDetail::SetDefaults(s);
	const double pps = 1760.0;
	Check(FarDetail::LastDrawnAt(25.0, pps, s) == 8025.0, "last drawn: a bench at the near distance");
	Check(FarDetail::LastDrawnAt(100.0, pps, s) == 22000.0, "last drawn: radius 100 at 22000");
	s.farUnits = 15000;
	Check(FarDetail::LastDrawnAt(100.0, pps, s) == 15100.0, "last drawn: the draw distance first");
	s.pixels = 0;
	Check(FarDetail::LastDrawnAt(100.0, pps, s) == 0.0, "last drawn: nothing left out by its size");
}

static void TestStricter() {
	FarDetail::Settings s;
	FarDetail::SetDefaults(s);
	s.pixels = 16;
	FarDetail::Settings t = FarDetail::Stricter(s, 1.0);
	Check(t.pixels == 16 && t.nearUnits == 8000 && t.farUnits == 0, "stricter by 1: as it was");
	t = FarDetail::Stricter(s, 2.0);
	Check(t.pixels == 32 && t.nearUnits == 4000 && t.farUnits == 0, "stricter by 2: twice the pixels, half the near distance");
	t = FarDetail::Stricter(s, 1.5);
	Check(t.pixels == 24 && t.nearUnits == 5333, "stricter by 1.5");
	t = FarDetail::Stricter(s, 100.0);
	Check(t.pixels == 128 && t.nearUnits == 1000, "stricter by a lot: held to 8");
	t = FarDetail::Stricter(s, 0.5);
	Check(t.pixels == 16 && t.nearUnits == 8000, "less than 1: as it was");
	s.pixels = 0;
	t = FarDetail::Stricter(s, 2.0);
	Check(t.pixels == 0 && !FarDetail::Active(t), "no pixels set: none, whatever the height");
	const double nan = std::numeric_limits<double>::quiet_NaN();
	s.pixels = 16;
	t = FarDetail::Stricter(s, nan);
	Check(t.pixels == 16 && t.nearUnits == 8000, "not a number: as it was");
}

int main() {
	TestSettings();
	TestScale();
	TestShown();
	TestLastDrawnAt();
	TestStricter();
	std::printf("%d checks, %d failed\n", s_checks, s_failed);
	return s_failed ? 1 : 0;
}
