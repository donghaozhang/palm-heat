#include "PalmSkin.h"
#include "PalmCityState.h"
#include "PalmKit.h"
#include "PalmMap.h"
#include "PalmMapBeachLook.h"
#include "PalmMapBeachWk.h"
#include "PalmPaint.h"
#include "PalmPicture.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "GulfCharacter.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/Crc.h"
#include "PSOPrecache.h"
#include "PSOPrecacheMaterial.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"

namespace
{
TAutoConsoleVariable<int32> CVarPalmSkin(TEXT("palm.Skin"), 1,
    TEXT("1 = people have our skin, eyes, hair and cloth over the figure's own paints. 0 = as the figures were made. At once."));
TAutoConsoleVariable<int32> CVarPalmSkinParts(TEXT("palm.Skin.Parts"), 31,
    TEXT("Which of it, added up: 1 skin, 2 eyes, 4 hair, 8 cloth, 16 dark glasses. For comparing; changed at once."));
TAutoConsoleVariable<int32> CVarPalmSkinSharp(TEXT("palm.Skin.Sharp"), 1,
    TEXT("1 = whoever is large in the picture has his pictures loaded in full at once, and not some seconds after the cut. 0 = when their turn comes, as before."));
TAutoConsoleVariable<float> CVarPalmSkinLight(TEXT("palm.Skin.Light"), 1.f,
    TEXT("How light the skin is: 1 as measured from real skin, 0.55 about as the figures were made. For who gets new paint after the change (palm.Skin 0, then 1)."));
TAutoConsoleVariable<float> CVarPalmSkinWet(TEXT("palm.Skin.Wet"), -1.f,
    TEXT("Below 0: people get wet in the rain and dry again. 0 to 1: that wet, always."));

TAutoConsoleVariable<int32> CVarPalmSkinFine(TEXT("palm.Skin.Fine"), 1,
    TEXT("1 = paints of our own for skin, hair and woven cloth, locks with soft pointed ends, a cleaner shirt. 0 = as before them. At once; the pictures take a moment."));
// Lit as hair, dark locks give back more of the sky and of every lamp than the skin beside them: his beard was white at night.
TAutoConsoleVariable<int32> CVarPalmSkinHair(TEXT("palm.Skin.Hair"), 1,
    TEXT("With palm.Skin.Fine: 1 = hair is lit as any other thing, but with soft edges, 2 = as hair, 0 = with the figure's own paint. At once."));

TAutoConsoleVariable<int32> CVarPalmSkinClose(TEXT("palm.Skin.Close"), 63,
    TEXT("With palm.Skin.Fine, close to the lens, added up: 1 = brows of single hairs with skin between the two, not the same on everybody, 2 = eyes with a bowl behind the clear front, a wet rim and red corners, 4 = short hairs where the hair, the shaved sides and the beard end, 8 = red light through the ears, less grease at night, 16 = hair in locks, each with its light at another place, 32 = the sky stands in dark glasses, over a line of roofs. 0 = as before them. At once."));
TAutoConsoleVariable<int32> CVarPalmSkinLeather(TEXT("palm.Skin.Leather"), 1,
    TEXT("With palm.Skin.Fine: 1 = town shoes are of leather, and leather and smooth shells crease like cloth. 0 = the shoes are of the stuff of the trousers over them. At once."));

constexpr int32 PalmSkinHairs = PalmPaint::HairKinds, PalmSkinEyes = PalmPaint::EyeKinds;

// The hair of the roster is made of strips, and each maker laid his strips out on the picture in his own way. Who has which at which place of his figure:
// F all of the height, T with the ends up, L with the ends down, B beards, M short hair of men. A number says which of eight cuts it is, or which of five beards, for those that show where they begin. Braids are not among them and keep what they have.
const TCHAR* const PalmHairOf = TEXT("F01 12F;F02 16T7;F03 16F;F04 17T7 18F;F05 13L;F07 14L;F08 14F8 15F;F09 12F 14T7;F10 13L;F11 13F8 14F;F12 14T7;F14 13L;F15 12T7;F17 14L;F18 14F;")
    TEXT("M01 12B1;M02 14M1;M03 11B1 12B2;M04 12M2;M05 12M3;M06 12B1;M07 14M4;M10 15M1;M11 13M5 14M6;M12 12M1 16B1;M14 14M3;M16 13B3;M17 12M1;M18 14B4;M21 11M5 12M6;M22 15B4;M23 12B2;M24 18B5;")
    TEXT("M26 13B1 14B2;M30 14B4 17M3;M31 13B4 15M4;M32 15M1;M33 13M2;M34 12B4 13M1;M35 15M1;M37 11B3 14M2;M39 13B4 14M1;M40 13M2");

int32 PalmHairAt(const FString& Figure, int32 Slot, int32& OutCut)
{
    static TMap<FString, TMap<int32, int32>> Table;
    if (Table.IsEmpty())
    {
        TArray<FString> People;
        FString(PalmHairOf).ParseIntoArray(People, TEXT(";"));
        for (const FString& Person : People)
        {
            TArray<FString> Words;
            Person.ParseIntoArray(Words, TEXT(" "));
            for (int32 I = 1; I < Words.Num(); ++I)
            {
                int32 Kind = INDEX_NONE, End = Words[I].Len() - 1, Cut = 0;
                if (FChar::IsDigit(Words[I][End])) Cut = Words[I][End--] - TEXT('0');
                FString(TEXT("FTLBM")).FindChar(Words[I][End], Kind);
                Table.FindOrAdd(Words[0]).Add(FCString::Atoi(*Words[I]), Kind + 8 * Cut);
            }
        }
    }
    const TMap<int32, int32>* const His = Table.Find(Figure);
    const int32* const Kind = His ? His->Find(Slot) : nullptr;
    OutCut = Kind ? *Kind / 8 : 0;
    return Kind ? *Kind % 8 : INDEX_NONE;
}

/** ..._Female_10 is F10. */
FString PalmFigureOf(const FString& Mesh)
{
    int32 At = Mesh.Find(TEXT("Female_"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
    if (At != INDEX_NONE) return TEXT("F") + Mesh.Mid(At + 7);
    At = Mesh.Find(TEXT("Male_"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
    return At != INDEX_NONE ? TEXT("M") + Mesh.Mid(At + 5) : FString();
}

USkeletalMesh* PalmFigureOn(const USkinnedMeshComponent& Part) { return Cast<USkeletalMesh>(Part.GetSkinnedAsset()); }

UTexture* PalmPictureOf(const UMaterialInterface* From, const TCHAR* Name)
{
    UTexture* Picture = nullptr;
    return From->GetTextureParameterValue(FHashedMaterialParameterInfo(Name), Picture) ? Picture : nullptr;
}

// The paints of the skin by the number of their names. Folk: 0 the darkest, 1 with dark eyes as they have, 2 women, 3 the old; whoever is not here is of the rest, 4.
// Arms: 1 his, 2 hers, a little lighter in their own pictures than the face.
struct FPalmSkinName { uint32 Name; uint8 Folk, Arms; };
const FPalmSkinName PalmSkinNames[] =
{
    { 0x3A55809Fu, 0, 1 }, { 0xEF28285Eu, 0, 0 }, { 0x3FD1AA3Au, 0, 0 }, { 0xAA56FE13u, 0, 2 }, { 0xEA41076Bu, 0, 2 }, { 0xFEC3E28Fu, 0, 0 },
    { 0xDDE60E7Eu, 0, 0 }, { 0x95C8BA62u, 0, 1 }, { 0x228316B4u, 4, 1 }, { 0x332A8396u, 3, 1 }, { 0x0431D866u, 0, 0 }, { 0x92B23970u, 3, 0 },
    { 0x90ADD67Au, 0, 0 }, { 0x92D81FF3u, 0, 0 }, { 0xD798588Bu, 1, 0 }, { 0x44CE978Bu, 1, 0 }, { 0xC410D00Fu, 3, 0 }, { 0x17798912u, 3, 0 },
    { 0x46E8CA60u, 2, 2 }, { 0x42C53183u, 2, 2 }, { 0xDA9D4132u, 2, 0 }, { 0xA3A81DF4u, 2, 0 }, { 0x4AC67EE0u, 2, 0 }, { 0x7B697EA3u, 2, 0 },
    { 0x00AE7F8Bu, 2, 0 }
};
FPalmSkinName PalmSkinNamed(const FString& Name)
{
    const uint32 Wanted = FCrc::StrCrc32(*Name);
    for (const FPalmSkinName& Each : PalmSkinNames) if (Each.Name == Wanted) return Each;
    return { Wanted, 4, 0 };
}

/** How much the pictures of the skin have to be raised. They show an average of a third of the light that such skin gives back in the world, and so every face was dark. */
FLinearColor PalmSkinGain(const FString& Name)
{
    static const FLinearColor Gains[] = { FLinearColor(1.55f, 1.70f, 1.85f), FLinearColor(1.70f, 1.93f, 2.02f), FLinearColor(1.65f, 1.75f, 1.80f), FLinearColor(1.88f, 2.18f, 2.25f), FLinearColor(1.62f, 1.82f, 1.90f) };
    static const FLinearColor Arms[] = { FLinearColor(1.f, 1.f, 1.f), FLinearColor(.90f, .87f, .83f), FLinearColor(.88f, .82f, .80f) };
    const FPalmSkinName Whose = PalmSkinNamed(Name);
    return Gains[Whose.Folk] * Arms[Whose.Arms];
}

// The same face need not be the same person: pale, brown from the sun, reddish, olive.
const FLinearColor PalmTones[] = { FLinearColor(1.f, 1.f, 1.f), FLinearColor(1.15f, 1.19f, 1.22f), FLinearColor(.84f, .78f, .72f), FLinearColor(1.05f, .96f, .95f), FLinearColor(.93f, .97f, .90f) };

// Where the eyes are and how the lids lie on them, in the pose the figures were made in: measured once, for all men have one face and all women another, whatever is painted on it.
struct FPalmSkinEyes { FLinearColor At, Up, Low, Ends, Lash; uint32 Lashes; FLinearColor Lips; };
// At: the middle of his left eye, and how far the lids hang when he is at rest. Up, Low: the rims. Ends: the corners, and the thickness of the ball. Lash: what is above that line is a brow.
// Lips: how high the line between them is, how it falls to the sides, half as wide as the mouth, and how far out they are.
const FPalmSkinEyes PalmSkinEyesOf[2] =
{
    { FLinearColor(3.333f, 9.157f, 169.48f, .10f), FLinearColor(.2356f, .0594f, -.2468f, .024f), FLinearColor(-.4088f, -.0443f, .0816f, -.006f), FLinearColor(-1.08f, 1.28f, 1.422f, 0.f), FLinearColor(.72f, .14f, 0.f, 0.f), 20412, FLinearColor(161.76f, .035f, 2.95f, 12.85f) },
    { FLinearColor(3.373f, 7.949f, 168.655f, .10f), FLinearColor(.2494f, .0272f, -.226f, .0274f), FLinearColor(-.4726f, -.0379f, .0216f, .008f), FLinearColor(-1.20f, 1.52f, 1.542f, 0.f), FLinearColor(.87f, .13f, 0.f, 0.f), 23348, FLinearColor(161.22f, .025f, 2.75f, 11.54f) }
};
void PalmGiveEyes(UMaterialInstanceDynamic& Paint, bool bWoman)
{
    const FPalmSkinEyes& Is = PalmSkinEyesOf[bWoman ? 1 : 0];
    Paint.SetVectorParameterValue(TEXT("EyeAt"), Is.At);
    Paint.SetVectorParameterValue(TEXT("LidUp"), Is.Up);
    Paint.SetVectorParameterValue(TEXT("LidLow"), Is.Low);
    Paint.SetVectorParameterValue(TEXT("LidEnds"), Is.Ends);
    Paint.SetVectorParameterValue(TEXT("Lips"), Is.Lips);
}

// The brows of six men and of six women. Shape: how high the arch stands, how much higher the inner ends lie, how far the outer ones come down, all in centimetres, and how much narrower they are.
// Sown: the ends thin out, how thin the whole of it is, how thin along the edges, and which hairs are missing.
struct FPalmBrow { FLinearColor Shape, Sown; };
constexpr int32 PalmArches = 6;
const FPalmBrow PalmBrows[2][PalmArches] =
{
    {
        { FLinearColor(.22f, -.06f, .12f, .12f), FLinearColor(1.f, .06f, .5f, 1.f) },
        { FLinearColor(.02f, .10f, .22f, -.10f), FLinearColor(1.f, 0.f, .25f, 2.f) },       // straight, and close over the eyes
        { FLinearColor(.40f, -.14f, .20f, .28f), FLinearColor(1.f, .10f, .6f, 3.f) },
        { FLinearColor(.12f, .16f, .34f, .20f), FLinearColor(1.f, .24f, .7f, 4.f) },        // falling, and thin
        { FLinearColor(.30f, .04f, -.02f, -.06f), FLinearColor(1.f, 0.f, .35f, 5.f) },
        { FLinearColor(.16f, -.16f, .05f, .34f), FLinearColor(1.f, .16f, .5f, 6.f) }
    },
    {
        { FLinearColor(.14f, -.04f, .10f, .24f), FLinearColor(1.f, .06f, .6f, 1.f) },
        { FLinearColor(-.06f, .10f, .04f, .10f), FLinearColor(1.f, .04f, .4f, 2.f) },
        { FLinearColor(.28f, -.10f, .24f, .40f), FLinearColor(1.f, .12f, .6f, 3.f) },
        { FLinearColor(.06f, .04f, .28f, .32f), FLinearColor(1.f, .20f, .7f, 4.f) },
        { FLinearColor(.18f, .06f, -.04f, .05f), FLinearColor(1.f, 0.f, .4f, 5.f) },
        { FLinearColor(.02f, -.10f, .16f, .45f), FLinearColor(1.f, .10f, .5f, 6.f) }
    }
};

constexpr uint32 PalmTeeth = 8350;         // so large are the teeth and the tongue, in one piece, in everybody
constexpr uint32 PalmChin = 13114;         // and a beard on the chin alone

/** The place of a part of so many triangles. Every figure has lashes and brows, under a paint that shows nothing; what else is under it are shells of another size. */
int32 PalmPlaceOf(const USkeletalMesh& Mesh, uint32 Triangles)
{
    const FSkeletalMeshRenderData* const Data = Mesh.GetResourceForRendering();
    if (!Data || Data->LODRenderData.IsEmpty()) return INDEX_NONE;
    for (const FSkelMeshRenderSection& Each : Data->LODRenderData[0].RenderSections)
        if (Each.NumTriangles == Triangles) return Each.MaterialIndex;
    return INDEX_NONE;
}

// Two rows of topstitching follow the back yoke on the player's cotton shirt.
// Work on the cloth before its mip chain is made: the holes soften into a seam
// when the camera pulls back. The yoke on this atlas runs just above the main back panel.
void PalmStitchYoke(TArray<FColor>& Cloth, int32 Width, int32 Height)
{
    if (Width != 2048 || Height != 2048 || Cloth.Num() != Width * Height) return;
    for (int32 X = 692; X < 1354; ++X)
    {
        const float Edge = FMath::SmoothStep(0.f, 25.f, float(FMath::Min(X - 692, 1354 - X)));
        const float Curve = 1412.5f + .000234f * FMath::Square(X - 1039.f);
        for (int32 Row = 0; Row < 2; ++Row)
        {
            const float D = Curve - (Row ? 10.f : 4.f);
            const float Phase = FMath::Abs(FMath::Frac((X + Row * 3.f) / 6.5f) - .5f) * 2.f;
            const float Hole = FMath::SmoothStep(.51f, .96f, Phase);
            for (int32 Y = int32(D) - 2; Y <= int32(D) + 3; ++Y)
            {
                const float Dist = FMath::Abs(Y - D);
                const float Thread = 1.f - FMath::SmoothStep(.25f, 1.25f, Dist);
                const float Press = 1.f - FMath::SmoothStep(.70f, 2.8f, Dist);
                const float Gain = Edge * ((14.f - 21.f * Hole) * Thread - (6.f + 12.f * Hole) * Press);
                FColor& Dot = Cloth[Y * Width + X];
                const auto Shift = [Gain](uint8 C) { return uint8(FMath::Clamp(FMath::RoundToInt(C + Gain), 0, 255)); };
                Dot = FColor(Shift(Dot.R), Shift(Dot.G), Shift(Dot.B), Dot.A);
            }
        }
    }
}

struct FPalmClothKind { const TCHAR* Word; float Rough, Slope, Shine, SoakedRough, SoakedDark, Fuzz, Weave; };
// By the word in the name of the paint, the first that fits. Rough: against the figure's own; Slope: how deep folds and weave are; Shine: 0.5 is any smooth thing.
// Fuzz: how much of it is down that glows against the light, 0 for what has none; Weave: how deep the threads are, seen from a step away.
const FPalmClothKind PalmClothKinds[] =
{
    { TEXT("leather"), .74f, 1.15f, .50f, .45f, .86f, 0.f, 0.f },
    { TEXT("boots"), .80f, 1.20f, .50f, .48f, .82f, 0.f, 0.f },
    { TEXT("sneakers"), .92f, 1.10f, .45f, .55f, .74f, 0.f, 0.f },
    { TEXT("snikers"), .92f, 1.10f, .45f, .55f, .74f, 0.f, 0.f },
    { TEXT("puff"), .66f, 1.25f, .50f, .40f, .84f, 0.f, 0.f },            // a smooth shell
    { TEXT("bomber"), .72f, 1.25f, .48f, .42f, .80f, 0.f, 0.f },
    { TEXT("sport"), .80f, 1.35f, .40f, .48f, .68f, 0.f, 0.f },
    { TEXT("jeans"), 1.04f, 1.55f, .28f, .62f, .56f, .16f, .22f },
    { TEXT("cargo"), 1.04f, 1.45f, .28f, .62f, .58f, .18f, .18f },
    { TEXT("pants_classic"), 1.12f, 1.15f, .18f, .62f, .62f, .45f, .10f },  // black wool: with the shine of any smooth thing it looked like rubber
    { TEXT("classic"), 1.06f, 1.35f, .24f, .56f, .60f, .22f, .16f },
    { TEXT("hoodie"), 1.10f, 1.45f, .22f, .72f, .60f, .42f, .12f },
    { TEXT(""), 1.02f, 1.45f, .28f, .58f, .58f, .26f, .16f }                // cotton
};
// The town shoes hang on the same picture as the trousers above them, and were of wool. They are of leather. One knows them by how many triangles they have, town shoes, boots and light shoes.
const FPalmClothKind PalmShoeKind = { TEXT(""), .62f, 1.15f, .50f, .40f, .84f, 0.f, 0.f };
bool PalmShoeAt(const USkeletalMesh& Mesh, int32 Slot)
{
    const FSkeletalMeshRenderData* const Data = Mesh.GetResourceForRendering();
    if (!Data || Data->LODRenderData.IsEmpty()) return false;
    for (const FSkelMeshRenderSection& Each : Data->LODRenderData[0].RenderSections)
        if (Each.MaterialIndex == Slot) return Each.NumTriangles == 7484 || Each.NumTriangles == 9374 || Each.NumTriangles == 7332;
    return false;
}
// The two dark glasses of the roster by the number of their names: black and brown.
constexpr uint32 PalmLensBlack = 0x76AE4DB6u, PalmLensBrown = 0x3173E9D4u;
// Small hard things keep their own paint.
const TCHAR* const PalmNotCloth[] = { TEXT("glasses"), TEXT("headphones"), TEXT("watches"), TEXT("bracelet"), TEXT("collar"), TEXT("lens"), TEXT("eye"), TEXT("hidden") };
}

struct UPalmSkin::FRead
{
    PalmPicture::FSizes Cover[PalmSkinHairs], Shade[PalmSkinHairs], Slope, Eyes[PalmSkinEyes], Shirt, Irises[PalmSkinEyes], Lash, Brows;
    double Ms = 0.;
};

TStatId UPalmSkin::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmSkin, STATGROUP_Tickables);
}

void UPalmSkin::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if (CVarPalmSkin.GetValueOnGameThread()) Ask();
}

/** Has the pictures painted, beside the game. */
void UPalmSkin::Ask()
{
    bAsked = true;
    bFine = CVarPalmSkinFine.GetValueOnGameThread() != 0;
    const auto Ours = [this](const TCHAR* Name) { return bFine ? LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/PalmDetail/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr; };
    FineSkin = Ours(TEXT("M_PalmSkin"));
    FineFace = Ours(TEXT("M_PalmFace"));
    FineEye = Ours(TEXT("M_PalmEye"));
    FineLash = Ours(TEXT("M_PalmLash"));
    FineHair = Ours(TEXT("M_PalmHair"));
    SoftHair = Ours(TEXT("M_PalmHairSoft"));
    float Had = 0.f;
    bRim = SoftHair && SoftHair->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Rim")), Had);
    FineCloth = Ours(TEXT("M_PalmCloth"));
    FineMouth = Ours(TEXT("M_PalmMouth"));
    FineLens = Ours(TEXT("M_PalmLens"));
    PlainLash = bFine ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CasualRoster/PrototypeMaterials/M_Preset_Masked.M_Preset_Masked")) : nullptr;
    Reading = Async(EAsyncExecution::ThreadPool, [bFine = bFine, bIrises = FineEye != nullptr]
    {
        const double From = FPlatformTime::Seconds();
        TSharedPtr<FRead> Into = MakeShared<FRead>();
        ParallelFor(PalmSkinHairs, [&Into, bFine](int32 K)
        {
            constexpr int32 W = PalmPaint::HairSize, H = W;
            const bool bLean = K == PalmPaint::HairFull;        // one picture of leaning hairs is enough for all
            TArray<FColor> Dots;
            PalmPaint::Hair(PalmPaint::EHair(K), Dots, bFine);
            // Red is where a hair is, green how light it is, blue which way it leans. Along the hair little changes, so two lines make one for the colour.
            TArray<FColor> Colour, Lean;
            Colour.SetNumUninitialized(W * (H / 2));
            if (bLean) Lean.SetNumUninitialized(W * (H / 2));
            for (int32 Y = 0; Y < H / 2; ++Y)
                for (int32 X = 0; X < W; ++X)
                {
                    const FColor& A = Dots[Y * 2 * W + X];
                    const FColor& B = Dots[(Y * 2 + 1) * W + X];
                    const FColor Light = FLinearColor(FVector3f((A.G + B.G) / 510.f)).ToFColor(true);
                    Colour[Y * W + X] = FColor(Light.R, Light.G, Light.B, 255);
                    if (!bLean) continue;
                    const float Nx = FMath::Clamp((A.B + B.B) / 255.f - 1.f, -.9f, .9f);
                    Lean[Y * W + X] = FColor(uint8(127.5f + 127.5f * Nx), 128, uint8(127.5f + 127.5f * FMath::Sqrt(1.f - Nx * Nx)), 255);
                }
            PalmPicture::Shrink(MoveTemp(Dots), W, H, PalmPicture::EUse::Cover, Into->Cover[K]);
            PalmPicture::Shrink(MoveTemp(Colour), W, H / 2, PalmPicture::EUse::Colour, Into->Shade[K]);
            if (bLean) PalmPicture::Shrink(MoveTemp(Lean), W, H / 2, PalmPicture::EUse::Data, Into->Slope);
        });
        TArray<FColor> Dots;
        for (int32 K = 0; K < PalmSkinEyes; ++K)
        {
            PalmPaint::Eye(PalmPaint::EEye(K), Dots);
            PalmPicture::Shrink(MoveTemp(Dots), PalmPaint::EyeSize, PalmPaint::EyeSize, PalmPicture::EUse::Colour, Into->Eyes[K]);
            if (!bIrises) continue;
            PalmPaint::Iris(PalmPaint::EEye(K), Dots);
            PalmPicture::Shrink(MoveTemp(Dots), PalmPaint::IrisSize, PalmPaint::IrisSize, PalmPicture::EUse::Colour, Into->Irises[K]);
        }
        if (bFine)
        {
            PalmPaint::Lash(Dots);
            PalmPicture::Shrink(MoveTemp(Dots), PalmPaint::LashSize, PalmPaint::LashSize, PalmPicture::EUse::Cover, Into->Lash);
            PalmPaint::Lash(Dots, true);
            PalmPicture::Shrink(MoveTemp(Dots), PalmPaint::LashSize, PalmPaint::LashSize, PalmPicture::EUse::Cover, Into->Brows, .32f);
        }
        // The player's shirt comes from a file, and without its smaller pictures: from a few steps away its threads crawl.
        int32 W = 0, H = 0;
        if (PalmPicture::Read(TEXT("Shirt_Detail"), Dots, W, H))
        {
            PalmPaint::Wash(Dots, W, H, bFine ? 0.f : .12f);        // the clouds in it looked as if he had never washed it
            // In the small of his back, right above the belt, the picture has crumples as dark as soot. In the sun they were brown stains, and there one looks all day.
            if (bFine)
            {
                PalmPaint::Clean(Dots, W, H, .33f, .69f, .90f);
                PalmStitchYoke(Dots, W, H);
            }
            PalmPicture::Shrink(MoveTemp(Dots), W, H, PalmPicture::EUse::Colour, Into->Shirt);
        }
        Into->Ms = (FPlatformTime::Seconds() - From) * 1000.;
        return Into;
    });
}

void UPalmSkin::Deinitialize()
{
    if (Reading.IsValid()) Reading.Wait();
    Reading.Reset();
    Got.Reset();
    Bodies.Reset();
    Paints.Reset();
    ByKey.Reset();
    Warm.Reset();
    Super::Deinitialize();
}

/** One picture a call goes to the graphics card. True when the last is there. */
bool UPalmSkin::Hang()
{
    if (!Got) return true;
    if (Hung == 0)
    {
        SkinBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PH/Chars/Mat/M_PH_Skin.M_PH_Skin"));
        EyeBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PH/Chars/Mat/M_PH_Eye.M_PH_Eye"));
        ClothBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/Hero/M_HeroB_Cloth.M_HeroB_Cloth"));
        Cover.SetNum(PalmSkinHairs);
        Shade.SetNum(PalmSkinHairs);
        Eyes.SetNum(PalmSkinEyes);
        Irises.SetNum(PalmSkinEyes);
    }
    const int32 K = Hung++, More = K - PalmSkinHairs * 2 - PalmSkinEyes - 2;        // what came later is hung last
    if (K < PalmSkinHairs) Cover[K] = PalmPicture::Make(Got->Cover[K]);
    else if (K < PalmSkinHairs * 2) Shade[K - PalmSkinHairs] = PalmPicture::Make(Got->Shade[K - PalmSkinHairs]);
    else if (K == PalmSkinHairs * 2) Slope = PalmPicture::Make(Got->Slope);
    else if (K <= PalmSkinHairs * 2 + PalmSkinEyes) Eyes[K - PalmSkinHairs * 2 - 1] = PalmPicture::Make(Got->Eyes[K - PalmSkinHairs * 2 - 1]);
    else if (K == PalmSkinHairs * 2 + PalmSkinEyes + 1) Shirt = PalmPicture::Make(Got->Shirt);
    else if (More < PalmSkinEyes) Irises[More] = Got->Irises[More].Mips.Num() ? PalmPicture::Make(Got->Irises[More], false) : nullptr;
    else if (More == PalmSkinEyes) LashCover = Got->Lash.Mips.Num() ? PalmPicture::Make(Got->Lash) : nullptr;
    else if (More == PalmSkinEyes + 1) BrowCover = Got->Brows.Mips.Num() ? PalmPicture::Make(Got->Brows) : nullptr;
    else
    {
        int32 Pictures = Slope ? 1 : 0;
        for (const TArray<TObjectPtr<UTexture2D>>* const Some : { &Cover, &Shade, &Eyes }) for (const TObjectPtr<UTexture2D>& Each : *Some) Pictures += Each ? 1 : 0;
        UE_LOG(LogTemp, Display, TEXT("PALM_SKIN ready pictures=%d of %d shirt=%d drawn_ms=%.0f (beside the game) bases: skin=%d eye=%d cloth=%d"),
            Pictures, PalmSkinHairs * 2 + PalmSkinEyes + 1, Shirt ? 1 : 0, Got->Ms, SkinBase ? 1 : 0, EyeBase ? 1 : 0, ClothBase ? 1 : 0);
        UE_LOG(LogTemp, Display, TEXT("PALM_SKIN fine=%d ours: skin=%d face=%d eye=%d lash=%d hair=%d soft=%d rim=%d cloth=%d mouth=%d lens=%d irises=%d lashes=%d brows=%d"), bFine ? 1 : 0, FineSkin ? 1 : 0, FineFace ? 1 : 0, FineEye ? 1 : 0,
            FineLash ? 1 : 0, FineHair ? 1 : 0, SoftHair ? 1 : 0, bRim ? 1 : 0, FineCloth ? 1 : 0, FineMouth ? 1 : 0, FineLens ? 1 : 0, Irises[0] ? 1 : 0, LashCover ? 1 : 0, BrowCover ? 1 : 0);
        Got.Reset();
        return true;
    }
    return false;
}

UMaterialInstanceDynamic* UPalmSkin::Paint(const FString& Key, UMaterialInterface* Base, bool& bNew)
{
    bNew = false;
    if (const int32* const Have = ByKey.Find(Key)) return Paints[*Have].Paint;
    bNew = true;
    return Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
}

void UPalmSkin::Keep(const FString& Key, UMaterialInstanceDynamic* Made, FName Rough, float Dry, float Soaked, const FLinearColor& Tint, float Dark)
{
    FPalmSkinPaint& Each = Paints.AddDefaulted_GetRef();
    Each.Paint = Made;
    Each.Rough = Rough;
    Each.Dry = Dry;
    Each.Soaked = Soaked;
    Each.Tint = Tint;
    Each.Dark = Dark;
    ByKey.Add(Key, Paints.Num() - 1);
    Send(Each);
}

void UPalmSkin::Send(FPalmSkinPaint& Each) const
{
    const int32 Now = Step(Each);
    if (!Each.Paint || Each.Shown == Now) return;
    Each.Shown = Now;
    const float Wet = (Now & 31) / 16.f;
    if (!Each.Glint.IsNone()) Each.Paint->SetScalarParameterValue(Each.Glint, FMath::Lerp(Each.High, Each.Low, (Now >> 5) / 8.f));
    Each.Paint->SetScalarParameterValue(Each.Rough, FMath::Lerp(Each.Dry, Each.Soaked, Wet));
    const float Left = FMath::Lerp(1.f, Each.Dark, Wet);
    Each.Paint->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Each.Tint.R * Left, Each.Tint.G * Left, Each.Tint.B * Left, Each.Tint.A));
}

void UPalmSkin::Undo(FPalmSkinBody& Body)
{
    if (USkinnedMeshComponent* const Part = Body.Part.Get())
    {
        // On another figure what hung there before has no more business than ours: the places are numbered anew.
        const bool bSame = PalmFigureOn(*Part) == Body.Figure.Get();
        for (const FPalmSkinPiece& Piece : Body.Pieces)
            if (Piece.Ours && Part->GetMaterial(Piece.Slot) == Piece.Ours) Part->SetMaterial(Piece.Slot, bSame ? Piece.Was.Get() : nullptr);
    }
    Body.Pieces.Reset();
    Body.Figure.Reset();
    Body.bDone = false;
}

/** The body in the car was given whatever he wore as he got in, ours with the rest, and nothing could change it there any more. It goes back to what he wears under ours, and is done like any other. */
void UPalmSkin::Bare(FPalmSkinBody& Body)
{
    USkinnedMeshComponent* const Part = Body.Part.Get();
    const ACharacter* const Driver = Body.Drives.Get();
    if (!Part || !Driver) return;
    const FPalmSkinBody* const His = Bodies.FindByPredicate([Driver](const FPalmSkinBody& Each) { return Each.Part.IsValid() && Each.Part->GetOwner() == Driver; });
    const USkinnedMeshComponent* const Stands = His ? His->Part.Get() : nullptr;
    const bool bSame = Stands && Stands->GetSkinnedAsset() == Part->GetSkinnedAsset();
    for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
    {
        const UMaterialInterface* const Is = Part->GetMaterial(Slot);
        if (!Is || Is->GetOuter() != this) continue;
        UMaterialInterface* Under = bSame && Stands->OverrideMaterials.IsValidIndex(Slot) ? Stands->OverrideMaterials[Slot].Get() : nullptr;
        if (const FPalmSkinPiece* const Piece = bSame ? His->Pieces.FindByPredicate([Slot](const FPalmSkinPiece& Each) { return Each.Slot == Slot; }) : nullptr) Under = Piece->Was;
        Part->SetMaterial(Slot, Under && Under->GetOuter() == this ? nullptr : Under);
    }
}

void UPalmSkin::Do(FPalmSkinBody& Body)
{
    Undo(Body);
    if (Body.Drives.IsValid()) Bare(Body);
    Body.bDone = true;
    USkinnedMeshComponent* const Part = Body.Part.Get();
    USkeletalMesh* const Mesh = Part ? PalmFigureOn(*Part) : nullptr;
    if (!Mesh) return;
    Body.Figure = Mesh;
    const FString Figure = PalmFigureOf(Mesh->GetName());
    if (Figure.IsEmpty()) return;
    const int32 Parts = CVarPalmSkinParts.GetValueOnGameThread();
    const AActor* const Owner = Body.Drives.IsValid() ? Body.Drives.Get() : Part->GetOwner();
    const bool bHero = Owner && Owner->IsA<AGulfCharacter>();
    const uint32 Who = bHero ? 0 : FCrc::StrCrc32(*(Figure + (Owner ? Owner->GetName() : FString())));

    // Whose eyes: brown for most, and always for dark skin.
    int32 Eye = 1;
    Body.bWoman = Figure[0] == TEXT('F');
    static const float Jaws[] = { 0.f, .35f, .15f, .6f, .25f };
    Body.Beard = Body.bWoman ? 0.f : Jaws[(Who >> 8) % UE_ARRAY_COUNT(Jaws)];
    Body.Brow = FLinearColor(.020f, .014f, .010f);
    Body.Arch = (Who >> 13) % PalmArches;
    Body.Cut = 0;
    Body.Crop = FLinearColor(.028f, .021f, .016f, .55f);        // whose head is bare has shaved it, and not today
    Body.Short = PalmPlaceOf(*Mesh, PalmChin) == INDEX_NONE ? 1.f : .3f;
    Body.Lashes = PlainLash ? PalmPlaceOf(*Mesh, PalmSkinEyesOf[Body.bWoman ? 1 : 0].Lashes) : INDEX_NONE;
    Body.Teeth = FineMouth && FineFace ? PalmPlaceOf(*Mesh, PalmTeeth) : INDEX_NONE;
    if (Body.Lashes != INDEX_NONE)
    {
        const UMaterialInterface* const Hides = Part->GetMaterial(Body.Lashes);
        if (!Hides || !Hides->GetMaterial() || Hides->GetMaterial()->GetFName() != TEXT("M_Preset_Hidden")) Body.Lashes = INDEX_NONE;      // somebody has other plans for the place
    }
    for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
        if (const UMaterialInterface* const Is = Part->GetMaterial(Slot))
        {
            const FString Name = Is->GetName();
            if (!Name.Contains(TEXT("Basemesh"))) continue;
            static const int32 Light[] = { 1, 0, 4, 1, 2, 1, 3, 0, 4, 2 };
            const int32 Folk = PalmSkinNamed(Name).Folk;
            Eye = Folk < 2 ? int32(Who >> 4) & 1 : Light[(Who >> 4) % UE_ARRAY_COUNT(Light)];
            if (Folk == 3) Body.Brow = FLinearColor(.150f, .140f, .130f);       // the old are grey
            if (Folk == 3) Body.Crop = FLinearColor(.150f, .140f, .130f, .35f);
            Body.Bare = Folk == 3 ? 3.4f : 0.f;                                 // and have less in front
            if (Folk == 0) Body.Short = FMath::Min(Body.Short, .35f);           // on dark skin they would be blacker than the beard, and its edge a bright line
            break;
        }
    Body.Eye = Eye;

    for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
    {
        UMaterialInterface* const Is = Part->GetMaterial(Slot);
        const UMaterial* const Kin = Is && Is->GetOuter() != this ? Is->GetMaterial() : nullptr;       // never over our own: hair done twice is twice as light, done six times it is white
        if (!Kin) continue;
        // The name of a paint made in the running game says nothing; its parent's does.
        const UMaterialInterface* Named = Is;
        while (const UMaterialInstanceDynamic* const Made = Cast<UMaterialInstanceDynamic>(Named))
        {
            if (!Made->Parent) break;
            Named = Made->Parent;
        }
        const FString Name = Named->GetName(), Base = Kin->GetName();
        EKind Kind = EKind::None;
        int32 Hair = INDEX_NONE, Cut = 0;
        if (Base == TEXT("M_Preset_Solid_Pbr"))
        {
            Kind = Name.Contains(TEXT("Basemesh")) ? EKind::Skin : EKind::Cloth;
            if (Kind == EKind::Cloth) for (const TCHAR* const Word : PalmNotCloth) if (Name.Contains(Word)) Kind = EKind::None;
        }
        else if (Base == TEXT("M_Preset_Solid")) { if (Name.Contains(TEXT("PrototypeEye"))) Kind = EKind::Eye; }
        else if (Base == TEXT("M_Preset_Masked") && (Hair = PalmHairAt(Figure, Slot, Cut)) != INDEX_NONE) Kind = EKind::Hair;
        const uint32 Id = Kind == EKind::None ? FCrc::StrCrc32(*Name) : 0;
        if (Id == PalmLensBlack || Id == PalmLensBrown) Kind = EKind::Glass;

        UMaterialInstanceDynamic* Ours = nullptr;
        bool bNew = false;
        uint8 Place = 0;
        FString Key;
        FLinearColor Tint = FLinearColor::White;
        Is->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint);
        switch (Kind)
        {
            case EKind::Skin:
            {
                if (!(Parts & 1) || !SkinBase) break;
                const int32 Tone = bHero ? 0 : int32(Who % UE_ARRAY_COUNT(PalmTones));
                const bool bSeat = Body.Drives.IsValid() && FineSkin;
                Key = FString::Printf(TEXT("S|%s|%d%s"), *Named->GetPathName(), Tone, bSeat ? TEXT("|car") : TEXT(""));
                if (Name.Contains(TEXT("Head"))) Place = 1;
                Ours = Paint(Key, FineSkin ? FineSkin.Get() : SkinBase.Get(), bNew);
                if (!Ours || !bNew) break;
                UTexture* const Colour = PalmPictureOf(Is, TEXT("ColorMap"));
                UTexture* const Normal = PalmPictureOf(Is, TEXT("NormalMap"));
                UTexture* const Surface = PalmPictureOf(Is, TEXT("SurfaceMap"));
                if (!Colour || !Normal || !Surface) { Ours = nullptr; break; }
                Ours->SetTextureParameterValue(TEXT("BaseColor"), Colour);
                Ours->SetTextureParameterValue(TEXT("Normal"), Normal);
                Ours->SetTextureParameterValue(TEXT("ORM"), Surface);
                Ours->SetScalarParameterValue(TEXT("Specular"), .42f);
                const float Light = FMath::Clamp(CVarPalmSkinLight.GetValueOnGameThread(), .3f, 1.6f);
                FLinearColor Gain = Tint * PalmSkinGain(Name) * PalmTones[Tone] * Light;
                if (bSeat) Gain *= FLinearColor(.80f, .90f, 1.f);       // dark pictures make colours stronger: under the roof of his car a face that is brown in the sun was orange
                Gain.A = 1.f;
                Keep(Key, Ours, TEXT("RoughnessScale"), .78f, .44f, Gain, .90f);
                break;
            }
            case EKind::Eye:
            {
                if (!(Parts & 2) || !EyeBase || !Eyes.IsValidIndex(Eye) || !Eyes[Eye]) break;
                Key = FString::Printf(TEXT("E|%d"), Eye);
                Place = 2;
                Ours = Paint(Key, EyeBase, bNew);
                if (!Ours || !bNew) break;
                Ours->SetTextureParameterValue(TEXT("BaseColor"), Eyes[Eye]);
                Ours->SetScalarParameterValue(TEXT("Specular"), .5f);
                Keep(Key, Ours, TEXT("Roughness"), .10f, .10f, FLinearColor::White, 1.f);
                break;
            }
            case EKind::Hair:
            {
                if (!(Parts & 4) || !Cover[Hair] || !Shade[Hair] || !Slope) break;
                Key = FString::Printf(TEXT("H|%d|%s|%s"), Hair, *Named->GetPathName(), *Tint.ToFColor(true).ToHex());
                if (Hair == PalmPaint::HairBeard) Cut += Cut ? 8 : 0;
                else if (Cut) Body.Cut = Cut;
                if (Cut && Cut < 5) Body.Bare = 0.f;                        // he has it all, old as he is
                if (Hair == PalmPaint::HairBeard) Body.Beard = .8f;         // what is under it and round it
                else Body.Crop = FLinearColor(FMath::Clamp(Tint.R * .42f, .010f, .11f), FMath::Clamp(Tint.G * .40f, .008f, .085f), FMath::Clamp(Tint.B * .38f, .006f, .06f), Body.Bare > 0.f ? .55f : Body.bWoman ? .60f : Hair == PalmPaint::HairFull || Hair == PalmPaint::HairTail ? .80f : 1.f);
                const float Thin = .42f / FMath::Max(1.f, 2.8f * FMath::Max3(Tint.R, Tint.G, Tint.B));      // brows are darker than the hair, those of the fair most of all
                Body.Brow = FLinearColor(FMath::Clamp(Tint.R * Thin, .007f, .16f), FMath::Clamp(Tint.G * Thin, .005f, .15f), FMath::Clamp(Tint.B * Thin, .004f, .14f));
                const int32 How = bFine ? CVarPalmSkinHair.GetValueOnGameThread() : 0;
                UMaterialInterface* const Lit = How >= 2 && FineHair ? FineHair.Get() : How >= 1 && SoftHair ? SoftHair.Get() : nullptr;
                const float Cap = Lit && Hair != PalmPaint::HairBeard ? UPalmKit::HairEnds(Part) : 0.f;        // what is under it is not drawn
                if (Cap > 0.f) Key += FString::Printf(TEXT("|%.1f"), Cap);
                if (Cut) Key += FString::Printf(TEXT("|cut%d"), Cut);
                Ours = Paint(Key, Lit ? Lit : const_cast<UMaterialInterface*>(Named), bNew);
                if (!Ours || !bNew) break;
                Ours->SetTextureParameterValue(TEXT("ColorMap"), Shade[Hair]);
                Ours->SetTextureParameterValue(TEXT("OpacityMap"), Cover[Hair]);
                Ours->SetTextureParameterValue(TEXT("NormalMap"), Slope);
                // The picture gives back a little under half of the light, with dark between the hairs. Fair hair is as light as that without any help, and in the sun it would glow.
                FLinearColor Colour = Tint * FMath::Clamp(1.05f / FMath::Max(.01f, FMath::Max3(Tint.R, Tint.G, Tint.B)), 1.f, 2.1f);
                Colour.A = 1.f;
                if (Lit && Hair == PalmPaint::HairBeard)
                {
                    Ours->SetScalarParameterValue(TEXT("Jaw"), 1.f);        // it goes with the chin when he speaks
                    Ours->SetScalarParameterValue(TEXT("Muscles"), 1.f);    // and with the cheeks and lips
                    Ours->SetScalarParameterValue(TEXT("Sway"), .15f);
                }
                if (Cap > 0.f) Ours->SetScalarParameterValue(TEXT("Cap"), Cap);
                if (Lit && (CVarPalmSkinClose.GetValueOnGameThread() & 16)) Ours->SetScalarParameterValue(TEXT("Locks"), Hair == PalmPaint::HairBeard ? .55f : .8f);      // all of one tone it was a cap of clay
                if (Lit && Cut && (CVarPalmSkinClose.GetValueOnGameThread() & 4)) Ours->SetScalarParameterValue(TEXT("Cut"), Cut);      // it begins hair by hair, and not like the rim of a cap
                if (Lit && Lit == FineHair)
                {
                    const bool bRootAbove = Hair == PalmPaint::HairFull || Hair == PalmPaint::HairLong || Hair == PalmPaint::HairBeard;
                    Ours->SetScalarParameterValue(TEXT("Flow"), bRootAbove ? -1.f : 1.f);
                    Keep(Key, Ours, TEXT("Roughness"), Hair == PalmPaint::HairBeard ? .50f : .38f, .22f, Colour, .55f);
                    break;
                }
                if (Lit && Hair != PalmPaint::HairBeard) Ours->SetScalarParameterValue(TEXT("Round"), .5f);         // hair lies in locks, and lit like one ball some of them turn grey
                Keep(Key, Ours, TEXT("Roughness"), Hair != PalmPaint::HairBeard ? .45f : Lit ? .58f : .55f, .24f, Colour, .55f);
                if (Lit)
                {
                    // Seen against a light even brown hair is a mirror, and with the sun low or a lamp behind him he had white locks at both sides and a grey beard. That is all shine, twenty times what the
                    // hair itself gives back. A material that knows the edge of a head from its front (Rim) loses it only there; with any other the whole of it goes duller in the evening.
                    const bool bBeard = Hair == PalmPaint::HairBeard;
                    FPalmSkinPaint& Each = Paints.Last();
                    if (bBeard) Ours->SetScalarParameterValue(TEXT("Specular"), .28f);
                    Each.Glint = bRim ? TEXT("Rim") : TEXT("Specular");
                    Each.High = bRim ? .6f : bBeard ? .28f : .35f;
                    Each.Low = bRim ? .92f : bBeard ? .03f : .04f;
                    Each.Shown = -1;
                    Send(Each);
                }
                break;
            }
            case EKind::Cloth:
            {
                if (!(Parts & 8) || !ClothBase) break;
                UTexture* Colour = PalmPictureOf(Is, TEXT("ColorMap"));
                UTexture* const Normal = PalmPictureOf(Is, TEXT("NormalMap"));
                UTexture* const Surface = PalmPictureOf(Is, TEXT("SurfaceMap"));
                // The player's shirt has a picture and a colour of its own, from ApplyPreset. It gets both here, and not from what hangs there: that is gone as soon as he was
                // another figure and is himself again. The same picture, but washed and with its smaller ones.
                if (bHero && Shirt && Name.StartsWith(TEXT("MI_Shirt_Classic_Blue"))) { Colour = Shirt; Tint = bFine ? FLinearColor(1.10f, 1.14f, 1.18f) : FLinearColor(1.35f, 1.40f, 1.45f); }
                // The black wool gave back half a part in a hundred: in the dark it was a hole in the picture, and no light behind him found an edge on it. Real wool gives back three, but beside
                // his white shirt in the sun that was a pair of grey slacks. In between it is black by day and has a crease and an edge at night.
                const bool bHides = CVarPalmSkinLeather.GetValueOnGameThread() != 0, bShoe = bHides && PalmShoeAt(*Mesh, Slot), bWool = bFine && !bShoe && Name.Contains(TEXT("pants_classic"));
                if (bWool) Tint *= 1.6f;
                if (!Colour || !Normal || !Surface) break;
                Key = FString::Printf(TEXT("C|%s|%s|%.3f,%.3f,%.3f"), *Named->GetPathName(), *Colour->GetName(), Tint.R, Tint.G, Tint.B);
                const FPalmClothKind* Stuff = PalmClothKinds;
                while (*Stuff->Word && !Name.Contains(Stuff->Word)) ++Stuff;
                if (bShoe) { Stuff = &PalmShoeKind; Key += TEXT("|shoe"); }
                // All but shoes creases near the lens (UPalmClothFolds), and that is in the fine paint: leather and smooth shells hang on it too, only without any down.
                const bool bWoven = FineCloth && (bHides ? !bShoe && !Name.Contains(TEXT("boots")) && !Name.Contains(TEXT("sneakers")) && !Name.Contains(TEXT("snikers")) : Stuff->Fuzz > 0.f);
                Ours = Paint(Key, bWoven ? FineCloth.Get() : ClothBase.Get(), bNew);
                if (!Ours || !bNew) break;
                if (bWoven)
                {
                    Ours->SetScalarParameterValue(TEXT("FuzzAmount"), Stuff->Fuzz);
                    // More distinct threads on the player's pressed cotton, a softer nap on wool.
                    const float WeaveDepth = Colour == Shirt ? .24f : bWool ? .135f : Stuff->Weave;
                    Ours->SetScalarParameterValue(TEXT("Weave"), WeaveDepth);
                    if (bWool) Ours->SetVectorParameterValue(TEXT("Fuzz"), FLinearColor(.085f, .085f, .09f));
                }
                if (bFine && Colour == Shirt)
                {
                    Ours->SetScalarParameterValue(TEXT("AOStrength"), .62f);       // the shade painted for it is broad as well, and grey on white
                    // The crumples above his belt are in the other two pictures as well, and look at the ground: they were lit by the red pavement alone. There the cloth is pressed.
                    Ours->SetVectorParameterValue(TEXT("PressAt"), FLinearColor(.33f, .69f, .915f));
                    Ours->SetScalarParameterValue(TEXT("Press"), .85f);
                }
                Ours->SetTextureParameterValue(TEXT("BaseColor"), Colour);
                Ours->SetTextureParameterValue(TEXT("Normal"), Normal);
                Ours->SetTextureParameterValue(TEXT("ORM"), Surface);
                Ours->SetScalarParameterValue(TEXT("NormalStrength"), Stuff->Slope);
                Ours->SetScalarParameterValue(TEXT("Specular"), Stuff->Shine);
                if (Name.Contains(TEXT("Shirt_Classic"))) Ours->SetScalarParameterValue(TEXT("MetallicScale"), 0.f);        // its picture says that a tenth of the cotton is metal
                Keep(Key, Ours, TEXT("RoughnessScale"), Stuff->Rough, Stuff->SoakedRough, Tint, Stuff->SoakedDark);
                break;
            }
            case EKind::Glass:
            {
                // They were coloured film that one sees the eyes through. Dark glasses are dark, and a tenth of the street stands in them. The paint for it is the plain one,
                // white and even, that the figure's own eyes are made of: everybody has it.
                if (!(Parts & 16)) break;
                // Ours has the sky in it, over a line of roofs.
                const bool bSky = FineLens && (CVarPalmSkinClose.GetValueOnGameThread() & 32), bBrown = Id == PalmLensBrown;
                UMaterialInterface* Plain = bSky ? FineLens.Get() : nullptr;
                if (!Plain) for (const FSkeletalMaterial& Each : Mesh->GetMaterials())
                    if (UMaterialInterface* const One = Each.MaterialInterface; One && One->GetName().Contains(TEXT("PrototypeEye"))) { Plain = One->GetMaterial(); break; }
                if (!Plain) break;
                Key = FString(bSky ? TEXT("L|") : TEXT("G|")) + (bBrown ? TEXT("brown") : TEXT("black"));
                Ours = Paint(Key, Plain, bNew);
                if (!Ours || !bNew) break;
                if (!bSky) Ours->SetScalarParameterValue(TEXT("Metallic"), 1.f);
                // Its sky is painted. As a mirror it only added the film light that stands beside the camera, and that lay on the glass like a white sticker. So it gives back next to nothing: the sun and a lamp are still a spark in it, being so much brighter.
                Keep(Key, Ours, TEXT("Roughness"), bSky ? .10f : .07f, bSky ? .08f : .05f, bSky ? (bBrown ? FLinearColor(.0050f, .0034f, .0024f) : FLinearColor(.0030f, .0029f, .0028f)) : bBrown ? FLinearColor(.200f, .135f, .100f) : FLinearColor(.125f, .120f, .115f), 1.f);
                break;
            }
            default: break;
        }
        if (!Ours) continue;
        FPalmSkinPiece& Piece = Body.Pieces.AddDefaulted_GetRef();
        Piece.Slot = Slot;
        Piece.Place = Place;
        Piece.Key = Key;
        Piece.Was = Part->OverrideMaterials.IsValidIndex(Slot) ? Part->OverrideMaterials[Slot].Get() : nullptr;
        Piece.Ours = Ours;
        Part->SetMaterial(Slot, Ours);
        ++Kinds[int32(Kind)];
    }
    ++Done;
    Preheat(Body);
    if (Body.bNear) Face(Body, true);
}

/** Has the programs for a near face built while nobody is near yet. The engine leaves a figure out of the picture for as long as one is missing. */
void UPalmSkin::Preheat(const FPalmSkinBody& Body)
{
    USkinnedMeshComponent* const Part = Body.Part.Get();
    USkeletalMesh* const Mesh = Body.Figure.Get();
    if (!bFine || !FineFace || !Part || !Mesh || Warm.Contains(Mesh)) return;
    FPSOPrecacheParams Params;
    Part->SetupPrecachePSOParams(Params);
    Params.bAnyMaterialHasWorldPositionOffset = true;           // with lids that move there is one, and the clothes are asked for anew
    FMaterialInterfacePSOPrecacheParamsList List;
    Part->CollectPSOPrecacheData(Params, List);
    if (List.IsEmpty()) return;         // its points are still on their way
    TArray<FPSOPrecacheVertexFactoryDataList, TInlineAllocator<4>> Ways;
    for (const FMaterialInterfacePSOPrecacheParams& Each : List) Ways.AddUnique(Each.VertexFactoryDataList);
    const FPSOPrecacheParams Whole = List[0].PSOPrecacheParams;
    for (UMaterialInterface* const Each : { FineFace.Get(), FineEye.Get(), FineLash ? FineLash.Get() : PlainLash.Get(), FineMouth.Get() })
        for (const FPSOPrecacheVertexFactoryDataList& Way : Ways)
        {
            if (!Each) continue;
            FMaterialInterfacePSOPrecacheParams& One = List.AddDefaulted_GetRef();
            One.MaterialInterface = Each;
            One.PSOPrecacheParams = Whole;
            One.VertexFactoryDataList = Way;
        }
    FWarm& Its = Warm.Add(Mesh);
    PrecacheMaterialPSOs(List, Its.Ids, Its.Left);
    Its.Ids.RemoveAllSwap([](uint32 Each) { return Each == uint32(INDEX_NONE); });
}

bool UPalmSkin::IsWarm(const FPalmSkinBody& Body)
{
    Preheat(Body);
    FWarm* const Its = Warm.Find(Body.Figure);
    if (!Its) return true;
    Its->Left.RemoveAllSwap([](const FGraphEventRef& Each) { return !Each || Each->IsComplete(); });
    if (Its->Left.IsEmpty()) return true;
    const double Now = FPlatformTime::Seconds();
    if (Its->Asked == 0.)
    {
        Its->Asked = Now;
        BoostPSOPriority(EPSOPrecachePriority::High, Its->Ids);         // before the houses round the corner
    }
    return Now - Its->Asked > 6.;       // who waits that long is better shown at once
}

/** The paint for a part of a face that is near, one for all who look the same there. */
UMaterialInstanceDynamic* UPalmSkin::NearPaint(const FPalmSkinBody& Body, const FPalmSkinPiece& Piece)
{
    bool bNew = false;
    const int32 Close = CVarPalmSkinClose.GetValueOnGameThread();
    if (Piece.Place == 1)
    {
        const int32* const From = ByKey.Find(Piece.Key);
        if (!FineFace || !FineSkin || !From) return nullptr;
        const FString Key = FString::Printf(TEXT("F|%s|%d|%d|%d|%s|%d"), *Piece.Key, FMath::RoundToInt(Body.Beard * 20.f), FMath::RoundToInt(Body.Short * 20.f), Close & 14, Close & 4 ? *Body.Crop.ToFColor(true).ToHex() : TEXT(""), Close & 4 ? Body.Arch + (Body.Bare > 0.f ? 10 : 0) + 20 * Body.Cut : 0);
        UMaterialInstanceDynamic* const Made = Paint(Key, FineFace, bNew);
        if (!Made || !bNew) return Made;
        for (const TCHAR* const Name : { TEXT("BaseColor"), TEXT("Normal"), TEXT("ORM") }) Made->SetTextureParameterValue(Name, PalmPictureOf(Piece.Ours, Name));
        Made->SetScalarParameterValue(TEXT("Specular"), .42f);
        Made->SetScalarParameterValue(TEXT("Beard"), Body.Beard);
        Made->SetScalarParameterValue(TEXT("Stubble"), Body.Beard > .7f ? Body.Short : 0.f);        // a full beard does not begin at a line: round it stand short hairs
        Made->SetScalarParameterValue(TEXT("Grease"), Body.bWoman ? .60f : .80f);
        PalmGiveEyes(*Made, Body.bWoman);
        Made->SetScalarParameterValue(TEXT("Muscles"), 1.f);
        if (Close & 2) Made->SetScalarParameterValue(TEXT("Wet"), 1.f);           // red and wet inside the lips, and no black hole when he pants
        if (Close & 4)
        {
            // Who has no beard has not shaved this morning, some of them. On dark skin one sees less of it.
            if (Body.Beard <= .7f && Body.Beard > .2f) Made->SetScalarParameterValue(TEXT("Stubble"), Body.Beard * (Body.Short < .5f ? .5f : .85f));
            Made->SetScalarParameterValue(TEXT("Reach"), Body.bWoman ? 0.f : Body.Beard > .7f ? 1.8f : 1.2f);
            Made->SetVectorParameterValue(TEXT("Crop"), Body.Crop);
            // On the skin a little of it is seen beyond where the strips begin, and those begin elsewhere in every cut. Five and six are of men who are bald on top, seven and eight of women.
            static const float Front[] = { 0.f, -1.5f, -1.f, -.2f, 0.f, 9.f, 9.f, -1.4f, 0.f }, Temple[] = { 0.f, 1.9f, 1.4f, 0.f, 1.2f, .6f, .6f, .9f, 0.f };
            const bool bFull = Body.Beard > .7f;        // his whiskers go down into the beard
            Made->SetScalarParameterValue(TEXT("Temple"), Temple[Body.Cut]);
            // Where it begins in front, over how much it comes up, how high at the sides it is full, and the whiskers: all a little different from head to head.
            Made->SetVectorParameterValue(TEXT("Fade"), Body.bWoman ? FLinearColor(Front[Body.Cut] + .1f * Body.Arch, 1.3f, 3.f, -1.2f) : FLinearColor(Front[Body.Cut] + Body.Bare + .18f * Body.Arch - .2f, 1.9f + .15f * (Body.Arch % 3), bFull ? .5f : 4.5f, bFull ? 1.2f : .7f * (Body.Arch % 4) - .4f));
        }
        const FPalmSkinPaint Like = Paints[*From];
        Keep(Key, Made, Like.Rough, Like.Dry, Like.Soaked, Like.Tint, Like.Dark);
        if (Close & 8)
        {
            Made->SetScalarParameterValue(TEXT("Ear"), 1.f);
            // By lamplight the grease on a face is all one sees of it, and it was of wax.
            FPalmSkinPaint& Each = Paints.Last();
            Each.Glint = TEXT("Grease");
            Each.High = Body.bWoman ? .60f : .80f;
            Each.Low = Body.bWoman ? .24f : .34f;
            Each.Shown = -1;
            Send(Each);
        }
        return Made;
    }
    if (Piece.Place == 2)
    {
        if (!FineEye || !Irises.IsValidIndex(Body.Eye) || !Irises[Body.Eye]) return nullptr;
        const FString Key = FString::Printf(TEXT("B|%d|%d|%d"), Body.Eye, Body.bWoman ? 1 : 0, Close & 2);
        UMaterialInstanceDynamic* const Made = Paint(Key, FineEye, bNew);
        if (!Made || !bNew) return Made;
        Made->SetTextureParameterValue(TEXT("EyeMap"), Irises[Body.Eye]);
        PalmGiveEyes(*Made, Body.bWoman);
        Made->SetScalarParameterValue(TEXT("Muscles"), 1.f);
        if (Close & 2)
        {
            Made->SetScalarParameterValue(TEXT("Real"), 1.f);
            Made->SetScalarParameterValue(TEXT("Depth"), .21f);         // so far behind the clear front lies the ring
            Made->SetScalarParameterValue(TEXT("Dome"), .75f);
            Made->SetScalarParameterValue(TEXT("White"), .17f);
        }
        Keep(Key, Made, TEXT("Wet"), .05f, .05f, FLinearColor::White, 1.f);
        return Made;
    }
    if (Piece.Place == 4)
    {
        if (!FineMouth) return nullptr;
        const FString Key = FString::Printf(TEXT("M|%d|%d"), Body.bWoman ? 1 : 0, Close & 2);
        UMaterialInstanceDynamic* const Made = Paint(Key, FineMouth, bNew);
        if (!Made || !bNew) return Made;
        PalmGiveEyes(*Made, Body.bWoman);
        Made->SetScalarParameterValue(TEXT("Muscles"), 1.f);
        if (Close & 2) Made->SetScalarParameterValue(TEXT("Real"), 1.f);          // the upper teeth come out from under the lip, and the tongue is seen
        Keep(Key, Made, TEXT("Roughness"), .24f, .24f, FLinearColor::White, 1.f);
        return Made;
    }
    if (!LashCover || (!FineLash && !PlainLash)) return nullptr;
    const bool bOwn = BrowCover && FineLash && (Close & 1);
    const FString Key = FString::Printf(TEXT("L|%d|%s|%d"), Body.bWoman ? 1 : 0, *Body.Brow.ToFColor(true).ToHex(), bOwn ? Body.Arch : -1);
    UMaterialInstanceDynamic* const Made = Paint(Key, FineLash ? FineLash.Get() : PlainLash.Get(), bNew);
    if (!Made || !bNew) return Made;
    Made->SetTextureParameterValue(TEXT("OpacityMap"), bOwn ? BrowCover : LashCover);
    if (bOwn)
    {
        const FPalmBrow& Is = PalmBrows[Body.bWoman ? 1 : 0][Body.Arch];
        Made->SetVectorParameterValue(TEXT("Shape"), Is.Shape);
        Made->SetVectorParameterValue(TEXT("Sown"), Is.Sown);
    }
    if (FineLash)
    {
        Made->SetVectorParameterValue(TEXT("Lash"), PalmSkinEyesOf[Body.bWoman ? 1 : 0].Lash);
        PalmGiveEyes(*Made, Body.bWoman);
        Made->SetScalarParameterValue(TEXT("Muscles"), 1.f);
    }
    else if (UTexture* const White = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"))) Made->SetTextureParameterValue(TEXT("ColorMap"), White);
    Keep(Key, Made, TEXT("Roughness"), .6f, .35f, Body.Brow, .8f);
    return Made;
}

/** Hangs over a face what it needs close to the lens, or takes it off again. What is there already stays. */
int32 UPalmSkin::Face(FPalmSkinBody& Body, bool bNear)
{
    USkinnedMeshComponent* const Part = Body.Part.Get();
    if (!Part || !Body.bDone || (bNear && !IsWarm(Body))) return 0;
    int32 Has = 0, Hangs = 0;
    const int32 Lash = FineLash ? 4 : 8;
    for (int32 I = Body.Pieces.Num() - 1; I >= 0; --I)
    {
        FPalmSkinPiece& Piece = Body.Pieces[I];
        if (Piece.Place == 0) continue;
        if (Piece.Place >= 3)       // these hang only while he is near
        {
            Hangs |= 1 << Piece.Place;
            if (bNear) { Has |= Piece.Place == 3 ? Lash : 16; continue; }
            Part->SetMaterial(Piece.Slot, Piece.Was);
            Body.Pieces.RemoveAt(I);
            continue;
        }
        if (bNear && !Piece.Far)
            if (UMaterialInstanceDynamic* const Made = NearPaint(Body, Piece))
            {
                Piece.Far = Piece.Ours;
                Piece.Ours = Made;
                Part->SetMaterial(Piece.Slot, Made);
            }
        if (!bNear && Piece.Far)
        {
            Piece.Ours = Piece.Far;
            Piece.Far = nullptr;
            Part->SetMaterial(Piece.Slot, Piece.Ours);
        }
        if (Piece.Far) Has |= Piece.Place;
    }
    if (!bNear) return 0;
    for (const uint8 Place : { uint8(3), uint8(4) })
    {
        FPalmSkinPiece Piece;
        Piece.Slot = Place == 3 ? Body.Lashes : Body.Teeth;
        Piece.Place = Place;
        if (Piece.Slot == INDEX_NONE || (Hangs & 1 << Place) || (Place == 4 && !(Has & 1))) continue;       // no mouth without a jaw
        Piece.Ours = NearPaint(Body, Piece);
        if (!Piece.Ours) continue;
        Piece.Was = Part->OverrideMaterials.IsValidIndex(Piece.Slot) ? Part->OverrideMaterials[Piece.Slot].Get() : nullptr;
        Part->SetMaterial(Piece.Slot, Piece.Ours);
        Body.Pieces.Add(Piece);
        Has |= Place == 3 ? Lash : 16;
    }
    return Has;
}

int32 UPalmSkin::Near(USkinnedMeshComponent* Body, bool bNear)
{
    const UWorld* const World = Body ? Body->GetWorld() : nullptr;
    UPalmSkin* const Us = World ? World->GetSubsystem<UPalmSkin>() : nullptr;
    if (!Us) return 0;
    for (FPalmSkinBody& Each : Us->Bodies)
        if (Each.Part == Body)
        {
            Each.bNear = bNear;
            return Us->bOn && Us->bReady && Us->bFine ? Us->Face(Each, bNear) : 0;
        }
    return 0;
}

void UPalmSkin::Everybody(const UWorld* World, TArray<USkinnedMeshComponent*>& Into)
{
    Into.Reset();
    const UPalmSkin* const Us = World ? World->GetSubsystem<UPalmSkin>() : nullptr;
    if (Us) for (const FPalmSkinBody& Each : Us->Bodies) if (USkinnedMeshComponent* const Part = Each.Part.Get(); Part && Each.bDone) Into.Add(Part);
}

ACharacter* UPalmSkin::Whose(const USkinnedMeshComponent* Body)
{
    if (!Body) return nullptr;
    if (ACharacter* const Owner = Cast<ACharacter>(Body->GetOwner())) return Owner;
    const APalmVehicle* const Car = Cast<APalmVehicle>(Body->GetOwner());
    return Car ? Car->GetDriverCharacter() : nullptr;
}

FVector4 UPalmSkin::EyeOf(bool bWoman)
{
    const FPalmSkinEyes& Is = PalmSkinEyesOf[bWoman ? 1 : 0];
    return FVector4(Is.At.R, Is.At.G, Is.At.B, Is.Ends.B);
}

/** Who is there that we have not seen yet, and on whom something else hangs now. */
void UPalmSkin::Look()
{
    UWorld* const World = GetWorld();
    Bodies.RemoveAllSwap([](const FPalmSkinBody& Each) { return !Each.Part.IsValid(); });
    TSet<const USkinnedMeshComponent*> Known;
    for (FPalmSkinBody& Each : Bodies)
    {
        const USkinnedMeshComponent* const Part = Each.Part.Get();
        Known.Add(Part);
        // Somebody hung a paint of his own over one of ours: it is looked at anew, with his.
        if (Each.bDone && Each.Pieces.ContainsByPredicate([Part](const FPalmSkinPiece& Piece) { return Part->GetMaterial(Piece.Slot) != Piece.Ours; })) Undo(Each);
    }
    const auto Meet = [this, &Known](const AActor* Somebody)
    {
        TInlineComponentArray<USkeletalMeshComponent*> Parts(Somebody);
        for (USkeletalMeshComponent* const Part : Parts)
        {
            const FName Name = Part->GetFName();
            if ((Name != TEXT("ResidentOutfit") && Name != TEXT("Outfit")) || Known.Contains(Part) || !Part->GetSkeletalMeshAsset()) continue;
            Known.Add(Part);
            Bodies.AddDefaulted_GetRef().Part = Part;
        }
    };
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World)) if (const ACharacter* const Somebody = Each.Get()) Meet(Somebody);       // the player is among them
    // While he drives he is hidden, and another body sits in the car for him.
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
    {
        const APalmVehicle* const Car = Each.Get();
        AGulfCharacter* const Driver = Car ? Cast<AGulfCharacter>(Car->GetDriverCharacter()) : nullptr;
        if (!Driver) continue;
        TInlineComponentArray<UPoseableMeshComponent*> Seats(Car);
        for (UPoseableMeshComponent* const Part : Seats)
        {
            if (Known.Contains(Part) || !Part->GetName().StartsWith(TEXT("SeatedDriver")) || !Part->GetSkinnedAsset()) continue;
            FPalmSkinBody& New = Bodies.AddDefaulted_GetRef();
            New.Part = Part;
            New.Drives = Driver;
            // He may have been near the lens as he got in: then his face is not to be another one for the first moment.
            for (int32 Slot = 0; Slot < Part->GetNumMaterials() && FineFace; ++Slot)
                if (const UMaterialInstanceDynamic* const Is = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Slot)); Is && Is->Parent == FineFace) New.bNear = true;
            ++Sat;
            UE_LOG(LogTemp, Display, TEXT("PALM_SKIN seated n=%d figure=%s near=%d"), Sat, *GetNameSafe(Part->GetSkinnedAsset()), New.bNear ? 1 : 0);
        }
    }
}

/** Whoever fills much of the picture gets his pictures in full, the nearest first, one of them in a frame. After a cut it took them seconds to come by themselves. */
void UPalmSkin::Sharpen()
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    FVector Eye;
    FRotator Way;
    float Fov = 80.f;
    if (!PC || !PalmBeachWalk::View(*PC, Eye, Way, Fov)) return;
    const double Now = FApp::GetCurrentTime();
    const bool bCut = FVector::DistSquared(Eye, LastEye) > FMath::Square(300.);
    const FVector LensBy = bCut ? FVector::ZeroVector : (Eye - LastEye) / FMath::Max(double(GetWorld()->GetDeltaSeconds()), .001);
    LastEye = Eye;
    if (!bCut && Now < NextSharp) return;
    NextSharp = Now + .5;
    const float Reach = 420.f / FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Fov, 15.f, 120.f)) * .5f);
    const FVector Ahead = Way.Vector();
    FPalmSkinBody* Next = nullptr;
    float Nearest = Reach;
    int32 Held = 0;
    for (FPalmSkinBody& Each : Bodies)
    {
        const USkinnedMeshComponent* const Part = Each.bDone ? Each.Part.Get() : nullptr;
        if (!Part) continue;
        if (Now < Each.SharpUntil) { ++Held; continue; }
        if (!Each.Drives.IsValid() && Part->GetOwner() && FVector::DistSquared(Part->GetOwner()->GetVelocity(), LensBy) > FMath::Square(700.)) continue;       // he will be behind us before the first one has come
        const FVector To = Part->Bounds.Origin - Eye;
        const float Far = To.Size();
        if (Far < Nearest && FVector::DotProduct(To, Ahead) > Far * .5f - 60.f) { Nearest = Far; Next = &Each; }
    }
    if (!Next || Held >= 6) return;
    Next->Part->PrestreamTextures(8.f, false);
    Next->SharpUntil = Now + 7.;
    NextSharp = Now;            // there may be another one beside him
    ++Sharpened;
}

void UPalmSkin::Strip(USkeletalMeshComponent* Body)
{
    UWorld* const World = Body ? Body->GetWorld() : nullptr;
    UPalmSkin* const Us = World ? World->GetSubsystem<UPalmSkin>() : nullptr;
    if (!Us) return;
    for (FPalmSkinBody& Each : Us->Bodies) if (Each.Part == Body) { Us->Undo(Each); return; }
}

void UPalmSkin::Fit(USkeletalMeshComponent* Body)
{
    UWorld* const World = Body ? Body->GetWorld() : nullptr;
    UPalmSkin* const Us = World ? World->GetSubsystem<UPalmSkin>() : nullptr;
    if (!Us || !Us->bOn || !Us->bReady) return;
    for (FPalmSkinBody& Each : Us->Bodies) if (Each.Part == Body) { Us->Do(Each); return; }
}

FString UPalmSkin::Status() const
{
    int32 There = 0, Ready = 0, Pieces = 0, Cold = 0;
    for (const auto& Each : Warm) Cold += Each.Value.Left.ContainsByPredicate([](const FGraphEventRef& One) { return One && !One->IsComplete(); }) ? 1 : 0;
    for (const FPalmSkinBody& Each : Bodies) if (Each.Part.IsValid()) { ++There; Ready += Each.bDone; Pieces += Each.Pieces.Num(); }
    return FString::Printf(TEXT("on=%d people=%d done=%d seated=%d pieces=%d paints=%d times_done=%d skin=%d eyes=%d hair=%d cloth=%d glasses=%d sharpened=%d soaked=%.2f evening=%.2f figures=%d cold=%d spent_ms=%.1f worst_ms=%.2f"),
        bOn ? 1 : 0, There, Ready, Sat, Pieces, Paints.Num(), Done, Kinds[int32(EKind::Skin)], Kinds[int32(EKind::Eye)], Kinds[int32(EKind::Hair)], Kinds[int32(EKind::Cloth)], Kinds[int32(EKind::Glass)], Sharpened, Soak, Evening, Warm.Num(), Cold, Spent, Worst);
}

void UPalmSkin::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World) return;
    const bool bWant = CVarPalmSkin.GetValueOnGameThread() != 0;
    if (!bReady)
    {
        if (!bWant && !bAsked) return;
        if (!bAsked) { Ask(); return; }         // switched on while he plays
        if (Reading.IsValid())
        {
            if (!Reading.IsReady()) return;
            Got = Reading.Get();
            Reading.Reset();
        }
        const bool bBlack = UPalmMapStage::Cover(World) > .5f;
        do { bReady = Hang(); } while (!bReady && bBlack);
        return;
    }

    if (bOn && bFine != (CVarPalmSkinFine.GetValueOnGameThread() != 0))
    {
        // Other pictures and other paints: everybody goes back to the figure's own until they are there.
        for (FPalmSkinBody& Each : Bodies) Undo(Each);
        Paints.Reset();
        ByKey.Reset();
        Hung = 0;
        bReady = false;
        Ask();
        return;
    }

    const double From = FPlatformTime::Seconds();
    static int32 Parts = 31, Hairs = 1, Close = 63, Leather = 1;
    const bool bOther = Parts != CVarPalmSkinParts.GetValueOnGameThread() || Hairs != CVarPalmSkinHair.GetValueOnGameThread() || Close != CVarPalmSkinClose.GetValueOnGameThread() || Leather != CVarPalmSkinLeather.GetValueOnGameThread();
    if (bWant != bOn || bOther)
    {
        Parts = CVarPalmSkinParts.GetValueOnGameThread();
        Hairs = CVarPalmSkinHair.GetValueOnGameThread();
        Close = CVarPalmSkinClose.GetValueOnGameThread();
        Leather = CVarPalmSkinLeather.GetValueOnGameThread();
        for (FPalmSkinBody& Each : Bodies) Undo(Each);
        Paints.Reset();
        ByKey.Reset();
        bOn = bWant;
        UE_LOG(LogTemp, Display, TEXT("PALM_SKIN switch %s parts=%d hair=%d close=%d leather=%d"), bOn ? TEXT("on") : TEXT("off"), Parts, Hairs, Close, Leather);
        if (bOther) return;
    }
    if (!bOn) return;

    const bool bBlack = UPalmMapStage::Cover(World) > .5f;
    const double Now = FPlatformTime::Seconds();
    if (Now >= NextLook || bBlack)
    {
        NextLook = Now + .4;
        Look();
    }
    // Another figure at the same body: ours must not hang on it for a single picture.
    for (FPalmSkinBody& Each : Bodies)
        if (const USkinnedMeshComponent* const Part = Each.bDone ? Each.Part.Get() : nullptr; Part && PalmFigureOn(*Part) != Each.Figure.Get()) Undo(Each);
    // Behind the black all of them, else one a frame.
    for (FPalmSkinBody& Each : Bodies)
    {
        if (Each.bDone || !Each.Part.IsValid()) continue;
        Do(Each);
        if (!bBlack || FPlatformTime::Seconds() - From > .012) break;
    }

    if (CVarPalmSkinSharp.GetValueOnGameThread()) Sharpen();

    // It takes a shower a quarter of a minute to get through to the skin, and a minute and a half to dry again.
    const FPalmCityState& City = PalmCity::Now(World);
    const float Fixed = CVarPalmSkinWet.GetValueOnGameThread();
    FPalmSkyPaint Sky;
    float Late = PalmCity::Dark(World);
    if (FPalmBeachLook::SkyPaint(World, Sky)) Late = FMath::Max(Late, 1.f - FMath::SmoothStep(14.f, 27.f, Sky.SunUp));
    const bool bLeap = FMath::Abs(Late - Evening) > .3f;        // a cut to another hour: everybody at once, or somebody's hair would go dull before one's eyes
    Evening = Late;
    if (Fixed >= 0.f) Soak = FMath::Min(Fixed, 1.f);
    else if (!World->IsPaused()) Soak = FMath::Clamp(Soak + (City.Rain > .05f ? DeltaSeconds * City.Rain / 15.f : -DeltaSeconds / 90.f), 0.f, 1.f);
    for (int32 I = 0, Sent = 0; I < Paints.Num() && (bLeap || (I < 48 && Sent < 6)); ++I)
    {
        Cursor = (Cursor + 1) % Paints.Num();
        if (Paints[Cursor].Shown != Step(Paints[Cursor])) { Send(Paints[Cursor]); ++Sent; }
    }

    const double Ms = (FPlatformTime::Seconds() - From) * 1000.;
    if (!bBlack) { Spent += Ms; Worst = FMath::Max(Worst, Ms); }
    if (!bSaid && !bBlack && Bodies.Num() && !Bodies.ContainsByPredicate([](const FPalmSkinBody& Each) { return !Each.bDone; }))
    {
        bSaid = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_SKIN start %s"), *Status());
    }
}

namespace
{
FAutoConsoleCommandWithWorldAndArgs CmdPalmSkinStatus(TEXT("palm.Skin.Status"), TEXT("palm.Skin.Status: one line, who wears our skin, eyes, hair and cloth, and what it cost."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (const UPalmSkin* const Us = World ? World->GetSubsystem<UPalmSkin>() : nullptr) UE_LOG(LogTemp, Display, TEXT("PALM_SKIN status %s"), *Us->Status());
    }));
}
