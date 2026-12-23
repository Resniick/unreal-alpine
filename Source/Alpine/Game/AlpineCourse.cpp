#include "Game/AlpineCourse.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Game/AlpineAssets.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr double GondolaGap = 5200.0;
	constexpr double GondolaSpeed = 420.0;

	FQuat Yawed(double Radians) { return FQuat(FVector::ZAxisVector, Radians); }
}

AAlpineCourse::AAlpineCourse()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Static);
}

UInstancedStaticMeshComponent* AAlpineCourse::AddInstanced(const TCHAR* Mesh, bool bShadow, const TCHAR* Material)
{
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, MakeUniqueObjectName(this, UInstancedStaticMeshComponent::StaticClass(), *FPaths::GetBaseFilename(Mesh)));
	C->SetStaticMesh(FString(Mesh).StartsWith(TEXT("/")) ? LoadObject<UStaticMesh>(nullptr, Mesh) : LoadAlpine<UStaticMesh>(Mesh));
	if (Material) C->SetMaterial(0, LoadAlpine<UMaterialInterface>(Material));
	C->SetMobility(EComponentMobility::Static);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(bShadow);
	C->SetupAttachment(RootComponent);
	AddInstanceComponent(C);
	C->RegisterComponent();
	Built.Add(C);
	return C;
}

UStaticMeshComponent* AAlpineCourse::AddSingle(const TCHAR* Mesh, const FTransform& At)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(), *FPaths::GetBaseFilename(Mesh)));
	C->SetStaticMesh(LoadAlpine<UStaticMesh>(Mesh));
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetupAttachment(RootComponent);
	C->SetWorldTransform(At);
	AddInstanceComponent(C);
	C->RegisterComponent();
	Built.Add(C);
	return C;
}

void AAlpineCourse::Rebuild()
{
	Modify();
	for (USceneComponent* C : Built)
		if (C) C->DestroyComponent();
	Built.Reset();
	GateParts.Reset();
	PylonTops.Reset();
	Gondolas = nullptr;

	BuildGates();
	BuildForest();
	BuildNets();
	BuildFinish();
	BuildLift();
	if (bNight) BuildFloodlights();
}

void AAlpineCourse::BuildGates()
{
	const FAlpineTrack& T = Track();
	const bool bSlalom = TrackId == EAlpineTrack::NightSlalom;
	const TCHAR* Mesh = bSlalom ? TEXT("Meshes/SM_GatePole") : TrackId == EAlpineTrack::Downhill ? TEXT("Meshes/SM_GatePanelDH") : TEXT("Meshes/SM_GatePanelGS");
	UMaterialInterface* Red = LoadAlpine<UMaterialInterface>(TEXT("Materials/MI_GateRed"));
	UMaterialInterface* Blue = LoadAlpine<UMaterialInterface>(TEXT("Materials/MI_GateBlue"));
	for (const FAlpineGate& G : T.Gates())
	{
		const double Yaw = FMath::Atan2(G.Forward.Y, G.Forward.X);
		for (int32 Outer = 0; Outer < 2; ++Outer)
		{
			// Panels reach away from the opening. The model's panel points right, so the left one is turned around.
			const bool bRightHand = (G.Side > 0) == (Outer == 1);
			const FTransform At(Yawed(Yaw + (bRightHand ? 0.0 : UE_DOUBLE_PI)), T.OnSnow(Outer ? G.OuterPole() : G.TurningPole()));
			UStaticMeshComponent* Part = AddSingle(Mesh, At);
			const int32 Slot = Part->GetMaterialIndex("GateColor");
			Part->SetMaterial(FMath::Max(Slot, 0), G.bRed ? Red : Blue);
			GateParts.Add(Part);
		}
	}
	const double StartYaw = T.CenterYaw(0);
	AddSingle(TEXT("Meshes/SM_StartHut"), FTransform(Yawed(StartYaw), T.OnSnow(T.PointAt(-10, 0), -6)));
}

void AAlpineCourse::BuildForest()
{
	const FAlpineTrack& T = Track();
	FRandomStream Rand(T.Def().Seed * 101);
	const TCHAR* Names[] = { TEXT("Meshes/SM_Spruce_A"), TEXT("Meshes/SM_Spruce_B"), TEXT("Meshes/SM_Spruce_C"), TEXT("Meshes/SM_Spruce_D") };
	TArray<FTransform> Trees[4];
	constexpr double Cell = 640.0;
	for (double X = -11000; X < T.FinishX() + 37000; X += Cell)
		for (double Lat = -42500; Lat < 42500; Lat += Cell)
		{
			const double Px = X + Rand.FRandRange(-0.45f, 0.45f) * Cell, Py = T.CenterY(X) + Lat + Rand.FRandRange(-0.45f, 0.45f) * Cell;
			const double Roll = Rand.FRand(), Pick = Rand.FRand(), Size = Rand.FRandRange(0.72f, 1.22f), Spin = Rand.FRandRange(0.f, 6.28f);
			const double Thin = FMath::Lerp(0.95, 0.30, FMath::SmoothStep(7000.0, 36000.0, FMath::Abs(Lat)));
			const double Density = T.ForestDensity(Px, Py);
			if (Roll > Density * Thin * TreeAmount) continue;
			// Young trees at the edges and in the glades, tall ones inside the forest.
			const int32 Kind = Pick > 0.30 + 0.70 * Density ? 3 : Pick < 0.35 ? 0 : Pick < 0.65 ? 1 : 2;
			Trees[Kind].Add(FTransform(Yawed(Spin), T.OnSnow(FVector2D(Px, Py), -18), FVector(Size, Size, Size * Rand.FRandRange(0.92f, 1.12f))));
		}
	for (int32 i = 0; i < 4; ++i) AddInstanced(Names[i])->AddInstances(Trees[i], false, true);

	TArray<FTransform> Rocks[2];
	for (int32 i = 0; i < 260; ++i)
	{
		const double X = Rand.FRandRange(-8000.f, (float)T.FinishX() + 20000.f), Lat = (Rand.FRand() < 0.5f ? -1 : 1) * (T.NetLateral() + 700 + FMath::Square(Rand.FRand()) * 16000);
		const FVector2D P(X, T.CenterY(X) + Lat);
		if (T.ForestDensity(P.X, P.Y) > 0.35 || FMath::Abs(Lat - T.LiftLateral()) < 700 || (X > T.FinishX() - 3000 && X < T.FinishX() + 16000)) continue;
		Rocks[Rand.RandRange(0, 1)].Add(FTransform(Yawed(Rand.FRandRange(0.f, 6.28f)), T.OnSnow(P, -70), FVector(Rand.FRandRange(0.35f, 1.1f))));
	}
	AddInstanced(TEXT("Meshes/SM_Rock_A"))->AddInstances(Rocks[0], false, true);
	AddInstanced(TEXT("Meshes/SM_Rock_B"))->AddInstances(Rocks[1], false, true);
}

void AAlpineCourse::BuildNets()
{
	const FAlpineTrack& T = Track();
	TArray<FTransform> Nets;
	for (double Side : { -1.0, 1.0 })
	{
		FVector A = T.OnSnow(T.PointAt(900, Side * T.NetLateral()));
		for (double X = 1300; X < T.FinishX() + FAlpineTrack::RunoutLength - 600; X += 400)
		{
			const FVector B = T.OnSnow(T.PointAt(X, Side * T.NetLateral()));
			Nets.Add(FTransform((B - A).ToOrientationQuat(), A, FVector((B - A).Size() / 400.0, 1, 1)));
			A = B;
		}
	}
	AddInstanced(TEXT("Meshes/SM_Net"), false)->AddInstances(Nets, false, true);
}

void AAlpineCourse::BuildFinish()
{
	const FAlpineTrack& T = Track();
	const double L = T.FinishX(), Net = T.NetLateral(), Yaw = T.CenterYaw(L);
	FRandomStream Rand(T.Def().Seed * 7);
	AddSingle(TEXT("Meshes/SM_FinishArch"), FTransform(Yawed(Yaw), T.OnSnow(T.PointAt(L, 0))));

	// Advertising boards: down both sides of the stadium and across its end.
	TArray<FTransform> Boards, Flags, Fans[3], Houses;
	const double Inner = Net - 120;
	for (double Side : { -1.0, 1.0 })
		for (double X = L - 5200; X < L + FAlpineTrack::RunoutLength - 1500; X += 402)
		{
			const FVector A = T.OnSnow(T.PointAt(X, Side * Inner)), B = T.OnSnow(T.PointAt(X + 402, Side * Inner));
			Boards.Add(FTransform((B - A).ToOrientationQuat(), (A + B) * 0.5));
		}
	const double End = L + FAlpineTrack::RunoutLength - 900;
	for (double D = -Inner; D < Inner; D += 402)
	{
		const FVector A = T.OnSnow(T.PointAt(End, D)), B = T.OnSnow(T.PointAt(End, D + 402));
		Boards.Add(FTransform((B - A).ToOrientationQuat(), (A + B) * 0.5));
	}
	for (double Side : { -1.0, 1.0 })
		for (double X = L - 4800; X < End; X += 1250)
			Flags.Add(FTransform(Yawed(Yaw + Rand.FRandRange(-0.3f, 0.3f)), T.OnSnow(T.PointAt(X, Side * (Net + 40)))));

	for (int32 i = 0; i < 420; ++i)
	{
		const bool bEnd = i % 4 == 0;
		const double Row = FMath::Square(Rand.FRand());
		const FVector2D P = bEnd ? T.PointAt(End + 130 + Row * 420, Rand.FRandRange(-1.f, 1.f) * Inner)
			: T.PointAt(L + Rand.FRandRange(-4200.f, (float)FAlpineTrack::RunoutLength - 2000.f), (Rand.FRand() < 0.5f ? -1 : 1) * (Net + 110 + Row * 480));
		const FVector2D Look = T.PointAt(FMath::Min(P.X - 200, L + 3000), 0) - P;
		Fans[Rand.RandRange(0, 2)].Add(FTransform(Yawed(FMath::Atan2(Look.Y, Look.X) + Rand.FRandRange(-0.3f, 0.3f)), T.OnSnow(P, -4), FVector(Rand.FRandRange(0.9f, 1.08f))));
	}
	for (int32 i = 0; i < 7; ++i)
	{
		const double Side = i % 2 ? 1 : -1;
		const FVector2D P = T.PointAt(L - 1500 + i * 2350, Side * (Net + 2500 + Rand.FRandRange(0.f, 900.f)));
		double Low = MAX_dbl;
		for (double Dx : { -500.0, 500.0 }) for (double Dy : { -400.0, 400.0 }) Low = FMath::Min(Low, T.Height(P.X + Dx, P.Y + Dy));
		Houses.Add(FTransform(Yawed(Yaw + (Side > 0 ? UE_DOUBLE_PI : 0.0) + Rand.FRandRange(-0.2f, 0.2f)), FVector(P.X, P.Y, Low + 20)));
	}
	AddInstanced(TEXT("Meshes/SM_AdBoard"))->AddInstances(Boards, false, true);
	AddInstanced(TEXT("Meshes/SM_Flag"))->AddInstances(Flags, false, true);
	AddInstanced(TEXT("Meshes/SM_Chalet"))->AddInstances(Houses, false, true);
	const TCHAR* FanMeshes[] = { TEXT("Meshes/SM_Fan_A"), TEXT("Meshes/SM_Fan_B"), TEXT("Meshes/SM_Fan_C") };
	for (int32 i = 0; i < 3; ++i) AddInstanced(FanMeshes[i])->AddInstances(Fans[i], false, true);
}

FVector AAlpineCourse::CablePoint(double Distance, double Side) const
{
	for (int32 i = 1; i < PylonTops.Num(); ++i)
	{
		const FVector &A = PylonTops[i - 1], &B = PylonTops[i];
		const double Span = FVector::Dist(A, B);
		if (Distance > Span && i < PylonTops.Num() - 1) { Distance -= Span; continue; }
		const double T = FMath::Clamp(Distance / Span, 0.0, 1.0);
		const FVector Across = FVector(-(B - A).Y, (B - A).X, 0).GetSafeNormal() * (Side * 300.0);
		return FMath::Lerp(A, B, T) + Across - FVector(0, 0, 4 * 230.0 * T * (1 - T));
	}
	return PylonTops.Num() ? PylonTops[0] : FVector::ZeroVector;
}

void AAlpineCourse::BuildLift()
{
	const FAlpineTrack& T = Track();
	TArray<FTransform> Pylons, Cables, Cars;
	const FVector2D A2(-3000, T.CenterY(-3000) + T.LiftLateral()), B2(T.FinishX() + 9000, T.CenterY(T.FinishX() + 9000) + T.LiftLateral());
	const int32 Count = FMath::Max(3, FMath::RoundToInt32((B2 - A2).Size() / 8500));
	const double Yaw = FMath::Atan2(B2.Y - A2.Y, B2.X - A2.X);
	for (int32 i = 0; i <= Count; ++i)
	{
		const FVector Base = T.OnSnow(FMath::Lerp(A2, B2, (double)i / Count));
		Pylons.Add(FTransform(Yawed(Yaw), Base));
		PylonTops.Add(Base + FVector(0, 0, 1308));
	}
	double Total = 0;
	for (int32 i = 1; i < PylonTops.Num(); ++i) Total += FVector::Dist(PylonTops[i - 1], PylonTops[i]);
	for (double Side : { -1.0, 1.0 })
	{
		for (double D = 0; D < Total - 1; D += 850)
		{
			const FVector P = CablePoint(D, Side), Q = CablePoint(FMath::Min(D + 850, Total), Side);
			Cables.Add(FTransform(FRotationMatrix::MakeFromZ(Q - P).ToQuat(), (P + Q) * 0.5, FVector(0.05, 0.05, (Q - P).Size() / 100.0)));
		}
		for (double D = 0; D < Total - GondolaGap; D += GondolaGap) Cars.Add(FTransform(Yawed(Yaw), CablePoint(D, Side)));
	}
	AddInstanced(TEXT("Meshes/SM_LiftPylon"))->AddInstances(Pylons, false, true);
	AddInstanced(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), false, TEXT("Materials/MI_Cable"))->AddInstances(Cables, false, true);
	Gondolas = AddInstanced(TEXT("Meshes/SM_Gondola"));
	Gondolas->SetMobility(EComponentMobility::Movable);
	Gondolas->AddInstances(Cars, false, true);
}

void AAlpineCourse::BuildFloodlights()
{
	const FAlpineTrack& T = Track();
	TArray<FTransform> Masts;
	int32 i = 0;
	for (double X = 300; X < T.FinishX() + 11000; X += 3700, ++i)
	{
		const double Side = i % 2 ? 1 : -1;
		const FVector2D P = T.PointAt(X, Side * (T.NetLateral() + 180));
		const FVector2D Aim = T.PointAt(X + 2600, -Side * 250);
		const double Yaw = FMath::Atan2(Aim.Y - P.Y, Aim.X - P.X);
		const FVector Base = T.OnSnow(P);
		Masts.Add(FTransform(Yawed(Yaw), Base));

		USpotLightComponent* Light = NewObject<USpotLightComponent>(this, *FString::Printf(TEXT("Floodlight_%02d"), i));
		Light->SetMobility(EComponentMobility::Stationary);
		Light->SetupAttachment(RootComponent);
		const FVector Lamp = Base + FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0) * 45 + FVector(0, 0, 1290);
		Light->SetWorldLocationAndRotation(Lamp, (T.OnSnow(Aim) - Lamp).ToOrientationQuat());
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(9000.f);
		Light->SetOuterConeAngle(74.f);
		Light->SetInnerConeAngle(4.f);
		Light->SetAttenuationRadius(8000.f);
		Light->SetSourceRadius(40.f);
		Light->SetUseTemperature(true);
		Light->SetTemperature(i % 3 ? 5600.f : 5000.f);
		Light->SetVolumetricScatteringIntensity(1.6f);
		AddInstanceComponent(Light);
		Light->RegisterComponent();
		Built.Add(Light);
	}
	UInstancedStaticMeshComponent* Mast = AddInstanced(TEXT("Meshes/SM_Floodlight"));
	Mast->SetMaterial(FMath::Max(0, Mast->GetMaterialIndex("Lamp")), LoadAlpine<UMaterialInterface>(TEXT("Materials/MI_LampOn")));
	Mast->SetCastShadow(false);
	Mast->AddInstances(Masts, false, true);
}

void AAlpineCourse::BeginPlay()
{
	Super::BeginPlay();
	Bends.SetNum(GateParts.Num());
	for (int32 i = 0; i < GateParts.Num(); ++i)
		if (GateParts[i]) Bends[i].Rest = GateParts[i]->GetComponentQuat();
}

void AAlpineCourse::TouchGates(const FVector& Pos, const FVector& Vel)
{
	constexpr double Reach = 44.0;
	for (int32 i = 0; i < Bends.Num(); ++i)
	{
		if (!GateParts[i] || Bends[i].Speed > 2.0) continue;
		if (FVector::DistSquared2D(GateParts[i]->GetComponentLocation(), Pos) > Reach * Reach) continue;
		FBend& B = Bends[i];
		B.Axis = (FVector::UpVector ^ Vel.GetSafeNormal2D()).GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
		B.Speed = 7.0 + FMath::Min(Vel.Size() * 0.003, 7.0);
		B.bActive = true;
	}
}

void AAlpineCourse::ResetGates()
{
	for (int32 i = 0; i < Bends.Num(); ++i)
	{
		Bends[i].Angle = Bends[i].Speed = 0;
		Bends[i].bActive = false;
		if (GateParts[i]) GateParts[i]->SetWorldRotation(Bends[i].Rest);
	}
}

void AAlpineCourse::Tick(float Dt)
{
	Super::Tick(Dt);
	const double Step = FMath::Min(Dt, 0.03f);
	for (int32 i = 0; i < Bends.Num(); ++i)
	{
		FBend& B = Bends[i];
		if (!B.bActive || !GateParts[i]) continue;
		B.Speed += (-75.0 * B.Angle - 5.5 * B.Speed) * Step;
		B.Angle = FMath::Clamp(B.Angle + B.Speed * Step, -0.5, 1.45);
		if (FMath::Abs(B.Angle) < 0.002 && FMath::Abs(B.Speed) < 0.02) { B.Angle = B.Speed = 0; B.bActive = false; }
		GateParts[i]->SetWorldRotation(FQuat(B.Axis, B.Angle) * B.Rest);
	}

	if (Gondolas && PylonTops.Num() > 1)
	{
		LiftClock += Dt;
		double Total = 0;
		for (int32 i = 1; i < PylonTops.Num(); ++i) Total += FVector::Dist(PylonTops[i - 1], PylonTops[i]);
		const int32 PerSide = Gondolas->GetInstanceCount() / 2;
		if (PerSide < 1) return;
		TArray<FTransform> Cars;
		Cars.Reserve(PerSide * 2);
		const FVector Line = PylonTops.Last() - PylonTops[0];
		const FQuat Facing = Yawed(FMath::Atan2(Line.Y, Line.X));
		for (int32 Side = 0; Side < 2; ++Side)
			for (int32 i = 0; i < PerSide; ++i)
			{
				double D = FMath::Fmod(i * (Total / PerSide) + LiftClock * GondolaSpeed, Total);
				if (Side == 0) D = Total - D; // one side travels up, the other down
				Cars.Add(FTransform(Facing * FQuat(FVector::YAxisVector, 0.03 * FMath::Sin(LiftClock * 1.4 + i)), CablePoint(D, Side ? 1 : -1)));
			}
		Gondolas->BatchUpdateInstancesTransforms(0, Cars, true, true, false);
	}
}
