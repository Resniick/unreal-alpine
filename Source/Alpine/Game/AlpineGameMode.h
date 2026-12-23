#pragma once

#include "CoreMinimal.h"
#include "Core/AlpineRace.h"
#include "Core/AlpineRecords.h"
#include "Core/SkiAutopilot.h"
#include "GameFramework/GameModeBase.h"
#include "AlpineGameMode.generated.h"

class AAlpineCourse;
class ASkierPawn;
class SAlpineUi;
class UAlpineSession;
class UAudioComponent;

enum class EAlpinePhase : uint8
{
	Menu,      // a demo skier runs in the background
	Countdown,
	Racing,
	Finished
};

/** Runs the game: menu, countdown, the race itself and the result. */
UCLASS()
class ALPINE_API AAlpineGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAlpineGameMode();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	// Commands from the interface and the controller
	void ChooseTrack(EAlpineTrack Id);
	void Restart();
	void OpenMenu();
	void TogglePause();
	void CycleCamera();
	void PlayUi(const TCHAR* Sound) const;

	// What the interface shows
	EAlpinePhase Phase() const { return CurrentPhase; }
	double PhaseTime() const { return PhaseClock; }
	const FAlpineTrack& Track() const { return *TrackPtr; }
	const FAlpineRace& Race() const { return *RacePtr; }
	const FSkiState& Skier() const { return Shown; }
	UAlpineSession& Session() const { return *SessionPtr; }
	bool IsCrashed() const { return CrashTimer > 0; }
	/** The track being opened, or Num when none is. */
	EAlpineTrack Loading() const { return NextTrack; }
	bool WasNewBest() const { return bNewBest; }
	/** Best score before this run, or -1 when there was none. */
	int32 PreviousBest() const { return BestBefore; }
	const TArray<bool>& GateResults() const { return Cleared; }
	/** Points ahead of the best run at the last gate. False when there is nothing to compare with. */
	bool AheadOfBest(int32& OutPoints) const;
	const FRaceEvent& LastEvent() const { return RecentEvent; }
	double SinceLastEvent() const { return EventAge; }

private:
	void Enter(EAlpinePhase Next);
	void PlaceAtStart();
	void StepOnce();
	void Handle(const FRaceEvent& Event);
	void Crash();
	void StandUp();
	void Play(const TCHAR* Sound, float Volume = 1.f, float Pitch = 1.f) const;
	FSkiInput PlayerInput() const;

	UPROPERTY() TObjectPtr<AAlpineCourse> Course;
	UPROPERTY() TObjectPtr<ASkierPawn> Pawn;
	UPROPERTY() TObjectPtr<UAlpineSession> SessionPtr;
	UPROPERTY() TObjectPtr<UAudioComponent> Music;
	UPROPERTY() TObjectPtr<UAudioComponent> Crowd;
	TSharedPtr<SAlpineUi> Ui;

	const FAlpineTrack* TrackPtr = nullptr;
	TUniquePtr<FAlpineRace> RacePtr;
	TUniquePtr<FSkiAutopilot> Pilot;
	FSkiStepper Stepper;
	FSkiState Now, Before, Shown;
	FGhostRun Recording;
	TArray<bool> Cleared;
	TArray<FRaceEvent> Events;
	FRaceEvent RecentEvent{ ERaceEvent::Finished };
	EAlpinePhase CurrentPhase = EAlpinePhase::Menu;
	double PhaseClock = 0.0, EventAge = 100.0, CrashTimer = 0.0, Landing = 0.0;
	int32 BestBefore = -1;
	EAlpineTrack NextTrack = EAlpineTrack::Num;
	int32 BeepsDone = 0;
	int32 PlayerCamera = 0;
	bool bNewBest = false;

	// Test switches, see also AlpineCapture.h. -AlpineAuto lets the autopilot race.
	// -AlpineSteer=1 holds the skis over to test crashes, -AlpineLaps=2 skis again (slower) to show the ghost.
	bool bAutoSki = false;
	float ForcedSteer = 0.f;
	int32 LapsLeft = 1;
};
