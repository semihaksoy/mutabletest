// Copyright MurimSim. Native UE 5.9 C++ 3D Groom Fit QA Types (Hair, Beard, Mustache, Eyebrows vs HeadSkin).

#pragma once

#include "CoreMinimal.h"
#include "MurimGroomAuditTypes.generated.h"

USTRUCT(BlueprintType)
struct FMurimGroomCategoryFitResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString Category;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	TArray<FString> MaterialSlots;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 GroomVertCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 GroomTriCount = 0;

	/** Exposed HeadSkin vertices that have no outer groom coverage along +N and hit buried groom along -N (>= 2.2mm). */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 PokeThroughVertCount = 0;

	/** Subset of PokeThroughVertCount with buried depth >= PokeFailDepthMm. */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 SeverePokeVertCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float MaxPokeDepthMm = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float P95PokeDepthMm = 0.0f;

	/** Minimum Euclidean distance (mm) from groom vertices to HeadSkin surface (0 if touching/embedded). */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float RootMinDistMm = 0.0f;

	/** 5th percentile groom-to-HeadSkin outside distance (mm). */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float RootP05DistMm = 0.0f;

	/** 10th percentile groom-to-HeadSkin outside distance (mm) — detects floating/detached groom roots. */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float RootP10DistMm = 0.0f;

	/** 25th percentile groom-to-HeadSkin outside distance (mm). */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float RootP25DistMm = 0.0f;

	/** Percentage of sampled groom vertices buried strictly inside HeadSkin (>= 1.5mm inward). */
	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	float BuriedGroomPct = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FVector WorstPokeWorldPos = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FVector WorstFloatWorldPos = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString Status = TEXT("NONE");

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString FailureReason;
};

USTRUCT(BlueprintType)
struct FMurimGroomFitAuditReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bValidMesh = false;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 HeadSkinVertCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	int32 HeadSkinTriCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	TArray<FMurimGroomCategoryFitResult> Categories;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	bool bOverallPassed = true;

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString WorstStatus = TEXT("PASS");

	UPROPERTY(BlueprintReadOnly, Category = "MurimQA")
	FString SummaryJson;
};
