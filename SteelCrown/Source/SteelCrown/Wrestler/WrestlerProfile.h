#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Core/WrestlingTypes.h"
#include "WrestlerProfile.generated.h"

class UMoveSet;
class USkeletalMesh;
class UAnimInstance;
class UTexture2D;

/**
 * Everything that makes one SCWF wrestler unique: name, ratings, look and move set.
 * The Wrestler Select screen (Part 8) lists these. Create one per wrestler in Content/SteelCrown/Data/Profiles.
 */
UCLASS(BlueprintType)
class STEELCROWN_API UWrestlerProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	FText RingName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	FText Nickname;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	FText Hometown;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity")
	FText HeightAndWeight;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Identity", meta = (MultiLine = true))
	FText Bio;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ratings")
	FWrestlerAttributes Attributes;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Moves")
	TObjectPtr<UMoveSet> MoveSet;

	// Soft references: assets only load when this wrestler is actually used.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	TSoftObjectPtr<USkeletalMesh> Mesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	TSoftClassPtr<UAnimInstance> AnimClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	TSoftObjectPtr<UTexture2D> Portrait;

	/** False = must be unlocked in career mode (Part 9). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Unlocks")
	bool bUnlockedByDefault = true;
};
