#include "Game/SnowFx.h"
#include "Core/SkiSim.h"
#include "Engine/StaticMesh.h"
#include "Game/AlpineAssets.h"
#include "Materials/MaterialInstanceDynamic.h"

USnowSpray::USnowSpray()
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCastShadow(false);
	NumCustomDataFloats = 1;
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
}

void USnowSpray::Build(const FLinearColor& Color)
{
	SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
	UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(LoadAlpine<UMaterialInterface>(TEXT("Materials/M_SnowPuff")), this);
	Look->SetVectorParameterValue("Color", Color);
	SetMaterial(0, Look);
	Puffs.SetNum(MaxPuffs);
	Transforms.Init(FTransform(FQuat::Identity, FVector(0, 0, -1e5), FVector(0.001)), MaxPuffs);
	if (GetInstanceCount() == 0) AddInstances(Transforms, false, true);
}

void USnowSpray::Spawn(const FVector& From, const FVector& Vel, double Size)
{
	FPuff& P = Puffs[NextPuff];
	NextPuff = (NextPuff + 1) % MaxPuffs;
	P.Pos = From;
	P.Vel = Vel;
	P.Age = 0;
	P.Life = Rand.FRandRange(0.35f, 0.95f);
	P.Size = Size * Rand.FRandRange(0.5f, 1.3f);
	P.Spin = Rand.FRandRange(0.f, 6.28f);
}

void USnowSpray::Emit(const FVector& From, const FVector& BaseVelocity, const FVector& Spread, double Amount, double Size, double Dt)
{
	for (Debt += Amount * Dt; Debt >= 1.0; Debt -= 1.0)
	{
		const FVector Jitter = Rand.GetUnitVector();
		Spawn(From - BaseVelocity * (Rand.FRand() * Dt) + Jitter * 8.0, BaseVelocity + Spread * Rand.FRandRange(0.35f, 1.15f) + Jitter * Spread.Size() * 0.28, Size);
	}
}

void USnowSpray::Burst(const FVector& From, const FVector& BaseVelocity, int32 Count, double Size)
{
	for (int32 i = 0; i < Count; ++i)
	{
		FVector Dir = Rand.GetUnitVector();
		Dir.Z = FMath::Abs(Dir.Z);
		Spawn(From + Dir * 20.0, BaseVelocity + Dir * Rand.FRandRange(80.f, 520.f), Size);
	}
}

void USnowSpray::Advance(double Dt, const FVector& CameraPos, const ISkiSlope& Slope)
{
	if (!Puffs.Num() || Dt <= 0) return;
	for (int32 i = 0; i < Puffs.Num(); ++i)
	{
		FPuff& P = Puffs[i];
		if (P.Age >= P.Life)
		{
			if (Transforms[i].GetScale3D().X > 0.01)
			{
				Transforms[i] = FTransform(FQuat::Identity, FVector(0, 0, -1e5), FVector(0.001));
				SetCustomDataValue(i, 0, 0.f);
			}
			continue;
		}
		P.Age += Dt;
		P.Vel *= FMath::Exp(-2.6 * Dt); // powder is light, air stops it quickly
		P.Vel.Z -= 520.0 * Dt;
		P.Pos += P.Vel * Dt;
		const double Ground = Slope.Height(P.Pos.X, P.Pos.Y) + 4.0;
		if (P.Pos.Z < Ground) { P.Pos.Z = Ground; P.Vel *= 0.8; }

		const double T = FMath::Clamp(P.Age / P.Life, 0.f, 1.f);
		const double Size = P.Size * (0.45 + 1.5 * FMath::Sqrt(T));
		const FQuat Face = FRotationMatrix::MakeFromZ(CameraPos - P.Pos).ToQuat() * FQuat(FVector::ZAxisVector, P.Spin);
		Transforms[i] = FTransform(Face, P.Pos, FVector(Size / 100.0));
		SetCustomDataValue(i, 0, FMath::Min(1.0, T * 12.0) * (1 - T) * (1 - T));
	}
	BatchUpdateInstancesTransforms(0, Transforms, true, true, true);
}

void USnowSpray::Clear()
{
	for (FPuff& P : Puffs) P.Age = P.Life;
	Debt = 0;
}

USkiTrail::USkiTrail(const FObjectInitializer& Init) : Super(Init)
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCastShadow(false);
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	bUseAsyncCooking = true;
}

void USkiTrail::Build()
{
	UMaterialInterface* Groove = LoadAlpine<UMaterialInterface>(TEXT("Materials/M_SkiGroove"));
	for (int32 i = 0; i < SectionsPerSki * 2; ++i) SetMaterial(i, Groove);
	Clear();
}

void USkiTrail::Clear()
{
	ClearAllMeshSections();
	for (FRibbon& R : Ribbons) R = FRibbon();
}

void USkiTrail::AddPoint(int32 Ski, const FVector& Pos, const FVector& Along, const FVector& Normal, double Width, double Strength)
{
	FRibbon& R = Ribbons[Ski];
	if (Strength <= 0.01) { R.bOpen = false; return; }
	constexpr double Spacing = 45.0;
	const double Moved = FVector::Dist(Pos, R.Last);
	if (R.bOpen && Moved < Spacing) return;

	if (!R.bOpen || R.Verts.Num() >= PointsPerSection * 2)
	{
		// Start a new strip, sharing the last edge so the groove has no gap.
		const bool bJoin = R.bOpen && R.Verts.Num() >= 2;
		FRibbon Next;
		Next.Section = R.Verts.Num() ? (R.Section + 1) % SectionsPerSki : R.Section;
		if (bJoin)
		{
			Next.Verts.Append(R.Verts.GetData() + R.Verts.Num() - 2, 2);
			Next.Normals.Append(R.Normals.GetData() + R.Normals.Num() - 2, 2);
			Next.UVs.Append(R.UVs.GetData() + R.UVs.Num() - 2, 2);
			Next.Colors.Append(R.Colors.GetData() + R.Colors.Num() - 2, 2);
			Next.Tangents.Append(R.Tangents.GetData() + R.Tangents.Num() - 2, 2);
			Next.Length = R.Length;
		}
		Next.bOpen = true;
		R = MoveTemp(Next);
	}
	R.Length += R.Verts.Num() ? Moved : 0.0;
	R.Last = Pos;
	const FVector Side = (Normal ^ Along).GetSafeNormal() * (Width * 0.5);
	const FVector Lift = Normal * 1.6;
	const uint8 A = (uint8)FMath::Clamp(Strength * 255, 0.0, 255.0);
	R.Verts.Append({ Pos - Side + Lift, Pos + Side + Lift });
	R.Normals.Append({ Normal, Normal });
	R.UVs.Append({ FVector2D(0, R.Length / 40.0), FVector2D(1, R.Length / 40.0) });
	R.Colors.Append({ FColor(255, 255, 255, A), FColor(255, 255, 255, A) });
	const FProcMeshTangent Tangent(Side.GetSafeNormal(), false);
	R.Tangents.Append({ Tangent, Tangent });
	Upload(Ski, true);
}

void USkiTrail::Upload(int32 Ski, bool)
{
	FRibbon& R = Ribbons[Ski];
	if (R.Verts.Num() < 4) return;
	TArray<int32> Tris;
	for (int32 i = 0; i + 3 < R.Verts.Num(); i += 2) Tris.Append({ i, i + 2, i + 1, i + 1, i + 2, i + 3 });
	CreateMeshSection(Ski * SectionsPerSki + R.Section, R.Verts, Tris, R.Normals, R.UVs, R.Colors, R.Tangents, false);
}
