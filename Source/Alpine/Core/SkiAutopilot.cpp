#include "Core/SkiAutopilot.h"

FSkiAutopilot::FSkiAutopilot(const FAlpineTrack& InTrack) : Track(&InTrack)
{
	constexpr double PoleClearance = 95.0;
	Knots.Add({ -3000, Track->CenterY(-3000) });
	Knots.Add({ 600, Track->CenterY(600) });
	for (const FAlpineGate& G : Track->Gates()) Knots.Add(G.TurningPole() + G.Right() * (G.Side * PoleClearance));
	Knots.Add({ Track->FinishX() + 300, Track->CenterY(Track->FinishX() + 300) });
	Knots.Add({ Track->FinishX() + 30000, Track->CenterY(Track->FinishX() + 30000) });
}

double FSkiAutopilot::LineY(double X) const
{
	int32 i = 1;
	while (i < Knots.Num() - 1 && X > Knots[i].X) ++i;
	const FVector2D &A = Knots[i - 1], &B = Knots[i];
	const double W = B.X - A.X, T = FMath::Clamp((X - A.X) / W, 0.0, 1.0);
	// A half cosine peaks exactly at each gate, laid over the piste's own direction.
	const double Blend = 0.5 - 0.5 * FMath::Cos(UE_DOUBLE_PI * T);
	const double OffA = A.Y - Track->CenterY(A.X), OffB = B.Y - Track->CenterY(B.X);
	return Track->CenterY(X) + FMath::Lerp(OffA, OffB, Blend);
}

double FSkiAutopilot::LineCurvature(double X) const
{
	constexpr double E = 60.0;
	const double A = LineY(X - E), B = LineY(X), C = LineY(X + E);
	const double D1 = (C - A) / (2 * E), D2 = (A - 2 * B + C) / (E * E);
	return FMath::Abs(D2) / FMath::Pow(1 + D1 * D1, 1.5);
}

FSkiInput FSkiAutopilot::Drive(const FSkiState& S) const
{
	const FSkiTuning& T = Track->Def().Tuning;
	const double Speed = FMath::Max(S.Vel.Size2D(), 100.0);
	FSkiInput In;

	// Aim at a point on the line far enough ahead to cover the time the skis need to change edge.
	const double Ahead = FMath::Max(260.0, Speed * (0.14 + 1.3 / T.EdgeResponse));
	const FVector2D ToTarget(Ahead, LineY(S.Pos.X + Ahead) - S.Pos.Y);
	const double Error = FMath::FindDeltaAngleRadians(S.Yaw, FMath::Atan2(ToTarget.Y, ToTarget.X));
	const double WantedRate = Speed * 2 * FMath::Sin(Error) / ToTarget.Size();
	const double FullRate = FMath::Min(Speed / T.CarveRadius, T.MaxCarveAccel / Speed)
		+ T.LowSpeedYawRate * FMath::Clamp(1 - Speed / 800, 0.0, 1.0);
	In.Steer = FMath::Clamp(1.25 * WantedRate / FullRate, -1.0, 1.0);

	// Slow down for turns the skis could not hold, tuck when nothing is coming.
	double Brake = 0, NearCurve = 0;
	for (double D = 0; D < Speed * 1.4; D += 80)
	{
		const double K = LineCurvature(S.Pos.X + D);
		if (D < Speed * 0.6) NearCurve = FMath::Max(NearCurve, K);
		const double Limit = FMath::Sqrt(0.8 * T.MaxCarveAccel / FMath::Max(K, 1e-7));
		if (Speed > Limit) Brake = FMath::Max(Brake, (Speed * Speed - Limit * Limit) / (2 * FMath::Max(D, 100.0)) / T.BrakeDecel);
	}
	In.Brake = Brake > 0.25 ? FMath::Min(Brake, 1.0) : 0.0;
	In.Tuck = In.Brake == 0 && NearCurve * Speed * Speed < 0.45 * T.MaxCarveAccel * T.TuckSteerScale ? 1.0 : 0.0;
	return In;
}
