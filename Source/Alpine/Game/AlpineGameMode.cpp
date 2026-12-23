#include "Game/AlpineGameMode.h"
#include "Alpine.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Game/AlpineAssets.h"
#include "Game/AlpineCourse.h"
#include "Game/AlpinePlayerController.h"
#include "Game/AlpineSession.h"
#include "Game/SkierPawn.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UI/SAlpineUi.h"

namespace
{
	constexpr double CountdownLength = 3.0;
	constexpr double CrashLength = 1.7;
	const ESkiCamera PlayerCameras[] = { ESkiCamera::Chase, ESkiCamera::Close, ESkiCamera::Goggles };
}

AAlpineGameMode::AAlpineGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = nullptr; // spawned here once the course is known
	PlayerControllerClass = AAlpinePlayerController::StaticClass();
}

void AAlpineGameMode::BeginPlay()
{
	Super::BeginPlay();
	if (!GIsEditor) GAreScreenMessagesEnabled = false;
	SessionPtr = GetGameInstance()->GetSubsystem<UAlpineSession>();
	SessionPtr->ApplyVolume();
	for (TActorIterator<AAlpineCourse> It(GetWorld()); It; ++It) Course = *It;
	if (!Course) UE_LOG(LogAlpine, Error, TEXT("This map has no AlpineCourse actor, so the gates and forest are missing."));
	const EAlpineTrack Id = Course ? Course->TrackId : EAlpineTrack::GiantSlalom;
	TrackPtr = &FAlpineTrack::Get(Id);
	Pilot = MakeUnique<FSkiAutopilot>(*TrackPtr);

	Pawn = GetWorld()->SpawnActor<ASkierPawn>();
	Pawn->Build(*TrackPtr, Course && Course->bNight, Course ? Course->SprayColor : FLinearColor::White);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC) PC->Possess(Pawn);

	Music = UGameplayStatics::SpawnSound2D(this, LoadAlpine<USoundBase>(TEXT("Audio/S_Menu")), 0.55f, 1, 0, nullptr, false, false);
	const FVector Finish = TrackPtr->OnSnow(TrackPtr->PointAt(TrackPtr->FinishX() + 2500, 0), 150);
	Crowd = UGameplayStatics::SpawnSound2D(this, LoadAlpine<USoundBase>(TEXT("Audio/S_Crowd")), 0.001f, 1, 0, nullptr, false, false);

	const TCHAR* Cmd = FCommandLine::Get();
	bAutoSki = FParse::Param(Cmd, TEXT("AlpineAuto"));
	FParse::Value(Cmd, TEXT("AlpineCamera="), PlayerCamera);
	FParse::Value(Cmd, TEXT("AlpineSteer="), ForcedSteer);
	FParse::Value(Cmd, TEXT("AlpineLaps="), LapsLeft);
	PlayerCamera = FMath::Clamp(PlayerCamera, 0, 2);

	if (GEngine && GEngine->GameViewport)
	{
		SAssignNew(Ui, SAlpineUi).Game(this);
		GEngine->GameViewport->AddViewportWidgetContent(Ui.ToSharedRef(), 10);
	}
	const bool bRace = SessionPtr->bRaceOnLoad || bAutoSki;
	SessionPtr->bRaceOnLoad = false;
	Enter(bRace ? EAlpinePhase::Countdown : EAlpinePhase::Menu);
}

void AAlpineGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Ui && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Ui.ToSharedRef());
	Ui.Reset();
	Super::EndPlay(Reason);
}

void AAlpineGameMode::Play(const TCHAR* Sound, float Volume, float Pitch) const
{
	UGameplayStatics::PlaySound2D(this, LoadAlpine<USoundBase>(Sound), Volume, Pitch);
}

void AAlpineGameMode::PlayUi(const TCHAR* Sound) const { Play(Sound, 0.7f); }

void AAlpineGameMode::PlaceAtStart()
{
	Now = FSkiState();
	Now.Pos = TrackPtr->OnSnow(FVector2D(0, TrackPtr->CenterY(0)));
	Now.Yaw = TrackPtr->CenterYaw(0);
	Before = Shown = Now;
	RacePtr = MakeUnique<FAlpineRace>(*TrackPtr);
	Recording = FGhostRun();
	Cleared.Reset();
	Events.Reset();
	EventAge = 100;
	CrashTimer = 0;
	bNewBest = false;
	Stepper.Reset();
	if (Course) Course->ResetGates();
	Pawn->Teleported();
}

void AAlpineGameMode::Enter(EAlpinePhase Next)
{
	const EAlpinePhase Last = CurrentPhase;
	CurrentPhase = Next;
	PhaseClock = 0;
	UGameplayStatics::SetGamePaused(this, false);
	const auto PushOff = [this] { Now.Vel = FVector(FMath::Cos(Now.Yaw), FMath::Sin(Now.Yaw), 0) * TrackPtr->Def().Tuning.PushOffSpeed; };
	switch (Next)
	{
	case EAlpinePhase::Menu:
		PlaceAtStart();
		PushOff();
		Pawn->SetCamera(ESkiCamera::Television);
		Pawn->SetSkiSoundVolume(0.25);
		if (Music && !Music->IsPlaying()) Music->Play();
		break;
	case EAlpinePhase::Countdown:
	{
		PlaceAtStart();
		BeepsDone = 0;
		const FTrackRecord* Record = SessionPtr->Save->Find(TrackPtr->Def().Key);
		BestBefore = Record ? Record->BestScore : -1;
		Pawn->SetCamera(PlayerCameras[PlayerCamera]);
		Pawn->SetSkiSoundVolume(1);
		if (Music) Music->FadeOut(1.2f, 0.f);
		break;
	}
	case EAlpinePhase::Racing:
		PushOff();
		break;
	case EAlpinePhase::Finished:
		Pawn->SetCamera(ESkiCamera::Finish);
		break;
	}
	if (Ui && (Next != EAlpinePhase::Racing || Last != EAlpinePhase::Countdown)) Ui->PhaseChanged();
}

void AAlpineGameMode::ChooseTrack(EAlpineTrack Id)
{
	if (Course && Id == Course->TrackId) { Enter(EAlpinePhase::Countdown); return; }
	if (NextTrack != EAlpineTrack::Num) return;
	NextTrack = Id;
	SessionPtr->bRaceOnLoad = true;
	// Opening a level freezes the picture, so give the interface a moment to show what is happening.
	FTimerHandle Unused;
	GetWorldTimerManager().SetTimer(Unused, [this, Id] { UGameplayStatics::OpenLevel(this, FName(*UAlpineSession::MapPath(Id))); }, 0.1f, false);
}

void AAlpineGameMode::Restart()
{
	if (CurrentPhase != EAlpinePhase::Menu) Enter(EAlpinePhase::Countdown);
}

void AAlpineGameMode::OpenMenu() { Enter(EAlpinePhase::Menu); }

void AAlpineGameMode::TogglePause()
{
	if (CurrentPhase == EAlpinePhase::Menu || CurrentPhase == EAlpinePhase::Finished) return;
	UGameplayStatics::SetGamePaused(this, !UGameplayStatics::IsGamePaused(this));
	if (Ui) Ui->PhaseChanged();
}

void AAlpineGameMode::CycleCamera()
{
	if (CurrentPhase != EAlpinePhase::Racing && CurrentPhase != EAlpinePhase::Countdown) return;
	PlayerCamera = (PlayerCamera + 1) % UE_ARRAY_COUNT(PlayerCameras);
	Pawn->SetCamera(PlayerCameras[PlayerCamera]);
}

bool AAlpineGameMode::AheadOfBest(int32& OutPoints) const
{
	const FTrackRecord* Record = SessionPtr->Save->Find(TrackPtr->Def().Key);
	const int32 Gate = RacePtr->NextGate() - 1;
	if (!Record || CurrentPhase != EAlpinePhase::Racing || !Record->GateScores.IsValidIndex(Gate)) return false;
	OutPoints = RacePtr->GateScores()[Gate] - Record->GateScores[Gate];
	return true;
}

FSkiInput AAlpineGameMode::PlayerInput() const
{
	if (CurrentPhase == EAlpinePhase::Menu || bAutoSki)
	{
		FSkiInput In = Pilot->Drive(Now);
		if (bAutoSki && ForcedSteer != 0) In.Steer = ForcedSteer;
		if (bAutoSki && BestBefore >= 0) In.Brake = FMath::Max(In.Brake, 0.12);
		return In;
	}
	const AAlpinePlayerController* PC = GetWorld()->GetFirstPlayerController<AAlpinePlayerController>();
	return PC ? PC->SkiInput() : FSkiInput();
}

void AAlpineGameMode::StepOnce()
{
	constexpr double Dt = SkiSim::FixedStep;
	Before = Now;
	if (CurrentPhase == EAlpinePhase::Countdown) return;

	FSkiInput In = PlayerInput();
	if (CrashTimer > 0) In = { 0, 0, 1 };
	if (CurrentPhase == EAlpinePhase::Finished)
	{
		In = Pilot->Drive(Now);
		In.Tuck = 0;
		In.Brake = PhaseClock > 0.5 ? 1.0 : 0.0;
	}
	const FVector From = Now.Pos;
	SkiSim::Step(Now, In, TrackPtr->Def().Tuning, *TrackPtr, Dt);
	Landing = FMath::Max(Landing, Now.LandingImpact);

	// Nobody gets past the net.
	const double Lat = TrackPtr->Lateral(Now.Pos.X, Now.Pos.Y), Limit = TrackPtr->NetLateral() + 15;
	if (FMath::Abs(Lat) > Limit)
	{
		const double Yaw = TrackPtr->CenterYaw(Now.Pos.X);
		const FVector Out = FVector(-FMath::Sin(Yaw), FMath::Cos(Yaw), 0) * FMath::Sign(Lat);
		Now.Pos -= Out * (FMath::Abs(Lat) - Limit);
		Now.Pos.Z = FMath::Max(Now.Pos.Z, TrackPtr->Height(Now.Pos.X, Now.Pos.Y));
		Now.Vel -= Out * FMath::Max(0.0, Now.Vel | Out) * 1.25;
	}
	if (Course) Course->TouchGates(Now.Pos, Now.Vel);
	if (CurrentPhase == EAlpinePhase::Finished) return;

	RacePtr->Step(From, Now.Pos, Dt, Events);
	if (CurrentPhase == EAlpinePhase::Racing) Recording.Record(RacePtr->Time(), Now);
	if (CrashTimer > 0 && (CrashTimer -= Dt) <= 0) StandUp();
}

void AAlpineGameMode::Crash()
{
	CrashTimer = CrashLength;
	Pawn->Thud(Now.Pos, Now.Vel);
	Now.Vel *= 0.45;
}

void AAlpineGameMode::StandUp()
{
	// Back on the racing line, a little above where the crash happened but below the last gate.
	CrashTimer = 0;
	const int32 Last = RacePtr->NextGate() - 1;
	double X = Now.Pos.X - 900;
	if (TrackPtr->Gates().IsValidIndex(Last)) X = FMath::Max(X, TrackPtr->Gates()[Last].Center.X + 80);
	X = FMath::Max(X, 100.0);
	const double Slope = (Pilot->LineY(X + 100) - Pilot->LineY(X)) / 100;
	Now = FSkiState();
	Now.Pos = TrackPtr->OnSnow(FVector2D(X, Pilot->LineY(X)));
	Now.Yaw = FMath::Atan(Slope);
	Now.Vel = FVector(FMath::Cos(Now.Yaw), FMath::Sin(Now.Yaw), 0) * TrackPtr->Def().Tuning.PushOffSpeed;
	Before = Now;
	Pawn->Teleported();
}

void AAlpineGameMode::Handle(const FRaceEvent& E)
{
	const bool bDemo = CurrentPhase == EAlpinePhase::Menu;
	if (E.Type == ERaceEvent::Crashed) Crash();
	if (E.Type == ERaceEvent::GatePassed || E.Type == ERaceEvent::GateMissed) Cleared.Add(E.Type == ERaceEvent::GatePassed);
	if (bDemo) return;

	RecentEvent = E;
	EventAge = 0;
	switch (E.Type)
	{
	case ERaceEvent::GatePassed:
		// The chime climbs with the streak.
		Play(TEXT("Audio/S_GatePass"), 0.35f + 0.35f * E.Precision, 0.84f + 0.032f * FMath::Min(RacePtr->Streak(), 12));
		if (E.bPoleHit) { Play(TEXT("Audio/S_PoleHit"), 0.8f, FMath::FRandRange(0.92f, 1.1f)); Pawn->Shake(0.28); }
		break;
	case ERaceEvent::GateMissed:
		Play(TEXT("Audio/S_Miss"), 0.7f);
		break;
	case ERaceEvent::Crashed:
		Play(TEXT("Audio/S_Crash"));
		break;
	case ERaceEvent::Finished:
		bNewBest = SessionPtr->Save->SubmitRun(TrackPtr->Def().Key, RacePtr->Score(), RacePtr->Time(), RacePtr->GateScores(), Recording);
		SessionPtr->Store();
		Play(TEXT("Audio/S_Finish"), bNewBest ? 0.9f : 0.5f);
		UE_LOG(LogAlpine, Display, TEXT("Run finished: %s, %d points, %.2f s, %d missed, %d crashes"), *TrackPtr->Def().Key.ToString(), RacePtr->Score(), RacePtr->Time(), RacePtr->Missed(), RacePtr->Crashes());
		Enter(EAlpinePhase::Finished);
		break;
	}
}

void AAlpineGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Dt = FMath::Min((double)DeltaSeconds, 0.25);
	PhaseClock += Dt;
	EventAge += Dt;

	if (CurrentPhase == EAlpinePhase::Countdown)
	{
		const int32 Due = FMath::Min(3, FMath::FloorToInt32(PhaseClock) + 1);
		while (BeepsDone < Due && PhaseClock < CountdownLength) { Play(TEXT("Audio/S_BeepLow"), 0.6f); ++BeepsDone; }
		if (PhaseClock >= CountdownLength) { Play(TEXT("Audio/S_BeepHigh"), 0.7f); Enter(EAlpinePhase::Racing); }
	}

	Landing = 0;
	Stepper.Advance(Dt, [this] { StepOnce(); });
	const TArray<FRaceEvent> Happened = MoveTemp(Events);
	Events.Reset();
	for (const FRaceEvent& E : Happened) Handle(E);
	if (Landing > 120) { Pawn->Land(Landing); Play(TEXT("Audio/S_Land"), FMath::Clamp(Landing / 900, 0.15, 1.0) * (CurrentPhase == EAlpinePhase::Menu ? 0.2 : 1)); }
	if (CurrentPhase == EAlpinePhase::Menu && (RacePtr->IsFinished() || RacePtr->Time() > 150)) Enter(EAlpinePhase::Menu);

	Shown = Now;
	const double A = Stepper.Alpha();
	Shown.Pos = FMath::Lerp(Before.Pos, Now.Pos, A);
	Shown.Yaw = Before.Yaw + FMath::FindDeltaAngleRadians(Before.Yaw, Now.Yaw) * A;
	Pawn->Show(Shown, CrashTimer > 0.25 ? 1.0 : 0.0, Dt);

	FGhostSample Sample;
	const FTrackRecord* Record = SessionPtr->Save->Find(TrackPtr->Def().Key);
	const bool bGhost = CurrentPhase == EAlpinePhase::Racing && SessionPtr->Save->bShowGhost && Record && RacePtr->Time() < Record->Ghost.Duration() && Record->Ghost.Sample(RacePtr->Time(), Sample);
	Pawn->ShowGhost(bGhost, &Sample, Dt);

	if (Crowd)
	{
		if (!Crowd->IsPlaying()) Crowd->Play();
		const double Away = FMath::Abs(Shown.Pos.X - TrackPtr->FinishX() - 3000);
		const double Loud = FMath::Square(FMath::Clamp(1 - Away / 22000, 0.0, 1.0)) * (CurrentPhase == EAlpinePhase::Menu ? 0.15 : 0.75);
		Crowd->SetVolumeMultiplier(FMath::Max(0.001, Loud));
	}
	if (CurrentPhase == EAlpinePhase::Finished && PhaseClock > 3 && LapsLeft > 1) { --LapsLeft; Restart(); }
}
