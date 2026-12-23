#include "Game/SkierPawn.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/AlpineRecords.h"
#include "Engine/StaticMesh.h"
#include "Game/AlpineAssets.h"
#include "Game/SkierRig.h"
#include "Game/SnowFx.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"

namespace
{
	double Follow(double Rate, double Dt) { return 1.0 - FMath::Exp(-Rate * Dt); }
}

ASkierPawn::ASkierPawn()
{
	PrimaryActorTick.bCanEverTick = false; // the game mode drives it, in step with the simulation
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->SetUsingAbsoluteLocation(true);
	Camera->SetUsingAbsoluteRotation(true);
	Rig = CreateDefaultSubobject<USkierRig>(TEXT("Rig"));
	Rig->SetupAttachment(RootComponent);
	Ghost = CreateDefaultSubobject<USkierRig>(TEXT("Ghost"));
	Ghost->SetupAttachment(RootComponent);
	Spray = CreateDefaultSubobject<USnowSpray>(TEXT("Spray"));
	Spray->SetupAttachment(RootComponent);
	Trail = CreateDefaultSubobject<USkiTrail>(TEXT("Trail"));
	Trail->SetupAttachment(RootComponent);
	Snowfall = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Snowfall"));
	Snowfall->SetupAttachment(RootComponent);
	Snowfall->SetUsingAbsoluteLocation(true);
	Snowfall->SetUsingAbsoluteRotation(true);
	Snowfall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Snowfall->SetCastShadow(false);
	Snowfall->SetBoundsScale(40.f);
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
}

UAudioComponent* ASkierPawn::AddLoop(const TCHAR* Sound)
{
	UAudioComponent* A = NewObject<UAudioComponent>(this);
	A->SetSound(LoadAlpine<USoundBase>(Sound));
	A->bAllowSpatialization = false;
	A->SetVolumeMultiplier(0.001f);
	A->SetupAttachment(RootComponent);
	A->RegisterComponent();
	A->Play();
	return A;
}

void ASkierPawn::Build(const FAlpineTrack& InTrack, bool bNight, const FLinearColor& SprayColor)
{
	Track = &InTrack;
	Rig->Build();
	Ghost->Build(LoadAlpine<UMaterialInterface>(TEXT("Materials/M_Ghost")));
	Ghost->SetVisibility(false, true);
	Spray->Build(SprayColor);
	Trail->Build();
	Snowfall->SetStaticMesh(LoadAlpine<UStaticMesh>(TEXT("Meshes/SM_Snowfall")));
	Snowfall->SetMaterial(0, LoadAlpine<UMaterialInterface>(bNight ? TEXT("Materials/MI_SnowfallNight") : TEXT("Materials/MI_SnowfallDay")));
	Wind = AddLoop(TEXT("Audio/S_Wind"));
	Carve = AddLoop(TEXT("Audio/S_Carve"));
	Skid = AddLoop(TEXT("Audio/S_Skid"));
}

void ASkierPawn::Teleported()
{
	Rig->SnapNext();
	Ghost->SnapNext();
	Trail->Clear();
	Spray->Clear();
	bSnapCamera = true;
	TvPost = INDEX_NONE;
	Trauma = 0;
}

void ASkierPawn::Land(double Impact)
{
	Rig->Compress(FMath::Clamp(Impact / 700.0, 0.0, 1.0));
	Shake(FMath::Clamp(Impact / 1400.0, 0.0, 0.5));
	Spray->Burst(LastPos, LastVel * 0.35, FMath::Clamp((int32)(Impact / 9), 6, 70), 70);
}

void ASkierPawn::Thud(const FVector& At, const FVector& Vel)
{
	Shake(0.9);
	Spray->Burst(At, Vel * 0.25, 160, 110);
}

void ASkierPawn::Show(const FSkiState& S, double Fall, double Dt)
{
	if (!Track) return;
	Clock += Dt;
	LastPos = S.Pos;
	LastVel = S.Vel;
	FSkierPose Pose;
	Pose.Pos = S.Pos;
	Pose.Normal = Track->Normal(S.Pos.X, S.Pos.Y);
	Pose.Yaw = S.Yaw;
	Pose.Edge = S.Edge;
	Pose.Tuck = S.Tuck;
	Pose.Brake = S.Brake;
	Pose.LateralAccel = S.LateralAccel;
	Pose.Speed = S.Speed();
	Pose.Fall = Fall;
	Pose.bAirborne = S.bAirborne && S.AirTime > 0.05;
	Rig->SetPose(Pose, Dt);

	MoveCamera(S, Dt);
	MakeSnow(S, Fall, Dt);
	MakeSound(S, Dt);
	Snowfall->SetWorldLocation(CameraPos);
}

void ASkierPawn::ShowGhost(bool bVisible, const FGhostSample* Sample, double Dt)
{
	const bool bShow = bVisible && Sample && Track;
	if (Ghost->IsVisible() != bShow) Ghost->SetVisibility(bShow, true);
	if (!bShow) return;
	FSkierPose Pose;
	Pose.Pos = FVector(Sample->Pos);
	Pose.Normal = Track->Normal(Pose.Pos.X, Pose.Pos.Y);
	Pose.Yaw = Sample->Yaw;
	Pose.Edge = Sample->Edge;
	Pose.Tuck = Sample->Tuck;
	Pose.LateralAccel = Sample->Lean;
	Pose.Speed = 1500;
	Pose.bAirborne = Sample->bAirborne;
	Ghost->SetPose(Pose, Dt);
}

void ASkierPawn::MakeSnow(const FSkiState& S, double Fall, double Dt)
{
	const double Speed = S.Speed();
	const FVector N = Track->Normal(S.Pos.X, S.Pos.Y);
	const FVector Along = S.Vel.GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);
	const double Powder = Track->Powder(S.Pos.X, S.Pos.Y);
	const double Load = FMath::Abs(S.LateralAccel);
	if (!S.bAirborne && Speed > 150)
	{
		// Edges throw snow to the outside of the turn; skidding and powder throw a lot more of it.
		const double Out = -FMath::Sign(S.LateralAccel);
		const FVector Side = (N ^ Along) * Out;
		const double Amount = FMath::Clamp((Load - 450) * 0.11, 0.0, 230.0) * FMath::Clamp(Speed / 1200, 0.2, 1.4) + S.Slip * 0.55 + Powder * Speed * 0.16 + Speed * 0.006;
		const FVector Spread = Side * (90 + Load * 0.13 + S.Slip * 0.45) + N * (70 + Load * 0.055 + S.Slip * 0.25 + Powder * 160);
		const double Size = 26 + Load * 0.010 + S.Slip * 0.035 + Powder * 40;
		const int32 Outside = S.LateralAccel > 0 ? 0 : 1; // the outside ski carries the weight
		Spray->Emit(Rig->SkiContact(Outside) - Along * 40, S.Vel * 0.42, Spread, FMath::Min(Amount, 420.0), Size, Dt);
	}
	if (Fall > 0.3 && Speed > 100) Spray->Emit(S.Pos, S.Vel * 0.3, N * 260, 160, 90, Dt);
	for (int32 i = 0; i < 2; ++i)
	{
		const bool bOn = !S.bAirborne && Fall < 0.2 && Speed > 60;
		const bool bOutside = (S.LateralAccel > 0) == (i == 0);
		const double Strength = 0.45 + FMath::Clamp(Load / 2200, 0.0, 0.55) * (bOutside ? 1.0 : 0.5);
		const FVector At = Rig->SkiContact(i);
		Trail->AddPoint(i, Track->OnSnow(FVector2D(At)), Along, N, 11 + S.Slip * 0.035 + S.Brake * 60, bOn ? Strength : 0.0);
	}
	Spray->Advance(Dt, CameraPos, *Track);
}

void ASkierPawn::MakeSound(const FSkiState& S, double Dt)
{
	const double V = FMath::Clamp(S.Speed() / 3300.0, 0.0, 1.2);
	const double Snow = S.bAirborne ? 0.0 : 1.0;
	const double Near = SoundScale;
	Wind->SetVolumeMultiplier(FMath::Max(0.001, (0.10 + 0.95 * V * V) * Near));
	Wind->SetPitchMultiplier(0.8 + 0.55 * V);
	Carve->SetVolumeMultiplier(FMath::Max(0.001, Snow * FMath::Clamp(0.12 * V + FMath::Abs(S.LateralAccel) / 3800, 0.0, 0.75) * Near));
	Carve->SetPitchMultiplier(0.75 + 0.45 * V);
	Skid->SetVolumeMultiplier(FMath::Max(0.001, Snow * FMath::Clamp(S.Slip / 900, 0.0, 0.9) * Near));
	Skid->SetPitchMultiplier(0.8 + 0.3 * V);
}

void ASkierPawn::MoveCamera(const FSkiState& S, double Dt)
{
	const double Speed = S.Speed(), V = FMath::Clamp(Speed / 3400.0, 0.0, 1.2);
	const double X = S.Pos.X, LineYaw = Track->CenterYaw(X);
	// Look where the course goes more than where the skis point, so the view does not swing with every turn.
	const FVector2D Travel = Speed > 100 ? FVector2D(S.Vel).GetSafeNormal() : FVector2D(FMath::Cos(LineYaw), FMath::Sin(LineYaw));
	const FVector2D Course(FMath::Cos(LineYaw), FMath::Sin(LineYaw));
	const FVector2D Dir = (Travel * 0.45 + Course * 0.55).GetSafeNormal();
	const double Tan = (Track->Height(X + 600, S.Pos.Y) - Track->Height(X - 600, S.Pos.Y)) / 1200.0;

	FVector WantPos, WantLook;
	double WantFov = 82, WantRoll = 0, PosRate = 9, LookRate = 12;
	switch (Mode)
	{
	case ESkiCamera::Goggles:
		WantPos = Rig->HeadPosition() + FVector(Travel, 0) * 16 + FVector(0, 0, 3);
		WantLook = WantPos + FVector(Travel * 0.7 + Course * 0.3, Tan + 0.03) * 1000;
		WantFov = 92 + 14 * V;
		WantRoll = FMath::Clamp(S.LateralAccel / 981.0, -2.5, 2.5) * 5.0;
		PosRate = 60; LookRate = 9;
		break;
	case ESkiCamera::Television:
	{
		// Cameramen stand every 70 m, alternating sides, and pan with the skier.
		constexpr double Gap = 7000.0;
		const int32 Post = FMath::FloorToInt32((X + 1500) / Gap);
		const double Side = Post % 2 ? 1.0 : -1.0;
		const double At = Post * Gap + 4300;
		const FVector Tripod = Track->OnSnow(Track->PointAt(At, Side * Track->Def().PisteHalfWidth * 0.62), 170 + (Post % 3 == 2 ? 420 : 0));
		if (Post != TvPost) { TvPost = Post; bSnapCamera = true; }
		WantPos = Tripod;
		WantLook = S.Pos + FVector(0, 0, 80);
		const double Range = FVector::Dist(Tripod, WantLook);
		WantFov = FMath::Clamp(FMath::RadiansToDegrees(2 * FMath::Atan(620.0 / FMath::Max(Range, 300.0))), 17.0, 62.0);
		PosRate = 100; LookRate = 14;
		break;
	}
	case ESkiCamera::Finish:
	{
		const double A = LineYaw + UE_DOUBLE_PI + 0.55 * FMath::Sin(Clock * 0.25) + 0.5;
		// Looking back up the hill, with the skier to the right of the result panel.
		const FVector ToSkier(FMath::Cos(A), FMath::Sin(A), 0);
		WantPos = S.Pos - ToSkier * 520 + FVector(0, 0, 165);
		WantLook = S.Pos - FVector(-ToSkier.Y, ToSkier.X, 0) * 150 + FVector(0, 0, 105);
		WantFov = 58; PosRate = 2.2; LookRate = 6;
		break;
	}
	default:
	{
		const bool bClose = Mode == ESkiCamera::Close;
		// The view starts inside the start hut, just behind the skier, and drops back once out on the hill.
		const double Out = FMath::SmoothStep(150.0, 1500.0, X);
		const double Back = FMath::Lerp(235.0, (bClose ? 330.0 : 560.0) + 90 * V, Out), Up = FMath::Lerp(165.0, (bClose ? 150.0 : 225.0) - 25 * V, Out);
		WantPos = S.Pos - FVector(Dir, Tan * 0.92) * Back + FVector(0, 0, Up);
		WantLook = S.Pos + FVector(Dir, Tan * 0.80) * (bClose ? 600 : 750) + FVector(0, 0, 105);
		WantFov = 80 + 24 * V;
		WantRoll = FMath::Clamp(S.LateralAccel / 981.0, -2.5, 2.5) * 1.3;
		PosRate = 13; LookRate = 11;
	}
	}

	if (Mode != ESkiCamera::Television)
	{
		// Stay on the piste side of the safety net.
		const double Lat = Track->Lateral(WantPos.X, WantPos.Y), Over = FMath::Abs(Lat) - (Track->NetLateral() - 260);
		if (Over > 0) WantPos -= FVector(-FMath::Sin(LineYaw), FMath::Cos(LineYaw), 0) * FMath::Sign(Lat) * Over;
	}

	if (bSnapCamera || FVector::Dist(CameraPos, WantPos) > 6000)
	{
		CameraPos = WantPos; CameraLook = WantLook; CameraFov = WantFov; CameraRoll = WantRoll;
		bSnapCamera = false;
	}
	// Moving along with the skier first keeps the distance steady at any speed; the rest is smoothing.
	if (Mode != ESkiCamera::Television) { CameraPos += S.Vel * Dt; CameraLook += S.Vel * Dt; }
	CameraPos = FMath::Lerp(CameraPos, WantPos, Follow(PosRate, Dt));
	CameraLook = FMath::Lerp(CameraLook, WantLook, Follow(LookRate, Dt));
	CameraFov = FMath::Lerp(CameraFov, WantFov, Follow(4, Dt));
	CameraRoll = FMath::Lerp(CameraRoll, WantRoll, Follow(6, Dt));
	const double Floor = Track->Height(CameraPos.X, CameraPos.Y) + (Mode == ESkiCamera::Goggles ? 40 : 85);
	CameraPos.Z = FMath::Max(CameraPos.Z, Floor);

	Trauma = FMath::Max(0.0, Trauma - Dt * 1.5);
	const double Buzz = Mode == ESkiCamera::Television || Mode == ESkiCamera::Finish ? 0.0 : (S.bAirborne ? 0.0 : V * V * 0.22);
	const double Jolt = Trauma * Trauma * 3.0 + Buzz;
	FRotator Rot = (CameraLook - CameraPos).Rotation();
	Rot.Pitch += Jolt * FMath::PerlinNoise1D(Clock * 11.0);
	Rot.Yaw += Jolt * FMath::PerlinNoise1D(Clock * 11.0 + 40.0);
	Rot.Roll = CameraRoll + Jolt * FMath::PerlinNoise1D(Clock * 9.0 + 80.0);
	Camera->SetWorldLocationAndRotation(CameraPos, Rot);
	Camera->SetFieldOfView(CameraFov);
}
