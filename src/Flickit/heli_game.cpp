#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "heli.h"
#include "heli_game.h"
#include "drive_game.h"
#include "fardetail_game.h"
#include "flickit_heli_qb.h"
#include "config.h"
#include "flickit.h"
#include "flickit_game.h"
#include "game.h"
#include "worldmap_game.h"
#include "patch.h"
#include "QB/CFuncs.h"
#include "QB/LazyStruct.h"
#include "Logger/Logger.h"

#define FLICKIT_SECTION "Flickit"

namespace HeliGame {
	/******************************************************************/
	/*                                                                */
	/*  The game's own functions and places                           */
	/*                                                                */
	/******************************************************************/

	using Game::ResolveToObject;
	using Game::GetComponent;
	using Game::kSkaterCorePhysics;
	using Game::GetGlobalArray;
	using Game::ArrayStructure;
	using Game::StructChecksum;
	using Game::StructAddVector;
	using Game::ParseQBFromMemory;
	using Game::RunGameScript;
	using Game::RunScriptOf;
	using Game::Expect;

	// CVehicleComponent's table of functions: its delete (slot 0) and its update (slot 1). The car he rides in while
	// he flies gets Flickit's update in their place, and its delete is watched for; any other car is the game's.
	static void** const kVehicleTable = (void**)0x0063058C;
	typedef void*(__thiscall* VehicleDelete_t)(void* vehicle, int flags);
	typedef void(__thiscall* VehicleUpdate_t)(void* vehicle);
	static const VehicleDelete_t kVehicleDelete = (VehicleDelete_t)0x0045FAB0;
	static const VehicleUpdate_t kVehicleUpdate = (VehicleUpdate_t)0x0045F750;
	// CVehicleComponent: the skater glued to it, at its object's place, with its matrix and its speed (the end
	// of its update, 0x0045A8A0; his seat's place and animation only for a car that shows him)
	typedef void(__thiscall* GlueSkater_t)(void* vehicle);
	static const GlueSkater_t kGlueSkater = (GlueSkater_t)0x0045A8A0;
	// Script::CStruct::GetText: a text in a structure (a node's model)
	typedef bool(__thiscall* StructText_t)(void* s, uint32_t name, const char** out, int assertIfMissing);
	static const StructText_t StructText = (StructText_t)0x00410CE0;
	// CFeeler, the game's line into the level: its ends, what it ignores, and whether it hits (the moving objects
	// too or not); after a hit, where and the face's normal there (drive_game.cpp's crashes use it the same way)
	typedef void(__thiscall* FeelerLine_t)(void* feeler, const float* start, const float* end);
	static const FeelerLine_t FeelerLine = (FeelerLine_t)0x005396C0;
	typedef void(__thiscall* FeelerIgnore_t)(void* feeler, uint32_t ignore, uint32_t ignore2);
	static const FeelerIgnore_t FeelerIgnore = (FeelerIgnore_t)0x005395F0;
	typedef bool(__thiscall* FeelerHit_t)(void* feeler, int movables, int distant);
	static const FeelerHit_t FeelerHit = (FeelerHit_t)0x005397E0;

	enum {
		// an object: where it is, its matrix (left, up, the way it faces, a fourth row), its speed, the matrix it is
		// drawn with
		OBJECT_POSITION = 0x40,
		OBJECT_MATRIX = 0x60,
		OBJECT_VELOCITY = 0xA0,
		OBJECT_DISPLAY_MATRIX = 0xB0,
		COMPONENT_OBJECT = 0x0C,        // a component's object
		// CVehicleComponent: its body's place and matrix, its momentum, its spin's, its speed (what its camera
		// follows, 0x00456E2A) and spin, how many wheels are on the ground (its camera turns after it only with two
		// or more, 0x00456E8C), how many it has, the skater glued to it (its Finalize, 0x0045E726)
		VEHICLE_POS = 0x18,
		VEHICLE_MOMENTUM = 0x28,
		VEHICLE_SPIN_MOMENTUM = 0x48,
		VEHICLE_MATRIX = 0x64,
		VEHICLE_VELOCITY = 0xA4,
		VEHICLE_SPIN = 0xB4,
		VEHICLE_CONTACTS = 0x114,
		VEHICLE_WHEEL_COUNT = 0x190,
		VEHICLE_SKATER = 0x1324,
		// the skater's physics' feeler, and the place it hit and the face's normal
		CORE_FEELER = 0xA8,
		FEELER_POINT = 0x78,
		FEELER_NORMAL = 0x88,
		// the input component: its picture of the pad from +0x20, a button every 0x20 (its first byte "is down"),
		// and the movement stick past the game's dead zone, -1 to 1 (0x0051B0CB: down is +)
		INPUT_UP = 0x20,
		INPUT_DOWN = 0x40,
		INPUT_LEFT = 0x60,
		INPUT_RIGHT = 0x80,
		INPUT_L2 = 0xC0,
		INPUT_R2 = 0x120,
		INPUT_TRIANGLE = 0x1A0,
		INPUT_STICK_X = 0x238,
		INPUT_STICK_Y = 0x23C,
		INPUT_DISABLED = 0x498,
		INPUT_NET_DISABLED = 0x499,
	};

	// (what game.h has is checked there: Game::Ready)
	static const Expect kExpect[] = {
		{ 0x0063058C, 4, { 0xB0, 0xFA, 0x45, 0x00 }, "CVehicleComponent's table: its delete" },
		{ 0x00630590, 4, { 0x50, 0xF7, 0x45, 0x00 }, "CVehicleComponent's table: its update" },
		{ 0x0045FAB0, 16, { 0x56, 0x8B, 0xF1, 0xE8, 0xF8, 0xFB, 0xFF, 0xFF, 0xF6, 0x44, 0x24, 0x08, 0x01, 0x74, 0x0C, 0x8B }, "CVehicleComponent: its delete" },
		{ 0x0045F750, 16, { 0x83, 0xEC, 0x10, 0x53, 0x56, 0x8B, 0xF1, 0x33, 0xDB, 0x38, 0x9E, 0x20, 0x13, 0x00, 0x00, 0x88 }, "CVehicleComponent::Update" },
		{ 0x0045A8A0, 16, { 0x83, 0xEC, 0x24, 0x56, 0x8B, 0xF1, 0x8B, 0x46, 0x0C, 0xD9, 0x40, 0x70, 0xD8, 0x8E, 0xE0, 0x12 }, "CVehicleComponent: the skater glued to it" },
		{ 0x0045A949, 6, { 0x8B, 0x86, 0x24, 0x13, 0x00, 0x00 }, "the skater glued to it: the skater it has" },
		{ 0x0045E726, 6, { 0x89, 0x86, 0x24, 0x13, 0x00, 0x00 }, "CVehicleComponent::Finalize: the skater it has" },
		{ 0x00456E2A, 6, { 0xD9, 0x86, 0xA4, 0x00, 0x00, 0x00 }, "the car's camera: the car's speed" },
		{ 0x00456E8C, 7, { 0x83, 0xBE, 0x14, 0x01, 0x00, 0x00, 0x02 }, "the car's camera: its wheels on the ground" },
		{ 0x00410CE0, 12, { 0x56, 0x57, 0x8B, 0x7C, 0x24, 0x0C, 0x8D, 0x44, 0x24, 0x0C, 0x50, 0x6A }, "CStruct::GetText" },
		{ 0x005396C0, 14, { 0x8B, 0x44, 0x24, 0x04, 0xD9, 0x00, 0xD9, 0x19, 0xD9, 0x40, 0x04, 0xD9, 0x59, 0x04 }, "CFeeler: its line" },
		{ 0x005395F0, 14, { 0x66, 0x8B, 0x44, 0x24, 0x04, 0x66, 0x8B, 0x54, 0x24, 0x08, 0x66, 0x89, 0x41, 0x4C }, "CFeeler: what it ignores" },
		{ 0x005397E0, 14, { 0x83, 0xEC, 0x28, 0x53, 0x55, 0x56, 0x8B, 0xF1, 0x57, 0x8D, 0x4C, 0x24, 0x18, 0xE8 }, "CFeeler: does it hit" },
		{ 0x005398AD, 9, { 0x80, 0x7C, 0x24, 0x3C, 0x00, 0x88, 0x44, 0x24, 0x13 }, "CFeeler: the moving objects or not" },
		{ 0x00539921, 6, { 0xD9, 0x46, 0x34, 0xD9, 0x5E, 0x78 }, "CFeeler: the place it hit" },
		{ 0x0053993F, 9, { 0xD9, 0x45, 0x00, 0xD9, 0x9E, 0x88, 0x00, 0x00, 0x00 }, "CFeeler: the face's normal" },
		{ 0x00560302, 10, { 0x02, 0x00, 0x00, 0x8D, 0xBE, 0xA8, 0x00, 0x00, 0x00, 0x51 }, "the skater's line test: its feeler" },
		{ 0x0041F101, 5, { 0x3D, 0xC7, 0x37, 0x49, 0x71 }, "CObject: Obj_SwitchScript" },
		{ 0x004382B4, 5, { 0x68, 0x04, 0xF8, 0x62, 0x00 }, "Obj_LockToObject: Off" },
	};

	/******************************************************************/
	/*                                                                */
	/*  State                                                         */
	/*                                                                */
	/******************************************************************/

	struct Names {
		uint32_t body, rotor;                  // the level's helicopter and its rotor
		uint32_t bodyParam, rotorParam;
		uint32_t playerVehicle, vehicle;
		uint32_t nodeArray, className, name, model, skeletonName, car;
		uint32_t setup, policeSetup, pos, cameraHeight, cameraDistance;
		uint32_t parkScript, boardScript, exitScript, promptScript, promptOffScript, landFirstScript;
		uint32_t soundOnScript, soundSetScript, soundOffScript, volParam, pitchParam;
	};
	static Names s_n;

	// [Flickit] settings
	static bool s_on = true;
	static bool s_offWhenOut = false;        // Heli=0 read again while he flies: it goes off once he is out
	static Heli::Tuning s_tuning;
	static float s_pad[3] = { 1650.0f, -75.0f, 4050.0f };          // the ground it stands on at the level's start
	static float s_padHeading = -135.0f * Heli::kPi / 180.0f;      // its nose toward the Jersey start
	static float s_cameraHeight = 260.0f;
	static float s_cameraDistance = 950.0f;
	static float s_farDetailMost = 2.0f;
	static bool s_soundOn = true;            // HeliSound: Hawaii's helicopter loop on it while its rotor turns
	static const float kReach = 120.0f;

	static int s_ready = 0;                  // 1: the game is as expected, -1: not
	static int s_parsed = 0;                 // 1: the game has the scripts, -1: it did not take them
	static bool s_cfuncs = false;
	static bool s_hooked = false;            // the car's update and delete are Flickit's

	static Game::LevelKey s_level = { 0, 0, 0, 0 };
	static bool s_found = false;             // this level has the helicopter
	static uint8_t* s_body = 0;              // its object and its rotor's, as last parked
	static uint8_t* s_rotor = 0;
	static Heli::State s_state;
	static Heli::SoundTrack s_sound = Heli::NoSound();     // its loop, as last told to the game (on s_body)
	static int s_soundsTold = 0;
	static Heli::Ground s_ground;            // under its corners, as last looked at
	static bool s_flying = false;            // he is in it: from Flickit_HeliPlace to Flickit_HeliLeave (or the end of
	                                         // the car he rides in)
	static void* volatile s_carrier = 0;     // that car's CVehicleComponent while he flies
	static bool s_boarding = false;          // Circle ran Flickit_HeliBoard and he is not in yet
	static uint32_t s_boardedAt = 0;
	static bool s_prompt = false;            // "Press Circle to fly." is up
	static uint32_t s_promptSeen = 0;
	static const uint32_t kPromptLingerMs = 400;
	static bool s_down = false;              // Circle on the frame before
	static bool s_released = true;
	static bool s_triWas = true;             // Triangle on the frame before (down: it has to be let go first)
	static uint32_t s_toldLand = 0;
	static float s_away = 1.0e9f;            // how far from the cabin he is on this frame, if he could get in
	static Game::FrameTimer s_timer;
	static float s_sticks[4];                // the controller's stick and triggers (Sticks), and when
	static uint32_t s_sticksAt = 0;
	static float s_out[3];                   // where he gets out (Flickit_HeliLeave for Flickit_HeliOut)
	static bool s_outSet = false;
	static const char* s_ended = 0;          // why a flight ended without getting out, for the log
	static uint32_t s_flightStart = 0;
	static float s_highest = 0.0f;           // how high the flight went, for the log
	static float s_fastest = 0.0f;
	static int s_wallsTold = 0;

	static void Note(const char* format, ...) STR_PRINTF(1, 2);
	static void Note(const char* format, ...) {
		va_list args;
		va_start(args, format);
		Game::NoteV(format, args);
		va_end(args);
	}

	static void InitNames() {
		s_n.body = Flickit::NameChecksum("LO_Fluff_Chopper");
		s_n.rotor = Flickit::NameChecksum("LO_Fluff_Chopper_Rotors");
		s_n.bodyParam = Flickit::NameChecksum("body");
		s_n.rotorParam = Flickit::NameChecksum("rotor");
		s_n.playerVehicle = Flickit::NameChecksum("PlayerVehicle");
		s_n.vehicle = Flickit::NameChecksum("Vehicle");
		s_n.nodeArray = Flickit::NameChecksum("NodeArray");
		s_n.className = Flickit::NameChecksum("Class");
		s_n.name = Flickit::NameChecksum("Name");
		s_n.model = Flickit::NameChecksum("model");
		s_n.skeletonName = Flickit::NameChecksum("SkeletonName");
		s_n.car = Flickit::NameChecksum("car");
		s_n.setup = Flickit::NameChecksum("setup");
		s_n.policeSetup = Flickit::NameChecksum("PoliceCarSetup");
		s_n.pos = Flickit::NameChecksum("pos");
		s_n.cameraHeight = Flickit::NameChecksum("camera_height");
		s_n.cameraDistance = Flickit::NameChecksum("camera_distance");
		s_n.parkScript = Flickit::NameChecksum("Flickit_HeliPark");
		s_n.boardScript = Flickit::NameChecksum("Flickit_HeliBoard");
		s_n.exitScript = Flickit::NameChecksum("Flickit_HeliExit");
		s_n.promptScript = Flickit::NameChecksum("Flickit_HeliPrompt");
		s_n.promptOffScript = Flickit::NameChecksum("Flickit_HeliPromptOff");
		s_n.landFirstScript = Flickit::NameChecksum("Flickit_HeliLandFirst");
		s_n.soundOnScript = Flickit::NameChecksum("Flickit_HeliSoundOn");
		s_n.soundSetScript = Flickit::NameChecksum("Flickit_HeliSoundSet");
		s_n.soundOffScript = Flickit::NameChecksum("Flickit_HeliSoundOff");
		s_n.volParam = Flickit::NameChecksum("vol");
		s_n.pitchParam = Flickit::NameChecksum("pitch");
	}

	/******************************************************************/
	/*                                                                */
	/*  The car he rides in                                           */
	/*                                                                */
	/******************************************************************/

	// Rows into an object's matrix and the one it is drawn with (the fourth row as it is)
	static void PutRows(uint8_t* obj, const float rows[3][3]) {
		float* m = (float*)(obj + OBJECT_MATRIX);
		float* d = (float*)(obj + OBJECT_DISPLAY_MATRIX);
		for (int k = 0; k < 3; k++) {
			for (int i = 0; i < 3; i++) {
				m[k * 4 + i] = rows[k][i];
				d[k * 4 + i] = rows[k][i];
			}
			m[k * 4 + 3] = 0.0f;
			d[k * 4 + 3] = 0.0f;
		}
	}

	// The car where the helicopter is (level, facing its way), going as fast, with its wheels on the ground for its
	// camera, its own body still; and him glued to it as the game glues him to any car
	static void CarrierFrame(uint8_t* vehicle) {
		uint8_t* obj = *(uint8_t* const*)(vehicle + COMPONENT_OBJECT);
		if (!obj || !Heli::Finite(s_state.pos, 3) || !Heli::Finite(s_state.vel, 3)) {
			return;
		}
		const float sh = sinf(s_state.heading), ch = cosf(s_state.heading);
		const float rows[3][3] = { { ch, 0.0f, -sh }, { 0.0f, 1.0f, 0.0f }, { sh, 0.0f, ch } };
		memcpy(obj + OBJECT_POSITION, s_state.pos, sizeof(s_state.pos));
		memcpy(obj + OBJECT_VELOCITY, s_state.vel, sizeof(s_state.vel));
		PutRows(obj, rows);
		memcpy(vehicle + VEHICLE_POS, s_state.pos, sizeof(s_state.pos));
		float* m = (float*)(vehicle + VEHICLE_MATRIX);
		for (int k = 0; k < 3; k++) {
			for (int i = 0; i < 3; i++) {
				m[k * 4 + i] = rows[k][i];
			}
			m[k * 4 + 3] = 0.0f;
		}
		memcpy(vehicle + VEHICLE_VELOCITY, s_state.vel, sizeof(s_state.vel));
		memset(vehicle + VEHICLE_SPIN, 0, 3 * sizeof(float));
		memset(vehicle + VEHICLE_MOMENTUM, 0, 3 * sizeof(float));
		memset(vehicle + VEHICLE_SPIN_MOMENTUM, 0, 3 * sizeof(float));
		const int wheels = *(const int*)(vehicle + VEHICLE_WHEEL_COUNT);
		*(int*)(vehicle + VEHICLE_CONTACTS) = wheels >= 2 && wheels <= 8 ? wheels : 4;
		if (*(void* const*)(vehicle + VEHICLE_SKATER)) {
			kGlueSkater(vehicle);
		}
	}

	// In CVehicleComponent's table: the car he rides in is Flickit's to move (and stays where it is between his
	// getting out and its end); any other car goes on as the game's. this in ecx, nothing on the stack, plain ret.
	static void __fastcall VehicleUpdateHook(uint8_t* vehicle, void* /*edx*/) {
		if (vehicle && vehicle == (uint8_t*)s_carrier) {
			if (s_flying) {
				CarrierFrame(vehicle);
			}
			return;
		}
		kVehicleUpdate(vehicle);
	}

	// In CVehicleComponent's table: its delete. The end of the car he rides in ends the flight (a restart, a goal
	// that gives him a car of its own). this in ecx, the flags on the stack: ret 4.
	static void* __fastcall VehicleDeleteHook(uint8_t* vehicle, void* /*edx*/, int flags) {
		if (vehicle && vehicle == (uint8_t*)s_carrier) {
			s_carrier = 0;
			if (s_flying) {
				s_flying = false;
				s_ended = "the car he rode in went";
			}
		}
		return kVehicleDelete(vehicle, flags);
	}

	static void Hook() {
		if (s_hooked) {
			return;
		}
		patchDWord((void*)&kVehicleTable[0], (uint32_t)(uintptr_t)&VehicleDeleteHook);
		patchDWord((void*)&kVehicleTable[1], (uint32_t)(uintptr_t)&VehicleUpdateHook);
		s_hooked = kVehicleTable[0] == (void*)&VehicleDeleteHook && kVehicleTable[1] == (void*)&VehicleUpdateHook;
		if (!s_hooked) {
			Note("Heli: the car's table did not take Flickit's update; the helicopter is off\n");
		}
	}

	/******************************************************************/
	/*                                                                */
	/*  Checks and scripts                                            */
	/*                                                                */
	/******************************************************************/

	static bool Ready() {
		if (s_ready == 0) {
			s_ready = 1;
			if (!Game::Ready()) {
				Game::Note("Heli: the game's code is not what was expected; the helicopter is off\n");
				s_ready = -1;
			}
			for (size_t i = 0; i < sizeof(kExpect) / sizeof(kExpect[0]); i++) {
				if (!Game::Matches(kExpect[i])) {
					Game::Note("Heli: the game's code at %08X (%s) is not what was expected; the helicopter is off\n",
						kExpect[i].address, kExpect[i].what);
					s_ready = -1;
				}
			}
			InitNames();
			if (s_n.playerVehicle != 0x824C6A24 || s_n.vehicle != 0xE47F1B79) {
				Log::TypedLog(CHN_SDL, "Heli: the checksums of names are not the game's; the helicopter is off\n");
				s_ready = -1;
			}
			if (!s_cfuncs) {
				Log::TypedLog(CHN_SDL, "Heli: the script commands are not there; the helicopter is off\n");
				s_ready = -1;
			}
			if (s_ready > 0) {
				Hook();
				if (!s_hooked) {
					s_ready = -1;
				}
			}
		}
		return s_ready > 0;
	}

	// The scripts of heli.q, given to the game once (it keeps its own copy of each script)
	static bool Parsed() {
		if (s_parsed == 0) {
			static uint8_t data[sizeof(flickit_heli_qb)];
			memcpy(data, flickit_heli_qb, sizeof(data));
			ParseQBFromMemory("scripts\\flickit\\heli.qb", data, 1);
			if (Game::IsScript(s_n.boardScript) && Game::IsScript(s_n.exitScript) && Game::IsScript(s_n.parkScript)) {
				s_parsed = 1;
				Note("Heli: on; top speed %.0f, the pad at (%.0f %.0f %.0f) facing %.0f degrees, camera %.0f up and %.0f back, far detail %.0f%% "
					"as strict 3000 up, sound %s; the game has Flickit's helicopter scripts (%u bytes)\n", s_tuning.topSpeed, s_pad[0], s_pad[1], s_pad[2],
					s_padHeading * 180.0f / Heli::kPi, s_cameraHeight, s_cameraDistance, s_farDetailMost * 100.0f, s_soundOn ? "on" : "off",
					(unsigned)sizeof(data));
			}
			else {
				s_parsed = -1;
				Log::TypedLog(CHN_SDL, "Heli: the game did not take Flickit's helicopter scripts; the helicopter is off\n");
			}
		}
		return s_parsed > 0;
	}

	/******************************************************************/
	/*                                                                */
	/*  The level                                                     */
	/*                                                                */
	/******************************************************************/

	// Does the line hit the level itself, and where, and the face's normal there? Not its moving objects: the
	// helicopter's own collision moves with it. Through the skater's physics' feeler, as its own line test.
	static bool LevelHit(uint8_t* feeler, const float from[3], const float to[3], float point[3], float normal[3]) {
		if (!feeler || !Heli::Finite(from, 3) || !Heli::Finite(to, 3)) {
			return false;
		}
		const float a[4] = { from[0], from[1], from[2], 1.0f };
		const float b[4] = { to[0], to[1], to[2], 1.0f };
		FeelerLine(feeler, a, b);
		FeelerIgnore(feeler, 0x10, 0);
		if (!FeelerHit(feeler, 0, 0)) {
			return false;
		}
		const float* p = (const float*)(feeler + FEELER_POINT);
		const float* n = (const float*)(feeler + FEELER_NORMAL);
		if (!Heli::Finite(p, 3) || !Heli::Finite(n, 3)) {
			return false;
		}
		const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
		if (!(len > 1.0e-4f)) {
			return false;
		}
		memcpy(point, p, 3 * sizeof(float));
		for (int k = 0; k < 3; k++) {
			normal[k] = n[k] / len;
		}
		return true;
	}

	static uint8_t* FeelerOf(uint8_t* skater) {
		uint8_t* core = skater ? (uint8_t*)GetComponent(skater, kSkaterCorePhysics) : 0;
		return core ? core + CORE_FEELER : 0;
	}

	// The ground under the skids' corners with it at pos: from a little above each corner (so a bridge over it does
	// not count) down a long way
	static void LookAtGround(uint8_t* feeler, const float pos[3], float heading) {
		for (int i = 0; i < 4; i++) {
			float corner[3];
			Heli::CornerAt(pos, heading, i, corner);
			const float from[3] = { corner[0], corner[1] + 60.0f, corner[2] };
			const float to[3] = { corner[0], corner[1] - 30000.0f, corner[2] };
			float p[3], n[3];
			s_ground.hit[i] = LevelHit(feeler, from, to, p, n);
			s_ground.y[i] = s_ground.hit[i] ? p[1] : 0.0f;
		}
	}

	// The helicopter and its rotor where the flight has them
	static void PlaceObjects() {
		float rows[3][3];
		if (s_body) {
			Heli::Rows(s_state, rows);
			memcpy(s_body + OBJECT_POSITION, s_state.pos, sizeof(s_state.pos));
			PutRows(s_body, rows);
		}
		if (s_rotor) {
			Heli::RotorRows(s_state, rows);
			memcpy(s_rotor + OBJECT_POSITION, s_state.pos, sizeof(s_state.pos));
			PutRows(s_rotor, rows);
		}
	}

	// The level's helicopter and rotor, theirs no more: their scripts stopped (the loop over the level, the rotor's
	// lock to the helicopter and its spin), and put where it stands
	static void Park(uint8_t* body, uint8_t* rotor) {
		s_body = body;
		s_rotor = rotor;
		s_sound = Heli::NoSound();               // a sound of ours went with the object it was on
		Script::LazyStruct* p = Script::LazyStruct::s_create();
		bool ran = false;
		if (p) {
			p->AddChecksum(s_n.bodyParam, s_n.body);
			p->AddChecksum(s_n.rotorParam, s_n.rotor);
			ran = RunScriptOf(s_n.parkScript, p, 0);
			Script::LazyStruct::s_free(p);
		}
		PlaceObjects();
		Note("Heli: %s the level's helicopter (%s); it stands at (%.0f %.0f %.0f) facing %.0f degrees\n",
			ran ? "took" : "could not run Flickit_HeliPark to take", rotor ? "and its rotor" : "its rotor is not there",
			s_state.pos[0], s_state.pos[1] - Heli::kSkidDepth, s_state.pos[2], s_state.heading * 180.0f / Heli::kPi);
	}

	static void PromptOff() {
		if (s_prompt) {
			RunGameScript(s_n.promptOffScript, 0, 0, 0);
			s_prompt = false;
		}
	}

	// A new level: is the helicopter in it? It stands on its pad (a step settles it on the ground found there).
	static void NewLevel() {
		s_found = false;
		s_body = 0;
		s_rotor = 0;
		s_sound = Heli::NoSound();
		s_flying = false;
		s_carrier = 0;
		s_boarding = false;
		s_prompt = false;
		s_outSet = false;
		if (!ResolveToObject(s_n.body)) {
			return;
		}
		s_found = true;
		const float pos[3] = { s_pad[0], s_pad[1] + Heli::kSkidDepth, s_pad[2] };
		Heli::Start(s_state, pos, s_padHeading);
		s_state.landed = false;         // so that the first steps find the ground under it
		s_ground = Heli::FlatGround(s_pad[1]);
	}

	// A car model that is loaded now, for the car he rides in: the model of a car of the level that is there (the
	// NJ police car's if it is). Any car's does: it is hidden; the game takes its wheels from the bones of the car's
	// skeleton, which a bus or a boat does not have (drive_game.cpp's FindCars reads the nodes the same way).
	static bool LoadedCarModel(char* out, size_t size) {
		out[0] = 0;
		void* nodes = GetGlobalArray(s_n.nodeArray, 0);
		const uint32_t count = nodes ? *(const uint32_t*)((const uint8_t*)nodes + 8) : 0;
		bool police = false;
		for (uint32_t i = 0; i < count && i < 100000 && !police; i++) {
			void* node = ArrayStructure(nodes, i);
			uint32_t cls = 0, name = 0, skeleton = s_n.car;
			const char* model = 0;
			if (!node || !StructChecksum(node, s_n.className, &cls, 0) || cls != s_n.vehicle) {
				continue;
			}
			StructChecksum(node, s_n.skeletonName, &skeleton, 0);
			if (skeleton != s_n.car || !StructChecksum(node, s_n.name, &name, 0) || !name || !StructText(node, s_n.model, &model, 0) || !model
				|| !model[0] || strlen(model) >= size) {
				continue;
			}
			// there now (its model loaded), and not a stand-in without wheels
			if (!ResolveToObject(name) || strstr(model, "skitchnode")) {
				continue;
			}
			if (!out[0] || strstr(model, "policecar_nj")) {
				Str::Copy(out, size, model);
				police = strstr(model, "policecar_nj") != 0;
			}
		}
		return out[0] != 0;
	}

	/******************************************************************/
	/*                                                                */
	/*  The frame                                                     */
	/*                                                                */
	/******************************************************************/

	// The pad: the controller's stick and triggers when it has been read lately and is not left alone, else the
	// game's own picture of the pad (the movement stick past its dead zone, or the d-pad; R2 up, L2 down: the keyboard).
	// Nothing while a script has taken the controls away or the map has the pad.
	static Heli::Controls ReadPad(const uint8_t* input) {
		Heli::Controls none;
		none.turn = 0.0f;
		none.pitch = 0.0f;
		none.lift = 0.0f;
		if (!input || input[INPUT_DISABLED] != 0 || input[INPUT_NET_DISABLED] != 0 || WorldMapGame::PadBlank()) {
			return none;
		}
		if (s_sticksAt && GetTickCount() - s_sticksAt < 250) {
			const Heli::Controls c = Heli::FromPad(s_sticks[0], s_sticks[1], s_sticks[2], s_sticks[3]);
			if (c.turn != 0.0f || c.pitch != 0.0f || c.lift != 0.0f) {
				return c;
			}
			// the controller left alone: the keyboard may be flying it
		}
		float x = *(const float*)(input + INPUT_STICK_X);
		float up = -*(const float*)(input + INPUT_STICK_Y);
		if (!Heli::Finite(&x, 1) || !Heli::Finite(&up, 1)) {
			x = 0.0f;
			up = 0.0f;
		}
		if (fabsf(x) < 0.05f && fabsf(up) < 0.05f) {
			x = (input[INPUT_RIGHT] ? 1.0f : 0.0f) - (input[INPUT_LEFT] ? 1.0f : 0.0f);
			up = (input[INPUT_UP] ? 1.0f : 0.0f) - (input[INPUT_DOWN] ? 1.0f : 0.0f);
		}
		return Heli::FromPad(x, up, input[INPUT_R2] ? 1.0f : 0.0f, input[INPUT_L2] ? 1.0f : 0.0f);
	}

	// Walls on the way of this step: each point's line from where it was to where it is; the first met cuts the
	// step short there
	static void Walls(uint8_t* feeler, const Heli::State& before) {
		float best = 2.0f;
		float normal[3] = { 0.0f, 1.0f, 0.0f };
		int which = -1;
		for (int i = 0; i < Heli::kProbes; i++) {
			float a[3], b[3];
			Heli::ProbeLine(i, before.pos, before.heading, s_state.pos, s_state.heading, a, b);
			const float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
			const float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
			if (!(len > 0.1f)) {
				continue;
			}
			float p[3], n[3];
			if (!LevelHit(feeler, a, b, p, n)) {
				continue;
			}
			const float e[3] = { p[0] - a[0], p[1] - a[1], p[2] - a[2] };
			const float f = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]) / len;
			if (f < best) {
				best = f;
				memcpy(normal, n, sizeof(normal));
				which = i;
			}
		}
		if (which < 0 || best > 1.0f) {
			return;
		}
		const float speed = sqrtf(s_state.vel[0] * s_state.vel[0] + s_state.vel[1] * s_state.vel[1] + s_state.vel[2] * s_state.vel[2]);
		Heli::HitWall(s_state, before.pos, before.heading, best, normal, 0.2f);
		if (s_wallsTold < 20 && speed > 300.0f) {
			s_wallsTold++;
			static const char* const kWhere[Heli::kProbes] = { "the nose", "the tail", "the rotor ahead", "the rotor behind", "the rotor on the left",
				"the rotor on the right", "the cabin's left", "the cabin's right", "the skids' front", "the skids' back", "the rotor's hub" };
			Note("Heli: %s met a wall at %.0f units a second, at (%.0f %.0f %.0f)\n", kWhere[which], speed, s_state.pos[0], s_state.pos[1], s_state.pos[2]);
		}
	}

	// The helicopter's step: the ground where it is going, the flight, the walls on the way, and the objects put there
	static void Frame(uint8_t* skater, const uint8_t* input, float dt) {
		const float speed = sqrtf(s_state.vel[0] * s_state.vel[0] + s_state.vel[1] * s_state.vel[1] + s_state.vel[2] * s_state.vel[2]);
		const bool still = !s_flying && s_state.landed && s_state.rotor <= 0.0f && speed < 1.0f;
		if (still || !(dt > 0.0f)) {
			PlaceObjects();
			return;
		}
		uint8_t* feeler = FeelerOf(skater);
		const float ahead[3] = { s_state.pos[0] + s_state.vel[0] * dt, s_state.pos[1] + s_state.vel[1] * dt, s_state.pos[2] + s_state.vel[2] * dt };
		if (feeler && (!s_state.landed || speed >= 1.0f || s_state.yawRate != 0.0f || !s_ground.hit[0])) {
			LookAtGround(feeler, ahead, s_state.heading);
		}
		Heli::Controls c;
		c.turn = 0.0f;
		c.pitch = 0.0f;
		c.lift = 0.0f;
		if (s_flying) {
			c = ReadPad(input);
		}
		const Heli::State before = s_state;
		Heli::Step(s_state, c, s_tuning, dt, s_ground, s_flying);
		if (!s_flying && !s_ground.hit[0] && !s_ground.hit[1] && !s_ground.hit[2] && !s_ground.hit[3]) {
			// nobody in it and nothing under it (a pad over a hole, the end of a flight over the gap between two
			// districts): it stays where it is rather than fall for ever
			memcpy(s_state.pos, before.pos, sizeof(s_state.pos));
			memset(s_state.vel, 0, sizeof(s_state.vel));
			s_state.landed = true;
		}
		if (feeler) {
			Walls(feeler, before);
		}
		PlaceObjects();
		if (s_flying) {
			const float v = sqrtf(s_state.vel[0] * s_state.vel[0] + s_state.vel[2] * s_state.vel[2]);
			s_fastest = v > s_fastest ? v : s_fastest;
			s_highest = s_state.aboveGround < 1.0e8f && s_state.aboveGround > s_highest ? s_state.aboveGround : s_highest;
		}
	}

	// The car he rode in is there and is the one this flight began with
	static bool CarrierThere() {
		const uint8_t* obj = (const uint8_t*)ResolveToObject(s_n.playerVehicle);
		return obj && s_carrier && GetComponent((void*)obj, s_n.vehicle) == s_carrier;
	}

	// Triangle, pressed once it is down, gets him out (a press held from before has to be let go first)
	static void ExitFrame(const uint8_t* input) {
		const bool tri = input && input[INPUT_TRIANGLE] != 0 && input[INPUT_DISABLED] == 0;
		const bool pressed = tri && !s_triWas;
		s_triWas = tri;
		if (!pressed) {
			return;
		}
		if (!s_state.landed) {
			const uint32_t now = GetTickCount();
			if (now - s_toldLand > 2500) {
				s_toldLand = now;
				RunScriptOf(s_n.landFirstScript, 0, 0);
			}
			return;
		}
		if (!RunScriptOf(s_n.exitScript, 0, 0)) {
			Note("Heli: Triangle could not run Flickit_HeliExit\n");
		}
	}

	// Its sound: Hawaii's helicopter loop (the joined world loads it with Hawaii) on its body while the rotor turns,
	// louder and higher as the rotor spins up, and stopped once it is still. With HeliSound=0, or Heli=0, a loop that
	// is on stops.
	static void TellSound(uint32_t script, const Heli::Sound& level) {
		Script::LazyStruct* p = Script::LazyStruct::s_create();
		if (!p) {
			return;
		}
		p->AddChecksum(s_n.bodyParam, s_n.body);
		p->AddFloat(s_n.volParam, level.volume);
		p->AddFloat(s_n.pitchParam, level.pitch);
		const bool ran = RunScriptOf(script, p, 0);
		Script::LazyStruct::s_free(p);
		if (!ran && s_soundsTold < 5) {
			s_soundsTold++;
			Note("Heli: could not run %s for its sound\n", script == s_n.soundOnScript ? "Flickit_HeliSoundOn"
				: (script == s_n.soundSetScript ? "Flickit_HeliSoundSet" : "Flickit_HeliSoundOff"));
		}
	}

	static void SoundFrame(float dt) {
		if (!s_body) {
			return;
		}
		Heli::Sound level;
		const Heli::SoundDo what = Heli::SoundStep(s_sound, s_soundOn ? s_state.rotor : 0.0f, dt, &level);
		if (what == Heli::kSoundStart) {
			TellSound(s_n.soundOnScript, level);
		}
		else if (what == Heli::kSoundSet) {
			TellSound(s_n.soundSetScript, level);
		}
		else if (what == Heli::kSoundStop) {
			TellSound(s_n.soundOffScript, level);
		}
	}

	// Heli=0 with its loop on: off, on the object it is on (if that is still the level's helicopter)
	static void SoundOffNow() {
		if (s_sound.playing && s_body && ResolveToObject(s_n.body) == s_body) {
			TellSound(s_n.soundOffScript, Heli::SoundFor(0.0f));
		}
		s_sound = Heli::NoSound();
	}

	void BeforeCars(const DriveGame::Skater& s) {
		s_away = 1.0e9f;
		if (!s_on && s_sound.playing && s_ready > 0 && s_parsed > 0) {
			SoundOffNow();
		}
		if (!s_on || !FlickitGame::Installed() || !Ready() || !Parsed() || !s.object || !s.pos) {
			return;
		}
		const float seconds = (float)s_timer.Step();
		const float dt = seconds > 0.0f && seconds < 0.25f ? seconds : 0.0f;    // a pause or a load moves nothing
		const Game::LevelKey key = Game::Level();
		if (key != s_level) {
			s_level = key;
			NewLevel();
		}
		if (!s_found) {
			return;
		}

		// its objects: gone (it is not in this level any more), or made again by the level (taken again)
		uint8_t* body = (uint8_t*)ResolveToObject(s_n.body);
		uint8_t* rotor = (uint8_t*)ResolveToObject(s_n.rotor);
		if (!body) {
			if (s_body) {
				Note("Heli: the level's helicopter went\n");
			}
			s_body = 0;
			s_rotor = 0;
			s_sound = Heli::NoSound();
			PromptOff();
			return;
		}
		if (body != s_body || rotor != s_rotor) {
			Park(body, rotor);
		}

		// a flight that ended without his getting out: he is not driving, or the car he rode in is not there
		if (s_flying && (!s.driving || !CarrierThere())) {
			s_flying = false;
			if (!s_ended) {
				s_ended = !s.driving ? "he is not in the car any more" : "the car he rode in is not there";
			}
		}
		if (!s_flying && s_carrier && !CarrierThere()) {
			s_carrier = 0;
		}
		if (s_ended) {
			Note("Heli: the flight ended without his getting out (%s); it falls to the ground under it from (%.0f %.0f %.0f)\n",
				s_ended, s_state.pos[0], s_state.pos[1], s_state.pos[2]);
			s_ended = 0;
			FarDetailGame::SetScale(1.0f);
		}
		if (s_offWhenOut && !s_flying) {
			s_offWhenOut = false;
			s_on = false;
			PromptOff();
			Log::TypedLog(CHN_SDL, "Heli: off, now that he is out of it\n");
			return;
		}
		if (s_boarding && (s_flying || GetTickCount() - s_boardedAt > 2000)) {
			if (!s_flying) {
				Note("Heli: Circle did not get him in\n");
			}
			s_boarding = false;
		}

		Frame(s.object, s.input, dt);
		SoundFrame(dt);

		if (s_flying) {
			FarDetailGame::SetScale(Heli::FarDetailScale(s_state.aboveGround, s_farDetailMost));
			ExitFrame(s.input);
		}
		else if (!s_boarding && s.free && !s.driving && !Game::InNet() && s_state.landed) {
			float away = 0.0f;
			if (Heli::InReach(s_state.pos, s_state.heading, s.pos, kReach, &away)) {
				s_away = away;
			}
		}
	}

	float Away() {
		return s_away;
	}

	bool Flying() {
		return s_flying;
	}

	// Circle: the script that gets him in, with the car to carry him (the game's police car setup and a model that is
	// loaded) and where it is
	static void Board() {
		char model[160];
		if (!LoadedCarModel(model, sizeof(model))) {
			Note("Heli: no car of the level is there to lend its model to the car he rides in; he cannot get in\n");
			return;
		}
		Script::LazyStruct* p = Script::LazyStruct::s_create();
		if (!p) {
			return;
		}
		p->AddChecksum(s_n.setup, s_n.policeSetup);
		p->AddString(s_n.model, model);
		StructAddVector(p, s_n.pos, s_state.pos[0], s_state.pos[1], s_state.pos[2]);
		s_boarding = true;
		s_boardedAt = GetTickCount();
		const bool ran = RunScriptOf(s_n.boardScript, p, 0);
		Script::LazyStruct::s_free(p);
		if (!ran) {
			s_boarding = false;
			Note("Heli: Circle could not run Flickit_HeliBoard\n");
		}
	}

	void AfterCars(const DriveGame::Skater& s, float otherAway) {
		if (!s_on || s_ready <= 0 || s_parsed <= 0 || !s.take) {
			return;
		}
		const uint32_t now = GetTickCount();
		const bool down = *s.take != 0 && !DriveGame::FlickitGrab();    // a grab Flickit made for a trigger is no Circle
		const bool pressed = down && !s_down;
		s_down = down;
		if (!down) {
			s_released = true;
		}
		const bool chosen = s_found && s_away < 1.0e8f && s_away <= otherAway;
		if (chosen) {
			s_promptSeen = now;
			if (!s_prompt) {
				s_prompt = RunScriptOf(s_n.promptScript, 0, 0);
			}
		}
		else if (s_prompt && (now - s_promptSeen > kPromptLingerMs || s_flying)) {
			PromptOff();
		}
		if (pressed && s_released && chosen) {
			s_released = false;
			*s.take = 0;                         // the game does not see the press that gets him in
			PromptOff();
			Board();
		}
	}

	void Sticks(float x, float up, float rightTrigger, float leftTrigger) {
		s_sticks[0] = x;
		s_sticks[1] = up;
		s_sticks[2] = rightTrigger;
		s_sticks[3] = leftTrigger;
		const uint32_t now = GetTickCount();
		s_sticksAt = now ? now : 1;
	}

	/******************************************************************/
	/*                                                                */
	/*  The script commands                                           */
	/*                                                                */
	/******************************************************************/

	// Flickit_HeliPlace: PlayerVehicle, just made, is the car he rides in: it is Flickit's to move from now on, where
	// the helicopter is. camera_height and camera_distance back, for the camera.
	static bool CFunc_HeliPlace(Script::LazyStruct*, DummyScript* script) {
		uint8_t* obj = (uint8_t*)ResolveToObject(s_n.playerVehicle);
		void* vehicle = obj ? GetComponent(obj, s_n.vehicle) : 0;
		if (!vehicle || !s_found || !s_body || !s_hooked) {
			return false;
		}
		s_carrier = vehicle;
		s_flying = true;
		s_boarding = false;
		s_triWas = true;
		s_ended = 0;
		s_flightStart = GetTickCount();
		s_highest = 0.0f;
		s_fastest = 0.0f;
		s_wallsTold = 0;
		memset(s_state.vel, 0, sizeof(s_state.vel));
		s_state.yawRate = 0.0f;
		CarrierFrame((uint8_t*)vehicle);
		Script::LazyStruct* back = script ? script->GetParams : 0;
		if (back) {
			back->AddFloat(s_n.cameraHeight, s_cameraHeight);
			back->AddFloat(s_n.cameraDistance, s_cameraDistance);
		}
		Note("Heli: he is in it at (%.0f %.0f %.0f)\n", s_state.pos[0], s_state.pos[1] - Heli::kSkidDepth, s_state.pos[2]);
		return true;
	}

	// Flickit_HeliLeave: once it is down, the place beside it he gets out at (the left door if there is room: nothing
	// between the cabin and there, and ground under it; else the right, in front, behind; else the left anyway). The
	// helicopter stays where it is, its rotor running down.
	static bool CFunc_HeliLeave(Script::LazyStruct*, DummyScript*) {
		if (!s_flying || !s_state.landed) {
			return false;
		}
		uint8_t* skater = 0;
		{
			const uint8_t* obj = (const uint8_t*)ResolveToObject(s_n.playerVehicle);
			void* vehicle = obj ? GetComponent((void*)obj, s_n.vehicle) : 0;
			skater = vehicle ? *(uint8_t* const*)((const uint8_t*)vehicle + VEHICLE_SKATER) : 0;
		}
		uint8_t* feeler = FeelerOf(skater);
		const float cabin[3] = { s_state.pos[0], s_state.pos[1] - 70.0f, s_state.pos[2] };
		int picked = -1;
		float spot[3];
		for (int i = 0; i < Heli::kOutSpots && picked < 0 && feeler; i++) {
			Heli::OutSpot(s_state.pos, s_state.heading, i, spot);
			const float at[3] = { spot[0], spot[1] + 36.0f, spot[2] };
			const float below[3] = { spot[0], spot[1] - 80.0f, spot[2] };
			float p[3], n[3];
			if (!LevelHit(feeler, cabin, at, p, n) && LevelHit(feeler, at, below, p, n)) {
				picked = i;
				spot[1] = p[1];
			}
		}
		if (picked < 0) {
			Heli::OutSpot(s_state.pos, s_state.heading, 0, spot);
		}
		memcpy(s_out, spot, sizeof(s_out));
		s_outSet = true;
		s_flying = false;
		s_carrier = 0;
		FarDetailGame::SetScale(1.0f);
		static const char* const kSide[Heli::kOutSpots] = { "the left door", "the right door", "in front", "behind" };
		Note("Heli: he gets out at (%.0f %.0f %.0f), %s; a flight of %.0f s, %.0f units up at the most, %.0f units a second at the most\n",
			s_out[0], s_out[1], s_out[2], picked >= 0 ? kSide[picked] : "the left door (no room anywhere)",
			(GetTickCount() - s_flightStart) / 1000.0f, s_highest, s_fastest);
		return true;
	}

	// Flickit_HeliOut: him at that place, facing the way the helicopter does, through the game's own restart
	static bool CFunc_HeliOut(Script::LazyStruct*, DummyScript*) {
		if (!s_outSet) {
			return false;
		}
		s_outSet = false;
		const bool there = FlickitGame::PutSkater(s_out, s_state.heading);
		if (!there) {
			Log::TypedLog(CHN_SDL, "Heli: the restart did not put him beside the helicopter\n");
		}
		return there;
	}

	/******************************************************************/
	/*                                                                */
	/*  Setup                                                         */
	/*                                                                */
	/******************************************************************/

	void AtScriptsLoaded() {
		if (s_on && Ready()) {
			Parsed();
		}
	}

	void AddCFuncs() {
		if (s_cfuncs) {
			return;
		}
		CFuncs::AddFunction("Flickit_HeliPlace", (void*)CFunc_HeliPlace);
		CFuncs::AddFunction("Flickit_HeliLeave", (void*)CFunc_HeliLeave);
		CFuncs::AddFunction("Flickit_HeliOut", (void*)CFunc_HeliOut);
		s_cfuncs = true;
	}

	void Configure(const char* configFile) {
		const bool on = GetPrivateProfileIntA(FLICKIT_SECTION, "Heli", 1, configFile) != 0;
		// switched off while he flies: it stays his to fly and get out of, and goes off then
		s_offWhenOut = !on && s_on && s_flying;
		s_on = on || s_offWhenOut;
		s_tuning = Heli::DefaultTuning();
		const int speed = (int)GetPrivateProfileIntA(FLICKIT_SECTION, "HeliSpeed", 2600, configFile);
		Heli::SetTopSpeed(s_tuning, (float)speed);
		char text[128];
		GetPrivateProfileStringA(FLICKIT_SECTION, "HeliPad", "", text, sizeof(text), configFile);
		float pos[3], heading = 0.0f;
		if (text[0] && Heli::ParseSpot(text, pos, &heading)) {
			memcpy(s_pad, pos, sizeof(s_pad));
			s_padHeading = heading;
		}
		else if (text[0]) {
			Note("Heli: HeliPad=%s is not \"x y z heading\"; the helicopter stands at its own spot\n", text);
		}
		GetPrivateProfileStringA(FLICKIT_SECTION, "HeliCamera", "", text, sizeof(text), configFile);
		float height = 0.0f, distance = 0.0f;
		if (text[0] && sscanf(text, "%f %f", &height, &distance) == 2 && height >= 0.0f && height <= 3000.0f && distance >= 100.0f && distance <= 5000.0f) {
			s_cameraHeight = height;
			s_cameraDistance = distance;
		}
		s_soundOn = GetPrivateProfileIntA(FLICKIT_SECTION, "HeliSound", 1, configFile) != 0;
		int farDetail = (int)GetPrivateProfileIntA(FLICKIT_SECTION, "HeliFarDetail", 200, configFile);
		farDetail = farDetail < 100 ? 100 : (farDetail > 800 ? 800 : farDetail);
		s_farDetailMost = (float)farDetail / 100.0f;
		if (s_offWhenOut) {
			Log::TypedLog(CHN_SDL, "Heli: off once he is out of it\n");
		}
		else if (!s_on) {
			Log::TypedLog(CHN_SDL, "Heli: off\n");
		}
		else if (!FlickitGame::Installed()) {
			Log::TypedLog(CHN_SDL, "Heli: off (it needs Flickit's hooks in the game: GameHooks=1)\n");
		}
	}
}
