// Shared mesh-section classifiers, distance helpers & tapered-limb capsule fitter.
#include "Mutable/MurimClothCapsuleSolver.h"

#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Rendering/SkeletalMeshRenderData.h"

namespace MurimClothCapsuleSolver
{
	float ComputePercentile(TArray<float>& Values, float Pct)
	{
		if (Values.IsEmpty())
		{
			return 0.0f;
		}
		Values.Sort();
		const int32 Idx = FMath::Clamp(FMath::RoundToInt((float)(Values.Num() - 1) * Pct), 0, Values.Num() - 1);
		return Values[Idx];
	}

	FName MapBoneToLegRegion(const FName& BName)
	{
		const FString L = BName.ToString().ToLower();
		if (L == TEXT("pelvis") || L.StartsWith(TEXT("spine_01"))) { return FName(TEXT("pelvis")); }
		if (L.StartsWith(TEXT("thigh")) && L.EndsWith(TEXT("_l"))) { return FName(TEXT("thigh_l")); }
		if (L.StartsWith(TEXT("thigh")) && L.EndsWith(TEXT("_r"))) { return FName(TEXT("thigh_r")); }
		if (L.StartsWith(TEXT("calf"))  && L.EndsWith(TEXT("_l"))) { return FName(TEXT("calf_l")); }
		if (L.StartsWith(TEXT("calf"))  && L.EndsWith(TEXT("_r"))) { return FName(TEXT("calf_r")); }
		return NAME_None;
	}

	static FString BuildSectionMaterialKey(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec)
	{
		const TArray<FSkeletalMaterial>& Mats = SkelMesh->GetMaterials();
		FString Key;
		if (Mats.IsValidIndex(Sec.MaterialIndex))
		{
			Key += Mats[Sec.MaterialIndex].MaterialSlotName.ToString().ToLower() + TEXT(" ");
			if (Mats[Sec.MaterialIndex].MaterialInterface)
			{
				Key += Mats[Sec.MaterialIndex].MaterialInterface->GetName().ToLower();
			}
		}
		return Key;
	}

	bool IsInnerLegOrPantsSection(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec, bool bIncludeBoots)
	{
		if (Sec.HasClothingData()) { return false; }
		const FString Key = BuildSectionMaterialKey(SkelMesh, Sec);
		if (bIncludeBoots && (Key.Contains(TEXT("boot")) || Key.Contains(TEXT("feet")))) { return true; }
		if (Key.Contains(TEXT("boot")) || Key.Contains(TEXT("feet")) || Key.Contains(TEXT("glove")) ||
			Key.Contains(TEXT("hand")) || Key.Contains(TEXT("head")) || Key.Contains(TEXT("hood")) ||
			Key.Contains(TEXT("hair")) || Key.Contains(TEXT("beard")) || Key.Contains(TEXT("eye")) ||
			Key.Contains(TEXT("brow")) || Key.Contains(TEXT("torso")) || Key.Contains(TEXT("cloth")) ||
			Key.Contains(TEXT("skirt")))
		{
			return false;
		}
		return Key.Contains(TEXT("body")) || Key.Contains(TEXT("skin")) || Key.Contains(TEXT("legs")) ||
			   Key.Contains(TEXT("pant")) || Key.Contains(TEXT("trouser")) || Key.Contains(TEXT("male_mh"));
	}

	bool IsTorsoRigidSection(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec)
	{
		if (Sec.HasClothingData()) { return false; }
		const FString Key = BuildSectionMaterialKey(SkelMesh, Sec);
		if (Key.Contains(TEXT("cloth")) || Key.Contains(TEXT("skirt")) ||
			Key.Contains(TEXT("legs")) || Key.Contains(TEXT("pant")) || Key.Contains(TEXT("trouser")) ||
			Key.Contains(TEXT("body")) || Key.Contains(TEXT("skin")) ||
			Key.Contains(TEXT("head")) || Key.Contains(TEXT("hood")) ||
			Key.Contains(TEXT("boot")) || Key.Contains(TEXT("feet")) || Key.Contains(TEXT("shoe")) ||
			Key.Contains(TEXT("hand")) || Key.Contains(TEXT("glove")) ||
			Key.Contains(TEXT("hair")) || Key.Contains(TEXT("beard")) || Key.Contains(TEXT("mustache")) ||
			Key.Contains(TEXT("eye")) || Key.Contains(TEXT("teeth")) || Key.Contains(TEXT("lash")) || Key.Contains(TEXT("brow")))
		{
			return false;
		}
		return Key.Contains(TEXT("torso")) || Key.Contains(TEXT("tunic")) || Key.Contains(TEXT("robe")) ||
			   Key.Contains(TEXT("shirt")) || Key.Contains(TEXT("chest")) || Key.Contains(TEXT("armor")) ||
			   Key.Contains(TEXT("coat")) || Key.Contains(TEXT("jacket")) || Key.Contains(TEXT("vest")) ||
			   Key.Contains(TEXT("cloak")) || Key.Contains(TEXT("sash"));
	}

	bool IsPantsSection(const USkeletalMesh* SkelMesh, const FSkelMeshRenderSection& Sec)
	{
		if (Sec.HasClothingData()) { return false; }
		const FString Key = BuildSectionMaterialKey(SkelMesh, Sec);
		return Key.Contains(TEXT("legs")) || Key.Contains(TEXT("pant")) || Key.Contains(TEXT("trouser"));
	}

	double DistPointToSegment3D(const FVector& P, const FVector& A, const FVector& B)
	{
		const FVector AB = B - A;
		const double LenSq = AB.SizeSquared();
		const double T = (LenSq > 1e-6) ? FMath::Clamp(FVector::DotProduct(P - A, AB) / LenSq, 0.0, 1.0) : 0.0;
		return FVector::Dist(P, A + AB * T);
	}

	void BuildRefComponentTransforms(const FReferenceSkeleton& RefSkel, TArray<FTransform>& OutRefCompTM)
	{
		const int32 NumBones = RefSkel.GetNum();
		const TArray<FTransform>& LocalPose = RefSkel.GetRefBonePose();
		OutRefCompTM.SetNum(NumBones);
		for (int32 b = 0; b < NumBones; ++b)
		{
			const int32 P = RefSkel.GetParentIndex(b);
			OutRefCompTM[b] = (P == INDEX_NONE) ? LocalPose[b] : (LocalPose[b] * OutRefCompTM[P]);
		}
	}

	USkeletalBodySetup* GetOrAddBodySetup(UPhysicsAsset* PA, const FName& BoneName, bool bEnableCollisionResponse)
	{
		for (USkeletalBodySetup* BS : PA->SkeletalBodySetups)
		{
			if (BS && BS->BoneName == BoneName) { return BS; }
		}
		USkeletalBodySetup* NewBS = NewObject<USkeletalBodySetup>(PA);
		NewBS->BoneName = BoneName;
		if (bEnableCollisionResponse)
		{
			NewBS->CollisionReponse = EBodyCollisionResponse::BodyCollision_Enabled;
		}
		else
		{
			NewBS->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		}
		PA->SkeletalBodySetups.Add(NewBS);
		return NewBS;
	}

	FPendingTaperedLimb ComputeTaperedLimbSpec(
		const TArray<FTransform>& RefCompTM,
		const TMap<FName, TArray<FVector>>& RegionVerts,
		const TMap<FName, int32>& RegionPantsCount,
		float CollisionThicknessCm,
		const FName& BoneName, int32 BoneIdx, int32 ChildIdx,
		double TipT0, double TipT1,
		double TopSliceT0, double TopSliceT1,
		double BotSliceT0, double BotSliceT1,
		float TopBarePct, float TopPantsPct, float TopFloorPantsPct,
		float BotBarePct, float BotPantsPct, float BotFloorPantsPct,
		float TopMarginCm, float BotMarginCm,
		float MinTopR, float MaxTopR,
		float MinBotR, float MaxBotR,
		const TCHAR* Tag)
	{
		FPendingTaperedLimb Out;
		Out.BoneName = BoneName;
		Out.BoneIdx = BoneIdx;
		Out.ChildIdx = ChildIdx;
		Out.TipT0 = TipT0;
		Out.TipT1 = TipT1;
		Out.MinTopR = MinTopR;
		Out.MaxTopR = MaxTopR;
		Out.MinBotR = MinBotR;
		Out.MaxBotR = MaxBotR;
		Out.Tag = Tag;

		const FVector Head = RefCompTM[BoneIdx].GetLocation();
		const FVector Tail = RefCompTM[ChildIdx].GetLocation();
		const FVector SegVec = Tail - Head;
		const double SegLen = SegVec.Size();
		if (SegLen < 5.0) { return Out; }
		const FVector Dir = SegVec / SegLen;

		const FVector RefUp = (FMath::Abs(Dir.Z) < 0.9) ? FVector::UpVector : FVector::ForwardVector;
		const FVector U = FVector::CrossProduct(Dir, RefUp).GetSafeNormal();
		const FVector V = FVector::CrossProduct(Dir, U).GetSafeNormal();

		const TArray<FVector>* Pts = RegionVerts.Find(BoneName);
		const int32 PantsCnt = RegionPantsCount.FindRef(BoneName);
		const bool bHasPants = (Pts && Pts->Num() > 0 && PantsCnt > Pts->Num() / 3);

		auto FitSlice = [&](
			double ST0, double ST1,
			float BarePct, float PantsPct, float FloorPantsPct,
			float MarginCm, float MinR, float MaxR,
			FVector& OutMeanOff, float& OutR, float& OutFloorR)
		{
			OutMeanOff = FVector::ZeroVector;
			OutR = MinR;
			OutFloorR = MinR;
			if (!Pts) { return; }

			double SumU = 0.0, SumV = 0.0;
			int32 Cnt = 0;
			TArray<FVector> SlicePts;
			for (const FVector& P : *Pts)
			{
				const double T = FVector::DotProduct(P - Head, Dir) / SegLen;
				if (T < ST0 || T > ST1) { continue; }
				const FVector Off = P - (Head + Dir * (T * SegLen));
				if (Off.Size() > 21.0) { continue; }
				SumU += FVector::DotProduct(Off, U);
				SumV += FVector::DotProduct(Off, V);
				SlicePts.Add(P);
				++Cnt;
			}
			if (Cnt < 10) { return; }

			const double MaxOff = 1.4;
			OutMeanOff = U * FMath::Clamp(SumU / (double)Cnt, -MaxOff, MaxOff)
			           + V * FMath::Clamp(SumV / (double)Cnt, -MaxOff, MaxOff);

			TArray<float> Radii;
			Radii.Reserve(Cnt);
			for (const FVector& P : SlicePts)
			{
				const double T = FMath::Clamp(FVector::DotProduct(P - Head, Dir) / SegLen, ST0, ST1);
				Radii.Add((float)FVector::Dist(P, Head + Dir * (T * SegLen) + OutMeanOff));
			}

			const float Pct = bHasPants ? PantsPct : BarePct;
			const float FloorPct = bHasPants ? FloorPantsPct : FMath::Max(0.94f, BarePct - 0.02f);
			const float EffMarginCm = bHasPants ? (MarginCm + 0.15f) : (MarginCm + 0.45f);
			OutR = FMath::Clamp(ComputePercentile(Radii, Pct) + EffMarginCm - CollisionThicknessCm, MinR, MaxR);
			OutFloorR = FMath::Clamp(ComputePercentile(Radii, FloorPct) + (bHasPants ? 0.0f : 0.40f) - CollisionThicknessCm, MinR, OutR);
		};

		float TopFloorR, BotFloorR;
		FitSlice(TopSliceT0, TopSliceT1, TopBarePct, TopPantsPct, TopFloorPantsPct, TopMarginCm, MinTopR, MaxTopR, Out.MeanOffTop, Out.TopR, TopFloorR);
		FitSlice(BotSliceT0, BotSliceT1, BotBarePct, BotPantsPct, BotFloorPantsPct, BotMarginCm, MinBotR, MaxBotR, Out.MeanOffBot, Out.BotR, BotFloorR);
		Out.TopR = FMath::Max(Out.TopR, Out.BotR - 0.2f);
		return Out;
	}

	bool CommitTaperedLimb(
		UPhysicsAsset* PA,
		const TArray<FTransform>& RefCompTM,
		const TArray<FVector>& SkirtPts,
		float CollisionThicknessCm,
		FPendingTaperedLimb& Spec,
		bool bEnforceHardInsideSkirt,
		FString& OutDiagSummary,
		FVector* OutCommittedTop,
		FVector* OutCommittedBot,
		double MaxStepATopCm,
		double MaxStepABotCm,
		bool bRelativeStepADrift,
		bool bRejectIfTooSmallOrOverlapping)
	{
		const FVector Head = RefCompTM[Spec.BoneIdx].GetLocation();
		const FVector Tail = RefCompTM[Spec.ChildIdx].GetLocation();
		const FVector SegVec = Tail - Head;
		const double SegLen = SegVec.Size();
		if (SegLen < 5.0) { return false; }
		const FVector Dir = SegVec / SegLen;

		auto ComputeEndpoints = [&](const FVector& OffTop, const FVector& OffBot, float R0, float R1, FVector& OutA, FVector& OutB)
		{
			const double SpanLen = FMath::Max(4.0, (Spec.TipT1 - Spec.TipT0) * SegLen);
			const double TotalInset = (double)R0 + (double)R1;
			const double InsetScale = (TotalInset > SpanLen - 1.0) ? ((SpanLen - 1.0) / FMath::Max(1.0, TotalInset)) : 1.0;
			OutA = Head + Dir * (Spec.TipT0 * SegLen + (double)R0 * InsetScale) + OffTop;
			OutB = Head + Dir * (Spec.TipT1 * SegLen - (double)R1 * InsetScale) + OffBot;
		};

		if (bEnforceHardInsideSkirt && !SkirtPts.IsEmpty())
		{
			const double SideSign = (Head.X >= 0.0) ? 1.0 : -1.0;
			const float AirBufCm = 0.08f;
			const double MinValidZ = FMath::Min(Head.Z, Tail.Z) - 6.0;
			const double MaxValidZ = FMath::Max(Head.Z, Tail.Z) + 12.0;
			const FVector OrigOffTop = Spec.MeanOffTop;
			const FVector OrigOffBot = Spec.MeanOffBot;

			for (int32 ShiftStep = 0; ShiftStep < 8; ++ShiftStep)
			{
				FVector A, B;
				ComputeEndpoints(Spec.MeanOffTop, Spec.MeanOffBot, Spec.TopR, Spec.BotR, A, B);
				const FVector AB = B - A;
				const double ABLenSq = FMath::Max(1e-6, AB.SizeSquared());
				FVector PushTop = FVector::ZeroVector, PushBot = FVector::ZeroVector;
				double WTop = 0.0, WBot = 0.0, MaxPen = 0.0;

				for (const FVector& S : SkirtPts)
				{
					if (S.Z < MinValidZ || S.Z > MaxValidZ || S.X * SideSign < -0.5) { continue; }
					const double T = FMath::Clamp(FVector::DotProduct(S - A, AB) / ABLenSq, 0.0, 1.0);
					const FVector ToAxis = (A + AB * T) - S;
					const double Dist = ToAxis.Size();
					const double Pen = FMath::Lerp((double)Spec.TopR, (double)Spec.BotR, T) + (double)CollisionThicknessCm + (double)AirBufCm - Dist;
					if (Pen > 0.02 && Dist > 0.1)
					{
						MaxPen = FMath::Max(MaxPen, Pen);
						FVector InDir = ToAxis / Dist;
						InDir -= Dir * FVector::DotProduct(InDir, Dir);
						if (InDir.SizeSquared() > 1e-4)
						{
							InDir.Normalize();
							const double Wt = Pen * Pen;
							if (T <= 0.60) { PushTop += InDir * (Pen * Wt); WTop += Wt; }
							if (T >= 0.40) { PushBot += InDir * (Pen * Wt); WBot += Wt; }
						}
					}
				}
				if (MaxPen <= 0.05) { break; }
				bool bMoved = false;
				if (WTop > 1e-6)
				{
					const FVector StepV = (PushTop / WTop).GetClampedToMaxSize(0.45);
					const FVector Cand = bRelativeStepADrift
						? (OrigOffTop + (Spec.MeanOffTop + StepV - OrigOffTop).GetClampedToMaxSize(MaxStepATopCm))
						: (Spec.MeanOffTop + StepV).GetClampedToMaxSize(MaxStepATopCm);
					if (FVector::DistSquared(Cand, Spec.MeanOffTop) > 1e-4) { Spec.MeanOffTop = Cand; bMoved = true; }
				}
				if (WBot > 1e-6)
				{
					const FVector StepV = (PushBot / WBot).GetClampedToMaxSize(0.45);
					const FVector Cand = bRelativeStepADrift
						? (OrigOffBot + (Spec.MeanOffBot + StepV - OrigOffBot).GetClampedToMaxSize(MaxStepABotCm))
						: (Spec.MeanOffBot + StepV).GetClampedToMaxSize(MaxStepABotCm);
					if (FVector::DistSquared(Cand, Spec.MeanOffBot) > 1e-4) { Spec.MeanOffBot = Cand; bMoved = true; }
				}
				if (!bMoved) { break; }
			}

			const float HardFloorTopR = bRejectIfTooSmallOrOverlapping ? 2.0f : 4.6f;
			const float HardFloorBotR = bRejectIfTooSmallOrOverlapping ? 2.0f : 4.2f;
			for (int32 Iter = 0; Iter < 8; ++Iter)
			{
				FVector A, B;
				ComputeEndpoints(Spec.MeanOffTop, Spec.MeanOffBot, Spec.TopR, Spec.BotR, A, B);
				const FVector AB = B - A;
				const double ABLenSq = FMath::Max(1e-6, AB.SizeSquared());
				TArray<float> TopDeficits, BotDeficits, AllDeficits;

				for (const FVector& S : SkirtPts)
				{
					if (S.Z < MinValidZ || S.Z > MaxValidZ || S.X * SideSign < -1.5) { continue; }
					const double T = FMath::Clamp(FVector::DotProduct(S - A, AB) / ABLenSq, 0.0, 1.0);
					const double CurR = FMath::Lerp((double)Spec.TopR, (double)Spec.BotR, T);
					const double MaxAllowedR = FVector::Dist(S, A + AB * T) - (double)CollisionThicknessCm - (double)AirBufCm;
					if (MaxAllowedR < CurR)
					{
						const float Deficit = (float)(CurR - MaxAllowedR);
						AllDeficits.Add(Deficit);
						if (T <= 0.55) { TopDeficits.Add(Deficit); }
						if (T >= 0.40) { BotDeficits.Add(Deficit); }
					}
				}
				bool bAnyReduced = false;
				if (!TopDeficits.IsEmpty())
				{
					TopDeficits.Sort([](float X, float Y) { return X > Y; });
					if (TopDeficits[0] > 0.02f) { Spec.TopR = FMath::Clamp(Spec.TopR - TopDeficits[0], HardFloorTopR, Spec.MaxTopR); bAnyReduced = true; }
				}
				if (!BotDeficits.IsEmpty())
				{
					BotDeficits.Sort([](float X, float Y) { return X > Y; });
					if (BotDeficits[0] > 0.02f) { Spec.BotR = FMath::Clamp(Spec.BotR - BotDeficits[0], HardFloorBotR, Spec.MaxBotR); bAnyReduced = true; }
				}
				if (!bAnyReduced && !AllDeficits.IsEmpty())
				{
					AllDeficits.Sort([](float X, float Y) { return X > Y; });
					if (AllDeficits[0] > 0.02f)
					{
						Spec.TopR = FMath::Clamp(Spec.TopR - AllDeficits[0], HardFloorTopR, Spec.MaxTopR);
						Spec.BotR = FMath::Clamp(Spec.BotR - AllDeficits[0], HardFloorBotR, Spec.MaxBotR);
						bAnyReduced = true;
					}
				}
				if (!bAnyReduced) { break; }
			}

			if (bRejectIfTooSmallOrOverlapping)
			{
				if (Spec.TopR < 3.0f && Spec.BotR < 3.0f) { return false; }
				FVector VA, VB;
				ComputeEndpoints(Spec.MeanOffTop, Spec.MeanOffBot, Spec.TopR, Spec.BotR, VA, VB);
				const FVector VAB = VB - VA;
				const double VABLenSq = FMath::Max(1e-6, VAB.SizeSquared());
				for (const FVector& S : SkirtPts)
				{
					if (S.Z < MinValidZ || S.Z > MaxValidZ || S.X * SideSign < -1.5) { continue; }
					const double T = FMath::Clamp(FVector::DotProduct(S - VA, VAB) / VABLenSq, 0.0, 1.0);
					if (FVector::Dist(S, VA + VAB * T) < FMath::Lerp((double)Spec.TopR, (double)Spec.BotR, T) + (double)CollisionThicknessCm + 0.02)
					{
						return false;
					}
				}
			}
		}

		FVector CompTop, CompBot;
		ComputeEndpoints(Spec.MeanOffTop, Spec.MeanOffBot, Spec.TopR, Spec.BotR, CompTop, CompBot);
		if (OutCommittedTop) { *OutCommittedTop = CompTop; }
		if (OutCommittedBot) { *OutCommittedBot = CompBot; }

		const FTransform InvBone = RefCompTM[Spec.BoneIdx].Inverse();
		const FVector LocTop = InvBone.TransformPosition(CompTop);
		const FVector LocBot = InvBone.TransformPosition(CompBot);
		const FVector LocBotToTop = LocTop - LocBot;
		const double LocLen = LocBotToTop.Size();

		FKTaperedCapsuleElem TapElem;
		TapElem.Center = (LocTop + LocBot) * 0.5;
		TapElem.Rotation = FQuat::FindBetweenNormals(FVector::UpVector, (LocLen > 1e-4) ? (LocBotToTop / LocLen) : FVector::UpVector).Rotator();
		TapElem.Radius0 = Spec.TopR;
		TapElem.Radius1 = Spec.BotR;
		TapElem.Length = FMath::Max(1.0f, (float)LocLen);

		GetOrAddBodySetup(PA, Spec.BoneName)->AggGeom.TaperedCapsuleElems.Add(TapElem);
		OutDiagSummary += FString::Printf(TEXT("%s=%.2f->%.2f "), *Spec.Tag, Spec.TopR, Spec.BotR);
		return true;
	}
}
