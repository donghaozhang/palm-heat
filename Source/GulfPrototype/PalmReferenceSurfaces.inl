#include "PalmCarWreck.h"
#include "PalmRoadDetail.h"
#include "PalmVehicle.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/StrongObjectPtr.h"

struct FDetailGround
{
    float WalkAlbedo = .693f;
    float RoadAlbedo = .6672f;
    float RoadRoughness = .74f;
    float WalkNormal = .6f;
    float SeaSpecular = -1.f, SeaRoughness = .1f;       // what the sea mirrors at a flat angle; below 0 the sea stays as it is

    struct FSlot
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        int32 Index;
        TStrongObjectPtr<UMaterialInterface> Before;
        TWeakObjectPtr<UMaterialInstanceDynamic> After;
    };

    struct FCarValues
    {
        FName Scalar;
        float Value = 0.f;
        FLinearColor Color = FLinearColor::White;
        bool bPaint = false;
    };

    TArray<FSlot> Slots;
    TMap<TWeakObjectPtr<UMaterialInterface>, TStrongObjectPtr<UMaterialInstanceDynamic>> Ground;
    TMap<TWeakObjectPtr<UMaterialInstanceDynamic>, FCarValues> CarValues;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> HiddenGlows;
    TWeakObjectPtr<APalmVehicle> Ronin;
    double NextSearch = 0.;
    int32 NumParts = -1;
    int32 Stage = 0;
    bool bBent = false;

    static UMaterialInterface* Base(UMaterialInterface* Material)
    {
        auto* MID = Cast<UMaterialInstanceDynamic>(Material);
        return MID ? MID->Parent.Get() : Material;
    }

    void Replace(UStaticMeshComponent& Mesh, int32 Index, UMaterialInstanceDynamic* MID)
    {
        UMaterialInterface* Before = Mesh.OverrideMaterials.IsValidIndex(Index) ? Mesh.OverrideMaterials[Index].Get() : nullptr;
        Slots.Add({&Mesh, Index, TStrongObjectPtr<UMaterialInterface>(Before), MID});
        Mesh.SetMaterial(Index, MID);
    }

    UMaterialInstanceDynamic* GroundMaterial(UMaterialInterface* Parent)
    {
        if (!Parent) return nullptr;
        if (auto* Found = Ground.Find(Parent)) return Found->Get();
        const FString Name = Parent->GetName();
        const bool bWalk = Name.Contains(TEXT("MI_Sidewalk01_Red")) || Name.Contains(TEXT("MI_SidewalkTrim")) || Name.Contains(TEXT("MI_Curbs01"));
        const bool bRoad = Name.Contains(TEXT("RoadAsphalt"));
        const bool bSea = SeaSpecular >= 0.f && Name == TEXT("MI_Ocean");
        if (bRoad && Name.Contains(TEXT("Light")) && !Name.EndsWith(TEXT("_WT")))
        {
            if (auto* Dark = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBeachStrip/Materials/Tileable/Roads/MI_RoadAsphalt_01.MI_RoadAsphalt_01")))
            {
                auto* Replacement = GroundMaterial(Dark);
                Ground.Add(Parent, TStrongObjectPtr<UMaterialInstanceDynamic>(Replacement));
                return Replacement;
            }
        }
        auto* MID = (bWalk || bRoad || bSea) ? UMaterialInstanceDynamic::Create(Parent, nullptr) : nullptr;
        Ground.Add(Parent, TStrongObjectPtr<UMaterialInstanceDynamic>(MID));
        if (!MID) return nullptr;
        if (bSea)
        {
            MID->SetScalarParameterValue(TEXT("Water Fresnel Specular"), SeaSpecular);
            MID->SetScalarParameterValue(TEXT("Water Fresnel Roughness"), SeaRoughness);
            return MID;
        }
        if (bWalk || Name.Contains(TEXT("MI_RoadAsphalt_Light_WT")))
        {
            const float K = bWalk ? WalkAlbedo : RoadAlbedo;
            MID->SetVectorParameterValue(TEXT("Albedo Color"), FLinearColor(K, K, K, 1.f));
        }
        else MID->SetScalarParameterValue(TEXT("Vertex Roughness Multiply"), RoadRoughness);
        if (bWalk)
        {
            MID->SetScalarParameterValue(TEXT("Normal Intensity"), WalkNormal * UPalmRoadDetail::Joints());
            MID->SetScalarParameterValue(TEXT("Detail Normal Intensity"), WalkNormal);
        }
        return MID;
    }

    void Apply(ULevel& Level)
    {
        for (AActor* Actor : Level.Actors)
        {
            if (!IsValid(Actor)) continue;
            TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
            for (auto* Mesh : Meshes)
            {
                const int32 Count = Mesh->GetNumMaterials();
                for (int32 Index = 0; Index < Count; ++Index)
                {
                    auto* Current = Mesh->GetMaterial(Index);
                    auto* MID = GroundMaterial(Base(Current));
                    if (MID && MID != Current) Replace(*Mesh, Index, MID);
                }
            }
        }
    }

    void FinishCar(UStaticMeshComponent& Mesh, UStaticMeshComponent* CopiedFrom)
    {
        for (int32 Index = 0; Index < Mesh.GetNumMaterials(); ++Index)
        {
            auto* Current = Mesh.GetMaterial(Index);
            auto* Parent = Base(Current);
            if (!Parent) continue;
            const FName Name = Parent->GetFName();
            if (Name == TEXT("M_PalmGlow") && Mesh.GetRelativeLocation().X < -150. && !Mesh.bHiddenInGame)
            {
                HiddenGlows.AddUnique(&Mesh);
                Mesh.SetHiddenInGame(true);
            }
            const bool bPaint = Name == TEXT("MI_Paint_Ronin");
            const bool bRear = Name == TEXT("MI_Pack_Muscle_DarkGlass");
            if (!bPaint && !bRear && Name != TEXT("MI_Pack_Glass")) continue;
            auto* MID = Cast<UMaterialInstanceDynamic>(Current);
            if (!MID)
            {
                MID = UMaterialInstanceDynamic::Create(Parent, &Mesh);
                if (!MID) continue;
                Replace(Mesh, Index, MID);
            }
            const FName Scalar = bPaint ? TEXT("Clear Coat Top Roughness") : TEXT("Transparency Lerp A");
            if (!CarValues.Contains(MID))
            {
                FCarValues Old;
                Old.Scalar = Scalar;
                Old.bPaint = bPaint;
                Old.Value = MID->K2_GetScalarParameterValue(Scalar);
                if (bPaint) Old.Color = MID->K2_GetVectorParameterValue(TEXT("Car Paint Color"));
                if (CopiedFrom)
                {
                    auto* Source = Cast<UMaterialInstanceDynamic>(CopiedFrom->GetMaterial(Index));
                    if (const auto* Original = CarValues.Find(Source)) Old = *Original;
                }
                CarValues.Add(MID, Old);
            }
            if (bPaint)
            {
                MID->SetScalarParameterValue(Scalar, bBent ? .19f : .08f);
                MID->SetVectorParameterValue(TEXT("Car Paint Color"),
                    bBent ? FLinearColor(.072f, .029f, .151f, 0.f) : FLinearColor(.068f, .027f, .146f, 0.f));
            }
            else MID->SetScalarParameterValue(Scalar, bRear ? .20f : .27f);
        }
    }

    void UpdateCar(UWorld& World)
    {
        if (!Ronin.IsValid())
        {
            if (World.GetTimeSeconds() < NextSearch) return;
            NextSearch = World.GetTimeSeconds() + 1.;
            for (TActorIterator<APalmVehicle> It(&World); It; ++It)
            {
                if (It->GetDisplayName() != TEXT("Ronin")) continue;
                Ronin = *It;
                NumParts = -1;
                bBent = false;
                break;
            }
            if (!Ronin.IsValid()) return;
        }
        auto* Wreck = UPalmCarWreck::In(&World);
        const bool bActive = Wreck && Wreck->Is(*Ronin);
        const int32 NewStage = bActive ? Wreck->GetStage() + Wreck->TailStage : 0;
        const int32 Count = Ronin->GetComponents().Num();
        if (Count == NumParts && NewStage == Stage) return;
        NumParts = Count;
        Stage = NewStage;
        bBent |= Stage > 0;
        TInlineComponentArray<UStaticMeshComponent*> Meshes(Ronin.Get());
        if (!bBent)
        {
            for (auto* Mesh : Meshes)
            {
                auto* Overlay = Base(Mesh->GetOverlayMaterial());
                if (Overlay && (Overlay->GetFName() == TEXT("M_RoninWear") || Overlay->GetFName() == TEXT("M_LB_CarDust"))) bBent = true;
            }
        }
        const auto* Lamp = bActive ? &Wreck->PartsOf[FPalmCarWreckOne::LampL] : nullptr;
        for (auto* Mesh : Meshes)
            FinishCar(*Mesh, Lamp && Lamp->Comp.Get() == Mesh ? Lamp->From.Get() : nullptr);
    }

    void Restore()
    {
        for (auto Glow : HiddenGlows)
            if (Glow.IsValid()) Glow->SetHiddenInGame(false);
        for (const auto& Entry : CarValues)
        {
            auto* MID = Entry.Key.Get();
            if (!MID) continue;
            const auto& Old = Entry.Value;
            MID->SetScalarParameterValue(Old.Scalar, Old.Value);
            if (Old.bPaint) MID->SetVectorParameterValue(TEXT("Car Paint Color"), Old.Color);
        }
        for (const FSlot& Slot : Slots)
        {
            auto* Mesh = Slot.Mesh.Get();
            auto* MID = Slot.After.Get();
            if (!Mesh || !MID || Mesh->GetMaterial(Slot.Index) != MID) continue;
            if (auto* Old = CarValues.Find(MID))
            {
                if (MID->ScalarParameterValues.Num() > 1 || MID->VectorParameterValues.Num() > int32(Old->bPaint)) continue;
            }
            Mesh->SetMaterial(Slot.Index, Slot.Before.Get());
        }
        Slots.Empty();
        Ground.Empty();
        CarValues.Empty();
        HiddenGlows.Empty();
        Ronin.Reset();
        NextSearch = 0.;
    }
};
