// Copyright 2025 souleid

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "CornerStoneTypes.h"
#include "CornerStoneDownloadAction.generated.h"

// TaskId is int64 because Blueprint has no uint64. Layer1 ids are a counter
// that starts at 1, so they never reach the sign bit.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FCornerStoneDownloadPin,
	int64, TaskId, float, Progress, ECornerStoneResult, Result);

// "Download File" Blueprint node with OnProgress / OnSuccess / OnFailure
// pins. Every pin fires on the game thread.
UCLASS()
class CORNERSTONEUE_API UCornerStoneDownloadAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	// Relative SavePath resolves against the process base directory.
	UFUNCTION(BlueprintCallable, Category = "CornerStone",
		meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject"))
	static UCornerStoneDownloadAction* DownloadFile(UObject* WorldContextObject,
		const FString& Url, const FString& SavePath);

	UPROPERTY(BlueprintAssignable)
	FCornerStoneDownloadPin OnProgress;

	UPROPERTY(BlueprintAssignable)
	FCornerStoneDownloadPin OnSuccess;

	UPROPERTY(BlueprintAssignable)
	FCornerStoneDownloadPin OnFailure;

	// Ends in OnFailure with Cancelled.
	UFUNCTION(BlueprintCallable, Category = "CornerStone")
	void Cancel();

	virtual void Activate() override;

private:
	void Finish(uint64 InTaskId, ECornerStoneResult Result);

	// Not named Url/SavePath: UE treats a parameter that hides a member as
	// an error, and the factory parameters double as Blueprint pin names.
	FString SourceUrl;
	FString TargetPath;
	uint64 TaskId = 0;
};
