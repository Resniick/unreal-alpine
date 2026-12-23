#include "Misc/AutomationTest.h"
#include "Core/SkiSim.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	/** An endless even slope, optionally dropping away over three metres at LipX. */
	struct FPlaneSlope : ISkiSlope
	{
		double Tan;
		double PowderAmount = 0.0;
		double LipX = 0.0;
		double LipDrop = 0.0;

		explicit FPlaneSlope(double Degrees) : Tan(FMath::Tan(FMath::DegreesToRadians(Degrees))) {}
		virtual double Height(double X, double) const override { return -Tan * X - LipDrop * FMath::SmoothStep(LipX, LipX + 300.0, X); }
		virtual double Powder(double, double) const override { return PowderAmount; }
	};

	FSkiState StartAt(const ISkiSlope& Slope, double Speed, double Yaw = 0.0)
	{
		FSkiState S;
		S.Pos = FVector(0, 0, Slope.Height(0, 0));
		S.Yaw = Yaw;
		const FVector N = Slope.Normal(0, 0);
		const FVector Flat(FMath::Cos(Yaw), FMath::Sin(Yaw), 0);
		S.Vel = (Flat - N * (Flat | N)).GetSafeNormal() * Speed;
		return S;
	}

	void Ski(FSkiState& S, const FSkiInput& In, const ISkiSlope& Slope, double Seconds, const FSkiTuning& T = FSkiTuning())
	{
		const int32 Steps = FMath::RoundToInt32(Seconds / SkiSim::FixedStep);
		for (int32 i = 0; i < Steps; ++i) SkiSim::Step(S, In, T, Slope);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkiNormalTest, "Alpine.Sim.NormalMatchesSlope", Flags)
bool FSkiNormalTest::RunTest(const FString&)
{
	const FVector N = FPlaneSlope(20).Normal(100, 50);
	TestNearlyEqual("tilts downhill", N.X, FMath::Sin(FMath::DegreesToRadians(20.0)), 1e-4);
	TestNearlyEqual("points up", N.Z, FMath::Cos(FMath::DegreesToRadians(20.0)), 1e-4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkiTerminalTest, "Alpine.Sim.TuckIsFasterThanUpright", Flags)
bool FSkiTerminalTest::RunTest(const FString&)
{
	const FPlaneSlope Slope(18);
	FSkiState Up = StartAt(Slope, 100), Tucked = StartAt(Slope, 100);
	Ski(Up, {}, Slope, 40);
	Ski(Tucked, {0, 1, 0}, Slope, 40);
	AddInfo(FString::Printf(TEXT("upright %.0f km/h, tuck %.0f km/h"), Up.SpeedKmh(), Tucked.SpeedKmh()));
	TestTrue("upright top speed is realistic", Up.SpeedKmh() > 65 && Up.SpeedKmh() < 95);
	TestTrue("tuck top speed is realistic", Tucked.SpeedKmh() > 95 && Tucked.SpeedKmh() < 135);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkiSteerTest, "Alpine.Sim.SteeringTurnsTheRightWay", Flags)
bool FSkiSteerTest::RunTest(const FString&)
{
	const FPlaneSlope Slope(15);
	FSkiState R = StartAt(Slope, 1500), L = StartAt(Slope, 1500);
	Ski(R, {0.6, 0, 0}, Slope, 0.8);
	Ski(L, {-0.6, 0, 0}, Slope, 0.8);
	TestTrue("right goes right", R.Pos.Y > 100 && R.Yaw > 0.1);
	TestNearlyEqual("left mirrors right", L.Pos.Y, -R.Pos.Y, 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkiCarveTest, "Alpine.Sim.CarvingKeepsSpeedSkiddingKillsIt", Flags)
bool FSkiCarveTest::RunTest(const FString&)
{
	const FPlaneSlope Flat(0);
	FSkiState Straight = StartAt(Flat, 1800), Carve = Straight, Skid = Straight;
	Ski(Straight, {}, Flat, 1);
	Ski(Carve, {0.7, 0, 0}, Flat, 1);
	Ski(Skid, {0.7, 0, 1}, Flat, 1);
	AddInfo(FString::Printf(TEXT("after 1s: straight %.0f, carve %.0f, skid %.0f cm/s"), Straight.Speed(), Carve.Speed(), Skid.Speed()));
	TestTrue("a clean carve costs under 12%", Carve.Speed() > Straight.Speed() * 0.88);
	TestTrue("a skid costs over 30%", Skid.Speed() < Straight.Speed() * 0.70);
	TestTrue("a skid throws snow", Skid.Slip > 200);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkiGripTest, "Alpine.Sim.SideForceStaysWithinGrip", Flags)
bool FSkiGripTest::RunTest(const FString&)
{
	const FPlaneSlope Slope(20);
	const FSkiTuning T;
	FSkiState S = StartAt(Slope, 3000);
	double Peak = 0;
	for (int32 i = 0; i < 240; ++i)
	{
		SkiSim::Step(S, {1, 0, 0}, T, Slope);
		Peak = FMath::Max(Peak, FMath::Abs(S.LateralAccel));
	}
	TestTrue("some force is felt", Peak > 1000);
	TestTrue("never beyond grip", Peak <= T.MaxGripAccel + 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkiContactTest, "Alpine.Sim.SkisStayOnTheSnow", Flags)
bool FSkiContactTest::RunTest(const FString&)
{
	const FPlaneSlope Slope(22);
	FSkiState S = StartAt(Slope, 2000);
	for (int32 i = 0; i < 600; ++i)
	{
		SkiSim::Step(S, {FMath::Sin(i * 0.03), 0, 0}, FSkiTuning(), Slope);
		if (S.bAirborne || FMath::Abs(S.Pos.Z - Slope.Height(S.Pos.X, S.Pos.Y)) > 0.5)
		{
			AddError(FString::Printf(TEXT("left the snow at step %d"), i));
			break;
		}
	}
	TestTrue("covered ground", S.Pos.X > 3000);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkiJumpTest, "Alpine.Sim.FliesOffALipAndLands", Flags)
bool FSkiJumpTest::RunTest(const FString&)
{
	FPlaneSlope Slope(12);
	Slope.LipX = 2000;
	Slope.LipDrop = 150;
	FSkiState S = StartAt(Slope, 2200);
	double Longest = 0, Impact = 0;
	for (int32 i = 0; i < 480; ++i)
	{
		SkiSim::Step(S, {}, FSkiTuning(), Slope);
		Longest = FMath::Max(Longest, S.AirTime);
		Impact = FMath::Max(Impact, S.LandingImpact);
	}
	TestTrue("spent real time in the air", Longest > 0.3 && Longest < 2.0);
	TestTrue("landing was felt", Impact > 100);
	TestFalse("is back on the snow", S.bAirborne);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkiPowderTest, "Alpine.Sim.PowderIsSlow", Flags)
bool FSkiPowderTest::RunTest(const FString&)
{
	const FPlaneSlope Groomed(15);
	FPlaneSlope Deep(15);
	Deep.PowderAmount = 1;
	FSkiState A = StartAt(Groomed, 2000), B = A;
	Ski(A, {}, Groomed, 2);
	Ski(B, {}, Deep, 2);
	TestTrue("powder costs speed", B.Speed() < A.Speed() * 0.9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkiFrameRateTest, "Alpine.Sim.SameRunAtAnyFrameRate", Flags)
bool FSkiFrameRateTest::RunTest(const FString&)
{
	const FPlaneSlope Slope(18);
	auto RunAt = [&](double Fps)
	{
		FSkiState S = StartAt(Slope, 1000);
		FSkiStepper Stepper;
		int32 Steps = 0;
		for (int32 Frame = 0; Steps < 600 && Frame < 10000; ++Frame)
		{
			Stepper.Advance(1.0 / Fps, [&] { if (Steps++ < 600) SkiSim::Step(S, {0.4, 0.5, 0}, FSkiTuning(), Slope); });
		}
		return S;
	};
	const FSkiState Slow = RunAt(30), Fast = RunAt(144);
	TestTrue("the run went somewhere", Slow.Pos.X > 1000);
	TestTrue("identical result", Slow.Pos.Equals(Fast.Pos, 1e-6));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkiStallTest, "Alpine.Sim.LongFrameDoesNotFreezeTheGame", Flags)
bool FSkiStallTest::RunTest(const FString&)
{
	FSkiStepper Stepper;
	int32 Steps = 0;
	Stepper.Advance(10.0, [&] { ++Steps; });
	TestTrue("catches up a little, not ten seconds", Steps > 0 && Steps <= 30);
	return true;
}

#endif
