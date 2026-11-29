#pragma once

// Flickit, the part that reaches into the running game.
//
// flickit.cpp only sees the controller. For grinds the way Skate does them that is not enough: the
// mod has to know whether the skater is in the air or on a rail, and five things in the game's rail
// code have to change:
//
//   - a rail is caught without the Grind button being down
//   - a rail that catches that way reaches for the board only as far as Skate's would
//   - the grind is picked from the lean of the board (the right stick) instead of the direction buttons
//   - the board does not drift on a rail (optional)
//   - the board loses speed on a rail, and the speed the game adds when it lands on one is left out
//
// For jumps the way Skate has them two more things change, outside the rail code:
//
//   - the gravity in the air
//   - the speed of a jump
//
// And for rolling the way Skate's board does, nine more: four in the physics of the ground, three
// commands of the game's scripts, the wait of a script for an animation, and the place where the
// game takes in the controller.
//
//   - the skater does not kick by himself: a push comes from Flickit, on a button (the game's own
//     kick test; its switch for kicking unasked is held at "off" meanwhile). The push goes with
//     the game's push animation: which animation the skater is in and how far into it is read
//     from his animation component, and where his feet are from his skeleton. Both are only read.
//   - below walking pace he is not stopped dead, the board rolls out (the game's brake test)
//   - the board loses speed the way Skate's does (the game's friction on the ground)
//   - it turns by the stick the way Skate's does (the game's turning on the ground)
//   - the game's scripts are told when to play the push (the commands CanKick, where the loop
//     of a skater riding nollie asks it, and Held for the Flip button, which is the game's own
//     button for a kick)
//   - they play it in a turn as well: while a push asks for its animation they do not see
//     Left and Right (the game's picture of the pad, between the look at the controller and the
//     physics, which get both back)
//   - they play it after a landing, a skate-off from a rail and a bump into a wall without
//     waiting for that animation to end (the command AnimFinished, for those animations only)
//   - a push gives way to the crouch for an ollie and to Down, the way Skate's order on the
//     ground has it: the scripts stop waiting for the push animation to end (the wait for an
//     animation, for the push animations only), and play no push while he crouches (Held)
//
// For the crouch and the jump, in the hooks above: a jump out of a crouch of Flickit's is as high
// as the crouch was deep (the jump hook sets how long the game thinks the jump button was down,
// the jump speed hook scales the result), and a crouch that ends without a flick is taken back
// before the game's physics see the button go up (the pad update), so that he stands up instead.
// A flip trick held on the stick is taken round once more with another press of its button,
// where the game has that trick with one rotation more and air enough to land it: for that the
// mod reads the trick's extra tricks, the game's clock, the air left and the length of the
// animation (only read).
//
// For the nollie, the stance the stick asks for: between frames of a loop of the ground the skater's
// script goes to the other loop, regular or nollie, which sets the stance as it starts. The
// game's pressure stance is let go of for the stick's nollie (one byte of the component that keeps
// the stances).
//
// For spinning the way Skate's skater does, two more, in the physics of the air:
//
//   - which way the skater turns in the air and whether he does (the game's own turning, which
//     for that one call sees Left or Right the way Flickit's turning goes)
//   - how fast (the number the game asks its stats for there)
//
// Everything in here is written against the one PC executable of THUG (THUG.exe / THUG-SDL.exe, the
// same code). Before anything is read or changed the code at every address used is compared with
// what is expected there. If one byte differs nothing is touched and Flickit works as it did
// without this file.

#include <stdint.h>
#include "flickit.h"

namespace FlickitGame {

	// Compares the game's code with what this file was written against. The result is remembered.
	bool Available();

	// Puts the changes into the game's code. They do nothing until SetFrame switches them on,
	// frame by frame. Returns false and changes nothing if Available() is false.
	bool Install();
	bool Installed();

	struct Skater {
		int state;              // Flickit::SkaterState
		bool skating;           // on the board: not on foot, not driving
		bool leftFootForward;   // his left foot is forward (the game's Flipped)
		bool goofy;             // his profile's stance is goofy: his right foot forward in his own stance
		bool switched;          // he rides switch, the other foot forward (the game's Switched)
		int grind;              // Flickit::Grind the grind script reported, GRIND_UNKNOWN if it has not yet
		bool grindReady;        // that script takes a switch to another grind now
		uint32_t grindSerial;   // goes up whenever a grind starts

		// On a rail, as of the last frame the game's rail physics ran with the drag or the step-off on
		bool railOff;           // the board is out of speed and should step off (Flickit::RailRun)
		int offSide;            // the side the board came onto the rail from, seen from the skater now: -1 left, 1 right, 0 not known
		float railSeconds;      // how long it has been on the rail
		float railSpeed;        // its speed, in the game's units per second
		int railTerrain;        // the game's terrain number of the rail
		int railSurface;        // Flickit::RailSurface, what that number means for the drag
		int dragClass;          // Flickit::DragClass of the grind

		// Rails that caught the board by themselves, and rails that did not, for the log
		uint32_t catchSerial;   // goes up with every rail taken within Flickit's reach
		Flickit::RailPass caught;   // how the board passed that rail on the frame it was taken
		uint32_t missSerial;    // goes up when a flight ends on the ground with a rail just out of reach
		Flickit::RailPass missed;   // the rail that came closest in that flight

		// Rolling
		bool rolling;           // on the board, on the ground, nothing balanced, not bailing: a push button pushes
		float speed;            // the game's units per second
		uint32_t pushSerial;    // goes up when the foot of a push has pushed
		float pushHeld;         // that push: seconds the button (or the stick) had been down
		bool pushByStick;       // it was the stick's: no button was down for it
		bool pushAtTop;         // its foot came down with the board at or past what it could take it to
		float pushAsked;        // the speed it was asked to add
		float pushAdded;        // the speed it added
		float pushFrom;         // the speed it started at
		float pushTo;           // and the speed when its foot had pushed
		const char* pushAnim;   // the game's animation it went with ("the clock" if none was seen)
		float pushLength;       // how long that is, in seconds
		float pushDown;         // the shares of it between which the foot pushed
		float pushUp;
		int pushSource;         // where those two came from: PushSource

		// The feet in a push animation, for the log
		uint32_t footSerial;    // goes up when a play of a push animation has told something new
		const char* footAnim;   // the animation
		float footLength;       // its length in seconds
		Flickit::FootResult foot;   // what its feet did
		const float* footTrace; // the first time an animation was watched whole: every look at its feet,
		int footTraceLooks;     // seven numbers each (Flickit::FootWatch::Looks), and how many. Else 0
		uint32_t blindSerial;   // goes up when the game was told to play a push again and again and no push animation was seen
		uint32_t blindAnim;     // the animation the skater was in instead (the checksum of its name)
		uint32_t cutSerial;     // goes up when a push has cut short an animation the game's scripts were waiting for,
		const char* cutAnim;    // which,
		float cutShare;         // and how far into it the skater was
		uint32_t waySerial;     // goes up when a push animation has given way to something before it,
		const char* wayAnim;    // which,
		int wayTo;              // to what (Flickit::GiveWay),
		float wayShare;         // and how far into it the skater was
		uint32_t poseSerial;    // goes up when a crouch of the stick's begins to show its depth,
		uint32_t poseFrom;      // with the pose of this animation to stand in (the checksum of its name)
		uint32_t poseLostSerial;// goes up when the game dropped that pose in a crouch (an animation started without a blend)
		uint32_t poseMissSerial;// goes up when a crouch of the stick's found no pose to stand in:
		uint32_t poseMissAnim;  // the animation he was in,
		int poseMissChannels;   // how many channels his animation had,
		uint32_t poseMissLast;  // the animation he last stood in (0: none seen),
		int poseMissBlending;   // and his animation component's blending switch
		uint32_t poseUnderSerial;// goes up when a standing pose was started under such a crouch:
		uint32_t poseUnderCrouch;// the crouch animation,
		uint32_t poseUnderStand; // and the animation started under it

		// The stance the stick asks for (Flickit::StanceKeeper)
		uint32_t stanceSerial;  // goes up when the stick has changed his stance:
		int stanceTo;           // to which (Flickit::STANCE_NOLLIE or STANCE_REGULAR),
		bool stancePressure;    // out of the game's pressure stance as well,
		bool stanceLate;        // back to regular because his crouch up ended and took him nowhere

		// A flip trick held on the stick (Flickit::Input::flipMore)
		bool flipMore;          // it can be taken round once more: press its button now
		bool flipDecide;        // now is the moment for it, air enough or not
		uint32_t flipLevel;     // changes with every trick the game starts
		const char* flipNext;   // what the game calls the trick it would turn into
		float flipAirLeft;      // seconds until he is down again
		float flipNeed;         // seconds that trick needs until a landing does not bail

		// Spinning
		uint32_t spinSerial;    // goes up when an air in which Flickit turned the skater is over
		float spinTurned;       // that air: radians Flickit asked for, to the right when positive
		float spinFlick;        // the flick of the stick that counted, 0 to 1
		float spinSeconds;      // how long the air lasted
	};

	// Where a push had it from at which point of its animation the foot pushes
	enum PushSource {
		PUSH_AS_SET = 0,        // the settings
		PUSH_MEASURED = 1,      // the feet were watched in that animation
		PUSH_BORROWED = 2       // they were watched in another push animation of the same kind
	};

	// What the first local skater is doing. False while there is none or the game is not Available().
	bool ReadSkater(Skater& out);

	struct Frame {
		bool catchRails;        // rails catch without the Grind button
		bool pickGrind;         // the tilt picks the grind
		bool noBalance;         // the board does not drift on a rail, and the rail's balance meter stays off
		bool mirror;            // swap "toward the rail" and "away from it"
		bool classicGrind;      // the player holds the real Grind button: the game picks as it always did
		bool byBoard;           // the board's angle to the rail at touchdown has its say in the grind (Flickit::GrindFromBoard)
		float alongAngle;       // degrees under which the board counts as along the rail
		Flickit::Tilt tilt;     // the lean of the board right now
		int drag;               // percent of Skate's drag on a rail, 0 for none
		bool stepOff;           // a board that is out of speed on a rail steps off
		bool boost;             // with the drag on, the game still adds speed when the board lands on a rail
		int reach;              // percent of Skate's reach for rails that catch by themselves, 0: the game's own
		int gravity;            // gravity in the air in percent of Skate's, 0: the game's own
		int pop;                // the speed of a jump in percent of Skate's, 0: the game's own
		int push;               // the push in percent of Skate's, 0: the game's own kick
		bool pushHeld;          // a push button is down, and the press is a push
		bool pushStick;         // the movement stick has been held forward long enough to push (StickPush)
		bool pushAtTop;         // a push button pushes at any speed, adding nothing past the top (PushAtTop)
		int stickPush;          // how fast the stick's pushes take the board, percent of the top push speed; 0: none
		bool pushOverTurn;      // the game's scripts play a push in a turn as well
		bool pushMeasure;       // the feet are watched in the game's push animations
		float pushFootDown;     // where the foot pushes in an animation that has not been measured:
		float pushFootUp;       // from this share of it to this
		int coast;              // rolling resistance in percent of Skate's, 0: the game's own friction
		int steering;           // grip in a turn in percent of Skate's, 0: the game's own turning
		int rollBack;           // how long he is left facing up a slope he rolls back down, in percent; 0: the
		                        // game turns him round at once
		float steer;            // the movement stick, -1 (left) to 1 (right)
		int spin;               // turning in the air in percent of Skate's, 0: the game's own
		float seconds;          // since the look at the controller before this one
		bool standUp;           // a crouch of Flickit's ended without a pop on this frame
		float popStrength;      // a pop out of a crouch on this frame, and how deep it was (0 to 1); -1: none
		float crouchPose;       // the stick crouches: how deep the crouch shown is to be (0 to 1); -1: no crouch to show
		int stance;             // the stance the stick asks for on this frame (Flickit::Stance)
		bool railExit;          // the board is out of speed on a rail: off it now (ExitsByScript)
	};

	// Once per frame, before player one's controller is read: nothing is on for this frame
	void BeginFrame();
	// Flickit drives the first local skater on this frame
	void SetFrame(const Frame& frame);

	// The last grind the pick started, for the log. Returns false if there was none since the last call.
	struct Pick {
		int asked;              // what the tilt asked for
		int grind;              // what the pick went for: the tilt's, or another for the board's angle to the rail
		int started;            // what was started (differs if the game has no script for it)
		Flickit::RailContact contact;   // the board as it reached the rail
		bool byBoard;           // the board's angle had its say (Frame::byBoard)
		bool railOnLeft;
		bool byName;            // started as a script by name instead of through the game's table
		bool balanceStarted;    // its script left the balance of the rail to a grind before it (a salad), so Flickit started it
		Flickit::Tilt tilt;
	};
	bool TakePick(Pick& out);

	// Called by the mod's IsPS2 script function when the game's Grind script asks. That script asks
	// twice in the life of a grind: 15 frames in, and at the moment it starts taking switches.
	void OnGrindScript(void* script);

	// The way off a rail when the speed is gone (Frame::railExit): Flickit starts the game's own
	// drop-down script with the side it picked, Skate's way (Flickit::PlanRailExit). False when that
	// script is not there: then the drop-down button has to do.
	bool ExitsByScript();
	// The last way off, once it is known how it went, for the log
	struct RailExit {
		bool toLeft;            // to the skater's left
		int why;                // Flickit::RailExitWhy
		float speed;            // units/s sideways
		bool surfaceLeft;       // a surface next to the rail at its height on his left,
		bool surfaceRight;      // on his right
		bool inAir;             // he came off into the air and got the push; else he skated in, bailed or stayed
	};
	bool TakeExit(RailExit& out);

	// The watchdog (watchdog.h): every frame it checks that the skater's position, speed and matrices,
	// and the skater camera's, are numbers. The frame they stop being, it writes the two seconds before
	// to the log and puts him back where he was last whole (then the game's reset of his physics there).
	// [Flickit] Watchdog=0 switches it off. LogWatch writes where things stand now (the reload key).
	void SetWatch(bool on);
	void LogWatch();

	// Autosave (autosave.h): while he skates on the ground, the skater's spot goes to flickit_autosave.txt
	// next to the exe whenever it moves (at most once a second); when one of the levels named loads,
	// he is put back at his spot there through the game's own custom restart. [Flickit] Autosave=0 switches
	// it off; AutosaveLevels names the levels by their load scripts (load_NJ, the joined world, by default).
	void SetAutosave(bool on, const char* levels);

	// For the map (worldmap_game.h): the local skater as of his last pad update, which the game does on
	// every frame it is not paused. False until there has been one.
	struct Whereabouts {
		uint32_t tick;          // GetTickCount() at that update
		float pos[3];
		float heading;          // the way he faces, radians: 0 faces +z, pi/2 faces +x
		bool controls;          // no script has taken the controls away from him
		bool driving;
		bool settled;           // autosave has no spot still to put him back at in this level
	};
	bool SkaterWhereabouts(Whereabouts& out);
	// The renderer's camera as it last made a view of the level: its eye and its view matrix (only read; for
	// which player the skater is looking at, players_game.h). False when the game's code for it is not as
	// expected or they are not numbers.
	bool CameraView(float eye[3], float view[16]);
	// At his next pad update the local skater goes to pos, facing heading, through the game's custom restart
	// (as autosave does); his own custom restart, the pause menu's, is kept. False when the game's code for it
	// is not as expected.
	bool RequestTravel(const float pos[3], float heading);

	// For the cars (drive_game.h). PutSkater: the local skater at pos, facing heading, now, through the
	// game's custom restart (as travel does; his own custom restart is kept). False when he is not there
	// after it. LineBlocked: does the line from one place to another hit what the skater collides with?
	// Through the skater's own line test.
	bool PutSkater(const float pos[3], float heading);
	bool LineBlocked(const float from[3], const float to[3]);
}
