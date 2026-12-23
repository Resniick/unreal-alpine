#include "Game/AlpinePlayerController.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Game/AlpineGameMode.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

AAlpineGameMode* AAlpinePlayerController::Game() const { return GetWorld()->GetAuthGameMode<AAlpineGameMode>(); }

UInputAction* AAlpinePlayerController::AddAction(const TCHAR* Name, bool bAxis)
{
	UInputAction* A = NewObject<UInputAction>(this, Name);
	A->ValueType = bAxis ? EInputActionValueType::Axis1D : EInputActionValueType::Boolean;
	A->bTriggerWhenPaused = true;
	Actions.Add(A);
	return A;
}

void AAlpinePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	UEnhancedInputComponent* In = CastChecked<UEnhancedInputComponent>(InputComponent);
	Mapping = NewObject<UInputMappingContext>(this);
	UInputAction* Steer = AddAction(TEXT("Steer"), true);
	UInputAction* Tuck = AddAction(TEXT("Tuck"), true);
	UInputAction* Brake = AddAction(TEXT("Brake"), true);
	UInputAction* Restart = AddAction(TEXT("Restart"), false);
	UInputAction* Halt = AddAction(TEXT("Pause"), false);
	UInputAction* View = AddAction(TEXT("View"), false);

	for (const FKey& K : { EKeys::D, EKeys::Right }) Mapping->MapKey(Steer, K);
	for (const FKey& K : { EKeys::A, EKeys::Left }) Mapping->MapKey(Steer, K).Modifiers.Add(NewObject<UInputModifierNegate>(Mapping));
	UInputModifierDeadZone* Dead = NewObject<UInputModifierDeadZone>(Mapping);
	Dead->LowerThreshold = 0.12f;
	Mapping->MapKey(Steer, EKeys::Gamepad_LeftX).Modifiers.Add(Dead);
	for (const FKey& K : { EKeys::W, EKeys::Up, EKeys::SpaceBar, EKeys::Gamepad_RightTriggerAxis }) Mapping->MapKey(Tuck, K);
	for (const FKey& K : { EKeys::S, EKeys::Down, EKeys::Gamepad_LeftTriggerAxis }) Mapping->MapKey(Brake, K);
	for (const FKey& K : { EKeys::R, EKeys::Gamepad_FaceButton_Top }) Mapping->MapKey(Restart, K);
	for (const FKey& K : { EKeys::Escape, EKeys::P, EKeys::Gamepad_Special_Right }) Mapping->MapKey(Halt, K);
	for (const FKey& K : { EKeys::C, EKeys::Gamepad_RightShoulder }) Mapping->MapKey(View, K);

	const auto Axis = [&](UInputAction* A, double FSkiInput::* Field)
	{
		In->BindActionValueLambda(A, ETriggerEvent::Triggered, [this, Field](const FInputActionValue& V) { Input.*Field = V.Get<float>(); });
		In->BindActionValueLambda(A, ETriggerEvent::Completed, [this, Field](const FInputActionValue&) { Input.*Field = 0; });
	};
	Axis(Steer, &FSkiInput::Steer);
	Axis(Tuck, &FSkiInput::Tuck);
	Axis(Brake, &FSkiInput::Brake);
	In->BindActionValueLambda(Restart, ETriggerEvent::Started, [this](const FInputActionValue&) { if (AAlpineGameMode* G = Game()) G->Restart(); });
	In->BindActionValueLambda(Halt, ETriggerEvent::Started, [this](const FInputActionValue&) { if (AAlpineGameMode* G = Game()) G->TogglePause(); });
	In->BindActionValueLambda(View, ETriggerEvent::Started, [this](const FInputActionValue&) { if (AAlpineGameMode* G = Game()) G->CycleCamera(); });
}

void AAlpinePlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (UEnhancedInputLocalPlayerSubsystem* S = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer())) S->AddMappingContext(Mapping, 0);
}
