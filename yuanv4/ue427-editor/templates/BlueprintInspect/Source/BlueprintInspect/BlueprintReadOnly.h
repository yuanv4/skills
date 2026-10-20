#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "BlueprintReadOnly.generated.h"

// Separate from the disposable create/verify commandlet: never compiles or saves an asset.
UCLASS()
class UBlueprintReadOnlyCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UBlueprintReadOnlyCommandlet();
    virtual int32 Main(const FString& Params) override;
};
