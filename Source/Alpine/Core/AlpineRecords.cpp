#include "Core/AlpineRecords.h"
#include "Algo/BinarySearch.h"

void FGhostRun::Record(double Time, const FSkiState& State)
{
	if (Samples.Num() && Time - Samples.Last().Time < SampleInterval - 1e-4) return;
	FGhostSample& S = Samples.AddDefaulted_GetRef();
	S.Time = Time;
	S.Pos = FVector3f(State.Pos);
	S.Yaw = State.Yaw;
	S.Edge = State.Edge;
	S.Tuck = State.Tuck;
	S.Lean = State.LateralAccel;
	S.bAirborne = State.bAirborne;
}

bool FGhostRun::Sample(double Time, FGhostSample& Out) const
{
	if (!Samples.Num()) return false;
	const int32 Next = Algo::UpperBoundBy(Samples, (float)Time, &FGhostSample::Time);
	if (Next == 0) { Out = Samples[0]; return true; }
	if (Next == Samples.Num()) { Out = Samples.Last(); return true; }

	const FGhostSample &A = Samples[Next - 1], &B = Samples[Next];
	const float T = (Time - A.Time) / FMath::Max(B.Time - A.Time, UE_SMALL_NUMBER);
	Out.Time = Time;
	Out.Pos = FMath::Lerp(A.Pos, B.Pos, T);
	Out.Yaw = FMath::UnwindRadians(A.Yaw + FMath::FindDeltaAngleRadians(A.Yaw, B.Yaw) * T);
	Out.Edge = FMath::Lerp(A.Edge, B.Edge, T);
	Out.Tuck = FMath::Lerp(A.Tuck, B.Tuck, T);
	Out.Lean = FMath::Lerp(A.Lean, B.Lean, T);
	Out.bAirborne = A.bAirborne;
	return true;
}

bool UAlpineSaveGame::SubmitRun(FName TrackKey, int32 Score, double Time, const TArray<int32>& GateScores, const FGhostRun& Ghost)
{
	FTrackRecord& R = Records.FindOrAdd(TrackKey);
	const bool bFirst = R.Runs++ == 0;
	if (bFirst || Time < R.BestTime) R.BestTime = Time;
	if (!bFirst && Score <= R.BestScore) return false;
	R.BestScore = Score;
	R.GateScores = GateScores;
	R.Ghost = Ghost;
	return true;
}
