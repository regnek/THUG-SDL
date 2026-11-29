// Tests for heli.h: the pad read for the helicopter, its rows and the rotor's, the ground under the skids, the
// flight (the rotor, lifting off, the push forward, the turn and the bank, setting it down, the ceiling, the fall
// without the rotor), walls on the way, the reach, the places to get out at, far detail with height, the pad spot.
// g++ -std=c++11 -Wall -Wextra -fsanitize=address,undefined -I src/Flickit tests/heli_test.cpp -o heli_test

#include "heli.h"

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

static bool Near(float a, float b, float within = 0.01f) {
	return std::fabs(a - b) <= within;
}

static const float kPi = Heli::kPi;

static float Dot(const float a[3], const float b[3]) {
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void TestPad() {
	Heli::Controls c = Heli::FromPad(0.1f, 0.1f, 0.05f, 0.0f);
	Check(c.turn == 0.0f && c.pitch == 0.0f && c.lift == 0.0f, "a stick and a trigger barely touched: nothing");
	c = Heli::FromPad(1.0f, 0.0f, 1.0f, 0.0f);
	Check(Near(c.turn, 1.0f) && Near(c.pitch, 0.0f) && Near(c.lift, 1.0f), "full right, full right trigger");
	c = Heli::FromPad(0.0f, -1.0f, 0.0f, 1.0f);
	Check(Near(c.pitch, -1.0f) && Near(c.lift, -1.0f), "full back, full left trigger");
	c = Heli::FromPad(0.0f, 1.0f, 1.0f, 1.0f);
	Check(Near(c.pitch, 1.0f) && Near(c.lift, 0.0f), "both triggers: no lift either way");
	// halfway past the dead zone: eased to less than half
	c = Heli::FromPad(0.6f, 0.0f, 0.0f, 0.0f);
	Check(c.turn > 0.2f && c.turn < 0.5f, "a half push turns less than half");
	// a push over to a corner keeps its direction
	c = Heli::FromPad(0.7071f, 0.7071f, 0.0f, 0.0f);
	Check(Near(c.turn, c.pitch, 0.001f) && c.turn > 0.6f, "a corner: as much of each");
	const float nan = std::numeric_limits<float>::quiet_NaN();
	c = Heli::FromPad(nan, 0.5f, nan, 0.0f);
	Check(c.turn == 0.0f && c.pitch == 0.0f && c.lift == 0.0f, "not numbers: nothing");
}

static void TestRows() {
	const float pos[3] = { 100, 200, 300 };
	Heli::State s;
	Heli::Start(s, pos, 0.0f);
	Check(s.landed && Near(s.rotorAngle, Heli::kParkedRotor) && s.rotor == 0.0f, "it starts parked, its blades along the tail");
	float r[3][3];
	Heli::Rows(s, r);
	Check(Near(r[2][2], 1.0f) && Near(r[1][1], 1.0f) && Near(r[0][0], 1.0f), "heading 0: facing +z, its left +x");
	s.heading = kPi / 2;
	Heli::Rows(s, r);
	Check(Near(r[2][0], 1.0f) && Near(r[0][2], -1.0f), "heading pi/2: facing +x, its left -z (drive.h's rows)");

	// leaning: the nose down, the right side down; the rows stay square to each other and one long
	s.heading = 0.7f;
	s.pitch = 0.25f;
	s.roll = 0.3f;
	Heli::Rows(s, r);
	bool square = true;
	for (int a = 0; a < 3; a++) {
		square = square && Near(Dot(r[a], r[a]), 1.0f, 1e-4f);
		for (int b = a + 1; b < 3; b++) {
			square = square && Near(Dot(r[a], r[b]), 0.0f, 1e-4f);
		}
	}
	Check(square, "the rows of a leaning helicopter are square and one long");
	// left = up x forward, as the game's rows are
	const float cross[3] = { r[1][1] * r[2][2] - r[1][2] * r[2][1], r[1][2] * r[2][0] - r[1][0] * r[2][2], r[1][0] * r[2][1] - r[1][1] * r[2][0] };
	Check(Near(cross[0], r[0][0], 1e-4f) && Near(cross[1], r[0][1], 1e-4f) && Near(cross[2], r[0][2], 1e-4f), "left is up across forward");
	Check(r[2][1] < -0.2f, "the nose down: its forward points down");
	Check(r[0][1] > 0.2f, "the right side down: its left side up");
	// the corner drop is the y of the corner as the rows place it
	const float x = Heli::kSkidX, z = Heli::kSkidFront;
	const float y = x * r[0][1] - Heli::kSkidDepth * r[1][1] + z * r[2][1];
	Check(Near(Heli::CornerDrop(x, z, s.pitch, s.roll), y, 1e-3f), "the corner's drop as the rows have it");

	// the rotor: at its parked angle the blades (its x) lie along the tail
	s.pitch = 0.0f;
	s.roll = 0.0f;
	s.heading = 0.3f;
	s.rotorAngle = Heli::kParkedRotor;
	float body[3][3], rotor[3][3];
	Heli::Rows(s, body);
	Heli::RotorRows(s, rotor);
	Check(Near(std::fabs(Dot(rotor[0], body[2])), 1.0f, 1e-4f) && Near(Dot(rotor[1], body[1]), 1.0f, 1e-4f), "parked: the blades along the body, the same up");
	s.rotorAngle = 0.0f;
	Heli::RotorRows(s, rotor);
	Check(Near(Dot(rotor[0], body[0]), 1.0f, 1e-4f), "at angle 0 the rotor is the body's");
}

static void TestGround() {
	float lowest = 0.0f;
	Heli::Ground g = Heli::FlatGround(10.0f);
	Check(Heli::LowestOrigin(g, 0.0f, 0.0f, &lowest) && Near(lowest, 10.0f + Heli::kSkidDepth), "level on flat ground: the skids' depth above it");
	Check(!Heli::LowestOrigin(Heli::NoGround(), 0.0f, 0.0f, &lowest), "no ground: no lowest");
	// nose down on flat ground: the front skids go deeper, so it stands higher
	Check(Heli::LowestOrigin(g, 0.1f, 0.0f, &lowest) && lowest > 10.0f + Heli::kSkidDepth, "leaning, the lowest corner stands on the ground");

	float pitch = 0, roll = 0;
	Heli::GroundTilt(g, &pitch, &roll);
	Check(pitch == 0.0f && roll == 0.0f, "flat ground: no tilt");
	// the front lower than the back: the nose down; the right lower than the left: the right side down
	g.y[0] = 0;
	g.y[1] = -10;
	g.y[2] = 20;
	g.y[3] = 10;
	Heli::GroundTilt(g, &pitch, &roll);
	Check(pitch > 0.05f && roll > 0.05f, "a slope down to the front right: nose and right side down");
	// sitting at that tilt, the corners are on the ground within a little
	Check(Heli::LowestOrigin(g, pitch, roll, &lowest), "the lowest at the slope's tilt");
	float worst = 0.0f;
	for (int i = 0; i < 4; i++) {
		const float corner = lowest + Heli::CornerDrop(Heli::kCornerX[i], Heli::kCornerZ[i], pitch, roll);
		const float gap = corner - g.y[i];
		worst = gap > worst ? gap : worst;
	}
	Check(worst < 3.0f, "on a plane, tilted to it, every corner is on the ground");
	// a steep step: the tilt is held to 0.3
	g = Heli::FlatGround(0.0f);
	g.y[0] = g.y[1] = -500.0f;
	Heli::GroundTilt(g, &pitch, &roll);
	Check(Near(pitch, 0.3f), "a cliff under the nose: the tilt is held");
	// corners with nothing under them count as the highest found
	g = Heli::NoGround();
	g.hit[2] = true;
	g.y[2] = 5.0f;
	Heli::GroundTilt(g, &pitch, &roll);
	Check(pitch == 0.0f && roll == 0.0f, "one corner found: level");
}

static Heli::State Parked(float groundY) {
	const float pos[3] = { 0.0f, groundY + Heli::kSkidDepth, 0.0f };
	Heli::State s;
	Heli::Start(s, pos, 0.0f);
	return s;
}

static void Run(Heli::State& s, const Heli::Controls& c, const Heli::Tuning& t, float seconds, const Heli::Ground& g, bool engine) {
	const float dt = 1.0f / 60.0f;
	for (float tm = 0.0f; tm < seconds; tm += dt) {
		Heli::Step(s, c, t, dt, g, engine);
	}
}

static void TestFlight() {
	const Heli::Tuning t = Heli::DefaultTuning();
	const Heli::Ground g = Heli::FlatGround(0.0f);
	const Heli::Controls none = { 0.0f, 0.0f, 0.0f };
	Heli::Controls up = { 0.0f, 0.0f, 1.0f };

	// parked and empty it stays
	Heli::State s = Parked(0.0f);
	Run(s, none, t, 2.0f, g, false);
	Check(s.landed && Near(s.pos[1], Heli::kSkidDepth) && s.rotor == 0.0f, "empty, it stays on the ground");

	// with him in it the rotor comes up to speed; it does not lift before it could
	s = Parked(0.0f);
	Run(s, up, t, 1.0f, g, true);
	Check(s.landed && s.rotor > 0.3f && s.rotor < 0.5f, "a second in: the rotor turning, still on the ground");
	Run(s, up, t, 4.0f, g, true);
	Check(!s.landed && s.pos[1] > Heli::kSkidDepth + 500.0f && Near(s.rotor, 1.0f), "the rotor up to speed and the trigger held: it climbs");
	Check(Near(s.vel[1], t.climb, 60.0f), "climbing at about the full climb");
	// let go: it holds its height
	Run(s, none, t, 3.0f, g, true);
	Check(std::fabs(s.vel[1]) < 20.0f, "let go: it hovers");
	const float hover = s.pos[1];
	Run(s, none, t, 2.0f, g, true);
	Check(Near(s.pos[1], hover, 30.0f), "and stays there");

	// the stick forward: the nose down, and it goes the way it faces (+z), up to about its top speed
	Heli::Controls forward = { 0.0f, 1.0f, 0.0f };
	Run(s, forward, t, 1.0f, g, true);
	Check(s.pitch > 0.15f && s.vel[2] > 300.0f && std::fabs(s.vel[0]) < 1.0f, "forward: the nose down, going +z");
	Run(s, forward, t, 20.0f, g, true);
	Check(Near(s.vel[2], t.topSpeed, 0.05f * t.topSpeed), "at its top speed");
	// let go: it slows
	const float fast = s.vel[2];
	Run(s, none, t, 3.0f, g, true);
	Check(s.vel[2] < 0.5f * fast && s.pitch < 0.05f, "let go, it levels off and slows");
	// back: it goes backward, slower than forward
	Heli::Controls back = { 0.0f, -1.0f, 0.0f };
	Run(s, back, t, 15.0f, g, true);
	Check(s.vel[2] < -300.0f && s.vel[2] > -0.5f * t.topSpeed && s.pitch < 0.0f, "back: the nose up, going backward, not as fast");

	// the stick right turns toward a smaller heading, banking right
	Run(s, none, t, 5.0f, g, true);
	const float h0 = s.heading;
	Heli::Controls right = { 1.0f, 0.0f, 0.0f };
	Run(s, right, t, 0.5f, g, true);
	Check(s.heading < h0 - 0.2f && s.roll > 0.05f, "right: a smaller heading, the right side down");
	Run(s, forward, t, 3.0f, g, true);
	// going forward it goes the way it now faces
	const float sh = std::sin(s.heading), ch = std::cos(s.heading);
	const float alongNow = s.vel[0] * sh + s.vel[2] * ch;
	const float sideNow = s.vel[0] * ch - s.vel[2] * sh;
	Check(alongNow > 1000.0f && std::fabs(sideNow) < 0.1f * alongNow, "after the turn it goes the way its nose points");

	// down: the full left trigger, eased off near the ground, and it sets down
	Run(s, none, t, 6.0f, g, true);
	Heli::Controls down = { 0.0f, 0.0f, -1.0f };
	bool eased = false;
	for (int i = 0; i < 60 * 30 && !s.landed; i++) {
		Heli::Step(s, down, t, 1.0f / 60.0f, g, true);
		if (s.aboveGround < 100.0f && !s.landed && s.vel[1] > -400.0f) {
			eased = true;
		}
	}
	Check(s.landed && Near(s.pos[1], Heli::kSkidDepth, 1.0f), "the left trigger sets it down on its skids");
	Check(eased, "near the ground it comes down slower");
	// on the skids it slides to a stop and sits level
	Run(s, none, t, 2.0f, g, true);
	Check(s.landed && Heli::Finite(s.vel, 3) && std::fabs(s.vel[0]) < 5.0f && std::fabs(s.vel[2]) < 5.0f && std::fabs(s.pitch) < 0.01f,
		"on the skids: still and level");
	// the stick does not move it along the ground
	Run(s, forward, t, 1.0f, g, true);
	Check(s.landed && std::fabs(s.vel[2]) < 5.0f, "on the ground the stick forward does not push it");

	// the ceiling
	s = Parked(0.0f);
	s.pos[1] = t.ceiling - 50.0f;
	s.landed = false;
	s.rotor = 1.0f;
	Run(s, up, t, 3.0f, g, true);
	Check(Near(s.pos[1], t.ceiling) && s.vel[1] <= 0.0f, "it goes no higher than the ceiling");

	// out of it in the air (a restart): the rotor runs down and it falls to the ground
	s = Parked(0.0f);
	s.pos[1] = 2000.0f;
	s.landed = false;
	s.rotor = 1.0f;
	Run(s, none, t, 6.0f, g, false);
	Check(s.landed && Near(s.pos[1], Heli::kSkidDepth, 1.0f) && s.rotor < 1.0f, "empty in the air: it falls to the ground");
	Run(s, none, t, 10.0f, g, false);
	Check(s.rotor == 0.0f, "and the rotor stops");

	// no ground under it: it flies on, not landed
	s = Parked(0.0f);
	s.rotor = 1.0f;
	s.landed = false;
	s.pos[1] = 500.0f;
	Run(s, none, t, 1.0f, Heli::NoGround(), true);
	Check(!s.landed && s.aboveGround > 1.0e8f, "nothing below: not landed");

	// a ground that is not a number does not make the state one
	s = Parked(0.0f);
	s.rotor = 1.0f;
	Heli::Ground bad = Heli::FlatGround(std::numeric_limits<float>::quiet_NaN());
	Run(s, up, t, 1.0f, bad, true);
	Check(Heli::Finite(s.pos, 3) && Heli::Finite(s.vel, 3), "a ground that is not a number: the numbers stay numbers");

	// a frame of zero or a long one
	s = Parked(0.0f);
	const Heli::State was = s;
	Heli::Step(s, up, t, 0.0f, g, true);
	Check(std::memcmp(&s, &was, sizeof(s)) == 0, "no time: no step");
	Heli::Step(s, up, t, 5.0f, g, true);
	Check(s.rotor <= 0.1f / t.spinUp + 1e-4f, "a long frame counts as a tenth of a second");
}

static void TestSpeedSetting() {
	Heli::Tuning t = Heli::DefaultTuning();
	const float accel = t.accel, top = t.topSpeed;
	Heli::SetTopSpeed(t, 2.0f * top);
	Check(Near(t.topSpeed, 2.0f * top) && Near(t.accel, 2.0f * accel), "twice the top speed, twice the push");
	Heli::SetTopSpeed(t, 1.0f);
	Check(Near(t.topSpeed, 500.0f), "a top speed held to 500 at the least");
}

static void TestWall() {
	Heli::State s = Parked(0.0f);
	const float before[3] = { 0.0f, 500.0f, 0.0f };
	s.pos[0] = 0.0f;
	s.pos[1] = 500.0f;
	s.pos[2] = 100.0f;
	s.vel[0] = 0.0f;
	s.vel[1] = 0.0f;
	s.vel[2] = 1000.0f;
	s.heading = 0.4f;
	s.yawRate = 1.0f;
	const float wall[3] = { 0.0f, 0.0f, -1.0f };
	Heli::HitWall(s, before, 0.3f, 0.5f, wall, 0.2f);
	Check(Near(s.pos[2], 48.0f, 0.5f), "cut where it met the wall, 2 short");
	Check(Near(s.vel[2], -200.0f, 0.5f), "the speed into the wall gone, a fifth back");
	Check(Near(s.heading, 0.3f) && s.yawRate == 0.0f, "the turn of the step undone");
	// going away from the wall it keeps its speed
	s.vel[2] = -300.0f;
	Heli::HitWall(s, before, 0.3f, 1.0f, wall, 0.2f);
	Check(Near(s.vel[2], -300.0f), "going away: its speed as it was");
}

static void TestProbes() {
	const float from[3] = { 0.0f, 500.0f, 0.0f }, to[3] = { 0.0f, 900.0f, 100.0f };
	float a[3], b[3];
	int level = 0;
	for (int i = 0; i < Heli::kProbes; i++) {
		Heli::ProbeLine(i, from, 0.0f, to, 0.0f, a, b);
		if (Heli::kProbeLevel[i]) {
			level++;
			Check(Near(a[1], b[1]) && Near(b[2] - a[2], 100.0f), "the rotor's reach looks along the ground only");
		}
		else {
			Check(Near(b[1] - a[1], 400.0f) && Near(b[2] - a[2], 100.0f), "the other points look along the whole move");
		}
	}
	Check(level == 4, "four points for the rotor's reach");
	// the nose's point is ahead of the origin and the tail's behind
	Heli::ProbeLine(0, from, 0.0f, from, 0.0f, a, b);
	Check(a[2] > 100.0f, "the nose ahead");
	Heli::ProbeLine(1, from, 0.0f, from, 0.0f, a, b);
	Check(a[2] < -400.0f, "the tail behind");
	// a turn moves the points round with it
	Heli::ProbeLine(1, from, 0.0f, from, kPi / 2, a, b);
	Check(Near(a[2], -430.0f) && Near(b[0], -430.0f, 0.1f), "turned to face +x, the tail is at -x");
}

static void TestReach() {
	const float pos[3] = { 1000.0f, 100.0f + Heli::kSkidDepth, -500.0f };
	float away = -1.0f;
	// facing +z: its left is +x; standing on the ground beside the cabin's left
	const float beside[3] = { 1000.0f + 100.0f, 100.0f, -500.0f };
	Check(Heli::InReach(pos, 0.0f, beside, 120.0f, &away) && Near(away, 44.0f), "beside the cabin, 44 from its side");
	const float far[3] = { 1000.0f + 300.0f, 100.0f, -500.0f };
	Check(!Heli::InReach(pos, 0.0f, far, 120.0f, &away), "too far to the side");
	const float tail[3] = { 1000.0f, 100.0f, -500.0f - 400.0f };
	Check(!Heli::InReach(pos, 0.0f, tail, 120.0f, &away), "by the end of the tail: not");
	const float nose[3] = { 1000.0f, 100.0f, -500.0f + 200.0f };
	Check(Heli::InReach(pos, 0.0f, nose, 120.0f, &away) && Near(away, 46.0f), "in front of the nose");
	const float above[3] = { 1000.0f + 100.0f, 100.0f + 400.0f, -500.0f };
	Check(!Heli::InReach(pos, 0.0f, above, 120.0f, &away), "high above it: not");
	const float onTop[3] = { 1000.0f, 100.0f + Heli::kCabinHeight, -500.0f };
	Check(Heli::InReach(pos, 0.0f, onTop, 120.0f, &away) && away == 0.0f, "standing on top: right there");
	// turned: facing +x its left is -z
	const float leftWhenEast[3] = { 1000.0f, 100.0f, -500.0f - 100.0f };
	Check(Heli::InReach(pos, kPi / 2, leftWhenEast, 120.0f, &away) && Near(away, 44.0f), "facing +x: beside it at -z");
}

static void TestOut() {
	const float pos[3] = { 0.0f, Heli::kSkidDepth, 0.0f };
	float out[3];
	Heli::OutSpot(pos, 0.0f, 0, out);
	Check(out[0] > Heli::kCabinHalfWidth && Near(out[1], 0.0f) && out[2] > 0.0f, "the left door: to its left (+x facing +z), on the ground");
	Heli::OutSpot(pos, 0.0f, 1, out);
	Check(out[0] < -Heli::kCabinHalfWidth, "the right door: the other side");
	Heli::OutSpot(pos, 0.0f, 2, out);
	Check(out[2] > Heli::kCabinFront && Near(out[0], 0.0f), "in front of the nose");
	Heli::OutSpot(pos, 0.0f, 3, out);
	Check(out[2] < Heli::kCabinBack, "behind the cabin");
	Heli::OutSpot(pos, 0.0f, 9, out);
	Check(out[2] < Heli::kCabinBack, "past the last: the last");
	// none of them is in reach's 0 (inside the cabin)
	for (int i = 0; i < Heli::kOutSpots; i++) {
		float away = 0.0f;
		Heli::OutSpot(pos, 1.1f, i, out);
		Check(Heli::InReach(pos, 1.1f, out, 200.0f, &away) && away > 40.0f, "each place to get out at is outside the cabin and near it");
	}
}

static void TestFarDetail() {
	Check(Heli::FarDetailScale(0.0f, 2.0f) == 1.0f, "on the ground: as set");
	Check(Heli::FarDetailScale(300.0f, 2.0f) == 1.0f, "low: as set");
	Check(Near(Heli::FarDetailScale(1650.0f, 2.0f), 1.5f), "halfway up: half of it");
	Check(Near(Heli::FarDetailScale(9000.0f, 2.0f), 2.0f), "high: all of it");
	Check(Heli::FarDetailScale(9000.0f, 1.0f) == 1.0f, "1: never stricter");
	Check(Heli::FarDetailScale(1.0e9f, 2.0f) == 2.0f, "no ground found: all of it");
}

static void TestSpot() {
	float pos[3], heading = 0.0f;
	Check(Heli::ParseSpot("1650 -75 4050 -135", pos, &heading) && Near(pos[0], 1650) && Near(pos[1], -75) && Near(pos[2], 4050)
		&& Near(heading, -135.0f * kPi / 180.0f), "a spot: x y z heading");
	Check(Heli::ParseSpot(" 1.5, 2.5, -3.5, 90 ", pos, &heading) && Near(pos[1], 2.5f) && Near(heading, kPi / 2), "commas and spaces");
	Check(!Heli::ParseSpot("1 2 3", pos, &heading), "three numbers: not a spot");
	Check(!Heli::ParseSpot("1 2 3 4 5", pos, &heading), "five: not a spot");
	Check(!Heli::ParseSpot("a b c d", pos, &heading), "words: not a spot");
	Check(!Heli::ParseSpot("", pos, &heading) && !Heli::ParseSpot(0, pos, &heading), "nothing: not a spot");
}

static void TestSound() {
	const Heli::Sound still = Heli::SoundFor(0.0f), full = Heli::SoundFor(1.0f), half = Heli::SoundFor(0.5f);
	Check(Near(still.volume, 30.0f) && Near(still.pitch, 40.0f), "the sound with the rotor still: quiet and low");
	Check(Near(full.volume, 100.0f) && Near(full.pitch, 100.0f), "at flying speed: the loop as it is");
	Check(Near(half.volume, 65.0f) && Near(half.pitch, 70.0f), "halfway: halfway");
	Check(Near(Heli::SoundFor(2.0f).volume, 100.0f) && Near(Heli::SoundFor(-1.0f).pitch, 40.0f), "the spin past its ends: clamped");
	const float nan = std::numeric_limits<float>::quiet_NaN();
	Check(Near(Heli::SoundFor(nan).volume, 30.0f), "a NaN spin: as still");

	Heli::SoundTrack t = Heli::NoSound();
	Heli::Sound told = { -1.0f, -1.0f };
	Check(Heli::SoundStep(t, 0.0f, 0.016f, &told) == Heli::kSoundNothing && !t.playing, "rotor still: no sound");
	Check(Heli::SoundStep(t, nan, 0.016f, &told) == Heli::kSoundNothing && !t.playing, "a NaN spin: no sound");
	Check(Heli::SoundStep(t, 0.01f, 0.016f, &told) == Heli::kSoundStart && t.playing && Near(told.pitch, 40.6f), "the rotor turns: the loop starts, at its level");
	// spinning up at 1/2.5 a second: a new level every 0.15 s or so, never two in a frame's time
	int sets = 0, starts = 0, stops = 0;
	float rotor = 0.01f;
	for (int i = 0; i < 160; i++) {
		rotor = rotor + 0.016f / 2.5f < 1.0f ? rotor + 0.016f / 2.5f : 1.0f;
		const Heli::SoundDo d = Heli::SoundStep(t, rotor, 0.016f, &told);
		sets += d == Heli::kSoundSet;
		starts += d == Heli::kSoundStart;
		stops += d == Heli::kSoundStop;
	}
	Check(starts == 0 && stops == 0 && sets >= 12 && sets <= 20, "spinning up: its level told 12 to 20 times in 2.5 s");
	Check(Near(t.pitch, 100.0f, 1.0f) || t.pitch >= 97.0f, "up to speed: told about its full pitch");
	// at speed: nothing more to say
	int more = 0;
	for (int i = 0; i < 200; i++) {
		more += Heli::SoundStep(t, 1.0f, 0.016f, &told) != Heli::kSoundNothing;
	}
	Check(more <= 1, "at speed: at most the last bit of it told");
	// a small change: told once a second has passed
	Heli::SoundTrack u = t;
	u.since = 0.0f;
	Check(Heli::SoundStep(u, 0.99f, 0.5f, &told) == Heli::kSoundNothing, "a small change: not at once");
	Check(Heli::SoundStep(u, 0.99f, 0.6f, &told) == Heli::kSoundSet, "a small change: after a second");
	// running down and still: it stops, once
	Heli::SoundTrack w = t;
	Check(Heli::SoundStep(w, 0.0f, 0.016f, &told) == Heli::kSoundStop && !w.playing, "rotor still: the loop stops");
	Check(Heli::SoundStep(w, 0.0f, 0.016f, &told) == Heli::kSoundNothing, "and stays stopped");
	// a pause (no time) or a huge step changes no timing
	Heli::SoundTrack v = t;
	v.since = 0.0f;
	Check(Heli::SoundStep(v, 0.5f, 0.0f, &told) == Heli::kSoundNothing && Heli::SoundStep(v, 0.5f, 100.0f, &told) == Heli::kSoundNothing,
		"no time passing: nothing told");
}

int main() {
	TestPad();
	TestRows();
	TestGround();
	TestFlight();
	TestSpeedSetting();
	TestWall();
	TestProbes();
	TestReach();
	TestOut();
	TestFarDetail();
	TestSpot();
	TestSound();
	std::printf("%d checks, %d failed\n", s_checks, s_failed);
	return s_failed == 0 ? 0 : 1;
}
