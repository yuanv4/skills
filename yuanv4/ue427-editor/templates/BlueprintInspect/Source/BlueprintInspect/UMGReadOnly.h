#pragma once
#include "CoreMinimal.h"
#include "Json.h"
class UWidgetBlueprint;
// Bounded allowlist serializer; never compiles, edits or saves an asset.
bool InspectUMG(UWidgetBlueprint* BP, TSharedRef<FJsonObject> Report, FString& Error);
