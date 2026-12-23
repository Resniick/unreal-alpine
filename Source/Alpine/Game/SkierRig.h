#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "SkierRig.generated.h"

class UPoseableMeshComponent;
class UStaticMeshComponent;
class UMaterialInterface;

/** Everything the body needs to know about the moment. */
struct FSkierPose
{
	FVector Pos = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	double Yaw = 0.0;
	double Edge = 0.0;
	double Tuck = 0.0;
	double Brake = 0.0;
	double LateralAccel = 0.0;
	double Speed = 0.0;
	double Fall = 0.0; // 1 = lying in the net
	bool bAirborne = false;
};

/** A ski racer posed entirely by code: mannequin body, helmet, boots, skis and poles. */
UCLASS()
class ALPINE_API USkierRig : public USceneComponent
{
	GENERATED_BODY()

public:
	USkierRig();

	/** Call once after registration. GhostMaterial replaces every surface when given. */
	void Build(UMaterialInterface* GhostMaterial = nullptr);
	void SetPose(const FSkierPose& Pose, double DeltaSeconds);
	/** Presses the skier down, e.g. on landing. 0..1 */
	void Compress(double Amount) { CrouchVelocity += Amount * 9.0; }
	void SnapNext() { bSnap = true; }

	FVector SkiContact(int32 Side) const { return SkiWorld[Side]; }
	FVector HeadPosition() const { return HeadWorld; }

private:
	void SolveBody(const FSkierPose& Pose, double Time);
	int32 Bone(const TCHAR* Name) const;
	UStaticMeshComponent* AddPart(const TCHAR* Mesh, UMaterialInterface* Override);

	UPROPERTY() TObjectPtr<UPoseableMeshComponent> Body;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Skis;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Boots;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Poles;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Helmet;

	TArray<FTransform> Reference; // bind pose, X forward, Y right, Z up
	TArray<int32> Parents;
	TMap<FName, int32> BoneIndex;

	FVector SkiWorld[2] = { FVector::ZeroVector, FVector::ZeroVector };
	FVector HeadWorld = FVector::ZeroVector;
	FVector SmoothNormal = FVector::UpVector;
	double Lean = 0.0, Tuck = 0.0, Skid = 0.0, SkidSide = 1.0, Air = 0.0, Fall = 0.0, Turn = 0.0;
	double Crouch = 0.0, CrouchVelocity = 0.0;
	double Clock = 0.0;
	bool bSnap = true;
};
