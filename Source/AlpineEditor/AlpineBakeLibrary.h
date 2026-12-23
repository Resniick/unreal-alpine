#pragma once

#include "CoreMinimal.h"
#include "Core/AlpineTrack.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AlpineBakeLibrary.generated.h"

class UMaterialInterface;
class UStaticMesh;

/** One baked piece of mountain and where it belongs. */
USTRUCT(BlueprintType)
struct FAlpineChunk
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "Alpine") TObjectPtr<UStaticMesh> Mesh;
	UPROPERTY(BlueprintReadOnly, Category = "Alpine") FVector Origin = FVector::ZeroVector;
};

/** Turns the mountain formula in FAlpineTrack into meshes. Called from Tools/Bake/make_levels.py. */
UCLASS()
class UAlpineBakeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Alpine")
	static TArray<FAlpineChunk> BakeMountain(EAlpineTrack Track, const FString& Folder, UMaterialInterface* Material);

	/** Places an actor in the open level. Works without a viewport, unlike the editor's own scripting calls. */
	UFUNCTION(BlueprintCallable, Category = "Alpine", meta = (DeterminesOutputType = "Class"))
	static AActor* Place(TSubclassOf<AActor> Class, FVector Location, FRotator Rotation, const FString& Label, FName Folder);

	/** Removes everything Place() has put in the open level, and nothing else. */
	UFUNCTION(BlueprintCallable, Category = "Alpine")
	static void ClearPlaced();

	/** Switches Nanite on or off for an imported model and rebuilds it. */
	UFUNCTION(BlueprintCallable, Category = "Alpine")
	static void SetNanite(UStaticMesh* Mesh, bool bEnabled);

	/** The cloud of quads that M_Snowfall spreads around the camera. */
	UFUNCTION(BlueprintCallable, Category = "Alpine")
	static UStaticMesh* BakeSnowfall(const FString& Folder, UMaterialInterface* Material, int32 Flakes);
};
