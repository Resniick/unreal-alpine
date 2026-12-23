#include "Core/AlpineTrack.h"
#include "Math/RandomStream.h"

#define LOCTEXT_NAMESPACE "AlpineTracks"

namespace
{
	constexpr double ProfileStart = -80000.0;
	constexpr double ProfileStep = 100.0;
	constexpr double PeakHeight = 200000.0;
	constexpr double PeakSpacing = 300000.0;

	double Smooth(double Edge0, double Edge1, double V)
	{
		const double T = FMath::Clamp((V - Edge0) / (Edge1 - Edge0), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	double Hash(int64 X, int64 Y)
	{
		uint64 H = (uint64)X * 0x9E3779B97F4A7C15ull ^ (uint64)Y * 0xC2B2AE3D27D4EB4Full;
		H ^= H >> 29; H *= 0xBF58476D1CE4E5B9ull;
		H ^= H >> 32;
		return (double)(H & 0xFFFFFFFFull) / 4294967295.0;
	}

	/** Smooth value noise 0..1 with its slope. */
	double Noise(double X, double Y, FVector2D& Slope)
	{
		const double Fx = FMath::FloorToDouble(X), Fy = FMath::FloorToDouble(Y);
		const int64 Ix = (int64)Fx, Iy = (int64)Fy;
		const double U = X - Fx, V = Y - Fy;
		const double Wu = U * U * U * (U * (U * 6 - 15) + 10), Wv = V * V * V * (V * (V * 6 - 15) + 10);
		const double Du = 30 * U * U * (U * (U - 2) + 1), Dv = 30 * V * V * (V * (V - 2) + 1);
		const double A = Hash(Ix, Iy), B = Hash(Ix + 1, Iy), C = Hash(Ix, Iy + 1), D = Hash(Ix + 1, Iy + 1);
		const double K = A - B - C + D;
		Slope = FVector2D(Du * (B - A + K * Wv), Dv * (C - A + K * Wu));
		return A + (B - A) * Wu + (C - A) * Wv + K * Wu * Wv;
	}

	/** Rolling hills, about -1..1. */
	double Hills(double X, double Y, int32 Octaves)
	{
		double Sum = 0, Amp = 0.5;
		FVector2D S;
		for (int32 i = 0; i < Octaves; ++i)
		{
			Sum += Amp * (Noise(X, Y, S) * 2 - 1);
			const double Tx = 1.6 * X + 1.2 * Y;
			Y = -1.2 * X + 1.6 * Y + 17.3;
			X = Tx + 5.1;
			Amp *= 0.5;
		}
		return Sum;
	}

	/** Alpine peaks, about 0..0.8. Each layer of ridges only grows on the ridges of the layer before it,
	 *  so summits get craggy while valleys stay smooth, much like ice left the real Alps. */
	double Peaks(double X, double Y)
	{
		FVector2D Unused;
		const double Wx = Noise(X * 1.7 + 9.1, Y * 1.7, Unused) - 0.5, Wy = Noise(X * 1.7, Y * 1.7 + 4.7, Unused) - 0.5;
		X += Wx * 0.35;
		Y += Wy * 0.35;
		double Sum = 0, Amp = 0.5, Weight = 1;
		for (int32 i = 0; i < 9; ++i)
		{
			const double R = Noise(X, Y, Unused) * 2 - 1;
			double Ridge = FMath::Max(0.0, 1 - FMath::Sqrt(R * R + 0.0008));
			Ridge *= Ridge * Weight;
			Weight = FMath::Clamp(Ridge * 1.9, 0.0, 1.0);
			Sum += Amp * Ridge;
			Amp *= 0.5;
			const double Tx = 1.6 * X + 1.2 * Y;
			Y = -1.2 * X + 1.6 * Y + 31.7;
			X = Tx + 11.9;
		}
		return Sum;
	}

	TArray<FAlpineTrackDef> MakeDefs()
	{
		TArray<FAlpineTrackDef> Defs;

		FAlpineTrackDef& Gs = Defs.AddDefaulted_GetRef();
		Gs.Id = EAlpineTrack::GiantSlalom;
		Gs.Key = "Sonnenhang";
		Gs.Name = LOCTEXT("GsName", "Sonnenhang");
		Gs.Discipline = LOCTEXT("GsDiscipline", "Giant slalom");
		Gs.Blurb = LOCTEXT("GsBlurb", "Wide, sunlit and rhythmic. Learn to carve here.");
		Gs.Length = 95000;
		Gs.PisteHalfWidth = 1700;
		Gs.NetOffset = 800;
		Gs.Slope = { {0, 20}, {0.15, 17}, {0.35, 21}, {0.55, 14}, {0.75, 19}, {0.93, 13}, {1, 9} };
		Gs.Meanders = { {1700, 52000, 0.6}, {500, 23000, 2.0} };
		Gs.GateSpacing = 2600;
		Gs.GateOffset = 200;
		Gs.GateHalfWidth = 300;
		Gs.FirstGateX = 4200;
		Gs.ApproachToFinish = 4000;
		Gs.Seed = 11;
		Gs.ParTime = 52;
		Gs.BronzeScore = 8000; Gs.SilverScore = 13000; Gs.GoldScore = 16500;

		FAlpineTrackDef& Dh = Defs.AddDefaulted_GetRef();
		Dh.Id = EAlpineTrack::Downhill;
		Dh.Key = "Adlerhorst";
		Dh.Name = LOCTEXT("DhName", "Adlerhorst");
		Dh.Discipline = LOCTEXT("DhDiscipline", "Downhill");
		Dh.Blurb = LOCTEXT("DhBlurb", "Last light, three jumps and no reason to brake.");
		Dh.Length = 190000;
		Dh.PisteHalfWidth = 1900;
		Dh.NetOffset = 1000;
		Dh.Slope = { {0, 27}, {0.1, 22}, {0.22, 27}, {0.35, 17}, {0.5, 26}, {0.65, 19}, {0.8, 24}, {0.94, 15}, {1, 8} };
		Dh.Meanders = { {3600, 88000, 0.0}, {1100, 41000, 1.1} };
		Dh.Jumps = { {51000, 130, 1500}, {91000, 150, 1600}, {142000, 170, 1700} };
		Dh.RollHeight = 45;
		Dh.RollLength = 11000;
		Dh.LeftTilt = 0.34;
		Dh.RightTilt = -0.22;
		Dh.GateSpacing = 7200;
		Dh.GateOffset = 380;
		Dh.GateHalfWidth = 450;
		Dh.FirstGateX = 8000;
		Dh.ApproachToFinish = 8000;
		Dh.Seed = 23;
		Dh.Tuning.DragTuck = 0.0021 / 100;
		Dh.Tuning.DragUpright = 0.0044 / 100;
		Dh.Tuning.CarveRadius = 2200;
		Dh.Tuning.CarveDrag = 0.04;
		Dh.Tuning.EdgeResponse = 5.5;
		Dh.Tuning.PushOffSpeed = 700;
		Dh.ParTime = 70;
		Dh.BronzeScore = 7500; Dh.SilverScore = 12000; Dh.GoldScore = 15500;

		FAlpineTrackDef& Sl = Defs.AddDefaulted_GetRef();
		Sl.Id = EAlpineTrack::NightSlalom;
		Sl.Key = "Nachtfalke";
		Sl.Name = LOCTEXT("SlName", "Nachtfalke");
		Sl.Discipline = LOCTEXT("SlDiscipline", "Night slalom");
		Sl.Blurb = LOCTEXT("SlBlurb", "Floodlights, ice and a gate every second.");
		Sl.Length = 52000;
		Sl.PisteHalfWidth = 1400;
		Sl.NetOffset = 700;
		Sl.Slope = { {0, 15}, {0.2, 19}, {0.5, 22}, {0.8, 19}, {1, 9} };
		Sl.Meanders = { {700, 36000, 0.9}, {250, 15000, 0.2} };
		Sl.RollHeight = 18;
		Sl.RollLength = 4200;
		Sl.LeftTilt = 0.2;
		Sl.RightTilt = 0.12;
		Sl.GateSpacing = 1150;
		Sl.GateJitter = 0.10;
		Sl.GateOffset = 85;
		Sl.GateHalfWidth = 220;
		Sl.FirstGateX = 2600;
		Sl.ApproachToFinish = 2600;
		Sl.Seed = 5;
		Sl.Tuning.CarveRadius = 620;
		Sl.Tuning.EdgeResponse = 11;
		Sl.Tuning.CarveDrag = 0.17;
		Sl.Tuning.LowSpeedYawRate = 2.2;
		Sl.Tuning.PushOffSpeed = 450;
		Sl.ParTime = 48;
		Sl.BronzeScore = 9500; Sl.SilverScore = 15500; Sl.GoldScore = 19700;
		return Defs;
	}
}

const TArray<FAlpineTrackDef>& FAlpineTrack::AllDefs()
{
	static const TArray<FAlpineTrackDef> Defs = MakeDefs();
	return Defs;
}

const FAlpineTrackDef& FAlpineTrack::GetDef(EAlpineTrack Id)
{
	return AllDefs()[FMath::Clamp((int32)Id, 0, AllDefs().Num() - 1)];
}

const FAlpineTrack& FAlpineTrack::Get(EAlpineTrack Id)
{
	static const TArray<TUniquePtr<FAlpineTrack>> Tracks = []
	{
		TArray<TUniquePtr<FAlpineTrack>> Built;
		for (const FAlpineTrackDef& Def : AllDefs()) Built.Add(MakeUnique<FAlpineTrack>(Def));
		return Built;
	}();
	return *Tracks[FMath::Clamp((int32)Id, 0, Tracks.Num() - 1)];
}

FAlpineTrack::FAlpineTrack(const FAlpineTrackDef& InDef) : Definition(InDef)
{
	BuildProfile();
	BuildGates();
}

double FAlpineTrack::GradientAt(double X) const
{
	int32 i = 1;
	while (i < ProfileKeys.Num() - 1 && X > ProfileKeys[i].X) ++i;
	const FVector2D &A = ProfileKeys[i - 1], &B = ProfileKeys[i];
	return -FMath::Tan(FMath::DegreesToRadians(FMath::Lerp(A.Y, B.Y, Smooth(A.X, B.X, X))));
}

void FAlpineTrack::BuildProfile()
{
	const double L = Definition.Length;
	// Mountain above the start, a small level start platform, the race hill, the finish stadium, then on down to the valley.
	ProfileKeys = { {ProfileStart, 0}, {-60000, 17}, {-4500, 22}, {-1600, 2}, {-150, 2}, {500, Definition.Slope[0].Y} };
	for (const FVector2D& K : Definition.Slope)
		if (K.X * L > 1000) ProfileKeys.Add({ K.X * L, K.Y });
	ProfileKeys.Append({ {L + 5500, 0.8}, {L + RunoutLength, 0.8}, {L + 24000, 12}, {L + 65000, 9}, {L + 110000, 0} });

	const int32 Count = FMath::CeilToInt32((L + 111000 - ProfileStart) / ProfileStep) + 1;
	ProfileHeights.SetNum(Count);
	ProfileGradients.SetNum(Count);
	double H = 0;
	for (int32 i = 0; i < Count; ++i)
	{
		const double X = ProfileStart + i * ProfileStep;
		ProfileGradients[i] = GradientAt(X);
		if (i) H += 0.5 * (ProfileGradients[i - 1] + ProfileGradients[i]) * ProfileStep;
		ProfileHeights[i] = H;
	}
	const double AtFinish = BaseHeight(L);
	for (double& V : ProfileHeights) V -= AtFinish; // the finish line is height zero
}

double FAlpineTrack::BaseHeight(double X) const
{
	const double F = FMath::Clamp((X - ProfileStart) / ProfileStep, 0.0, ProfileHeights.Num() - 1.001);
	const int32 i = (int32)F;
	const double T = F - i, T2 = T * T, T3 = T2 * T;
	return (2 * T3 - 3 * T2 + 1) * ProfileHeights[i] + (T3 - 2 * T2 + T) * ProfileStep * ProfileGradients[i]
		+ (3 * T2 - 2 * T3) * ProfileHeights[i + 1] + (T3 - T2) * ProfileStep * ProfileGradients[i + 1];
}

double FAlpineTrack::CenterY(double X) const
{
	double Y = 0;
	for (const FTrackMeander& M : Definition.Meanders) Y += M.Amplitude * FMath::Sin(X * UE_DOUBLE_TWO_PI / M.Wavelength + M.Phase);
	return Y;
}

double FAlpineTrack::CenterYaw(double X) const
{
	double D = 0;
	for (const FTrackMeander& M : Definition.Meanders)
	{
		const double K = UE_DOUBLE_TWO_PI / M.Wavelength;
		D += M.Amplitude * K * FMath::Cos(X * K + M.Phase);
	}
	return FMath::Atan(D);
}

double FAlpineTrack::Lateral(double X, double Y) const
{
	// Drop a perpendicular onto the line's tangent, then measure from that point.
	const double Yaw = CenterYaw(X), Dy = Y - CenterY(X);
	const double Foot = X + Dy * FMath::Sin(Yaw) * FMath::Cos(Yaw);
	const double FootYaw = CenterYaw(Foot);
	return -(X - Foot) * FMath::Sin(FootYaw) + (Y - CenterY(Foot)) * FMath::Cos(FootYaw);
}

FVector2D FAlpineTrack::PointAt(double X, double LateralOffset) const
{
	const double Yaw = CenterYaw(X);
	return FVector2D(X - FMath::Sin(Yaw) * LateralOffset, CenterY(X) + FMath::Cos(Yaw) * LateralOffset);
}

FVector FAlpineTrack::OnSnow(const FVector2D& XY, double Lift) const
{
	return FVector(XY.X, XY.Y, Height(XY.X, XY.Y) + Lift);
}

double FAlpineTrack::Wildness(double X, double Y) const
{
	const double W = Definition.PisteHalfWidth;
	const double Side = Smooth(W + 100, W + 3200, FMath::Abs(Lateral(X, Y)));
	const double Below = Smooth(Definition.Length + RunoutLength, Definition.Length + RunoutLength + 6000, X);
	const double Above = Smooth(-2600, -7000, X);
	return FMath::Max3(Side, Below, Above);
}

double FAlpineTrack::Powder(double X, double Y) const
{
	const double W = Definition.PisteHalfWidth;
	const double Ends = FMath::Max(Smooth(Definition.Length + RunoutLength, Definition.Length + RunoutLength + 1500, X), Smooth(-2200, -3000, X));
	return FMath::Max(Smooth(W + 40, W + 350, FMath::Abs(Lateral(X, Y))), Ends);
}

double FAlpineTrack::Height(double X, double Y) const
{
	const FAlpineTrackDef& D = Definition;
	const double Lat = Lateral(X, Y), Dist = FMath::Abs(Lat), W = D.PisteHalfWidth, L = D.Length;
	double H = BaseHeight(X);

	// The race hill: long rolls, jumps, and hardly any unevenness.
	const double InRace = Smooth(1500, 6000, X) * (1 - Smooth(L - 6000, L - 1000, X));
	H += InRace * D.RollHeight * FMath::Sin(X * UE_DOUBLE_TWO_PI / D.RollLength + Lat * 0.0004);
	H += 5.0 * Hills(X / 1400, Y / 1400, 2);
	const double OnHill = 1 - Smooth(W + 600, W + 3500, Dist);
	for (const FTrackJump& J : D.Jumps)
	{
		const double U = (X - J.X) / J.HalfLength;
		if (FMath::Abs(U) < 1) H += OnHill * J.Height * (0.5 + 0.5 * FMath::Cos(UE_DOUBLE_PI * U));
	}

	// Snow pushed up along the piste edge, then open mountainside.
	H += 90 * Smooth(W, W + 450, Dist);
	const double Wild = Wildness(X, Y);
	if (Wild > 0)
	{
		const double Out = FMath::Max(0.0, Dist - W - 400);
		const double Beyond = FMath::Max(Out, X - (L + 25000)); // past the valley the piste line no longer matters
		const double Reach = FMath::Min(Out * Out / (Out + 2500), 70000.0) * (1 - Smooth(L + 30000, L + 160000, X));
		H += Reach * (Lat < 0 ? D.LeftTilt : D.RightTilt);
		const double Seed = D.Seed * 13.7;
		const double Detail = Wild * (1 - Smooth(28000, 41000, Out)); // smooth where the coarse mountain mesh takes over
		H += Detail * (260 * Hills(X / 3600 + Seed, Y / 3600, 4) + 55 * Hills(X / 700, Y / 700 + Seed, 3));
		H += Smooth(3000, 40000, Beyond) * 4200 * Hills(X / 26000, Y / 26000 + Seed, 5);

		// The range all around.
		const double Away = FMath::Max3(Dist, X - (L + 45000), -X - 20000);
		const double Range = Smooth(60000, 700000, Away);
		if (Range > 0) H += Range * PeakHeight * Peaks(X / PeakSpacing + Seed, Y / PeakSpacing - Seed);
	}
	return H;
}

double FAlpineTrack::ForestDensity(double X, double Y) const
{
	const double Lat = Lateral(X, Y), Dist = FMath::Abs(Lat), L = Definition.Length;
	const double Far = FMath::Max(Smooth(L + 26000, L + 42000, X), Smooth(32000, 45000, Dist)); // the clearings end with the ski area
	double Density = FMath::Max(Far, Smooth(NetLateral() + 250, NetLateral() + 900, Dist));
	if (Density <= 0) return 0;
	if (X > L - 2500 && X < L + RunoutLength + 2500) Density *= Smooth(NetLateral() + 5200, NetLateral() + 6500, Dist);
	if (X < 800 && X > -5000) Density *= Smooth(2600, 4200, Dist);
	Density *= FMath::Max(Far, Smooth(500, 900, FMath::Abs(Lat - LiftLateral())));
	Density *= 1 - Smooth(42000, 60000, Height(X, Y)); // tree line
	if (Density <= 0) return 0;
	const double Glades = Smooth(-0.28, 0.12, Hills(X / 9500 + Definition.Seed, Y / 9500, 3)), Wide = Smooth(-0.30, 0.02, Hills(X / 42000 + Definition.Seed, Y / 42000, 5));
	Density *= FMath::Lerp(0.12 + 0.88 * Glades, 0.10 + 0.90 * Wide, Far);
	return Density * Smooth(0.66, 0.80, Normal(X, Y).Z);
}

void FAlpineTrack::BuildGates()
{
	const FAlpineTrackDef& D = Definition;
	FRandomStream Rand(D.Seed);
	int32 Side = Rand.RandRange(0, 1) ? 1 : -1;
	bool bRed = true;
	for (double X = D.FirstGateX; X < D.Length - D.ApproachToFinish; X += D.GateSpacing * (1 + D.GateJitter * Rand.FRandRange(-1.f, 1.f)))
	{
		FAlpineGate& G = GateList.AddDefaulted_GetRef();
		const double Yaw = CenterYaw(X);
		G.X = X;
		G.Side = Side;
		G.bRed = bRed;
		G.HalfWidth = D.GateHalfWidth;
		G.Lateral = Side * (D.GateOffset * Rand.FRandRange(0.75f, 1.2f) + G.HalfWidth);
		G.Center = PointAt(X, G.Lateral);
		G.Forward = FVector2D(FMath::Cos(Yaw), FMath::Sin(Yaw));
		Side = -Side;
		bRed = !bRed;
	}
}

#undef LOCTEXT_NAMESPACE
