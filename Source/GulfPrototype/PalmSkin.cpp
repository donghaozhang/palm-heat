#include "PalmSkin.h"
#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachWk.h"
#include "PalmPaint.h"
#include "PalmPicture.h"
#include "PalmRoster.h"
#include "GulfCharacter.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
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

constexpr int32 PalmSkinHairs = PalmPaint::HairKinds, PalmSkinEyes = PalmPaint::EyeKinds;

// The hair of the roster is made of strips, and each maker laid his strips out on the picture in his own way. Who has which at which place of his figure:
// F all of the height, T with the ends up, L with the ends down, B beards, M short hair of men. Braids are not among them and keep what they have.
const TCHAR* const PalmHairOf = TEXT("F01 12F;F02 16T;F03 16F;F04 17T 18F;F05 13L;F07 14L;F08 14F 15F;F09 12F 14T;F10 13L;F11 13F 14F;F12 14T;F14 13L;F15 12T;F17 14L;F18 14F;")
    TEXT("M01 12B;M02 14M;M03 11B 12B;M04 12M;M05 12M;M06 12B;M07 14M;M10 15M;M11 13M 14M;M12 12M 16B;M14 14M;M16 13B;M17 12M;M18 14B;M21 11M 12M;M22 15B;M23 12B;M24 18B;")
    TEXT("M26 13B 14B;M30 14B 17M;M31 13B 15M;M32 15M;M33 13M;M34 12B 13M;M35 15M;M37 11B 14M;M39 13B 14M;M40 13M");

int32 PalmHairAt(const FString& Figure, int32 Slot)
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
                int32 Kind = INDEX_NONE;
                FString(TEXT("FTLBM")).FindChar(Words[I][Words[I].Len() - 1], Kind);
                Table.FindOrAdd(Words[0]).Add(FCString::Atoi(*Words[I]), Kind);
            }
        }
    }
    const TMap<int32, int32>* const His = Table.Find(Figure);
    const int32* const Kind = His ? His->Find(Slot) : nullptr;
    return Kind ? *Kind : INDEX_NONE;
}

/** ..._Female_10 is F10. */
FString PalmFigureOf(const FString& Mesh)
{
    int32 At = Mesh.Find(TEXT("Female_"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
    if (At != INDEX_NONE) return TEXT("F") + Mesh.Mid(At + 7);
    At = Mesh.Find(TEXT("Male_"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
    return At != INDEX_NONE ? TEXT("M") + Mesh.Mid(At + 5) : FString();
}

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

struct FPalmClothKind { const TCHAR* Word; float Rough, Slope, Shine, SoakedRough, SoakedDark; };
// By the word in the name of the paint, the first that fits. Rough: against the figure's own; Slope: how deep folds and weave are; Shine: 0.5 is any smooth thing.
const FPalmClothKind PalmClothKinds[] =
{
    { TEXT("leather"), .74f, 1.15f, .50f, .45f, .86f },
    { TEXT("boots"), .80f, 1.20f, .50f, .48f, .82f },
    { TEXT("sneakers"), .92f, 1.10f, .45f, .55f, .74f },
    { TEXT("snikers"), .92f, 1.10f, .45f, .55f, .74f },
    { TEXT("puff"), .66f, 1.25f, .50f, .40f, .84f },            // a smooth shell
    { TEXT("bomber"), .72f, 1.25f, .48f, .42f, .80f },
    { TEXT("sport"), .80f, 1.35f, .40f, .48f, .68f },
    { TEXT("jeans"), 1.04f, 1.55f, .28f, .62f, .56f },
    { TEXT("cargo"), 1.04f, 1.45f, .28f, .62f, .58f },
    { TEXT("pants_classic"), 1.12f, 1.15f, .18f, .62f, .62f },  // black wool: with the shine of any smooth thing it looked like rubber
    { TEXT("classic"), 1.06f, 1.35f, .24f, .56f, .60f },
    { TEXT("hoodie"), 1.10f, 1.45f, .22f, .72f, .60f },
    { TEXT(""), 1.02f, 1.45f, .28f, .58f, .58f }                // cotton
};
// The two dark glasses of the roster by the number of their names: black and brown.
constexpr uint32 PalmLensBlack = 0x76AE4DB6u, PalmLensBrown = 0x3173E9D4u;
// Small hard things keep their own paint.
const TCHAR* const PalmNotCloth[] = { TEXT("glasses"), TEXT("headphones"), TEXT("watches"), TEXT("bracelet"), TEXT("collar"), TEXT("lens"), TEXT("eye"), TEXT("hidden") };
}

struct UPalmSkin::FRead
{
    PalmPicture::FSizes Cover[PalmSkinHairs], Shade[PalmSkinHairs], Slope, Eyes[PalmSkinEyes], Shirt;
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
    Reading = Async(EAsyncExecution::ThreadPool, []
    {
        const double From = FPlatformTime::Seconds();
        TSharedPtr<FRead> Into = MakeShared<FRead>();
        ParallelFor(PalmSkinHairs, [&Into](int32 K)
        {
            constexpr int32 W = PalmPaint::HairSize, H = W;
            const bool bLean = K == PalmPaint::HairFull;        // one picture of leaning hairs is enough for all
            TArray<FColor> Dots;
            PalmPaint::Hair(PalmPaint::EHair(K), Dots);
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
        }
        // The player's shirt comes from a file, and without its smaller pictures: from a few steps away its threads crawl.
        int32 W = 0, H = 0;
        if (PalmPicture::Read(TEXT("Shirt_Detail"), Dots, W, H))
        {
            PalmPaint::Wash(Dots, W, H, .12f);          // the clouds in it looked as if he had never washed it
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
    }
    const int32 K = Hung++;
    if (K < PalmSkinHairs) Cover[K] = PalmPicture::Make(Got->Cover[K]);
    else if (K < PalmSkinHairs * 2) Shade[K - PalmSkinHairs] = PalmPicture::Make(Got->Shade[K - PalmSkinHairs]);
    else if (K == PalmSkinHairs * 2) Slope = PalmPicture::Make(Got->Slope);
    else if (K <= PalmSkinHairs * 2 + PalmSkinEyes) Eyes[K - PalmSkinHairs * 2 - 1] = PalmPicture::Make(Got->Eyes[K - PalmSkinHairs * 2 - 1]);
    else if (K == PalmSkinHairs * 2 + PalmSkinEyes + 1) Shirt = PalmPicture::Make(Got->Shirt);
    else
    {
        int32 Pictures = Slope ? 1 : 0;
        for (const TArray<TObjectPtr<UTexture2D>>* const Some : { &Cover, &Shade, &Eyes }) for (const TObjectPtr<UTexture2D>& Each : *Some) Pictures += Each ? 1 : 0;
        UE_LOG(LogTemp, Display, TEXT("PALM_SKIN ready pictures=%d of %d shirt=%d drawn_ms=%.0f (beside the game) bases: skin=%d eye=%d cloth=%d"),
            Pictures, PalmSkinHairs * 2 + PalmSkinEyes + 1, Shirt ? 1 : 0, Got->Ms, SkinBase ? 1 : 0, EyeBase ? 1 : 0, ClothBase ? 1 : 0);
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
    const int32 Now = Step();
    if (!Each.Paint || Each.Shown == Now) return;
    Each.Shown = Now;
    const float Wet = Now / 16.f;
    Each.Paint->SetScalarParameterValue(Each.Rough, FMath::Lerp(Each.Dry, Each.Soaked, Wet));
    const float Left = FMath::Lerp(1.f, Each.Dark, Wet);
    Each.Paint->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Each.Tint.R * Left, Each.Tint.G * Left, Each.Tint.B * Left, Each.Tint.A));
}

void UPalmSkin::Undo(FPalmSkinBody& Body)
{
    if (USkeletalMeshComponent* const Part = Body.Part.Get())
    {
        // On another figure what hung there before has no more business than ours: the places are numbered anew.
        const bool bSame = Part->GetSkeletalMeshAsset() == Body.Figure.Get();
        for (const FPalmSkinPiece& Piece : Body.Pieces)
            if (Piece.Ours && Part->GetMaterial(Piece.Slot) == Piece.Ours) Part->SetMaterial(Piece.Slot, bSame ? Piece.Was.Get() : nullptr);
    }
    Body.Pieces.Reset();
    Body.Figure.Reset();
    Body.bDone = false;
}

void UPalmSkin::Do(FPalmSkinBody& Body)
{
    Undo(Body);
    Body.bDone = true;
    USkeletalMeshComponent* const Part = Body.Part.Get();
    USkeletalMesh* const Mesh = Part ? Part->GetSkeletalMeshAsset() : nullptr;
    if (!Mesh) return;
    Body.Figure = Mesh;
    const FString Figure = PalmFigureOf(Mesh->GetName());
    if (Figure.IsEmpty()) return;
    const int32 Parts = CVarPalmSkinParts.GetValueOnGameThread();
    const AActor* const Owner = Part->GetOwner();
    const bool bHero = Owner && Owner->IsA<AGulfCharacter>();
    const uint32 Who = bHero ? 0 : FCrc::StrCrc32(*(Figure + (Owner ? Owner->GetName() : FString())));

    // Whose eyes: brown for most, and always for dark skin.
    int32 Eye = 1;
    for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
        if (const UMaterialInterface* const Is = Part->GetMaterial(Slot))
        {
            const FString Name = Is->GetName();
            if (!Name.Contains(TEXT("Basemesh"))) continue;
            static const int32 Light[] = { 1, 0, 4, 1, 2, 1, 3, 0, 4, 2 };
            Eye = PalmSkinNamed(Name).Folk < 2 ? int32(Who >> 4) & 1 : Light[(Who >> 4) % UE_ARRAY_COUNT(Light)];
            break;
        }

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
        int32 Hair = INDEX_NONE;
        if (Base == TEXT("M_Preset_Solid_Pbr"))
        {
            Kind = Name.Contains(TEXT("Basemesh")) ? EKind::Skin : EKind::Cloth;
            if (Kind == EKind::Cloth) for (const TCHAR* const Word : PalmNotCloth) if (Name.Contains(Word)) Kind = EKind::None;
        }
        else if (Base == TEXT("M_Preset_Solid")) { if (Name.Contains(TEXT("PrototypeEye"))) Kind = EKind::Eye; }
        else if (Base == TEXT("M_Preset_Masked") && (Hair = PalmHairAt(Figure, Slot)) != INDEX_NONE) Kind = EKind::Hair;
        const uint32 Id = Kind == EKind::None ? FCrc::StrCrc32(*Name) : 0;
        if (Id == PalmLensBlack || Id == PalmLensBrown) Kind = EKind::Glass;

        UMaterialInstanceDynamic* Ours = nullptr;
        bool bNew = false;
        FLinearColor Tint = FLinearColor::White;
        Is->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Tint")), Tint);
        switch (Kind)
        {
            case EKind::Skin:
            {
                if (!(Parts & 1) || !SkinBase) break;
                const int32 Tone = bHero ? 0 : int32(Who % UE_ARRAY_COUNT(PalmTones));
                const FString Key = FString::Printf(TEXT("S|%s|%d"), *Named->GetPathName(), Tone);
                Ours = Paint(Key, SkinBase, bNew);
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
                Gain.A = 1.f;
                Keep(Key, Ours, TEXT("RoughnessScale"), .78f, .44f, Gain, .90f);
                break;
            }
            case EKind::Eye:
            {
                if (!(Parts & 2) || !EyeBase || !Eyes.IsValidIndex(Eye) || !Eyes[Eye]) break;
                const FString Key = FString::Printf(TEXT("E|%d"), Eye);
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
                const FString Key = FString::Printf(TEXT("H|%d|%s|%s"), Hair, *Named->GetPathName(), *Tint.ToFColor(true).ToHex());
                Ours = Paint(Key, const_cast<UMaterialInterface*>(Named), bNew);
                if (!Ours || !bNew) break;
                Ours->SetTextureParameterValue(TEXT("ColorMap"), Shade[Hair]);
                Ours->SetTextureParameterValue(TEXT("OpacityMap"), Cover[Hair]);
                Ours->SetTextureParameterValue(TEXT("NormalMap"), Slope);
                // The picture gives back a little under half of the light, with dark between the hairs. Fair hair is as light as that without any help, and in the sun it would glow.
                FLinearColor Colour = Tint * FMath::Clamp(1.05f / FMath::Max(.01f, FMath::Max3(Tint.R, Tint.G, Tint.B)), 1.f, 2.1f);
                Colour.A = 1.f;
                Keep(Key, Ours, TEXT("Roughness"), Hair == PalmPaint::HairBeard ? .55f : .45f, .24f, Colour, .55f);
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
                if (bHero && Shirt && Name.StartsWith(TEXT("MI_Shirt_Classic_Blue"))) { Colour = Shirt; Tint = FLinearColor(1.35f, 1.40f, 1.45f); }
                if (!Colour || !Normal || !Surface) break;
                const FString Key = FString::Printf(TEXT("C|%s|%s|%.3f,%.3f,%.3f"), *Named->GetPathName(), *Colour->GetName(), Tint.R, Tint.G, Tint.B);
                Ours = Paint(Key, ClothBase, bNew);
                if (!Ours || !bNew) break;
                const FPalmClothKind* Stuff = PalmClothKinds;
                while (*Stuff->Word && !Name.Contains(Stuff->Word)) ++Stuff;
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
                UMaterialInterface* Plain = nullptr;
                for (const FSkeletalMaterial& Each : Part->GetSkeletalMeshAsset()->GetMaterials())
                    if (UMaterialInterface* const One = Each.MaterialInterface; One && One->GetName().Contains(TEXT("PrototypeEye"))) { Plain = One->GetMaterial(); break; }
                if (!Plain) break;
                const FString Key = Id == PalmLensBrown ? TEXT("G|brown") : TEXT("G|black");
                Ours = Paint(Key, Plain, bNew);
                if (!Ours || !bNew) break;
                Ours->SetScalarParameterValue(TEXT("Metallic"), 1.f);
                Keep(Key, Ours, TEXT("Roughness"), .07f, .05f, Id == PalmLensBrown ? FLinearColor(.200f, .135f, .100f) : FLinearColor(.125f, .120f, .115f), 1.f);
                break;
            }
            default: break;
        }
        if (!Ours) continue;
        FPalmSkinPiece& Piece = Body.Pieces.AddDefaulted_GetRef();
        Piece.Slot = Slot;
        Piece.Was = Part->OverrideMaterials.IsValidIndex(Slot) ? Part->OverrideMaterials[Slot].Get() : nullptr;
        Piece.Ours = Ours;
        Part->SetMaterial(Slot, Ours);
        ++Kinds[int32(Kind)];
    }
    ++Done;
}

/** Who is there that we have not seen yet, and on whom something else hangs now. */
void UPalmSkin::Look()
{
    UWorld* const World = GetWorld();
    Bodies.RemoveAllSwap([](const FPalmSkinBody& Each) { return !Each.Part.IsValid(); });
    TSet<const USkeletalMeshComponent*> Known;
    for (FPalmSkinBody& Each : Bodies)
    {
        const USkeletalMeshComponent* const Part = Each.Part.Get();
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
        const USkeletalMeshComponent* const Part = Each.bDone ? Each.Part.Get() : nullptr;
        if (!Part) continue;
        if (Now < Each.SharpUntil) { ++Held; continue; }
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
    if (!Us || !Us->bOn) return;
    for (FPalmSkinBody& Each : Us->Bodies) if (Each.Part == Body) { Us->Do(Each); return; }
}

FString UPalmSkin::Status() const
{
    int32 There = 0, Ready = 0, Pieces = 0;
    for (const FPalmSkinBody& Each : Bodies) if (Each.Part.IsValid()) { ++There; Ready += Each.bDone; Pieces += Each.Pieces.Num(); }
    return FString::Printf(TEXT("on=%d people=%d done=%d pieces=%d paints=%d times_done=%d skin=%d eyes=%d hair=%d cloth=%d glasses=%d sharpened=%d soaked=%.2f spent_ms=%.1f worst_ms=%.2f"),
        bOn ? 1 : 0, There, Ready, Pieces, Paints.Num(), Done, Kinds[int32(EKind::Skin)], Kinds[int32(EKind::Eye)], Kinds[int32(EKind::Hair)], Kinds[int32(EKind::Cloth)], Kinds[int32(EKind::Glass)], Sharpened, Soak, Spent, Worst);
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

    const double From = FPlatformTime::Seconds();
    static int32 Parts = 31;
    const bool bOther = Parts != CVarPalmSkinParts.GetValueOnGameThread();
    if (bWant != bOn || bOther)
    {
        Parts = CVarPalmSkinParts.GetValueOnGameThread();
        for (FPalmSkinBody& Each : Bodies) Undo(Each);
        Paints.Reset();
        ByKey.Reset();
        bOn = bWant;
        UE_LOG(LogTemp, Display, TEXT("PALM_SKIN switch %s parts=%d"), bOn ? TEXT("on") : TEXT("off"), Parts);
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
        if (const USkeletalMeshComponent* const Part = Each.bDone ? Each.Part.Get() : nullptr; Part && Part->GetSkeletalMeshAsset() != Each.Figure.Get()) Undo(Each);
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
    if (Fixed >= 0.f) Soak = FMath::Min(Fixed, 1.f);
    else if (!World->IsPaused()) Soak = FMath::Clamp(Soak + (City.Rain > .05f ? DeltaSeconds * City.Rain / 15.f : -DeltaSeconds / 90.f), 0.f, 1.f);
    for (int32 I = 0, Sent = 0; I < Paints.Num() && I < 48 && Sent < 6; ++I)
    {
        Cursor = (Cursor + 1) % Paints.Num();
        if (Paints[Cursor].Shown != Step()) { Send(Paints[Cursor]); ++Sent; }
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
