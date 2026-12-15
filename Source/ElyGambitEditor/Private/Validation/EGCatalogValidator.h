#pragma once

#include "CoreMinimal.h"
#include "EditorValidatorBase.h"
#include "EGCatalogValidator.generated.h"

/** Cross-asset contracts are checked in editor only. Runtime IsDataValid handles local invariants. */
UCLASS()
class UEGCatalogValidator : public UEditorValidatorBase
{
	GENERATED_BODY()
protected:
	virtual bool CanValidateAsset_Implementation(const FAssetData& Data, UObject* Asset,
												 FDataValidationContext& Context) const override;
	virtual EDataValidationResult ValidateLoadedAsset_Implementation(const FAssetData& Data, UObject* Asset,
																	 FDataValidationContext& Context) override;
};
