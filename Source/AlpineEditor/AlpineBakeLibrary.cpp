#include "AlpineBakeLibrary.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Async/ParallelFor.h"
#include "Core/SkiAutopilot.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
	constexpr double NearSide = 45000.0;   // near mesh, to each side of the centre line
	constexpr double NearAbove = -12000.0;
	constexpr double NearBelow = 40000.0;  // past the finish
	constexpr double FarReach = 1200000.0;
	const FName PlacedTag = "AlpineBuilt";

	struct FPoint
	{
		FVector Pos;
		FVector3f Normal;
		FVector4f Paint; // piste, racing-line wear, distant forest, far mesh
	};

	struct FGrid
	{
		int32 Rows = 0, Cols = 0;
		TArray<FPoint> Points;
		FPoint& At(int32 R, int32 C) { return Points[R * Cols + C]; }

		void Resize(int32 InRows, int32 InCols) { Rows = InRows; Cols = InCols; Points.SetNum(Rows * Cols); }
		/** Normals follow the mesh itself, so coarse parts do not sparkle with detail they cannot show. */
		void MakeNormals()
		{
			ParallelFor(Rows, [this](int32 R)
			{
				for (int32 C = 0; C < Cols; ++C)
				{
					const FVector Down = At(FMath::Min(R + 1, Rows - 1), C).Pos - At(FMath::Max(R - 1, 0), C).Pos;
					const FVector Across = At(R, FMath::Min(C + 1, Cols - 1)).Pos - At(R, FMath::Max(C - 1, 0)).Pos;
					At(R, C).Normal = FVector3f((Down ^ Across).GetSafeNormal());
				}
			});
		}
	};

	double Smooth(double A, double B, double V) { return FMath::SmoothStep(A, B, V); }

	/** 0, then ever wider steps out to Reach. */
	TArray<double> Spread(double Core, double Step, double Growth, double MaxStep, double Reach)
	{
		TArray<double> Out = { 0.0 };
		while (Out.Last() < Reach)
		{
			if (Out.Last() >= Core) Step = FMath::Min(Step * Growth, MaxStep);
			Out.Add(FMath::Min(Out.Last() + Step, Reach));
		}
		return Out;
	}

	UStaticMesh* SaveMesh(const FString& Folder, const FString& Name, FMeshDescription&& Description, UMaterialInterface* Material, bool bNanite)
	{
		const FString PackageName = Folder / Name;
		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();
		UStaticMesh* Mesh = FindObject<UStaticMesh>(Package, *Name);
		if (!Mesh)
		{
			Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone);
			FAssetRegistryModule::AssetCreated(Mesh);
		}
		Mesh->SetNumSourceModels(1);
		FMeshBuildSettings& Build = Mesh->GetSourceModel(0).BuildSettings;
		Build.bRecomputeNormals = false;
		Build.bRecomputeTangents = false;
		Build.bRemoveDegenerates = false;
		Build.bGenerateLightmapUVs = false;
		Build.bUseFullPrecisionUVs = false;
		Mesh->SetStaticMaterials({ FStaticMaterial(Material, "Surface", "Surface") });
		FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
		Nanite.bEnabled = bNanite;
		Mesh->SetNaniteSettings(Nanite);
		Mesh->CreateMeshDescription(0, MoveTemp(Description));
		Mesh->CommitMeshDescription(0);
		Mesh->Build(true);
		Mesh->PostEditChange();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		UPackage::SavePackage(Package, Mesh, *FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension()), Args);
		return Mesh;
	}

	/** Cuts rows R0..R1 and columns C0..C1 out of the grid. The outline gets a wall hanging down, which hides hairline gaps between pieces. */
	FMeshDescription Slice(FGrid& G, int32 R0, int32 R1, int32 C0, int32 C1, const FVector& Origin, double Skirt)
	{
		FMeshDescription Out;
		FStaticMeshAttributes A(Out);
		A.Register();
		const auto Pos = A.GetVertexPositions();
		const auto Normal = A.GetVertexInstanceNormals();
		const auto Tangent = A.GetVertexInstanceTangents();
		const auto Sign = A.GetVertexInstanceBinormalSigns();
		const auto Color = A.GetVertexInstanceColors();
		const auto Uv = A.GetVertexInstanceUVs();
		const FPolygonGroupID Group = Out.CreatePolygonGroup();
		A.GetPolygonGroupMaterialSlotNames()[Group] = "Surface";

		const auto Paint = [](float V) { return FLinearColor::FromSRGBColor(FColor((uint8)FMath::RoundToInt32(FMath::Clamp(V, 0.f, 1.f) * 255), 0, 0)).R; };
		const auto Add = [&](const FPoint& P, double Drop)
		{
			const FVertexID V = Out.CreateVertex();
			Pos[V] = FVector3f(P.Pos - Origin - FVector(0, 0, Drop));
			const FVertexInstanceID I = Out.CreateVertexInstance(V);
			Normal[I] = P.Normal;
			Tangent[I] = (FVector3f(1, 0, 0) - P.Normal * P.Normal.X).GetSafeNormal();
			Sign[I] = 1.f;
			// The mesh builder stores colours as sRGB and materials read the raw bytes, so convert once here.
			Color[I] = FVector4f(Paint(P.Paint.X), Paint(P.Paint.Y), Paint(P.Paint.Z), P.Paint.W);
			Uv.Set(I, 0, FVector2f(P.Pos.X / 1000, P.Pos.Y / 1000));
			return I;
		};
		const int32 Rows = R1 - R0 + 1, Cols = C1 - C0 + 1;
		Out.ReserveNewVertices(Rows * Cols);
		Out.ReserveNewVertexInstances(Rows * Cols);
		Out.ReserveNewTriangles((Rows - 1) * (Cols - 1) * 2);
		TArray<FVertexInstanceID> Ids;
		Ids.Reserve(Rows * Cols);
		for (int32 R = R0; R <= R1; ++R)
			for (int32 C = C0; C <= C1; ++C) Ids.Add(Add(G.At(R, C), 0));
		const auto Id = [&](int32 R, int32 C) { return Ids[R * Cols + C]; };
		for (int32 R = 0; R + 1 < Rows; ++R)
			for (int32 C = 0; C + 1 < Cols; ++C)
			{
				// Split each cell along its flatter diagonal.
				const FVector3f A0 = Pos[Out.GetVertexInstanceVertex(Id(R, C))], B0 = Pos[Out.GetVertexInstanceVertex(Id(R, C + 1))];
				const FVector3f C1P = Pos[Out.GetVertexInstanceVertex(Id(R + 1, C))], D0 = Pos[Out.GetVertexInstanceVertex(Id(R + 1, C + 1))];
				if (FMath::Abs(A0.Z - D0.Z) < FMath::Abs(B0.Z - C1P.Z))
				{
					Out.CreateTriangle(Group, { Id(R, C), Id(R, C + 1), Id(R + 1, C + 1) });
					Out.CreateTriangle(Group, { Id(R, C), Id(R + 1, C + 1), Id(R + 1, C) });
				}
				else
				{
					Out.CreateTriangle(Group, { Id(R, C), Id(R, C + 1), Id(R + 1, C) });
					Out.CreateTriangle(Group, { Id(R, C + 1), Id(R + 1, C + 1), Id(R + 1, C) });
				}
			}
		if (Skirt > 0)
		{
			const auto Wall = [&](TFunctionRef<FIntPoint(int32)> Where, int32 Count)
			{
				FVertexInstanceID LastTop, LastLow;
				for (int32 i = 0; i < Count; ++i)
				{
					const FIntPoint P = Where(i);
					const FVertexInstanceID Top = Add(G.At(R0 + P.X, C0 + P.Y), 0), Low = Add(G.At(R0 + P.X, C0 + P.Y), Skirt);
					if (i)
					{
						Out.CreateTriangle(Group, { LastTop, Top, Low });
						Out.CreateTriangle(Group, { LastTop, Low, LastLow });
						Out.CreateTriangle(Group, { LastTop, Low, Top });
						Out.CreateTriangle(Group, { LastTop, LastLow, Low });
					}
					LastTop = Top; LastLow = Low;
				}
			};
			Wall([](int32 i) { return FIntPoint(i, 0); }, Rows);
			Wall([Cols](int32 i) { return FIntPoint(i, Cols - 1); }, Rows);
			Wall([](int32 i) { return FIntPoint(0, i); }, Cols);
			Wall([Rows](int32 i) { return FIntPoint(Rows - 1, i); }, Cols);
		}
		return Out;
	}
}

TArray<FAlpineChunk> UAlpineBakeLibrary::BakeMountain(EAlpineTrack Id, const FString& Folder, UMaterialInterface* Material)
{
	const FAlpineTrack& T = FAlpineTrack::Get(Id);
	const FSkiAutopilot Pilot(T);
	const FString Key = T.Def().Key.ToString();
	const double L = T.FinishX(), W = T.Def().PisteHalfWidth;
	TArray<FAlpineChunk> Chunks;

	// The mountainside around the piste: about one point per 1.2 m where you ski.
	const TArray<double> Side = Spread(W + 1300, 120, 1.055, 800, NearSide);
	const int32 Half = Side.Num() - 1;
	constexpr double RowStep = 120.0;
	FGrid Near;
	Near.Resize(FMath::CeilToInt32((L + NearBelow - NearAbove) / RowStep) + 1, Half * 2 + 1);
	ParallelFor(Near.Rows, [&](int32 R)
	{
		const double X = NearAbove + R * RowStep, Line = Pilot.LineY(X);
		const double Raced = Smooth(-100, 600, X) * (1 - Smooth(L + 1500, L + 6500, X));
		for (int32 C = 0; C < Near.Cols; ++C)
		{
			const double Lat = C < Half ? -Side[Half - C] : Side[C - Half], Y = T.CenterY(X) + Lat;
			FPoint& P = Near.At(R, C);
			P.Pos = T.OnSnow(FVector2D(X, Y));
			const double Off = (Y - Line) / 330.0;
			P.Paint = FVector4f(1 - T.Powder(X, Y), Raced * FMath::Exp(-Off * Off), T.ForestDensity(X, Y) * 0.75 * Smooth(16000, 41000, FMath::Abs(Lat)), 0);
		}
	});
	Near.MakeNormals();
	const auto Column = [&](double Want) { int32 C = 0; while (C < Half && Side[C] < Want) ++C; return C; };
	const int32 Middle = Column(W + 1300), Cuts[] = { 0, Half - Middle, Half + Middle, Near.Cols - 1 };
	constexpr int32 RowsPerChunk = 120;
	for (int32 R = 0, N = 0; R < Near.Rows - 1; R += RowsPerChunk, ++N)
	{
		const int32 End = Near.Rows - 1 - (R + RowsPerChunk) < 30 ? Near.Rows - 1 : R + RowsPerChunk;
		for (int32 S = 0; S < 3; ++S)
		{
			const FVector Origin = Near.At((R + End) / 2, (Cuts[S] + Cuts[S + 1]) / 2).Pos;
			FAlpineChunk& Chunk = Chunks.AddDefaulted_GetRef();
			Chunk.Origin = Origin;
			Chunk.Mesh = SaveMesh(Folder, FString::Printf(TEXT("SM_%s_%02d_%c"), *Key, N, TEXT("LMR")[S]), Slice(Near, R, End, Cuts[S], Cuts[S + 1], Origin, 300), Material, true);
		}
		if (End == Near.Rows - 1) break;
	}

	// The range all around, sunk out of sight below the detailed part.
	const TArray<double> Out = Spread(0, 1500, 1.02, 3600, FarReach);
	TArray<double> Xs, Ys;
	for (int32 i = Out.Num() - 1; i > 0; --i) Xs.Add(NearAbove - Out[i]);
	for (double X = NearAbove; X < L + NearBelow; X += 1500) Xs.Add(X);
	for (double D : Out) Xs.Add(L + NearBelow + D);
	for (int32 i = Out.Num() - 1; i > 0; --i) Ys.Add(-NearSide - Out[i]);
	for (double Y = -NearSide; Y < NearSide; Y += 1500) Ys.Add(Y);
	for (double D : Out) Ys.Add(NearSide + D);
	FGrid Far;
	Far.Resize(Xs.Num(), Ys.Num());
	ParallelFor(Far.Rows, [&](int32 R)
	{
		for (int32 C = 0; C < Far.Cols; ++C)
		{
			const double X = Xs[R], Y = Ys[C] + T.CenterY(FMath::Clamp(X, NearAbove, L + NearBelow));
			const double Inside = FMath::Min3(NearSide - FMath::Abs(Ys[C]), X - NearAbove, L + NearBelow - X);
			FPoint& P = Far.At(R, C);
			P.Pos = T.OnSnow(FVector2D(X, Y), -60 - 5000 * Smooth(0, 9000, Inside));
			P.Paint = FVector4f(0, 0, T.ForestDensity(X, Y), Smooth(-3000, -24000, Inside));
		}
	});
	Far.MakeNormals();
	const FVector Middle3(L / 2, 0, 0);
	FAlpineChunk& Range = Chunks.AddDefaulted_GetRef();
	Range.Origin = Middle3;
	Range.Mesh = SaveMesh(Folder, FString::Printf(TEXT("SM_%s_Range"), *Key), Slice(Far, 0, Far.Rows - 1, 0, Far.Cols - 1, Middle3, 0), Material, true);
	return Chunks;
}

UStaticMesh* UAlpineBakeLibrary::BakeSnowfall(const FString& Folder, UMaterialInterface* Material, int32 Flakes)
{
	FMeshDescription Out;
	FStaticMeshAttributes A(Out);
	A.Register();
	A.GetVertexInstanceUVs().SetNumChannels(3);
	const FPolygonGroupID Group = Out.CreatePolygonGroup();
	A.GetPolygonGroupMaterialSlotNames()[Group] = "Surface";
	FRandomStream Rand(77);
	for (int32 i = 0; i < Flakes; ++i)
	{
		const FVector3f Home(Rand.FRand(), Rand.FRand(), Rand.FRand());
		const float R = Rand.FRand();
		FVertexInstanceID Ids[4];
		for (int32 k = 0; k < 4; ++k)
		{
			const FVector2f Corner(k == 1 || k == 2 ? 1.f : 0.f, k >= 2 ? 1.f : 0.f);
			const FVertexID V = Out.CreateVertex();
			A.GetVertexPositions()[V] = (Home - 0.5f) * 100.f + FVector3f(0, Corner.X * 5, Corner.Y * 5);
			Ids[k] = Out.CreateVertexInstance(V);
			A.GetVertexInstanceNormals()[Ids[k]] = FVector3f(0, 0, 1);
			A.GetVertexInstanceTangents()[Ids[k]] = FVector3f(1, 0, 0);
			A.GetVertexInstanceBinormalSigns()[Ids[k]] = 1.f;
			A.GetVertexInstanceColors()[Ids[k]] = FVector4f(1, 1, 1, 1);
			A.GetVertexInstanceUVs().Set(Ids[k], 0, Corner);
			A.GetVertexInstanceUVs().Set(Ids[k], 1, FVector2f(Home.X, Home.Y));
			A.GetVertexInstanceUVs().Set(Ids[k], 2, FVector2f(Home.Z, R));
		}
		Out.CreateTriangle(Group, { Ids[0], Ids[1], Ids[2] });
		Out.CreateTriangle(Group, { Ids[0], Ids[2], Ids[3] });
	}
	return SaveMesh(Folder, TEXT("SM_Snowfall"), MoveTemp(Out), Material, false);
}

void UAlpineBakeLibrary::SetNanite(UStaticMesh* Mesh, bool bEnabled)
{
	if (!Mesh) return;
	Mesh->Modify();
	FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
	Nanite.bEnabled = bEnabled;
	Mesh->SetNaniteSettings(Nanite);
	Mesh->PostEditChange();
}
AActor* UAlpineBakeLibrary::Place(TSubclassOf<AActor> Class, FVector Location, FRotator Rotation, const FString& Label, FName Folder)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World || !Class) return nullptr;
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transactional;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = World->SpawnActor<AActor>(Class, FTransform(Rotation, Location), Params);
	if (!Actor) return nullptr;
	Actor->SetActorLabel(Label);
	Actor->SetFolderPath(Folder);
	Actor->Tags.Add(PlacedTag);
	return Actor;
}
void UAlpineBakeLibrary::ClearPlaced()
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World) return;
	TArray<AActor*> Old;
	for (TActorIterator<AActor> It(World); It; ++It)
		if (It->ActorHasTag(PlacedTag)) Old.Add(*It);
	for (AActor* Actor : Old) World->DestroyActor(Actor);
}