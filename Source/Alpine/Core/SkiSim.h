#pragma once

#include "CoreMinimal.h"

/** What the skier is asking for, already normalised. */
struct FSkiInput
{
	double Steer = 0.0; // -1 left .. +1 right
	double Tuck = 0.0;  // 0 upright .. 1 full tuck
	double Brake = 0.0; // 0 .. 1, skis thrown sideways
};

/** Anything that can be skied on. Units are centimetres, Z up, downhill is roughly +X. */
class ALPINE_API ISkiSlope
{
public:
	virtual ~ISkiSlope() = default;
	virtual double Height(double X, double Y) const = 0;
	/** 0 on groomed snow, 1 in deep powder. */
	virtual double Powder(double X, double Y) const { return 0.0; }
	FVector Normal(double X, double Y) const;
};

/** Handling numbers. Each track overrides a few so the disciplines feel different. */
struct FSkiTuning
{
	double Gravity = 981.0;
	double Friction = 0.035;           // running snow friction
	double PowderFriction = 0.30;      // extra friction in deep snow
	double DragUpright = 0.0052 / 100; // 1/cm, deceleration = Drag * v^2
	double DragTuck = 0.0027 / 100;
	double BrakeDecel = 900.0;         // full skid
	double CarveRadius = 1300.0;       // turn radius at full edge while grip lasts
	double MaxCarveAccel = 2300.0;     // lateral acceleration a carved turn can hold
	double MaxGripAccel = 3000.0;      // above this the skis slide sideways
	double CarveDrag = 0.08;           // speed lost per unit of side force, so linked turns hold you back
	double SkidGripScale = 0.45;       // grip left while braking
	double LowSpeedYawRate = 1.6;      // rad/s available when almost standing
	double TuckSteerScale = 0.65;      // a tucked skier turns less
	double EdgeResponse = 7.5;         // 1/s, how fast the skis roll from edge to edge
	double AirSteerScale = 0.25;
	double PushOffSpeed = 550.0;       // speed after leaving the start hut
};

struct FSkiState
{
	FVector Pos = FVector::ZeroVector;
	FVector Vel = FVector::ZeroVector;
	double Yaw = 0.0;         // radians, 0 = +X, positive turns right
	double Edge = 0.0;        // smoothed steering, -1..1
	double Tuck = 0.0;        // smoothed
	double Brake = 0.0;       // smoothed
	bool bAirborne = false;
	double AirTime = 0.0;     // of the current flight
	double LandingImpact = 0.0; // cm/s into the snow, set on the step that lands
	double Slip = 0.0;        // cm/s sideways over the snow, drives spray and sound
	double LateralAccel = 0.0; // signed, cm/s^2, drives the body lean

	double Speed() const { return Vel.Size(); }
	double SpeedKmh() const { return Vel.Size() * 0.036; }
};

namespace SkiSim
{
	/** The simulation always advances in steps of this size, whatever the frame rate. */
	inline constexpr double FixedStep = 1.0 / 120.0;

	ALPINE_API void Step(FSkiState& State, const FSkiInput& Input, const FSkiTuning& Tuning, const ISkiSlope& Slope, double Dt = FixedStep);
}

/** Turns variable frame times into fixed simulation steps and blends the leftovers for rendering. */
class ALPINE_API FSkiStepper
{
public:
	/** Calls StepFn once per fixed step contained in DeltaSeconds. */
	void Advance(double DeltaSeconds, TFunctionRef<void()> StepFn);
	/** 0..1 position of the rendered frame between the last two steps. */
	double Alpha() const { return Accumulator / SkiSim::FixedStep; }
	void Reset() { Accumulator = 0.0; }

private:
	double Accumulator = 0.0;
};
