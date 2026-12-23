#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class AAlpineGameMode;
struct FUiPainter;

/** The whole interface, drawn in one place: track menu, race display, pause and result. */
class SAlpineUi : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SAlpineUi) {}
		SLATE_ARGUMENT(AAlpineGameMode*, Game)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	/** Call when the game changes state, so keyboard focus and the mouse cursor follow. */
	void PhaseChanged();

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920, 1080); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	enum class EPage : uint8 { Tracks, Race, Paused, Result };
	struct FHit { FSlateRect Rect; int32 Item; };

	EPage Page() const;
	int32 ItemCount() const;
	void Move(int32 By);
	void Activate(int32 Item);
	void Back();
	int32 ItemAt(const FGeometry& Geometry, const FPointerEvent& Event) const;

	void PaintTracks(FUiPainter& P) const;
	void PaintRace(FUiPainter& P) const;
	void PaintPause(FUiPainter& P) const;
	void PaintResult(FUiPainter& P) const;
	double PaintButtons(FUiPainter& P, double X, double Y, std::initializer_list<FText> Labels) const;

	TWeakObjectPtr<AAlpineGameMode> Game;
	mutable TArray<FHit> Hits;
	int32 Selected = 0;
};
