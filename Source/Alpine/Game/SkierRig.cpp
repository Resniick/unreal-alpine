#include "Game/SkierRig.h"
#include "Alpine.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Game/AlpineAssets.h"

namespace
{
	// The mannequin is modelled facing +Y; everything here works with +X forward.
	const FTransform MeshToRig(FQuat(FVector::ZAxisVector, -UE_DOUBLE_HALF_PI));

	FQuat Pitch(double Deg) { return FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Deg)); } // + bows forward
	FQuat LeanBy(double Rad) { return FQuat(FVector::XAxisVector, -Rad); }                       // + leans right
	FQuat Turn(double Rad) { return FQuat(FVector::ZAxisVector, Rad); }                          // + turns right

	FQuat Facing(const FVector& Dir, const FVector& Hint) { return FRotationMatrix::MakeFromXZ(Dir, Hint).ToQuat(); }

	/** Rotation that carries one direction-and-hint pair onto another. */
	FQuat Carry(const FVector& FromDir, const FVector& FromHint, const FVector& ToDir, const FVector& ToHint)
	{
		return Facing(ToDir, ToHint) * Facing(FromDir, FromHint).Inverse();
	}

	/** Middle joint of a two-bone limb. End is pulled in when out of reach. */
	FVector SolveJoint(const FVector& Root, FVector& End, double Upper, double Lower, const FVector& Pole)
	{
		FVector Dir = End - Root;
		const double Reach = FMath::Clamp(Dir.Size(), FMath::Abs(Upper - Lower) + 1.0, (Upper + Lower) * 0.998);
		Dir = Dir.GetSafeNormal(UE_SMALL_NUMBER, -FVector::UpVector);
		End = Root + Dir * Reach;
		const double Along = (Upper * Upper - Lower * Lower + Reach * Reach) / (2 * Reach);
		const double Out = FMath::Sqrt(FMath::Max(0.0, Upper * Upper - Along * Along));
		return Root + Dir * Along + (Pole - Dir * (Pole | Dir)).GetSafeNormal() * Out;
	}

	double Follow(double Current, double Target, double Rate, double Dt) { return FMath::Lerp(Current, Target, 1.0 - FMath::Exp(-Rate * Dt)); }
}

USkierRig::USkierRig()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UStaticMeshComponent* USkierRig::AddPart(const TCHAR* Mesh, UMaterialInterface* Override)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(GetOwner());
	Part->SetStaticMesh(LoadAlpine<UStaticMesh>(Mesh));
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetupAttachment(this);
	if (Override)
	{
		for (int32 i = 0; i < Part->GetNumMaterials(); ++i) Part->SetMaterial(i, Override);
		Part->SetCastShadow(false);
	}
	Part->RegisterComponent();
	return Part;
}

int32 USkierRig::Bone(const TCHAR* Name) const
{
	const int32* Index = BoneIndex.Find(Name);
	return Index ? *Index : INDEX_NONE;
}

void USkierRig::Build(UMaterialInterface* GhostMaterial)
{
	Body = NewObject<UPoseableMeshComponent>(GetOwner());
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	Body->SetSkinnedAssetAndUpdate(Mesh);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetupAttachment(this);
	Body->SetRelativeTransform(MeshToRig);
	Body->SetBoundsScale(3.f);
	UMaterialInterface* Suit = GhostMaterial ? GhostMaterial : LoadAlpine<UMaterialInterface>(TEXT("Materials/M_RaceSuit"));
	for (int32 i = 0; i < Body->GetNumMaterials(); ++i) Body->SetMaterial(i, Suit);
	if (GhostMaterial) Body->SetCastShadow(false);
	Body->RegisterComponent();

	for (int32 Side = 0; Side < 2; ++Side)
	{
		Skis.Add(AddPart(TEXT("Meshes/SM_Ski"), GhostMaterial));
		Boots.Add(AddPart(TEXT("Meshes/SM_Boot"), GhostMaterial));
		Poles.Add(AddPart(TEXT("Meshes/SM_SkiPole"), GhostMaterial));
	}
	Helmet = AddPart(TEXT("Meshes/SM_Helmet"), GhostMaterial);

	if (!Mesh) { UE_LOG(LogAlpine, Error, TEXT("The skier's body is missing. Close the editor and run Tools\\build.ps1, which copies it from the engine.")); return; }
	const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
	const TArray<FTransform>& Local = Skeleton.GetRefBonePose();
	Reference.SetNum(Local.Num());
	Parents.SetNum(Local.Num());
	for (int32 i = 0; i < Local.Num(); ++i)
	{
		Parents[i] = Skeleton.GetParentIndex(i);
		Reference[i] = Parents[i] == INDEX_NONE ? Local[i] * MeshToRig : Local[i] * Reference[Parents[i]];
		BoneIndex.Add(Skeleton.GetBoneName(i), i);
	}
}

void USkierRig::SetPose(const FSkierPose& Pose, double Dt)
{
	const double LeanTarget = FMath::Clamp(FMath::Atan2(Pose.LateralAccel, 981.0) * 0.92, -1.08, 1.08) * (Pose.bAirborne ? 0.15 : 1.0);
	if (FMath::Abs(Pose.Edge) > 0.1) SkidSide = FMath::Sign(Pose.Edge);
	const double K = bSnap ? 1000.0 : 1.0;
	Lean = Follow(Lean, LeanTarget, 11 * K, Dt);
	Turn = Follow(Turn, Pose.Edge, 12 * K, Dt);
	Tuck = Follow(Tuck, Pose.Tuck, 7 * K, Dt);
	Skid = Follow(Skid, Pose.Brake * SkidSide, 9 * K, Dt);
	Air = Follow(Air, Pose.bAirborne ? 1.0 : 0.0, 6 * K, Dt);
	Fall = Follow(Fall, Pose.Fall, 7 * K, Dt);
	SmoothNormal = FMath::Lerp(SmoothNormal, Pose.bAirborne ? FMath::Lerp(Pose.Normal, FVector::UpVector, 0.25) : Pose.Normal, 1 - FMath::Exp(-(Pose.bAirborne ? 3 : 18) * K * Dt)).GetSafeNormal();

	// Legs are a damped spring.
	CrouchVelocity += (-90.0 * Crouch - 13.0 * CrouchVelocity) * FMath::Min(Dt, 0.03);
	Crouch = FMath::Clamp(Crouch + CrouchVelocity * FMath::Min(Dt, 0.03), -0.25, 1.0);
	if (bSnap) { Crouch = CrouchVelocity = 0; }
	bSnap = false;
	Clock += Dt;

	const FVector Flat(FMath::Cos(Pose.Yaw), FMath::Sin(Pose.Yaw), 0);
	SetWorldLocationAndRotation(Pose.Pos, FRotationMatrix::MakeFromZX(SmoothNormal, Flat).ToQuat());
	if (Reference.Num()) SolveBody(Pose, Clock);
}

void USkierRig::SolveBody(const FSkierPose& Pose, double Time)
{
	const double AbsLean = FMath::Abs(FMath::Sin(Lean));
	const double Incline = FMath::Lerp(Lean, 1.35 * SkidSide, Fall);
	const double Speed01 = FMath::Clamp(Pose.Speed / 3000.0, 0.0, 1.0);
	// Chatter from the snow, felt more the faster it gets.
	const double Shake = (FMath::Sin(Time * 47.0) + 0.6 * FMath::Sin(Time * 71.0 + 1.3)) * Speed01 * (1 - Air) * 0.35;

	TArray<FQuat> Delta;      // rotation of each bone away from the bind pose
	TArray<FVector> At;
	TArray<bool> Set;
	Delta.Init(FQuat::Identity, Reference.Num());
	At.SetNumZeroed(Reference.Num());
	Set.Init(false, Reference.Num());

	const auto Ref = [&](int32 B) { return Reference[B].GetLocation(); };
	const auto Place = [&](int32 B, const FQuat& D, const FVector& P) { if (B != INDEX_NONE) { Delta[B] = D; At[B] = P; Set[B] = true; } };
	/** Hangs a bone on its already placed parent. */
	const auto Hang = [&](int32 B, const FQuat& D)
	{
		const int32 P = Parents[B];
		Place(B, D, At[P] + Delta[P].RotateVector(Ref(B) - Ref(P)));
	};

	// ---- skis and boots
	const double SkiYaw = Skid * 0.95;
	const FQuat SkiTilt = LeanBy(FMath::Clamp(Incline * 1.04 + Skid * 0.32, -1.2, 1.2));
	const FQuat SkiTurn = ::Turn(SkiYaw);
	const FQuat SkiQ = SkiTurn * SkiTilt * Pitch(-6.0 * Air);
	FVector Ankle[2];
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const double S = Side ? 1.0 : -1.0; // 0 left, 1 right
		const double Stance = FMath::Lerp(15.0, 13.0, Tuck) * FMath::Lerp(1.0, 1.30, AbsLean);
		const FVector Sole = SkiTurn.RotateVector(FVector(S * 9.0 * FMath::Sin(Lean), S * Stance, 0))
			+ FVector(0, 0, 3.4 * FMath::Abs(FMath::Sin(Incline * 1.04 + Skid * 0.32)) + Air * 1.0);
		const FQuat ThisSki = SkiQ * ::Turn(S * -0.012);
		Skis[Side]->SetRelativeLocationAndRotation(Sole, ThisSki);
		const FVector BootAt = Sole + ThisSki.RotateVector(FVector(0, 0, 3.7));
		Boots[Side]->SetRelativeLocationAndRotation(BootAt, ThisSki);
		Ankle[Side] = BootAt + ThisSki.RotateVector(FVector(-4.5, 0, 10.5));
		SkiWorld[Side] = GetComponentTransform().TransformPosition(Sole);
	}

	// ---- hips and spine
	const int32 Pelvis = Bone(TEXT("pelvis"));
	const double HipHeight = FMath::Lerp(77.0, 55.0, Tuck) - Crouch * 24.0 - AbsLean * 7.0 - Air * 6.0 - FMath::Abs(Skid) * 7.0 + Shake;
	const FVector Hips = LeanBy(Incline * 0.97 + Skid * 0.10).RotateVector(FVector(-9.0 - 15.0 * Tuck - 6.0 * Crouch, 0, HipHeight));
	const double BodyYaw = SkiYaw * 0.35 - Turn * 0.10;
	const FQuat HipQ = LeanBy(Incline * 0.72) * ::Turn(SkiYaw * 0.6 - Turn * 0.05) * Pitch(FMath::Lerp(24.0, 52.0, Tuck) + 14 * Crouch);
	const FQuat ChestQ = LeanBy(Incline * 0.40) * ::Turn(BodyYaw) * Pitch(FMath::Lerp(46.0, 86.0, Tuck) + 16 * Crouch - 8 * Air);
	const FQuat HeadQ = LeanBy(Incline * 0.22) * ::Turn(BodyYaw * 0.5 + Turn * 0.22) * Pitch(FMath::Lerp(6.0, 17.0, Tuck));
	Place(0, FQuat::Identity, FVector::ZeroVector);
	Place(Pelvis, HipQ, Hips);
	const TCHAR* Spine[] = { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05") };
	for (int32 i = 0; i < 5; ++i) Hang(Bone(Spine[i]), FQuat::Slerp(HipQ, ChestQ, (i + 1) / 5.0));
	Hang(Bone(TEXT("neck_01")), FQuat::Slerp(ChestQ, HeadQ, 0.35));
	Hang(Bone(TEXT("neck_02")), FQuat::Slerp(ChestQ, HeadQ, 0.7));
	const int32 Head = Bone(TEXT("head"));
	Hang(Head, HeadQ);
	const FVector Skull = At[Head] + HeadQ.RotateVector(FVector(2.0, 0, 8.0));
	Helmet->SetRelativeLocationAndRotation(Skull, HeadQ);
	Helmet->SetRelativeScale3D(FVector(1.10));
	HeadWorld = GetComponentTransform().TransformPosition(Skull);

	// ---- legs
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TCHAR* Suffix = Side ? TEXT("_r") : TEXT("_l");
		const double S = Side ? 1.0 : -1.0;
		const int32 Thigh = Bone(*(FString("thigh") + Suffix)), Calf = Bone(*(FString("calf") + Suffix)), Foot = Bone(*(FString("foot") + Suffix));
		Hang(Thigh, HipQ);
		const double Upper = FVector::Dist(Ref(Thigh), Ref(Calf)), Lower = FVector::Dist(Ref(Calf), Ref(Foot));
		const FVector KneePole = (SkiQ.RotateVector(FVector(1, 0, 0)) + LeanBy(Incline).RotateVector(FVector(0, S * 0.10, 0))).GetSafeNormal();
		FVector End = Ankle[Side];
		const FVector Knee = SolveJoint(At[Thigh], End, Upper, Lower, KneePole);
		const FVector Ahead = FVector::XAxisVector;
		Place(Thigh, Carry(Ref(Calf) - Ref(Thigh), Ahead, Knee - At[Thigh], KneePole), At[Thigh]);
		Place(Calf, Carry(Ref(Foot) - Ref(Calf), Ahead, End - Knee, KneePole), Knee);
		Place(Foot, SkiQ, End);
	}

	// ---- arms and poles
	const FQuat ArmQ = LeanBy(Incline * 0.45) * ::Turn(BodyYaw);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const TCHAR* Suffix = Side ? TEXT("_r") : TEXT("_l");
		const double S = Side ? 1.0 : -1.0;
		const int32 Clavicle = Bone(*(FString("clavicle") + Suffix)), Upperarm = Bone(*(FString("upperarm") + Suffix));
		const int32 Lowerarm = Bone(*(FString("lowerarm") + Suffix)), Hand = Bone(*(FString("hand") + Suffix));
		Hang(Clavicle, ChestQ * ::Turn(S * -0.18 * Tuck));
		Hang(Upperarm, ChestQ);
		const double Swing = FMath::Sin(Time * 2.1 + Side * 2.4) * (1 - Tuck) * 1.5;
		FVector Reach = FMath::Lerp(FVector(33, S * 19, -31), FVector(43, S * -9.5, -13), Tuck);
		Reach += FVector(5 * S * Turn, S * 14 * Air, 9 * S * Turn * -1 + 16 * Air + Swing + Shake) * (1 - 0.7 * Tuck);
		Reach = FMath::Lerp(Reach, FVector(10, S * 42, 22), Fall);
		FVector End = At[Upperarm] + ArmQ.RotateVector(Reach);
		const FVector ElbowPole = ArmQ.RotateVector(FMath::Lerp(FVector(-0.45, S * 0.75, -0.5), FVector(-0.2, S * 0.55, -0.8), Tuck).GetSafeNormal());
		const double Upper = FVector::Dist(Ref(Upperarm), Ref(Lowerarm)), Lower = FVector::Dist(Ref(Lowerarm), Ref(Hand));
		const FVector Elbow = SolveJoint(At[Upperarm], End, Upper, Lower, ElbowPole);
		const FVector Back = -FVector::XAxisVector;
		Place(Upperarm, Carry(Ref(Lowerarm) - Ref(Upperarm), Back, Elbow - At[Upperarm], ElbowPole), At[Upperarm]);
		const FQuat ForearmQ = Carry(Ref(Hand) - Ref(Lowerarm), Back, End - Elbow, ElbowPole);
		Place(Lowerarm, ForearmQ, Elbow);
		Place(Hand, ForearmQ, End);

		// Fingers close around the grip, hinged along the line of the knuckles.
		const int32 Index1 = Bone(*(FString("index_01") + Suffix)), Pinky1 = Bone(*(FString("pinky_01") + Suffix)), Middle1 = Bone(*(FString("middle_01") + Suffix));
		const FVector Knuckles = (Ref(Pinky1) - Ref(Index1)).GetSafeNormal();
		const FVector FingerDir = (Ref(Bone(*(FString("middle_02") + Suffix))) - Ref(Middle1)).GetSafeNormal();
		const FVector Palm = FVector(0, -S, -0.4).GetSafeNormal(); // towards the thigh in the bind pose
		const double Sign = (FQuat(Knuckles, 0.5).RotateVector(FingerDir) | Palm) > (FQuat(Knuckles, -0.5).RotateVector(FingerDir) | Palm) ? 1.0 : -1.0;
		for (const TCHAR* Finger : { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") })
			for (int32 Joint = 1; Joint <= 3; ++Joint)
				Hang(Bone(*FString::Printf(TEXT("%s_0%d%s"), Finger, Joint, Suffix)), ForearmQ * FQuat(Knuckles, Sign * Joint * 1.15));

		const FVector Fist = End + ForearmQ.RotateVector(FingerDir * 7.5 + Palm * 3.0);
		const FQuat PoleQ = ArmQ * LeanBy(S * -0.10) * Pitch(FMath::Lerp(36.0, 80.0, Tuck) + 14 * Air);
		Poles[Side]->SetRelativeLocationAndRotation(Fist, PoleQ);
	}

	// ---- everything else follows its parent; then back to parent-relative transforms for skinning
	TArray<FTransform> Posed;
	Posed.SetNum(Reference.Num());
	const FTransform RigToMesh = MeshToRig.Inverse();
	for (int32 i = 0; i < Reference.Num(); ++i)
	{
		if (!Set[i]) Hang(i, Delta[Parents[i]]);
		Posed[i] = FTransform(Delta[i] * Reference[i].GetRotation(), At[i], Reference[i].GetScale3D());
		Body->BoneSpaceTransforms[i] = Parents[i] == INDEX_NONE ? Posed[i] * RigToMesh : Posed[i].GetRelativeTransform(Posed[Parents[i]]);
	}
	Body->MarkRefreshTransformDirty();
}
