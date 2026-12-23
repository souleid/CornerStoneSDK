// Copyright 2025 souleid

#include "CornerStoneDownloadAction.h"

#include "CornerStoneUE.h"

UCornerStoneDownloadAction* UCornerStoneDownloadAction::DownloadFile(
	UObject* WorldContextObject, const FString& Url, const FString& SavePath)
{
	UCornerStoneDownloadAction* Action = NewObject<UCornerStoneDownloadAction>();
	Action->SourceUrl = Url;
	Action->TargetPath = SavePath;
	// Keeps the action alive until SetReadyToDestroy().
	Action->RegisterWithGameInstance(WorldContextObject);
	return Action;
}

void UCornerStoneDownloadAction::Activate()
{
	if (!FCornerStoneUEModule::IsAvailable() || !FCornerStoneUEModule::Get().IsRunning())
	{
		Finish(0, ECornerStoneResult::NotInitialized);
		return;
	}

	// The SDK never holds this UObject. The callbacks capture a weak
	// pointer, so an action that was garbage collected is skipped instead
	// of being called through a dangling pointer.
	TWeakObjectPtr<UCornerStoneDownloadAction> WeakThis(this);

	TaskId = FCornerStoneUEModule::Get().Download(SourceUrl, TargetPath,
		[WeakThis](uint64 Id, float Progress)
		{
			if (UCornerStoneDownloadAction* Self = WeakThis.Get())
			{
				Self->OnProgress.Broadcast(static_cast<int64>(Id), Progress, ECornerStoneResult::Ok);
			}
		},
		[WeakThis](uint64 Id, ECornerStoneResult Result)
		{
			if (UCornerStoneDownloadAction* Self = WeakThis.Get())
			{
				Self->Finish(Id, Result);
			}
		});

	if (TaskId == 0)
	{
		Finish(0, ECornerStoneResult::Failed);
	}
}

void UCornerStoneDownloadAction::Cancel()
{
	if (TaskId != 0 && FCornerStoneUEModule::IsAvailable())
	{
		FCornerStoneUEModule::Get().Cancel(TaskId);
	}
}

void UCornerStoneDownloadAction::Finish(uint64 InTaskId, ECornerStoneResult Result)
{
	const int64 Id = static_cast<int64>(InTaskId);
	if (Result == ECornerStoneResult::Ok)
	{
		OnSuccess.Broadcast(Id, 1.f, Result);
	}
	else
	{
		OnFailure.Broadcast(Id, 0.f, Result);
	}
	TaskId = 0;
	SetReadyToDestroy();
}
