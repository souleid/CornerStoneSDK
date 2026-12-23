// Copyright 2025 souleid

#include "CornerStoneUE.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "Misc/Paths.h"

#include "src/cornerstonesdkcore.h"

DEFINE_LOG_CATEGORY_STATIC(LogCornerStone, Log, All);

namespace
{
	// ---- Memory hooks: Layer1 allocates on the engine heap. -------------

	void* CsMalloc(std::size_t Size, std::uint32_t Align)
	{
		return FMemory::Malloc(static_cast<SIZE_T>(Size), Align);
	}

	void* CsRealloc(void* Ptr, std::size_t Size, std::uint32_t Align)
	{
		return FMemory::Realloc(Ptr, static_cast<SIZE_T>(Size), Align);
	}

	void CsFree(void* Ptr)
	{
		FMemory::Free(Ptr);
	}

	// ---- Thread hooks: Layer1 workers are engine threads. ----------------

	class FCornerStoneRunnable final : public FRunnable
	{
	public:
		FCornerStoneRunnable(cornerstone::ThreadEntry InEntry, void* InArg)
			: Entry(InEntry), Arg(InArg)
		{
		}

		virtual uint32 Run() override
		{
			Entry(Arg);
			return 0;
		}

	private:
		cornerstone::ThreadEntry Entry;
		void* Arg;
	};

	struct FCornerStoneThread
	{
		TUniquePtr<FCornerStoneRunnable> Runnable;
		// Declared last so it is destroyed first, while Runnable still lives.
		TUniquePtr<FRunnableThread> Thread;
	};

	void* CsStartThread(const cornerstone::ThreadDesc& Desc,
		cornerstone::ThreadEntry Entry, void* Arg)
	{
		TUniquePtr<FCornerStoneThread> Handle = MakeUnique<FCornerStoneThread>();
		Handle->Runnable = MakeUnique<FCornerStoneRunnable>(Entry, Arg);
		Handle->Thread.Reset(FRunnableThread::Create(Handle->Runnable.Get(),
			Desc.name ? UTF8_TO_TCHAR(Desc.name) : TEXT("CornerStoneWorker"),
			Desc.stack_size, TPri_Normal));
		if (!Handle->Thread)
		{
			return nullptr;
		}
		return Handle.Release();
	}

	void CsJoinThread(void* Thread)
	{
		TUniquePtr<FCornerStoneThread> Handle(static_cast<FCornerStoneThread*>(Thread));
		if (Handle && Handle->Thread)
		{
			Handle->Thread->WaitForCompletion();
		}
	}

	ECornerStoneResult ToBlueprintResult(cornerstone::Result Result)
	{
		switch (Result)
		{
		case cornerstone::Result::kOk: return ECornerStoneResult::Ok;
		case cornerstone::Result::kCancelled: return ECornerStoneResult::Cancelled;
		case cornerstone::Result::kNotInitialized: return ECornerStoneResult::NotInitialized;
		case cornerstone::Result::kInvalidArgument: return ECornerStoneResult::InvalidArgument;
		case cornerstone::Result::kFileError: return ECornerStoneResult::FileError;
		case cornerstone::Result::kNetworkError: return ECornerStoneResult::NetworkError;
		default: return ECornerStoneResult::Failed;
		}
	}
}

// Layer1 callbacks. They run inside cornerstone::RunCallbacks(), which only
// Tick() calls, so they are always on the game thread. `User` is the module,
// which outlives the SDK session (ShutdownModule shuts Layer1 down first).
struct FCornerStoneCallbacks
{
	static void Progress(cornerstone::TaskId TaskId, double Value, void* User)
	{
		static_cast<FCornerStoneUEModule*>(User)->HandleProgress(
			TaskId, static_cast<float>(Value));
	}

	static void Complete(cornerstone::TaskId TaskId, cornerstone::Result Result, void* User)
	{
		static_cast<FCornerStoneUEModule*>(User)->HandleComplete(
			TaskId, ToBlueprintResult(Result));
	}
};

FCornerStoneUEModule& FCornerStoneUEModule::Get()
{
	return FModuleManager::LoadModuleChecked<FCornerStoneUEModule>("CornerStoneUE");
}

bool FCornerStoneUEModule::IsAvailable()
{
	return FModuleManager::Get().IsModuleLoaded("CornerStoneUE");
}

void FCornerStoneUEModule::StartupModule()
{
	if (!FPlatformProcess::SupportsMultithreading())
	{
		// The worker pool would never run (e.g. -nothreading).
		UE_LOG(LogCornerStone, Warning, TEXT("CornerStone disabled: multithreading is not available."));
		return;
	}

	cornerstone::MemoryHooks Memory;
	Memory.malloc_fn = &CsMalloc;
	Memory.realloc_fn = &CsRealloc;
	Memory.free_fn = &CsFree;

	cornerstone::ThreadHooks Threads;
	Threads.start_fn = &CsStartThread;
	Threads.join_fn = &CsJoinThread;

	cornerstone::InitParams Params;
	Params.worker_count = 2;
	Params.memory = &Memory;
	Params.threads = &Threads;

	const cornerstone::Result Result = cornerstone::Initialize(Params);
	if (Result != cornerstone::Result::kOk)
	{
		UE_LOG(LogCornerStone, Error, TEXT("CornerStone init failed: %s"),
			UTF8_TO_TCHAR(cornerstone::ResultToString(Result)));
		return;
	}

	// The core ticker keeps running while no world ticks (map travel,
	// menus), so callbacks still arrive. Only a blocking load pauses it.
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateRaw(this, &FCornerStoneUEModule::Tick));
	bRunning = true;
}

void FCornerStoneUEModule::ShutdownModule()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		TickHandle.Reset();
	}
	if (bRunning)
	{
		bRunning = false;
		cornerstone::Shutdown();  // joins workers, drops undelivered callbacks
	}
	PendingTasks.Empty();
}

bool FCornerStoneUEModule::Tick(float DeltaTime)
{
	cornerstone::RunCallbacks();
	return true;
}

uint64 FCornerStoneUEModule::Download(const FString& Url, const FString& SavePath,
	FOnProgress OnProgress, FOnComplete OnComplete)
{
	check(IsInGameThread());
	if (!bRunning)
	{
		return 0;
	}

	const FString FullPath = FPaths::ConvertRelativePathToFull(SavePath);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(FullPath), /*Tree=*/true);

	// Layer1 takes UTF-8 and copies it before returning, so the converted
	// temporaries only have to live for this call.
	cornerstone::TaskId TaskId = cornerstone::kInvalidTaskId;
	const cornerstone::Result Result = cornerstone::RequestDownload(
		TCHAR_TO_UTF8(*Url), TCHAR_TO_UTF8(*FullPath),
		&FCornerStoneCallbacks::Progress, &FCornerStoneCallbacks::Complete,
		this, &TaskId);
	if (Result != cornerstone::Result::kOk)
	{
		UE_LOG(LogCornerStone, Warning, TEXT("Download rejected (%s): %s"),
			UTF8_TO_TCHAR(cornerstone::ResultToString(Result)), *Url);
		return 0;
	}

	// Safe to register after the call: callbacks only arrive in Tick().
	PendingTasks.Add(TaskId, FPendingTask{ MoveTemp(OnProgress), MoveTemp(OnComplete) });
	return TaskId;
}

bool FCornerStoneUEModule::Cancel(uint64 TaskId)
{
	return bRunning && cornerstone::Cancel(TaskId) == cornerstone::Result::kOk;
}

void FCornerStoneUEModule::CancelAll()
{
	if (bRunning)
	{
		cornerstone::CancelAll();
	}
}

void FCornerStoneUEModule::HandleProgress(uint64 TaskId, float Progress)
{
	const FPendingTask* Task = PendingTasks.Find(TaskId);
	if (!Task || !Task->OnProgress)
	{
		return;
	}
	// Copy first: the callback may start another download, and growing the
	// map would move the function object out from under its own call.
	const FOnProgress Callback = Task->OnProgress;
	Callback(TaskId, Progress);
}

void FCornerStoneUEModule::HandleComplete(uint64 TaskId, ECornerStoneResult Result)
{
	FPendingTask Task;
	if (!PendingTasks.RemoveAndCopyValue(TaskId, Task))
	{
		return;
	}
	if (Task.OnComplete)
	{
		Task.OnComplete(TaskId, Result);
	}
}

IMPLEMENT_MODULE(FCornerStoneUEModule, CornerStoneUE)
