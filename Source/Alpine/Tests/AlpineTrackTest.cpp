#include "Misc/AutomationTest.h"
#include "Core/AlpineRace.h"
#include "Core/AlpineTrack.h"
#include "Core/SkiAutopilot.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	void ForEachTrack(TFunctionRef<void(const FAlpineTrack&, const FString&)> Fn)
	{
		for (int32 i = 0; i < (int32)EAlpineTrack::Num; ++i)
		{
			const FAlpineTrack& Track = FAlpineTrack::Get((EAlpineTrack)i);
			Fn(Track, Track.Def().Key.ToString());
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrackIdentityTest, "Alpine.Track.ThreeDistinctTracks", Flags)
bool FTrackIdentityTest::RunTest(const FString&)
{
	TSet<FName> Keys;
	ForEachTrack([&](const FAlpineTrack& T, const FString& Name)
	{
		Keys.Add(T.Def().Key);
		TestFalse(Name + " has a name", T.Def().Name.IsEmpty());
		TestTrue(Name + " medals ascend", 0 < T.Def().BronzeScore && T.Def().BronzeScore < T.Def().SilverScore && T.Def().SilverScore < T.Def().GoldScore);
	});
	TestEqual("three save keys", Keys.Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrackDescentTest, "Alpine.Track.RunsDownhillWithoutWalls", Flags)
bool FTrackDescentTest::RunTest(const FString&)
{
	ForEachTrack([&](const FAlpineTrack& T, const FString& Name)
	{
		const double L = T.FinishX();
		const double Drop = T.Height(0, T.CenterY(0)) - T.Height(L, T.CenterY(L));
		TestTrue(FString::Printf(TEXT("%s drops 10-50%% of its length (%.0f m)"), *Name, Drop / 100), Drop > 0.10 * L && Drop < 0.50 * L);

		double Steepest = 0;
		for (double X = -1000; X < L + 6000; X += 50)
			for (double Side : { -0.95, -0.5, 0.0, 0.5, 0.95 })
			{
				const FVector2D A = T.PointAt(X, Side * T.Def().PisteHalfWidth);
				Steepest = FMath::Max(Steepest, FMath::Abs(T.Height(A.X + 50, A.Y) - T.Height(A.X, A.Y)) / 50);
				Steepest = FMath::Max(Steepest, FMath::Abs(T.Height(A.X, A.Y + 50) - T.Height(A.X, A.Y)) / 50);
			}
		TestTrue(FString::Printf(TEXT("%s steepest piste gradient %.2f stays skiable"), *Name, Steepest), Steepest > 0.1 && Steepest < 0.95);
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrackFarFieldTest, "Alpine.Track.MountainsAreFiniteAndTall", Flags)
bool FTrackFarFieldTest::RunTest(const FString&)
{
	ForEachTrack([&](const FAlpineTrack& T, const FString& Name)
	{
		double High = -MAX_dbl;
		bool bFinite = true;
		for (double X = -1e6; X <= 1.4e6; X += 2.3e4)
			for (double Y = -1.2e6; Y <= 1.2e6; Y += 2.3e4)
			{
				const double H = T.Height(X, Y);
				bFinite &= FMath::IsFinite(H) && FMath::Abs(H) < 1e6;
				High = FMath::Max(High, H);
			}
		TestTrue(Name + " height is finite everywhere", bFinite);
		TestTrue(Name + " has peaks 800 m above the finish", High > 80000);
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrackLateralTest, "Alpine.Track.PointAtAndLateralAgree", Flags)
bool FTrackLateralTest::RunTest(const FString&)
{
	ForEachTrack([&](const FAlpineTrack& T, const FString& Name)
	{
		double Worst = 0;
		for (double X = 0; X < T.FinishX(); X += 777)
			for (double D : { -1500.0, -300.0, 0.0, 900.0, 2000.0 })
			{
				const FVector2D P = T.PointAt(X, D);
				Worst = FMath::Max(Worst, FMath::Abs(T.Lateral(P.X, P.Y) - D));
			}
		TestTrue(FString::Printf(TEXT("%s lateral error %.0f cm"), *Name, Worst), Worst < 60);
		TestTrue(Name + " actually bends", FMath::Abs(T.CenterY(T.FinishX() * 0.3) - T.CenterY(0)) > 50);
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrackGatesTest, "Alpine.Track.GatesAreWellSet", Flags)
bool FTrackGatesTest::RunTest(const FString&)
{
	ForEachTrack([&](const FAlpineTrack& T, const FString& Name)
	{
		const TArray<FAlpineGate>& G = T.Gates();
		TestTrue(FString::Printf(TEXT("%s has enough gates (%d)"), *Name, G.Num()), G.Num() >= 18);
		for (int32 i = 0; i < G.Num(); ++i)
		{
			TestTrue(Name + " gate stays inside the piste", FMath::Abs(G[i].Lateral) + G[i].HalfWidth < T.Def().PisteHalfWidth);
			TestTrue(Name + " gate lies between start and finish", G[i].X > 2000 && G[i].X < T.FinishX() - 1500);
			TestTrue(Name + " turning pole is nearer the line", FMath::Abs(T.Lateral(G[i].TurningPole().X, G[i].TurningPole().Y)) < FMath::Abs(T.Lateral(G[i].OuterPole().X, G[i].OuterPole().Y)));
			if (i > 0)
			{
				TestTrue(Name + " colours alternate", G[i].bRed != G[i - 1].bRed);
				TestTrue(Name + " sides alternate", G[i].Side == -G[i - 1].Side);
				TestTrue(Name + " gates have room between them", G[i].X - G[i - 1].X > 700);
			}
		}
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrackForestTest, "Alpine.Track.NoTreesOnThePiste", Flags)
bool FTrackForestTest::RunTest(const FString&)
{
	ForEachTrack([&](const FAlpineTrack& T, const FString& Name)
	{
		double OnPiste = 0, Beside = 0;
		for (double X = 0; X < T.FinishX() + FAlpineTrack::RunoutLength; X += 500)
			for (double D = -T.NetLateral(); D <= T.NetLateral(); D += 300)
			{
				const FVector2D P = T.PointAt(X, D);
				OnPiste = FMath::Max(OnPiste, T.ForestDensity(P.X, P.Y));
			}
		for (double X = T.FinishX() * 0.4; X < T.FinishX() * 0.9; X += 500)
		{
			const FVector2D P = T.PointAt(X, T.NetLateral() + 2500);
			Beside = FMath::Max(Beside, T.ForestDensity(P.X, P.Y));
		}
		TestEqual(Name + " piste is clear", OnPiste, 0.0);
		TestTrue(Name + " forest beside it", Beside > 0.5);
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrackAutopilotTest, "Alpine.Track.EveryTrackCanBeSkiedClean", Flags)
bool FTrackAutopilotTest::RunTest(const FString&)
{
	ForEachTrack([&](const FAlpineTrack& T, const FString& Name)
	{
		const FSkiAutopilot Pilot(T);
		FAlpineRace Race(T);
		TArray<FRaceEvent> Events;
		FSkiState S;
		S.Pos = T.OnSnow(FVector2D(0, T.CenterY(0)));
		S.Yaw = T.CenterYaw(0);
		S.Vel = FVector(FMath::Cos(S.Yaw), FMath::Sin(S.Yaw), 0) * T.Def().Tuning.PushOffSpeed;
		double Top = 0, Air = 0;
		for (int32 Steps = 0; Steps < 180 * 120 && !Race.IsFinished(); ++Steps)
		{
			const FVector From = S.Pos;
			SkiSim::Step(S, Pilot.Drive(S), T.Def().Tuning, T);
			Race.Step(From, S.Pos, SkiSim::FixedStep, Events);
			Top = FMath::Max(Top, S.SpeedKmh());
			Air = FMath::Max(Air, S.AirTime);
		}
		AddInfo(FString::Printf(TEXT("%s: %.2f s, %d points, %d/%d gates, top %.0f km/h, longest air %.2f s"),
			*Name, Race.Time(), Race.Score(), Race.Passed(), T.Gates().Num(), Top, Air));
		TestTrue(Name + " finishes", Race.IsFinished());
		TestEqual(Name + " misses no gate", Race.Missed(), 0);
		TestEqual(Name + " never hits the net", Race.Crashes(), 0);
		TestTrue(Name + " takes 30-100 s", Race.Time() > 30 && Race.Time() < 100);
		TestTrue(Name + " clean run earns at least silver", AlpineScoring::Medal(Race.Score(), T.Def()) >= 2);
		if (T.Def().Jumps.Num()) TestTrue(Name + " jumps get air", Air > 0.35);
	});
	return true;
}

#endif
