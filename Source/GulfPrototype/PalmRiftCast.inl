// Included beside PalmCoachwork, where the vehicle trim uploader is defined.
#include "PalmRiftKit.h"
#include "PalmMantisCast.inl"
#include "PalmMantisBadge.inl"
#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"

namespace PalmRiftKit
{
static bool ReadPanel(FMemoryReader& In, PalmCarShapes::FPart& Panel)
{
    if (In.TotalSize() - In.Tell() < 12) return false;
    uint32 Verts, Indices, Spare;
    In << Verts << Indices << Spare;
    if (Verts < 3 || Verts > 65535 || !Indices || Indices % 3 || Indices > 393216 || Spare
        || 17 * Verts + 2 * Indices > In.TotalSize() - In.Tell()) return false;

    // Twice the coachwork unit for the long silhouette. The 0.2 mm grid
    // is shared by both fracture lips, so there is no daylight at rest.
    Panel.Corners.Reserve(Verts);
    for (uint32 I = 0; I < Verts; ++I)
    {
        int16 X, Y, Z, U, V, W;
        uint8 R, G, B, Rough, Metal;
        In << X << Y << Z << U << V << W << R << G << B << Rough << Metal;
        const FVector Normal(U / 32767., V / 32767., W / 32767.);
        if (FMath::Abs(Normal.SizeSquared() - 1.) > .01 || X < -22600 || X > 30000 ||
            FMath::Abs(int32(Y)) > 17000 || Z < -5500 || Z > 21500) return false;
        const FLinearColor Colour(FMath::Square(R / 255.f), FMath::Square(G / 255.f),
                                  FMath::Square(B / 255.f), 1.f);
        Panel.Corners.Add({ FVector(.02 * X, .02 * Y, .02 * Z), Normal, Colour,
                            Rough / 255.f, Metal / 255.f });
    }
    TArray<uint32>& List = Panel.Tris[0];
    List.SetNumUninitialized(Indices);
    for (uint32& Id : List)
    {
        uint16 Value;
        In << Value;
        if (Value >= Verts) return false;
        Id = Value;
    }
    return !In.IsError();
}

bool Build(UObject* Owner, UStaticMesh* (&Parts)[Count], FPalmMantisParts* Mobile)
{
    check(IsInGameThread());
    const FString Path = FPaths::ProjectDir() / TEXT("Resources/PalmDetail/Mantis07.phr");
    const int64 Size = IFileManager::Get().FileSize(*Path);
    TArray<uint8> Data;
    if (Size < 12 || Size > 12 * 1024 * 1024 || !FFileHelper::LoadFileToArray(Data, *Path)
        || Data.Num() != Size) return false;
    FMemoryReader File(Data, true);
    uint32 Magic, N, Check;
    File << Magic << N << Check;
    if (Magic != 0x31524850u || N != Count + OnStreet ||
        Check != FCrc::MemCrc32(Data.GetData() + 12, Data.Num() - 12)) return false;

    PalmCarShapes::FPart Panels[Count + OnStreet];
    for (int32 I = 0; I < Count + OnStreet; ++I)
    {
        if (!ReadPanel(File, Panels[I])) return false;
        if (I >= Count && Panels[I].Tris[0].Num() >= Panels[Aft + I - Count].Tris[0].Num()) return false;
    }
    if (File.Tell() != File.TotalSize()) return false;
    UMaterialInterface* Metal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmCarTrim.M_PalmCarTrim"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    UMaterialInterface* Spark = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_LB_Spark.M_LB_Spark"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Metal || !Spark) return false;
    // Append the optional print after checking the packaged model. Its
    // second material slot leaves the rig's original triangle spans intact.
    auto* Badge = PalmMantisBadge::Apply(Owner, Panels+Aft, Panels+Count);
    UStaticMesh* Meshes[Count] = {};
    int32 Close = 0, Far = 0;
    for (int32 I = 0; I < Count; ++I)
    {
        const auto* Street = I >= Aft && I <= WheelsFore ? &Panels[Count + I - Aft] : nullptr;
        UMaterialInterface* Surface = I >= Heat ? Spark : Metal;
        auto* Print = Badge && !Panels[I].Tris[1].IsEmpty() ? Badge : Surface;
        Meshes[I] = PalmCarSkin::Mould(Owner, Panels[I], FVector::ZeroVector, Surface, Print, false, Street);
        if (!Meshes[I]) return false;
        if (I <= WheelsFore)
        {
            Close += Panels[I].Tris[0].Num() / 3;
            Far += (Street ? *Street : Panels[I]).Tris[0].Num() / 3;
        }
    }
    if (Mobile)
    {
        const bool Ready = PalmMantisCast::Articulate(Owner, Panels+Aft, Panels+Count, Check, Metal, *Mobile, Badge);
        UE_LOG(LogTemp, Display, TEXT("PALM_MANTIS rig=%d meshes=%d wheels=16"), int32(Ready), int32(FPalmMantisParts::Count));
    }
    for (int32 I = 0; I < Count; ++I) Parts[I] = Meshes[I];
    UE_LOG(LogTemp, Display, TEXT("PALM_RIFT model=Mantis07 crc=%08x intact=%d street=%d"), Check, Close, Far);
    return true;
}
}
