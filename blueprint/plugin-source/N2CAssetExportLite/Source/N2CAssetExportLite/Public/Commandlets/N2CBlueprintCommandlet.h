#pragma once

#include "Commandlets/Commandlet.h"
#include "N2CBlueprintCommandlet.generated.h"

UCLASS()
class N2CASSETEXPORTLITE_API UN2CBlueprintCommandlet final : public UCommandlet
{
    GENERATED_BODY()

public:
    UN2CBlueprintCommandlet();
    virtual int32 Main(const FString& Params) override;
};
