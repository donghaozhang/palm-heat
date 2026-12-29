#include "PalmPaintScar.h"
#include "PalmCarWreck.h"
#include "PalmCityState.h"
#include "PalmDent.h"
#include "PalmPaintScarShape.h"
#include "PalmPicture.h"
#include "PalmVehicle.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "Tasks/Task.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
int32 GPaintScar = 1;
FAutoConsoleVariableRef CVarPaintScar(TEXT("palm.PaintScar"), GPaintScar,
    TEXT("1: a bullet that hits the lacquer of a car whose metal does not bend leaves bare metal, primer and a flaked rim there. 0: it leaves nothing, as before."), ECVF_Default);
FAutoConsoleCommandWithWorldAndArgs CmdPaintScar(TEXT("palm.PaintScar.Status"), TEXT("One line for each mark of a bullet in lacquer: on which piece, where, and how far it is from where it was laid."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { UPalmPaintScar::Say(World); }));

constexpr int32 MostScars = 24, MostCars = 12, MostShots = 32, Field = 256;
constexpr float FadeSeconds = .6f, FarAway = 4200.f, Rim = .94f;

using PalmScar::V3;
static_assert(sizeof(V3) == sizeof(FVector3f), "both are three floats");
V3 To(const FVector& P) { return { float(P.X), float(P.Y), float(P.Z) }; }
FVector3f Of(const V3& P) { return FVector3f(P.X, P.Y, P.Z); }

/** What is lacquered says the mesh as it was made, not what it wears by now: a damaged car wears other materials. Only yes or no is asked, never for a colour. */
uint8 KindOf(const FStaticMaterial& M)
{
    const FString Slot = M.MaterialSlotName.ToString();
    if (Slot == TEXT("Calima_11") || Slot == TEXT("Calima_10")) return PalmScar::Lacquer;
    if (Slot.StartsWith(TEXT("Calima_"))) return Slot == TEXT("Calima_01") ? PalmScar::Glass : PalmScar::Other;
    const UMaterial* const Master = M.MaterialInterface ? M.MaterialInterface->GetMaterial() : nullptr;
    const FString Name = (Master ? Master->GetName() : FString()) + (M.MaterialInterface ? M.MaterialInterface->GetName() : FString()) + Slot;
    if (Name.Contains(TEXT("Glass")) || Name.Contains(TEXT("Glaz")) || Name.Contains(TEXT("Window"))) return PalmScar::Glass;
    FLinearColor Any;
    return M.MaterialInterface && M.MaterialInterface->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Car Paint Color")), Any) ? PalmScar::Lacquer : PalmScar::Other;
}
}

/** One mesh as it was built, to be read beside the game. */
struct UPalmPaintScar::FForm
{
    TWeakObjectPtr<UStaticMesh> Key;
    TStrongObjectPtr<UStaticMesh> Mesh;             // until it has been read
    FString Name;
    TArray<V3> At, Facing;
    TArray<uint32> Index;
    TArray<uint8> Kinds, Slots, Kind;               // of each slot; slot and kind of each face
    bool bNone = false;
    UE::Tasks::FTask Work;
    PalmScar::FSoup Soup() const { return { At.GetData(), Facing.GetData(), Index.GetData(), Kind.GetData(), Kind.Num() }; }
};

struct UPalmPaintScar::FShot
{
    TWeakObjectPtr<APalmVehicle> Car;
    TWeakObjectPtr<UStaticMeshComponent> Pieces[3];
    TSharedPtr<FForm> Forms[3];
    V3 From[3], Way[3];                             // as each piece stood when it was hit, in its own space
    float Reach = 0.f, Wheel = -1.f;
    uint32 Seed = 0, Number = 0;
    // What came of it.
    int32 Piece = INDEX_NONE, Slot = INDEX_NONE;
    uint8 Kind = PalmScar::Other;
    bool bLaid = false, bUnread = false;
    PalmScar::FMet Met;
    TSharedPtr<PalmScar::FSheet> Sheet;
    UE::Tasks::FTask Work;
};

struct UPalmPaintScar::FScar { TSharedPtr<PalmScar::FSheet> Sheet; uint32 Number = 0; float Left = 1.f; bool bGoes = false; };

struct UPalmPaintScar::FOne
{
    struct FCoat { TWeakObjectPtr<UStaticMeshComponent> Piece, Part; TArray<FScar> Scars; bool bDue = false; };
    TWeakObjectPtr<APalmVehicle> Car;
    FCoat Coats[3];
    double LaidAt = -10.;
};

struct UPalmPaintScar::FPaints { PalmPicture::FSizes Colour, Lean, Mask; UE::Tasks::FTask Work; };

TSharedPtr<UPalmPaintScar::FForm> UPalmPaintScar::FormOf(UStaticMesh* Mesh)
{
    if (!Mesh) return nullptr;
    for (const TSharedPtr<FForm>& Each : Forms) if (Each->Key.Get() == Mesh) return Each;
    const TSharedPtr<FForm> F = MakeShared<FForm>();
    Forms.Add(F);
    F->Key = Mesh;
    F->Name = Mesh->GetName();
    for (const FStaticMaterial& M : Mesh->GetStaticMaterials()) F->Kinds.Add(KindOf(M));
    const FStaticMeshRenderData* const Data = Mesh->GetRenderData();
    const FStaticMeshLODResources* const Lod = Data && Data->LODResources.Num() ? &Data->LODResources[0] : nullptr;
    // A packaged game keeps the corners in memory only for the meshes that say so.
    const bool bCan = Lod && Lod->VertexBuffers.PositionVertexBuffer.GetVertexData() && Lod->VertexBuffers.StaticMeshVertexBuffer.GetTangentData() && Lod->IndexBuffer.GetNumIndices() > 0 &&
        (!FPlatformProperties::RequiresCookedData() || (Lod->VertexBuffers.PositionVertexBuffer.GetAllowCPUAccess() && Lod->IndexBuffer.GetAllowCPUAccess()));
    if (!bCan)
    {
        F->bNone = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_SCAR source mesh=%s readable=0: no marks on it"), *F->Name);
        return F;
    }
    F->Mesh.Reset(Mesh);
    F->Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [F, Lod]
    {
        const FPositionVertexBuffer& Pos = Lod->VertexBuffers.PositionVertexBuffer;
        const FStaticMeshVertexBuffer& Tan = Lod->VertexBuffers.StaticMeshVertexBuffer;
        const FIndexArrayView All = Lod->IndexBuffer.GetArrayView();
        const int32 Many = int32(Pos.GetNumVertices());
        F->At.SetNumUninitialized(Many); F->Facing.SetNumUninitialized(Many);
        for (int32 I = 0; I < Many; ++I)
        {
            const FVector3f P = Pos.VertexPosition(I);
            const FVector4f N = Tan.VertexTangentZ(I);
            F->At[I] = { P.X, P.Y, P.Z }; F->Facing[I] = { N.X, N.Y, N.Z };
        }
        for (const FStaticMeshSection& Section : Lod->Sections)
            for (uint32 T = 0; T < Section.NumTriangles; ++T)
            {
                for (uint32 K = 0; K < 3; ++K) F->Index.Add(All[Section.FirstIndex + 3 * T + K]);
                F->Slots.Add(uint8(Section.MaterialIndex));
                F->Kind.Add(F->Kinds.IsValidIndex(Section.MaterialIndex) ? F->Kinds[Section.MaterialIndex] : uint8(PalmScar::Other));
            }
    });
    return F;
}

void UPalmPaintScar::Struck(APalmVehicle& Car, const FVector& At, const FVector& Way)
{
    UPalmPaintScar* const S = Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmPaintScar>() : nullptr;
    const FVector Dir = Way.GetSafeNormal();
    if (!S || !GPaintScar || S->bFailed || Dir.IsNearlyZero() || S->Shots.Num() >= MostShots) return;
    const FPalmCarMetal Metal = UPalmCarWreck::MetalOf(Car);
    if (!Metal.Model || (Metal.bBends && UPalmDents::In(&Car))) return;            // its metal has holes of its own
    const FVector From = At - Dir * 45.;
    const TSharedPtr<FShot> Shot = MakeShared<FShot>();
    Shot->Car = &Car;
    Shot->Reach = 240.f;
    Shot->Number = ++S->Count;
    Shot->Seed = Shot->Number * 7919u + Car.GetUniqueID();
    TArray<UE::Tasks::FTask, TInlineAllocator<3>> First;
    for (int32 I = 0; I < 3; ++I)
    {
        UStaticMeshComponent* const Piece = Metal.Pieces[I];
        Shot->Forms[I] = Piece ? S->FormOf(Piece->GetStaticMesh()) : nullptr;
        if (!Shot->Forms[I]) continue;
        // Its scale is one: the pieces are only turned and moved.
        const FTransform& Place = Piece->GetComponentTransform();
        Shot->Pieces[I] = Piece;
        Shot->From[I] = To(Place.InverseTransformPosition(From));
        Shot->Way[I] = To(Place.InverseTransformVectorNoScale(Dir));
        Shot->bUnread |= Shot->Forms[I]->bNone;
        if (Shot->Forms[I]->Work.IsValid()) First.Add(Shot->Forms[I]->Work);
    }
    if (Shot->bUnread) return;
    for (USceneComponent* const Child : Metal.Model->GetAttachChildren())
    {
        const UStaticMeshComponent* const Wheel = Cast<UStaticMeshComponent>(Child);
        if (!Wheel || !Wheel->GetStaticMesh() || !Wheel->GetName().StartsWith(TEXT("Wheel"))) continue;
        const FBox Box = Wheel->GetStaticMesh()->GetBoundingBox();
        const FTransform& Place = Wheel->GetComponentTransform();
        const float Far = PalmScar::Drum(To(Place.InverseTransformPosition(From)), To(Place.InverseTransformVectorNoScale(Dir)), To(Box.GetCenter()), float(Box.GetExtent().Z), float(Box.GetExtent().Y));
        if (Far >= 0.f && (Shot->Wheel < 0.f || Far < Shot->Wheel)) Shot->Wheel = Far;
    }
    Shot->Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Shot]
    {
        Shot->Met.Far = Shot->Reach;
        for (int32 I = 0; I < 3; ++I)
        {
            PalmScar::FMet One;
            if (!Shot->Forms[I] || !PalmScar::Meet(Shot->Forms[I]->Soup(), nullptr, 0, Shot->From[I], Shot->Way[I], Shot->Met.Far, One)) continue;
            Shot->Met = One; Shot->Piece = I;
        }
        if (Shot->Piece == INDEX_NONE) return;
        const FForm& Form = *Shot->Forms[Shot->Piece];
        Shot->Kind = Form.Kind[Shot->Met.Face]; Shot->Slot = Form.Slots[Shot->Met.Face];
        if (Shot->Kind != PalmScar::Lacquer || (Shot->Wheel >= 0.f && Shot->Wheel < Shot->Met.Far)) return;
        TArray<int32> Near;
        Near.SetNumUninitialized(16384);
        Shot->Sheet = MakeShared<PalmScar::FSheet>();
        Shot->bLaid = PalmScar::Lay(Form.Soup(), Shot->Met, Shot->Seed, Near.GetData(), Near.Num(), *Shot->Sheet);
    }, First);
    S->Shots.Add(Shot);
}

void UPalmPaintScar::Arrive(FShot& Shot)
{
    APalmVehicle* const Car = Shot.Car.Get();
    UStaticMeshComponent* const Piece = Shot.Piece == INDEX_NONE ? nullptr : Shot.Pieces[Shot.Piece].Get();
    const bool bWheel = Shot.Wheel >= 0.f && (Shot.Piece == INDEX_NONE || Shot.Wheel < Shot.Met.Far);
    if (!Car || !Piece || !Shot.bLaid)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_SCAR none car=%s piece=%s slot=%d why=%s"), *GetNameSafe(Car), *GetNameSafe(Piece), Shot.Slot,
            bWheel ? TEXT("wheel") : !Piece ? TEXT("past_it") : Shot.Kind == PalmScar::Glass ? TEXT("glass") : Shot.Kind == PalmScar::Other ? TEXT("not_lacquer") : TEXT("too_narrow"));
        return;
    }
    if (Piece->GetStaticMesh() != Shot.Forms[Shot.Piece]->Key.Get()) return;           // it wears another mesh by now
    TSharedPtr<FOne> One;
    for (const TSharedPtr<FOne>& Each : Cars) if (Each->Car.Get() == Car) One = Each;
    if (!One)
    {
        if (Cars.Num() >= MostCars) { Undress(*Cars[0]); Cars.RemoveAt(0); }
        One = MakeShared<FOne>();
        One->Car = Car;
        Cars.Add(One);
    }
    FOne::FCoat& Coat = One->Coats[Shot.Piece];
    if (Coat.Piece.Get() != Piece) { Coat.Scars.Reset(); Coat.Piece = Piece; }
    for (const FScar& Scar : Coat.Scars) PalmScar::Cover(*Scar.Sheet, *Shot.Sheet);
    FScar& New = Coat.Scars.AddDefaulted_GetRef();
    New.Sheet = Shot.Sheet; New.Number = Shot.Number;
    Coat.bDue = true;
    // Of too many the oldest goes, and not from one frame to the next.
    int32 Many = 0;
    FScar* Oldest = nullptr;
    for (FOne::FCoat& Each : One->Coats)
        for (FScar& Scar : Each.Scars)
        {
            if (Scar.bGoes) continue;
            ++Many;
            if (!Oldest || Scar.Number < Oldest->Number) Oldest = &Scar;
        }
    if (Many > MostScars && Oldest) Oldest->bGoes = true;
    const PalmScar::FSheet& Is = *Shot.Sheet;
    UE_LOG(LogTemp, Display, TEXT("PALM_SCAR car=%s piece=%s slot=%d at=(%.2f,%.2f,%.2f) out=(%.2f,%.2f,%.2f) lift_cm=%.3f..%.3f wide_cm=%.1f faces=%d/%d scars=%d"), *Car->GetName(), *Piece->GetName(), Shot.Slot,
        Is.Middle.X, Is.Middle.Y, Is.Middle.Z, Is.Out.X, Is.Out.Y, Is.Out.Z, Is.Least, Is.Most, Is.Wide, Is.Faces, Is.Wanted, FMath::Min(Many, MostScars));
}

// The pictures are drawn once, beside the game: four marks in one sheet, their colours, their lean, and metal, openness and smoothness.
bool UPalmPaintScar::Dress()
{
    if (Skin) return true;
    if (!Paints)
    {
        Paints = MakeShared<FPaints>();
        Paints->Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [P = Paints]
        {
            constexpr int32 Size = 2 * Field;
            const float Dot = 2.f / Field / Rim * PalmScar::Reach;          // cm
            TArray<PalmScar::FLook> Looks;
            Looks.SetNumUninitialized(Size * Size);
            for (int32 Y = 0; Y < Size; ++Y)
                for (int32 X = 0; X < Size; ++X)
                    Looks[Y * Size + X] = PalmScar::Look(X / Field + 2 * (Y / Field), ((X % Field + .5f) * 2.f / Field - 1.f) / Rim, ((Y % Field + .5f) * 2.f / Field - 1.f) / Rim);
            TArray<FColor> Colour, Lean, Mask;
            Colour.SetNumUninitialized(Size * Size); Lean.SetNumUninitialized(Size * Size); Mask.SetNumUninitialized(Size * Size);
            const auto Byte = [](float V) { return uint8(FMath::Clamp(V, 0.f, 1.f) * 255.f + .5f); };
            for (int32 Y = 0; Y < Size; ++Y)
                for (int32 X = 0; X < Size; ++X)
                {
                    const int32 I = Y * Size + X, L = X % Field ? I - 1 : I, R = X % Field < Field - 1 ? I + 1 : I, T = Y % Field ? I - Size : I, B = Y % Field < Field - 1 ? I + Size : I;
                    const PalmScar::FLook& Is = Looks[I];
                    const FVector3f N = FVector3f((Looks[L].High - Looks[R].High) / (2.f * Dot), (Looks[T].High - Looks[B].High) / (2.f * Dot), 1.f).GetSafeNormal();
                    Colour[I] = FLinearColor(Is.R, Is.G, Is.B).ToFColor(true);
                    Lean[I] = FColor(Byte(N.X * .5f + .5f), Byte(N.Y * .5f + .5f), Byte(N.Z * .5f + .5f), 255);
                    Mask[I] = FColor(Byte(Is.Metal), Byte(Is.Open), 0, Byte(Is.Smooth));          // metal, openness, and how smooth it is
                }
            PalmPicture::Shrink(MoveTemp(Colour), Size, Size, PalmPicture::EUse::Colour, P->Colour);
            PalmPicture::Shrink(MoveTemp(Lean), Size, Size, PalmPicture::EUse::Data, P->Lean);
            PalmPicture::Shrink(MoveTemp(Mask), Size, Size, PalmPicture::EUse::Data, P->Mask);
        });
    }
    if (!Paints->Work.IsCompleted()) return false;
    UMaterialInterface* const Solid = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    for (const PalmPicture::FSizes* const Each : { &Paints->Colour, &Paints->Lean, &Paints->Mask }) Pictures.Add(PalmPicture::Make(*Each, false));
    Paints.Reset();
    Skin = Solid && Pictures[0] && Pictures[1] && Pictures[2] ? UMaterialInstanceDynamic::Create(Solid, this) : nullptr;
    bFailed = !Skin;
    UE_LOG(LogTemp, Display, TEXT("PALM_SCAR ready=%d material=%d pictures=%d,%d,%d"), Skin ? 1 : 0, Solid ? 1 : 0, Pictures[0] ? 1 : 0, Pictures[1] ? 1 : 0, Pictures[2] ? 1 : 0);
    if (!Skin) return false;
    Skin->SetTextureParameterValue(TEXT("Albedo"), Pictures[0]);
    Skin->SetTextureParameterValue(TEXT("Normals"), Pictures[1]);
    Skin->SetTextureParameterValue(TEXT("SurfaceMask"), Pictures[2]);
    Skin->SetScalarParameterValue(TEXT("UseSurfaceMask"), 1.f);
    Skin->SetScalarParameterValue(TEXT("Metallic"), 1.f);
    Skin->SetScalarParameterValue(TEXT("Roughness"), .55f);
    Skin->SetScalarParameterValue(TEXT("Opacity"), 1.f);
    Skin->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
    Skin->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
    Skin->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor::Black);
    Soak();
    return true;
}

/** The same rain that beads on the lacquer round it: wet primer is darker, and both shine. */
void UPalmPaintScar::Soak()
{
    const FPalmCityState& City = PalmCity::Now(GetWorld());
    const float Wet = FMath::RoundToFloat(FMath::Clamp(FMath::Max(City.Rain * 1.4f, City.Wet * .8f), 0.f, 1.f) * 16.f) / 16.f;
    if (!Skin || Wet == Soaked) return;
    Soaked = Wet;
    const float Dark = 1.f - .28f * Wet;
    Skin->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Dark, Dark, Dark, 1.f));
    Skin->SetVectorParameterValue(TEXT("MaskMinimum"), FLinearColor(0.f, 0.f, 0.f, .66f * Wet));
    Skin->SetVectorParameterValue(TEXT("MaskMaximum"), FLinearColor(1.f, 1.f, 1.f, 1.f));
}

// All marks on one piece are one mesh in the space of that piece, on a component that sits on it without any offset: there is nothing that could slip.
void UPalmPaintScar::Lay(FOne& One, int32 Which)
{
    FOne::FCoat& Coat = One.Coats[Which];
    Coat.bDue = false;
    UStaticMeshComponent* const Piece = Coat.Piece.Get();
    UStaticMeshComponent* Part = Coat.Part.Get();
    if (!Piece || Coat.Scars.IsEmpty())
    {
        if (Part) Part->DestroyComponent();
        Coat.Part.Reset();
        return;
    }
    FMeshDescription Model;
    FStaticMeshAttributes Data(Model);
    Data.Register();
    Data.GetVertexInstanceUVs().SetNumChannels(1);
    auto P = Data.GetVertexPositions();
    auto N = Data.GetVertexInstanceNormals();
    auto T = Data.GetVertexInstanceTangents();
    auto H = Data.GetVertexInstanceBinormalSigns();
    auto Uv = Data.GetVertexInstanceUVs();
    auto Ink = Data.GetVertexInstanceColors();
    const FPolygonGroupID Group = Model.CreatePolygonGroup();
    Data.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("PalmScar");
    TArray<const PalmScar::FSheet*, TInlineAllocator<MostScars + 1>> All;
    for (const FScar& Scar : Coat.Scars) All.Add(Scar.Sheet.Get());
    for (int32 Nth = 0; Nth < Coat.Scars.Num(); ++Nth)
    {
        const FScar& Scar = Coat.Scars[Nth];
        const PalmScar::FSheet& S = *Scar.Sheet;
        const float Rise = PalmScar::Rise(All.GetData(), All.Num(), Nth);
        TArray<FVertexInstanceID, TInlineAllocator<PalmScar::FSheet::MostCorners>> Made;
        Made.Init(FVertexInstanceID(INDEX_NONE), S.Corners);
        const FVector2f Cell(float(S.Field & 1), float(S.Field >> 1));
        for (int32 F = 0; F < S.Faces; ++F)
        {
            FVertexInstanceID Face[3];
            for (int32 K = 0; K < 3; ++K)
            {
                const int32 I = S.Face[3 * F + K];
                if (Made[I].GetValue() == INDEX_NONE)
                {
                    // One that goes draws together towards its middle.
                    const FVector3f Out = Of(S.Facing[I]), Along = Of(S.Along);
                    const FVertexID At = Model.CreateVertex();
                    P[At] = FMath::Lerp(Of(S.At[0]), Of(S.At[I]), Scar.Left) + Out * Rise;
                    Made[I] = Model.CreateVertexInstance(At);
                    N[Made[I]] = Out;
                    T[Made[I]] = (Along - Out * FVector3f::DotProduct(Along, Out)).GetSafeNormal();
                    H[Made[I]] = 1.f;
                    Uv.Set(Made[I], 0, (Cell + FVector2f(.5f + .5f * Rim * S.U[I], .5f + .5f * Rim * S.V[I])) * .5f);
                    Ink[Made[I]] = FVector4f(1.f, 1.f, 1.f, 1.f);
                }
                Face[K] = Made[I];
            }
            Model.CreateTriangle(Group, MakeArrayView(Face));
        }
    }
    UStaticMesh* const Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
    Mesh->bSupportRayTracing = false;
    Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Skin, TEXT("PalmScar"))).UVChannelData = FMeshUVChannelInfo(10.f);
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bMarkPackageDirty = false;
    Params.bFastBuild = true;
    Params.bCommitMeshDescription = false;
    Params.bBuildSimpleCollision = false;
    auto& Fine = Params.PerLODOverrides.AddDefaulted_GetRef();
    Fine.bUseHighPrecisionTangentBasis = true;
    Fine.bUseFullPrecisionUVs = true;
    if (!Mesh->BuildFromMeshDescriptions({ &Model }, Params)) return;
    if (Part) { Part->SetStaticMesh(Mesh); return; }
    Part = NewObject<UStaticMeshComponent>(Piece->GetOwner(), NAME_None, RF_Transient);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetupAttachment(Piece);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetReceivesDecals(false);
    Part->SetStaticMesh(Mesh);
    Part->SetLightingChannels(Piece->LightingChannels.bChannel0, Piece->LightingChannels.bChannel1, Piece->LightingChannels.bChannel2);
    Part->SetEvaluateWorldPositionOffset(false);
    Part->SetVisibleInRayTracing(false);
    Part->SetCastShadow(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetCullDistance(FarAway);
    Part->ComponentTags.Add(TEXT("PalmScar"));
    Part->RegisterComponent();
    Coat.Part = Part;
}

void UPalmPaintScar::Undress(FOne& One)
{
    for (FOne::FCoat& Coat : One.Coats)
    {
        if (UStaticMeshComponent* const Part = Coat.Part.Get()) Part->DestroyComponent();
        Coat = FOne::FCoat();
    }
}

void UPalmPaintScar::Mend(const APalmVehicle& Car)
{
    UPalmPaintScar* const S = Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmPaintScar>() : nullptr;
    if (!S) return;
    for (const TSharedPtr<FShot>& Shot : S->Shots) if (Shot->Car.Get() == &Car) Shot->Car.Reset();
    const int32 I = S->Cars.IndexOfByPredicate([&Car](const TSharedPtr<FOne>& Each) { return Each->Car.Get() == &Car; });
    if (I == INDEX_NONE) return;
    S->Undress(*S->Cars[I]);
    S->Cars.RemoveAt(I);
    UE_LOG(LogTemp, Display, TEXT("PALM_SCAR mended car=%s"), *Car.GetName());
}

void UPalmPaintScar::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!GPaintScar && Cars.Num())
    {
        for (const TSharedPtr<FOne>& One : Cars) Undress(*One);
        Cars.Reset();
    }
    for (int32 I = 0; I < Shots.Num(); ++I)
    {
        if (!Shots[I]->Work.IsCompleted()) continue;
        const TSharedPtr<FShot> Shot = Shots[I];
        Shots.RemoveAt(I--);
        if (GPaintScar && Shot->Car.IsValid()) Arrive(*Shot);
    }
    const double Time = GetWorld()->GetTimeSeconds();
    if (Time >= NextLook)
    {
        NextLook = Time + .25;
        Soak();
        for (int32 I = Forms.Num() - 1; I >= 0; --I)
        {
            if (Forms[I]->Work.IsValid() && !Forms[I]->Work.IsCompleted()) continue;
            Forms[I]->Mesh.Reset();             // it has been read: from here on the car may let go of it
            if (!Forms[I]->Key.IsValid()) Forms.RemoveAt(I);
        }
    }
    if (Cars.IsEmpty() || !Dress()) return;
    for (int32 C = Cars.Num() - 1; C >= 0; --C)
    {
        FOne& One = *Cars[C];
        if (!One.Car.IsValid()) { Cars.RemoveAt(C); continue; }
        const bool bNow = Time - One.LaidAt > .09;            // a burst is drawn some ten times a second
        for (int32 I = 0; I < 3; ++I)
        {
            FOne::FCoat& Coat = One.Coats[I];
            for (FScar& Scar : Coat.Scars) if (Scar.bGoes) { Scar.Left -= Dt / FadeSeconds; Coat.bDue = true; }
            if (Coat.bDue && bNow)
            {
                Coat.Scars.RemoveAll([](const FScar& Scar) { return Scar.Left <= 0.f; });
                Lay(One, I);
                One.LaidAt = Time;
            }
            UStaticMeshComponent* const Part = Coat.Part.Get();
            const UStaticMeshComponent* const Piece = Coat.Piece.Get();
            if (Part && Piece && Part->GetVisibleFlag() != (Piece->GetVisibleFlag() && !Piece->bHiddenInGame)) Part->SetVisibility(Piece->GetVisibleFlag() && !Piece->bHiddenInGame);
        }
    }
}

void UPalmPaintScar::Say(const UWorld* World)
{
    const UPalmPaintScar* const S = World ? World->GetSubsystem<UPalmPaintScar>() : nullptr;
    if (!S) return;
    UE_LOG(LogTemp, Display, TEXT("PALM_SCAR status on=%d cars=%d waiting=%d ready=%d wet=%.2f"), GPaintScar, S->Cars.Num(), S->Shots.Num(), S->Skin ? 1 : 0, S->Soaked);
    for (const TSharedPtr<FOne>& One : S->Cars)
        for (const FOne::FCoat& Coat : One->Coats)
        {
            const UStaticMeshComponent* const Piece = Coat.Piece.Get();
            const UStaticMeshComponent* const Part = Coat.Part.Get();
            if (!Piece || !Part) continue;
            const FTransform &Metal = Piece->GetComponentTransform(), &Mark = Part->GetComponentTransform();
            for (const FScar& Scar : Coat.Scars)
            {
                const FVector On(Of(Scar.Sheet->Middle)), Is = Mark.TransformPosition(On);
                UE_LOG(LogTemp, Display, TEXT("PALM_SCAR mark car=%s piece=%s number=%u at=(%.2f,%.2f,%.2f) world=(%.1f,%.1f,%.1f) drift_cm=%.4f lift_cm=%.3f..%.3f shown=%d"), *GetNameSafe(One->Car.Get()), *Piece->GetName(), Scar.Number,
                    On.X, On.Y, On.Z, Is.X, Is.Y, Is.Z, FVector::Dist(Is, Metal.TransformPosition(On)), Scar.Sheet->Least, Scar.Sheet->Most, Part->IsVisible() ? 1 : 0);
            }
        }
}

void UPalmPaintScar::Deinitialize()
{
    for (const TSharedPtr<FShot>& Shot : Shots) Shot->Work.Wait();
    for (const TSharedPtr<FForm>& Form : Forms) if (Form->Work.IsValid()) Form->Work.Wait();
    if (Paints && Paints->Work.IsValid()) Paints->Work.Wait();
    for (const TSharedPtr<FForm>& Form : Forms) Form->Mesh.Reset();
    Shots.Reset(); Forms.Reset(); Cars.Reset(); Paints.Reset();
    Super::Deinitialize();
}
