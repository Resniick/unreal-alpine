#pragma once

#include "CoreMinimal.h"
#include "Core/AlpineTrack.h"
#include "GameFramework/Actor.h"
#include "AlpineCourse.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

/** Everything standing on the mountain: gates, nets, trees, finish area, lift and floodlights.
 *  Select it in the editor and press Rebuild after changing the track in AlpineTrack.cpp. */
UCLASS()
class ALPINE_API AAlpineCourse : public AActor
{
	GENERATED_BODY()

public:
	AAlpineCourse();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Alpine") EAlpineTrack TrackId = EAlpineTrack::GiantSlalom;
	UPROPERTY(EditAnywhere, Category = "Alpine") bool bNight = false;
	/** Brightness and tint of snow in the air. */
	UPROPERTY(EditAnywhere, Category = "Alpine") FLinearColor SprayColor = FLinearColor(2.2f, 2.25f, 2.35f);
	/** 1 is the designed forest. Lower it on slow machines. */
	UPROPERTY(EditAnywhere, Category = "Alpine", meta = (ClampMin = 0, ClampMax = 2)) float TreeAmount = 1.f;

	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Alpine") void Rebuild();

	/** Knocks over any gate pole the skier touches. */
	void TouchGates(const FVector& Pos, const FVector& Vel);
	void ResetGates();
	const FAlpineTrack& Track() const { return FAlpineTrack::Get(TrackId); }

private:
	struct FBend { FQuat Rest = FQuat::Identity; FVector Axis = FVector::YAxisVector; double Angle = 0, Speed = 0; bool bActive = false; };

	UInstancedStaticMeshComponent* AddInstanced(const TCHAR* Mesh, bool bShadow = true, const TCHAR* Material = nullptr);
	UStaticMeshComponent* AddSingle(const TCHAR* Mesh, const FTransform& At);
	void BuildGates();
	void BuildForest();
	void BuildNets();
	void BuildFinish();
	void BuildLift();
	void BuildFloodlights();
	FVector CablePoint(double Distance, double Side) const;

	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> GateParts; // two per gate: turning side, outer side
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Built;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Gondolas;
	UPROPERTY() TArray<FVector> PylonTops;
	TArray<FBend> Bends;
	double LiftClock = 0.0;
};
