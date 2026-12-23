#include "Core/AlpineRace.h"

double AlpineScoring::Precision(double DistanceToTurningPole, double GateWidth)
{
	constexpr double Perfect = 60.0; // shoulder against the pole
	return 1.0 - FMath::Clamp((DistanceToTurningPole - Perfect) / (GateWidth * 0.7 - Perfect), 0.0, 1.0);
}

double AlpineScoring::StreakMultiplier(int32 Streak)
{
	return 1.0 + 0.1 * FMath::Clamp(Streak, 0, 10);
}

int32 AlpineScoring::GatePoints(double InPrecision, int32 Streak)
{
	return FMath::RoundToInt32((GateBase + PrecisionMax * InPrecision) * StreakMultiplier(Streak));
}

int32 AlpineScoring::TimeBonus(double Time, double ParTime)
{
	return FMath::Max(0, FMath::RoundToInt32((ParTime * 1.25 - Time) * PointsPerSecond));
}

int32 AlpineScoring::Medal(int32 Score, const FAlpineTrackDef& Def)
{
	return Score >= Def.GoldScore ? 3 : Score >= Def.SilverScore ? 2 : Score >= Def.BronzeScore ? 1 : 0;
}

void FAlpineRace::Step(const FVector& From, const FVector& To, double Dt, TArray<FRaceEvent>& OutEvents)
{
	if (bFinished) return;

	const FVector2D A(From), B(To);
	const TArray<FAlpineGate>& Gates = Track->Gates();

	const auto Penalise = [this](int32 Points) { TotalScore = FMath::Max(0, TotalScore - Points); CurrentStreak = 0; };
	const auto Miss = [&]
	{
		++MissedCount;
		Penalise(AlpineScoring::MissPenalty);
		OutEvents.Add({ ERaceEvent::GateMissed, NextGateIndex, -AlpineScoring::MissPenalty });
	};
	const auto CloseGate = [this] { ScoreAtGate.Add(TotalScore); ++NextGateIndex; };

	while (Gates.IsValidIndex(NextGateIndex))
	{
		const FAlpineGate& G = Gates[NextGateIndex];
		const double Before = (A - G.Center) | G.Forward, After = (B - G.Center) | G.Forward;
		if (After < 0) break;

		const double T = After > Before ? FMath::Clamp(-Before / (After - Before), 0.0, 1.0) : 1.0;
		const double FromPole = ((FMath::Lerp(A, B, T) - G.Center) | G.Right()) * G.Side + G.HalfWidth;
		const double Width = 2 * G.HalfWidth;
		constexpr double Slack = 10.0, BodyRadius = 45.0;
		if (FromPole < -Slack || FromPole > Width + Slack)
		{
			Miss();
		}
		else
		{
			FRaceEvent E{ ERaceEvent::GatePassed, NextGateIndex };
			E.Precision = AlpineScoring::Precision(FromPole, Width);
			E.Points = AlpineScoring::GatePoints(E.Precision, CurrentStreak);
			E.bPoleHit = FromPole < BodyRadius || FromPole > Width - BodyRadius;
			TotalScore += E.Points;
			++PassedCount;
			LongestStreak = FMath::Max(LongestStreak, ++CurrentStreak);
			OutEvents.Add(E);
		}
		CloseGate();
	}

	const double FromNet = Track->NetLateral() - FMath::Abs(Track->Lateral(B.X, B.Y));
	if (FromNet <= 0 && !bTouchingNet)
	{
		bTouchingNet = true;
		++CrashCount;
		Penalise(AlpineScoring::CrashPenalty);
		OutEvents.Add({ ERaceEvent::Crashed, INDEX_NONE, -AlpineScoring::CrashPenalty });
	}
	else if (FromNet > 50)
	{
		bTouchingNet = false;
	}

	const double FinishX = Track->FinishX(), Yaw = Track->CenterYaw(FinishX);
	const FVector2D Line = Track->PointAt(FinishX, 0), Forward(FMath::Cos(Yaw), FMath::Sin(Yaw));
	const double Before = (A - Line) | Forward, After = (B - Line) | Forward;
	if (After < 0)
	{
		Elapsed += Dt;
		return;
	}

	Elapsed += Dt * (After > Before ? FMath::Clamp(-Before / (After - Before), 0.0, 1.0) : 1.0);
	bFinished = true;
	const bool bClean = MissedCount == 0 && CrashCount == 0;
	const int32 Bonus = AlpineScoring::TimeBonus(Elapsed, Track->Def().ParTime) + (bClean ? AlpineScoring::CleanRunBonus : 0);
	TotalScore += Bonus;
	OutEvents.Add({ ERaceEvent::Finished, INDEX_NONE, Bonus });
}
