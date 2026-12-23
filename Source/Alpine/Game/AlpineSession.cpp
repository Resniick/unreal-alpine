#include "Game/AlpineSession.h"
#include "Alpine.h"
#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/AlpineCapture.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Scalability.h"

namespace
{
	const TCHAR* SaveSlotName() { return UAlpineCapture::IsRunning() ? TEXT("AlpineTest") : TEXT("Alpine"); }
	bool SavesToDisk() { return !UAlpineCapture::IsRunning() || UAlpineCapture::UsesTestSave(); }
}

void UAlpineSession::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (SavesToDisk()) Save = Cast<UAlpineSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName(), 0));
	if (!Save) Save = NewObject<UAlpineSaveGame>(this);
	if (!GIsEditor) SetQuality(Save->Quality);
}

void UAlpineSession::Deinitialize()
{
	Super::Deinitialize();
	// On the first start on a PC the graphics driver prepares every shader. A normal exit waits for all of them, which kept
	// the game running unseen for a minute. Records are written as soon as they change, so a packaged game can stop right here.
	if (IsEngineExitRequested() && FPlatformProperties::RequiresCookedData())
	{
		GConfig->Flush(false);
		FPlatformMisc::RequestExit(true);
	}
}

void UAlpineSession::Store() const
{
	if (SavesToDisk() && !UGameplayStatics::SaveGameToSlot(Save, SaveSlotName(), 0)) UE_LOG(LogAlpine, Error, TEXT("Could not save the records"));
}

void UAlpineSession::SetQuality(int32 Level)
{
	Save->Quality = (Level % 4 + 4) % 4;
	if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		// Applied directly: the engine ignores ApplyNonResolutionSettings while it is still starting, which is when this first runs.
		Settings->SetOverallScalabilityLevel(Save->Quality);
		Settings->ScalabilityQuality.ResolutionQuality = Save->Quality == 0 ? 50.f : 0.f;	// 0 = let the engine choose for the screen size
		Scalability::SetQualityLevels(Settings->ScalabilityQuality);
	}
}

void UAlpineSession::ToggleGhost()
{
	Save->bShowGhost = !Save->bShowGhost;
	Store();
}

void UAlpineSession::StepVolume()
{
	Save->MasterVolume = Save->MasterVolume > 0.95f ? 0.f : FMath::Min(1.f, Save->MasterVolume + 0.2f);
	ApplyVolume();
	Store();
}

void UAlpineSession::ApplyVolume() const
{
	if (const UWorld* World = GetGameInstance()->GetWorld())
		if (FAudioDeviceHandle Device = World->GetAudioDevice()) Device->SetTransientPrimaryVolume(Save->MasterVolume);
}

FString UAlpineSession::MapPath(EAlpineTrack Track)
{
	return FString::Printf(TEXT("/Game/Alpine/Maps/L_%s"), *FAlpineTrack::GetDef(Track).Key.ToString());
}

const TCHAR* UAlpineSession::QualityName(int32 Level)
{
	static const TCHAR* Names[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
	return Names[FMath::Clamp(Level, 0, 3)];
}
