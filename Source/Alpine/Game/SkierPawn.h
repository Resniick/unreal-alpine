#pragma once

#include "CoreMinimal.h"
#include "Core/AlpineTrack.h"
#include "GameFramework/Pawn.h"
#include "SkierPawn.generated.h"

class UAudioComponent;
class UCameraComponent;
class USkierRig;
class USkiTrail;
class USnowSpray;
class UStaticMeshComponent;

UENUM()
enum class ESkiCamera : uint8
{
	Chase,
	Close,
	Goggles,
	Television,
	Finish
};

/** The racer on screen: body, snow, sound and camera. It shows a simulated state and decides nothing itself. */
UCLASS()
class ALPINE_API ASkierPawn : public APawn
{
	GENERATED_BODY()

public:
	ASkierPawn();
	void Build(const FAlpineTrack& InTrack, bool bNight, const FLinearColor& SprayColor);

	/** Draws the skier at a simulated moment. */
	void Show(const FSkiState& State, double Fall, double DeltaSeconds);
	void ShowGhost(bool bVisible, const struct FGhostSample* Sample, double DeltaSeconds);
	void SetCamera(ESkiCamera InMode) { Mode = InMode; bSnapCamera = true; }
	ESkiCamera CameraMode() const { return Mode; }
	void Teleported();
	void Land(double Impact);
	void Thud(const FVector& At, const FVector& Vel);
	void Shake(double Amount) { Trauma = FMath::Min(1.0, Trauma + Amount); }
	void SetSkiSoundVolume(double Volume) { SoundScale = Volume; }

private:
	void MoveCamera(const FSkiState& State, double Dt);
	void MakeSnow(const FSkiState& State, double Fall, double Dt);
	void MakeSound(const FSkiState& State, double Dt);
	UAudioComponent* AddLoop(const TCHAR* Sound);

	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<USkierRig> Rig;
	UPROPERTY() TObjectPtr<USkierRig> Ghost;
	UPROPERTY() TObjectPtr<USnowSpray> Spray;
	UPROPERTY() TObjectPtr<USkiTrail> Trail;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Snowfall;
	UPROPERTY() TObjectPtr<UAudioComponent> Wind;
	UPROPERTY() TObjectPtr<UAudioComponent> Carve;
	UPROPERTY() TObjectPtr<UAudioComponent> Skid;

	const FAlpineTrack* Track = nullptr;
	ESkiCamera Mode = ESkiCamera::Chase;
	FVector LastPos = FVector::ZeroVector;
	FVector LastVel = FVector::ZeroVector;
	FVector CameraPos = FVector::ZeroVector;
	FVector CameraLook = FVector::ZeroVector;
	double CameraFov = 80.0, CameraRoll = 0.0, Trauma = 0.0, Clock = 0.0, SoundScale = 1.0;
	int32 TvPost = INDEX_NONE;
	bool bSnapCamera = true;
};
