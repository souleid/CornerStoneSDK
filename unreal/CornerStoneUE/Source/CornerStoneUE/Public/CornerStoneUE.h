// Copyright 2025 souleid

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Modules/ModuleManager.h"
#include "CornerStoneTypes.h"

// Layer2 for Unreal. The module owns the Layer1 lifetime: at startup it
// injects FMemory and FRunnableThread, and every frame it pumps the Layer1
// callback queue from the core ticker. So every callback below runs on the
// game thread, and game code never sees Layer1 types or worker threads.
//
// Call the public functions from the game thread.
class CORNERSTONEUE_API FCornerStoneUEModule : public IModuleInterface
{
public:
	using FOnProgress = TFunction<void(uint64 TaskId, float Progress)>;
	using FOnComplete = TFunction<void(uint64 TaskId, ECornerStoneResult Result)>;

	static FCornerStoneUEModule& Get();
	static bool IsAvailable();

	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	bool IsRunning() const { return bRunning; }

	// Returns the task id, or 0 if the request was rejected (then OnComplete
	// is never called). OnComplete runs exactly once otherwise.
	uint64 Download(const FString& Url, const FString& SavePath,
		FOnProgress OnProgress, FOnComplete OnComplete);

	bool Cancel(uint64 TaskId);
	void CancelAll();

private:
	friend struct FCornerStoneCallbacks;

	struct FPendingTask
	{
		FOnProgress OnProgress;
		FOnComplete OnComplete;
	};

	bool Tick(float DeltaTime);
	void HandleProgress(uint64 TaskId, float Progress);
	void HandleComplete(uint64 TaskId, ECornerStoneResult Result);

	// Game thread only: written by Download, read inside the pump.
	TMap<uint64, FPendingTask> PendingTasks;
	FTSTicker::FDelegateHandle TickHandle;
	bool bRunning = false;
};
