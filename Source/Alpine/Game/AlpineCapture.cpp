#include "Game/AlpineCapture.h"
#include "Alpine.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/AlpineGameMode.h"
#include "Game/AlpineSession.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Scalability.h"
#include "UnrealClient.h"

bool UAlpineCapture::IsRunning()
{
	static const bool bRunning = FCString::Stristr(FCommandLine::Get(), TEXT("-AlpineShots=")) != nullptr;
	return bRunning;
}

bool UAlpineCapture::UsesTestSave()
{
	return IsRunning() && FParse::Param(FCommandLine::Get(), TEXT("AlpineSave"));
}

void UAlpineCapture::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FString List;
	TArray<FString> Parts;
	FParse::Value(FCommandLine::Get(), TEXT("AlpineShotPrefix="), Prefix);
	FParse::Value(FCommandLine::Get(), TEXT("AlpineShots="), List, false);
	List.ParseIntoArray(Parts, TEXT(","));
	for (const FString& P : Parts) Shots.Add(FCString::Atod(*P));
	List.Reset();
	FParse::Value(FCommandLine::Get(), TEXT("AlpineKeys="), List, false);
	List.ParseIntoArray(Parts, TEXT(","));
	FString When, Key;
	for (const FString& P : Parts)
		if (P.Split(TEXT(":"), &When, &Key)) Keys.Emplace(FCString::Atod(*When), Key);
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UAlpineCapture::Step));
}

void UAlpineCapture::Deinitialize()
{
	FTSTicker::RemoveTicker(Ticker);
	Super::Deinitialize();
}

void UAlpineCapture::Press(const FString& Name) const
{
	if (Name.StartsWith(TEXT("!")))
	{
		GEngine->Exec(GetGameInstance()->GetWorld(), *Name.Mid(1));
		return;
	}
	const bool bHold = Name.StartsWith(TEXT("+")), bRelease = Name.StartsWith(TEXT("-"));
	const FKey Key(*(bHold || bRelease ? Name.Mid(1) : Name));
	const uint32 *KeyCode = nullptr, *CharCode = nullptr;
	FInputKeyManager::Get().GetCodesFromKey(Key, KeyCode, CharCode);
	const FKeyEvent Event(Key, FModifierKeysState(), FSlateApplication::Get().GetUserIndexForKeyboard(), false, CharCode ? *CharCode : 0, KeyCode ? *KeyCode : 0);
	if (!bRelease) FSlateApplication::Get().ProcessKeyDownEvent(Event);
	if (!bHold) FSlateApplication::Get().ProcessKeyUpEvent(Event);

	const AAlpineGameMode* Game = GetGameInstance()->GetWorld() ? GetGameInstance()->GetWorld()->GetAuthGameMode<AAlpineGameMode>() : nullptr;
	if (Game) UE_LOG(LogAlpine, Display, TEXT("Key %s at %.1f s: %s, phase %d, skier at %.0f m, %.1f m right of centre, %.0f km/h"), *Name, Clock,
		*Game->Track().Def().Key.ToString(), (int32)Game->Phase(), Game->Skier().Pos.X / 100, Game->Track().Lateral(Game->Skier().Pos.X, Game->Skier().Pos.Y) / 100, Game->Skier().SpeedKmh());
}

bool UAlpineCapture::Step(float Dt)
{
	const UWorld* World = GetGameInstance()->GetWorld();
	if (!World || !World->HasBegunPlay()) return true;
	Clock += Dt;
	if (Clock > 4) { FrameSum += Dt; ++Frames; SlowFrames += Dt > 1.0 / 30; WorstFrame = FMath::Max(WorstFrame, (double)Dt); }
	while (Keys.IsValidIndex(NextKey) && Clock >= Keys[NextKey].Key) Press(Keys[NextKey++].Value);
	if (Shots.IsValidIndex(NextShot))
	{
		if (Clock >= Shots[NextShot]) FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s%02d.png"), *Prefix, NextShot++), true, false);
	}
	else if (Clock > (Shots.Num() ? Shots.Last() : 0) + 1.5)
	{
		UE_LOG(LogAlpine, Display, TEXT("Capture done: %.1f fps average, %d of %d frames under 30 fps, slowest %.0f ms"), Frames / FMath::Max(FrameSum, 0.001), SlowFrames, Frames, WorstFrame * 1000);
		const int32 Wanted = GetGameInstance()->GetSubsystem<UAlpineSession>()->Save->Quality;
		const Scalability::FQualityLevels Actual = Scalability::GetQualityLevels();
		if (Actual.ShadowQuality == Wanted && Actual.GlobalIlluminationQuality == Wanted && Actual.AntiAliasingQuality == Wanted)
		{
			UE_LOG(LogAlpine, Display, TEXT("Graphics are on %s, render resolution %.0f"), UAlpineSession::QualityName(Wanted), Actual.ResolutionQuality);
		}
		else
		{
			UE_LOG(LogAlpine, Error, TEXT("Graphics should be on %s (%d) but level %d is active"), UAlpineSession::QualityName(Wanted), Wanted, Actual.ShadowQuality);
		}
		FPlatformMisc::RequestExit(false);
		return false;
	}
	return true;
}
