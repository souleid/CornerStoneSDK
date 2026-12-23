// Copyright 2025 souleid

#pragma once

#include "CoreMinimal.h"
#include "CornerStoneTypes.generated.h"

// Blueprint-facing mirror of cornerstone::Result. A BlueprintType enum must
// be uint8-based, so Layer2 keeps its own enum and maps Layer1 results to it.
UENUM(BlueprintType)
enum class ECornerStoneResult : uint8
{
	Ok,
	Cancelled,
	NotInitialized,
	InvalidArgument,
	FileError,
	NetworkError,
	Failed,
};
