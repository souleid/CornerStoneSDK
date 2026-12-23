// Copyright 2025 souleid

#include "CornerStoneLibrary.h"

#include "CornerStoneUE.h"

bool UCornerStoneLibrary::CancelDownload(int64 TaskId)
{
	if (TaskId <= 0 || !FCornerStoneUEModule::IsAvailable())
	{
		return false;
	}
	return FCornerStoneUEModule::Get().Cancel(static_cast<uint64>(TaskId));
}

void UCornerStoneLibrary::CancelAllDownloads()
{
	if (FCornerStoneUEModule::IsAvailable())
	{
		FCornerStoneUEModule::Get().CancelAll();
	}
}

bool UCornerStoneLibrary::IsCornerStoneRunning()
{
	return FCornerStoneUEModule::IsAvailable() && FCornerStoneUEModule::Get().IsRunning();
}
