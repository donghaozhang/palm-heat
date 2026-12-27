#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PalmWorldInstances.generated.h"

class UHierarchicalInstancedStaticMeshComponent;

UCLASS()
class GULFPROTOTYPE_API APalmWorldInstances : public AActor
{
    GENERATED_BODY()

public:
    APalmWorldInstances();
    virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* Instigator, AActor* Source) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Palm Heat")
    TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Instances;
};

/** The last but one argument of BatchUpdateInstancesTransforms for whatever is moved in every frame: false. The changed places go to the renderer by themselves, and the
 *  bounds with them; true takes the whole part out of the scene and builds it anew, every frame, with its draw commands and whether it was hidden the frame before.
 *  The places, the numbers and the shadows are the same either way. palm.Instances.Quick 0: true, as before. Game thread only. */
GULFPROTOTYPE_API bool PalmInstancesAnew();
