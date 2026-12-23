#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AlpineCapture.generated.h"

/** Plays the game by itself for screenshots and checks. Does nothing unless -AlpineShots is on the command line.
 *
 *  -AlpineShots=3,8,15              seconds at which to save a picture; the game quits after the last one
 *  -AlpineKeys=1:Down,2:Enter,9:+D,10:-D   presses real keys: name = tap, +name = hold, -name = let go,
 *                                   !text = console command, such as !ProfileGPU
 *  -AlpineAuto                      the autopilot races instead of the player
 *  -AlpineSave                      keeps records between test runs, in AlpineTest.sav
 */
UCLASS()
class ALPINE_API UAlpineCapture : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static bool IsRunning();
	/** Test runs leave the player's records alone. With -AlpineSave they use a save file of their own. */
	static bool UsesTestSave();
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override { return IsRunning(); }
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool Step(float Dt);
	void Press(const FString& Key) const;

	FTSTicker::FDelegateHandle Ticker;
	TArray<double> Shots;
	TArray<TPair<double, FString>> Keys;
	FString Prefix;
	double Clock = 0.0, FrameSum = 0.0, WorstFrame = 0.0;
	int32 Frames = 0, SlowFrames = 0, NextShot = 0, NextKey = 0;
};
