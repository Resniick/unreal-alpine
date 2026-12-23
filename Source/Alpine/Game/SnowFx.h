#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "SnowFx.generated.h"

class ISkiSlope;

/** Snow thrown up by the skis: a few hundred soft puffs simulated on the CPU and drawn as one instanced mesh. */
UCLASS()
class ALPINE_API USnowSpray : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	USnowSpray();
	void Build(const FLinearColor& Color);
	/** Amount is puffs per second. */
	void Emit(const FVector& From, const FVector& BaseVelocity, const FVector& Spread, double Amount, double Size, double Dt);
	void Burst(const FVector& From, const FVector& BaseVelocity, int32 Count, double Size);
	void Advance(double Dt, const FVector& CameraPos, const ISkiSlope& Slope);
	void Clear();

private:
	struct FPuff { FVector Pos, Vel; float Age = 1, Life = 0, Size = 0, Spin = 0; };
	void Spawn(const FVector& From, const FVector& Vel, double Size);

	static constexpr int32 MaxPuffs = 700;
	TArray<FPuff> Puffs;
	TArray<FTransform> Transforms;
	int32 NextPuff = 0;
	double Debt = 0.0;
	FRandomStream Rand{ 99 };
};

/** Two pressed grooves left behind on the snow. Old stretches are recycled. */
UCLASS()
class ALPINE_API USkiTrail : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	USkiTrail(const FObjectInitializer& Init);
	void Build();
	/** Adds a point for one ski. Strength 0 lifts the ski off the snow and ends the groove. */
	void AddPoint(int32 Ski, const FVector& Pos, const FVector& Along, const FVector& Normal, double Width, double Strength);
	void Clear();

private:
	static constexpr int32 PointsPerSection = 40;
	static constexpr int32 SectionsPerSki = 22;
	struct FRibbon
	{
		TArray<FVector> Verts, Normals;
		TArray<FVector2D> UVs;
		TArray<FColor> Colors;
		TArray<FProcMeshTangent> Tangents;
		FVector Last = FVector::ZeroVector;
		int32 Section = 0;
		double Length = 0.0;
		bool bOpen = false;
	};
	void Upload(int32 Ski, bool bNewSection);
	FRibbon Ribbons[2];
};
