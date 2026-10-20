#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "BlueprintInspect.generated.h"

UCLASS()
class UBlueprintInspectCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UBlueprintInspectCommandlet();
    virtual int32 Main(const FString& Params) override;
};
