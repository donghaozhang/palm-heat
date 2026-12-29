#include "PalmClothFolds.h"

#include "PalmCityState.h"
#include "PalmKit.h"
#include "PalmMapBeachWk.h"
#include "PalmSkin.h"
#include "PalmVehicle.h"

#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshRenderData.h"

static_assert(UPalmClothFolds::First + UPalmClothFolds::Numbers <= UPalmSkin::Lids);

namespace
{
TAutoConsoleVariable<int32> CVarPalmFolds(TEXT("palm.Folds"), 1,
    TEXT("1 = near the lens clothes crease where a joint bends, hang half a beat behind, and every stuff is its own. 0 = as before. At once."));
TAutoConsoleVariable<float> CVarPalmFoldsDeep(TEXT("palm.Folds.Deep"), 1.f, TEXT("How deep the folds are. 0 = none. At once."));
TAutoConsoleVariable<float> CVarPalmFoldsSway(TEXT("palm.Folds.Sway"), 1.f, TEXT("How far hems and trouser legs swing. 0 = they are stiff. At once."));
TAutoConsoleVariable<int32> CVarPalmFoldsStuff(TEXT("palm.Folds.Stuff"), 1, TEXT("1 = denim, wool, knitted cotton and leather each have a face of their own. 0 = one weave for all. At once."));
TAutoConsoleVariable<int32> CVarPalmFoldsMost(TEXT("palm.Folds.Most"), 6, TEXT("How many people at once, the nearest."));

// As if through the player's lens: a long one brings somebody nearer.
constexpr float PalmFoldsIn = 1150.f, PalmFoldsOut = 1350.f;
const FName PalmFoldsPaint(TEXT("M_PalmCloth"));

struct FPalmStuff { const TCHAR* Word; const TCHAR* Also; float Crease, Sharp, Twill, Knit, Wear, Grain, Loose; bool bLegs; float Ironed = 0.f; };
// By the names of its pictures, the first row that fits. Crease: how much cloth there is to fold; Sharp: 1 soft and round, 2 stiff; Twill, Knit, Grain: how plain its thread or its skin is;
// Wear: how pale the edges are rubbed; Loose: how far it swings; bLegs: it is worn on the legs; Ironed: a crease is pressed into them down the front.
const FPalmStuff PalmStuffs[] =
{
    { TEXT("sneakers"),      TEXT(""),        0.f, 1.4f, 0.f, 0.f, 0.f, 0.f, 0.f, true },
    { TEXT("snikers"),       TEXT(""),        0.f, 1.4f, 0.f, 0.f, 0.f, 0.f, 0.f, true },
    { TEXT("t_boots"),       TEXT(""),        0.f, 1.4f, 0.f, 0.f, 0.f, 0.f, 0.f, true },
    { TEXT("socks"),         TEXT(""),        0.f, 1.4f, 0.f, .8f, 0.f, 0.f, 0.f, true },
    { TEXT("backpack"),      TEXT(""),        0.f, 1.4f, .40f, 0.f, 0.f, 0.f, 0.f, false },
    { TEXT("leather"),       TEXT("coat"),    .80f, 2.1f, 0.f, 0.f, .8f, 1.f, .8f, false },         // long, and heavy
    { TEXT("leather"),       TEXT(""),        .80f, 2.1f, 0.f, 0.f, .8f, 1.f, .35f, false },
    { TEXT("jeans"),         TEXT("jacket"),  .75f, 1.9f, 1.f, 0.f, 1.f, 0.f, .2f, false },
    { TEXT("jeans"),         TEXT("vest"),    .65f, 1.9f, 1.f, 0.f, 1.f, 0.f, .2f, false },
    { TEXT("jeans"),         TEXT("_f_"),     .85f, 1.9f, 1.f, 0.f, 1.f, 0.f, .3f, true },          // hers sit close
    { TEXT("jeans"),         TEXT(""),       1.35f, 1.8f, 1.f, 0.f, 1.f, 0.f, .7f, true },
    { TEXT("pants_classic"), TEXT(""),       1.90f, 1.2f, .45f, 0.f, 0.f, 0.f, 1.f, true, 1.f },
    { TEXT("jacket_classic"), TEXT(""),       .75f, 1.1f, .45f, 0.f, 0.f, 0.f, .5f, false },
    { TEXT("cargo"),         TEXT(""),       1.60f, 1.6f, .60f, 0.f, .5f, 0.f, .8f, true },
    { TEXT("shorts"),        TEXT(""),       1.00f, 1.5f, .50f, 0.f, .3f, 0.f, .6f, true },
    { TEXT("puff"),          TEXT(""),        .45f, 1.0f, 0.f, 0.f, 0.f, 0.f, .1f, false },         // full of down already
    { TEXT("bomber"),        TEXT(""),        .85f, 1.3f, 0.f, 0.f, 0.f, 0.f, 0.f, false },         // elastic round the hips
    { TEXT("winter"),        TEXT(""),        .60f, 1.1f, .30f, 0.f, 0.f, 0.f, .2f, false },
    { TEXT("hoodie"),        TEXT(""),       1.15f, 1.0f, 0.f, .80f, 0.f, 0.f, .5f, false },
    { TEXT("sweater"),       TEXT(""),       1.05f, 1.0f, 0.f, 1.f, 0.f, 0.f, .4f, false },
    { TEXT("sport"),         TEXT(""),       1.30f, 1.1f, 0.f, .50f, 0.f, 0.f, .9f, true },
    { TEXT("tshirt"),        TEXT("tucked"),  .80f, 1.3f, 0.f, 1.f, 0.f, 0.f, .5f, false },
    { TEXT("tshirt"),        TEXT(""),        .95f, 1.3f, 0.f, 1.f, 0.f, 0.f, 1.f, false },
    { TEXT("jersey"),        TEXT(""),        .95f, 1.2f, 0.f, 1.f, 0.f, 0.f, .8f, false },
    { TEXT("shirt_classic"), TEXT(""),       1.00f, 1.4f, 0.f, 0.f, 0.f, 0.f, .6f, false },
    { TEXT("shirt"),         TEXT(""),        .95f, 1.4f, 0.f, 0.f, 0.f, 0.f, 1.f, false },
    { TEXT(""),              TEXT(""),        .80f, 1.4f, 0.f, 0.f, 0.f, 0.f, .4f, false },
};
// Shoes that hang on the same picture as trousers do, by how many triangles they have, and the height they end at. Nothing folds or swings below it.
struct FPalmShoes { uint32 Triangles; float Top; };
const FPalmShoes PalmShoes[] = { { 7484, 10.5f }, { 9374, 14.5f }, { 7332, 9.5f } };
constexpr int32 PalmStiff = 256, PalmAskedKit = 512, PalmAskedJacket = 1024;       // beside its row: told that something hangs over it; asked on somebody with badge and belt, or with a jacket
constexpr uint32 PalmFullShirt = 16000;         // the shirt that goes on down inside the trousers has more triangles than this; the front that shows under a jacket has fewer

// All that is done here in one frame ends before this, in seconds; nothing new is begun after the first of the two.
constexpr double PalmFoldsBegin = 90e-6, PalmFoldsEnd = 150e-6;

const FName PalmFoldsNames[] = { TEXT("Crease"), TEXT("Sharp"), TEXT("Split"), TEXT("Shod"), TEXT("Bulge"), TEXT("Tuck"), TEXT("Twill"), TEXT("Knit"), TEXT("Wear"), TEXT("Grain"), TEXT("Loose"), TEXT("Ironed") };
constexpr int32 PalmFoldsSeen = 5;              // from here on they are seen also where nothing folds

/** What is worn over a shirt, by the name of its picture. */
bool PalmFoldsOver(const FString& Name)
{
    static const TCHAR* const Over[] = { TEXT("jacket"), TEXT("vest"), TEXT("coat"), TEXT("bomber"), TEXT("puff"), TEXT("winter"), TEXT("shirt_open"), TEXT("zipper") };
    for (const TCHAR* const Word : Over) if (Name.Contains(Word, ESearchCase::CaseSensitive)) return true;
    return false;
}

FString PalmFoldsPicture(const UMaterialInstanceDynamic& Paint, const TCHAR* Slot)
{
    UTexture* Is = nullptr;
    return const_cast<UMaterialInstanceDynamic&>(Paint).GetTextureParameterValue(FMaterialParameterInfo(Slot), Is) && Is ? Is->GetName().ToLower() : FString();
}

/** The angle between two bones that meet, 0 when they are in line. */
float PalmFoldsBent(const FVector& A, const FVector& B, const FVector& C)
{
    return float(FMath::Acos(FMath::Clamp(FVector::DotProduct((B - A).GetSafeNormal(), (C - B).GetSafeNormal()), -1., 1.)));
}
}

TStatId UPalmClothFolds::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmClothFolds, STATGROUP_Tickables);
}

void UPalmClothFolds::Deinitialize()
{
    Near.Reset();
    Told.Reset();
    Super::Deinitialize();
}

void UPalmClothFolds::FHangs::Swing(const FVector& Now, const FVector& Rest, float Dt, double Stiff, double Damp, double Air, double Most)
{
    if (!bKnown || Dt > .15f || FVector::DistSquared(Now, At) > FMath::Square(90.))        // he was put somewhere else
    {
        bKnown = true;
        At = Now;
        By = Off = OffBy = FVector::ZeroVector;
        return;
    }
    if (Dt < .001f) return;
    const FVector Goes = (Now - At) / Dt;
    OffBy -= Goes - By;
    By = Goes;
    At = Now;
    const int32 Steps = FMath::CeilToInt32(Dt / .008f);
    const double Step = Dt / Steps;
    for (int32 I = 0; I < Steps; ++I)
    {
        OffBy += ((Goes * -Air + Rest - Off) * Stiff - OffBy * Damp) * Step;
        Off += OffBy * Step;
        // Keep the attachment taut without throwing away motion along the hem.
        // Project each substep, so a long frame cannot store a large outward kick.
        if (Off.SizeSquared() > Most * Most)
        {
            const FVector Outward = Off.GetSafeNormal();
            Off = Outward * Most;
            OffBy -= Outward * FMath::Max(0., FVector::DotProduct(OffBy, Outward));
        }
    }
}

/** Takes somebody up. False when he is no figure of ours. */
bool UPalmClothFolds::Meet(USkinnedMeshComponent& Part)
{
    ACharacter* const Who = UPalmSkin::Whose(&Part);
    const bool bCar = Cast<APalmVehicle>(Part.GetOwner()) != nullptr;
    USkinnedMeshComponent* const Leader = bCar ? &Part : Who ? Who->GetMesh() : nullptr;
    const USkeletalMesh* const Mesh = Cast<USkeletalMesh>(Part.GetSkinnedAsset());
    if (!Leader || !Mesh || !Leader->GetSkinnedAsset()) return false;
    static const FName Names[Bones] = { TEXT("pelvis"), TEXT("spine_05"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r"),
        TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r") };
    FWears Each;
    for (int32 I = 0; I < Bones; ++I)
        if ((Each.Bone[I] = Leader->GetBoneIndex(Names[I])) == INDEX_NONE) return false;
    const int32 Hips = Mesh->GetRefSkeleton().FindBoneIndex(Names[Pelvis]), Chest = Mesh->GetRefSkeleton().FindBoneIndex(Names[EBone::Chest]);
    if (!Mesh->GetRefBasesInvMatrix().IsValidIndex(Hips) || !Mesh->GetRefBasesInvMatrix().IsValidIndex(Chest)) return false;
    Each.Hips = FQuat(FMatrix(Mesh->GetRefBasesInvMatrix()[Hips]).GetMatrixWithoutScale()).GetNormalized();
    Each.Chest = FQuat(FMatrix(Mesh->GetRefBasesInvMatrix()[Chest]).GetMatrixWithoutScale()).GetNormalized();
    Each.Part = &Part;
    Each.Leader = Leader;
    Each.Figure = Mesh;
    Each.bWoman = Mesh->GetName().Contains(TEXT("Female_"));
    Each.bSits = bCar;
    for (const FSkeletalMaterial& Worn : Mesh->GetMaterials())
        if (Worn.MaterialInterface && PalmFoldsOver(Worn.MaterialInterface->GetName().ToLower())) { Each.bJacket = true; break; }
    Near.Add(Each);
    ++Met;
    return true;
}

/** Tells the paints on him what stuff they are, from the one on where it was left. A paint is told once, whoever wears it. False: the time is up, and there are more. */
bool UPalmClothFolds::Tell(FWears& Who, double Until)
{
    USkinnedMeshComponent* const Part = Who.Part.Get();
    // What is worn under a jacket has no room to swell or swing, no more than a shirt under badge and belt.
    const bool bKit = Part && UPalmKit::Wears(Part);
    const int32 Asks = (bKit ? PalmAskedKit : 0) | (Who.bJacket ? PalmAskedJacket : 0);
    const USkeletalMesh* const Mesh = Part ? Cast<USkeletalMesh>(Part->GetSkinnedAsset()) : nullptr;
    const FSkeletalMeshRenderData* const Data = Mesh ? Mesh->GetResourceForRendering() : nullptr;
    for (const int32 Num = Part ? Part->GetNumMaterials() : 0; Who.Slot < Num; ++Who.Slot)
    {
        const int32 Slot = Who.Slot;
        UMaterialInstanceDynamic* const Paint = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Slot));
        if (!Paint || !Paint->GetMaterial() || Paint->GetMaterial()->GetFName() != PalmFoldsPaint) continue;
        const int32* const Before = Told.Find(Paint);
        const int32 Was = Before ? *Before : 0;
        const bool bKnown = Before != nullptr;
        if (bKnown && ((Was & PalmStiff) || (Was & Asks) == Asks)) continue;
        if (FPlatformTime::Seconds() > Until) return false;
        const FString Name = PalmFoldsPicture(*Paint, TEXT("Normal")) + TEXT(" ") + PalmFoldsPicture(*Paint, TEXT("BaseColor"));
        const FPalmStuff* Is = PalmStuffs;
        const auto Says = [&Name](const TCHAR* Word) { return Name.Contains(Word, ESearchCase::CaseSensitive); };
        while (*Is->Word && !(Says(Is->Word) && (!*Is->Also || Says(Is->Also)))) ++Is;
        const bool bStiff = !Is->bLegs && (bKit || (Who.bJacket && !PalmFoldsOver(Name)));
        Told.Add(Paint, int32(Is - PalmStuffs) | (Was & (PalmAskedKit | PalmAskedJacket)) | Asks | (bStiff ? PalmStiff : 0));
        if (bKnown && !bStiff) continue;
        bool bTucked = false;
        float Shod = Says(TEXT("shorts")) ? 14.5f : 0.f;
        if (Data && !Data->LODRenderData.IsEmpty())
            for (const FSkelMeshRenderSection& One : Data->LODRenderData[0].RenderSections)
            {
                if (One.MaterialIndex == Slot) bTucked |= One.NumTriangles > PalmFullShirt && Says(TEXT("shirt_classic"));
                if (Part->GetMaterial(One.MaterialIndex) == Paint)
                    for (const FPalmShoes& Shoes : PalmShoes) if (One.NumTriangles == Shoes.Triangles) Shod = FMath::Max(Shod, Shoes.Top);
            }
        const float Its[] =
        {
            Is->Crease, Is->Sharp, Is->bLegs ? 200.f : 0.f, Shod, bStiff ? 0.f : .8f,
            // Below 0 it stays in the trousers, but does not hang over the belt. Next to nothing: the figure's maker has cut it off at the belt, and it only must not swing there.
            bTucked ? (bStiff ? -1.f : 1.f) : Says(TEXT("tucked")) ? .001f : 0.f,
            bStuff ? Is->Twill : 0.f, bStuff ? Is->Knit : 0.f, bStuff ? Is->Wear : 0.f, bStuff ? Is->Grain : 0.f,
            !bStiff ? Is->Loose : bKit ? -1.f : 0.f,        // below 0 a belt holds the hem also when he sits
            bStuff ? Is->Ironed : 0.f
        };
        static_assert(UE_ARRAY_COUNT(Its) == UE_ARRAY_COUNT(PalmFoldsNames));
        for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Its)); ++I)
        {
            float Now = 0.f;        // each one that changes is a message to the thread that draws
            if (!Paint->GetScalarParameterValue(PalmFoldsNames[I], Now) || Now != Its[I]) Paint->SetScalarParameterValue(PalmFoldsNames[I], Its[I]);
        }
        Lines.Add({Slot, int32(Is - PalmStuffs), Shod, bTucked, bStiff});
    }
    Who.Slot = INDEX_NONE;
    return true;
}

/** Whoever is new is measured, and his paints are told what they are: piece by piece, the nearest first, and no more of it in one frame than there is time for. False: there is more to do. */
bool UPalmClothFolds::Dress(double Until, double Now)
{
    const auto Ready = [this, Until, Now](FWears& Who)
    {
        if (Who.Slot != INDEX_NONE && !Tell(Who, Until)) return false;
        if (!Who.bTold) { Who.bTold = true; Who.On = Now - LastCut < .5 ? 1.f : 0.f; }      // just after a cut nobody should see the folds come
        return true;
    };
    for (FWears& Each : Near) if (!Ready(Each)) return false;
    while (!Wanted.IsEmpty())
    {
        if (FPlatformTime::Seconds() > Until) return false;
        USkinnedMeshComponent* const Part = Wanted[0].Get();
        Wanted.RemoveAt(0);
        if (Part && Meet(*Part) && !Ready(Near.Last())) return false;
    }
    while (!Lines.IsEmpty())
    {
        if (FPlatformTime::Seconds() > Until) return false;
        const FLine Line = Lines[0];
        Lines.RemoveAt(0);
        const FPalmStuff& Is = PalmStuffs[Line.Row];
        UE_LOG(LogTemp, Display, TEXT("PALM_CLOTH stuff slot=%d row=%d crease=%.2f sharp=%.1f twill=%.2f knit=%.2f wear=%.2f grain=%.2f loose=%.2f tucked=%d shod=%.1f stiff=%d"), Line.Slot, Line.Row, Is.Crease, Is.Sharp,
            Is.Twill, Is.Knit, Is.Wear, Is.Grain, Is.Loose, Line.bTucked ? 1 : 0, Line.Shod, Line.bStiff ? 1 : 0);
    }
    return true;
}

/** Everything back as it was. */
void UPalmClothFolds::Forget()
{
    static const float Naught[Numbers] = {};
    for (const FWears& Each : Near) if (USkinnedMeshComponent* const Part = Each.Part.Get()) Part->SetCustomPrimitiveDataFloatArray(First, MakeArrayView(Naught, Numbers));
    for (const TPair<TWeakObjectPtr<UMaterialInstanceDynamic>, int32>& Each : Told)
        if (UMaterialInstanceDynamic* const Paint = Each.Key.Get())
            for (int32 I = PalmFoldsSeen; I < int32(UE_ARRAY_COUNT(PalmFoldsNames)); ++I) Paint->SetScalarParameterValue(PalmFoldsNames[I], 0.f);
    Near.Reset();
    Told.Reset();
    Wanted.Reset();
}

/** Who is near the lens now. */
void UPalmClothFolds::Choose(const FVector& Eye, const FRotator& Way, float Fov, bool bCut)
{
    struct FBid { USkinnedMeshComponent* Part; float Far; bool bHas; };
    TArray<FBid, TInlineAllocator<24>> Bids;
    TArray<USkinnedMeshComponent*> All;
    UPalmSkin::Everybody(GetWorld(), All);
    const float Half = FMath::DegreesToRadians(FMath::Clamp(Fov, 4.f, 130.f)) * .5f, Zoom = FMath::Tan(Half) / .839f, Edge = FMath::Cos(FMath::Min(Half * 1.15f + .16f, 1.5f));
    const FVector Ahead = Way.Vector();
    for (USkinnedMeshComponent* const Part : All)
    {
        const AActor* const Owner = Part->GetOwner();
        if (!Owner || Owner->IsHidden() || !Part->IsVisible() || Part->bHiddenInGame) continue;
        const FVector To = Part->Bounds.Origin - Eye;
        const float Far = float(To.Size()), Like = Far * Zoom;
        const bool bMine = Near.ContainsByPredicate([Part](const FWears& Each) { return Each.Part == Part && !Each.bLeaves; });
        if (Like > (bMine ? PalmFoldsOut : PalmFoldsIn)) continue;
        const bool bSeen = Far < 160.f || FVector::DotProduct(To, Ahead) > Far * Edge;
        if (!bSeen && (!bMine || bCut)) continue;
        Bids.Add({Part, Like - (bMine ? 90.f : 0.f) + (bSeen ? 0.f : 700.f), bMine});
    }
    Bids.Sort([](const FBid& A, const FBid& B) { return A.Far < B.Far; });
    const int32 Most = FMath::Min(FMath::Clamp(CVarPalmFoldsMost.GetValueOnGameThread(), 0, 16), PalmCity::Now(this).Late > .2f ? 3 : 16);        // the frames are late: three are enough
    if (Bids.Num() > Most) Bids.SetNum(Most);
    for (FWears& Each : Near) if (!Each.bLeaves && !Bids.ContainsByPredicate([&Each](const FBid& Bid) { return Each.Part == Bid.Part; })) Each.bLeaves = true;
    Wanted.Reset();
    for (const FBid& Bid : Bids)
    {
        FWears* const Has = Near.FindByPredicate([&Bid](const FWears& Each) { return Each.Part == Bid.Part; });
        if (!Has) Wanted.Add(Bid.Part);
        else if (Has->Figure == Bid.Part->GetSkinnedAsset()) { Has->bLeaves = false; Has->Slot = 0; }       // he may have been dressed anew
    }
}

/** One body in one frame. False: done with him. */
bool UPalmClothFolds::Live(FWears& Each, float Seconds, float Dt, float Deep, float Sways)
{
    USkinnedMeshComponent* const Part = Each.Part.Get();
    USkinnedMeshComponent* const Leader = Each.Leader.Get();
    if (!Part) return false;
    if (!Each.bTold) return !Each.bLeaves;
    float Its[Numbers] = {};
    const bool bThere = Leader && Part->GetSkinnedAsset() == Each.Figure.Get();
    Each.On = bThere ? FMath::FInterpConstantTo(Each.On, Each.bLeaves ? 0.f : 1.f, Dt, 3.f) : 0.f;
    if (!bThere || (Each.bLeaves && Each.On <= 0.f)) { Part->SetCustomPrimitiveDataFloatArray(First, MakeArrayView(Its, Numbers)); return false; }

    const TArray<FTransform>& All = Leader->GetComponentSpaceTransforms();
    for (const int32 Bone : Each.Bone) if (!All.IsValidIndex(Bone)) return true;
    const auto At = [&All, &Each](EBone Which) { return All[Each.Bone[Which]].GetLocation(); };
    const FQuat Hips = (All[Each.Bone[Pelvis]].GetRotation() * Each.Hips).GetNormalized(), Chest = (All[Each.Bone[EBone::Chest]].GetRotation() * Each.Chest).GetNormalized();
    // The figure was made looking along Y, with his left hand along X.
    const FVector Left = Hips.GetAxisX(), Front = Hips.GetAxisY(), Up = Hips.GetAxisZ(), ChestLeft = Chest.GetAxisX(), ChestFront = Chest.GetAxisY(), ChestUp = Chest.GetAxisZ();
    for (int32 I = 0; I < 2; ++I)
    {
        const EBone Upper = EBone(UpperL + I), Lower = EBone(LowerL + I), Hand = EBone(HandL + I), Thigh = EBone(ThighL + I), Calf = EBone(CalfL + I), Foot = EBone(FootL + I);
        Its[I] = PalmFoldsBent(At(Upper), At(Lower), At(Hand));
        Its[2 + I] = PalmFoldsBent(At(Thigh), At(Calf), At(Foot));
        const FVector Leg = (At(Calf) - At(Thigh)).GetSafeNormal(), Arm = (At(Lower) - At(Upper)).GetSafeNormal();
        Its[4 + I] = float(FMath::Atan2(FVector::DotProduct(Leg, Front), FMath::Max(-FVector::DotProduct(Leg, Up), .05)));
        // How far the upper arm is from where it hung when the clothes were made: aside, or before him.
        Its[8 + I] = FMath::Min(1.f, 1.3f * FMath::Abs(float(FVector::DotProduct(Arm, ChestLeft)) * (I ? -1.f : 1.f) - .57f) + .9f * FMath::Abs(float(FVector::DotProduct(Arm, ChestFront))));
    }
    Its[6] = float(FMath::Atan2(-FVector::DotProduct(ChestFront, Left), FVector::DotProduct(ChestFront, Front)));
    Its[7] = Each.On * FMath::SmoothStep(0.f, 1.f, Each.On) * Deep * (Each.bWoman ? -1.f : 1.f);      // below naught: a woman's figure
    Its[15] = float(FMath::Atan2(FVector::DotProduct(ChestUp, Front), FVector::DotProduct(ChestUp, Up)));

    // How the hips are turned in the world, for what has to stay in the belt.
    const FTransform& Stands = Part->GetComponentTransform();
    FQuat World = (Stands.GetRotation() * Hips).GetNormalized();
    if (World.W < 0.) World = FQuat(-World.X, -World.Y, -World.Z, -World.W);
    Its[16] = float(World.X); Its[17] = float(World.Y); Its[18] = float(World.Z); Its[19] = float(World.W);

    if (!Each.bSits && Sways > 0.f)
    {
        const float Blows = Seconds * 1.3f + float(Part->GetUniqueID() % 97);
        // At a walk little of it would be seen: what is small is shown nearly three times as far, and what is far no farther than it is.
        const auto Shown = [](const FVector& Off) { return Off * (2.8 / (1. + .42 * Off.Size())); };
        const FVector Stirs = Blown + FVector(FMath::PerlinNoise1D(Blows), FMath::PerlinNoise1D(Blows * .8f + 31.f), 0.) * (.9 * Blown.Size());
        Each.Hem.Swing(Stands.TransformPosition(At(Pelvis)), Stirs * .5, Dt, 130., 7.5, .0065, 7.);
        const FVector Hem = Shown(Each.Hem.Off) * (Each.On * Sways);
        Its[12] = float(Hem.X); Its[13] = float(Hem.Y); Its[14] = float(Hem.Z);
        const FVector Ahead = Stands.TransformVectorNoScale(Front);
        // Share the open space between the two trouser legs. Use the same
        // point on each shin as the lag calculation, in world centimetres.
        const auto Shin = [&](EBone Knee, EBone Foot)
        {
            return Stands.TransformPosition((At(Knee) + At(Foot) * 2.) / 3.);
        };
        const FVector Shins[2] = { Shin(CalfL, FootL), Shin(EBone(CalfL + 1), EBone(FootL + 1)) };
        const FVector Across(Shins[1].X - Shins[0].X, Shins[1].Y - Shins[0].Y, 0.);
        const double Gap = Across.Size();
        const FVector TowardRight = Gap > .01 ? Across / Gap : FVector::ZeroVector;
        const double InwardRoom = FMath::Max(0., (Gap - 13.) * .5);
        for (int32 I = 0; I < 2; ++I)
        {
            // Arms swing to and fro, so it is enough to know how far a sleeve is behind along the way he looks.
            Each.Cuff[I].Swing(Stands.TransformPosition(At(EBone(HandL + I))), Stirs * .25, Dt, 150., 8., .0042, 5.);
            Its[10 + I] = float(FVector::DotProduct(Shown(Each.Cuff[I].Off), Ahead)) * Each.On * Sways;
            FHangs& Leg = Each.Leg[I];
            Leg.Swing(Shins[I], Stirs * .2, Dt, 260., 12., .0042, 4.5);
            FVector Off = Shown(Leg.Off) * (Each.On * Sways);
            const FVector Inward = I ? -TowardRight : TowardRight;
            Off -= Inward * FMath::Max(0., FVector::DotProduct(Off, Inward) - InwardRoom);
            Off *= FMath::SmoothStep(0., 4., Gap);
            Its[20 + I * 2] = float(Off.X);
            Its[21 + I * 2] = float(Off.Y);
        }
    }
    Part->SetCustomPrimitiveDataFloatArray(First, MakeArrayView(Its, Numbers));
    for (int32 I = 0; I < 7; ++I) Each.Said[I] = Its[I];
    Each.Said[7] = Its[15];
    return true;
}

void UPalmClothFolds::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World) return;
    if (!CVarPalmFolds.GetValueOnGameThread())
    {
        if (bWas) { Forget(); bWas = false; UE_LOG(LogTemp, Display, TEXT("PALM_CLOTH off")); }
        return;
    }
    if (const bool bIs = CVarPalmFoldsStuff.GetValueOnGameThread() != 0; bIs != bStuff) { bStuff = bIs; Told.Reset(); NextChoice = 0.; }
    const double From = FPlatformTime::Seconds(), Now = World->GetTimeSeconds();
    const APlayerController* const PC = World->GetFirstPlayerController();
    FVector Eye;
    FRotator Way;
    float Fov = 80.f;
    if (!PC || !PalmBeachWalk::View(*PC, Eye, Way, Fov)) return;
    const bool bCut = FVector::DistSquared(Eye, LastEye) > FMath::Square(250.) || !bWas;
    LastEye = Eye;
    bWas = true;
    if (bCut) LastCut = Now;
    if (bCut || Now >= NextChoice)
    {
        NextChoice = Now + .2;
        Choose(Eye, Way, Fov, bCut);
    }
    const float Deep = FMath::Clamp(CVarPalmFoldsDeep.GetValueOnGameThread(), 0.f, 3.f), Sways = FMath::Clamp(CVarPalmFoldsSway.GetValueOnGameThread(), 0.f, 3.f);
    // The wind from the sea never quite rests. The gusts are those that take hold of the hair (UPalmGaze) and of the paper in the street. Wet cloth is heavy, and under a roof there is little of it.
    const FPalmCityState& City = PalmCity::Now(this);
    const double Gust = FMath::Clamp((FMath::Sin(Now * .41) + .6 * FMath::Sin(Now * .93 + 1.) + .5 * FMath::Sin(Now * 1.7) - .3) / 1.25, 0., 1.);
    Blown = FVector(-.87, .49, 0.) * ((City.bRoof ? .15 : 1.) * (1. - .6 * FMath::Clamp(double(City.Wet), 0., 1.)) * (.3 + 1.9 * Gust));
    for (int32 I = Near.Num() - 1; I >= 0; --I) if (!Live(Near[I], float(Now), DeltaSeconds, Deep, Sways)) Near.RemoveAtSwap(I);
    // One piece at least is done in every frame, however late it is.
    if (Dress(FMath::Max(From + PalmFoldsBegin, FPlatformTime::Seconds() + 2e-6), Now) && Near.Num() && Now >= NextLine)
    {
        NextLine = Now + 2.;
        UE_LOG(LogTemp, Display, TEXT("PALM_CLOTH %s"), *Status());
    }
    const double Took = FPlatformTime::Seconds() - From;
    Spent += Took * 1000.;
    Worst = FMath::Max(Worst, Took * 1000.);
    if (Took > PalmFoldsEnd) ++Long;
    ++Frames;
}

FString UPalmClothFolds::Status() const
{
    FString Text = FString::Printf(TEXT("near=%d met=%d paints=%d us=%.1f worst_us=%.0f long=%d/%d wind=%.1f"), Near.Num(), Met, Told.Num(), Frames ? Spent / Frames * 1000. : 0., Worst * 1000., Long, Frames, Blown.Size());
    if (!Near.Num()) return Text;
    const FWears& One = Near[0];
    const float* const S = One.Said;
    return Text + FString::Printf(TEXT(" first: %s on=%.2f elbow=%.2f/%.2f knee=%.2f/%.2f thigh=%.2f/%.2f turn=%.2f bend=%.2f hem=%.1f cuffs=%.1f/%.1f legs=%.1f/%.1f"), One.bSits ? TEXT("sits") : One.bWoman ? TEXT("she") : TEXT("he"), One.On,
        S[0], S[1], S[2], S[3], S[4], S[5], S[6], S[7], One.Hem.Off.Size(), One.Cuff[0].Off.Size(), One.Cuff[1].Off.Size(), One.Leg[0].Off.Size(), One.Leg[1].Off.Size());
}

namespace
{
FAutoConsoleCommandWithWorldAndArgs CmdPalmFoldsStatus(TEXT("palm.Folds.Status"), TEXT("palm.Folds.Status: one line, whose clothes move now, how his joints are bent, and what it cost."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (const UPalmClothFolds* const Us = World ? World->GetSubsystem<UPalmClothFolds>() : nullptr) UE_LOG(LogTemp, Display, TEXT("PALM_CLOTH status %s"), *Us->Status());
    }));
}
