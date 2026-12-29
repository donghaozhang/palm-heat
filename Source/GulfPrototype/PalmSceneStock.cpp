#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectIterator.h"

// Account for the assets a running level has actually attached to its
// components. Never load a package to answer this question. Run between
// takes, not during a performance sample.
namespace
{
struct FPalmStockUse
{
    int64 Bound = 0, Enabled = 0, OnScreen = 0;
};

void PalmSceneStock(const TArray<FString>& Folders, UWorld* World)
{
    if (!World || !World->IsGameWorld() || Folders.IsEmpty()) return;
    TMap<FString, FPalmStockUse> Counts;
    TMap<const UMaterialInterface*, TArray<FString>> Materials;
    const auto NameOf = [&Folders](const UObject* Asset) -> FString
    {
        if (!Asset) return {};
        const FString Name = Asset->GetOutermost()->GetName();
        for (const FString& Folder : Folders)
        {
            if (Folder.StartsWith(TEXT("/Game/")) && Name.StartsWith(Folder)) return Name;
        }
        return {};
    };
    const auto AddMaterial = [&](const UMaterialInterface* Look, TArray<FString>& Used)
    {
        if (!Look) return;
        if (!Materials.Contains(Look))
        {
            TArray<FString>& List = Materials.Add(Look);
            const UMaterialInterface* Source = Look;
            while (const auto* Dynamic = Cast<UMaterialInstanceDynamic>(Source)) Source = Dynamic->Parent;
            const FString Name = NameOf(Source);
            if (!Name.IsEmpty()) List.Add(Name);
            TArray<UTexture*> Textures;
            Look->GetUsedTextures(Textures);
            for (const UTexture* Texture : Textures)
            {
                const FString Id = NameOf(Texture);
                if (!Id.IsEmpty()) List.AddUnique(Id);
            }
        }
        for (const FString& Id : Materials.FindChecked(Look)) Used.AddUnique(Id);
    };
    const auto Add = [&](const TArray<FString>& Used, int32 Instances, bool bEnabled, bool bRecent)
    {
        for (const FString& Name : Used)
        {
            FPalmStockUse& Use = Counts.FindOrAdd(Name);
            Use.Bound += Instances;
            if (bEnabled) Use.Enabled += Instances;
            // A renderer timestamp belongs to the component. It does
            // not tell us which instance or individual material was seen.
            if (bEnabled && bRecent) ++Use.OnScreen;
        }
    };
    for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
    {
        const auto* Part = *It;
        if (Part->GetWorld() != World || !Part->IsRegistered() || !Part->GetOwner() || !Part->GetStaticMesh()) continue;
        const auto* Group = Cast<UInstancedStaticMeshComponent>(Part);
        const int32 Instances = Group ? Group->GetInstanceCount() : 1;
        if (Instances < 1) continue;
        TArray<FString> Used;
        const FString Mesh = NameOf(Part->GetStaticMesh());
        if (!Mesh.IsEmpty()) Used.Add(Mesh);
        const int32 Slots = Part->GetNumMaterials();
        for (int32 I = 0; I < Slots; ++I) AddMaterial(Part->GetMaterial(I), Used);
        const float Last = Part->GetLastRenderTimeOnScreen();
        Add(Used, Instances, Part->IsVisible() && !Part->GetOwner()->IsHidden(),
            Last > 0.f && FMath::Abs(World->GetTimeSeconds() - Last) <= .25);
    }
    for (TObjectIterator<UDecalComponent> It; It; ++It)
    {
        if (It->GetWorld()!=World || !It->IsRegistered() || !It->GetOwner()) continue;
        TArray<FString> Used;
        AddMaterial(It->GetDecalMaterial(), Used);
        Add(Used, 1, It->IsVisible() && !It->GetOwner()->IsHidden(), false);
    }
    TArray<FString> Names;
    Counts.GetKeys(Names);
    Names.Sort();
    for (const FString& Name : Names)
    {
        const FPalmStockUse& Use = Counts.FindChecked(Name);
        UE_LOG(LogTemp, Display, TEXT("PALM_SCENE_STOCK item=%s bound=%lld enabled=%lld recent_components=%lld"),
            *Name, Use.Bound, Use.Enabled, Use.OnScreen);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_SCENE_STOCK done=%d"), Names.Num());
}

FAutoConsoleCommandWithWorldAndArgs CmdPalmSceneStock(TEXT("palm.Scene.Stock"),
    TEXT("List attached static meshes, materials and textures under the specified content folders."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&PalmSceneStock));
}
#endif
