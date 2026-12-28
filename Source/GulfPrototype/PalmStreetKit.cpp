#include "PalmStreetKit.h"

#include "PalmCityState.h"
#include "PalmFrontArt.h"
#include "PalmFrontStains.h"
#include "PalmFrontage.h"
#include "PalmMap.h"
#include "PalmMapBeachWk.h"
#include "PalmModel.h"
#include "PalmPicture.h"
#include "PalmViews.h"
#include "Algo/Find.h"
#include "Async/Async.h"
#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "StaticMeshAttributes.h"

namespace
{
TAutoConsoleVariable<int32> CVarKit(TEXT("palm.StreetKit"), 1, TEXT("1 = things stand along the walls of the promenade, bills hang there, and its plaster has aged. 0 = as the map has it."));
TAutoConsoleVariable<float> CVarKitGrain(TEXT("palm.StreetKit.Grain"), 1.8f, TEXT("How deep the relief of the plaster along the promenade is, times what the map says. 1 = as the map has it."));
TAutoConsoleVariable<int32> CVarKitDirt(TEXT("palm.StreetKit.Dirt"), 1, TEXT("1 = splashes at the foot of those walls, runs under their edges and sills, cracks. 0 = none. Read when they are put up."));
TAutoConsoleVariable<int32> CVarKitCloth(TEXT("palm.StreetKit.Cloth"), 1, TEXT("1 = the awnings of the promenade reflect as much as canvas does. 0 = as the map has them, brighter than white paper."));
TAutoConsoleVariable<int32> CVarKitFolds(TEXT("palm.StreetKit.Folds"), 0, TEXT("1 = those awnings have our folds in the place of their weave, too. It repeats every hand or two, and on a long awning that looks like shingles. Our own canopies hang in real ones. Read when the awnings are put up."));

TAutoConsoleVariable<int32> CVarKitCanopy(TEXT("palm.StreetKit.Canopy"), 1, TEXT("1 = canvas with folds, seams and tongues over the striped boards of the canopies. 0 = the boards alone."));
TAutoConsoleVariable<int32> CVarKitStrict(TEXT("palm.StreetKit.Strict"), 1, TEXT("1 = bills, cracks and things are put only where nine points lie on one bare wall and nothing else stands, and no bill hangs twice within 12 metres. 0 = as before. Read when they are put up."));
TAutoConsoleVariable<int32> CVarKitCanopyFar(TEXT("palm.StreetKit.CanopyFar"), 1, TEXT("1 = from where one cannot tell any more the canvas of a canopy is drawn with a fifth of its triangles. 0 = with all of them, however far it is."));
TAutoConsoleVariable<int32> CVarKitRest(TEXT("palm.StreetKit.Rest"), 1, TEXT("1 = the renderer is not asked for a shape of which nothing stands near enough to be drawn. 0 = it is asked from everywhere in the city, as before, and finds nothing."));
TAutoConsoleVariable<int32> CVarKitSay(TEXT("palm.StreetKit.Say"), 0, TEXT("1 = the log names every bill and every thing that was moved or left out, and why. Read when they are put up."));

// The shapes in the bundle, in its order: half their size on the ground, and how high they are.
enum EShape : int32 { Cabinet, Can, Chest, Carton, Crate, Truck, Bottle, Caution, Gas, Tub, Sack, Shapes };
const FVector Halves[Shapes] = {{26., 22., 112.}, {39., 28., 91.}, {27., 59., 46.}, {20., 26., 34.}, {15., 21., 26.}, {30., 35., 140.}, {14., 19., 66.}, {15., 18., 63.}, {17., 17., 55.}, {23., 32., 42.}, {23., 35., 18.}};
// Small things are gone before they are a point.
constexpr float Seen[Shapes] = {11000.f, 9000.f, 8000.f, 6000.f, 5500.f, 9000.f, 5000.f, 5000.f, 6000.f, 6500.f, 5000.f};

// Groups, seen from the pavement: to the right of the middle, out from the wall, up, turned. What stands on something follows the thing it stands on.
struct FPiece { int32 Shape; double R, O, U; float Yaw, Size; };
const FPiece Delivery[] = {{Chest, 0., 31., 0., 91.f, 1.f}, {Carton, -27., 31., 46., 84.f, 1.f}, {Crate, 26., 29., 46., 12.f, 1.f}, {Truck, 104., 40., 0., 14.f, 1.f},
    {Carton, -96., 30., 0., 97.f, 1.f}, {Carton, -94., 30., 34., 76.f, .86f}, {Crate, -142., 27., 0., 94.f, 1.f}};
const FPiece Service[] = {{Cabinet, 0., 25., 0., 0.f, 1.f}, {Can, -86., 34., 0., 8.f, 1.f}, {Tub, 70., 36., 0., 96.f, 1.f}, {Carton, 128., 28., 0., 81.f, .9f}};
const FPiece Kitchen[] = {{Crate, 0., 25., 0., 2.f, 1.f}, {Crate, 0., 25., 26., -3.f, 1.f}, {Crate, 1., 25., 52., 5.f, 1.f}, {Crate, 38., 26., 0., -6.f, 1.f}, {Crate, 38., 26., 26., 7.f, 1.f},
    {Can, -76., 34., 0., -10.f, 1.f}, {Gas, 82., 24., 0., 30.f, 1.f}, {Gas, 119., 25., 0., 170.f, 1.f}};
const FPiece Works[] = {{Sack, 0., 38., 0., 92.f, 1.f}, {Sack, 2., 38., 17., 86.f, 1.f}, {Sack, -1., 37., 34., 95.f, 1.f}, {Tub, -78., 38., 0., 84.f, 1.f}, {Caution, 70., 44., 0., 20.f, 1.f}, {Carton, 118., 30., 0., 88.f, 1.f}};
const FPiece Cafe[] = {{Crate, 0., 25., 0., 91.f, 1.f}, {Crate, 1., 25., 26., 87.f, 1.f}, {Carton, 0., 26., 52., 95.f, .8f}, {Crate, 48., 25., 0., 84.f, 1.f}, {Tub, -56., 30., 0., 92.f, .9f}, {Caution, -112., 40., 0., 24.f, 1.f}};
// The first of them stand before the terrace of a cafe, the others where a wall is as high as a man; one belongs to both.
const TConstArrayView<FPiece> Groups[] = {MakeArrayView(Cafe), MakeArrayView(Delivery), MakeArrayView(Service), MakeArrayView(Kitchen), MakeArrayView(Works)};
constexpr int32 AtTerrace = 2, AtWall = 1;     // so many of the first; from this one on

// The stretch of the avenue that has houses on its landward side, how far the pavement is from there, and how far the deepest court goes.
constexpr double AvenueFrom = 2500., AvenueTo = 38500., Pavement = -985., Deepest = 1650., Pace = 40.;
constexpr double Apart = 900., ApartLow = 440., Block = 3600.;
constexpr int32 Side = 2048, Sheet = 1024;
constexpr double SameApart = 1200.;            // the same bill does not hang nearer than this
const TCHAR* const WrongNames[] = {TEXT("fine"), TEXT("no_wall"), TEXT("uneven"), TEXT("turned"), TEXT("mixed"), TEXT("twin"), TEXT("crowded")};

float Dice(uint32 Seed, uint32 Salt) { return ((HashCombine(Seed, Salt * 7919u + 13u) * 2654435761u) >> 8) / float(1 << 24); }

bool Open(const TCHAR* File, int32 Wide, PalmPicture::EUse Use, int32 Drop, PalmPicture::FSizes& Out, int32 High = 0)
{
    FImage Image;
    if (!High) High = Wide;
    if (!FImageUtils::LoadImage(*(FPaths::ProjectDir() / TEXT("Resources/PalmDetail/Street") / File), Image) || Image.SizeX != Wide || Image.SizeY != High || Image.NumSlices != 1) return false;
    if (Image.Format != ERawImageFormat::BGRA8) Image.ChangeFormat(ERawImageFormat::BGRA8, Image.GammaSpace);
    TArray<FColor> Dots;
    Dots.Append(Image.AsBGRA8().GetData(), Wide * High);
    // Occlusion, roughness, metal becomes what the city's paint reads: metal, occlusion, nothing, gloss.
    if (Drop) for (FColor& C : Dots) C = FColor(C.B, C.R, 0, 255 - C.G);
    PalmPicture::Shrink(MoveTemp(Dots), Wide, High, Use, Out);
    for (; Drop > 0 && Out.Mips.Num() > 1; --Drop) { Out.Mips.RemoveAt(0); Out.W /= 2; Out.H /= 2; }
    return Out.Mips.Num() > 0;
}

// The bundle: whole numbers for everything but the places, see Tools/Street/kit.py.
bool Read(TArray<FPalmCast>& Into)
{
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *(FPaths::ProjectDir() / TEXT("Resources/PalmDetail/Street/Kit.phs")), FILEREAD_Silent) || Bytes.Num() < 12) return false;
    FMemoryReader In(Bytes);
    uint32 Magic = 0, Sum = 0, Many = 0;
    In << Magic << Sum << Many;
    if (Magic != 0x31534850u || Sum != FCrc::MemCrc32(Bytes.GetData() + 8, Bytes.Num() - 8) || Many != Shapes) return false;
    for (uint32 K = 0; K < Many; ++K)
    {
        uint32 Points = 0, Corners = 0;
        In << Points << Corners;
        if (!Points || Points > 65535 || !Corners || Corners > 60000 || Corners % 3 || In.Tell() + int64(Points) * 30 + int64(Corners) * 2 > Bytes.Num()) return false;
        TArray<FVector3f> At;
        TArray<int16> Frame;
        TArray<uint16> Uv, Index;
        At.SetNumUninitialized(Points); Frame.SetNumUninitialized(Points * 7); Uv.SetNumUninitialized(Points * 2); Index.SetNumUninitialized(Corners);
        In.Serialize(At.GetData(), Points * 12);
        In.Serialize(Frame.GetData(), Points * 14);
        In.Serialize(Uv.GetData(), Points * 4);
        In.Serialize(Index.GetData(), Corners * 2);
        FPalmCast& Cast = Into.AddDefaulted_GetRef();
        FMeshDescription& Mesh = *(Cast.Shape = MakeShared<FMeshDescription>());
        FStaticMeshAttributes Has(Mesh);
        Has.Register();
        auto Uvs = Has.GetVertexInstanceUVs();
        Uvs.SetNumChannels(1);
        Mesh.ReserveNewVertices(Points); Mesh.ReserveNewVertexInstances(Points); Mesh.ReserveNewTriangles(Corners / 3);
        const FPolygonGroupID Group = Mesh.CreatePolygonGroup();
        Has.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("S0"));
        Cast.Slots.Add(0);
        auto Where = Has.GetVertexPositions();
        auto Normals = Has.GetVertexInstanceNormals();
        auto Tangents = Has.GetVertexInstanceTangents();
        auto Signs = Has.GetVertexInstanceBinormalSigns();
        auto Colours = Has.GetVertexInstanceColors();
        TArray<FVertexInstanceID> Of;
        Of.Reserve(Points);
        for (uint32 I = 0; I < Points; ++I)
        {
            if (At[I].ContainsNaN() || At[I].GetAbsMax() > 400.f) return false;
            const int16* const F = &Frame[I * 7];
            const FVertexID Id = Mesh.CreateVertex();
            Where[Id] = At[I];
            const FVertexInstanceID V = Mesh.CreateVertexInstance(Id);
            Of.Add(V);
            Normals[V] = FVector3f(F[0], F[1], F[2]).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
            Tangents[V] = FVector3f(F[3], F[4], F[5]).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
            Signs[V] = F[6] < 0 ? -1.f : 1.f;
            Uvs.Set(V, 0, FVector2f(Uv[I * 2], Uv[I * 2 + 1]) / 65535.f);
            Colours[V] = FVector4f(1.f, 1.f, 1.f, 1.f);
        }
        for (uint32 I = 0; I < Corners; I += 3)
        {
            const uint16 A = Index[I], B = Index[I + 1], C = Index[I + 2];
            if (A >= Points || B >= Points || C >= Points) return false;
            if (A == B || B == C || C == A) continue;
            const FVertexInstanceID Three[] = {Of[A], Of[B], Of[C]};
            Mesh.CreateTriangle(Group, MakeArrayView(Three));
            ++Cast.Tris;
        }
    }
    return !In.IsError();
}

UMaterialInstanceDynamic* Paint(UObject* Owner, UTexture2D* Colour, UTexture2D* Bumps, UTexture2D* Mask, float Rough)
{
    UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    UMaterialInstanceDynamic* const Made = Base && Colour ? UMaterialInstanceDynamic::Create(Base, Owner) : nullptr;
    if (!Made) return nullptr;
    Made->SetTextureParameterValue(TEXT("Albedo"), Colour);
    Made->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
    Made->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
    Made->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
    Made->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
    Made->SetScalarParameterValue(TEXT("Roughness"), Rough);
    Made->SetScalarParameterValue(TEXT("Metallic"), 0.f);
    Made->SetScalarParameterValue(TEXT("Opacity"), 1.f);
    Made->SetScalarParameterValue(TEXT("UseSurfaceMask"), Bumps && Mask ? 1.f : 0.f);
    if (Bumps) Made->SetTextureParameterValue(TEXT("Normals"), Bumps);
    if (Mask) Made->SetTextureParameterValue(TEXT("SurfaceMask"), Mask);
    return Made;
}

// A piece of a stain picture on a wall, as PalmFrontShapes lays them: A is its upper left corner, and Past where along the picture it begins.
void Stain(FPalmModel& On, const FVector& A, double Long, double Tall, EPalmStain Kind, double Past, double V0, double V1)
{
    FVector2f P, Q;
    PalmFrontStains::Where(Kind, 0, P, Q);
    const float Y0 = FMath::Lerp(P.Y, Q.Y, float(V0)), Y1 = FMath::Lerp(P.Y, Q.Y, float(V1));
    for (double R = 0.; R < Long - .5;)
    {
        const double F = FMath::Frac((Past + R) / PalmFrontStains::Wide), W = FMath::Max(FMath::Min((1. - F) * PalmFrontStains::Wide, Long - R), .5);
        const FVector L = A + FVector(R, 0., 0.), M = L + FVector(W, 0., 0.), Low(0., -Tall, 0.);
        On.Quad(L, M, M + Low, L + Low, FVector2f(FMath::Lerp(P.X, Q.X, float(F)), Y0), FVector2f(FMath::Lerp(P.X, Q.X, float(FMath::Min(F + W / PalmFrontStains::Wide, 1.))), Y1), FPalmModel::Solid);
        R += W;
    }
}
void Scar(FPalmModel& On, double At, double Up, double O, double Half, double Long, EPalmStain Kind, int32 Which)
{
    const double Tall = PalmFrontStains::High(Kind), Is = FMath::Min(Long, Tall);
    if (Is < 8.) return;
    FVector2f P, Q;
    PalmFrontStains::Where(Kind, Which, P, Q);
    Q.Y = FMath::Lerp(P.Y, Q.Y, float(Is / Tall));
    On.Quad(FVector(At - Half, Up, O), FVector(At + Half, Up, O), FVector(At + Half, Up - Is, O), FVector(At - Half, Up - Is, O), P, Q, FPalmModel::Solid);
}
// Paper that was pasted by hand: a little askew, and its lower corners have come off.
void Bill(FPalmModel& On, double At, double Up, double O, double HalfWide, double HalfHigh, const FVector2f& A, const FVector2f& B, float Lean, float Curl)
{
    const double S = FMath::Sin(Lean), C = FMath::Cos(Lean);
    const auto P = [&](double X, double Y, double Off) { return FVector(At + X * C - Y * S, Up + X * S + Y * C, O + Off); };
    const float Mid = FMath::Lerp(A.Y, B.Y, .82f);
    const double Low = HalfHigh * (1. - 2. * .82);
    On.Quad(P(-HalfWide, HalfHigh, 0.), P(HalfWide, HalfHigh, 0.), P(HalfWide, Low, 0.), P(-HalfWide, Low, 0.), A, FVector2f(B.X, Mid), FPalmModel::Solid);
    On.Quad(P(-HalfWide, Low, 0.), P(HalfWide, Low, 0.), P(HalfWide, -HalfHigh, Curl), P(-HalfWide, -HalfHigh, Curl * .3), FVector2f(A.X, Mid), B, FPalmModel::Solid);
}
}

struct UPalmStreetKit::FStock
{
    TArray<FPalmCast> Casts;
    PalmPicture::FSizes Colour, Bumps, Mask, Print, Folds, Canvas, Creases;
    bool bProps = false, bPrint = false, bFolds = false, bCanvas = false;
    // What hangs on the walls, by stretch of the avenue and by the way the wall looks.
    struct FPart { FTransform At; FPalmModel Dirt, Print, Trim; };
    TMap<FIntVector, FPart> Parts;
    TArray<FIntVector> Order;
};

void UPalmStreetKit::Deinitialize()
{
    if (Reading.IsValid()) Reading.Wait();
    Holder = nullptr;       // it goes with the world
    Super::Deinitialize();
}

void UPalmStreetKit::Clear()
{
    if (Reading.IsValid()) Reading.Wait();
    Reading = {};
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Kept.Reset();
    Skin = Bills = nullptr;
    Stock.Reset();
    Runs.Reset(); Low.Reset(); High.Reset(); Places.Reset(); Sets.Reset(); Awnings.Reset();
    Deepen(1.f);
    Drape(false);
    Folds = nullptr;
    Stage = EStage::Waits;
    LevelNow = Next = Waited = Skipped = Printed = Plastered = Cut = 0;
    Hung.Reset();
    Shelves.Reset(); Canvases.Reset(); Dyed.Reset(); DyedLike.Reset(); DyedIn.Reset(); Racks.Reset(); Canopies.Reset(); Pasted.Reset(); WouldBe.Reset(); Stood.Reset();
    for (int32 K = 0; K < Wrongs; ++K) Why[K] = Before[K] = 0;
    Moved = Asked = Scars = ScarsOff = Holes = Nudged = InWall = InOther = Boards = ClothTris = ClothFar = Resting = 0;
    WetShown = -1.f;
}

void UPalmStreetKit::Deepen(float Much)
{
    DeepShown = Much;
    for (const auto& Each : Deeper)
        for (const TCHAR* const Name : {TEXT("Normal Intensity Layer 1"), TEXT("Detail Normal Intensity")})
            if (float Was = 0.f; Each.Key && Each.Value && Each.Key->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), Was)) Each.Value->SetScalarParameterValue(Name, Was * Much);
    for (const auto& Each : Theirs)
        if (UMaterialInstanceDynamic* const Own = Each.Key.Get(); Own && !Each.Value.bCloth)
        {
            Own->SetScalarParameterValue(TEXT("Normal Intensity Layer 1"), Each.Value.Layer * Much);
            Own->SetScalarParameterValue(TEXT("Detail Normal Intensity"), Each.Value.Detail * Much);
        }
}

namespace
{
bool Long(const UStaticMeshComponent* Part)
{
    const FVector E = Part->GetStaticMesh()->GetBounds().BoxExtent * Part->GetComponentScale().GetAbs();
    return FMath::Max(E.X, E.Y) > 120. && FMath::Min(E.X, E.Y) < 100. && FMath::Max(E.X, E.Y) > 1.5 * FMath::Min(E.X, E.Y) && E.Z < 90.;
}
}

bool UPalmStreetKit::Grain()
{
    const TArray<ULevel*>& All = GetWorld()->GetLevels();
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    for (int32 Left = 1500; Left > 0 && LevelNow < All.Num(); --Left)
    {
        const ULevel* const Level = All[LevelNow];
        if (!Level || Next >= Level->Actors.Num()) { ++LevelNow; Next = 0; continue; }
        const AActor* const Actor = Level->Actors[Next++];
        if (!IsValid(Actor) || Actor->IsHidden()) continue;
        Parts.Reset();
        Actor->GetComponents(Parts);
        for (UStaticMeshComponent* const Part : Parts)
        {
            if (!Part || !Part->GetStaticMesh()) continue;
            const FBoxSphereBounds& B = Part->Bounds;
            bool bAwning = false;
            if (B.Origin.X + B.BoxExtent.X < Pavement - Deepest || B.Origin.X - B.BoxExtent.X > Pavement || B.Origin.Y < AvenueFrom || B.Origin.Y > AvenueTo) continue;
            if (UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(Part)) Racks.Add(Many);
            for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
            {
                UMaterialInterface* const Was = Part->GetMaterial(Slot);
                float Deep = 0.f;
                UTexture* Relief = nullptr;
                // Whatever is painted with layers of plaster knows this number.
                if (!Was) continue;
                if (UMaterialInstanceDynamic* const Own = Cast<UMaterialInstanceDynamic>(Was))
                {
                    // Ours, from the last time.
                    if (Deeper.FindKey(Own)) { ++Plastered; bAwning |= Was->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("WindIntensity")), Deep); continue; }
                    // The houses wear paints of their own by now, for their colours. Those stay, and are told of the relief.
                    FTheirs* Held = Theirs.Find(Own);
                    if (!Held)
                    {
                        FTheirs New;
                        New.bCloth = Was->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("WindIntensity")), Deep) && Was->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("FabricMask")), Relief)
                            && Was->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Normal")), Relief);
                        if (New.bCloth)
                        {
                            New.Relief = Relief;
                            Was->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Falloff Inner Brightness")), New.Inner);
                            Was->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Falloff Brightness")), New.Outer);
                        }
                        else if (!Was->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Normal Intensity Layer 1")), New.Layer) || New.Layer <= 0.f) continue;
                        else Was->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Detail Normal Intensity")), New.Detail);
                        Held = &Theirs.Add(Own, New);
                    }
                    if (!Held->bCloth) ++Plastered;
                    else if (!Long(Part)) Held->bRound = true;
                    else if (Folds) { ++Plastered; bAwning = true; Hung.Add({Part, Own, Slot}); }
                    continue;
                }
                TObjectPtr<UMaterialInstanceDynamic>* Made = Deeper.Find(Was);
                if (!Made)
                {
                    // Cloth that the wind moves, on something much longer than it is deep: an awning, and not the round one over a table.
                    const bool bCloth = Folds && Was->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("WindIntensity")), Deep) && Was->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Normal")), Relief)
                        && Was->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("FabricMask")), Relief) && Long(Part);
                    if (!bCloth && (!Was->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Normal Intensity Layer 1")), Deep) || Deep <= 0.f)) continue;
                    Made = &Deeper.Add(Was, UMaterialInstanceDynamic::Create(Was, this));
                }
                const bool bCloth = *Made && Folds && Was->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("WindIntensity")), Deep);
                if (!*Made || (bCloth && !Long(Part))) continue;
                Part->SetMaterial(Slot, *Made);
                ++Plastered;
                bAwning |= bCloth;
            }
            if (bAwning && !Part->IsA<UInstancedStaticMeshComponent>()) Awnings.Add(Part);
        }
    }
    if (LevelNow < All.Num()) return false;
    // A house paints its awnings and the round ones over its tables in one cloth. The folds are for the awnings: those get a piece of their own.
    TMap<UMaterialInstanceDynamic*, UMaterialInstanceDynamic*> Pieces;
    for (const FHung& Each : Hung)
    {
        UMaterialInstanceDynamic* const Own = Each.Cloth.Get();
        UStaticMeshComponent* const Part = Each.Part.Get();
        const FTheirs* const Held = Own ? Theirs.Find(Own) : nullptr;
        if (!Held || !Held->bRound || !Part || Part->GetMaterial(Each.Slot) != Own) continue;
        UMaterialInstanceDynamic*& Piece = Pieces.FindOrAdd(Own);
        if (!Piece && Own->Parent)
        {
            Piece = UMaterialInstanceDynamic::Create(Own->Parent, this);
            if (Piece) Piece->CopyInterpParameters(Own);
        }
        if (Piece) { Part->SetMaterial(Each.Slot, Piece); ++Cut; }
    }
    for (const auto& Each : Pieces)
        if (Each.Value)
        {
            FTheirs New = Theirs.FindChecked(Each.Key);
            New.bRound = false;
            Theirs.Add(Each.Value, New);
        }
    Hung.Reset();
    return true;
}

void UPalmStreetKit::Drape(bool bOurs)
{
    // Cloth that is brighter than white paper in the sun shows no folds: with ours it reflects as much as canvas does.
    const bool bNow = bOurs && Folds;
    const bool bRelief = bNow && CVarKitFolds.GetValueOnGameThread() != 0;
    const auto Shine = [bNow](UMaterialInstanceDynamic& On, float Inner, float Outer)
    {
        if (Inner > 0.f) On.SetScalarParameterValue(TEXT("Falloff Inner Brightness"), Inner * (bNow ? .80f : 1.f));
        if (Outer > 0.f) On.SetScalarParameterValue(TEXT("Falloff Brightness"), Outer * (bNow ? .72f : 1.f));
    };
    for (const auto& Each : Deeper)
        if (UTexture* Was = nullptr; Each.Key && Each.Value && Each.Key->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("FabricMask")), Was) && Each.Key->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Normal")), Was))
        {
            Each.Value->SetTextureParameterValue(TEXT("Normal"), bRelief ? Folds.Get() : Was);
            float Inner = 0.f, Outer = 0.f;
            Each.Key->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Falloff Inner Brightness")), Inner);
            Each.Key->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Falloff Brightness")), Outer);
            Shine(*Each.Value, Inner, Outer);
        }
    for (const auto& Each : Theirs)
        if (UMaterialInstanceDynamic* const Own = Each.Key.Get(); Own && Each.Value.bCloth && !Each.Value.bRound && Each.Value.Relief.IsValid())
        {
            Own->SetTextureParameterValue(TEXT("Normal"), bRelief ? Folds.Get() : Each.Value.Relief.Get());
            Shine(*Own, Each.Value.Inner, Each.Value.Outer);
        }
}

bool UPalmStreetKit::Ray(FHitResult& Hit, const FVector& A, const FVector& B) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmStreetKit), true);
    Query.bReturnFaceIndex = true;
    for (int32 K = 0; K < 10; ++K)
    {
        if (!GetWorld()->LineTraceSingleByObjectType(Hit, A, B, FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return false;
        const UStaticMeshComponent* const Part = Cast<UStaticMeshComponent>(Hit.GetComponent());
        // Chairs, umbrellas, lamp posts and hedges are looked through; so is what has no shape at all, as a box that only stops people.
        if (Part && Part->IsVisible() && Part->GetStaticMesh())
        {
            const FVector E = Part->GetStaticMesh()->GetBounds().BoxExtent;
            if (FMath::Max(E.X, E.Y) >= 45. && (FMath::Min3(E.X, E.Y, E.Z) <= 46. || E.Z > 250.)) return true;
        }
        if (!Hit.GetComponent()) return false;
        Query.AddIgnoredComponent(Hit.GetComponent());
    }
    return false;
}

UPalmStreetKit::FFelt UPalmStreetKit::Touch(const FVector& From, const FVector& Way, double Far, double Up) const
{
    FFelt Is;
    FHitResult Hit, More;
    const FVector Eye = From + FVector(0., 0., Up);
    if (!Ray(Hit, Eye, Eye + Way * Far) || (Hit.ImpactNormal | Way) > -.985) return Is;
    // The new ground floors have aged already, and what the program itself puts up is not a wall of the map.
    if (const AActor* const Actor = Hit.GetActor(); !Actor || Actor->GetClass() == AActor::StaticClass()) return Is;
    const double Away = (Hit.ImpactPoint - Eye) | Way;
    if (Away < 12.) return Is;
    if (!Ray(More, Eye + Way * (Away - 7.), Eye + Way * (Away - 7.) - FVector(0., 0., Up + 70.)) || More.ImpactNormal.Z < .9) return Is;
    Is.Foot = More.ImpactPoint.Z;
    // What stands on a ledge is a pane.
    if (Away > 60. && (!Ray(More, Eye + Way * (Away - 44.), Eye + Way * (Away - 44.) - FVector(0., 0., Up + 70.)) || FMath::Abs(More.ImpactPoint.Z - Is.Foot) > 12.)) return Is;
    const auto Goes = [&](double Z, bool& bBehind)
    {
        const FVector A = FVector(Eye.X, Eye.Y, Z) + Way * (Away - 11.);
        bBehind = Ray(More, A, A + Way * 75.);
        return bBehind && FMath::Abs(((More.ImpactPoint - A) | Way) - 11.) < 8.;
    };
    bool bBehind = false;
    // The wall has to reach the ground, or it is a beam.
    if (!Goes(Is.Foot + 9., bBehind)) return Is;
    double Good = Eye.Z, Bad = 0.;
    for (const double Z : {55., 90., 125., 165., 210., 270., 340., 420.})
    {
        if (Is.Foot + Z <= Good) continue;
        if (Goes(Is.Foot + Z, bBehind)) Good = Is.Foot + Z; else { Bad = Is.Foot + Z; Is.bSill = bBehind; break; }
    }
    if (Bad > 0.) for (int32 K = 0; K < 4; ++K) { bool bAny; const double Mid = (Good + Bad) * .5; (Goes(Mid, bAny) ? Good : Bad) = Mid; }
    // The riser of a step is no wall.
    if (Good < Is.Foot + 24.) return Is;
    Is.Top = Good;
    Is.Away = Away;
    return Is;
}

void UPalmStreetKit::Close(const TArray<FFelt>& Row, const FVector& From, const FVector& Along, const FVector& Way, bool bPavement)
{
    for (int32 I = 0; I < Row.Num();)
    {
        if (Row[I].Away < 0.) { ++I; continue; }
        int32 J = I + 1;
        double Top = Row[I].Top;
        int32 Sills = Row[I].bSill, Last = I;
        // A low wall may carry posts and rails: it goes on below them, and what shows between them is no window.
        const auto Like = [](const FFelt& A, const FFelt& B)
        {
            const double Ha = A.Top - A.Foot, Hb = B.Top - B.Foot;
            return B.Away > 0. && FMath::Abs(A.Away - B.Away) < 2.5 && FMath::Abs(A.Foot - B.Foot) < 5.
                && ((A.bSill == B.bSill && (FMath::Abs(Ha - Hb) < 12. || FMath::Min(Ha, Hb) > 300.)) || (FMath::Max(Ha, Hb) < 200. && (FMath::Abs(Ha - Hb) < 12. || !(A.bSill && B.bSill))));
        };
        // One or two rays that something stood before do not end it.
        for (; J < Row.Num() && J - Last <= 3; ++J)
        {
            if (Row[J].Away < 0.) continue;
            if (!Like(Row[Last], Row[J])) break;
            Top = FMath::Min(Top, Row[J].Top);
            Sills += Row[J].bSill;
            Last = J;
        }
        J = Last + 1;
        if (J - I >= 2)
        {
            FRun& Run = Runs.AddDefaulted_GetRef();
            Run.Out = -Way;
            // It is only known to go from the first ray to the last.
            const FVector A = From + Along * (Pace * I) + Way * Row[I].Away, B = From + Along * (Pace * (J - 1)) + Way * Row[J - 1].Away;
            Run.From = ((B - A) | Run.Right()) > 0. ? A : B;
            Run.From.Z = Row[I].Foot;
            Run.Long = Pace * (J - 1 - I);
            Run.Top = Top - Row[I].Foot;
            Run.bSill = Sills * 10 > (J - I) * 9;
            Run.bPavement = bPavement && FMath::Abs(Row[I].Foot - From.Z) < 22.;
        }
        I = J;
    }
}

bool UPalmStreetKit::Feel()
{
    const int32 Many = FMath::FloorToInt32((AvenueTo - AvenueFrom) / Pace);
    const FVector Inland(-1., 0., 0.), Along(0., 1., 0.);
    FHitResult Hit;
    for (int32 K = 0; K < 4 && Next < Many; ++K, ++Next)
    {
        const FVector From(Pavement, AvenueFrom + Pace * Next, 0.);
        Low.Add(Touch(From, Inland, Deepest, 26.));
        FFelt Behind = Touch(From, Inland, Deepest, 215.);
        if (Low.Last().Away > 0. && FMath::Abs(Behind.Away - Low.Last().Away) < 9.) Behind.Away = -1.;
        High.Add(Behind);
    }
    if (Next < Many) return false;
    const FVector From(Pavement, AvenueFrom, 0.);
    Close(Low, From, Along, Inland, true);
    Close(High, From, Along, Inland, false);
    // Where there is a way between two houses their sides look at it.
    for (int32 I = 0; I < Many;)
    {
        const auto Way = [&](int32 K) { return Low[K].Away < 0. || Low[K].Away > 700.; };
        if (!Way(I)) { ++I; continue; }
        int32 J = I;
        while (J < Many && Way(J)) ++J;
        const double Wide = Pace * (J - I), Mid = AvenueFrom + Pace * (I + J - 1) * .5;
        if (Wide > 200. && Wide < 1700.)
            for (const double Turn : {1., -1.})
            {
                TArray<FFelt> Row;
                for (double Deep = 240.; Deep < 1500.; Deep += Pace) Row.Add(Touch(FVector(Pavement - Deep, Mid, 0.), Along * Turn, Wide * .5 + 260., 62.));
                Close(Row, FVector(Pavement - 240., Mid, 0.), Inland, Along * Turn, true);
            }
        I = J;
    }
    return true;
}

UPalmStreetKit::EWrong UPalmStreetKit::Bare(const FRun& Run, double At, double Up, double HalfWide, double HalfHigh, double& Depth) const
{
    constexpr double Off = 34.;
    const FVector Right = Run.Right();
    const UMaterialInterface* Stuff = nullptr;
    double Near = 1.e9, Far = -1.e9;
    // The middle first, then the corners: most places that are no good fail there.
    for (const int32 K : {4, 0, 2, 6, 8, 1, 3, 5, 7})
    {
        const FVector A = Run.From + Right * (At + HalfWide * (K % 3 - 1)) + FVector(0., 0., Up + HalfHigh * (K / 3 - 1)) + Run.Out * Off;
        FHitResult Hit;
        if (!Ray(Hit, A, A - Run.Out * (Off + 9.))) return NoWall;
        if ((Hit.ImpactNormal | Run.Out) < .996) return Turned;
        const double D = (Hit.ImpactPoint - Run.From) | Run.Out;
        Near = FMath::Min(Near, D);
        Far = FMath::Max(Far, D);
        if (Far - Near > .9 || FMath::Abs(D) > 8.) return Uneven;
        int32 Section = 0;
        const UMaterialInterface* const Is = Hit.FaceIndex >= 0 && Hit.GetComponent() ? Hit.GetComponent()->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, Section) : nullptr;
        if (Is && Stuff && Is != Stuff) return Mixed;
        if (Is) Stuff = Is;
    }
    Depth = Far;
    return Fine;
}

bool UPalmStreetKit::Paste(const FRun& Run, double& At, double& Up, double HalfWide, double HalfHigh, int32 First, int32 Step, int32 Kinds, int32 Sort, int32& Is, double& Depth)
{
    const FVector Right = Run.Right();
    const bool bStrict = CVarKitStrict.GetValueOnGameThread() != 0, bSay = CVarKitSay.GetValueOnGameThread() != 0;
    const double Size = FMath::Max(HalfWide, HalfHigh);
    const auto Spot = [&](double R, double U) { return Run.From + Right * R + FVector(0., 0., U); };
    const auto Same = [Sort](const TArray<FPasted>& All, const FVector& P, int32 Kind) { return All.ContainsByPredicate([&](const FPasted& O) { return O.Sort == Sort && O.Is == Kind && FVector::DistSquared(O.At, P) < FMath::Square(SameApart); }); };
    const auto Full = [&](const TArray<FPasted>& All, const FVector& P) { return All.ContainsByPredicate([&](const FPasted& O) { return (O.Out | Run.Out) > .9 && FVector::DistSquared(O.At, P) < FMath::Square(O.Half + HalfWide + 3.); }); };
    // What the rule before this one did there, for the log.
    ++Asked;
    const FVector Old = Spot(At, Up);
    EWrong Was = Bare(Run, At, Up, HalfWide, HalfHigh, Depth);
    if (Was == Fine) Was = Full(WouldBe, Old) ? Crowded : Same(WouldBe, Old, First) ? Twin : Fine;
    ++Before[Was];
    WouldBe.Add({Old, Run.Out, HalfWide, Sort, First});
    Is = First;
    if (!bStrict) { Depth = 0.; ++Why[Fine]; return true; }
    EWrong Now = Was;
    for (const double Lower : {0., -14.})
        for (const double Aside : {0., 34., -34., 68., -68., 102., -102.})
        {
            if (Lower < 0. && HalfHigh < 20.) break;
            const double R = At + Aside * (HalfWide < 20. ? .5 : 1.), U = Up + Lower;
            const EWrong Here = Aside == 0. && Lower == 0. && Was != Twin && Was != Crowded ? Was : Bare(Run, R, U, HalfWide, HalfHigh, Depth);
            const FVector P = Spot(R, U);
            if (Here != Fine) continue;
            if (Full(Pasted, P)) { Now = Crowded; continue; }
            int32 Kind = First, K = 0;
            for (; K < Kinds && Same(Pasted, P, Kind); ++K) Kind = (Kind + Step) % Kinds;
            if (K == Kinds) { Now = Twin; continue; }
            Is = Kind;
            const bool bElse = Aside != 0. || Lower != 0. || Kind != First;
            Moved += bElse;
            ++Why[Fine];
            Pasted.Add({P, Run.Out, HalfWide, Sort, Kind});
            if (bSay) UE_LOG(LogTemp, Display, TEXT("PALM_STREET_KIT_BILL sort=%d is=%d at=%.0f,%.0f,%.0f half=%.0f first=%s moved=%.0f,%.0f was=%d off=%.1f"), Sort, Kind, P.X, P.Y, P.Z, Size, WrongNames[Was], R - At, U - Up, First, Depth);
            At = R;
            Up = U;
            return true;
        }
    ++Why[Now == Fine ? Crowded : Now];
    if (bSay) UE_LOG(LogTemp, Display, TEXT("PALM_STREET_KIT_BILL sort=%d left out at=%.0f,%.0f,%.0f why=%s"), Sort, Old.X, Old.Y, Old.Z, WrongNames[Now]);
    return false;
}

void UPalmStreetKit::Reach(const FRun& Run, double Up, TArray<FVector2D>& Into) const
{
    Into.Reset();
    if (!CVarKitStrict.GetValueOnGameThread()) { Into.Add(FVector2D(0., Run.Long)); return; }
    const FVector Right = Run.Right();
    const int32 Many = FMath::Max(1, FMath::CeilToInt32(Run.Long / 30.));
    const double Wide = Run.Long / Many;
    bool bOpen = false;
    for (int32 K = 0; K < Many; ++K)
    {
        FHitResult Hit;
        const FVector A = Run.From + Right * (Wide * (K + .5)) + FVector(0., 0., Up) + Run.Out * 30.;
        const bool bThere = Ray(Hit, A, A - Run.Out * 36.) && (Hit.ImpactNormal | Run.Out) > .985 && FMath::Abs((Hit.ImpactPoint - Run.From) | Run.Out) < 3.;
        if (bThere && !bOpen) Into.Add(FVector2D(Wide * K, Wide * (K + 1)));
        else if (bThere) Into.Last().Y = Wide * (K + 1);
        bOpen = bThere;
    }
}

bool UPalmStreetKit::Meets(const FVector& Ground, const FVector& Half, float Yaw) const
{
    const FQuat Turn(FRotator(0., Yaw, 0.));
    const FVector X = Turn.GetAxisX(), Y = Turn.GetAxisY();
    for (const FStood& Each : Stood)
    {
        if (Ground.Z > Each.At.Z + Each.Half.Z - 2. || Each.At.Z > Ground.Z + Half.Z - 2.) continue;       // one on the other
        const FVector To = Each.At - Ground;
        if (To.SizeSquared2D() > FMath::Square(Half.Size2D() + Each.Half.Size2D())) continue;
        const FQuat Other(FRotator(0., Each.Yaw, 0.));
        const FVector A = Other.GetAxisX(), B = Other.GetAxisY();
        bool bApart = false;
        for (const FVector& N : {X, Y, A, B})
            bApart |= FMath::Abs(To | N) > FMath::Abs(X | N) * Half.X + FMath::Abs(Y | N) * Half.Y + FMath::Abs(A | N) * Each.Half.X + FMath::Abs(B | N) * Each.Half.Y - .4;
        if (!bApart) return true;
    }
    return false;
}

bool UPalmStreetKit::Free(const FVector& Ground, const FVector& Half, float Yaw) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmStreetKitFree), false);
    FCollisionObjectQueryParams Of(ECC_WorldStatic);
    Of.AddObjectTypesToQuery(ECC_WorldDynamic);
    const FQuat Turn(FRotator(0., Yaw, 0.));
    const FVector In(Half.X * .86, Half.Y * .86, FMath::Max(Half.Z * .5 - 7., 4.));
    if (GetWorld()->OverlapAnyTestByObjectType(Ground + FVector(0., 0., 9. + In.Z), Turn, Of, FCollisionShape::MakeBox(In), Query)) return false;
    // What has a body only for rays is found with rays.
    Query.bTraceComplex = true;
    FHitResult Hit;
    const FVector Up(0., 0., FMath::Min(24., Half.Z * .6)), X = Turn.RotateVector(FVector(In.X, In.Y, 0.)), Y = Turn.RotateVector(FVector(In.X, -In.Y, 0.));
    for (const FVector& D : {X, Y})
        for (int32 K = 0; K < 6 && GetWorld()->LineTraceSingleByObjectType(Hit, Ground + Up - D, Ground + Up + D, Of, Query); ++K)
        {
            // Dead leaves and scraps of paper are in nobody's way.
            const UPrimitiveComponent* const Part = Hit.GetComponent();
            const UStaticMeshComponent* const Shape = Cast<UStaticMeshComponent>(Part);
            if (!Shape || !Shape->GetStaticMesh() || Shape->GetStaticMesh()->GetBounds().BoxExtent.Z > 24. || K == 5) return false;
            Query.AddIgnoredComponent(Part);
        }
    // All round it, at its foot and near its top: nothing may reach into it.
    if (CVarKitStrict.GetValueOnGameThread())
    {
        const FVector Ax = Turn.GetAxisX() * Half.X, Ay = Turn.GetAxisY() * Half.Y;
        for (const double Tall : {5., FMath::Max(8., Half.Z * .9)})
        {
            const FVector C[] = {Ground + Ax + Ay, Ground + Ax - Ay, Ground - Ax - Ay, Ground - Ax + Ay};
            for (int32 I = 0; I < 4; ++I)
                if (Ray(Hit, C[I] + FVector(0., 0., Tall), C[(I + 1) % 4] + FVector(0., 0., Tall))) return false;
        }
    }
    // Whoever walks along there keeps his way.
    TArray<PalmBeachWalk::FStretch, TInlineAllocator<16>> Ways;
    PalmBeachWalk::Stretches(Ground, 400., Ways);
    for (const PalmBeachWalk::FStretch& Each : Ways)
    {
        // How far it reaches towards him.
        const FVector To = (Each.Near - Ground).GetSafeNormal2D();
        const double Reach = To.IsZero() ? Half.Size2D() : FMath::Abs(To | Turn.GetAxisX()) * Half.X + FMath::Abs(To | Turn.GetAxisY()) * Half.Y;
        if (Each.Away < Each.Half + Reach + 12.) return false;
    }
    return true;
}

bool UPalmStreetKit::Set(const FRun& Run, double At, int32 Which, uint32 Seed)
{
    const FVector Right = Run.Right();
    const float Faces = Run.Out.Rotation().Yaw - 90.f;
    const double Flip = Dice(Seed, 3) < .5f ? -1. : 1.;
    const bool bStrict = CVarKitStrict.GetValueOnGameThread() != 0, bSay = CVarKitSay.GetValueOnGameThread() != 0;
    FHitResult Hit;
    bool bLast = false;
    int32 Many = 0;
    double Rise = 0.;
    FVector2D Shift(0., 0.);            // of what stands on the ground, for what stands on it
    for (const FPiece& Each : Groups[Which])
    {
        const FVector Half = Halves[Each.Shape] * Each.Size;
        const float Yaw = Faces + Each.Yaw * float(Flip) + (Dice(Seed, 20u + Many) - .5f) * 7.f;
        const FQuat Turn(FRotator(0., Yaw, 0.));
        // As far as it reaches towards the wall behind it, however it is turned.
        const double Deep = FMath::Abs(Turn.GetAxisX() | Run.Out) * Half.X + FMath::Abs(Turn.GetAxisY() | Run.Out) * Half.Y;
        const auto Place = [&](double R, double O) { return Run.From + Right * (At + Each.R * Flip + R) + Run.Out * (Each.O + O); };
        const auto Stands = [&](const FVector& Spot, double R)
        {
            const double X = At + Each.R * Flip + R;
            return X > 8. && X < Run.Long - 8. && Ray(Hit, Spot + FVector(0., 0., 70.), Spot - FVector(0., 0., 30.)) && Hit.ImpactNormal.Z > .985 && FMath::Abs(Hit.ImpactPoint.Z - Run.From.Z) < 14.;
        };
        if (Each.U <= 0.)
        {
            const FVector Old = Place(0., 0.);
            const bool bInWall = Deep > Each.O + .5, bInOther = Meets(FVector(Old.X, Old.Y, Run.From.Z), Half, Yaw);
            InWall += bInWall;
            InOther += bInOther;
            Shift = FVector2D(0., 0.);
            bLast = false;
            if (!bStrict) bLast = Stands(Old, 0.) && Free(Hit.ImpactPoint, Half, Yaw);
            else
            {
                const double Off = FMath::Max(0., Deep + 1.2 - Each.O);
                for (const double Out : {0., 6., 13.})
                {
                    for (const double Aside : {0., 9., -9., 18., -18., 30., -30.})
                    {
                        const FVector Spot = Place(Aside, Off + Out);
                        if (!Stands(Spot, Aside) || Meets(Hit.ImpactPoint, Half, Yaw) || !Free(Hit.ImpactPoint, Half, Yaw)) continue;
                        Shift = FVector2D(Aside, Off + Out);
                        bLast = true;
                        break;
                    }
                    if (bLast) break;
                }
                const bool bNudged = bLast && (Shift.X != 0. || Shift.Y > .5);
                Nudged += bNudged;
                if (bSay && (!bLast || bNudged || bInWall || bInOther))
                    UE_LOG(LogTemp, Display, TEXT("PALM_STREET_KIT_THING shape=%d group=%d at=%.0f,%.0f in_wall=%d in_other=%d %s by=%.0f,%.0f"), Each.Shape, Which, Old.X, Old.Y, bInWall ? 1 : 0, bInOther ? 1 : 0, bLast ? TEXT("moved") : TEXT("left out"), Shift.X, Shift.Y);
            }
            Rise = Hit.ImpactPoint.Z;
            if (!bLast) ++Skipped;
        }
        if (!bLast) continue;
        const FVector Spot = Place(Shift.X, Shift.Y), Foot(Spot.X, Spot.Y, Rise + Each.U);
        if (bStrict && Each.U > 0. && Meets(Foot, Half, Yaw)) { ++Skipped; continue; }
        Places[Each.Shape].Add(FTransform(FRotator(0., Yaw, 0.), Foot, FVector(Each.Size)));
        Stood.Add({Foot, Half, Yaw});
        ++Many;
    }
    if (Many) Sets.Add(Run.From + Right * At);
    return Many > 0;
}

void UPalmStreetKit::Hems()
{
    if (!CVarKitDirt.GetValueOnGameThread()) return;
    constexpr int32 Steps = 6;
    constexpr double Column = 50., Lift = 2.4;
    FVector2f RunA, RunB, HemA, HemB;
    PalmFrontStains::Where(EPalmStain::Runs, 0, RunA, RunB);
    PalmFrontStains::Where(EPalmStain::Splash, 0, HemA, HemB);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmStreetKitHems), true);
    for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Awnings)
    {
        UStaticMeshComponent* const Part = Each.Get();
        if (!Part || !Part->GetStaticMesh()) continue;
        const FBox Box = Part->GetStaticMesh()->GetBoundingBox();
        const FTransform& T = Part->GetComponentTransform();
        // It hangs on a wall along its Y and comes out along X, one way or the other.
        const FVector Size = Box.GetSize(), Middle = Box.GetCenter();
        if (Size.Y < Size.X) continue;
        const FVector Out = T.GetUnitAxis(EAxis::X) * (Middle.X < 0. ? -1. : 1.);
        const int32 Quarter = FMath::RoundToInt32(Out.Rotation().Yaw / 90.);
        const FVector Square = FRotator(0., Quarter * 90., 0.).Vector(), Right = Square ^ FVector::UpVector;
        if ((Out | Square) < .999) continue;
        const FBox Its = Part->Bounds.GetBox();
        const double Wide = Size.Y * FMath::Abs(T.GetScale3D().Y), Deep = Size.X * FMath::Abs(T.GetScale3D().X);
        const FVector Centre = T.TransformPosition(FVector(Middle.X, Middle.Y, 0.)), Corner = Centre - Right * (Wide * .5) - Square * (Deep * .5);
        const FIntVector Key(FMath::FloorToInt32(Corner.Y / Block), Quarter, 1);
        FStock::FPart* Of = Stock->Parts.Find(Key);
        if (!Of)
        {
            Of = &Stock->Parts.Add(Key);
            Of->At = FTransform(FRotator(0., Quarter * 90., 0.), FVector(Corner.X, Corner.Y, 0.));
            Of->Dirt.bInside = false;
            Stock->Order.Add(Key);
        }
        const auto Point = [&](double R, double O, FVector& At)
        {
            FHitResult Hit;
            const FVector From = Corner + Right * R + Square * O;
            if (!Part->LineTraceComponent(Hit, FVector(From.X, From.Y, Its.Max.Z + 20.), FVector(From.X, From.Y, Its.Min.Z - 5.), Query) || Hit.ImpactNormal.Z < .3) return false;
            const FVector Off = Hit.ImpactPoint + Hit.ImpactNormal * Lift - Of->At.GetLocation();
            At = FVector(Off | Right, Off.Z, Off | Square);
            return true;
        };
        const double Past = FMath::Abs(Corner.Y);
        TArray<FVector, TInlineAllocator<16>> Was, Now;
        const int32 Many = FMath::CeilToInt32((Wide - 6.) / Column);
        for (int32 K = 0; K <= Many; ++K)
        {
            const double R = FMath::Min(3. + K * Column, Wide - 3.);
            Now.Reset();
            for (int32 S = 0; S <= Steps; ++S)
            {
                FVector At;
                if (!Point(R, FMath::Lerp(4., Deep - 5., double(S) / Steps), At)) break;
                Now.Add(At);
            }
            if (Now.Num() == Steps + 1 && Was.Num() == Steps + 1)
            {
                const float A = float(FMath::Frac((Past + (K - 1) * Column) / PalmFrontStains::Wide)), B = FMath::Min(1.f, A + float((Now[0].X - Was[0].X) / PalmFrontStains::Wide));
                for (int32 S = 0; S < Steps; ++S)
                {
                    // Runs from the wall on down, and towards the hem what has soaked in there.
                    const bool bHem = S >= Steps / 2;
                    const FVector2f &P = bHem ? HemA : RunA, &Q = bHem ? HemB : RunB;
                    const float V0 = bHem ? float(S - Steps / 2) / (Steps - Steps / 2) : float(S) / Steps, V1 = bHem ? float(S + 1 - Steps / 2) / (Steps - Steps / 2) : float(S + 1) / Steps;
                    Of->Dirt.Quad(Was[S], Now[S], Now[S + 1], Was[S + 1], FVector2f(FMath::Lerp(P.X, Q.X, A), FMath::Lerp(P.Y, Q.Y, V0)), FVector2f(FMath::Lerp(P.X, Q.X, B), FMath::Lerp(P.Y, Q.Y, V1)), FPalmModel::Solid);
                }
            }
            Was = Now;
        }
    }
}

void UPalmStreetKit::Dress()
{
    Places.Reset();
    Places.SetNum(Shapes);
    int32 Turns[2] = {0, 0};
    const bool bDirt = CVarKitDirt.GetValueOnGameThread() != 0;
    const double Tries[] = {0., 55., -55., 110., -110.};
    for (const FRun& Run : Runs)
    {
        const uint32 Seed = HashCombine(GetTypeHash(FMath::RoundToInt32(Run.From.X / 40.)), GetTypeHash(FMath::RoundToInt32(Run.From.Y / 40.)));
        const FVector Right = Run.Right();
        const int32 Quarter = FMath::RoundToInt32(Run.Out.Rotation().Yaw / 90.);
        const FIntVector Key(FMath::FloorToInt32(Run.From.Y / Block), Quarter, 0);
        FStock::FPart* Part = Stock->Parts.Find(Key);
        if (!Part)
        {
            Part = &Stock->Parts.Add(Key);
            Part->At = FTransform(FRotator(0., Quarter * 90., 0.), FVector(Run.From.X, Run.From.Y, 0.));
            Part->Dirt.bInside = Part->Print.bInside = Part->Trim.bInside = false;
            Stock->Order.Add(Key);
        }
        const FVector Off = Run.From - Part->At.GetLocation();
        const FVector Origin(Off | Right, Run.From.Z, Off | Run.Out);
        const double Past = FMath::Abs(Run.From.Y) + FMath::Abs(Run.From.X) * .7;
        if (bDirt)
        {
            FPalmModel& On = Part->Dirt;
            On.Origin = Origin;
            const double Thrown = PalmFrontStains::High(EPalmStain::Splash), Tall = FMath::Min(Run.Top - 1., Thrown), Drop = PalmFrontStains::High(EPalmStain::Runs);
            TArray<FVector2D> Bits;
            if (Tall > 10.)
            {
                Reach(Run, FMath::Min(14., Tall * .5), Bits);
                Holes += Bits.Num() != 1 || Bits[0].X > 0. || Bits[0].Y < Run.Long - .5;
                for (const FVector2D& Bit : Bits) Stain(On, FVector(Bit.X, Tall, .9), Bit.Y - Bit.X, Tall, EPalmStain::Splash, Past + Bit.X, 1. - Tall / Thrown, 1.);
            }
            // Under an edge that stands in the rain. The wall that goes on up to the ceiling has a roof over it.
            if (Run.Top < 330.)
            {
                const double Long = FMath::Min(Run.Top - 2., Drop) * (Run.bSill ? .8 : 1.);
                Reach(Run, Run.Top - FMath::Min(9., Run.Top * .3), Bits);
                if (Long > 14.) for (const FVector2D& Bit : Bits) Stain(On, FVector(Bit.X, Run.Top - .5, 1.2), Bit.Y - Bit.X, Long, EPalmStain::Runs, Past + 131. + Bit.X, 0., Long / Drop);
                if (Run.bSill) for (const double At : {9., Run.Long - 9.}) if (Bits.ContainsByPredicate([At](const FVector2D& Bit) { return Bit.X < At && At < Bit.Y; })) Scar(On, At, Run.Top - .5, 1.5, 12., Run.Top - 3., EPalmStain::Drip, int32(Seed % 4u) + (At > 10. ? 1 : 0));
            }
            for (double At = 120. + 260. * Dice(Seed, 1); At < Run.Long - 60. && Run.Top > 190.; At += 420. + 380. * Dice(Seed, 2))
            {
                const uint32 Own = HashCombine(Seed, uint32(At));
                const double Up = FMath::Lerp(105., FMath::Min(Run.Top - 8., 300.), double(Dice(Own, 1)));
                const EPalmStain Kind = Dice(Own, 2) < .55f ? EPalmStain::Crack : EPalmStain::Damp;
                const double Tall2 = FMath::Min(200., PalmFrontStains::High(Kind)) * .5;
                double Depth = 0., Aside = 0.;
                // It may not run over a frame, round a corner or across a door.
                if (CVarKitStrict.GetValueOnGameThread())
                {
                    const double* const Good = Algo::FindByPredicate(Tries, [&](double D) { return Bare(Run, At + D, Up - Tall2, 44., Tall2 - 4., Depth) == Fine; });
                    if (!Good) { ++ScarsOff; continue; }
                    Aside = *Good;
                }
                ++Scars;
                Scar(On, At + Aside, Up, Depth + 1.5, 50., 200., Kind, int32(Own % 2u));
            }
        }
        // Bills and notices, where a bare wall is high enough and somebody comes by.
        if (Run.Top > 175. && Run.Long > 150.)
            for (double At = 80. + 200. * Dice(Seed, 5); At < Run.Long - 70.; At += 620. + 700. * Dice(Seed, 6))
            {
                const uint32 Own = HashCombine(Seed, uint32(At) + 77u);
                if (Dice(Own, 0) > .7f) continue;
                FPalmModel& On = Part->Print;
                On.Origin = Origin;
                const int32 Many = 1 + int32(Dice(Own, 1) * 2.9f), First = int32(Own % 8u);
                for (int32 K = 0; K < Many && At + K * 66. < Run.Long - 34.; ++K)
                {
                    int32 Is = 0;
                    double Here = At + K * 66., Up = FMath::Min(142., Run.Top - 50.) + 5. * (Dice(Own, 8u + K) - .5f), Depth = 0.;
                    if (!Paste(Run, Here, Up, 30., 45., (First + K * 3) % 8, 3, 8, 0, Is, Depth)) continue;
                    const FVector2f A((Is % 4) * .25f + .002f, (Is / 4) * .375f + .002f), B((Is % 4 + 1) * .25f - .002f, (Is / 4 + 1) * .375f - .002f);
                    Bill(On, Here, Up, Depth + 1.9 + .1 * K, 30., 45., A, B, (Dice(Own, 12u + K) - .5f) * .05f, .5f + 3.2f * Dice(Own, 16u + K));
                    ++Printed;
                }
            }
        // And stickers on what is lower.
        else if (Run.bPavement && Run.Top > 34. && Run.Long > 120.)
            for (double At = 60. + 300. * Dice(Seed, 5); At < Run.Long - 20.; At += 380. + 900. * Dice(Seed, 6))
            {
                const uint32 Own = HashCombine(Seed, uint32(At) + 33u);
                int32 Is = 0;
                double Here = At, Up = FMath::Min(Run.Top - 14., 40. + 60. * Dice(Own, 2)), Depth = 0.;
                if (!Paste(Run, Here, Up, 6.5, 6.5, int32(Own % 16u), 5, 16, 1, Is, Depth)) continue;
                const FVector2f A((Is % 8) * .125f + .002f, .75f + (Is / 8) * .125f + .002f);
                Part->Print.Origin = Origin;
                Bill(Part->Print, Here, Up, Depth + 1.9, 6.5, 6.5, A, A + FVector2f(.121f, .121f), (Dice(Own, 3) - .5f) * .5f, .1f);
                ++Printed;
            }
    }
    // The groups: near the ends of a wall, where a door, a stair or a way in is not far. Each kind comes round again only after the others.
    TArray<int32> By;
    for (int32 I = 0; I < Runs.Num(); ++I) if (Runs[I].bPavement && Runs[I].Long > 230. && Runs[I].Top > 40.) By.Add(I);
    By.Sort([this](int32 A, int32 B) { return Runs[A].From.Y < Runs[B].From.Y; });
    for (const int32 I : By)
    {
        const FRun& Run = Runs[I];
        const uint32 Seed = HashCombine(GetTypeHash(FMath::RoundToInt32(Run.From.Y / 40.)), 911u + uint32(FMath::RoundToInt32(Run.From.X / 40.)));
        // In a way between two houses it is the end that one sees from the street.
        const bool bFar = Run.Right().X > .5;
        for (const double At : {bFar ? Run.Long - 165. : 165., bFar ? 165. : Run.Long - 165., Run.Long * .5})
        {
            const FVector Spot = Run.From + Run.Right() * At;
            if (At < 100. || At > Run.Long - 60. || Sets.ContainsByPredicate([&](const FVector& Each) { return FVector::DistSquaredXY(Each, Spot) < FMath::Square(Run.Top < 120. ? ApartLow : Apart); })) continue;
            int32& Turn = Turns[Run.Top < 120. ? 0 : 1];
            const int32 Which = Run.Top < 120. ? Turn % AtTerrace : AtWall + Turn % (int32(UE_ARRAY_COUNT(Groups)) - AtWall);
            if (Set(Run, At, Which, HashCombine(Seed, uint32(At)))) ++Turn;
        }
    }
}

void UPalmStreetKit::Dye(float Wet)
{
    // As the boards below are painted, but no whiter than canvas; and it is darker when it is wet.
    for (int32 K = 0; K < Dyed.Num(); ++K)
    {
        if (!Dyed[K]) continue;
        FLinearColor C;
        if (const UMaterialInterface* const Like = DyedLike[K].Get())
        {
            if (Like->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Albedo Color")), C)) DyedIn[K] = C * .80f;
            else if (Like->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Color")), C)) DyedIn[K] = C * 1.05f;
        }
        const float Dry = 1.f - .26f * Wet;
        Dyed[K]->SetVectorParameterValue(TEXT("Tint"), FLinearColor(FMath::Min(DyedIn[K].R, .82f) * Dry, FMath::Min(DyedIn[K].G, .81f) * Dry, FMath::Min(DyedIn[K].B, .78f) * Dry, 1.f));
        Dyed[K]->SetScalarParameterValue(TEXT("Roughness"), FMath::Lerp(.88f, .56f, Wet));
    }
}

bool UPalmStreetKit::Sew()
{
    if (!Stock->bCanvas || !CVarKitCanopy.GetValueOnGameThread()) return true;
    if (Next == 0)
    {
        bCanopyFar = CVarKitCanopyFar.GetValueOnGameThread() != 0;
        TArray<PalmStreetCanvas::FBoard> All;
        const FBox Within(FVector(Pavement - Deepest, AvenueFrom, -1000.), FVector(Pavement + 400., AvenueTo, 3000.));
        for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& Each : Racks) if (Each.IsValid() && Each->IsVisible()) PalmStreetCanvas::Gather(*Each, Within, All);
        Racks.Reset();
        PalmStreetCanvas::Sort(MoveTemp(All), Canopies);
        UTexture2D* const Colour = Canopies.Num() ? PalmPicture::Make(Stock->Canvas, false) : nullptr;
        UTexture2D* const Creases = Colour ? PalmPicture::Make(Stock->Creases, false) : nullptr;
        Stock->Canvas = {};
        Stock->Creases = {};
        if (!Colour || !Creases) { Canopies.Reset(); return true; }
        Kept.Add(Colour);
        Kept.Add(Creases);
        // The boards of one paint get one cloth.
        for (PalmStreetCanvas::FCanopy& Each : Canopies)
            for (PalmStreetCanvas::FBoard& Board : Each.Boards)
            {
                ++Boards;
                int32 K = DyedLike.IndexOfByPredicate([&](const TWeakObjectPtr<UMaterialInterface>& Like) { return Like.Get() == Board.Paint; });
                if (K == INDEX_NONE)
                {
                    K = Dyed.Add(Paint(this, Colour, Creases, nullptr, .88f));
                    DyedLike.Add(Board.Paint);
                    DyedIn.Add(FLinearColor(.72f, .71f, .68f));
                }
                Board.Paint = Dyed[K];
            }
        Dye(0.f);
    }
    if (!Canopies.IsValidIndex(Next)) { Canopies.Reset(); return true; }
    const PalmStreetCanvas::FCanopy& Of = Canopies[Next++];
    TArray<UMaterialInterface*> Paints;
    for (const PalmStreetCanvas::FBoard& Board : Of.Boards) if (Board.Paint) Paints.AddUnique(Board.Paint);
    if (Paints.Num() == 0) return false;
    const FVector Origin = Of.Boards[0].Middle;
    const uint32 Seed = HashCombine(GetTypeHash(FMath::RoundToInt32(Origin.X / 10.)), GetTypeHash(FMath::RoundToInt32(Origin.Y / 10.)));
    FPalmCast Far;
    const FPalmCast Cloth = PalmStreetCanvas::Sew(Of, Origin, Seed, Paints, &Far);
    UStaticMesh* const Mesh = PalmStreetCanvas::Mesh(this, Cloth, Far, Paints);
    if (!Mesh) return false;
    Kept.Add(Mesh);
    ClothTris += Cloth.Tris;
    ClothFar += Far.Tris;
    UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetReceivesDecals(false);
    Part->SetVisibleInRayTracing(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetupAttachment(Holder->GetRootComponent());
    Part->SetRelativeLocation(Origin);
    Part->SetCullDistance(16000.f);         // the boards below it look the same from there
    Part->SetForcedLodModel(bCanopyFar ? 0 : 1);
    Part->RegisterComponent();
    Canvases.Add(Part);
    return false;
}

bool UPalmStreetKit::Build()
{
    if (Next < Shapes)
    {
        const int32 K = Next++;
        if (!Stock->bProps || !Skin || Places[K].Num() == 0) return false;
        UMaterialInterface* const By[] = {Skin};
        UStaticMesh* const Mesh = Stock->Casts[K].Mesh(this, MakeArrayView(By));
        if (!Mesh) return false;
        Kept.Add(Mesh);
        if (UInstancedStaticMeshComponent* const Part = PalmTinyMany(Holder, Mesh, true, false))
        {
            Part->SetCullDistances(int32(Seen[K] * .8f), int32(Seen[K]));
            Part->AddInstances(Places[K], false, true);
            Part->RegisterComponent();
            FShelf& Shelf = Shelves.AddDefaulted_GetRef();
            Shelf.Part = Part;
            Shelf.Far = Seen[K];
            const FBox Own = Mesh->GetBoundingBox();
            for (const FTransform& Each : Places[K]) Shelf.Box += Own.TransformBy(Each);
        }
        return false;
    }
    const int32 K = Next++ - Shapes;
    if (!Stock->Order.IsValidIndex(K)) return true;
    const FStock::FPart& Of = Stock->Parts[Stock->Order[K]];
    const UPalmFrontage* const Front = GetWorld()->GetSubsystem<UPalmFrontage>();
    const auto Put = [&](const FPalmModel& Model, UMaterialInterface* Paint, float Far, int32 Sort)
    {
        if (!Paint || Model.Faces.Num() == 0) return;
        UMaterialInterface* const By[] = {Paint};
        UStaticMesh* const Mesh = FPalmCast::Of(Model).Mesh(this, MakeArrayView(By));
        if (!Mesh) return;
        Kept.Add(Mesh);
        UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Part);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetStaticMesh(Mesh);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetReceivesDecals(false);
        Part->SetVisibleInRayTracing(false);
        Part->bAffectDistanceFieldLighting = false;
        Part->bAffectDynamicIndirectLighting = false;
        Part->SetupAttachment(Holder->GetRootComponent());
        Part->SetRelativeTransform(Of.At);
        Part->SetCullDistance(Far);
        if (Sort) Part->SetTranslucentSortPriority(Sort);
        Part->RegisterComponent();
    };
    Put(Of.Dirt, Front ? Front->Grime() : nullptr, 7500.f, -4);
    Put(Of.Print, Bills, 6000.f, 0);
    PalmCity::Did(TEXT("street kit"));
    return false;
}

bool UPalmStreetKit::Step()
{
    UWorld& World = *GetWorld();
    switch (Stage)
    {
    case EStage::Waits:
        Stock = MakeShared<FStock, ESPMode::ThreadSafe>();
        Reading = Async(EAsyncExecution::ThreadPool, [Into = Stock]()
        {
            Into->bProps = Read(Into->Casts) && Open(TEXT("Kit_col.jpg"), Side, PalmPicture::EUse::Colour, 0, Into->Colour) && Open(TEXT("Kit_nor.jpg"), Side, PalmPicture::EUse::Data, 0, Into->Bumps)
                && Open(TEXT("Kit_arm.jpg"), Side, PalmPicture::EUse::Data, 1, Into->Mask);
            Into->bPrint = Open(TEXT("Print.jpg"), Sheet, PalmPicture::EUse::Colour, 0, Into->Print);
            Into->bFolds = Open(TEXT("Cloth_nor.jpg"), Sheet, PalmPicture::EUse::Data, 0, Into->Folds);
            Into->bCanvas = Open(TEXT("Canopy_col.jpg"), Side, PalmPicture::EUse::Colour, 0, Into->Canvas, Sheet) && Open(TEXT("Canopy_nor.jpg"), Side, PalmPicture::EUse::Data, 0, Into->Creases, Sheet);
        });
        Stage = EStage::Paints;
        return true;
    case EStage::Paints:
    {
        // The new ground floors come first: they stand before the old walls, and the picture of the stains is theirs.
        const UPalmFrontage* const Front = World.GetSubsystem<UPalmFrontage>();
        if (!Reading.IsReady() || !Black.bGround || (Front && !Front->IsSettled() && ++Waited < 3600)) return true;
        Holder = PalmTinyHolder(World);
        if (!IsValid(Holder)) { Stage = EStage::Nothing; return true; }
        const auto Picture = [this](PalmPicture::FSizes& From) { UTexture2D* const Made = PalmPicture::Make(From, false); if (Made) Kept.Add(Made); From = {}; return Made; };
        if (Stock->bProps)
        {
            UTexture2D* const Colour = Picture(Stock->Colour);
            UTexture2D* const Bumps = Picture(Stock->Bumps);
            Skin = Paint(this, Colour, Bumps, Picture(Stock->Mask), .7f);
        }
        if (Stock->bPrint) Bills = Paint(this, Picture(Stock->Print), nullptr, nullptr, .74f);
        // This one goes on and on over the cloth.
        if (Stock->bFolds && CVarKitCloth.GetValueOnGameThread()) { Folds = PalmPicture::Make(Stock->Folds, true); Stock->Folds = {}; }
        Stage = EStage::Grains;
        return false;
    }
    case EStage::Grains:
        if (!Grain()) return false;
        Drape(true);
        Deepen(FMath::Clamp(CVarKitGrain.GetValueOnGameThread(), .2f, 4.f));
        Next = 0;
        Stage = EStage::Feels;
        return false;
    case EStage::Feels:
        if (!Feel()) return false;
        Next = 0;
        Stage = EStage::Dresses;
        return false;
    case EStage::Dresses:
        Dress();
        Hems();
        Next = 0;
        Stage = EStage::Sews;
        return false;
    case EStage::Sews:
        if (!Sew()) return false;
        Next = 0;
        Stage = EStage::Builds;
        return false;
    case EStage::Builds:
    {
        if (!Build()) return false;
        int32 Many = 0, Tris = 0, Kinds = 0, Cloths = 0, Round = 0;
        for (const auto& Each : Theirs) { Cloths += Each.Value.bCloth; Round += Each.Value.bCloth && Each.Value.bRound; }
        for (int32 K = 0; K < Shapes; ++K) { Many += Places[K].Num(); Kinds += Places[K].Num() > 0; if (Stock->Casts.IsValidIndex(K)) Tris += Places[K].Num() * Stock->Casts[K].Tris; }
        UE_LOG(LogTemp, Display, TEXT("PALM_STREET_KIT groups=%d props=%d shapes=%d skipped=%d prop_tris=%d walls=%d wall_parts=%d prints=%d plaster_parts=%d plaster_paints=%d awnings=%d cloths=%d round=%d cut=%d files=%d/%d/%d stains=%d ms=%.0f"),
            Sets.Num(), Many, Kinds, Skipped, Tris, Runs.Num(), Stock->Order.Num(), Printed, Plastered, Deeper.Num() + Theirs.Num(), Awnings.Num(), Cloths, Round, Cut, Stock->bProps ? 1 : 0, Stock->bPrint ? 1 : 0, Stock->bFolds ? 1 : 0,
            World.GetSubsystem<UPalmFrontage>() && World.GetSubsystem<UPalmFrontage>()->Grime() ? 1 : 0, Seconds * 1000.);
        UE_LOG(LogTemp, Display, TEXT("PALM_STREET_KIT_STRICT on=%d bills_asked=%d hang=%d moved=%d left_out=%d (no_wall=%d uneven=%d turned=%d mixed=%d twin=%d crowded=%d) by_the_old_rule_wrong=%d (no_wall=%d uneven=%d turned=%d mixed=%d twin=%d crowded=%d) cracks=%d cracks_left_out=%d walls_with_holes=%d things_moved=%d things_left_out=%d old_in_wall=%d old_in_other=%d"),
            CVarKitStrict.GetValueOnGameThread(), Asked, Printed, Moved, Asked - Why[Fine], Why[NoWall], Why[Uneven], Why[Turned], Why[Mixed], Why[Twin], Why[Crowded],
            Asked - Before[Fine], Before[NoWall], Before[Uneven], Before[Turned], Before[Mixed], Before[Twin], Before[Crowded], Scars, ScarsOff, Holes, Nudged, Skipped, InWall, InOther);
        UE_LOG(LogTemp, Display, TEXT("PALM_STREET_KIT_CANOPY canopies=%d boards=%d cloths=%d tris=%d file=%d far_tris=%d far=%d"), Canvases.Num(), Boards, Dyed.Num(), ClothTris, Stock->bCanvas ? 1 : 0, ClothFar, bCanopyFar ? 1 : 0);
        bClothShown = CVarKitCloth.GetValueOnGameThread() != 0;
        bCanopyShown = true;
        Pasted.Empty(); WouldBe.Empty(); Stood.Empty();
        for (const FVector& Each : Sets) UE_LOG(LogTemp, Verbose, TEXT("PALM_STREET_KIT_AT %.0f %.0f %.0f"), Each.X, Each.Y, Each.Z);
        Stock.Reset();
        Low.Empty(); High.Empty(); Runs.Empty(); Places.Empty();
        Stage = EStage::Stands;
        return true;
    }
    default: return true;
    }
}

// A shape is one part from one end of the avenue to the other. How far each thing is drawn the graphics chip looks up for itself, but the engine, which knows the part alone, sends it
// there in every pass and for every map of shadows, from anywhere in the city. Here it is told when there is nothing to look up. The room round it is for a camera that is
// a frame ahead of this.
void UPalmStreetKit::Rest(const UWorld& World)
{
    PalmViews::FPicture Eyes[2];
    const int32 Many = CVarKitRest.GetValueOnGameThread() ? PalmViews::Of(World, Eyes) : 0;
    static const IConsoleVariable* const Scale = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ViewDistanceScale"));
    const double Share = Scale ? FMath::Max(double(Scale->GetFloat()), 1.) : 1.;
    int32 Now = 0;
    for (const FShelf& Each : Shelves)
    {
        UInstancedStaticMeshComponent* const Part = Each.Part.Get();
        if (!Part) continue;
        bool bNear = Many == 0;
        for (int32 E = 0; E < Many && !bNear; ++E) bNear = Each.Box.ComputeSquaredDistanceToPoint(Eyes[E].At) < FMath::Square(Each.Far * Share + 4000.);
        if (Part->GetVisibleFlag() != bNear) Part->SetVisibility(bNear);
        Now += bNear ? 0 : 1;
    }
    if ((Now > 0) != (Resting > 0)) UE_LOG(LogTemp, Display, TEXT("PALM_STREET_KIT_REST shapes=%d of=%d"), Now, Shelves.Num());
    Resting = Now;
}

void UPalmStreetKit::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !PalmMap::Of(World).bLanes) return;
    if (!CVarKit.GetValueOnGameThread()) { if (Stage != EStage::Waits) Clear(); return; }
    if (Stage == EStage::Nothing || !Black.Look(World)) return;
    if (Stage != EStage::Stands)
    {
        const double From = FPlatformTime::Seconds();
        Black.Build([this]() { return Step(); });
        Seconds += FPlatformTime::Seconds() - From;
        return;
    }
    if (const float Want = FMath::Clamp(CVarKitGrain.GetValueOnGameThread(), .2f, 4.f); Want != DeepShown) Deepen(Want);
    // Both can be taken away and put back while he looks.
    if (const bool bWant = CVarKitCloth.GetValueOnGameThread() != 0; bWant != bClothShown) { bClothShown = bWant; Drape(bWant); }
    if (const bool bWant = CVarKitCanopy.GetValueOnGameThread() != 0; bWant != bCanopyShown)
    {
        bCanopyShown = bWant;
        for (const TObjectPtr<UStaticMeshComponent>& Each : Canvases) if (Each) Each->SetVisibility(bWant);
    }
    if (const bool bWant = CVarKitCanopyFar.GetValueOnGameThread() != 0; bWant != bCanopyFar)
    {
        bCanopyFar = bWant;
        for (const TObjectPtr<UStaticMeshComponent>& Each : Canvases) if (Each) Each->SetForcedLodModel(bWant ? 0 : 1);
    }
    // The houses may be painted anew.
    if ((++Ticked & 255u) == 0u && Dyed.Num()) Dye(FMath::Max(WetShown, 0.f));
    Rest(*World);
    if (const float Wet = FMath::Clamp(PalmCity::Now(World).Wet, 0.f, 1.f); FMath::Abs(Wet - WetShown) > .04f || (Wet <= 0.f && WetShown > 0.f))
    {
        WetShown = Wet;
        UPalmFrontage::Soak(Skin, Wet);
        UPalmFrontage::Soak(Bills, Wet);
        Dye(Wet);
    }
}
