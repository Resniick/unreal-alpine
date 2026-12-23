#pragma once

#include "CoreMinimal.h"
#include "Core/SkiSim.h"
#include "AlpineTrack.generated.h"

UENUM(BlueprintType)
enum class EAlpineTrack : uint8
{
	GiantSlalom,
	Downhill,
	NightSlalom,
	Num UMETA(Hidden)
};

/** One sine wave of the piste's side-to-side wander. */
struct FTrackMeander
{
	double Amplitude;
	double Wavelength;
	double Phase;
};

struct FTrackJump
{
	double X;
	double Height;
	double HalfLength;
};

/** Everything a designer chooses about a track. Distances in cm. */
struct FAlpineTrackDef
{
	EAlpineTrack Id = EAlpineTrack::GiantSlalom;
	FName Key;
	FText Name;
	FText Discipline;
	FText Blurb;

	double Length = 100000.0;
	double PisteHalfWidth = 2200.0;
	double NetOffset = 900.0; // safety net, measured outward from the piste edge
	TArray<FVector2D> Slope;  // X = fraction of Length, Y = gradient in degrees
	TArray<FTrackMeander> Meanders;
	TArray<FTrackJump> Jumps;
	double RollHeight = 25.0;
	double RollLength = 6500.0;
	double LeftTilt = 0.25;   // terrain gradient away from the piste, + rises
	double RightTilt = -0.12;

	double FirstGateX = 5000.0;
	double GateSpacing = 2600.0;
	double GateJitter = 0.12;     // fraction of spacing
	double GateOffset = 500.0;    // turning pole distance from the centre line
	double GateHalfWidth = 300.0;
	double ApproachToFinish = 5000.0;

	double ParTime = 60.0;
	int32 BronzeScore = 0;
	int32 SilverScore = 0;
	int32 GoldScore = 0;
	int32 Seed = 1;
	FSkiTuning Tuning;
};

struct FAlpineGate
{
	double X = 0.0;
	double Lateral = 0.0;   // gate centre, signed offset from the centre line, + right
	double HalfWidth = 0.0;
	int32 Side = 1;         // +1: gate sits right of the line, so its left pole is the turning pole
	bool bRed = true;
	FVector2D Center = FVector2D::ZeroVector;
	FVector2D Forward = FVector2D(1, 0);

	FVector2D Right() const { return FVector2D(-Forward.Y, Forward.X); }
	FVector2D TurningPole() const { return Center - Right() * (Side * HalfWidth); }
	FVector2D OuterPole() const { return Center + Right() * (Side * HalfWidth); }
};

/** A built track: an analytic mountain plus its gates. The same Height() drives the mesh and the physics. */
class ALPINE_API FAlpineTrack final : public ISkiSlope
{
public:
	explicit FAlpineTrack(const FAlpineTrackDef& InDef);

	static const TArray<FAlpineTrackDef>& AllDefs();
	static const FAlpineTrackDef& GetDef(EAlpineTrack Id);
	/** Built once and shared. */
	static const FAlpineTrack& Get(EAlpineTrack Id);

	const FAlpineTrackDef& Def() const { return Definition; }
	const TArray<FAlpineGate>& Gates() const { return GateList; }

	virtual double Height(double X, double Y) const override;
	virtual double Powder(double X, double Y) const override;

	double CenterY(double X) const;
	/** Heading of the centre line in radians. */
	double CenterYaw(double X) const;
	/** Signed distance from the centre line, + right. */
	double Lateral(double X, double Y) const;
	/** World XY of a point given by X along the hill and lateral offset. */
	FVector2D PointAt(double X, double LateralOffset) const;
	FVector OnSnow(const FVector2D& XY, double Lift = 0.0) const;
	double NetLateral() const { return Definition.PisteHalfWidth + Definition.NetOffset; }
	double FinishX() const { return Definition.Length; }
	/** 0 on the piste, 1 where the mountain is left alone. */
	double Wildness(double X, double Y) const;
	/** 0..1 chance of trees growing here. Keeps the piste, finish area and lift line clear. */
	double ForestDensity(double X, double Y) const;
	/** Lateral position of the gondola line. */
	double LiftLateral() const { return -(NetLateral() + 4200.0); }
	/** Length of the flat stadium behind the finish line. */
	static constexpr double RunoutLength = 13000.0;

private:
	void BuildProfile();
	void BuildGates();
	double GradientAt(double X) const; // dz/dx of the smooth base profile
	double BaseHeight(double X) const;

	FAlpineTrackDef Definition;
	TArray<FAlpineGate> GateList;
	TArray<FVector2D> ProfileKeys;    // X, gradient in degrees
	TArray<double> ProfileHeights;    // one per ProfileStep
	TArray<double> ProfileGradients;
};
