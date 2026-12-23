#include "Core/SkiSim.h"

FVector ISkiSlope::Normal(double X, double Y) const
{
	constexpr double E = 25.0;
	const double Dx = (Height(X + E, Y) - Height(X - E, Y)) / (2 * E);
	const double Dy = (Height(X, Y + E) - Height(X, Y - E)) / (2 * E);
	return FVector(-Dx, -Dy, 1.0).GetSafeNormal();
}

namespace
{
	/** Legs can press the skis down onto ground that falls away a little faster than gravity (cm/s^2). */
	constexpr double LegExtensionAccel = 400.0;

	double Approach(double Current, double Target, double Rate, double Dt)
	{
		return Current + (Target - Current) * (1.0 - FMath::Exp(-Rate * Dt));
	}

	double YawRate(const FSkiState& S, const FSkiTuning& T, double Speed)
	{
		const double Carve = FMath::Min(Speed / T.CarveRadius, T.MaxCarveAccel / FMath::Max(Speed, 1.0));
		const double Pivot = T.LowSpeedYawRate * FMath::Clamp(1.0 - Speed / 800.0, 0.0, 1.0);
		double Rate = (Carve + Pivot) * FMath::Lerp(1.0, T.TuckSteerScale, S.Tuck) * (1.0 + 0.9 * S.Brake);
		if (S.bAirborne) Rate *= T.AirSteerScale;
		return S.Edge * Rate;
	}

	void StepAir(FSkiState& S, const FSkiTuning& T, const ISkiSlope& Slope, double Dt)
	{
		S.AirTime += Dt;
		S.Slip = 0.0;
		S.LateralAccel = 0.0;
		S.Vel.Z -= T.Gravity * Dt;
		S.Vel -= S.Vel * (FMath::Lerp(T.DragUpright, T.DragTuck, S.Tuck) * S.Vel.Size() * Dt);
		S.Pos += S.Vel * Dt;

		const double Ground = Slope.Height(S.Pos.X, S.Pos.Y);
		if (S.Pos.Z > Ground) return;

		const FVector N = Slope.Normal(S.Pos.X, S.Pos.Y);
		const double Into = S.Vel | N;
		S.Pos.Z = Ground;
		S.Vel -= N * Into;
		S.LandingImpact = FMath::Max(0.0, -Into);
		S.Vel *= 1.0 - FMath::Clamp((S.LandingImpact - 400.0) / 3000.0, 0.0, 0.3); // a heavy landing scrubs speed
		S.bAirborne = false;
		S.AirTime = 0.0;
	}

	void StepSnow(FSkiState& S, const FSkiTuning& T, const ISkiSlope& Slope, double Dt)
	{
		const FVector N = Slope.Normal(S.Pos.X, S.Pos.Y);
		const FVector Flat(FMath::Cos(S.Yaw), FMath::Sin(S.Yaw), 0.0);
		const FVector Forward = (Flat - N * (Flat | N)).GetSafeNormal();
		const FVector Right = N ^ Forward;

		// Gravity along the slope.
		S.Vel -= N * (S.Vel | N);
		S.Vel += (FVector(0, 0, -T.Gravity) + N * (T.Gravity * N.Z)) * Dt;

		// The edges cancel sideways motion as long as the grip lasts. That is what makes a ski turn.
		const double Along = S.Vel | Forward;
		const double Sideways = S.Vel | Right;
		const double Grip = T.MaxGripAccel * FMath::Lerp(1.0, T.SkidGripScale, S.Brake) * Dt;
		const double Correction = FMath::Clamp(-Sideways, -Grip, Grip);
		S.LateralAccel = Correction / Dt;
		S.Vel = Forward * Along + Right * (Sideways + Correction);

		// Everything that slows the skier down.
		const double Speed = S.Vel.Size();
		const double Powder = Slope.Powder(S.Pos.X, S.Pos.Y);
		const double Decel = T.Gravity * N.Z * (T.Friction + T.PowderFriction * Powder)
			+ FMath::Lerp(T.DragUpright, T.DragTuck, S.Tuck) * Speed * Speed
			+ T.CarveDrag * FMath::Abs(S.LateralAccel)
			+ T.BrakeDecel * S.Brake;
		if (Speed > UE_SMALL_NUMBER) S.Vel *= FMath::Max(0.0, 1.0 - Decel * Dt / Speed);
		S.Slip = FMath::Abs(Sideways + Correction) + S.Brake * Speed * 0.5;

		const FVector Next = S.Pos + S.Vel * Dt;
		const double Ground = Slope.Height(Next.X, Next.Y);
		const double FreeFall = Next.Z - 0.5 * (T.Gravity + LegExtensionAccel) * Dt * Dt;
		if (FreeFall > Ground)
		{
			S.Pos = Next;
			S.bAirborne = true;
			S.AirTime = 0.0;
			return;
		}
		S.Pos = FVector(Next.X, Next.Y, Ground);
		const FVector NextN = Slope.Normal(Next.X, Next.Y);
		S.Vel -= NextN * (S.Vel | NextN);
	}
}

void SkiSim::Step(FSkiState& S, const FSkiInput& Input, const FSkiTuning& T, const ISkiSlope& Slope, double Dt)
{
	S.LandingImpact = 0.0;
	S.Edge = Approach(S.Edge, FMath::Clamp(Input.Steer, -1.0, 1.0), T.EdgeResponse, Dt);
	S.Tuck = Approach(S.Tuck, FMath::Clamp(Input.Tuck, 0.0, 1.0), 5.0, Dt);
	S.Brake = Approach(S.Brake, FMath::Clamp(Input.Brake, 0.0, 1.0), 9.0, Dt);
	S.Yaw = FMath::UnwindRadians(S.Yaw + YawRate(S, T, S.Vel.Size()) * Dt);

	if (S.bAirborne) StepAir(S, T, Slope, Dt);
	else StepSnow(S, T, Slope, Dt);
}

void FSkiStepper::Advance(double DeltaSeconds, TFunctionRef<void()> StepFn)
{
	// A long hitch slows the game down for a moment instead of teleporting the skier.
	constexpr double MaxCatchUp = 0.25;
	Accumulator += FMath::Clamp(DeltaSeconds, 0.0, MaxCatchUp);
	while (Accumulator >= SkiSim::FixedStep)
	{
		Accumulator -= SkiSim::FixedStep;
		StepFn();
	}
}
