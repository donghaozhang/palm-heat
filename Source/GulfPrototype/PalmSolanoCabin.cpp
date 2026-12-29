#include "PalmSolanoCabin.h"

#include "PalmCabinDress.h"
#include "PalmCarPaint.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
constexpr int32 Slots = 2, MapsEach = 3;

// The slot of the body, how far its picture was written brighter than it is (LIFT in solano_cabin.py) taken back, and how it is called in the pack: 0 the seats, 1 the black trim.
struct FSolanoSlot { const TCHAR* Name; FLinearColor Tint; };
const FSolanoSlot SolanoSlots[Slots] = { {TEXT("A1_SeatTan"), FLinearColor::White}, {TEXT("A1_Trim"), FLinearColor(.125f, .125f, .125f)} };

struct FSolanoStore
{
    TSharedPtr<PalmCabin::FPack, ESPMode::ThreadSafe> Pack;        // from the worker until the first car is dressed
    TStrongObjectPtr<UTexture2D> Maps[Slots][MapsEach];
    TStrongObjectPtr<UMaterialInstanceDynamic> Fine[Slots];        // nothing in them belongs to one car: all of them share these
    struct FBody
    {
        TWeakObjectPtr<UStaticMeshComponent> Of;
        TStrongObjectPtr<UMaterialInterface> Was[Slots];
        bool bOn = false, bDented = false;
    };
    TArray<FBody> Bodies;
    bool bReady = false, bGivenUp = false;

    bool Ready()
    {
        if (bReady || bGivenUp) return bReady;
        bGivenUp = true;
        UMaterialInterface* const Solid = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), nullptr, LOAD_NoWarn | LOAD_Quiet);
        if (!Pack.IsValid() || !Solid) return false;
        static const TCHAR* const Names[MapsEach] = { TEXT("Albedo"), TEXT("Normals"), TEXT("SurfaceMask") };
        for (int32 S = 0; S < Slots; ++S)
        {
            UMaterialInstanceDynamic* const Skin = UMaterialInstanceDynamic::Create(Solid, GetTransientPackage());
            if (!Skin) return false;
            Fine[S].Reset(Skin);
            for (int32 M = 0; M < MapsEach; ++M)
            {
                Maps[S][M].Reset(PalmCabin::Hang(*Pack, S * MapsEach + M, M == 0));
                if (!Maps[S][M].IsValid()) return false;
                Skin->SetTextureParameterValue(Names[M], Maps[S][M].Get());
            }
            Skin->SetScalarParameterValue(TEXT("UseSurfaceMask"), 1.f);
            Skin->SetVectorParameterValue(TEXT("MaskMinimum"), FLinearColor(0.f, 0.f, 0.f, 0.f));
            Skin->SetVectorParameterValue(TEXT("MaskMaximum"), FLinearColor::White);
            Skin->SetScalarParameterValue(TEXT("Metallic"), 0.f);
            Skin->SetScalarParameterValue(TEXT("Roughness"), .6f);
            Skin->SetScalarParameterValue(TEXT("Opacity"), 1.f);
            Skin->SetVectorParameterValue(TEXT("Tint"), SolanoSlots[S].Tint);
            Skin->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
            Skin->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
            Skin->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor::Black);
        }
        Pack.Reset();
        bGivenUp = false;
        bReady = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_SOLANO_CABIN ready pictures=%d"), Slots * MapsEach);
        return true;
    }

    /** The colour and its picture, ours or those it came with, in a material that knows no more than these two. */
    void Tell(UMaterialInstanceDynamic& Plain, const FBody& Body, int32 S, bool bOurs) const
    {
        UTexture* Picture = Maps[S][0].Get();
        FLinearColor Tint = SolanoSlots[S].Tint;
        if (!bOurs && (!Body.Was[S]->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Albedo")), Picture) || !Body.Was[S]->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint))) return;
        Plain.SetTextureParameterValue(TEXT("Albedo"), Picture);
        Plain.SetVectorParameterValue(TEXT("Tint"), Tint);
    }
};
// Never taken down: at the end of the game the pictures are gone before it would be.
FSolanoStore& SolanoStore() { static FSolanoStore* const All = new FSolanoStore(); return *All; }

/** SetMaterial has the engine draw nothing at all until the pipelines of the new material are ready; this way the old one stays until then (PalmVehicleDamage.cpp). */
void PutSolano(UStaticMeshComponent& Body, int32 Slot, UMaterialInterface* Skin)
{
    if (Body.OverrideMaterials.Num() <= Slot) Body.OverrideMaterials.SetNumZeroed(Slot + 1);
    Body.OverrideMaterials[Slot] = Skin;
}
}

void PalmSolanoCabin::Read()
{
    FSolanoStore& All = SolanoStore();
    if (!All.bReady) All.Pack = PalmCabin::Open(TEXT("Solano.phb"), Slots * MapsEach);
}

void PalmSolanoCabin::Keep(UStaticMeshComponent& Body, bool bDented)
{
    check(IsInGameThread());
    FSolanoStore& All = SolanoStore();
    const bool bOn = FPalmCarSurface::IsOn();
    FSolanoStore::FBody* Mine = All.Bodies.FindByPredicate([&Body](const FSolanoStore::FBody& Each) { return Each.Of.Get() == &Body; });
    if (Mine ? Mine->bOn == bOn : !bOn || bDented) return;         // what a dented one came with, nobody knows any more
    if (!All.Ready()) return;
    int32 At[Slots];
    for (int32 S = 0; S < Slots; ++S)
        if ((At[S] = Body.GetMaterialIndex(SolanoSlots[S].Name)) == INDEX_NONE || !Body.GetMaterial(At[S])) return;
    if (!Mine)
    {
        All.Bodies.RemoveAllSwap([](const FSolanoStore::FBody& Each) { return !Each.Of.IsValid(); });
        Mine = &All.Bodies.AddDefaulted_GetRef();
        Mine->Of = &Body;
        for (int32 S = 0; S < Slots; ++S) Mine->Was[S].Reset(Body.GetMaterial(At[S]));
    }
    Mine->bOn = bOn;
    for (int32 S = 0; S < Slots; ++S)
    {
        if (!bDented) PutSolano(Body, At[S], bOn ? static_cast<UMaterialInterface*>(All.Fine[S].Get()) : Mine->Was[S].Get());
        else if (UMaterialInstanceDynamic* const Bent = Cast<UMaterialInstanceDynamic>(Body.GetMaterial(At[S]))) All.Tell(*Bent, *Mine, S, bOn);
    }
    if (bDented) return;
    Body.PrecachePSOs();
    if (!Body.IsPSOPrecaching()) Body.MarkRenderStateDirty();
}

void PalmSolanoCabin::Yield(UStaticMeshComponent& Body)
{
    FSolanoStore& All = SolanoStore();
    FSolanoStore::FBody* const Mine = All.Bodies.FindByPredicate([&Body](const FSolanoStore::FBody& Each) { return Each.Of.Get() == &Body; });
    if (!Mine || !Mine->bOn || Mine->bDented) return;
    Mine->bDented = true;
    for (int32 S = 0; S < Slots; ++S)
    {
        const int32 At = Body.GetMaterialIndex(SolanoSlots[S].Name);
        if (At == INDEX_NONE || Body.GetMaterial(At) != All.Fine[S].Get()) continue;
        // One of the old kind with the new picture: the materials of the dents know that kind, and copy it.
        UMaterialInstanceDynamic* const Plain = UMaterialInstanceDynamic::Create(Mine->Was[S].Get(), &Body);
        All.Tell(*Plain, *Mine, S, true);
        PutSolano(Body, At, Plain);
    }
}
