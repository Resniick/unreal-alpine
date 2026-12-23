#include "Misc/AutomationTest.h"
#include "Core/AlpineRace.h"
#include "Core/AlpineRecords.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	const FAlpineTrack& AnyTrack() { return FAlpineTrack::Get(EAlpineTrack::GiantSlalom); }

	/** Walks straight across a gate, Across cm from its turning pole towards the outer pole. */
	void CrossGate(FAlpineRace& Race, int32 Index, double Across, TArray<FRaceEvent>& Events)
	{
		if (!AnyTrack().Gates().IsValidIndex(Index)) return;
		const FAlpineGate& G = AnyTrack().Gates()[Index];
		const FVector2D P = G.TurningPole() + G.Right() * (G.Side * Across);
		const FVector2D A = P - G.Forward * 20, B = P + G.Forward * 20;
		Race.Step(FVector(A, 0), FVector(B, 0), 0.01, Events);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScoringTest, "Alpine.Race.ScoringRules", Flags)
bool FScoringTest::RunTest(const FString&)
{
	using namespace AlpineScoring;
	TestEqual("brushing the pole is perfect", Precision(0, 600), 1.0);
	TestEqual("the far side earns no bonus", Precision(600, 600), 0.0);
	TestTrue("closer is better", Precision(100, 600) > Precision(250, 600));
	TestTrue("precision pays", GatePoints(1, 0) > GatePoints(0, 0));
	TestEqual("a plain gate is worth the base", GatePoints(0, 0), GateBase);
	TestTrue("streaks pay", GatePoints(0.5, 8) > GatePoints(0.5, 0));
	TestEqual("streak bonus is capped", GatePoints(0.5, 10), GatePoints(0.5, 500));
	TestTrue("faster is better", TimeBonus(50, 60) > TimeBonus(55, 60));
	TestTrue("slow finishes still earn a little near par", TimeBonus(60, 60) > 0);
	TestEqual("never negative", TimeBonus(1000, 60), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMedalTest, "Alpine.Race.MedalThresholds", Flags)
bool FMedalTest::RunTest(const FString&)
{
	FAlpineTrackDef D;
	D.BronzeScore = 100; D.SilverScore = 200; D.GoldScore = 300;
	TestEqual("none", AlpineScoring::Medal(99, D), 0);
	TestEqual("bronze", AlpineScoring::Medal(100, D), 1);
	TestEqual("silver", AlpineScoring::Medal(299, D), 2);
	TestEqual("gold", AlpineScoring::Medal(300, D), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGatePassTest, "Alpine.Race.PassingAGateScoresOnce", Flags)
bool FGatePassTest::RunTest(const FString&)
{
	FAlpineRace Race(AnyTrack());
	TArray<FRaceEvent> E;
	CrossGate(Race, 0, 100, E);
	TestEqual("one event", E.Num(), 1);
	TestTrue("it is a pass", E.Num() && E[0].Type == ERaceEvent::GatePassed && E[0].GateIndex == 0 && E[0].Points > 0);
	const int32 After = Race.Score();
	CrossGate(Race, 0, 100, E);
	TestEqual("crossing again adds nothing", Race.Score(), After);
	TestEqual("streak grows", Race.Streak(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGateMissTest, "Alpine.Race.MissingAGateCostsPointsAndStreak", Flags)
bool FGateMissTest::RunTest(const FString&)
{
	FAlpineRace Race(AnyTrack());
	TArray<FRaceEvent> E;
	CrossGate(Race, 0, 50, E);
	CrossGate(Race, 1, 50, E);
	const int32 Before = Race.Score();
	CrossGate(Race, 2, -80, E); // wrong side of the turning pole
	TestTrue("reported as a miss", E.Num() == 3 && E.Last().Type == ERaceEvent::GateMissed);
	TestEqual("costs the penalty", Race.Score(), Before - AlpineScoring::MissPenalty);
	TestEqual("streak is gone", Race.Streak(), 0);
	TestEqual("best streak is remembered", Race.BestStreak(), 2);
	TestEqual("moves on to the next gate", Race.NextGate(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScoreFloorTest, "Alpine.Race.ScoreNeverGoesNegative", Flags)
bool FScoreFloorTest::RunTest(const FString&)
{
	FAlpineRace Race(AnyTrack());
	TArray<FRaceEvent> E;
	CrossGate(Race, 0, -80, E);
	TestEqual("counted", Race.Missed(), 1);
	TestEqual("floored at zero", Race.Score(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPoleHitTest, "Alpine.Race.BrushingThePoleStillCounts", Flags)
bool FPoleHitTest::RunTest(const FString&)
{
	FAlpineRace Race(AnyTrack());
	TArray<FRaceEvent> E;
	CrossGate(Race, 0, 15, E);
	CrossGate(Race, 1, 250, E);
	TestTrue("close pass hits the pole", E.Num() == 2 && E[0].Type == ERaceEvent::GatePassed && E[0].bPoleHit);
	TestTrue("wide pass does not", E.Num() == 2 && !E[1].bPoleHit);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNetTest, "Alpine.Race.HittingTheNetIsOneCrash", Flags)
bool FNetTest::RunTest(const FString&)
{
	const FAlpineTrack& T = AnyTrack();
	FAlpineRace Race(T);
	TArray<FRaceEvent> E;
	const double X = 3000;
	for (double D = T.NetLateral() - 100; D < T.NetLateral() + 100; D += 10)
		Race.Step(FVector(T.PointAt(X, D), 0), FVector(T.PointAt(X, D + 10), 0), 0.01, E);
	TestEqual("one crash", Race.Crashes(), 1);
	TestTrue("one event", E.Num() == 1 && E[0].Type == ERaceEvent::Crashed);
	Race.Step(FVector(T.PointAt(X, 0), 0), FVector(T.PointAt(X, 1), 0), 0.01, E);
	Race.Step(FVector(T.PointAt(X, -T.NetLateral() + 5), 0), FVector(T.PointAt(X, -T.NetLateral() - 5), 0), 0.01, E);
	TestEqual("the other net counts again", Race.Crashes(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFinishTest, "Alpine.Race.FinishStopsTheClock", Flags)
bool FFinishTest::RunTest(const FString&)
{
	const FAlpineTrack& T = AnyTrack();
	FAlpineRace Race(T);
	TArray<FRaceEvent> E;
	for (int32 i = 0; i < T.Gates().Num(); ++i) CrossGate(Race, i, 60, E);
	const int32 Before = Race.Score();
	const FVector2D A = T.PointAt(T.FinishX() - 10, 0), B = T.PointAt(T.FinishX() + 10, 0);
	Race.Step(FVector(A, 0), FVector(B, 0), 0.01, E);
	TestTrue("finished", Race.IsFinished() && E.Last().Type == ERaceEvent::Finished);
	TestTrue("clean run and time bonus are paid", Race.Score() >= Before + AlpineScoring::CleanRunBonus);
	const double Time = Race.Time();
	Race.Step(FVector(B, 0), FVector(B, 0), 1.0, E);
	TestTrue("clock stopped", Time > 0 && Race.Time() == Time);
	TestEqual("a split per gate", Race.GateScores().Num(), T.Gates().Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGhostTest, "Alpine.Records.GhostPlaysBackTheRun", Flags)
bool FGhostTest::RunTest(const FString&)
{
	FGhostRun Run;
	FGhostSample Out;
	TestFalse("an empty run has no pose", Run.Sample(0, Out));
	FSkiState S;
	for (int32 i = 0; i <= 120; ++i)
	{
		S.Pos = FVector(i * 10, 0, 0);
		S.Yaw = 3.0 + i * 0.01; // passes through pi
		Run.Record(i / 120.0, S);
	}
	TestTrue("samples are thinned out", Run.Samples.Num() > 15 && Run.Samples.Num() < 25);
	TestTrue("sampled", Run.Sample(0.5, Out));
	TestNearlyEqual("position is interpolated", (double)Out.Pos.X, 600.0, 2.0);
	TestTrue("clamps at the end", Run.Sample(99, Out) && Out.Pos.X > 1100);

	FGhostRun Wrap;
	Wrap.Samples.SetNum(2);
	Wrap.Samples[0].Yaw = 3.1f;
	Wrap.Samples[1].Time = 1;
	Wrap.Samples[1].Yaw = -3.1f;
	Wrap.Sample(0.5, Out);
	TestTrue("turns the short way round", FMath::Abs(Out.Yaw) > 3.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRecordsTest, "Alpine.Records.OnlyABetterScoreReplacesTheGhost", Flags)
bool FRecordsTest::RunTest(const FString&)
{
	UAlpineSaveGame* Save = NewObject<UAlpineSaveGame>();
	FGhostRun First, Second, Third;
	First.Samples.SetNum(1); Second.Samples.SetNum(2); Third.Samples.SetNum(3);
	TestTrue("the first run is always a best", Save->SubmitRun("A", 0, 60, {0}, First));
	TestTrue("higher score wins", Save->SubmitRun("A", 500, 62, {500}, Second));
	TestFalse("lower score does not", Save->SubmitRun("A", 400, 55, {400}, Third));
	const FTrackRecord* R = Save->Find("A");
	if (!TestNotNull("recorded", R)) return false;
	TestEqual("best score kept", R->BestScore, 500);
	TestEqual("ghost of the best run kept", R->Ghost.Samples.Num(), 2);
	TestEqual("fastest time tracked separately", R->BestTime, 55.f);
	TestEqual("runs counted", R->Runs, 3);
	TestNull("tracks are separate", Save->Find("B"));
	return true;
}

#endif
