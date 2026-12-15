// QEM decimation proxy sim-mesh builder declarations for Mutable Chaos Cloth.
#pragma once

#include "CoreMinimal.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Utils/ClothingMeshUtils.h"

class USkeletalMesh;

namespace MurimClothProxyBuilder
{
	struct FSymQuadric
	{
		double M[10] = { 0,0,0,0,0,0,0,0,0,0 };

		void AddPlane(const FVector& N, double D, double Weight = 1.0)
		{
			const double a = N.X, b = N.Y, c = N.Z, d = D;
			M[0] += Weight * a * a; M[1] += Weight * a * b; M[2] += Weight * a * c; M[3] += Weight * a * d;
			M[4] += Weight * b * b; M[5] += Weight * b * c; M[6] += Weight * b * d;
			M[7] += Weight * c * c; M[8] += Weight * c * d;
			M[9] += Weight * d * d;
		}

		void operator+=(const FSymQuadric& O)
		{
			for (int32 i = 0; i < 10; ++i) { M[i] += O.M[i]; }
		}

		double Eval(const FVector& P) const
		{
			const double x = P.X, y = P.Y, z = P.Z;
			return M[0]*x*x + 2.0*M[1]*x*y + 2.0*M[2]*x*z + 2.0*M[3]*x
				 + M[4]*y*y + 2.0*M[5]*y*z + 2.0*M[6]*y
				 + M[7]*z*z + 2.0*M[8]*z + M[9];
		}
	};

	struct FSimVert
	{
		FVector Pos = FVector::ZeroVector;
		FSymQuadric Q;
		TArray<int32> AdjTris;
		uint32 RepRenderGIdx = (uint32)INDEX_NONE;
		uint32 MatchedRigidGIdx = (uint32)INDEX_NONE;
		const FSkelMeshRenderSection* MatchedRigidSec = nullptr;
		int32 Version = 0;
		uint8 bAlive = 1;
		uint8 bSeam = 0;
		uint8 bBoundary = 0;
	};

	struct FSimTri
	{
		int32 V[3] = { 0, 0, 0 };
		uint8 bAlive = 1;
	};

	struct FTorsoRigidSample
	{
		FVector3f Pos;
		uint32 GlobalIdx;
		const FSkelMeshRenderSection* SecPtr;
	};

	struct FClothProxyBuildResult
	{
		TArray<FVector3f> SimPositions;
		TArray<uint32> SimIndices;
		TArray<uint32> SimToRenderVert;
		TArray<uint8> SimIsSeamPinned;
		TArray<uint32> SimMatchedRigidGIdx;
		TArray<const FSkelMeshRenderSection*> SimMatchedRigidSec;

		TArray<FVector3f> RenderPositions;
		TArray<FVector3f> RenderNormals;
		TArray<FVector3f> RenderTangents;
		TArray<uint32> RenderLocalIndices;
		TArray<uint8> RenderIsSeam;
		TArray<int32> RenderOwnerProxyVert;
		TArray<ClothingMeshUtils::FMeshToMeshFilterSet> FilterSets;

		int32 RawWeldedVerts = 0;
		int32 RawWeldedTris = 0;
		int32 ProxyVerts = 0;
		int32 ProxyTris = 0;
		int32 SeamMatchedCount = 0;
		int32 TotalSeamPinned = 0;
		int32 NumBoundaryVerts = 0;
		int32 BndHist05 = 0;
		int32 BndHist20 = 0;
		int32 BndHist45 = 0;
		float MinSeamZ = 1e9f;
		float MaxSeamZ = -1e9f;
		float MedianEdgeCm = 0.0f;
		float MaxEdgeCm = 0.0f;
		double BuildMs = 0.0;
	};

	void RunQemEdgeCollapses(
		TArray<FSimVert>& Verts,
		TArray<FSimTri>& Tris,
		const TMap<uint64, int32>& EdgeTriCount,
		const TMap<uint64, int32>& EdgeFirstTri,
		TArray<uint8>& IsSharpCorner,
		TArray<int32>& CollapseParent,
		int32& LiveVertCount,
		int32 TargetVerts);

	bool BuildProxyFromRenderSection(
		const USkeletalMesh* SkelMesh,
		const FSkeletalMeshLODRenderData& LOD0,
		const FSkelMeshRenderSection& Sec,
		const TMap<FIntVector, TArray<FTorsoRigidSample>>& RigidGrid,
		int32 RigidSampleCount,
		bool bSimplifyToProxy,
		int32 TargetVerts,
		FClothProxyBuildResult& Out);
}
