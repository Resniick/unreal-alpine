#pragma once

#include "CoreMinimal.h"
#include "Core/AlpineRecords.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AlpineSession.generated.h"

/** Lives as long as the game runs: records, settings, and what to do when the next map opens. */
UCLASS()
class ALPINE_API UAlpineSession : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UPROPERTY() TObjectPtr<UAlpineSaveGame> Save;
	/** Set before opening a map to go straight to the start hut instead of the menu. */
	bool bRaceOnLoad = false;

	void Store() const;
	void SetQuality(int32 Level);
	void ToggleGhost();
	void StepVolume();
	void ApplyVolume() const;
	static FString MapPath(EAlpineTrack Track);
	static const TCHAR* QualityName(int32 Level);
};
