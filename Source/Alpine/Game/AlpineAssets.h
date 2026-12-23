#pragma once

#include "CoreMinimal.h"
#include "Misc/Paths.h"
#include "UObject/UObjectGlobals.h"

/** Loads something from Content/Alpine, e.g. LoadAlpine<UStaticMesh>(TEXT("Meshes/SM_Ski")). */
template <class T>
T* LoadAlpine(const TCHAR* RelativePath)
{
	return LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/Alpine/%s.%s"), RelativePath, *FPaths::GetBaseFilename(RelativePath)));
}
