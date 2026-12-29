#include "PalmCarJewel.h"

#include "PalmCarPart.h"
#include "PalmCarSignals.h"
#include "PalmCityState.h"
#include "PalmPicture.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"

namespace
{
TAutoConsoleVariable<int32> CVarJewel(TEXT("palm.CarJewel"), 1,
    TEXT("1: the Calima R has lamps with something in them, real brakes, and a seam between rim and tyre. 0: as it was. Followed while playing."));
TAutoConsoleVariable<int32> CVarJewelHead(TEXT("palm.CarJewel.Head"), 1,
    TEXT("1: clear covers over a dark case with four projectors and a bar of light. 0: the white blades. Followed while playing."));
TAutoConsoleVariable<int32> CVarJewelTail(TEXT("palm.CarJewel.Tail"), 1,
    TEXT("1: red covers over a line of light and rows of brake lamps, which burn only while it brakes. 0: the red plates. Followed while playing."));
TAutoConsoleVariable<int32> CVarJewelBrakes(TEXT("palm.CarJewel.Brakes"), 1,
    TEXT("1: drilled rings with air between two plates, and calipers with pads and pins. 0: those of the model. Followed while playing."));
TAutoConsoleVariable<int32> CVarJewelWheels(TEXT("palm.CarJewel.Wheels"), 1,
    TEXT("1: a gap between rim and tyre, the bead, letters, a cut edge, a valve and a badge. 0: none. Followed while playing."));
TAutoConsoleVariable<float> CVarJewelNear(TEXT("palm.CarJewel.Near"), 1.f,
    TEXT("How many times farther away these parts keep their finer forms, .25 to 4. Followed while playing."));
TAutoConsoleVariable<float> CVarJewelGlow(TEXT("palm.CarJewel.Glow"), 1.f,
    TEXT("How bright these lamps are, 0 to 3. Followed while playing."));

constexpr int32 Distances = 3, PieceCount = 10, SlotCount = 25, Dots = 1024;
// As Tools/Vehicles/calima_jewel.py numbers them.
enum ESlot : int32 { Bezel, Lining, Chrome, Guide, GuideFar, Lens, Beam, Cover, Cup, Chip, RunLine, TailFar, Reflex, Ruby, Ring, Iron, Bell, Steel, Pad, Grip, Letter, Rubber, Seam, Polish, Patch };

struct FLook { FLinearColor Tint; float Metal, Rough; };
const FLook Looks[SlotCount] = {
    {{.011f, .011f, .013f}, .25f, .14f},    // the frame of a lamp
    {{.017f, .017f, .020f}, .30f, .38f},    // its case
    {{.80f, .81f, .83f}, 1.f, .12f},
    {{.62f, .65f, .67f}, 0.f, .34f},        // the bar of light while it is off: frosted
    {{.30f, .32f, .33f}, 0.f, .34f},
    {{.010f, .011f, .015f}, 0.f, .045f},    // a projector
    {{.050f, .055f, .062f}, 0.f, .10f},     // the middle of it, where it shines
    {{1.f, 1.f, 1.f}, 0.f, .03f},           // glass
    {{.40f, .011f, .011f}, .80f, .19f},     // the cups of the brake lamps
    {{.26f, .016f, .016f}, 0.f, .26f},
    {{.33f, .010f, .010f}, 0.f, .30f},
    {{.24f, .007f, .008f}, .10f, .26f},
    {{.38f, .006f, .008f}, .30f, .14f},
    {{1.f, 1.f, 1.f}, 0.f, .03f},           // glass
    {{1.f, 1.f, 1.f}, 1.f, .30f},           // pictures of its own
    {{.105f, .099f, .093f}, .85f, .52f},
    {{.026f, .026f, .029f}, .60f, .40f},
    {{.53f, .53f, .54f}, 1.f, .29f},
    {{.048f, .042f, .038f}, 0.f, .86f},
    {{.56f, .012f, .008f}, .08f, .22f},     // the lacquer of the model's own caliper goes before this
    {{.78f, .78f, .76f}, 0.f, .38f},
    {{.030f, .029f, .029f}, 0.f, .54f},
    {{.004f, .004f, .004f}, 0.f, .95f},
    {{.77f, .76f, .73f}, 1.f, .17f},
    {{.30f, .011f, .011f}, .45f, .25f},     // cups and lamps from some way off
};
bool Shines(int32 Slot) { return Slot == Guide || Slot == GuideFar || Slot == Beam || (Slot >= Cup && Slot <= Reflex) || Slot == Ring || Slot == Patch; }

// Where each piece takes its coarser forms, in metres through the usual lens. The body does it at 17 and 260 (UPalmFarThrift::Calimas): never at the same step as these.
const float Changes[PieceCount][2] = { {8.f, 30.f}, {9.f, 32.f}, {8.f, 27.f}, {8.f, 27.f}, {7.5f, 23.f}, {7.5f, 23.f}, {7.5f, 23.f}, {7.5f, 23.f}, {6.f, 35.f}, {6.f, 35.f} };
const FName NameGlow(TEXT("Glow")), NameWet(TEXT("Wet")), NameNeon(TEXT("Neon"));

FName Label(int32 Slot) { return FName(*FString::Printf(TEXT("Jewel_%02d"), Slot)); }

float Speck(float X)
{
    X = FMath::Sin(X * 127.1f + 311.7f) * 43758.547f;
    return X - FMath::FloorToFloat(X);
}

/** A row of numbers that run into each other. */
float Rows(float X)
{
    const float I = FMath::FloorToFloat(X), F = X - I;
    return FMath::Lerp(Speck(I), Speck(I + 1.f), F * F * (3.f - 2.f * F));
}

/** The face of the brake ring from its middle: turned in fine circles, drilled in twelve bent rows; where the pads do not reach it is dull. Spun: the holes have run together to faint rings. */
void DrawRing(int32 Size, bool bSpun, TArray<FColor>& Colour, TArray<FColor>& Lean, TArray<FColor>& Mask)
{
    constexpr float Wide = 22.4f, Inner = 13.1f, Outer = 21.9f, Hole = .37f, Bevel = .56f, Sector = 2.f * PI / 12.f, Bend = .078f;
    Colour.SetNumUninitialized(Size * Size);
    Lean.SetNumUninitialized(Size * Size);
    Mask.SetNumUninitialized(Size * Size);
    const auto Byte = [](float V) { return uint8(FMath::Clamp(V * 255.f + .5f, 0.f, 255.f)); };
    const float Soft = FMath::Max(.05f, 1.2f * Wide / Size);
    ParallelFor(Size, [&](int32 J)
    {
        for (int32 I = 0; I < Size; ++I)
        {
            const float X = ((I + .5f) / Size * 2.f - 1.f) * Wide, Y = ((J + .5f) / Size * 2.f - 1.f) * Wide;
            const float R = FMath::Max(FMath::Sqrt(X * X + Y * Y), 1.e-3f), Angle = FMath::Atan2(Y, X);
            const float Swept = FMath::Clamp((R - Inner - .55f) / .12f, 0.f, 1.f) * FMath::Clamp((Outer - .5f - R) / .12f, 0.f, 1.f);
            const float Fine = .5f * Rows(R * 9.f) + .5f * Rows(R * 21.f + 7.f), Broad = Rows(R * 1.7f + 3.f);
            float Shade = .38f + Swept * (.27f + .10f * (Fine - .5f) + .09f * (Broad - .5f));
            float Rough = .54f + Swept * (-.27f + .16f * (Fine - .5f)), Metal = 1.f, Open = 1.f;
            // Circles that lean in and out: they draw the light out to two beams, as turned metal does, also from where single ones cannot be told apart.
            const float Tilt = Swept * (.050f * FMath::Sin(R * 2.f * PI / .62f) + .15f * (Rows(R * 16.f + 31.f) - .5f));
            float Tx = X / R * Tilt, Ty = Y / R * Tilt;
            for (int32 Row = 0; Row < 6; ++Row)
            {
                const float At = 14.65f + 1.17f * Row;
                if (FMath::Abs(R - At) > Bevel + Soft) continue;
                if (bSpun)
                {
                    const float Share = FMath::Sqrt(FMath::Max(Hole * Hole - FMath::Square(R - At), 0.f)) * 2.f * 12.f / (2.f * PI * R);
                    Shade *= 1.f - Share;
                    Open *= 1.f - .8f * Share;
                    continue;
                }
                const float Middle = Row * Bend + FMath::RoundToFloat((Angle - Row * Bend) / Sector) * Sector;
                const float Dx = X - At * FMath::Cos(Middle), Dy = Y - At * FMath::Sin(Middle), Off = FMath::Sqrt(Dx * Dx + Dy * Dy);
                const float In = FMath::Clamp((Hole - Off) / Soft, 0.f, 1.f), Edge = FMath::Clamp((Bevel - Off) / Soft, 0.f, 1.f) * (1.f - In);
                Tx = FMath::Lerp(Tx, 0.f, Edge) - Dx / FMath::Max(Off, 1.e-3f) * Edge * .55f;
                Ty = FMath::Lerp(Ty, 0.f, Edge) - Dy / FMath::Max(Off, 1.e-3f) * Edge * .55f;
                Shade = FMath::Lerp(Shade * (1.f + .15f * Edge), .012f, In);
                Rough = FMath::Lerp(Rough, .9f, In);
                Metal = FMath::Lerp(Metal, 0.f, In);
                Open = FMath::Lerp(Open, .1f, In);
            }
            const int32 Dot = J * Size + I;
            Colour[Dot] = FLinearColor(Shade, Shade * .985f, Shade * .96f).ToFColor(true);
            Lean[Dot] = FColor(Byte(Tx * .5f + .5f), Byte(Ty * .5f + .5f), Byte(FMath::Sqrt(FMath::Max(1.f - Tx * Tx - Ty * Ty, .05f)) * .5f + .5f), 255);
            Mask[Dot] = FColor(Byte(Metal), Byte(Open), 0, Byte(1.f - Rough));        // metal, openness, and how smooth it is
        }
    });
}
}

struct UPalmCarJewel::FStock
{
    struct FPoint { float X[12]; };
    struct FSection
    {
        int32 Slot = 0;
        TArray<FPoint> Points;
        TArray<uint16> Faces[Distances];
    };
    struct FPiece
    {
        FVector Middle = FVector::ZeroVector;
        TArray<int32> Slots;
        TSharedPtr<FMeshDescription> Forms[Distances];
        int32 Tris[Distances]{};
    };
    FPiece Pieces[PieceCount];
    PalmPicture::FSizes Pictures[6];
    double Ms = 0.;

    static TSharedPtr<FMeshDescription> Describe(const TArray<FSection>& Sections, int32 L)
    {
        TSharedPtr<FMeshDescription> Model = MakeShared<FMeshDescription>();
        FStaticMeshAttributes Data(*Model);
        Data.Register();
        Data.GetVertexInstanceUVs().SetNumChannels(1);
        auto P = Data.GetVertexPositions();
        auto N = Data.GetVertexInstanceNormals();
        auto T = Data.GetVertexInstanceTangents();
        auto H = Data.GetVertexInstanceBinormalSigns();
        auto Uv = Data.GetVertexInstanceUVs();
        auto Shade = Data.GetVertexInstanceColors();
        for (const FSection& S : Sections)
        {
            const TArray<uint16>& Index = S.Faces[L];
            if (Index.IsEmpty()) continue;
            const FPolygonGroupID Group = Model->CreatePolygonGroup();
            Data.GetPolygonGroupMaterialSlotNames()[Group] = Label(S.Slot);
            TArray<FVertexInstanceID> Known;
            Known.Init(FVertexInstanceID(INDEX_NONE), S.Points.Num());
            for (int32 K = 0; K < Index.Num(); K += 3)
            {
                FVertexInstanceID Face[3];
                for (int32 I = 0; I < 3; ++I)
                {
                    FVertexInstanceID& V = Known[Index[K + I]];
                    if (V.GetValue() == INDEX_NONE)
                    {
                        const float* const A = S.Points[Index[K + I]].X;
                        const FVertexID At = Model->CreateVertex();
                        P[At] = FVector3f(A[0], A[1], A[2]);
                        V = Model->CreateVertexInstance(At);
                        N[V] = FVector3f(A[3], A[4], A[5]);
                        T[V] = FVector3f(A[6], A[7], A[8]);
                        H[V] = A[9];
                        Uv.Set(V, 0, FVector2f(A[10], A[11]));
                        Shade[V] = FVector4f(1.f, 1.f, 1.f, 1.f);
                    }
                    Face[I] = V;
                }
                Model->CreateTriangle(Group, MakeArrayView(Face));
            }
        }
        return Model;
    }

    bool Read()
    {
        const FString Path = FPaths::ProjectDir() / TEXT("Resources/PalmDetail/Arcade/CalimaJewel.pht");
        TArray<uint8> Zip, Raw;
        const int64 Bytes = IFileManager::Get().FileSize(*Path);
        if (Bytes < 16 || Bytes > 4 * 1024 * 1024 || !FFileHelper::LoadFileToArray(Zip, *Path, FILEREAD_Silent) || Zip.Num() != Bytes) return false;
        FMemoryReader Header(Zip);
        uint32 Magic = 0, Length = 0, Crc = 0, Count = 0;
        Header << Magic << Length << Crc;
        if (Magic != 0x31574A50u || Length < 64 || Length > 16 * 1024 * 1024) return false;
        Raw.SetNumUninitialized(Length);
        if (!FCompression::UncompressMemory(NAME_Zlib, Raw.GetData(), Length, Zip.GetData() + 12, Zip.Num() - 12) || FCrc::MemCrc32(Raw.GetData(), Length) != Crc) return false;
        FMemoryReader In(Raw);
        In << Count;
        if (Count != uint32(PieceCount)) return false;
        for (FPiece& Piece : Pieces)
        {
            float X = 0.f, Y = 0.f, Z = 0.f;
            uint32 Many = 0;
            In << X << Y << Z << Many;
            Piece.Middle = FVector(X, Y, Z);
            if (In.IsError() || Piece.Middle.ContainsNaN() || Piece.Middle.GetAbsMax() > 300. || !Many || Many > uint32(SlotCount)) return false;
            TArray<FSection> Sections;
            Sections.SetNum(Many);
            for (FSection& S : Sections)
            {
                uint32 Slot = 0, Size = 0, Use[Distances]{};
                In << Slot << Size;
                for (uint32& N : Use) In << N;
                if (In.IsError() || Slot >= uint32(SlotCount) || Piece.Slots.Contains(int32(Slot)) || Size < 3 || Size > 60000 || In.Tell() + int64(Size) * int64(sizeof(FPoint)) > Length) return false;
                S.Slot = int32(Slot);
                Piece.Slots.Add(S.Slot);
                S.Points.SetNumUninitialized(Size);
                In.Serialize(S.Points.GetData(), sizeof(FPoint) * Size);
                for (const FPoint& Point : S.Points) for (const float F : Point.X) if (!FMath::IsFinite(F) || FMath::Abs(F) > 500.f) return false;
                for (int32 L = 0; L < Distances; ++L)
                {
                    if (Use[L] % 3 || Use[L] > 200000 || In.Tell() + int64(Use[L]) * 2 > Length) return false;
                    S.Faces[L].SetNumUninitialized(Use[L]);
                    In.Serialize(S.Faces[L].GetData(), Use[L] * sizeof(uint16));
                    for (const uint16 I : S.Faces[L]) if (I >= Size) return false;
                    Piece.Tris[L] += int32(Use[L] / 3);
                }
            }
            for (int32 L = 0; L < Distances; ++L)
            {
                if (!Piece.Tris[L]) return false;
                Piece.Forms[L] = Describe(Sections, L);
            }
        }
        return !In.IsError() && In.Tell() == Length;
    }

    void Paint()
    {
        for (int32 K = 0; K < 2; ++K)
        {
            const int32 Size = K ? Dots / 2 : Dots;
            TArray<FColor> Colour, Lean, Mask;
            DrawRing(Size, K != 0, Colour, Lean, Mask);
            PalmPicture::Shrink(MoveTemp(Colour), Size, Size, PalmPicture::EUse::Colour, Pictures[K * 3]);
            PalmPicture::Shrink(MoveTemp(Lean), Size, Size, PalmPicture::EUse::Data, Pictures[K * 3 + 1]);
            PalmPicture::Shrink(MoveTemp(Mask), Size, Size, PalmPicture::EUse::Data, Pictures[K * 3 + 2]);
        }
    }
};

bool UPalmCarJewel::Wants(int32 Group)
{
    if (CVarJewel.GetValueOnGameThread() == 0) return false;
    const TAutoConsoleVariable<int32>* const Of[Groups] = { &CVarJewelHead, &CVarJewelTail, &CVarJewelBrakes, &CVarJewelWheels };
    return Of[Group]->GetValueOnGameThread() != 0;
}

void UPalmCarJewel::Deinitialize()
{
    if (Reading.IsValid()) Reading.Wait();
    Cars.Reset();           // they go with the world
    Super::Deinitialize();
}

bool UPalmCarJewel::Build(int32 Index)
{
    FStock::FPiece& Piece = Stock->Pieces[Index];
    UStaticMesh* const Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
    Mesh->bSupportRayTracing = false;
    for (const int32 Slot : Piece.Slots)
        Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Skins[Slot], Label(Slot))).UVChannelData = FMeshUVChannelInfo(44.f);
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bMarkPackageDirty = false;
    Params.bFastBuild = true;
    Params.bCommitMeshDescription = false;
    Params.bBuildSimpleCollision = false;
    TArray<const FMeshDescription*> Forms;
    for (const TSharedPtr<FMeshDescription>& Form : Piece.Forms)
    {
        auto& Each = Params.PerLODOverrides.AddDefaulted_GetRef();
        Each.bUseHighPrecisionTangentBasis = true;
        Each.bUseFullPrecisionUVs = true;
        Forms.Add(Form.Get());
    }
    const bool bMade = Mesh->BuildFromMeshDescriptions(Forms, Params);
    for (TSharedPtr<FMeshDescription>& Form : Piece.Forms) Form.Reset();
    if (!bMade || !Mesh->GetRenderData() || Mesh->GetRenderData()->LODResources.Num() != Distances) return false;
    Shapes[Index] = Mesh;
    return true;
}

bool UPalmCarJewel::Step()
{
    if (!Stock)
    {
        if (!Reading.IsValid())
        {
            Reading = Async(EAsyncExecution::ThreadPool, []() -> TSharedPtr<FStock>
            {
                const double From = FPlatformTime::Seconds();
                TSharedPtr<FStock> Out = MakeShared<FStock>();
                if (!Out->Read()) return nullptr;
                Out->Paint();
                Out->Ms = (FPlatformTime::Seconds() - From) * 1000.;
                return Out;
            });
        }
        if (!Reading.IsReady()) return true;
        Stock = Reading.Get();
        Reading = {};
        if (!Stock)
        {
            bFailed = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_CARJEWEL none why=no_parts"));
            return true;
        }
    }
    if (Skins.IsEmpty())
    {
        UMaterialInterface* const Solid = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), nullptr, LOAD_NoWarn | LOAD_Quiet);
        UMaterialInterface* const Glass = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmGlazing.M_PalmGlazing"), nullptr, LOAD_NoWarn | LOAD_Quiet);
        if (!Solid || !Glass)
        {
            bFailed = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_CARJEWEL none why=no_material solid=%d glass=%d"), Solid ? 1 : 0, Glass ? 1 : 0);
            return true;
        }
        for (const PalmPicture::FSizes& Sizes : Stock->Pictures) Pictures.Add(PalmPicture::Make(Sizes, false));
        const auto Plain = [this, Solid](const FLook& Look)
        {
            UMaterialInstanceDynamic* const Skin = UMaterialInstanceDynamic::Create(Solid, this);
            Skin->SetVectorParameterValue(TEXT("Tint"), Look.Tint);
            Skin->SetScalarParameterValue(TEXT("Metallic"), Look.Metal);
            Skin->SetScalarParameterValue(TEXT("Roughness"), Look.Rough);
            Skin->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
            Skin->SetVectorParameterValue(NameGlow, FLinearColor::Black);
            Skin->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
            Skin->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor::Black);
            return Skin;
        };
        for (int32 Slot = 0; Slot < SlotCount; ++Slot)
        {
            if (Slot != Cover && Slot != Ruby) { Skins.Add(Plain(Looks[Slot])); continue; }
            UMaterialInstanceDynamic* const Skin = UMaterialInstanceDynamic::Create(Glass, this);
            Skin->SetScalarParameterValue(TEXT("Clear"), Slot == Cover ? .06f : .30f);
            Skin->SetVectorParameterValue(TEXT("Tint"), Slot == Cover ? FLinearColor(.030f, .034f, .036f, 1.f) : FLinearColor(.30f, .005f, .004f, 1.f));
            Skin->SetScalarParameterValue(TEXT("Door"), 0.f);
            Skins.Add(Skin);
        }
        UMaterialInstanceDynamic* const Face = CastChecked<UMaterialInstanceDynamic>(Skins[Ring]);
        if (Pictures[0] && Pictures[1] && Pictures[2])
        {
            Face->SetTextureParameterValue(TEXT("Albedo"), Pictures[0]);
            Face->SetTextureParameterValue(TEXT("Normals"), Pictures[1]);
            Face->SetTextureParameterValue(TEXT("SurfaceMask"), Pictures[2]);
            Face->SetScalarParameterValue(TEXT("UseSurfaceMask"), 1.f);
        }
        Soot = Plain({ {.009f, .009f, .009f}, 0.f, .92f });
        Shapes.SetNum(PieceCount);
        return false;
    }
    if (Built < PieceCount)
    {
        if (!Build(Built))
        {
            bFailed = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_CARJEWEL none why=no_mesh piece=%d"), Built);
            return true;
        }
        if (++Built == PieceCount)
        {
            int32 Tris[Distances]{};
            for (const FStock::FPiece& Piece : Stock->Pieces) for (int32 L = 0; L < Distances; ++L) Tris[L] += Piece.Tris[L];
            UE_LOG(LogTemp, Display, TEXT("PALM_CARJEWEL ready pieces=%d tris=%d,%d,%d pictures=%d background_ms=%.0f"), Built, Tris[0], Tris[1], Tris[2], Pictures.Num(), Stock->Ms);
        }
        return false;
    }
    if (NearShown != FMath::Clamp(CVarJewelNear.GetValueOnGameThread(), .25f, 4.f))
    {
        NearShown = FMath::Clamp(CVarJewelNear.GetValueOnGameThread(), .25f, 4.f);
        // How large a ball round the piece is in the picture there. The cars go over to their coarser forms at two thirds of what is asked (palm.Far.Steps).
        for (int32 I = 0; I < PieceCount; ++I)
            for (int32 L = 1; L < Distances; ++L)
                Shapes[I]->GetRenderData()->ScreenSize[L].Default = 2.275f * float(Shapes[I]->GetBounds().SphereRadius) / (Changes[I][L - 1] * 150.f * NearShown);
        for (FCar& One : Cars) for (TArray<FHung>& Group : One.Hung) for (const FHung& Each : Group) if (Each.Part.IsValid()) Each.Part->MarkRenderStateDirty();
    }
    for (FCar& One : Cars)
        for (int32 Group = 0; Group < Groups; ++Group)
        {
            const bool bHas = !One.Hung[Group].IsEmpty();
            if (Wants(Group) == bHas) continue;
            if (bHas) Undress(One, Group);
            else if (!Dress(One, Group)) continue;
            return false;
        }
    return true;
}

void UPalmCarJewel::Hide(FCar& One, int32 Group, UStaticMeshComponent* Piece, const TCHAR* Name)
{
    const int32 Slot = Piece ? Piece->GetMaterialIndex(FName(Name)) : INDEX_NONE;
    UMaterialInterface* const Was = Slot == INDEX_NONE ? nullptr : Piece->GetMaterial(Slot);
    UMaterialInterface* const Cut = Was ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/World/Materials/M_Palm_Masked.M_Palm_Masked"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
    if (!Cut) return;
    UMaterialInstanceDynamic* const Gone = UMaterialInstanceDynamic::Create(Cut, Piece);
    Gone->SetScalarParameterValue(TEXT("Opacity"), 0.f);
    // Whoever lights the plate goes on writing it into what it wears: that is where the signal is read from.
    if (FLinearColor Glow; Was->GetVectorParameterValue(FHashedMaterialParameterInfo(NameGlow), Glow)) Gone->SetVectorParameterValue(NameGlow, Glow);
    FPlate& Plate = One.Plates[Group].AddDefaulted_GetRef();
    Plate.Piece = Piece;
    Plate.Slot = Slot;
    Plate.Was.Reset(Was);
    Plate.Gone = Gone;
    // The engine draws nothing of a whole piece until the pipelines of a new material are ready: it keeps the old one until then.
    if (Piece->OverrideMaterials.Num() <= Slot) Piece->OverrideMaterials.SetNumZeroed(Slot + 1);
    Piece->OverrideMaterials[Slot] = Gone;
    Piece->PrecachePSOs();
    if (!Piece->IsPSOPrecaching()) Piece->MarkRenderStateDirty();
}

void UPalmCarJewel::Hang(FCar& One, int32 Group, UStaticMeshComponent* On, int32 Index, bool bShadow)
{
    UStaticMesh* const Mesh = Shapes[Index];
    UStaticMeshComponent* const Part = NewObject<UPalmCarPart>(On->GetOwner(), NAME_None, RF_Transient);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetupAttachment(On);
    Part->SetRelativeLocation(Stock->Pieces[Index].Middle);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetReceivesDecals(false);
    Part->SetStaticMesh(Mesh);
    Part->SetLightingChannels(On->LightingChannels.bChannel0, On->LightingChannels.bChannel1, On->LightingChannels.bChannel2);
    Part->SetEvaluateWorldPositionOffset(false);
    Part->SetVisibleInRayTracing(false);
    Part->SetCastShadow(bShadow);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->ComponentTags.Add(TEXT("CarJewel"));
    for (int32 I = 0; I < Mesh->GetStaticMaterials().Num(); ++I)
    {
        const int32 Slot = Stock->Pieces[Index].Slots[I];
        if (Shines(Slot))
        {
            if (!One.Lit[Slot].IsValid())
            {
                UMaterialInstanceDynamic* const Mine = UMaterialInstanceDynamic::Create(CastChecked<UMaterialInstanceDynamic>(Skins[Slot])->Parent, On);
                Mine->CopyParameterOverrides(CastChecked<UMaterialInstanceDynamic>(Skins[Slot]));
                One.Lit[Slot] = Mine;
            }
            Part->SetMaterial(I, One.Lit[Slot].Get());
        }
        else if (Slot == Grip)      // the red of the model's own caliper
            if (const FPlate* const Plate = One.Plates[Group].FindByPredicate([On](const FPlate& Each) { return Each.Piece == On; })) Part->SetMaterial(I, Plate->Was.Get());
    }
    if (Group == Wheels) Part->SetCullDistance(9000.f);         // a cut edge a finger wide: nobody sees it from there. The brakes stay, for the model's own are not drawn
    Part->RegisterComponent();
    FHung& Each = One.Hung[Group].AddDefaulted_GetRef();
    Each.Part = Part;
    Each.On = On;
    Each.Shape = Index;
}

bool UPalmCarJewel::Dress(FCar& One, int32 Group)
{
    const APalmVehicle* const Car = One.Car.Get();
    if (!Car) return false;
    const FPalmCarLook Look = UPalmCarSignals::LookOf(*Car);
    UStaticMeshComponent* const Body = Look.Pieces[0];
    if (!Body || !Look.Root || Body->GetMaterialIndex(TEXT("Calima_11")) == INDEX_NONE) return false;
    if (Group == Head || Group == Tail)
    {
        Hide(One, Group, Body, Group == Head ? TEXT("Calima_14") : TEXT("Calima_13"));
        if (One.Plates[Group].IsEmpty()) return false;
        Hang(One, Group, Body, Group == Head ? 0 : 1, false);
    }
    else
    {
        // By where they are: ahead or behind, left or right.
        for (USceneComponent* const Child : TArray<USceneComponent*>(Look.Root->GetAttachChildren()))
        {
            UStaticMeshComponent* const Piece = Cast<UStaticMeshComponent>(Child);
            const bool bWheel = Piece && Piece->GetMaterialIndex(TEXT("Calima_17")) != INDEX_NONE, bHolds = Piece && Piece->GetMaterialIndex(TEXT("Calima_16")) != INDEX_NONE;
            if (!bWheel && !bHolds) continue;
            const int32 Right = Piece->GetRelativeLocation().Y > 0. ? 1 : 0, Rear = Piece->GetRelativeLocation().X < 0. ? 1 : 0;
            if (Group == Wheels) { if (bWheel) Hang(One, Group, Piece, 8 + Right, false); continue; }
            Hide(One, Group, Piece, bWheel ? TEXT("Calima_17") : TEXT("Calima_16"));
            Hang(One, Group, Piece, bWheel ? 2 + Right : 4 + 2 * Rear + Right, true);
        }
    }
    One.Told = FVector4f(-1.f, -1.f, -1.f, -1.f);
    One.bFast = One.bBurnt = false;
    int32 Hidden = 0;
    for (const TArray<FPlate>& Each : One.Plates) Hidden += Each.Num();
    UE_LOG(LogTemp, Display, TEXT("PALM_CARJEWEL hung head=%d tail=%d brakes=%d wheels=%d plates=%d"), One.Hung[Head].Num(), One.Hung[Tail].Num(), One.Hung[Brakes].Num(), One.Hung[Wheels].Num(), Hidden);
    return !One.Hung[Group].IsEmpty();
}

void UPalmCarJewel::Undress(FCar& One, int32 Group)
{
    for (const FHung& Each : One.Hung[Group]) if (UStaticMeshComponent* const Part = Each.Part.Get()) Part->DestroyComponent();
    for (const FHung& Each : One.Hung[Group]) for (const int32 Slot : Stock->Pieces[Each.Shape].Slots) One.Lit[Slot] = nullptr;
    One.Hung[Group].Reset();
    for (const FPlate& Plate : One.Plates[Group])
    {
        UStaticMeshComponent* const Piece = Plate.Piece.Get();
        const UMaterialInstanceDynamic* const Gone = Plate.Gone.Get();
        if (!Piece || Piece->GetMaterial(Plate.Slot) != Gone) continue;         // somebody has given it something else since
        if (UMaterialInstanceDynamic* const Was = Cast<UMaterialInstanceDynamic>(Plate.Was.Get()))
            if (FLinearColor Glow; Gone && Gone->GetVectorParameterValue(FHashedMaterialParameterInfo(NameGlow), Glow)) Was->SetVectorParameterValue(NameGlow, Glow);
        Piece->SetMaterial(Plate.Slot, Plate.Was.Get());
    }
    One.Plates[Group].Reset();
}

void UPalmCarJewel::Off()
{
    static const FName Integrated(TEXT("PalmIntegratedOptics"));
    for (FCar& One : Cars)
    {
        for (int32 Group = 0; Group < Groups; ++Group) Undress(One, Group);
        if (APalmVehicle* const Car = One.Car.Get()) Car->Tags.Remove(Integrated);
    }
    Cars.Reset();
}

void UPalmCarJewel::Shine(FCar& One, float Dt, float Dark)
{
    static const FName Integrated(TEXT("PalmIntegratedOptics"));
    APalmVehicle& Car = *One.Car.Get();
    const FPalmCarLook Look = UPalmCarSignals::LookOf(Car);
    // What the car itself says to its lamps, and the pedal that the other cars show, which is held for a moment after a quick jab.
    const UPalmCarSignals* const Signals = GetWorld()->GetSubsystem<UPalmCarSignals>();
    bool bStops = Look.bDriven && Signals && Signals->ShowsBrake(Car);
    if (One.Plates[Tail].Num())
        if (const UMaterialInstanceDynamic* const Gone = One.Plates[Tail][0].Gone.Get())
            if (FLinearColor Glow; Gone->GetVectorParameterValue(FHashedMaterialParameterInfo(NameGlow), Glow)) bStops |= Look.bDriven && Glow.R > 2.f;
    const bool bRuns = Look.bDriven;
    if ((bRuns != One.bRuns || bStops != One.bStops) && Said < 24)
    {
        ++Said;
        UE_LOG(LogTemp, Display, TEXT("PALM_CARJEWEL lamps run=%d brake=%d low=%d dark=%.2f speed=%.0f"), bRuns ? 1 : 0, bStops ? 1 : 0, bRuns && Dark > .12f ? 1 : 0, Dark, Look.Speed);
    }
    One.bRuns = bRuns;
    One.bStops = bStops;
    One.Run = FMath::FInterpConstantTo(One.Run, bRuns ? 1.f : 0.f, Dt, bRuns ? 3.5f : 6.f);
    One.Stop = FMath::FInterpConstantTo(One.Stop, bStops ? 1.f : 0.f, Dt, bStops ? 30.f : 12.f);         // no filament: it is there at once
    One.Low = FMath::FInterpConstantTo(One.Low, bRuns && Dark > (One.Low > 0.f ? .08f : .12f) ? 1.f : 0.f, Dt, 4.f);

    // The glows before the lamps give way to the lamps themselves as one comes near (UPalmCarSignals, UPalmMapBeachCarLamps).
    if (const bool bWant = bRuns && One.Hung[Head].Num() && One.Hung[Tail].Num(); bWant != Car.ActorHasTag(Integrated))
    {
        if (bWant) Car.Tags.AddUnique(Integrated);
        else Car.Tags.Remove(Integrated);
    }

    const FVector4f Now(One.Run, One.Stop, One.Low, Dark + 8.f * FMath::Clamp(CVarJewelGlow.GetValueOnGameThread(), 0.f, 3.f));
    // Small steps are not worth the trouble, but the ends have to be reached.
    const auto Same = [](float A, float B) { return A == B || (FMath::Abs(A - B) < .008f && A > 0.f && A < 1.f); };
    if (Same(Now.X, One.Told.X) && Same(Now.Y, One.Told.Y) && Same(Now.Z, One.Told.Z) && FMath::Abs(Now.W - One.Told.W) < .008f) return;
    One.Told = Now;
    // By day a lamp has to stand against sunlit paint; after dark the same light would be a white hole in the picture. The picture itself is not touched for them.
    const float Strong = FMath::Clamp(CVarJewelGlow.GetValueOnGameThread(), 0.f, 3.f), Night = FMath::SmoothStep(.05f, .75f, Dark);
    const auto Say = [&One, Strong](int32 Slot, FLinearColor Light)
    {
        Light *= Strong;
        Light.A = 1.f;
        if (UMaterialInstanceDynamic* const Mine = One.Lit[Slot].Get()) Mine->SetVectorParameterValue(NameGlow, Light);
    };
    const FLinearColor White(.82f, .94f, 1.f), Warm(1.f, .97f, .90f), Red(1.f, .012f, .006f), Hot(1.f, .022f, .010f);
    const float Bar = One.Run * FMath::Lerp(7.5f, 2.6f, Night), Line = One.Run * FMath::Lerp(2.4f, .95f, Night), Brake = One.Stop * FMath::Lerp(24.f, 9.f, Night);
    const float Eyes = One.Low * FMath::Lerp(6.f, 3.8f, Night) + One.Run * .12f;
    Say(Guide, White * Bar);
    Say(Beam, Warm * Eyes);
    Say(RunLine, Red * Line);
    Say(Chip, Hot * (Brake + One.Run * .10f));
    Say(Cup, Red * (Brake * .18f + One.Run * .012f));
    // The coarser forms are wider and have no cover: the numbers keep the light of the whole lamp the same (area times brightness, .7 of it through the red cover).
    Say(Patch, Hot * (Brake * .313f + One.Run * .025f));
    Say(TailFar, Red * (Brake * .149f + Line * .105f + One.Run * .012f));
    Say(GuideFar, White * (Bar * .57f) + Warm * (Eyes * .17f));
    Say(Reflex, Red * (One.Run * .10f));
}

void UPalmCarJewel::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || bFailed) return;
    if (CVarJewel.GetValueOnGameThread() == 0)
    {
        if (Cars.Num()) Off();
        LookAt = 0.;
        return;
    }
    const double Now = World->GetRealTimeSeconds();
    if (Now >= LookAt || Now < LookAt - 5.)
    {
        LookAt = Now + .25;
        Cars.RemoveAllSwap([](const FCar& One) { return !One.Car.IsValid(); });
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
            if (APalmVehicle* const Car = Each.Get(); Car && Car->ActorHasTag(TEXT("Calima")) && !Cars.ContainsByPredicate([Car](const FCar& One) { return One.Car.Get() == Car; }))
                Cars.AddDefaulted_GetRef().Car = Car;
    }
    if (Cars.IsEmpty() || !Black.Look(World)) return;
    Black.Build([this]() { return Step(); });
    if (Built < PieceCount) return;

    const FPalmCityState& City = PalmCity::Now(World);
    const float Dark = PalmCity::Dark(World), Wet = FMath::RoundToFloat(FMath::Clamp(FMath::Max(City.Rain * 1.4f, City.Wet * .8f), 0.f, 1.f) * 16.f) / 16.f, Night = FMath::RoundToFloat(Dark * 16.f) / 16.f;
    if (Wet != WetShown || Night != NightShown)
    {
        WetShown = Wet;
        NightShown = Night;
        for (const int32 Slot : { int32(Cover), int32(Ruby) })
            if (UMaterialInstanceDynamic* const Skin = Cast<UMaterialInstanceDynamic>(Skins[Slot]))
            {
                Skin->SetScalarParameterValue(NameWet, Wet);
                Skin->SetScalarParameterValue(NameNeon, Night);
            }
    }
    for (FCar& One : Cars)
    {
        const APalmVehicle* const Car = One.Car.Get();
        if (!Car) continue;
        const FPalmCarLook Look = UPalmCarSignals::LookOf(*Car);
        if (!Look.Pieces[0]) continue;
        // A wheel that has come off, a car that was hidden: these go with them.
        for (const TArray<FHung>& Group : One.Hung)
            for (const FHung& Each : Group)
                if (UStaticMeshComponent* const Part = Each.Part.Get(); Part && Each.On.IsValid() && Part->GetVisibleFlag() != Each.On->GetVisibleFlag()) Part->SetVisibility(Each.On->GetVisibleFlag());
        // The holes turn faster than one can follow from walking pace on: then they are the rings they run together to, and nothing flickers behind the spokes.
        if (const bool bFast = FMath::Abs(Look.Speed) > (One.bFast ? 240.f : 330.f); bFast != One.bFast)
        {
            One.bFast = bFast;
            static const FName Names[3] = { TEXT("Albedo"), TEXT("Normals"), TEXT("SurfaceMask") };
            if (UMaterialInstanceDynamic* const Mine = One.Lit[Ring].Get())
                for (int32 I = 0; I < 3; ++I) if (UTexture2D* const Map = Pictures[(bFast ? 3 : 0) + I]) Mine->SetTextureParameterValue(Names[I], Map);
        }
        // After a blast the lacquer is black and dull (UPalmCrashFx): so is all this.
        const int32 Shell = Look.Pieces[0]->GetMaterialIndex(TEXT("Calima_11"));
        float Dull = 0.f;
        if (const UMaterialInterface* const Coat = Shell == INDEX_NONE ? nullptr : Look.Pieces[0]->GetMaterial(Shell)) Coat->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Clear Coat Top Roughness")), Dull);
        if (Dull > .5f && !One.bBurnt)
        {
            One.bBurnt = true;
            for (const TArray<FHung>& Group : One.Hung)
                for (const FHung& Each : Group)
                    if (UStaticMeshComponent* const Part = Each.Part.Get())
                        for (int32 I = 0; I < Part->GetNumMaterials(); ++I)
                            if (const int32 Slot = Stock->Pieces[Each.Shape].Slots[I]; Slot != Cover && Slot != Ruby) Part->SetMaterial(I, Soot);
        }
        else if (Dull <= .5f && One.bBurnt)
            for (int32 Group = 0; Group < Groups; ++Group) Undress(One, Group);         // it has been painted: all anew
        Shine(One, DeltaSeconds, Dark);
    }
}

FString UPalmCarJewel::Status() const
{
    FString Out = FString::Printf(TEXT("PALM_CARJEWEL on=%d pieces=%d cars=%d failed=%d near=%.2f"), CVarJewel.GetValueOnGameThread(), Built, Cars.Num(), bFailed ? 1 : 0, NearShown);
    for (const FCar& One : Cars)
        Out += FString::Printf(TEXT(" [head=%d tail=%d brakes=%d wheels=%d run=%.2f brake=%.2f low=%.2f fast=%d burnt=%d]"), One.Hung[Head].Num(), One.Hung[Tail].Num(), One.Hung[Brakes].Num(), One.Hung[Wheels].Num(),
            One.Run, One.Stop, One.Low, One.bFast ? 1 : 0, One.bBurnt ? 1 : 0);
    return Out;
}

static FAutoConsoleCommandWithWorldAndArgs GPalmCarJewelSay(TEXT("palm.CarJewel.Status"), TEXT("palm.CarJewel.Status: one line on the lamps and brakes of the Calima R."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        const UPalmCarJewel* const Self = World ? World->GetSubsystem<UPalmCarJewel>() : nullptr;
        UE_LOG(LogTemp, Display, TEXT("%s"), Self ? *Self->Status() : TEXT("PALM_CARJEWEL none"));
    }));
