#include "PalmOursWardrobe.h"
#include "PalmMap.h"
#include "PalmPed.h"
#include "PalmSkin.h"
#include "PalmWeave.h"
#include "PalmController.h"
#include "PalmStrayThread.h"
#include "GulfCharacter.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{

TAutoConsoleVariable<int32> CVarClothes(TEXT("palm.Life.Clothes"), 1,
    TEXT("1 = the people of the street wear the mixed set of the ini (Street=) and more figures are among them (CastMenMore=, CastWomenMore=). 0 = its first set and the shorter list, as before. Read when the map begins and by palm.Map.Ours.Wardrobe.Reload; the start switch -PalmOursWardrobe= has the last word on the set."));

TAutoConsoleVariable<int32> CVarColours(TEXT("palm.Life.Colours"), 1,
    TEXT("1 = who is dressed gets that jacket or shirt of the list whose colour the fewest others in the street wear above the belt: the lists share their colours, and by the name of his figure alone three of them met in the same green. 0 = by his name alone, as before."));

// What one sees of him first: the jacket over the shirt, else the shirt.
bool IsAbove(const FString& Role, bool bJacket)
{
    return bJacket ? Role == TEXT("jacket") || Role == TEXT("outer") || Role == TEXT("leather") : Role == TEXT("shirt") || Role == TEXT("shirtout") || Role == TEXT("top");
}
// Two dyes that nobody tells apart across the street.
bool IsLike(const FColor& A, const FColor& B) { return FMath::Square(int32(A.R) - B.R) + FMath::Square(int32(A.G) - B.G) + FMath::Square(int32(A.B) - B.B) < 45 * 45; }

struct FOurRule
{
    FString Role;
    TArray<TArray<FString>> Alts;
};
struct FOurSet
{
    FString Name, Title;
    bool bSuit = false;
    TMap<FString, TArray<FString>> Roles;
};
struct FOurBook
{
    bool bRead = false;
    FString Path, Wardrobe = TEXT("0"), SuitWord = TEXT("Pants_Classic"), SuitFrom = TEXT("jacket"), SuitTo = TEXT("trousers");
    int32 CastOn = 0, BadColours = 0;
    FString Street;                         // the set of palm.Life.Clothes
    FString Plain;                          // the first set of the ini, which it takes the place of
    TArray<FString> Order, Men, Women, MenMore, WomenMore, PickOrder, Over;
    TArray<FOurSet> Sets;
    TArray<FOurRule> Rules;
    TMap<FString, FString> Fallback, Alone;
    TMap<FString, float> Gain;
    TSet<FString> TintOnly;
    FKey KeyWardrobe = EKeys::Nine, KeyCast = EKeys::Zero;
};
FOurBook GBook;

TArray<FString> Words(const FString& Text, bool bLower = false)
{
    TArray<FString> Out;
    Text.ParseIntoArray(Out, TEXT(","), true);
    for (FString& Word : Out) { Word.TrimStartAndEndInline(); if (bLower) Word.ToLowerInline(); }
    Out.RemoveAll([](const FString& Word) { return Word.IsEmpty(); });
    return Out;
}
void Pairs(const FString& Text, TMap<FString, FString>& Out)
{
    for (const FString& Each : Words(Text, true))
    {
        FString From, To;
        if (Each.Split(TEXT(":"), &From, &To)) Out.Add(From.TrimStartAndEnd(), To.TrimStartAndEnd());
    }
}
bool GoodHex(FString& Hex)
{
    Hex.TrimStartAndEndInline();
    Hex.RemoveFromStart(TEXT("#"));
    if (Hex.Len() != 6) return false;
    for (const TCHAR C : Hex) if (!FChar::IsHexDigit(C)) return false;
    Hex.ToUpperInline();
    return true;
}
void LoadBook(FOurBook& B)
{
    B = FOurBook();
    B.Path = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("DefaultPalmBeachOursPeople.ini"));
    TArray<FString> Lines;
    if (!FFileHelper::LoadFileToStringArray(Lines, *B.Path)) return;
    B.bRead = true;
    FString Section;
    int32 SetAt = INDEX_NONE;
    for (FString Line : Lines)
    {
        Line.TrimStartAndEndInline();
        if (Line.IsEmpty() || Line[0] == TEXT(';') || Line[0] == TEXT('#')) continue;
        if (Line[0] == TEXT('['))
        {
            Section = Line.Mid(1);
            int32 Close = INDEX_NONE;
            if (Section.FindChar(TEXT(']'), Close)) Section.LeftInline(Close);
            Section.TrimStartAndEndInline();
            SetAt = INDEX_NONE;
            if (Section.StartsWith(TEXT("Set."), ESearchCase::IgnoreCase))
            {
                SetAt = B.Sets.AddDefaulted();
                B.Sets[SetAt].Name = Section.Mid(4).TrimStartAndEnd();
                B.Sets[SetAt].Title = B.Sets[SetAt].Name;
            }
            continue;
        }
        FString Key, Value;
        if (!Line.Split(TEXT("="), &Key, &Value)) continue;
        int32 Note = INDEX_NONE;
        if (Value.FindChar(TEXT(';'), Note)) Value.LeftInline(Note);
        Key.TrimStartAndEndInline();
        Value.TrimStartAndEndInline();
        const FString Low = Key.ToLower();
        if (SetAt != INDEX_NONE)
        {
            FOurSet& S = B.Sets[SetAt];
            if (Low == TEXT("title")) S.Title = Value;
            else if (Low == TEXT("suit")) S.bSuit = FCString::Atoi(*Value) != 0;
            else
            {
                TArray<FString>& Colours = S.Roles.FindOrAdd(Low);
                Colours.Reset();
                for (FString Hex : Words(Value)) { if (GoodHex(Hex)) Colours.Add(Hex); else ++B.BadColours; }
            }
        }
        else if (Section.Equals(TEXT("Pieces"), ESearchCase::IgnoreCase))
        {

            FString Role, Rest;
            if (Low != TEXT("rule") || !Value.Split(TEXT(":"), &Role, &Rest)) continue;
            FOurRule& R = B.Rules.AddDefaulted_GetRef();
            R.Role = Role.TrimStartAndEnd().ToLower();
            for (const FString& Alt : Words(Rest))
            {
                TArray<FString> All;
                Alt.ParseIntoArray(All, TEXT("+"), true);
                for (FString& Word : All) Word.TrimStartAndEndInline();
                All.RemoveAll([](const FString& Word) { return Word.IsEmpty(); });
                if (All.Num()) R.Alts.Add(MoveTemp(All));
            }
        }
        else if (Section.Equals(TEXT("PalmOursPeople"), ESearchCase::IgnoreCase))
        {
            if (Low == TEXT("wardrobe")) B.Wardrobe = Value;
            else if (Low == TEXT("cast")) B.CastOn = FCString::Atoi(*Value);
            else if (Low == TEXT("sets")) B.Order = Words(Value);
            else if (Low == TEXT("castmen")) B.Men = Words(Value);
            else if (Low == TEXT("castwomen")) B.Women = Words(Value);
            else if (Low == TEXT("castmenmore")) B.MenMore = Words(Value);
            else if (Low == TEXT("castwomenmore")) B.WomenMore = Words(Value);
            else if (Low == TEXT("street")) B.Street = Value;
            else if (Low == TEXT("pickorder")) B.PickOrder = Words(Value, true);
            else if (Low == TEXT("over")) B.Over = Words(Value, true);
            else if (Low == TEXT("tintonly")) { for (const FString& Role : Words(Value, true)) B.TintOnly.Add(Role); }
            else if (Low == TEXT("fallback")) Pairs(Value, B.Fallback);
            else if (Low == TEXT("alone")) Pairs(Value, B.Alone);
            else if (Low == TEXT("gain"))
            {
                TMap<FString, FString> Each;
                Pairs(Value, Each);
                for (const TPair<FString, FString>& One : Each) B.Gain.Add(One.Key, FMath::Clamp(FCString::Atof(*One.Value), 0.f, 64.f));
            }
            else if (Low == TEXT("suitword")) B.SuitWord = Value;
            else if (Low == TEXT("suitfrom")) B.SuitFrom = Value.ToLower();
            else if (Low == TEXT("suitto")) B.SuitTo = Value.ToLower();
            else if (Low == TEXT("keywardrobe")) { const FKey Named(*Value); if (Named.IsValid()) B.KeyWardrobe = Named; }
            else if (Low == TEXT("keycast")) { const FKey Named(*Value); if (Named.IsValid()) B.KeyCast = Named; }
        }
    }
    if (B.Order.IsEmpty()) for (const FOurSet& S : B.Sets) B.Order.Add(S.Name);
}

const FOurSet* FindSet(const FOurBook& B, const FString& Name)
{
    for (const FOurSet& S : B.Sets) if (S.Name.Equals(Name, ESearchCase::IgnoreCase)) return &S;
    return nullptr;
}

FString RoleOf(const FOurBook& B, const FString& Text)
{
    for (const FOurRule& R : B.Rules)
        for (const TArray<FString>& Alt : R.Alts)
        {
            bool bAll = true;
            for (const FString& Word : Alt) if (!Text.Contains(Word, ESearchCase::IgnoreCase)) { bAll = false; break; }
            if (bAll) return R.Role;
        }
    return FString();
}

const TArray<FString>* ListOf(const FOurBook& B, const FOurSet& S, FString Role)
{
    for (int32 Hop = 0; Hop < 4; ++Hop)
    {
        if (const TArray<FString>* Have = S.Roles.Find(Role)) return Have;
        const FString* Next = B.Fallback.Find(Role);
        if (!Next) return nullptr;
        Role = *Next;
    }
    return nullptr;
}

FString ShortName(const FString& Mesh)
{
    const int32 At = Mesh.Find(TEXT("Preset_"), ESearchCase::IgnoreCase);
    return At == INDEX_NONE ? Mesh : Mesh.Mid(At + 7);
}

FString RuTitle(const FString& Name)
{
    if (Name == TEXT("0")) return TEXT("as is");
    if (Name.Equals(TEXT("S60"), ESearchCase::IgnoreCase)) return TEXT("60s");
    if (Name.Equals(TEXT("Pastel"), ESearchCase::IgnoreCase)) return TEXT("Pastel");
    if (Name.Equals(TEXT("Cuba"), ESearchCase::IgnoreCase)) return TEXT("Cuba");
    if (Name.Equals(TEXT("Street"), ESearchCase::IgnoreCase)) return TEXT("Street");
    const FOurSet* S = FindSet(GBook, Name);
    return S ? S->Title : Name;
}
FString SetNames(const FOurBook& B)
{
    FString Out = TEXT("0");
    for (const FString& Name : B.Order) if (FindSet(B, Name)) Out += TEXT(",") + Name;
    return Out;
}
const FName OutfitName(TEXT("ResidentOutfit")), HeroOutfitName(TEXT("Outfit")), TintName(TEXT("Tint")), ColorMapName(TEXT("ColorMap"));
}

bool UPalmOursWardrobe::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmOursWardrobe::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmOursWardrobe, STATGROUP_Tickables);
}

UPalmOursWardrobe* UPalmOursWardrobe::Of(const UWorld* World)
{
    UPalmOursWardrobe* Found = World ? World->GetSubsystem<UPalmOursWardrobe>() : nullptr;
    return Found && Found->bOn ? Found : nullptr;
}

void UPalmOursWardrobe::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    int32 Switch = 1;
    FParse::Value(FCommandLine::Get(), TEXT("-PalmOursPeople="), Switch);
    if (!PalmMap::Of(&InWorld).bOursPeople || !Switch) return;
    bOn = true;
    bWoven = PalmWeave::IsOn();
    bSpread = CVarColours.GetValueOnGameThread() != 0;
    White = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
    ReadBook(TEXT("start"));

    FString First = GBook.Wardrobe;
    const TCHAR* From = GBook.bRead ? TEXT("ini") : TEXT("no ini");
    FString Asked;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmOursWardrobe="), Asked, false) && !Asked.IsEmpty() &&
        (GBook.Wardrobe == GBook.Plain || !Asked.Equals(GBook.Plain, ESearchCase::IgnoreCase)))        // the release asks for the ini's first set at every start: that is no wish of the player's
    {
        First = Asked;
        From = TEXT("start switch");
    }
    const FOurSet* Found = FindSet(GBook, First);
    Set = Found ? Found->Name : FString(TEXT("0"));
    int32 CastFirst = GBook.CastOn;
    FParse::Value(FCommandLine::Get(), TEXT("-PalmOursCast="), CastFirst);
    bCast = CastFirst != 0 && (CastMen.Num() || CastWomen.Num());
    SpawnHandle = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &UPalmOursWardrobe::OnActorSpawned));
    for (TActorIterator<APalmPed> It(&InWorld); It; ++It) Fresh.Add(*It);
    if (bCast) AskCast();
    UE_LOG(LogTemp, Display, TEXT("PALM_OURSW begin map=%s set=%s cast=%d from=%s ini=%s sets=%s rules=%d cast_figures=%d+%d names_not_in_the_roster=%d bad_colours=%d keys=%s,%s white=%d (dynamic instances and the roster's own meshes in memory: nothing saved, no light made)"),
        *InWorld.GetMapName(), *Set, bCast ? 1 : 0, From, GBook.bRead ? TEXT("file") : TEXT("MISSING: everybody stays as the roster made him"), *SetNames(GBook), GBook.Rules.Num(),
        CastMen.Num(), CastWomen.Num(), CastMissed, GBook.BadColours, *GBook.KeyWardrobe.ToString(), *GBook.KeyCast.ToString(), White ? 1 : 0);
    if (!Found && First != TEXT("0"))
        UE_LOG(LogTemp, Warning, TEXT("PALM_OURSW begin: the set %s (%s) is no set of the ini (%s): as the roster made them"), *First, From, *SetNames(GBook));
}

void UPalmOursWardrobe::Deinitialize()
{
    if (UWorld* World = GetWorld()) if (SpawnHandle.IsValid()) World->RemoveOnActorSpawnedHandler(SpawnHandle);
    SpawnHandle.Reset();
    Loads.Reset();
    Walkers.Reset();
    Fresh.Reset();
    bOn = false;
    Super::Deinitialize();
}

void UPalmOursWardrobe::ReadBook(const TCHAR* Why)
{
    LoadBook(GBook);
    GBook.Plain = GBook.Wardrobe;
    if (CVarClothes.GetValueOnGameThread())
    {
        GBook.Men.Append(GBook.MenMore);
        GBook.Women.Append(GBook.WomenMore);
        if (FindSet(GBook, GBook.Street)) GBook.Wardrobe = GBook.Street;
    }
    CastMen.Reset();
    CastWomen.Reset();
    CastMissed = 0;
    const AGulfCharacter* Roster = GetDefault<AGulfCharacter>();
    auto Resolve = [this, Roster](const TArray<FString>& Names, TArray<FSoftObjectPath>& Out)
    {
        for (const FString& Name : Names)
        {
            const FString Tail = TEXT("_") + Name;
            bool bFound = false;
            for (int32 J = 0; J < Roster->GetPresetCount() && !bFound; ++J)
            {
                const FGulfPreset* Look = Roster->GetConfiguredPreset(J);
                if (Look && !Look->Asset.IsNull() && Look->Asset.GetAssetName().EndsWith(Tail, ESearchCase::IgnoreCase))
                {
                    Out.AddUnique(Look->Asset.ToSoftObjectPath());
                    bFound = true;
                }
            }
            if (!bFound) ++CastMissed;
        }
    };
    Resolve(GBook.Men, CastMen);
    Resolve(GBook.Women, CastWomen);
}

void UPalmOursWardrobe::AskCast()
{
    AskedAt = FPlatformTime::Seconds();
    CastInMemoryMs = -1.;
    for (const TArray<FSoftObjectPath>* List : { &CastMen, &CastWomen })
        for (const FSoftObjectPath& Path : *List)
        {
            TSharedPtr<FStreamableHandle>& Load = Loads.FindOrAdd(Path);
            if (!Load.IsValid()) Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path);
        }
}

void UPalmOursWardrobe::OnActorSpawned(AActor* Actor)
{
    if (APalmPed* Ped = Cast<APalmPed>(Actor)) Fresh.Add(Ped);
}

FSoftObjectPath UPalmOursWardrobe::HeroFigure() const
{
    const UWorld* World = GetWorld();
    const APalmController* PC = World ? Cast<APalmController>(World->GetFirstPlayerController()) : nullptr;
    const AGulfCharacter* Hero = PC ? PC->GetHero() : nullptr;
    if (!Hero) return FSoftObjectPath();
    TInlineComponentArray<USkeletalMeshComponent*> Bodies(Hero);
    for (const USkeletalMeshComponent* Body : Bodies)
        if (Body && Body->GetFName() == HeroOutfitName && Body->GetSkeletalMeshAsset()) return FSoftObjectPath(Body->GetSkeletalMeshAsset());
    return FSoftObjectPath();
}

FSoftObjectPath UPalmOursWardrobe::Wanted(const FWalker& W) const
{
    if (!bCast || W.bPolice) return W.Own;
    const TArray<FSoftObjectPath>& List = W.bFemale ? CastWomen : CastMen;
    const int32 N = List.Num();
    if (!N) return W.Own;
    const int32 At = W.CastSlot % N;
    if (N < 2 || List[At] != HeroShows) return List[At];
    int32 Earlier = 0;
    for (const FWalker& Other : Walkers)
    {
        if (Other.Order >= W.Order) break;
        if (!Other.bPolice && Other.bFemale == W.bFemale && Other.CastSlot % N == At) ++Earlier;
    }
    int32 Back = N - 1 - Earlier % (N - 1);
    if (Back <= At) --Back;
    return List[Back];
}

void UPalmOursWardrobe::Twins()
{
    TMap<FSoftObjectPath, int32> Seen;
    for (FWalker& W : Walkers)
    {
        if (W.bPolice) { W.Twin = 0; continue; }
        W.Twin = Seen.FindOrAdd(Wanted(W))++;
    }
}

bool UPalmOursWardrobe::Adopt(APalmPed* Ped, bool bHidden)
{
    USkeletalMeshComponent* Outfit = nullptr;
    TInlineComponentArray<USkeletalMeshComponent*> Parts(Ped);
    for (USkeletalMeshComponent* Part : Parts)
        if (Part && Part != Ped->GetMesh() && Part->GetFName() == OutfitName) Outfit = Part;
    if (!Outfit || !Outfit->GetSkeletalMeshAsset()) return false;
    FWalker& W = Walkers.AddDefaulted_GetRef();
    W.Ped = Ped;
    W.Outfit = Outfit;
    W.Own = FSoftObjectPath(Outfit->GetSkeletalMeshAsset());
    W.Figure = ShortName(W.Own.GetAssetName());
    W.Order = Walkers.Num() - 1;
    W.bPolice = Ped->IsOfficer();
    W.bFemale = W.Own.GetLongPackageName().Contains(TEXT("/Female/"));
    if (!W.bPolice) W.CastSlot = W.bFemale ? Women++ : Men++;
    ++(bHidden ? MadeHidden : MadeSeen);
    LastMadeAt = GetWorld()->GetTimeSeconds();
    bSettledSaid = false;
    if (!W.bPolice)
    {
        const FSoftObjectPath Mine = Wanted(W);
        for (int32 I = 0; I + 1 < Walkers.Num(); ++I)
            if (!Walkers[I].bPolice && Wanted(Walkers[I]) == Mine) ++W.Twin;
    }
    if (!Bring(W, bHidden, false)) ++Pending;
    return true;
}

bool UPalmOursWardrobe::Bring(FWalker& W, bool bMayWait, bool bAgain)
{
    APalmPed* Ped = W.Ped.Get();
    USkeletalMeshComponent* Outfit = W.Outfit.Get();
    W.bLate = false;
    if (!Ped || !Outfit) return true;
    const FSoftObjectPath Path = Wanted(W);
    bool bSwapped = false;
    if (FSoftObjectPath(Outfit->GetSkeletalMeshAsset()) != Path)
    {
        USkeletalMesh* Mesh = nullptr;
        TSharedPtr<FStreamableHandle>* Have = Loads.Find(Path);
        if (!Have || !Have->IsValid() || (*Have)->HasLoadCompleted()) Mesh = Cast<USkeletalMesh>(Path.ResolveObject());
        if (!Mesh)
        {
            TSharedPtr<FStreamableHandle>& Load = Loads.FindOrAdd(Path);
            if (!Load.IsValid()) Load = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path);

            if (Load.IsValid() && bMayWait && !Load->HasLoadCompleted()) { Load->WaitUntilComplete(); ++Waited; }
            if (!Load.IsValid() || Load->HasLoadCompleted()) Mesh = Cast<USkeletalMesh>(Path.ResolveObject());
        }
        if (!Mesh) { W.bLate = true; return false; }
        Undress(W);
        PalmStrayThread::Tie(*Mesh);
        Outfit->SetSkeletalMeshAsset(Mesh);
        Outfit->SetLeaderPoseComponent(Ped->GetMesh(), true);
        W.Figure = ShortName(Mesh->GetName());
        ++Swaps;
        if (!bMayWait) ++LateSwaps;
        bSwapped = true;
    }
    const FString Want = W.bPolice || Set == TEXT("0") ? FString() : Set;
    if (bSwapped || bAgain || W.Dressed != Want)
    {
        Undress(W);
        if (!Want.IsEmpty()) Dress(W);
        W.Dressed = Want;
        UPalmSkin::Fit(Outfit);
    }
    return true;
}

int32 UPalmOursWardrobe::BringAll(bool bMayWait, bool bAgain)
{
    int32 There = 0;
    Pending = 0;
    for (FWalker& W : Walkers)
    {
        if (!W.Ped.IsValid()) continue;
        ++There;
        if (!Bring(W, bMayWait, bAgain)) ++Pending;
    }
    return There;
}

void UPalmOursWardrobe::Undress(FWalker& W)
{
    UPalmSkin::Strip(W.Outfit.Get());       // it hangs over the clothes
    if (USkeletalMeshComponent* Outfit = W.Outfit.Get())
        for (const FPiece& Piece : W.Pieces)
            if (UMaterialInstanceDynamic* Ours = Piece.Ours.Get())
                if (Outfit->GetMaterial(Piece.Slot) == Ours) Outfit->SetMaterial(Piece.Slot, Piece.Was.Get());
    W.Pieces.Reset();
    W.Dressed.Reset();
}

void UPalmOursWardrobe::Dress(FWalker& W)
{
    USkeletalMeshComponent* Outfit = W.Outfit.Get();
    const FOurSet* Colours = FindSet(GBook, Set);
    const USkeletalMesh* Mesh = Outfit ? Outfit->GetSkeletalMeshAsset() : nullptr;
    if (!Outfit || !Colours || !Mesh) return;
    const TArray<FSkeletalMaterial>& Slots = Mesh->GetMaterials();
    struct FFound { int32 Slot; FString Role, Text; UMaterialInterface* Material; };
    TArray<FFound, TInlineAllocator<24>> Found;
    for (int32 Slot = 0; Slot < Outfit->GetNumMaterials(); ++Slot)
    {
        UMaterialInterface* Material = Outfit->GetMaterial(Slot);
        if (!Material) continue;
        FString Text = (Slots.IsValidIndex(Slot) ? Slots[Slot].MaterialSlotName.ToString() : FString()) + TEXT("|") + Material->GetName();
        FString Role = RoleOf(GBook, Text);
        if (Role.IsEmpty() || Role == TEXT("keep")) continue;
        Found.Add({ Slot, MoveTemp(Role), MoveTemp(Text), Material });
    }

    bool bOver = false;
    for (const FFound& Each : Found) bOver = bOver || GBook.Over.Contains(Each.Role);
    if (!bOver) for (FFound& Each : Found) if (const FString* Other = GBook.Alone.Find(Each.Role)) Each.Role = *Other;

    const FString Figure = W.Figure.ToLower();
    TMap<FString, FString> Chosen;
    TArray<FString> Used;
    TArray<FColor, TInlineAllocator<64>> Worn;
    if (CVarColours.GetValueOnGameThread() != 0)
        for (const FWalker& Other : Walkers)
        {
            const FPiece* Shows = &Other == &W || !Other.Ped.IsValid() ? nullptr : Other.Pieces.FindByPredicate([](const FPiece& Each) { return IsAbove(Each.Role, true); });
            if (!Shows && &Other != &W && Other.Ped.IsValid()) Shows = Other.Pieces.FindByPredicate([](const FPiece& Each) { return IsAbove(Each.Role, false); });
            if (Shows && Shows->Hex.Len() == 6) Worn.Add(FColor::FromHex(Shows->Hex));
        }
    auto Pick = [&W, &Figure, &Chosen, &Used, &Worn, Colours](const FString& Role) -> FString
    {
        if (const FString* Have = Chosen.Find(Role)) return *Have;
        const TArray<FString>* List = Colours->Roles.Find(Figure + TEXT(".") + Role);
        if (!List) List = ListOf(GBook, *Colours, Role);
        FString Hex;
        if (List && List->Num())
        {
            const int32 N = List->Num();
            const int32 At = int32((FCrc::StrCrc32(*(Figure + TEXT("/") + Role)) + uint32(W.Twin) * 3u) % uint32(N));
            if (Worn.Num() && (IsAbove(Role, true) || IsAbove(Role, false)))
            {
                int32 Fewest = MAX_int32;
                for (int32 Try = 0; Try < N; ++Try)
                {
                    const FString& Its = (*List)[(At + Try) % N];
                    if (Used.Contains(Its)) continue;
                    const FColor Dye = FColor::FromHex(Its);
                    int32 Have = 0;
                    for (const FColor& Each : Worn) Have += IsLike(Dye, Each);
                    if (Have < Fewest) { Fewest = Have; Hex = Its; }
                }
            }
            for (int32 Try = 0; Try < N && Hex.IsEmpty(); ++Try)
                if (!Used.Contains((*List)[(At + Try) % N])) Hex = (*List)[(At + Try) % N];
            if (Hex.IsEmpty()) Hex = (*List)[At];
            Used.Add(Hex);
        }
        Chosen.Add(Role, Hex);
        return Hex;
    };
    for (const FString& Role : GBook.PickOrder)
        for (const FFound& Each : Found) if (Each.Role == Role) { Pick(Role); break; }
    const bool bSuit = Colours->bSuit && Found.ContainsByPredicate([](const FFound& Each) { return Each.Role == GBook.SuitFrom; });
    for (const FFound& Each : Found)
    {
        FString Hex = Pick(Each.Role);
        if (bSuit && Each.Role == GBook.SuitTo && Each.Text.Contains(GBook.SuitWord, ESearchCase::IgnoreCase))
        {
            const FString Jacket = Pick(GBook.SuitFrom);
            if (!Jacket.IsEmpty()) Hex = Jacket;
        }
        if (Hex.IsEmpty())
        {
            // A shirt whose print is left to it. Several figures came with the same one, so each of them has it in his own colours, and his twins in others, for nobody meets
            // his own shirt at the next table.
            const FString Mine = Figure + TEXT(".") + Each.Role;
            const TArray<FString>* const Own = Colours->Roles.Find(Mine);
            FLinearColor Its;
            if (!Own || Own->Num() || !PalmWeave::IsOn() || !Each.Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TintName), Its)) continue;
            int32 Rank = W.Twin * 4;
            for (const TPair<FString, TArray<FString>>& One : Colours->Roles)
                if (One.Value.IsEmpty() && One.Key.EndsWith(TEXT(".") + Each.Role) && One.Key < Mine) ++Rank;
            static const FLinearColor Ways[] = { FLinearColor::White, FLinearColor(1.30f, 1.40f, 2.10f), FLinearColor(.45f, .92f, 2.40f), FLinearColor(1.32f, 1.06f, .42f),
                FLinearColor(.55f, 1.28f, .95f), FLinearColor(1.15f, .55f, 1.45f) };
            const int32 Which = Rank % int32(UE_ARRAY_COUNT(Ways));
            if (Which == 0) continue;
            UMaterialInterface* const Before = Outfit->OverrideMaterials.IsValidIndex(Each.Slot) ? Outfit->OverrideMaterials[Each.Slot].Get() : nullptr;
            UMaterialInstanceDynamic* const Other = UMaterialInstanceDynamic::Create(Each.Material, Outfit);
            if (!Other) continue;
            Other->SetVectorParameterValue(TintName, Its * Ways[Which]);
            Outfit->SetMaterial(Each.Slot, Other);
            FPiece& Piece = W.Pieces.AddDefaulted_GetRef();
            Piece.Slot = Each.Slot;
            Piece.Was = Before;
            Piece.Ours = Other;
            Piece.Role = Each.Role;
            Piece.Hex = FString::Printf(TEXT("print%d"), Which);
            continue;
        }
        FLinearColor Old;
        if (!Each.Material->GetVectorParameterValue(FHashedMaterialParameterInfo(TintName), Old)) { ++NoTint; continue; }
        UMaterialInterface* Was = Outfit->OverrideMaterials.IsValidIndex(Each.Slot) ? Outfit->OverrideMaterials[Each.Slot].Get() : nullptr;
        UMaterialInstanceDynamic* Ours = UMaterialInstanceDynamic::Create(Each.Material, Outfit);
        if (!Ours) continue;
        FLinearColor Colour = FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
        const bool bTintOnly = GBook.TintOnly.Contains(Each.Role);
        if (bTintOnly || !PalmWeave::Dye(*Ours, Colour))
        {
            if (White && !bTintOnly) Ours->SetTextureParameterValue(ColorMapName, White);
            if (const float* Times = GBook.Gain.Find(Each.Role)) { Colour.R *= *Times; Colour.G *= *Times; Colour.B *= *Times; }
            Ours->SetVectorParameterValue(TintName, Colour);
        }
        Outfit->SetMaterial(Each.Slot, Ours);
        FPiece& Piece = W.Pieces.AddDefaulted_GetRef();
        Piece.Slot = Each.Slot;
        Piece.Was = Was;
        Piece.Ours = Ours;
        Piece.Role = Each.Role;
        Piece.Hex = Hex;
    }
}

uint32 UPalmOursWardrobe::Signature() const
{
    uint32 Sum = 0;
    for (const FWalker& W : Walkers)
    {
        FString Row = FString::Printf(TEXT("%d:%s:%d:%d"), W.Order, *W.Figure, W.Twin, W.bPolice ? 1 : 0);
        for (const FPiece& Piece : W.Pieces) Row += FString::Printf(TEXT(":%d=%s=%s"), Piece.Slot, *Piece.Role, *Piece.Hex);
        Sum = FCrc::StrCrc32(*Row, Sum);
    }
    return Sum;
}

FString UPalmOursWardrobe::Title() const
{
    return RuTitle(Set);
}

void UPalmOursWardrobe::Say(const FString& Text) const
{
    const UWorld* World = GetWorld();
    const APalmController* PC = World ? Cast<APalmController>(World->GetFirstPlayerController()) : nullptr;
    if (AGulfCharacter* Hero = PC ? PC->GetHero() : nullptr) Hero->Feedback(Text, 2.f);
}

bool UPalmOursWardrobe::SetWardrobe(const FString& Name, const TCHAR* Why, bool bSay)
{
    FString Next = TEXT("0");
    if (Name != TEXT("0"))
    {
        const FOurSet* Found = FindSet(GBook, Name);
        if (!Found)
        {
            UE_LOG(LogTemp, Warning, TEXT("PALM_OURSW set: %s is no set of the ini (%s): nothing done (%s)"), *Name, *SetNames(GBook), *Status());
            return false;
        }
        Next = Found->Name;
    }
    const double Began = FPlatformTime::Seconds();
    Set = Next;
    const int32 There = BringAll(false, false);
    int32 Pieces = 0;
    for (const FWalker& W : Walkers) Pieces += W.Pieces.Num();
    const double Ms = (FPlatformTime::Seconds() - Began) * 1000.;
    WorstMs = FMath::Max(WorstMs, Ms);
    UE_LOG(LogTemp, Display, TEXT("PALM_OURSW set name=%s why=%s walkers=%d pieces=%d waiting=%d ms=%.2f sig=%08X"), *Set, Why, There, Pieces, Pending, Ms, Signature());
    if (bSay) Say(TEXT("Wardrobe: ") + RuTitle(Set));
    return true;
}

void UPalmOursWardrobe::StepWardrobe(const TCHAR* Why)
{
    TArray<FString> Steps;
    Steps.Add(TEXT("0"));
    for (const FString& Name : GBook.Order) if (FindSet(GBook, Name)) Steps.Add(Name);
    const int32 At = Steps.IndexOfByPredicate([this](const FString& Name) { return Name.Equals(Set, ESearchCase::IgnoreCase); });
    SetWardrobe(Steps[(FMath::Max(At, 0) + 1) % Steps.Num()], Why, true);
}

void UPalmOursWardrobe::SetCast(bool bWanted, const TCHAR* Why, bool bSay)
{
    const double Began = FPlatformTime::Seconds();
    const int32 Before = Swaps;
    bCast = bWanted && (CastMen.Num() || CastWomen.Num());
    if (bCast) AskCast();
    const FSoftObjectPath Hero = HeroFigure();
    if (Hero.IsValid()) HeroShows = Hero;
    Twins();
    const int32 There = BringAll(UPalmMapStage::Cover(GetWorld()) > .5f, false);
    const double Ms = (FPlatformTime::Seconds() - Began) * 1000.;
    WorstMs = FMath::Max(WorstMs, Ms);
    UE_LOG(LogTemp, Display, TEXT("PALM_OURSW cast=%d why=%s walkers=%d figures_changed_now=%d waiting_for_their_figure=%d ms=%.2f sig=%08X"),
        bCast ? 1 : 0, Why, There, Swaps - Before, Pending, Ms, Signature());
    if (bSay) Say(bCast ? TEXT("Cast: period") : TEXT("Cast: everyone"));
}

void UPalmOursWardrobe::Reload(const TCHAR* Why)
{
    const double Began = FPlatformTime::Seconds();
    ReadBook(Why);
    const FOurSet* Found = FindSet(GBook, Set);
    if (!Found) Set = TEXT("0");
    bCast = bCast && (CastMen.Num() || CastWomen.Num());
    if (bCast) AskCast();
    Twins();
    const int32 There = BringAll(false, true);
    UE_LOG(LogTemp, Display, TEXT("PALM_OURSW reload why=%s ini=%s sets=%s rules=%d cast_figures=%d+%d names_not_in_the_roster=%d bad_colours=%d walkers=%d ms=%.2f (%s)"),
        Why, GBook.bRead ? TEXT("file") : TEXT("MISSING"), *SetNames(GBook), GBook.Rules.Num(), CastMen.Num(), CastWomen.Num(), CastMissed, GBook.BadColours, There,
        (FPlatformTime::Seconds() - Began) * 1000., *Status());
}

FString UPalmOursWardrobe::Status() const
{
    int32 There = 0, Police = 0, Dressed = 0, Pieces = 0, Showing = 0;
    for (const FWalker& W : Walkers)
    {
        if (!W.Ped.IsValid()) continue;
        ++There;
        if (W.bPolice) ++Police;
        if (W.Pieces.Num()) ++Dressed;
        Pieces += W.Pieces.Num();
        if (W.Outfit.IsValid() && FSoftObjectPath(W.Outfit->GetSkeletalMeshAsset()) != W.Own) ++Showing;
    }
    return FString::Printf(TEXT("set=%s cast=%d walkers=%d police_left_alone=%d dressed=%d pieces=%d show_a_cast_figure=%d waiting_for_their_figure=%d no_tint=%d figures_changed=%d of_them_after_the_black=%d waited_for_disk=%d made_under_black=%d made_in_sight=%d ms_under_black=%.2f ms_after=%.2f worst_frame_ms_after=%.2f cast_in_memory_ms=%.0f sig=%08X"),
        *Set, bCast ? 1 : 0, There, Police, Dressed, Pieces, Showing, Pending, NoTint, Swaps, LateSwaps, Waited, MadeHidden, MadeSeen, MsHidden, MsSeen, WorstMs, CastInMemoryMs, Signature());
}

void UPalmOursWardrobe::Census() const
{
    for (const FWalker& W : Walkers)
    {
        FString Row;
        for (const FPiece& Piece : W.Pieces) Row += FString::Printf(TEXT(" %d:%s=%s"), Piece.Slot, *Piece.Role, *Piece.Hex);
        UE_LOG(LogTemp, Display, TEXT("PALM_OURSW row walker=%d there=%d police=%d sex=%s own=%s shows=%s wearer=%d set=%s pieces:%s"),
            W.Order, W.Ped.IsValid() ? 1 : 0, W.bPolice ? 1 : 0, W.bFemale ? TEXT("f") : TEXT("m"), *ShortName(W.Own.GetAssetName()), *W.Figure, W.Twin,
            W.Dressed.IsEmpty() ? TEXT("0") : *W.Dressed, Row.IsEmpty() ? TEXT(" none") : *Row);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_OURSW census %s"), *Status());
}

void UPalmOursWardrobe::Tick(float DeltaTime)
{
    UWorld* World = GetWorld();
    if (!World || !bOn) return;
    ++Ticks;
    const double Began = FPlatformTime::Seconds();
    const bool bHeld = UPalmMapStage::Cover(World) > .5f;
    bWasHeld = bWasHeld || bHeld;
    bool bWorked = false;

    if (!bHeld)
        if (APalmController* PC = Cast<APalmController>(World->GetFirstPlayerController()))
            if (PC->GetScreen() == EPalmScreen::Playing)
            {
                if (PC->WasInputKeyJustPressed(GBook.KeyWardrobe)) { StepWardrobe(TEXT("key")); bWorked = true; }
                if (PC->WasInputKeyJustPressed(GBook.KeyCast)) { SetCast(!bCast, TEXT("key"), true); bWorked = true; }
            }

    if (bWoven != PalmWeave::IsOn() || bSpread != (CVarColours.GetValueOnGameThread() != 0))
    {
        bWoven = PalmWeave::IsOn();
        bSpread = CVarColours.GetValueOnGameThread() != 0;
        BringAll(false, true);
        bWorked = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_OURSW everybody was dyed anew: %s"), *PalmWeave::Tally());
    }

    if (bCast && (Fresh.Num() || Ticks % 15 == 0))
    {
        const FSoftObjectPath Hero = HeroFigure();
        if (Hero.IsValid() && Hero != HeroShows)
        {
            const bool bFirst = !HeroShows.IsValid();
            HeroShows = Hero;
            if (!bFirst || Walkers.Num())
            {
                Twins();
                BringAll(bHeld, true);
                bWorked = true;
                UE_LOG(LogTemp, Display, TEXT("PALM_OURSW the player wears %s now: nobody of the cast shows it (%s)"), *ShortName(Hero.GetAssetName()), *Status());
            }
        }
    }

    for (int32 I = 0; I < Fresh.Num(); ++I)
    {
        APalmPed* Ped = Fresh[I].Get();
        if (!Ped || Adopt(Ped, bHeld)) { Fresh.RemoveAt(I--); bWorked = bWorked || Ped != nullptr; }
    }

    FreshTicks = Fresh.Num() ? FreshTicks + 1 : 0;
    if (FreshTicks > 600)
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_OURSW %d walkers never got an outfit: let go"), Fresh.Num());
        Fresh.Reset();
        FreshTicks = 0;
    }

    if (Pending > 0)
    {
        int32 Left = 0;
        for (FWalker& W : Walkers) if (W.bLate && !Bring(W, bHeld, false)) ++Left;
        Pending = Left;
        bWorked = true;
    }
    if (bCast && CastInMemoryMs < 0.)
    {
        bool bAll = true;
        for (const TPair<FSoftObjectPath, TSharedPtr<FStreamableHandle>>& Load : Loads) bAll = bAll && (!Load.Value.IsValid() || Load.Value->HasLoadCompleted());
        if (bAll) CastInMemoryMs = (FPlatformTime::Seconds() - AskedAt) * 1000.;
    }
    if (!bCast && !Pending && Loads.Num()) Loads.Reset();

    if (bWorked)
    {
        const double Ms = (FPlatformTime::Seconds() - Began) * 1000.;
        (bHeld ? MsHidden : MsSeen) += Ms;
        if (!bHeld) WorstMs = FMath::Max(WorstMs, Ms);
    }

    if (!bStartSaid && ((bWasHeld && !bHeld) || World->GetTimeSeconds() > 30.f))
    {
        bStartSaid = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_OURSW start (the picture is freed) %s"), *Status());
    }
    if (!bSettledSaid && bStartSaid && Walkers.Num() && !Fresh.Num() && !Pending && World->GetTimeSeconds() - LastMadeAt > 4.)
    {
        bSettledSaid = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_OURSW settled (nobody was made for 4 s) %s"), *Status());
    }
}

namespace
{
UPalmOursWardrobe* WardrobeOf(UWorld* World, const TCHAR* What)
{
    if (UPalmOursWardrobe* Found = UPalmOursWardrobe::Of(World)) return Found;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURSW %s: this map has no wardrobe of ours: nothing done"), What);
    return nullptr;
}

FAutoConsoleCommandWithWorldAndArgs CmdOursWardrobe(TEXT("palm.Map.Ours.Wardrobe"),
    TEXT("palm.Map.Ours.Wardrobe <0|S60|Pastel|Cuba>: the walkers' colours by one set of Config/DefaultPalmBeachOursPeople.ini (any [Set.<name>] of it), at once in the running game; 0 = as the roster made them. No argument: one status line."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmOursWardrobe* W = WardrobeOf(World, TEXT("wardrobe"));
        if (!W) return;
        if (Args.Num() < 1) { UE_LOG(LogTemp, Display, TEXT("PALM_OURSW status %s"), *W->Status()); return; }
        W->SetWardrobe(Args[0], TEXT("console"), true);
    }));

FAutoConsoleCommandWithWorldAndArgs CmdOursWardrobeNext(TEXT("palm.Map.Ours.Wardrobe.Next"),
    TEXT("palm.Map.Ours.Wardrobe.Next: the next set, as the 9 key steps (as they are > the ini's sets in their order > as they are)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (UPalmOursWardrobe* W = WardrobeOf(World, TEXT("next"))) W->StepWardrobe(TEXT("console"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdOursCast(TEXT("palm.Map.Ours.Cast"),
    TEXT("palm.Map.Ours.Cast <0|1>: every walker shows his own figure (0) or a figure of the ini's period list (1; police never), at once in the running game. No argument: one status line."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmOursWardrobe* W = WardrobeOf(World, TEXT("cast"));
        if (!W) return;
        if (Args.Num() < 1) { UE_LOG(LogTemp, Display, TEXT("PALM_OURSW status %s"), *W->Status()); return; }
        W->SetCast(FCString::Atoi(*Args[0]) != 0, TEXT("console"), true);
    }));

FAutoConsoleCommandWithWorldAndArgs CmdOursReload(TEXT("palm.Map.Ours.Wardrobe.Reload"),
    TEXT("palm.Map.Ours.Wardrobe.Reload: reads Config/DefaultPalmBeachOursPeople.ini again and dresses everybody again (a colour, a rule or a list changed on the box needs no build)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (UPalmOursWardrobe* W = WardrobeOf(World, TEXT("reload"))) W->Reload(TEXT("console"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdOursStatus(TEXT("palm.Map.Ours.Wardrobe.Status"), TEXT("palm.Map.Ours.Wardrobe.Status: one line of the wardrobe's and the cast's state."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (UPalmOursWardrobe* W = WardrobeOf(World, TEXT("status"))) UE_LOG(LogTemp, Display, TEXT("PALM_OURSW status %s"), *W->Status());
    }));

FAutoConsoleCommandWithWorldAndArgs CmdOursCensus(TEXT("palm.Map.Ours.Wardrobe.Census"), TEXT("palm.Map.Ours.Wardrobe.Census: one log line a walker (his own figure, the figure he shows, every coloured piece), for tests."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (UPalmOursWardrobe* W = WardrobeOf(World, TEXT("census"))) W->Census();
    }));
}
