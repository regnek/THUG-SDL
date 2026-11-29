// Tests for areas.h: the settings, the view's stretch, that an area is only ever left out when the game's
// own test (or far detail) would leave out every mesh of it, the shorter list in the game's order and
// groups, and meshes that move.
// g++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined -I src/Flickit tests/areas_test.cpp -o areas_test

#include "areas.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

static int s_checks = 0;
static int s_failed = 0;

static void Check(bool ok, const char* what) {
	s_checks++;
	if (!ok) {
		s_failed++;
		if (s_failed < 40) {
			std::printf("FAILED: %s\n", what);
		}
	}
}

// A small random number source of its own, the same on every machine
struct Rand {
	uint64_t s;
	explicit Rand(uint64_t seed) : s(seed * 6364136223846793005ULL + 1442695040888963407ULL) {}
	uint32_t Next() {
		s = s * 6364136223846793005ULL + 1442695040888963407ULL;
		return (uint32_t)(s >> 33);
	}
	double Unit() {
		return Next() / 2147483648.0;
	}
	double Range(double lo, double hi) {
		return lo + (hi - lo) * Unit();
	}
};

static const double kPi = 3.14159265358979;

// The view of a camera at eye, turned about the upright axis by yaw and tipped by pitch, the game's way:
// world to camera, row vectors, the camera looking down its -z (the sphere test keeps -z + r >= near)
static void ViewOf(float m[16], const double eye[3], double yaw, double pitch) {
	const double c = std::cos(yaw), s = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
	const double right[3] = { c, 0.0, -s };
	const double fwd[3] = { s * cp, -sp, c * cp };
	// up = forward x right: x right, y up, z back (the camera looks down its -z)
	const double up[3] = { fwd[1] * right[2] - fwd[2] * right[1], fwd[2] * right[0] - fwd[0] * right[2], fwd[0] * right[1] - fwd[1] * right[0] };
	std::memset(m, 0, 16 * sizeof(float));
	for (int i = 0; i < 3; i++) {
		m[i * 4 + 0] = (float)right[i];
		m[i * 4 + 1] = (float)up[i];
		m[i * 4 + 2] = (float)-fwd[i];
	}
	m[12] = (float)-(eye[0] * right[0] + eye[1] * right[1] + eye[2] * right[2]);
	m[13] = (float)-(eye[0] * up[0] + eye[1] * up[1] + eye[2] * up[2]);
	m[14] = (float)(eye[0] * fwd[0] + eye[1] * fwd[1] + eye[2] * fwd[2]);
	m[15] = 1.0f;
}

// The game's numbers for the sides, from the fields of view (a: sin, b: cos of half the angle across)
static void Sides(Areas::View& v, double vfovDegrees, double aspect, double scale) {
	const double ty = std::tan(vfovDegrees * kPi / 360.0);
	const double hx = std::atan(ty * aspect), hy = std::atan(ty);
	v.ax = std::sin(hx) * scale;
	v.bx = std::cos(hx) * scale;
	v.ay = std::sin(hy) * scale;
	v.by = std::cos(hy) * scale;
	v.nearPlane = 2.0;
}

static void ToView(Areas::View& v, const float m[16]) {
	for (int i = 0; i < 16; i++) {
		v.m[i] = m[i];
	}
}

static bool Near(double a, double b, double eps) {
	return std::fabs(a - b) <= eps;
}

static void TestSettings() {
	Areas::Settings s;
	Areas::SetDefaults(s);
	Check(s.size == 2000, "settings: areas of 2000 units");
	Areas::Sanitize(s);
	Check(s.size == 2000, "settings: the default stays");
	s.size = 0;
	Areas::Sanitize(s);
	Check(s.size == 0, "settings: 0 is off");
	s.size = -5;
	Areas::Sanitize(s);
	Check(s.size == 0, "settings: below 0 is off");
	s.size = 10;
	Areas::Sanitize(s);
	Check(s.size == 250, "settings: not smaller than 250");
	s.size = 99999999;
	Areas::Sanitize(s);
	Check(s.size == 100000, "settings: not larger than 100000");
}

static void TestStretch() {
	float m[16];
	const double eye[3] = { 100.0, 20.0, -300.0 };
	ViewOf(m, eye, 0.7, -0.2);
	Areas::View v;
	std::memset(&v, 0, sizeof(v));
	ToView(v, m);
	const double s = Areas::Stretch(v.m);
	Check(s >= 1.0 && s < 1.0 + 1e-3, "stretch: a camera's view stretches nothing");
	// twice as large every way
	Areas::View big = v;
	for (int i = 0; i < 12; i++) {
		if (i % 4 != 3) big.m[i] *= 2.0;
	}
	const double s2 = Areas::Stretch(big.m);
	Check(s2 >= 2.0 && s2 < 2.0 + 1e-3, "stretch: twice as large, twice the stretch");
	// stretched one way more than another, and skewed: never less than what it does to a distance
	Rand r(7);
	for (int t = 0; t < 200; t++) {
		Areas::View odd;
		std::memset(&odd, 0, sizeof(odd));
		for (int i = 0; i < 12; i++) {
			odd.m[i] = (i % 4 == 3) ? 0.0 : r.Range(-3.0, 3.0);
		}
		odd.m[15] = 1.0;
		const double st = Areas::Stretch(odd.m);
		bool ok = true;
		for (int k = 0; k < 50; k++) {
			const double a[3] = { r.Range(-1, 1), r.Range(-1, 1), r.Range(-1, 1) };
			const double zero[3] = { 0.0, 0.0, 0.0 };
			double qa[3], q0[3];
			Areas::Into(odd, a, qa);
			Areas::Into(odd, zero, q0);
			const double moved = std::sqrt((qa[0] - q0[0]) * (qa[0] - q0[0]) + (qa[1] - q0[1]) * (qa[1] - q0[1]) + (qa[2] - q0[2]) * (qa[2] - q0[2]));
			const double len = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
			if (moved > st * len * (1.0 + 1e-9) + 1e-12) ok = false;
		}
		Check(ok, "stretch: any view moves a point no farther than its stretch says");
	}
	Areas::View nan = v;
	nan.m[5] = std::numeric_limits<double>::quiet_NaN();
	Check(Areas::Stretch(nan.m) >= 1.0e12, "stretch: not a number is as much as can be");
}

// A world like the joined one: districts of meshes, mostly small, some large, a few huge
static void MakeWorld(std::vector<Areas::Mesh>& out, Rand& r, int count) {
	out.resize(count);
	for (int i = 0; i < count; i++) {
		Areas::Mesh& m = out[i];
		// districts
		const int d = r.Next() % 6;
		const double cx = -8000.0 + d * 12000.0, cz = (d % 2) ? -6000.0 : 8000.0;
		m.c[0] = (float)(cx + r.Range(-9000.0, 9000.0));
		m.c[1] = (float)(r.Range(-600.0, 400.0) - (d == 3 ? r.Range(0.0, 4800.0) : 0.0));
		m.c[2] = (float)(cz + r.Range(-9000.0, 9000.0));
		const double u = r.Unit();
		m.r = (float)(u < 0.7 ? r.Range(5.0, 200.0) : u < 0.95 ? r.Range(200.0, 1200.0) : u < 0.99 ? r.Range(1200.0, 3000.0) : r.Range(3000.0, 9000.0));
		m.always = (r.Next() % 200) == 0;
		m.exempt = (r.Next() % 150) == 0;
	}
}

struct Look {
	Areas::View v;
	float m[16];
	Areas::Far rule;
};

static void MakeLook(Look& l, Rand& r, bool odd) {
	std::memset(&l, 0, sizeof(l));
	const double eye[3] = { r.Range(-18000.0, 60000.0), r.Range(-5000.0, 1500.0), r.Range(-16000.0, 18000.0) };
	ViewOf(l.m, eye, r.Range(0.0, 2.0 * kPi), r.Range(-0.6, 0.4));
	if (odd && (r.Next() % 3) == 0) {
		// a view that stretches (the game's never does): the test must allow for it all the same
		const double k = r.Range(0.6, 1.8);
		for (int i = 0; i < 12; i++) {
			if (i % 4 != 3) l.m[i] = (float)(l.m[i] * k);
		}
	}
	ToView(l.v, l.m);
	Sides(l.v, r.Range(40.0, 90.0), r.Range(1.0, 2.4), odd && (r.Next() % 3) == 0 ? r.Range(0.5, 2.0) : 1.0);
	if ((r.Next() % 4) == 0) {
		l.v.move[0] = r.Range(-3000.0, 3000.0);
		l.v.move[1] = r.Range(-200.0, 200.0);
		l.v.move[2] = r.Range(-3000.0, 3000.0);
	}
	l.rule.on = (r.Next() % 3) != 0;
	FarDetail::SetDefaults(l.rule.s);
	const int pick = r.Next() % 4;
	l.rule.s.pixels = pick == 0 ? 16 : pick == 1 ? 0 : 8;
	l.rule.s.farUnits = (r.Next() % 3) == 0 ? (int)r.Range(5000.0, 40000.0) : 0;
	l.rule.s.nearUnits = (r.Next() % 4) == 0 ? (int)r.Range(0.0, 20000.0) : 8000;
	l.rule.pps = 0.5 * 1920.0 / std::tan(62.0 * kPi / 360.0);
}

// What the game draws of a mesh: its sphere test, then far detail (the move added, as MeshShown does)
static bool Drawn(const Areas::Mesh& m, const Look& l) {
	if (!Areas::GameSees(m.c, m.r, l.v)) {
		return false;
	}
	if (!l.rule.on || m.exempt) {
		return true;
	}
	const float c[3] = { (float)(m.c[0] + l.v.move[0]), (float)(m.c[1] + l.v.move[1]), (float)(m.c[2] + l.v.move[2]) };
	return FarDetail::Shown(c, m.r, l.m, l.rule.pps, l.rule.s);
}

static void TestNeverAMeshInView() {
	Rand r(2026);
	std::vector<Areas::Mesh> world;
	MakeWorld(world, r, 24000);
	const int sizes[3] = { 1000, 2000, 4000 };
	for (int si = 0; si < 3; si++) {
		Areas::Grouping g;
		g.Build(&world[0], (uint32_t)world.size(), sizes[si]);
		Check(g.Count() == world.size(), "areas: every mesh has its place");
		Check(g.AreaCount() > 20, "areas: the world is in many areas");
		// the meshes in none: those the game may move and those bigger than an area
		uint32_t none = 0;
		for (size_t i = 0; i < world.size(); i++) {
			const bool expected = world[i].always || world[i].r > sizes[si];
			const bool inNone = g.AreaOf()[i] == Areas::ALWAYS;
			if (expected != inNone) none = 1;
		}
		Check(none == 0, "areas: in none exactly those the game may move and those bigger than an area");
		// each area's sphere holds each of its meshes whole
		bool holds = true;
		for (size_t i = 0; i < world.size(); i++) {
			const uint32_t a = g.AreaOf()[i];
			if (a == Areas::ALWAYS) continue;
			const Areas::Area& ar = g.AreaAt(a);
			const double dx = world[i].c[0] - ar.mid[0], dy = world[i].c[1] - ar.mid[1], dz = world[i].c[2] - ar.mid[2];
			const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
			if (d > ar.spread + 1e-9 || d + world[i].r > ar.sphere + 1e-9 || world[i].r > ar.rmax || (world[i].exempt && !ar.exempt)) holds = false;
		}
		Check(holds, "areas: each area's sphere holds its meshes, its largest and its exempt ones");
		// and its middle is the middle of the box round its meshes' middles
		{
			std::vector<double> lo(g.AreaCount() * 3, 1e300), hi(g.AreaCount() * 3, -1e300);
			for (size_t i = 0; i < world.size(); i++) {
				const uint32_t a = g.AreaOf()[i];
				if (a == Areas::ALWAYS) continue;
				for (int k = 0; k < 3; k++) {
					if (world[i].c[k] < lo[a * 3 + k]) lo[a * 3 + k] = world[i].c[k];
					if (world[i].c[k] > hi[a * 3 + k]) hi[a * 3 + k] = world[i].c[k];
				}
			}
			bool middle = true;
			for (uint32_t a = 0; a < g.AreaCount(); a++) {
				double diag = 0.0;
				for (int k = 0; k < 3; k++) {
					diag += (hi[a * 3 + k] - lo[a * 3 + k]) * (hi[a * 3 + k] - lo[a * 3 + k]);
					if (!Near(g.AreaAt(a).mid[k], 0.5 * (lo[a * 3 + k] + hi[a * 3 + k]), 1e-6)) middle = false;
				}
				if (g.AreaAt(a).spread > 0.5 * std::sqrt(diag) + 1e-6) middle = false;
			}
			Check(middle, "areas: each area's middle is its box's, and no middle farther from it than half the box");
		}
		long long listed = 0, drawn = 0, missed = 0;
		std::vector<uint8_t> keep;
		for (int t = 0; t < 400; t++) {
			Look l;
			MakeLook(l, r, true);
			const uint32_t kept = g.Look(l.v, l.rule, keep);
			uint32_t count = 0;
			for (size_t i = 0; i < world.size(); i++) {
				const uint32_t a = g.AreaOf()[i];
				const bool handed = a == Areas::ALWAYS || keep[a];
				count += handed ? 1 : 0;
				if (Drawn(world[i], l)) {
					drawn++;
					if (!handed) missed++;
				}
			}
			listed += count;
			Check(count == kept, "areas: Look counts the meshes it hands over");
		}
		Check(missed == 0, "areas: no mesh the game would draw is left out");
		if (missed) std::printf("  size %d: %lld of %lld drawn meshes left out\n", sizes[si], missed, drawn);
		const double share = (double)listed / (400.0 * world.size());
		std::printf("  areas of %d: %.0f%% of the meshes handed over a view, %.0f%% drawn\n", sizes[si], 100.0 * share, 100.0 * drawn / (400.0 * world.size()));
		Check(share < 0.75, "areas: most views hand over far fewer meshes than there are");
	}
}

// Views from the ground, as the game's camera is: the share handed over should be small
static void TestTheGroundView() {
	Rand r(11);
	std::vector<Areas::Mesh> world;
	MakeWorld(world, r, 24000);
	Areas::Grouping g;
	g.Build(&world[0], (uint32_t)world.size(), 2000);
	std::vector<uint8_t> keep;
	long long listed = 0, missed = 0;
	for (int t = 0; t < 300; t++) {
		Look l;
		std::memset(&l, 0, sizeof(l));
		const Areas::Mesh& at = world[r.Next() % world.size()];
		const double eye[3] = { at.c[0], at.c[1] + 150.0, at.c[2] };
		ViewOf(l.m, eye, r.Range(0.0, 2.0 * kPi), -0.17);
		ToView(l.v, l.m);
		Sides(l.v, 62.0, 1.6, 1.0);
		l.rule.on = true;
		FarDetail::SetDefaults(l.rule.s);
		l.rule.pps = 0.5 * 1920.0 / std::tan(62.0 * kPi / 360.0);
		listed += g.Look(l.v, l.rule, keep);
		for (size_t i = 0; i < world.size(); i++) {
			const uint32_t a = g.AreaOf()[i];
			if (Drawn(world[i], l) && !(a == Areas::ALWAYS || keep[a])) missed++;
		}
	}
	Check(missed == 0, "ground views: no mesh the game would draw is left out");
	const double share = (double)listed / (300.0 * world.size());
	std::printf("  views from the ground: %.0f%% of the meshes handed over\n", 100.0 * share);
	Check(share < 0.5, "ground views: under half of the meshes handed over");
}

static void TestHiddenEdges() {
	Areas::Area a;
	std::memset(&a, 0, sizeof(a));
	a.mid[2] = -5000.0;
	a.spread = 100.0;
	a.rmax = 50.0;
	a.sphere = 150.0;
	a.count = 3;
	Look l;
	std::memset(&l, 0, sizeof(l));
	const double eye[3] = { 0.0, 0.0, 0.0 };
	ViewOf(l.m, eye, kPi, 0.0);         // looking along -z of the world
	ToView(l.v, l.m);
	Sides(l.v, 60.0, 1.6, 1.0);
	Check(!Areas::Hidden(a, l.v, 1.0, l.rule), "hidden: an area straight ahead is not");
	ViewOf(l.m, eye, 0.0, 0.0);         // turned round
	ToView(l.v, l.m);
	Check(Areas::Hidden(a, l.v, 1.0, l.rule), "hidden: an area straight behind is");
	// right at the near plane: its sphere reaches over it, so not
	Areas::Area close = a;
	close.mid[2] = 140.0;
	Check(!Areas::Hidden(close, l.v, 1.0, l.rule), "hidden: a sphere over the near plane is not");
	// empty (looking at it)
	{
		Look ahead = l;
		ViewOf(ahead.m, eye, kPi, 0.0);
		ToView(ahead.v, ahead.m);
		Areas::Area empty = a;
		empty.count = 0;
		Check(!Areas::Hidden(a, ahead.v, 1.0, ahead.rule) && Areas::Hidden(empty, ahead.v, 1.0, ahead.rule),
			"hidden: an area with nothing left in it is, even in view");
	}
	// each of the four sides on its own: an area just past it is hidden, one just inside is not, and one
	// past it by less than the margin is not
	{
		Look ahead = l;
		ViewOf(ahead.m, eye, kPi, 0.0);     // the camera's -z is the world's -z, its x the world's -x
		ToView(ahead.v, ahead.m);
		const double depth = 5000.0;
		const double tx = std::tan(std::atan2(ahead.v.ax, ahead.v.bx)), ty = std::tan(std::atan2(ahead.v.ay, ahead.v.by));
		for (int side = 0; side < 4; side++) {
			for (int k = 0; k < 3; k++) {
				// how far past the side the sphere's edge is, in the plane's distance: 400, -400 (inside), 0.5
				const double past = k == 0 ? 400.0 : k == 1 ? -400.0 : 0.5;
				Areas::Area s1 = a;
				s1.sphere = 150.0;
				// the side's plane through the eye at this depth, and the middle beyond it by sphere + past
				const double edge = (side < 2 ? tx : ty) * depth;
				const double cosA = side < 2 ? ahead.v.bx : ahead.v.by;
				const double off = edge + (s1.sphere + past) / cosA;
				double camx = 0.0, camy = 0.0;
				if (side == 0) camx = off;
				if (side == 1) camx = -off;
				if (side == 2) camy = off;
				if (side == 3) camy = -off;
				// back to the world: the camera's x is the world's -x, its y the world's y, its -z the world's -z
				s1.mid[0] = -camx;
				s1.mid[1] = camy;
				s1.mid[2] = -depth;
				const bool hidden = Areas::Hidden(s1, ahead.v, 1.0, ahead.rule);
				Check(hidden == (k == 0), k == 0 ? "hidden: past a side" : k == 1 ? "hidden: not inside a side" : "hidden: not past a side by less than the margin");
			}
		}
	}
	// not numbers: never
	Look bad = l;
	bad.v.m[14] = std::numeric_limits<double>::quiet_NaN();
	Check(!Areas::Hidden(a, bad.v, 1.0, bad.rule), "hidden: never for a view that is not numbers");
	Areas::Area nanArea = a;
	nanArea.mid[0] = std::numeric_limits<double>::quiet_NaN();
	Check(!Areas::Hidden(nanArea, l.v, 1.0, l.rule), "hidden: never for an area that is not numbers");
	const float c[3] = { std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f };
	Check(Areas::GameSees(c, 10.0f, l.v), "the game's test passes a mesh that is not numbers");
	// far detail: far away and small, behind its near distance and large, exempt
	ViewOf(l.m, eye, kPi, 0.0);
	ToView(l.v, l.m);
	l.rule.on = true;
	FarDetail::SetDefaults(l.rule.s);
	l.rule.pps = 0.5 * 1920.0 / std::tan(62.0 * kPi / 360.0);
	Areas::Area farSmall = a;
	farSmall.mid[2] = -60000.0;
	Check(Areas::Hidden(farSmall, l.v, 1.0, l.rule), "hidden: far away and small, by far detail");
	Areas::Area exempt = farSmall;
	exempt.exempt = true;
	Check(!Areas::Hidden(exempt, l.v, 1.0, l.rule), "hidden: not with a mesh far detail leaves alone");
	Areas::Area farBig = farSmall;
	farBig.rmax = 3000.0;
	farBig.sphere = 3100.0;
	Check(!Areas::Hidden(farBig, l.v, 1.0, l.rule), "hidden: not with a mesh big enough to be seen from there");
	Areas::Area nearSmall = farSmall;
	nearSmall.mid[2] = -6000.0;
	Check(!Areas::Hidden(nearSmall, l.v, 1.0, l.rule), "hidden: not within far detail's near distance");
	// a small mesh just past the near distance, but its radius reaches back inside it: drawn
	Areas::Area straddle = farSmall;
	straddle.spread = 0.0;
	straddle.rmax = 30.0;
	straddle.sphere = 30.0;
	straddle.mid[2] = -(8000.0 + 10.0);
	Check(!Areas::Hidden(straddle, l.v, 1.0, l.rule), "hidden: not with a mesh whose radius reaches inside the near distance");
	straddle.mid[2] = -(8000.0 + 30.0 + 50.0);
	Check(Areas::Hidden(straddle, l.v, 1.0, l.rule), "hidden: a small mesh wholly past the near distance");
	Look off = l;
	off.rule.on = false;
	Check(!Areas::Hidden(farSmall, off.v, 1.0, off.rule), "hidden: not by far detail when it is off");
	off.rule.on = true;
	off.rule.pps = 0.0;
	Check(!Areas::Hidden(farSmall, off.v, 1.0, off.rule), "hidden: not by far detail without a perspective view");
	Look distance = l;
	distance.rule.s.pixels = 0;
	distance.rule.s.farUnits = 20000;
	Check(Areas::Hidden(farBig, distance.v, 1.0, distance.rule), "hidden: past the draw distance, whatever the size");
	distance.rule.s.farUnits = 70000;
	Check(!Areas::Hidden(farBig, distance.v, 1.0, distance.rule), "hidden: not within the draw distance");
}

static void TestCompact() {
	Rand r(5);
	for (int t = 0; t < 300; t++) {
		const uint32_t total = 1 + r.Next() % 3000;
		Areas::Groups in;
		uint32_t cuts[3] = { r.Next() % (total + 1), r.Next() % (total + 1), r.Next() % (total + 1) };
		for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) if (cuts[j] < cuts[i]) { const uint32_t k = cuts[i]; cuts[i] = cuts[j]; cuts[j] = k; }
		in.g0 = cuts[0];
		in.g1 = cuts[1];
		in.g2n = cuts[2] - cuts[1];
		in.total = total;
		Check(Areas::Sound(in), "compact: the groups are sound");
		std::vector<uintptr_t> list(total);
		std::vector<uint32_t> areaOf(total);
		const uint32_t areas = 1 + r.Next() % 40;
		std::vector<uint8_t> keep(areas);
		for (uint32_t a = 0; a < areas; a++) keep[a] = (uint8_t)(r.Next() % 2);
		for (uint32_t i = 0; i < total; i++) {
			list[i] = 0x1000 + i * 4;
			areaOf[i] = (r.Next() % 10) == 0 ? (uint32_t)Areas::ALWAYS : r.Next() % areas;
		}
		const bool opaque = (r.Next() % 2) != 0;
		const bool rest = !opaque || (r.Next() % 3) == 0;
		std::vector<uintptr_t> out(total);
		Areas::Groups og;
		const uint32_t n = Areas::Compact(&list[0], in, &areaOf[0], &keep[0], opaque, rest, &out[0], og);
		// what it should be: each group in order, those handed over
		std::vector<uintptr_t> want;
		uint32_t counts[4] = { 0, 0, 0, 0 };
		const uint32_t ends[4] = { in.g0, in.g1, in.g1 + in.g2n, in.total };
		uint32_t from = 0;
		for (int gi = 0; gi < 4; gi++) {
			if (gi == 0 ? opaque : rest) {
				for (uint32_t i = from; i < ends[gi]; i++) {
					if (areaOf[i] == Areas::ALWAYS || keep[areaOf[i]]) {
						want.push_back(list[i]);
						counts[gi]++;
					}
				}
			}
			from = ends[gi];
		}
		bool same = n == want.size();
		for (uint32_t i = 0; same && i < n; i++) same = out[i] == want[i];
		Check(same, "compact: the meshes handed over, in the game's order");
		Check(og.g0 == counts[0] && og.g1 == counts[0] + counts[1] && og.g2n == counts[2] && og.total == n && Areas::Sound(og),
			"compact: where the groups of the shorter list end");
		// everything kept: the same groups as the whole list
		std::vector<uint8_t> all(areas, 1);
		Areas::Groups full;
		const uint32_t m = Areas::Compact(&list[0], in, &areaOf[0], &all[0], true, true, &out[0], full);
		bool whole = m == total && full.g0 == in.g0 && full.g1 == in.g1 && full.g2n == in.g2n && full.total == in.total;
		for (uint32_t i = 0; whole && i < total; i++) whole = out[i] == list[i];
		Check(whole, "compact: with every area kept, the whole list as it was");
	}
}

static void TestMoving() {
	Rand r(99);
	std::vector<Areas::Mesh> world;
	MakeWorld(world, r, 6000);
	Areas::Grouping g;
	g.Build(&world[0], (uint32_t)world.size(), 2000);
	// find a mesh in an area
	uint32_t i = 0;
	while (i < world.size() && g.AreaOf()[i] == Areas::ALWAYS) i++;
	Check(i < world.size(), "moving: a mesh in an area");
	const uint32_t a = g.AreaOf()[i];
	Areas::Mesh m = world[i];
	Check(!g.Recheck(i, m), "moving: read again as it was, nothing changes");
	// a little within its area: stays
	const Areas::Area& ar = g.AreaAt(a);
	Areas::Mesh in = m;
	in.r = (float)(m.r * 0.5);
	Check(!g.Recheck(i, in) && g.AreaOf()[i] == a, "moving: smaller where it was, it stays in its area");
	// far away: in none from now on
	Areas::Mesh out = m;
	out.c[0] = (float)(ar.mid[0] + ar.sphere + 5000.0);
	const uint32_t before = g.Always();
	Check(g.Recheck(i, out), "moving: moved out of its area, it says so");
	Check(g.AreaOf()[i] == Areas::ALWAYS && g.Always() == before + 1, "moving: and it is in none from then on");
	Check(!g.Recheck(i, out), "moving: told once");
	// one the game may move now
	uint32_t j = i + 1;
	while (j < world.size() && g.AreaOf()[j] == Areas::ALWAYS) j++;
	if (j < world.size()) {
		Areas::Mesh mv = world[j];
		mv.always = true;
		Check(g.Recheck(j, mv) && g.AreaOf()[j] == Areas::ALWAYS, "moving: a mesh the game may move now is in none");
	}
	// one far detail leaves alone now: its area is too
	uint32_t k = j + 1;
	while (k < world.size() && (g.AreaOf()[k] == Areas::ALWAYS || world[k].exempt)) k++;
	if (k < world.size()) {
		Areas::Mesh ex = world[k];
		ex.exempt = true;
		g.Recheck(k, ex);
		Check(g.AreaOf()[k] != Areas::ALWAYS && g.AreaAt(g.AreaOf()[k]).exempt, "moving: one far detail leaves alone makes its area so");
	}
	// after all that, still no mesh in view left out (the meshes as they are now)
	world[i] = out;
	std::vector<uint8_t> keep;
	long long missed = 0;
	for (int t = 0; t < 200; t++) {
		Look l;
		MakeLook(l, r, false);
		g.Look(l.v, l.rule, keep);
		for (size_t q = 0; q < world.size(); q++) {
			const uint32_t ai = g.AreaOf()[q];
			if (Drawn(world[q], l) && !(ai == Areas::ALWAYS || keep[ai])) missed++;
		}
	}
	Check(missed == 0, "moving: none left out after the moves");
}

static void TestNoAreas() {
	std::vector<Areas::Mesh> world;
	Rand r(3);
	MakeWorld(world, r, 500);
	Areas::Grouping g;
	g.Build(&world[0], (uint32_t)world.size(), 0);
	Check(g.AreaCount() == 0 && g.Always() == world.size(), "no areas: size 0 hands every mesh over");
	Look l;
	MakeLook(l, r, false);
	std::vector<uint8_t> keep;
	Check(g.Look(l.v, l.rule, keep) == world.size(), "no areas: all of them in every view");
	// meshes that are not numbers, or of no size: in none
	std::vector<Areas::Mesh> odd(4);
	std::memset(&odd[0], 0, odd.size() * sizeof(Areas::Mesh));
	odd[0].c[0] = std::numeric_limits<float>::quiet_NaN();
	odd[1].r = -1.0f;
	odd[2].c[2] = 3.0e8f;
	odd[3].r = std::numeric_limits<float>::infinity();
	Areas::Grouping h;
	h.Build(&odd[0], 4, 2000);
	Check(h.Always() == 4, "odd meshes: in none");
	Areas::Grouping e;
	e.Build(0, 0, 2000);
	Check(e.Count() == 0 && e.AreaCount() == 0, "no meshes: nothing");
}

int main() {
	TestSettings();
	TestStretch();
	TestNeverAMeshInView();
	TestTheGroundView();
	TestHiddenEdges();
	TestCompact();
	TestMoving();
	TestNoAreas();
	std::printf("%d checks, %d failures\n", s_checks, s_failed);
	return s_failed ? 1 : 0;
}
