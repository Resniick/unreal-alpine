#pragma once

#include "CoreMinimal.h"
#include "Core/AlpineTrack.h"

/** Skis a sensible line through every gate. Used by the menu demo, the track tests and screenshots. */
class ALPINE_API FSkiAutopilot
{
public:
	explicit FSkiAutopilot(const FAlpineTrack& InTrack);

	FSkiInput Drive(const FSkiState& State) const;
	/** Y of the racing line at X. */
	double LineY(double X) const;

private:
	double LineCurvature(double X) const;

	const FAlpineTrack* Track;
	TArray<FVector2D> Knots;
};
