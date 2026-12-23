// Copyright 2025 souleid

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "CornerStoneLibrary.generated.h"

UCLASS()
class CORNERSTONEUE_API UCornerStoneLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// TaskId comes from the Download File node pins (int64 in Blueprint).
	UFUNCTION(BlueprintCallable, Category = "CornerStone")
	static bool CancelDownload(int64 TaskId);

	UFUNCTION(BlueprintCallable, Category = "CornerStone")
	static void CancelAllDownloads();

	UFUNCTION(BlueprintPure, Category = "CornerStone")
	static bool IsCornerStoneRunning();
};
