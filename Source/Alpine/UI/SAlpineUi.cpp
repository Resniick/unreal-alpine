#include "UI/SAlpineUi.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/AlpineGameMode.h"
#include "Game/AlpineSession.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "AlpineUi"

namespace
{
	FLinearColor Hex(uint32 Rgb, float Alpha = 1.f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor((Rgb >> 16) & 255, (Rgb >> 8) & 255, Rgb & 255));
		C.A = Alpha;
		return C;
	}
	const FLinearColor Ink = Hex(0x0A1626), Snow = Hex(0xF3F7FA), Mist = Hex(0x9FB4C8), GateRed = Hex(0xE1262D), GateBlue = Hex(0x2A6BEB);
	const FLinearColor MedalColors[] = { Hex(0x50647A), Hex(0xC4814B), Hex(0xC3CDD6), Hex(0xF2C14B) };
	const FLinearColor TrackColors[] = { Hex(0xE1262D), Hex(0xF08A24), Hex(0x2A6BEB) };

	FLinearColor Fade(FLinearColor C, double A) { C.A *= A; return C; }

	enum EFace { Bold, Italic, Semi, Medium };
	FSlateFontInfo Font(EFace Face, double Px)
	{
		static TSharedPtr<const FCompositeFont> Faces[4];
		static const TCHAR* Files[] = { TEXT("Bold"), TEXT("BoldItalic"), TEXT("SemiBold"), TEXT("Medium") };
		if (!Faces[Face])
			Faces[Face] = MakeShared<FStandaloneCompositeFont>(NAME_None, FPaths::ProjectContentDir() / FString::Printf(TEXT("Slate/Fonts/BarlowCondensed-%s.ttf"), Files[Face]), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		return FSlateFontInfo(Faces[Face], FMath::Max(1.0, Px * 0.75));
	}

	FString Clock(double T)
	{
		const int32 Hundredths = FMath::FloorToInt32(T * 100 + 0.5);
		return FString::Printf(TEXT("%d:%02d.%02d"), Hundredths / 6000, Hundredths / 100 % 60, Hundredths % 100);
	}
	FString Number(int32 N) { return FText::AsNumber(N).ToString(); }
	FString MedalName(int32 Kind)
	{
		const FText Names[] = { FText::GetEmpty(), LOCTEXT("Bronze", "Bronze"), LOCTEXT("Silver", "Silver"), LOCTEXT("Gold", "Gold") };
		return Names[Kind].ToString();
	}
	FString Signed(int32 N) { return (N >= 0 ? TEXT("+") : TEXT("\u2212")) + Number(FMath::Abs(N)); }
}

/** Draws in units of a 1080-high screen, whatever the real resolution. */
struct FUiPainter
{
	const FGeometry& Geometry;
	FSlateWindowElementList& Out;
	int32 Layer;
	double Scale;
	double W;
	const double H = 1080;

	void Box(double X, double Y, double Wide, double High, const FLinearColor& Color, double Slant = 0)
	{
		const FVector2D Size(Wide * Scale, High * Scale);
		const FPaintGeometry Where = Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D(X, Y) * Scale), FSlateRenderTransform(FShear2D(-Slant, 0)), FVector2D(0, 1));
		FSlateDrawElement::MakeBox(Out, ++Layer, Where, FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Color);
	}
	void Gradient(double X, double Y, double Wide, double High, const FLinearColor& Left, const FLinearColor& Right, bool bVertical = false)
	{
		const FVector2D Size(Wide * Scale, High * Scale);
		TArray<FSlateGradientStop> Stops = { FSlateGradientStop(FVector2D::ZeroVector, Left), FSlateGradientStop(Size, Right) };
		FSlateDrawElement::MakeGradient(Out, ++Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D(X, Y) * Scale)), Stops, bVertical ? Orient_Horizontal : Orient_Vertical);
	}
	double Width(const FString& S, EFace Face, double Px) const
	{
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, Font(Face, Px * Scale)).X / Scale;
	}
	/** Align 0 left, 0.5 centre, 1 right. Y is the top of the capital letters. */
	double Text(double X, double Y, const FString& S, EFace Face, double Px, const FLinearColor& Color, double Align = 0)
	{
		const double Wide = Width(S, Face, Px);
		const FVector2D At((X - Wide * Align) * Scale, (Y - Px * 0.27) * Scale);
		FSlateDrawElement::MakeText(Out, ++Layer, Geometry.ToPaintGeometry(FVector2D(Wide + 20, Px * 1.4) * Scale, FSlateLayoutTransform(At)), S, Font(Face, Px * Scale), ESlateDrawEffect::None, Color);
		return Wide;
	}
	/** For text that floats over snow. */
	double Shaded(double X, double Y, const FString& S, EFace Face, double Px, const FLinearColor& Color, double Align = 0)
	{
		const double Drop = 1.5 + Px * 0.03;
		Text(X + Drop, Y + Drop, S, Face, Px, Fade(Ink, 0.65 * Color.A), Align);
		return Text(X, Y, S, Face, Px, Color, Align);
	}
	/** Every digit gets the same space, so running numbers do not jitter. X is the right edge. */
	void Digits(double Right, double Y, const FString& S, EFace Face, double Px, const FLinearColor& Color)
	{
		const double Cell = Width(TEXT("0"), Face, Px);
		double X = Right;
		for (int32 i = S.Len() - 1; i >= 0; --i)
		{
			const FString Ch = S.Mid(i, 1);
			const double Wide = FChar::IsDigit(S[i]) ? Cell : Width(Ch, Face, Px);
			X -= Wide;
			Text(X + Wide / 2, Y, Ch, Face, Px, Color, 0.5);
		}
	}
	void Medal(double X, double Y, double R, int32 Kind)
	{
		// A diamond, like the course markers on a piste map.
		const FVector2D Size(R * 2 * Scale, R * 2 * Scale);
		const FPaintGeometry Where = Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D(X - R, Y - R) * Scale), FSlateRenderTransform(FQuat2D(UE_PI / 4)), FVector2D(0.5, 0.5));
		FSlateDrawElement::MakeBox(Out, ++Layer, Where, FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, MedalColors[Kind]);
	}
};

void SAlpineUi::Construct(const FArguments& Args)
{
	Game = Args._Game;
	if (Game.IsValid()) Selected = (int32)Game->Track().Def().Id;
	ForceVolatile(true);
}

SAlpineUi::EPage SAlpineUi::Page() const
{
	switch (Game->Phase())
	{
	case EAlpinePhase::Menu: return EPage::Tracks;
	case EAlpinePhase::Finished: return EPage::Result;
	default: return UGameplayStatics::IsGamePaused(Game.Get()) ? EPage::Paused : EPage::Race;
	}
}

void SAlpineUi::PhaseChanged()
{
	if (!Game.IsValid()) return;
	APlayerController* PC = Game->GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	const EPage Now = Page();
	Selected = Now == EPage::Tracks ? (int32)Game->Track().Def().Id : 0;
	if (Now == EPage::Race)
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
	else
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(AsShared());
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}
}

int32 SAlpineUi::ItemCount() const
{
	switch (Page())
	{
	case EPage::Tracks: return FAlpineTrack::AllDefs().Num();
	case EPage::Paused: return 3;
	case EPage::Result: return 2;
	default: return 0;
	}
}

void SAlpineUi::Move(int32 By)
{
	const int32 N = ItemCount();
	if (!N) return;
	Selected = (Selected + By + N) % N;
	Game->PlayUi(TEXT("Audio/S_UiMove"));
}

void SAlpineUi::Activate(int32 Item)
{
	const EPage Now = Page();
	if (Now == EPage::Result && Game->PhaseTime() < 0.8) return; // no accidental restart while still holding a key
	Game->PlayUi(TEXT("Audio/S_UiSelect"));
	if (Now == EPage::Tracks) Game->ChooseTrack((EAlpineTrack)Item);
	else if (Now == EPage::Paused && Item == 0) Game->TogglePause();
	else if (Now == EPage::Paused && Item == 1) Game->Restart();
	else if (Now == EPage::Result && Item == 0) Game->Restart();
	else Game->OpenMenu();
}

void SAlpineUi::Back()
{
	switch (Page())
	{
	case EPage::Tracks: UKismetSystemLibrary::QuitGame(Game.Get(), nullptr, EQuitPreference::Quit, false); break;
	case EPage::Paused: Game->TogglePause(); break;
	case EPage::Result: Game->OpenMenu(); break;
	default: break;
	}
}

FReply SAlpineUi::OnKeyDown(const FGeometry&, const FKeyEvent& Event)
{
	if (!Game.IsValid() || Page() == EPage::Race) return FReply::Unhandled();
	const FKey K = Event.GetKey();
	if (K == EKeys::Up || K == EKeys::W || K == EKeys::Gamepad_DPad_Up || K == EKeys::Gamepad_LeftStick_Up) Move(-1);
	else if (K == EKeys::Down || K == EKeys::S || K == EKeys::Gamepad_DPad_Down || K == EKeys::Gamepad_LeftStick_Down) Move(1);
	else if (K == EKeys::Enter || K == EKeys::SpaceBar || K == EKeys::Gamepad_FaceButton_Bottom) Activate(Selected);
	else if (K == EKeys::Escape || K == EKeys::Gamepad_FaceButton_Right) Back();
	else if (K == EKeys::R && Page() != EPage::Tracks) Game->Restart();
	else if (K == EKeys::G) Game->Session().ToggleGhost();
	else if (K == EKeys::V) Game->Session().StepVolume();
	else if (K == EKeys::Q) { Game->Session().SetQuality(Game->Session().Save->Quality + 1); Game->Session().Store(); }
	else return FReply::Unhandled();
	return FReply::Handled();
}

int32 SAlpineUi::ItemAt(const FGeometry& Geometry, const FPointerEvent& Event) const
{
	const FVector2D At = FVector2D(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) * (1080.0 / Geometry.GetLocalSize().Y);
	for (const FHit& Hit : Hits)
		if (Hit.Rect.ContainsPoint(At)) return Hit.Item;
	return INDEX_NONE;
}

FReply SAlpineUi::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const int32 Item = ItemAt(Geometry, Event);
	if (Item != INDEX_NONE && Item != Selected && !Event.GetCursorDelta().IsNearlyZero()) { Selected = Item; Game->PlayUi(TEXT("Audio/S_UiMove")); }
	return FReply::Unhandled();
}

FReply SAlpineUi::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const int32 Item = ItemAt(Geometry, Event);
	if (Item == INDEX_NONE || Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	Selected = Item;
	Activate(Item);
	return FReply::Handled();
}

int32 SAlpineUi::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	Hits.Reset();
	if (!Game.IsValid()) return Layer;
	const double Scale = Geometry.GetLocalSize().Y / 1080.0;
	if (Scale <= 0) return Layer;
	FUiPainter P{ Geometry, Out, Layer, Scale, Geometry.GetLocalSize().X / Scale };
	if (Game->Loading() != EAlpineTrack::Num)
	{
		const FAlpineTrackDef& Next = FAlpineTrack::GetDef(Game->Loading());
		P.Box(0, 0, P.W, P.H, Ink);
		P.Text(92, P.H - 226, Next.Name.ToString(), Italic, 150, Snow);
		P.Text(96, P.H - 100, Next.Discipline.ToString(), Medium, 40, Mist);
		return P.Layer;
	}
	switch (Page())
	{
	case EPage::Tracks: PaintTracks(P); break;
	case EPage::Race: PaintRace(P); break;
	case EPage::Paused: PaintRace(P); PaintPause(P); break;
	case EPage::Result: PaintResult(P); break;
	}
	return P.Layer;
}

void SAlpineUi::PaintTracks(FUiPainter& P) const
{
	UAlpineSession& Session = Game->Session();
	P.Box(0, 0, 640, P.H, Fade(Ink, 0.86));
	P.Gradient(640, 0, 520, P.H, Fade(Ink, 0.86), Fade(Ink, 0.0));

	// Wordmark, passing through a pair of gates
	const double TitleW = P.Text(92, 92, TEXT("ALPINE"), Italic, 168, Snow);
	P.Box(92 + TitleW + 34, 92, 15, 118, GateRed, 0.21);
	P.Box(92 + TitleW + 66, 92, 15, 118, GateBlue, 0.21);

	const TArray<FAlpineTrackDef>& Defs = FAlpineTrack::AllDefs();
	double Y = 296;
	for (int32 i = 0; i < Defs.Num(); ++i)
	{
		const bool bOn = i == Selected;
		const FTrackRecord* Record = Session.Save->Find(Defs[i].Key);
		const FLinearColor Main = bOn ? Ink : Snow, Quiet = bOn ? Hex(0x4A6077) : Mist;
		if (bOn) P.Box(92, Y, 690, 124, Snow, 0.0);
		Hits.Add({ FSlateRect(92, Y, 782, Y + 124), i });

		// Race bib with the start number
		P.Box(110, Y + 14, 84, 96, bOn ? Ink : Snow);
		P.Box(110, Y + 14, 84, 17, TrackColors[i]);
		P.Text(152, Y + 43, FString::FromInt(i + 1), Bold, 72, bOn ? Snow : Ink, 0.5);

		P.Text(222, Y + 26, Defs[i].Name.ToString(), Bold, 56, Main);
		P.Text(222, Y + 81, Defs[i].Discipline.ToString(), Medium, 28, Quiet);
		if (Record && Record->Runs > 0)
		{
			P.Text(728, Y + 30, Number(Record->BestScore), Bold, 46, Main, 1);
			P.Text(728, Y + 81, Clock(Record->BestTime), Medium, 28, Quiet, 1);
			P.Medal(752, Y + 46, 8, AlpineScoring::Medal(Record->BestScore, Defs[i]));
		}
		else P.Text(752, Y + 81, LOCTEXT("NoRuns", "No runs yet").ToString(), Medium, 28, Quiet, 1);
		Y += 136;
	}

	// The chosen track
	const FAlpineTrack& T = FAlpineTrack::Get((EAlpineTrack)Selected);
	const FAlpineTrackDef& D = T.Def();
	Y += 22;
	P.Text(92, Y, D.Blurb.ToString(), Medium, 34, Snow);
	Y += 58;
	const double Drop = (T.Height(0, T.CenterY(0)) - T.Height(D.Length, T.CenterY(D.Length))) / 100;
	const TPair<FString, FText> Facts[] = {
		{ Number(FMath::RoundToInt32(D.Length / 100)) + TEXT(" m"), LOCTEXT("Length", "long") },
		{ Number(FMath::RoundToInt32(Drop)) + TEXT(" m"), LOCTEXT("Drop", "drop") },
		{ FString::FromInt(T.Gates().Num()), LOCTEXT("Gates", "gates") } };
	double X = 92;
	for (const auto& F : Facts)
	{
		X += P.Text(X, Y, F.Key, Bold, 40, Snow) + 10;
		X += P.Text(X, Y + 9, F.Value.ToString(), Medium, 28, Mist) + 34;
	}
	Y += 62;
	X = 102;
	const int32 Goals[] = { D.BronzeScore, D.SilverScore, D.GoldScore };
	for (int32 i = 0; i < 3; ++i)
	{
		P.Medal(X, Y + 12, 8, i + 1);
		X += 22;
		X += P.Text(X, Y, MedalName(i + 1), Medium, 30, Mist) + 9;
		X += P.Text(X, Y, Number(Goals[i]), Semi, 32, Snow) + 34;
	}

	// Keys
	const TPair<const TCHAR*, FString> Keys[] = {
		{ TEXT("Enter"), LOCTEXT("KeySki", "Ski").ToString() },
		{ TEXT("G"), Session.Save->bShowGhost ? LOCTEXT("GhostOn", "Ghost on").ToString() : LOCTEXT("GhostOff", "Ghost off").ToString() },
		{ TEXT("Q"), FString::Printf(TEXT("%s graphics"), UAlpineSession::QualityName(Session.Save->Quality)) },
		{ TEXT("V"), FString::Printf(TEXT("Volume %d%%"), FMath::RoundToInt32(Session.Save->MasterVolume * 100)) },
		{ TEXT("Esc"), LOCTEXT("KeyQuit", "Quit").ToString() } };
	X = 92;
	for (const auto& K : Keys)
	{
		const double KeyW = P.Width(K.Key, Semi, 25) + 22;
		P.Box(X, 994, KeyW, 38, Fade(Snow, 0.16));
		P.Text(X + KeyW / 2, 1004, K.Key, Semi, 25, Snow, 0.5);
		X += KeyW + 12;
		X += P.Text(X, 1004, K.Value, Medium, 26, Mist) + 34;
	}
}

void SAlpineUi::PaintRace(FUiPainter& P) const
{
	const FAlpineRace& Race = Game->Race();
	const FAlpineTrack& Track = Game->Track();
	const TArray<FAlpineGate>& Gates = Track.Gates();
	const FTrackRecord* Record = Game->Session().Save->Find(Track.Def().Key);

	const FLinearColor Plate = Fade(Ink, 0.84);

	// Time
	P.Box(60, 48, 268, 74, Plate, 0.21);
	P.Digits(306, 65, Clock(Race.Time()), Bold, 60, Snow);
	if (Record && Record->Runs > 0) P.Shaded(76, 137, FString::Printf(TEXT("Best %s"), *Clock(Record->BestTime)), Medium, 28, Snow);

	// One marker per gate, red and blue as they stand on the hill
	const double Step = FMath::Min(19.0, 780.0 / Gates.Num()), Bar = Step * 0.58;
	P.Box(P.W / 2 - Step * Gates.Num() / 2 - 26, 48, Step * Gates.Num() + 46, 50, Plate, 0.21);
	double X = P.W / 2 - Step * Gates.Num() / 2;
	for (int32 i = 0; i < Gates.Num(); ++i, X += Step)
	{
		const FLinearColor C = Gates[i].bRed ? GateRed : GateBlue;
		if (Game->GateResults().IsValidIndex(i))
		{
			if (Game->GateResults()[i]) P.Box(X, 56, Bar, 34, C, 0.21);
			else P.Box(X, 71, Bar, 4, Fade(Snow, 0.8), 0.21);
		}
		else if (i == Race.NextGate()) P.Box(X, 48, Bar, 50, Snow, 0.21);
		else P.Box(X, 64, Bar, 18, Fade(Snow, 0.38), 0.21);
	}

	// Score
	const double R = P.W - 60;
	P.Box(R - 290, 48, 290, 88, Plate, 0.21);
	P.Digits(R - 22, 64, Number(Race.Score()), Italic, 78, Snow);
	double Under = 152;
	int32 Ahead = 0;
	if (Game->AheadOfBest(Ahead))
	{
		P.Shaded(R - 14, Under, Signed(Ahead), Bold, 38, Ahead >= 0 ? Hex(0x5FE08F) : Hex(0xFF7A70), 1);
		Under += 44;
	}
	if (Race.Streak() > 1)
		P.Shaded(R - 14, Under, FString::Printf(TEXT("%d in a row  \u00D7%.1f"), Race.Streak(), AlpineScoring::StreakMultiplier(Race.Streak())), Semi, 32, Snow, 1);

	// Speed
	const double Kmh = Game->Skier().SpeedKmh();
	P.Box(60, P.H - 178, 330, 130, Plate, 0.21);
	P.Digits(266, P.H - 158, FString::FromInt(FMath::RoundToInt32(Kmh)), Italic, 116, Snow);
	P.Text(282, P.H - 99, TEXT("km/h"), Semi, 34, Mist);
	P.Box(60, P.H - 48, 330, 7, Fade(Ink, 0.5), 0);
	P.Box(60, P.H - 48, 330 * FMath::Clamp(Kmh / 140, 0.0, 1.0), 7, Kmh > 105 ? GateRed : Snow, 0);

	// What just happened
	const double Age = Game->SinceLastEvent();
	if (Age < 1.1 && !Game->IsCrashed())
	{
		const FRaceEvent& E = Game->LastEvent();
		const double A = FMath::Clamp((1.1 - Age) * 3, 0.0, 1.0), Pop = 1 + 0.35 * FMath::Exp(-Age * 16);
		const double Y = 318 - 26 * FMath::Min(1.0, Age * 1.4);
		if (E.Type == ERaceEvent::GatePassed)
		{
			const FText Word = E.bPoleHit ? LOCTEXT("Brushed", "Pole hit") : E.Precision > 0.9 ? LOCTEXT("Perfect", "Perfect") : E.Precision > 0.6 ? LOCTEXT("Close", "Close") : FText::GetEmpty();
			P.Shaded(P.W / 2, Y, Signed(E.Points), Italic, 84 * Pop, Fade(Snow, A), 0.5);
			if (!Word.IsEmpty()) P.Shaded(P.W / 2, Y + 74, Word.ToString(), Semi, 38, Fade(E.Precision > 0.9 ? MedalColors[3] : Snow, A), 0.5);
		}
		else if (E.Type == ERaceEvent::GateMissed)
		{
			P.Shaded(P.W / 2, Y, LOCTEXT("Missed", "Gate missed").ToString(), Bold, 62 * Pop, Fade(Hex(0xFF7A70), A), 0.5);
			P.Shaded(P.W / 2, Y + 62, Signed(E.Points), Semi, 40, Fade(Snow, A), 0.5);
		}
	}
	if (Game->IsCrashed())
	{
		P.Shaded(P.W / 2, 300, LOCTEXT("Net", "Into the net").ToString(), Bold, 76, Snow, 0.5);
		P.Shaded(P.W / 2, 374, Signed(-AlpineScoring::CrashPenalty), Semi, 44, Hex(0xFF7A70), 0.5);
	}

	// Start
	if (Game->Phase() == EAlpinePhase::Countdown)
	{
		const double T = Game->PhaseTime();
		const int32 Left = 3 - FMath::FloorToInt32(T);
		const double Beat = FMath::Frac(T);
		if (Left > 0) P.Shaded(P.W / 2, 330 - 40 * FMath::Exp(-Beat * 10), FString::FromInt(Left), Italic, 250 + 90 * FMath::Exp(-Beat * 10), Fade(Snow, 1 - 0.6 * Beat), 0.5);
		P.Box(P.W / 2 - 400, P.H - 128, 800, 58, Fade(Ink, 0.72), 0);
		P.Text(P.W / 2, P.H - 111, LOCTEXT("Controls", "A D  turn      W  tuck      S  brake      C  camera      R  restart").ToString(), Semi, 31, Snow, 0.5);
	}
	else if (Game->Phase() == EAlpinePhase::Racing && Race.Time() < 0.9)
	{
		P.Shaded(P.W / 2, 330, LOCTEXT("Go", "Go").ToString(), Italic, 250, Fade(Snow, 1 - Race.Time() / 0.9), 0.5);
	}
}

double SAlpineUi::PaintButtons(FUiPainter& P, double X, double Y, std::initializer_list<FText> Labels) const
{
	int32 i = 0;
	for (const FText& Label : Labels)
	{
		const bool bOn = i == Selected;
		P.Box(X, Y, 420, 72, bOn ? Snow : Fade(Snow, 0.12));
		P.Text(X + 28, Y + 21, Label.ToString(), Bold, 42, bOn ? Ink : Snow);
		Hits.Add({ FSlateRect(X, Y, X + 420, Y + 72), i++ });
		Y += 82;
	}
	return Y;
}

void SAlpineUi::PaintPause(FUiPainter& P) const
{
	P.Box(0, 0, P.W, P.H, Fade(Ink, 0.62));
	const double X = P.W / 2 - 210;
	P.Text(X, 330, LOCTEXT("Paused", "Paused").ToString(), Italic, 120, Snow);
	PaintButtons(P, X, 470, { LOCTEXT("Resume", "Keep skiing"), LOCTEXT("Again", "Restart run"), LOCTEXT("Tracks", "Choose track") });
}

void SAlpineUi::PaintResult(FUiPainter& P) const
{
	const double In = FMath::Clamp((Game->PhaseTime() - 0.5) * 2.2, 0.0, 1.0);
	const double Ease = 1 - FMath::Pow(1 - In, 3);
	if (In <= 0) return;
	const FAlpineRace& Race = Game->Race();
	const FAlpineTrackDef& D = Game->Track().Def();
	const double X = 92 - 700 * (1 - Ease);
	P.Box(-700 * (1 - Ease), 0, 640, P.H, Fade(Ink, 0.86));
	P.Gradient(640 - 700 * (1 - Ease), 0, 520, P.H, Fade(Ink, 0.86), Fade(Ink, 0));

	const int32 Medal = AlpineScoring::Medal(Race.Score(), D);
	P.Text(X, 108, (Game->WasNewBest() ? LOCTEXT("NewBest", "New best") : LOCTEXT("Finish", "Finished")).ToString(), Bold, 60, Game->WasNewBest() ? MedalColors[3] : Snow);
	const double Counting = FMath::Clamp((Game->PhaseTime() - 0.7) / 0.9, 0.0, 1.0);
	const double ScoreW = P.Text(X, 180, Number(FMath::RoundToInt32(Race.Score() * (1 - FMath::Pow(1 - Counting, 3)))), Italic, 190, Snow);
	if (Medal > 0) P.Medal(X + ScoreW + 62, 248, 27, Medal);

	double Y = 356;
	const int32 Best = Game->PreviousBest();
	if (Best >= 0)
	{
		const int32 Diff = Race.Score() - Best;
		const double W = P.Text(X, Y, Signed(Diff), Bold, 40, Diff >= 0 ? Hex(0x5FE08F) : Hex(0xFF7A70));
		P.Text(X + W + 14, Y + 5, FString::Printf(TEXT("against your best of %s"), *Number(Best)), Medium, 32, Mist);
	}
	else P.Text(X, Y + 5, LOCTEXT("FirstRun", "Your first run here. Next time your ghost skis with you.").ToString(), Medium, 32, Mist);

	Y = 432;
	const auto Row = [&](const FText& Label, const FString& Value, const FString& Points)
	{
		P.Box(X, Y + 46, 640, 1.5, Fade(Snow, 0.18));
		P.Text(X, Y + 8, Label.ToString(), Medium, 34, Mist);
		P.Text(X + 430, Y + 8, Value, Bold, 34, Snow, 1);
		P.Text(X + 640, Y + 8, Points, Semi, 34, Snow, 1);
		Y += 54;
	};
	const bool bClean = Race.Missed() == 0 && Race.Crashes() == 0;
	const int32 TimePoints = AlpineScoring::TimeBonus(Race.Time(), D.ParTime);
	Row(LOCTEXT("RowTime", "Time"), Clock(Race.Time()), Signed(TimePoints));
	Row(LOCTEXT("RowGates", "Gates"), FString::Printf(TEXT("%d of %d"), Race.Passed(), Game->Track().Gates().Num()), bClean ? Signed(AlpineScoring::CleanRunBonus) : FString());
	Row(LOCTEXT("RowStreak", "Longest streak"), FString::FromInt(Race.BestStreak()), FString());
	if (Race.Crashes()) Row(LOCTEXT("RowCrash", "Crashes"), FString::FromInt(Race.Crashes()), Signed(-AlpineScoring::CrashPenalty * Race.Crashes()));
	const int32 Goals[] = { D.BronzeScore, D.SilverScore, D.GoldScore };
	if (Medal < 3)
	{
		P.Medal(X + 10, Y + 34, 9, Medal + 1);
		P.Text(X + 34, Y + 20, FString::Printf(TEXT("%s more points for %s"), *Number(Goals[Medal] - Race.Score()), *MedalName(Medal + 1).ToLower()), Medium, 34, Snow);
	}
	PaintButtons(P, X, 800, { LOCTEXT("SkiAgain", "Ski again"), LOCTEXT("Tracks2", "Choose track") });
}

#undef LOCTEXT_NAMESPACE
