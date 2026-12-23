#pragma once

#include "CoreMinimal.h"
#include "Core/SkiSim.h"
#include "GameFramework/PlayerController.h"
#include "AlpinePlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

/** Keyboard and gamepad, using Enhanced Input. The bindings are listed in SetupInputComponent. */
UCLASS()
class ALPINE_API AAlpinePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void SetupInputComponent() override;
	virtual void BeginPlay() override;
	FSkiInput SkiInput() const { return Input; }

private:
	UInputAction* AddAction(const TCHAR* Name, bool bAxis);
	class AAlpineGameMode* Game() const;

	UPROPERTY() TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY() TArray<TObjectPtr<UInputAction>> Actions;
	FSkiInput Input;
};
