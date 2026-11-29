#pragma once
// Flickit's helicopter: the parts that need neither Windows nor the game, tested by tests/heli_test.cpp.
// src/Flickit/heli_game.cpp does the rest with the game.
//
// New Jersey's helicopter (the one that flew its loop over the level) stands on the ground and can be flown:
// walk or skate up to it and press Circle. The left stick tilts it forward and back and turns it, the right
// trigger takes it up and the left one down; Triangle gets out once it is down. It stays where it is left.
//
// The game's units: inches and seconds, up is +y. A place as the game keeps it (drive.h): a position, and rows
// for its left, up and the way it faces; 0 radians faces +z, pi/2 faces +x. Right on the pad turns toward a
// smaller heading, as the skater's own turn on the ground does (0x0055E790: Left turns by +Physics_Ground_Rotation,
// and the game's turn of a matrix adds to its heading).
//
// The helicopter is NJ's LevelObject LO_Fluff_Chopper: its origin is at the top of the cabin, under the rotor;
// the skids' bottom is 145 below it, the nose 154 ahead and the tail 431 behind, the cabin 112 wide. The rotor
// (LO_Fluff_Chopper_Rotors) has the same origin: two blades, 339 long each way along its x, 32 to 51 above.
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace Heli {
	static const float kPi = 3.14159265f;

	// The skids' four corners (front left, front right, back left, back right), along its left (x) and the way it
	// faces (z), and how far their bottom is below the origin
	static const float kSkidX = 50.0f;
	static const float kSkidFront = 140.0f;
	static const float kSkidBack = -120.0f;
	static const float kSkidDepth = 145.2f;
	static const float kCornerX[4] = { kSkidX, -kSkidX, kSkidX, -kSkidX };
	static const float kCornerZ[4] = { kSkidFront, kSkidFront, kSkidBack, kSkidBack };

	// The cabin, for the reach and the places to get out at (the thin tail is left out)
	static const float kCabinHalfWidth = 56.0f;
	static const float kCabinFront = 154.0f;
	static const float kCabinBack = -150.0f;
	static const float kCabinHeight = 168.0f;   // its top above the skids' bottom

	// The parked rotor: its blades along the tail
	static const float kParkedRotor = kPi / 2.0f;

	struct Tuning {
		float topSpeed;         // forward, units a second
		float accel;            // the push forward at full tilt, units a second a second
		float backShare;        // the tilt back at full stick (and so the push back), as a share of the forward
		float sideDrag;         // a second: speed sideways dies off this fast (it goes the way its nose points)
		float releaseDrag;      // a second, more held back with the stick let go (it slows to a hover)
		float climb;            // units a second up at the full right trigger
		float sink;             // down at the full left trigger
		float liftResponse;     // a second: how fast it takes up the climb asked for
		float turnRate;         // radians a second at the full stick
		float turnResponse;
		float maxPitch;         // radians, the nose down at the full stick forward
		float maxRoll;          // radians, banked into a full turn at top speed
		float tiltResponse;
		float spinUp;           // seconds for the rotor to come up to speed (it lifts from 60% of it)
		float spinDown;
		float rotorSpeed;       // radians a second at full speed (the level's own spin: 1872 degrees)
		float groundFriction;   // a second, on its skids
		float gravity;          // without the rotor
		float ceiling;          // the highest it goes (y)
		float softFrom;         // within this of the ground the sink is eased off, to set it down softly
	};

	inline Tuning DefaultTuning() {
		Tuning t;
		t.topSpeed = 2600.0f;
		t.accel = 1000.0f;
		t.backShare = 0.35f;
		t.sideDrag = 1.6f;
		t.releaseDrag = 0.35f;
		t.climb = 900.0f;
		t.sink = 1100.0f;
		t.liftResponse = 2.2f;
		t.turnRate = 1.2f;
		t.turnResponse = 3.5f;
		t.maxPitch = 0.28f;
		t.maxRoll = 0.38f;
		t.tiltResponse = 2.5f;
		t.spinUp = 2.5f;
		t.spinDown = 6.0f;
		t.rotorSpeed = 1872.0f * kPi / 180.0f;
		t.groundFriction = 5.0f;
		t.gravity = 386.4f;
		t.ceiling = 9000.0f;
		t.softFrom = 600.0f;
		return t;
	}

	// The top speed set ([Flickit] HeliSpeed), the push forward with it, so that it gets there as soon
	inline void SetTopSpeed(Tuning& t, float speed) {
		speed = speed < 500.0f ? 500.0f : (speed > 8000.0f ? 8000.0f : speed);
		t.accel = t.accel * speed / t.topSpeed;
		t.topSpeed = speed;
	}

	inline float Clamp(float v, float lo, float hi) {
		return v < lo ? lo : (v > hi ? hi : v);
	}

	// From v toward target at rate (a share a second), never past it
	inline float Approach(float v, float target, float rate, float dt) {
		const float k = rate * dt;
		return v + (target - v) * (k > 1.0f ? 1.0f : k);
	}

	inline float Wrap(float a) {
		if (!(a > -100.0f && a < 100.0f)) {
			return 0.0f;
		}
		while (a > kPi) {
			a -= 2.0f * kPi;
		}
		while (a <= -kPi) {
			a += 2.0f * kPi;
		}
		return a;
	}

	inline bool Finite(const float* v, int n) {
		for (int i = 0; i < n; i++) {
			if (!(v[i] > -1.0e8f && v[i] < 1.0e8f)) {
				return false;
			}
		}
		return true;
	}

	// The pad as the helicopter reads it, each from -1 to 1
	struct Controls {
		float turn;     // the stick's x: right is +1
		float pitch;    // the stick's y: forward is +1 (the nose goes down and it goes forward)
		float lift;     // the right trigger less the left
	};

	// The stick (x right, y forward, -1 to 1) and the triggers (0 to 1) to Controls: a round dead zone on the stick
	// and a small one on each trigger, the rest spread over the full range, and the stick eased in (half as much
	// at a small push, all of it at a full one) so that small turns can be small
	inline Controls FromPad(float stickX, float stickUp, float rightTrigger, float leftTrigger) {
		Controls c;
		c.turn = 0.0f;
		c.pitch = 0.0f;
		c.lift = 0.0f;
		const float dead = 0.2f;
		if (Finite(&stickX, 1) && Finite(&stickUp, 1)) {
			const float m = sqrtf(stickX * stickX + stickUp * stickUp);
			if (m > dead) {
				const float push = Clamp((m - dead) / (1.0f - dead), 0.0f, 1.0f);
				const float eased = push * (0.5f + 0.5f * push);
				c.turn = Clamp(stickX / m * eased, -1.0f, 1.0f);
				c.pitch = Clamp(stickUp / m * eased, -1.0f, 1.0f);
			}
		}
		const float tDead = 0.08f;
		const float r = Finite(&rightTrigger, 1) ? Clamp((rightTrigger - tDead) / (1.0f - tDead), 0.0f, 1.0f) : 0.0f;
		const float l = Finite(&leftTrigger, 1) ? Clamp((leftTrigger - tDead) / (1.0f - tDead), 0.0f, 1.0f) : 0.0f;
		c.lift = r - l;
		return c;
	}

	// The ground under the skids' corners on this step (front left, front right, back left, back right): whether
	// each found any, and its height
	struct Ground {
		bool hit[4];
		float y[4];
	};

	inline Ground NoGround() {
		Ground g;
		for (int i = 0; i < 4; i++) {
			g.hit[i] = false;
			g.y[i] = 0.0f;
		}
		return g;
	}

	inline Ground FlatGround(float y) {
		Ground g;
		for (int i = 0; i < 4; i++) {
			g.hit[i] = true;
			g.y[i] = y;
		}
		return g;
	}

	struct State {
		float pos[3];
		float vel[3];
		float heading;
		float yawRate;
		float pitch;          // the nose down
		float roll;           // the right side down
		float rotor;          // 0 still, 1 at flying speed
		float rotorAngle;
		bool landed;          // on its skids
		float aboveGround;    // the skids' bottom above the ground (0 landed; 1e9 with no ground under it)
	};

	inline void Start(State& s, const float pos[3], float heading) {
		memset(&s, 0, sizeof(s));
		memcpy(s.pos, pos, sizeof(s.pos));
		s.heading = Wrap(heading);
		s.rotorAngle = kParkedRotor;
		s.landed = true;
	}

	// Where a corner of the skids is below the origin at a tilt: along its left x and the way it faces z
	inline float CornerDrop(float x, float z, float pitch, float roll) {
		const float cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
		return x * sr * cp - kSkidDepth * cp * cr - z * sp;
	}

	// The lowest the origin can be at a tilt with the ground found under the corners: the corner that would go
	// deepest stands on it. False with no ground under any.
	inline bool LowestOrigin(const Ground& g, float pitch, float roll, float* out) {
		bool any = false;
		float best = 0.0f;
		for (int i = 0; i < 4; i++) {
			if (!g.hit[i]) {
				continue;
			}
			const float y = g.y[i] - CornerDrop(kCornerX[i], kCornerZ[i], pitch, roll);
			if (!any || y > best) {
				best = y;
			}
			any = true;
		}
		*out = best;
		return any;
	}

	// The tilt that sits it on the ground under its corners (the nose down, the right side down), each within
	// 0.3 radians; a corner with nothing found under it counts as the highest found
	inline void GroundTilt(const Ground& g, float* pitch, float* roll) {
		float top = 0.0f;
		bool any = false;
		for (int i = 0; i < 4; i++) {
			if (g.hit[i] && (!any || g.y[i] > top)) {
				top = g.y[i];
				any = true;
			}
		}
		*pitch = 0.0f;
		*roll = 0.0f;
		if (!any) {
			return;
		}
		float y[4];
		for (int i = 0; i < 4; i++) {
			y[i] = g.hit[i] ? g.y[i] : top;
		}
		const float front = 0.5f * (y[0] + y[1]), back = 0.5f * (y[2] + y[3]);
		const float left = 0.5f * (y[0] + y[2]), right = 0.5f * (y[1] + y[3]);
		*pitch = Clamp(atan2f(back - front, kSkidFront - kSkidBack), -0.3f, 0.3f);
		*roll = Clamp(atan2f(left - right, 2.0f * kSkidX), -0.3f, 0.3f);
	}

	// A step of the flight. ground: what is under the corners where it is going. engine: someone is in it (the
	// rotor comes up to speed and it answers the pad); without, the rotor runs down and it falls to the ground.
	inline void Step(State& s, const Controls& c, const Tuning& t, float dt, const Ground& g, bool engine) {
		if (!(dt > 0.0f)) {
			return;
		}
		dt = dt > 0.1f ? 0.1f : dt;
		const State before = s;

		// the rotor
		s.rotor = Clamp(s.rotor + (engine ? dt / t.spinUp : -dt / t.spinDown), 0.0f, 1.0f);
		s.rotorAngle = fmodf(s.rotorAngle + s.rotor * t.rotorSpeed * dt, 2.0f * kPi);
		const float power = engine ? Clamp((s.rotor - 0.6f) / 0.4f, 0.0f, 1.0f) : 0.0f;
		const float turn = engine && Finite(&c.turn, 1) ? Clamp(c.turn, -1.0f, 1.0f) : 0.0f;
		const float pitchIn = engine && Finite(&c.pitch, 1) ? Clamp(c.pitch, -1.0f, 1.0f) : 0.0f;
		const float lift = engine && Finite(&c.lift, 1) ? Clamp(c.lift, -1.0f, 1.0f) : 0.0f;

		// how fast along the ground before this step, as a share of the top speed
		const float speed = sqrtf(s.vel[0] * s.vel[0] + s.vel[2] * s.vel[2]);
		const float share = Clamp(speed / t.topSpeed, 0.0f, 1.0f);

		// the turn: Right toward a smaller heading; a little slower at speed, half as fast on the skids, and none
		// until the rotor could lift it
		const float turnTarget = power > 0.0f ? -turn * t.turnRate * (1.0f - 0.35f * share) * (s.landed ? 0.5f : 1.0f) : 0.0f;
		s.yawRate = Approach(s.yawRate, turnTarget, t.turnResponse, dt);
		s.heading = Wrap(s.heading + s.yawRate * dt);

		// the tilt: on the skids it sits on the ground; in the air the stick leans it forward and back, and it
		// banks into a turn, more at speed
		float pitchTarget = 0.0f, rollTarget = 0.0f;
		if (s.landed) {
			GroundTilt(g, &pitchTarget, &rollTarget);
		}
		else {
			pitchTarget = (pitchIn >= 0.0f ? pitchIn : pitchIn * t.backShare) * t.maxPitch * power;
			rollTarget = Clamp(-s.yawRate / t.turnRate, -1.0f, 1.0f) * t.maxRoll * (0.35f + 0.65f * share);
		}
		s.pitch = Approach(s.pitch, pitchTarget, t.tiltResponse, dt);
		s.roll = Approach(s.roll, rollTarget, t.tiltResponse, dt);

		// along the ground: pushed the way the nose leans, held back by the air, sideways most of all
		const float sh = sinf(s.heading), ch = cosf(s.heading);
		float along = s.vel[0] * sh + s.vel[2] * ch;
		float side = s.vel[0] * ch - s.vel[2] * sh;
		if (!s.landed) {
			along += t.accel * (s.pitch / t.maxPitch) * dt;
		}
		const float drag = t.accel / t.topSpeed + (fabsf(pitchIn) < 0.1f ? t.releaseDrag : 0.0f);
		along -= along * Clamp(drag * dt, 0.0f, 1.0f);
		side -= side * Clamp(t.sideDrag * dt, 0.0f, 1.0f);
		if (s.landed) {
			const float k = Clamp(t.groundFriction * dt, 0.0f, 1.0f);
			along -= along * k;
			side -= side * k;
		}
		s.vel[0] = sh * along + ch * side;
		s.vel[2] = ch * along - sh * side;

		// up and down: the climb asked for, eased off near the ground on the way down; without the rotor, it falls
		float lowest = 0.0f;
		const bool ground = LowestOrigin(g, s.pitch, s.roll, &lowest);
		const float above = ground ? s.pos[1] - lowest : 1.0e9f;
		if (power > 0.0f) {
			float target = (lift >= 0.0f ? lift * t.climb : lift * t.sink) * power;
			float response = t.liftResponse;
			if (s.vel[1] < 0.0f && above < t.softFrom) {
				// near the ground the way down is held to less and less, and taken up three times as fast
				const float most = -(80.0f + (t.sink - 80.0f) * Clamp(above / t.softFrom, 0.0f, 1.0f));
				if (target < most) {
					target = most;
					response *= 3.0f;
				}
			}
			s.vel[1] = Approach(s.vel[1], target, response, dt);
		}
		else {
			s.vel[1] -= t.gravity * dt;
		}
		for (int k = 0; k < 3; k++) {
			s.pos[k] += s.vel[k] * dt;
		}

		// on the ground, and under the ceiling
		if (ground) {
			if (s.pos[1] <= lowest) {
				s.pos[1] = lowest;
				if (s.vel[1] < 0.0f) {
					s.vel[1] = 0.0f;
				}
			}
			s.landed = s.pos[1] <= lowest + 0.5f;
			s.aboveGround = s.pos[1] - lowest;
		}
		else {
			s.landed = false;
			s.aboveGround = 1.0e9f;
		}
		if (s.pos[1] > t.ceiling) {
			s.pos[1] = t.ceiling;
			if (s.vel[1] > 0.0f) {
				s.vel[1] = 0.0f;
			}
		}

		// numbers that are not numbers (a bad ground, say) undo the step, and it stops
		if (!Finite(s.pos, 3) || !Finite(s.vel, 3) || !Finite(&s.pitch, 1) || !Finite(&s.roll, 1) || !Finite(&s.yawRate, 1)
			|| !Finite(&s.rotorAngle, 1)) {
			s = before;
			memset(s.vel, 0, sizeof(s.vel));
			s.yawRate = 0.0f;
		}
	}

	// Its rows (left, up, the way it faces) with its heading, the nose down by its pitch and the right side
	// down by its roll
	inline void Rows(const State& s, float rows[3][3]) {
		const float sh = sinf(s.heading), ch = cosf(s.heading);
		const float L[3] = { ch, 0.0f, -sh }, U[3] = { 0.0f, 1.0f, 0.0f }, F[3] = { sh, 0.0f, ch };
		const float cp = cosf(s.pitch), sp = sinf(s.pitch), cr = cosf(s.roll), sr = sinf(s.roll);
		for (int k = 0; k < 3; k++) {
			const float f1 = F[k] * cp - U[k] * sp;
			const float u1 = U[k] * cp + F[k] * sp;
			rows[0][k] = L[k] * cr + u1 * sr;
			rows[1][k] = u1 * cr - L[k] * sr;
			rows[2][k] = f1;
		}
	}

	// The rotor's rows: the body's, turned about its up by the rotor's angle
	inline void RotorRows(const State& s, float rows[3][3]) {
		float b[3][3];
		Rows(s, b);
		const float c = cosf(s.rotorAngle), sn = sinf(s.rotorAngle);
		for (int k = 0; k < 3; k++) {
			rows[0][k] = b[0][k] * c - b[2][k] * sn;
			rows[1][k] = b[1][k];
			rows[2][k] = b[0][k] * sn + b[2][k] * c;
		}
	}

	// A point on it (along its left, up, the way it faces), turned by its heading only, from a position
	inline void PointAt(const float pos[3], float heading, const float local[3], float out[3]) {
		const float sh = sinf(heading), ch = cosf(heading);
		out[0] = pos[0] + local[0] * ch + local[2] * sh;
		out[1] = pos[1] + local[1];
		out[2] = pos[2] - local[0] * sh + local[2] * ch;
	}

	// Where a corner of the skids is (as level), for the line down to the ground under it
	inline void CornerAt(const float pos[3], float heading, int i, float out[3]) {
		const float local[3] = { kCornerX[i], -kSkidDepth, kCornerZ[i] };
		PointAt(pos, heading, local, out);
	}

	// The points that look for walls on the way: the nose, the tail, the rotor's reach ahead, behind and to each
	// side, the cabin's sides, the skids' front and back a little above their bottom, and the rotor's hub. The
	// rotor's reach looks along the ground only (kProbeLevel): parked by a wall or under a tree its blades may
	// reach into them, and going straight up or down from there is not stopped; the hub stops it under a bridge.
	static const int kProbes = 11;
	static const float kProbe[kProbes][3] = {
		{ 0.0f, -80.0f, 160.0f },
		{ 0.0f, -10.0f, -430.0f },
		{ 0.0f, 42.0f, 340.0f },
		{ 0.0f, 42.0f, -340.0f },
		{ 340.0f, 42.0f, 0.0f },
		{ -340.0f, 42.0f, 0.0f },
		{ 60.0f, -70.0f, 40.0f },
		{ -60.0f, -70.0f, 40.0f },
		{ 0.0f, -130.0f, 145.0f },
		{ 0.0f, -130.0f, -125.0f },
		{ 0.0f, 55.0f, 0.0f },
	};
	static const bool kProbeLevel[kProbes] = { false, false, true, true, true, true, false, false, false, false, false };

	// A probe's line for a step: from where it was to where it is (for the rotor's reach, at the height it was)
	inline void ProbeLine(int i, const float fromPos[3], float fromHeading, const float toPos[3], float toHeading, float a[3], float b[3]) {
		PointAt(fromPos, fromHeading, kProbe[i], a);
		PointAt(toPos, toHeading, kProbe[i], b);
		if (kProbeLevel[i]) {
			b[1] = a[1];
		}
	}

	// A wall in the way of a step: the move cut short where the first point met it (2 units short), the speed into
	// the wall taken off (with a little of it back as a bounce), and the turn of the step undone
	inline void HitWall(State& s, const float before[3], float beforeHeading, float fraction, const float normal[3], float bounce) {
		const float move[3] = { s.pos[0] - before[0], s.pos[1] - before[1], s.pos[2] - before[2] };
		const float len = sqrtf(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]);
		const float keep = len > 1.0e-3f ? Clamp(fraction - 2.0f / len, 0.0f, 1.0f) : 0.0f;
		for (int k = 0; k < 3; k++) {
			s.pos[k] = before[k] + move[k] * keep;
		}
		const float vn = s.vel[0] * normal[0] + s.vel[1] * normal[1] + s.vel[2] * normal[2];
		if (vn < 0.0f) {
			for (int k = 0; k < 3; k++) {
				s.vel[k] -= (1.0f + bounce) * vn * normal[k];
			}
		}
		s.heading = beforeHeading;
		s.yawRate = 0.0f;
	}

	// Is someone standing at p close enough to get in, and how far from the cabin (0 against it)? From the side
	// or in front; a little below the skids (a kerb) to on top of it.
	inline bool InReach(const float pos[3], float heading, const float p[3], float reach, float* away) {
		const float d[3] = { p[0] - pos[0], p[1] - pos[1], p[2] - pos[2] };
		const float sh = sinf(heading), ch = cosf(heading);
		const float x = d[0] * ch - d[2] * sh;
		const float z = d[0] * sh + d[2] * ch;
		const float feet = d[1] + kSkidDepth;
		if (!(feet > -60.0f && feet < kCabinHeight + 60.0f)) {
			return false;
		}
		float dx = fabsf(x) - kCabinHalfWidth;
		dx = dx > 0.0f ? dx : 0.0f;
		const float dz = z > kCabinFront ? z - kCabinFront : (z < kCabinBack ? kCabinBack - z : 0.0f);
		const float dist = sqrtf(dx * dx + dz * dz);
		if (!(dist <= reach)) {
			return false;
		}
		if (away) {
			*away = dist;
		}
		return true;
	}

	// The places to get out at, at the skids' bottom: beside the cabin's left door, the right, in front of the
	// nose, under the tail
	static const int kOutSpots = 4;
	inline void OutSpot(const float pos[3], float heading, int which, float out[3]) {
		static const float xs[kOutSpots] = { kCabinHalfWidth + 55.0f, -(kCabinHalfWidth + 55.0f), 0.0f, 0.0f };
		static const float zs[kOutSpots] = { 40.0f, 40.0f, kCabinFront + 60.0f, kCabinBack - 60.0f };
		const int i = which < 0 ? 0 : (which >= kOutSpots ? kOutSpots - 1 : which);
		const float local[3] = { xs[i], -kSkidDepth, zs[i] };
		PointAt(pos, heading, local, out);
	}

	// How much stricter far detail is at a height above the ground: none up to 300, all of most from 3000 up
	inline float FarDetailScale(float aboveGround, float most) {
		if (!(most > 1.0f) || !(aboveGround > 300.0f)) {
			return 1.0f;
		}
		const float share = Clamp((aboveGround - 300.0f) / 2700.0f, 0.0f, 1.0f);
		return 1.0f + (Clamp(most, 1.0f, 8.0f) - 1.0f) * share;
	}

	// Its sound: Hawaii's helicopter loop on its body while the rotor turns, louder and higher as the rotor spins up.
	// In percent of the loop as it starts (full loudness, its own pitch).
	struct Sound {
		float volume;
		float pitch;
	};
	inline Sound SoundFor(float rotor) {
		const float r = rotor > 0.0f ? (rotor < 1.0f ? rotor : 1.0f) : 0.0f;      // NaN: still
		Sound s;
		s.volume = 30.0f + 70.0f * r;
		s.pitch = 40.0f + 60.0f * r;
		return s;
	}

	// What to tell the game on a frame: start the loop once the rotor turns, give it its level again when that has
	// moved kSoundStep points and kSoundEvery seconds have passed (or any amount after a second), stop it once the
	// rotor is still
	enum SoundDo { kSoundNothing = 0, kSoundStart, kSoundSet, kSoundStop };
	static const float kSoundStep = 3.0f;
	static const float kSoundEvery = 0.15f;
	struct SoundTrack {
		bool playing;
		float volume, pitch;  // as last told
		float since;          // seconds since then
	};
	inline SoundTrack NoSound() {
		SoundTrack t;
		t.playing = false;
		t.volume = 0.0f;
		t.pitch = 0.0f;
		t.since = 0.0f;
		return t;
	}
	inline SoundDo SoundStep(SoundTrack& t, float rotor, float dt, Sound* told) {
		if (dt > 0.0f && dt < 10.0f) {
			t.since += dt;
		}
		const bool turning = rotor > 0.001f;                                        // NaN: still
		const Sound s = SoundFor(rotor);
		if (!t.playing) {
			if (!turning) {
				return kSoundNothing;
			}
			t.playing = true;
		}
		else if (!turning) {
			t = NoSound();
			*told = s;
			return kSoundStop;
		}
		else {
			const float dv = fabsf(s.volume - t.volume), dp = fabsf(s.pitch - t.pitch);
			const float moved = dv > dp ? dv : dp;
			if (!((moved >= kSoundStep && t.since >= kSoundEvery) || (moved > 0.01f && t.since >= 1.0f))) {
				return kSoundNothing;
			}
			*told = s;
			t.volume = s.volume;
			t.pitch = s.pitch;
			t.since = 0.0f;
			return kSoundSet;
		}
		*told = s;
		t.volume = s.volume;
		t.pitch = s.pitch;
		t.since = 0.0f;
		return kSoundStart;
	}

	// The pad spot from the ini: "x y z heading" (degrees); false when it is not four numbers
	inline bool ParseSpot(const char* text, float pos[3], float* heading) {
		if (!text) {
			return false;
		}
		float v[4];
		const char* p = text;
		for (int i = 0; i < 4; i++) {
			while (*p == ' ' || *p == '\t' || *p == ',') {
				p++;
			}
			char* end = 0;
			const double d = strtod(p, &end);
			if (end == p || !(d > -1.0e6 && d < 1.0e6)) {
				return false;
			}
			v[i] = (float)d;
			p = end;
		}
		while (*p == ' ' || *p == '\t') {
			p++;
		}
		if (*p != 0) {
			return false;
		}
		pos[0] = v[0];
		pos[1] = v[1];
		pos[2] = v[2];
		*heading = v[3] * kPi / 180.0f;
		return true;
	}
}
