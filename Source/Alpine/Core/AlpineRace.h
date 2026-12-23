#pragma once

#include "CoreMinimal.h"
#include "Core/AlpineTrack.h"

/** The rules for turning skiing into points. */
namespace AlpineScoring
{
	inline constexpr int32 GateBase = 100;
	inline constexpr int32 PrecisionMax = 100;
	inline constexpr int32 MissPenalty = 150;
	inline constexpr int32 CrashPenalty = 300;
	inline constexpr int32 CleanRunBonus = 2000;
	inline constexpr int32 PointsPerSecond = 250;

	/** 1 when brushing the turning pole, 0 at the far side of the gate. */
	ALPINE_API double Precision(double DistanceToTurningPole, double GateWidth);
	/** Streak counts gates cleared in a row before this one. */
	ALPINE_API double StreakMultiplier(int32 Streak);
	ALPINE_API int32 GatePoints(double Precision, int32 Streak);
	ALPINE_API int32 TimeBonus(double Time, double ParTime);
	/** 0 none, 1 bronze, 2 silver, 3 gold. */
	ALPINE_API int32 Medal(int32 Score, const FAlpineTrackDef& Def);
}

enum class ERaceEvent : uint8
{
	GatePassed,
	GateMissed,
	Crashed,
	Finished
};

struct FRaceEvent
{
	ERaceEvent Type;
	int32 GateIndex = INDEX_NONE;
	int32 Points = 0;
	double Precision = 0.0;
	bool bPoleHit = false;
};

/** Referee for one run: watches the skier move and keeps the score. */
class ALPINE_API FAlpineRace
{
public:
	explicit FAlpineRace(const FAlpineTrack& InTrack) : Track(&InTrack) {}

	/** Call once per simulation step. Appends whatever happened during the step. */
	void Step(const FVector& From, const FVector& To, double Dt, TArray<FRaceEvent>& OutEvents);

	int32 Score() const { return TotalScore; }
	double Time() const { return Elapsed; }
	int32 Streak() const { return CurrentStreak; }
	int32 BestStreak() const { return LongestStreak; }
	int32 NextGate() const { return NextGateIndex; }
	int32 Passed() const { return PassedCount; }
	int32 Missed() const { return MissedCount; }
	int32 Crashes() const { return CrashCount; }
	bool IsFinished() const { return bFinished; }
	/** Score after each gate, for comparing against the best run. */
	const TArray<int32>& GateScores() const { return ScoreAtGate; }

private:
	const FAlpineTrack* Track;
	int32 TotalScore = 0;
	double Elapsed = 0.0;
	int32 CurrentStreak = 0;
	int32 LongestStreak = 0;
	int32 NextGateIndex = 0;
	int32 PassedCount = 0;
	int32 MissedCount = 0;
	int32 CrashCount = 0;
	bool bFinished = false;
	bool bTouchingNet = false;
	TArray<int32> ScoreAtGate;
};
