#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Core/AlpineTrack.h"
#include "AlpineRecords.generated.h"

/** One moment of a recorded run. */
USTRUCT()
struct ALPINE_API FGhostSample
{
	GENERATED_BODY()

	UPROPERTY() float Time = 0.f;
	UPROPERTY() FVector3f Pos = FVector3f::ZeroVector;
	UPROPERTY() float Yaw = 0.f;
	UPROPERTY() float Edge = 0.f;
	UPROPERTY() float Tuck = 0.f;
	UPROPERTY() float Lean = 0.f;
	UPROPERTY() bool bAirborne = false;
};

USTRUCT()
struct ALPINE_API FGhostRun
{
	GENERATED_BODY()

	static constexpr double SampleInterval = 0.05;

	UPROPERTY() TArray<FGhostSample> Samples;

	/** Keeps a sample if enough time has passed since the previous one. */
	void Record(double Time, const FSkiState& State);
	/** Smoothly interpolated pose, clamped to the ends of the run. False when nothing was recorded. */
	bool Sample(double Time, FGhostSample& Out) const;
	double Duration() const { return Samples.Num() ? Samples.Last().Time : 0.0; }
};

USTRUCT()
struct ALPINE_API FTrackRecord
{
	GENERATED_BODY()

	UPROPERTY() int32 BestScore = 0;
	UPROPERTY() float BestTime = 0.f; // fastest finish, not necessarily the best score
	UPROPERTY() int32 Runs = 0;
	UPROPERTY() TArray<int32> GateScores; // of the best-scoring run
	UPROPERTY() FGhostRun Ghost;          // of the best-scoring run
};

UCLASS()
class ALPINE_API UAlpineSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() TMap<FName, FTrackRecord> Records;
	UPROPERTY() float MasterVolume = 0.8f;
	UPROPERTY() bool bShowGhost = true;
	UPROPERTY() int32 Quality = 2;

	/** Stores a finished run. Returns true when it is a new best score. */
	bool SubmitRun(FName TrackKey, int32 Score, double Time, const TArray<int32>& GateScores, const FGhostRun& Ghost);
	const FTrackRecord* Find(FName TrackKey) const { return Records.Find(TrackKey); }
};
