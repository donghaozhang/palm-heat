#include "PalmOursHero.h"
#include "GulfCharacter.h"
#include "PalmController.h"
#include "PalmMap.h"
#include "PalmPed.h"
#include "PalmSkin.h"
#include "PalmVehicle.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/UnrealType.h"

namespace
{
struct FOursFigure
{
    FString Word;
    FString Mesh;
    int32 Row = INDEX_NONE;
};
struct FOursHeroIni
{
    bool bFromFile = false, bEnabled = true, bPreload = true, bRider = true;
    float Seconds = 2.f, Still = 1.f;
    FString KeyName = TEXT("Hyphen"), Start = TEXT("0");
    TArray<FOursFigure> Figures;
};
FOursHeroIni GOurs;

const TCHAR* GOursBuiltIn =
    TEXT("[PalmOursHero]\nEnabled=1\nKey=Hyphen\nStart=0\nPreload=1\nRider=1\nSeconds=2.0\nStill=1.0\n")
    TEXT("Figure=20\nFigure=36\nFigure=33\nFigure=35\nFigure=3\nFigure=5\nFigure=16\n");

bool AllDigits(const FString& Text)
{
    if (Text.IsEmpty()) return false;
    for (const TCHAR C : Text) if (!FChar::IsDigit(C)) return false;
    return true;
}

FString MeshOf(const FString& In)
{
    const FString Word = In.TrimStartAndEnd();
    if (Word.IsEmpty()) return FString();
    if (AllDigits(Word)) return FString::Printf(TEXT("SKM_Preset_Male_%02d"), FCString::Atoi(*Word));
    if (Word.Len() > 1 && AllDigits(Word.Mid(1)))
    {
        const TCHAR Head = FChar::ToUpper(Word[0]);
        if (Head == TEXT('M')) return FString::Printf(TEXT("SKM_Preset_Male_%02d"), FCString::Atoi(*Word.Mid(1)));
        if (Head == TEXT('F')) return FString::Printf(TEXT("SKM_F_Preset_Female_%02d"), FCString::Atoi(*Word.Mid(1)));
    }
    return Word;
}

int32 RosterRow(const FString& Mesh)
{
    if (Mesh.IsEmpty()) return INDEX_NONE;
    const AGulfCharacter* Roster = GetDefault<AGulfCharacter>();
    for (int32 I = 0; I < Roster->GetPresetCount(); ++I)
    {
        const FGulfPreset* Look = Roster->GetConfiguredPreset(I);
        if (Look && Look->Asset.GetAssetName().Equals(Mesh, ESearchCase::IgnoreCase)) return I;
    }
    return INDEX_NONE;
}

FString MeshOfRow(int32 Row)
{
    const FGulfPreset* Look = GetDefault<AGulfCharacter>()->GetConfiguredPreset(Row);
    return Look ? Look->Asset.GetAssetName() : FString(TEXT("none"));
}

void ParseOurs(const FString& Text, FOursHeroIni& Out)
{
    TArray<FString> Lines;
    Text.ParseIntoArrayLines(Lines, true);
    bool bMine = false;
    for (FString Line : Lines)
    {
        Line.TrimStartAndEndInline();
        if (Line.IsEmpty() || Line[0] == TEXT(';') || Line[0] == TEXT('#')) continue;
        if (Line[0] == TEXT('[')) { bMine = Line.Equals(TEXT("[PalmOursHero]"), ESearchCase::IgnoreCase); continue; }
        if (!bMine) continue;
        FString Key, Value;
        if (!Line.Split(TEXT("="), &Key, &Value)) continue;
        int32 Note = INDEX_NONE;
        if (Value.FindChar(TEXT(';'), Note)) Value.LeftInline(Note);
        Key.TrimStartAndEndInline();
        Value.TrimStartAndEndInline();
        if (Key.StartsWith(TEXT("+"))) Key.RightChopInline(1);
        if (Key.Equals(TEXT("Figure"), ESearchCase::IgnoreCase))
        {
            if (Value.IsEmpty()) continue;
            FOursFigure Figure;
            Figure.Word = Value;
            Figure.Mesh = MeshOf(Value);
            Out.Figures.Add(Figure);
        }
        else if (Key.Equals(TEXT("Enabled"), ESearchCase::IgnoreCase)) Out.bEnabled = FCString::Atoi(*Value) != 0;
        else if (Key.Equals(TEXT("Preload"), ESearchCase::IgnoreCase)) Out.bPreload = FCString::Atoi(*Value) != 0;
        else if (Key.Equals(TEXT("Rider"), ESearchCase::IgnoreCase)) Out.bRider = FCString::Atoi(*Value) != 0;
        else if (Key.Equals(TEXT("Seconds"), ESearchCase::IgnoreCase)) Out.Seconds = FMath::Clamp(FCString::Atof(*Value), .5f, 10.f);
        else if (Key.Equals(TEXT("Still"), ESearchCase::IgnoreCase)) Out.Still = FMath::Clamp(FCString::Atof(*Value), 0.f, 10.f);
        else if (Key.Equals(TEXT("Key"), ESearchCase::IgnoreCase)) Out.KeyName = Value;
        else if (Key.Equals(TEXT("Start"), ESearchCase::IgnoreCase)) Out.Start = Value;
    }
}

void ReadOurs()
{
    GOurs = FOursHeroIni();
    const FString Path = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("DefaultPalmOursHero.ini"));
    FString Text;
    if (FFileHelper::LoadFileToString(Text, *Path))
    {
        ParseOurs(Text, GOurs);
        GOurs.bFromFile = GOurs.Figures.Num() > 0;
    }
    if (!GOurs.bFromFile)
    {
        GOurs = FOursHeroIni();
        ParseOurs(FString(GOursBuiltIn), GOurs);
    }
    for (FOursFigure& Figure : GOurs.Figures) Figure.Row = RosterRow(Figure.Mesh);
}

USkeletalMeshComponent* FigureOf(const AActor& Hero)
{
    TInlineComponentArray<USkeletalMeshComponent*> Parts(&Hero);
    for (USkeletalMeshComponent* Part : Parts)
        if (Part && Part->GetFName() == FName(TEXT("Outfit"))) return Part;
    return nullptr;
}

TArray<FGulfPreset>* OwnList(AGulfCharacter& Hero)
{
    const FArrayProperty* ListProperty = FindFProperty<FArrayProperty>(AGulfCharacter::StaticClass(), TEXT("Presets"));
    return ListProperty ? ListProperty->ContainerPtrToValuePtr<TArray<FGulfPreset>>(&Hero) : nullptr;
}

bool SetByTheGamesOwnWay(AGulfCharacter& Hero, int32 Row)
{
    TArray<FGulfPreset>* List = OwnList(Hero);
    if (!List || !List->IsValidIndex(Row)) return false;
    if (Hero.GetPresetIndex() == Row) return true;
    TArray<TSoftObjectPtr<USkeletalMesh>> Aside;
    Aside.Reserve(List->Num());
    for (int32 I = 0; I < List->Num(); ++I)
    {
        Aside.Add((*List)[I].Asset);
        if (I != Row) (*List)[I].Asset.Reset();
    }
    Hero.NextPreset();
    for (int32 I = 0; I < List->Num(); ++I) (*List)[I].Asset = Aside[I];
    return Hero.GetPresetIndex() == Row;
}

FString RefreshRider(APalmVehicle& Car, USkeletalMeshComponent& Figure)
{
    TInlineComponentArray<UPoseableMeshComponent*> Seated(&Car);
    for (UPoseableMeshComponent* Rider : Seated)
    {
        if (!Rider || !Rider->GetName().StartsWith(TEXT("SeatedDriver"))) continue;
        USkinnedAsset* Old = Rider->GetSkinnedAsset();
        USkeletalMesh* New = Figure.GetSkeletalMeshAsset();
        if (!Old || !New) return TEXT("left(no mesh)");
        if (Old == New) return TEXT("same");
        const FReferenceSkeleton& A = Old->GetRefSkeleton();
        const FReferenceSkeleton& B = New->GetRefSkeleton();
        if (A.GetNum() != B.GetNum()) return TEXT("left(other bones)");
        for (int32 I = 0; I < A.GetNum(); ++I)
            if (A.GetBoneName(I) != B.GetBoneName(I)) return TEXT("left(other bone order)");
        const TArray<FTransform> Pose = Rider->BoneSpaceTransforms;
        Rider->EmptyOverrideMaterials();
        Rider->SetSkinnedAssetAndUpdate(New);
        if (Rider->BoneSpaceTransforms.Num() == Pose.Num())
        {
            Rider->BoneSpaceTransforms = Pose;
            Rider->MarkRefreshTransformDirty();
        }
        for (int32 Slot = 0; Slot < Figure.GetNumMaterials(); ++Slot) Rider->SetMaterial(Slot, Figure.GetMaterial(Slot));
        return TEXT("changed");
    }
    return TEXT("none");
}

int32 WalkersInHisLook(UWorld& World, const USkeletalMesh* Mesh)
{
    int32 Count = 0;
    if (!Mesh) return 0;
    for (TActorIterator<APalmPed> It(&World); It; ++It)
    {
        const APalmPed* Ped = *It;
        if (!IsValid(Ped)) continue;
        TInlineComponentArray<USkeletalMeshComponent*> Bodies(Ped);
        for (const USkeletalMeshComponent* Body : Bodies)
            if (Body && Body->IsVisible() && Body->GetSkeletalMeshAsset() == Mesh) { ++Count; break; }
    }
    return Count;
}

UPalmOursHero* OursOf(UWorld* World, const TCHAR* What)
{
    UPalmOursHero* Ours = World && PalmMap::Of(World).bOursHero ? World->GetSubsystem<UPalmOursHero>() : nullptr;
    if (Ours && Ours->IsTickable()) return Ours;
    if (What) UE_LOG(LogTemp, Display, TEXT("PALM_OURS_HERO %s: this map has no switch of the hero's figure (or the ini says Enabled=0): nothing done"), What);
    return nullptr;
}

FAutoConsoleCommandWithWorldAndArgs CmdOursHero(TEXT("palm.Map.Ours.Hero"),
    TEXT("palm.Map.Ours.Hero <number>: the hero shows that figure of the roster, in the running game (20, 36, 33, 35, 3, 5, 16 are the Minus key's list; any figure of the roster: 1..40, F1..F20 or a mesh's own name). next | prev: one step of the list. No argument: one status line."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmOursHero* Ours = OursOf(World, TEXT("console"));
        if (!Ours) return;
        if (Args.Num() < 1) { UE_LOG(LogTemp, Display, TEXT("PALM_OURS_HERO status %s"), *Ours->StatusLine()); return; }
        Ours->AskWord(Args[0], TEXT("console"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdOursHeroReload(TEXT("palm.Map.Ours.Hero.Reload"),
    TEXT("palm.Map.Ours.Hero.Reload: reads Config/DefaultPalmOursHero.ini again (the list of figures, the key, the seconds of the line)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmOursHero* Ours = World && PalmMap::Of(World).bOursHero ? World->GetSubsystem<UPalmOursHero>() : nullptr;
        if (!Ours) { UE_LOG(LogTemp, Display, TEXT("PALM_OURS_HERO reload: this map has no switch of the hero's figure: nothing done")); return; }
        Ours->Reload();
    }));

FAutoConsoleCommandWithWorldAndArgs CmdOursHeroStatus(TEXT("palm.Map.Ours.Hero.Status"), TEXT("palm.Map.Ours.Hero.Status: one line of the switch's state."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (UPalmOursHero* Ours = OursOf(World, TEXT("status"))) UE_LOG(LogTemp, Display, TEXT("PALM_OURS_HERO status %s"), *Ours->StatusLine());
    }));
}

bool UPalmOursHero::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmOursHero::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmOursHero, STATGROUP_Tickables);
}

void UPalmOursHero::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (!PalmMap::Of(&InWorld).bOursHero) return;
    ReadOurs();
    if (!GOurs.bEnabled) return;
    bOn = true;
    StartWord = GOurs.Start;
    FString Switch;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmOursHero="), Switch, false))
    {
        Switch.TrimStartAndEndInline();
        if (Switch == TEXT("0")) bKeyOn = false;
        else StartWord = Switch;
    }
    Resolve();
    Preload();
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_HERO start %s (the hero's figure by the game's own NextPreset, in memory; DefaultGame.ini's StartingAppearance is the default and is not touched)"), *StatusLine());
}

void UPalmOursHero::Resolve()
{
    Key = FKey(FName(*GOurs.KeyName));
    if (!Key.IsValid()) UE_LOG(LogTemp, Warning, TEXT("PALM_OURS_HERO the ini's Key=%s is no key the engine knows: the figure changes by the console line only"), *GOurs.KeyName);
    for (const FOursFigure& Figure : GOurs.Figures)
        if (Figure.Row == INDEX_NONE)
            UE_LOG(LogTemp, Warning, TEXT("PALM_OURS_HERO the ini's Figure=%s (%s) is no figure of the roster: the key steps over it"), *Figure.Word, *Figure.Mesh);
}

void UPalmOursHero::Preload()
{
    if (!GOurs.bPreload) return;
    const AGulfCharacter* Roster = GetDefault<AGulfCharacter>();
    TArray<FSoftObjectPath> Paths;
    for (const FOursFigure& Figure : GOurs.Figures)
        if (const FGulfPreset* Look = Roster->GetConfiguredPreset(Figure.Row))
            if (!Look->Asset.IsNull()) Paths.AddUnique(Look->Asset.ToSoftObjectPath());
    if (!Paths.Num()) return;
    PreloadAt = FPlatformTime::Seconds();
    PreloadTook = -1.;
    Count = Paths.Num();
    Loading = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateUObject(this, &UPalmOursHero::Preloaded));
}

void UPalmOursHero::Preloaded()
{
    PreloadTook = FPlatformTime::Seconds() - PreloadAt;
    Kept.Reset();
    const AGulfCharacter* Roster = GetDefault<AGulfCharacter>();
    for (const FOursFigure& Figure : GOurs.Figures)
        if (const FGulfPreset* Look = Roster->GetConfiguredPreset(Figure.Row))
            if (USkeletalMesh* Mesh = Look->Asset.Get()) Kept.AddUnique(Mesh);
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_HERO preload done meshes=%d of %d seconds=%.2f cover=%.2f (asked when play began; held in memory: the key loads nothing)"),
        Kept.Num(), Count, PreloadTook, UPalmMapStage::Cover(GetWorld()));
}

void UPalmOursHero::Reload()
{
    ReadOurs();
    Resolve();
    Preload();
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_HERO reload %s"), *StatusLine());
}

int32 UPalmOursHero::ShownRow(const AGulfCharacter* Hero) const
{
    if (!Hero) return INDEX_NONE;
    return OwedRow != INDEX_NONE && Hero->GetPresetIndex() == OwedFrom ? OwedRow : Hero->GetPresetIndex();
}

bool UPalmOursHero::MayChange(APalmController& PC, AGulfCharacter& Hero, bool& bOnFoot, bool& bSeated, bool& bStill, APalmVehicle*& Car) const
{
    const UWorld* World = GetWorld();
    bool bBoarding = false;
    for (TActorIterator<APalmVehicle> It(World); It && !bBoarding; ++It) bBoarding = It->IsBoarding();
    APawn* Pawn = PC.GetPawn();
    Car = Cast<APalmVehicle>(Pawn);
    bOnFoot = Pawn == &Hero && !bBoarding && !Hero.IsBoardWalking() && !Hero.IsDead();
    bSeated = Car && Car->GetDriverCharacter() == &Hero && !bBoarding;
    bStill = bSeated || (World && World->GetTimeSeconds() - MovedAt >= GOurs.Still);
    return bOnFoot || bSeated;
}

void UPalmOursHero::LendLabel(AGulfCharacter& Hero, const FString& Label)
{
    TArray<FGulfPreset>* List = OwnList(Hero);
    const int32 Row = Hero.GetPresetIndex();
    if (!List || !List->IsValidIndex(Row)) return;
    if (LentRow == INDEX_NONE) { LentRow = Row; LentWas = (*List)[Row].Label; }
    (*List)[LentRow].Label = Label;
}

void UPalmOursHero::ReturnLabel(AGulfCharacter& Hero)
{
    if (LentRow == INDEX_NONE) return;
    TArray<FGulfPreset>* List = OwnList(Hero);
    if (List && List->IsValidIndex(LentRow)) (*List)[LentRow].Label = LentWas;
    LentRow = INDEX_NONE;
}

int32 UPalmOursHero::PlaceOf(int32 Row) const
{
    for (int32 I = 0; I < GOurs.Figures.Num(); ++I)
        if (GOurs.Figures[I].Row == Row && Row != INDEX_NONE) return I;
    return INDEX_NONE;
}

FString UPalmOursHero::StatusLine() const
{
    FString List, Rows;
    int32 Missing = 0;
    for (const FOursFigure& Figure : GOurs.Figures)
    {
        List += (List.IsEmpty() ? TEXT("") : TEXT(",")) + Figure.Word;
        Rows += (Rows.IsEmpty() ? TEXT("") : TEXT(",")) + FString::FromInt(Figure.Row);
        if (Figure.Row == INDEX_NONE) ++Missing;
    }
    const UWorld* World = GetWorld();
    const APalmController* PC = World ? Cast<APalmController>(World->GetFirstPlayerController()) : nullptr;
    const AGulfCharacter* Hero = PC ? PC->GetHero() : nullptr;
    const int32 Now = Hero ? Hero->GetPresetIndex() : INDEX_NONE;
    const int32 Place = PlaceOf(ShownRow(Hero));
    const USkeletalMeshComponent* Figure = Hero ? FigureOf(*Hero) : nullptr;
    const USkeletalMesh* Shown = Figure ? Figure->GetSkeletalMeshAsset() : nullptr;
    return FString::Printf(TEXT("on=%d key=%s key_on=%d figures=%d list=%s rows=%s missing=%d now_row=%d now_mesh=%s place=%d/%d wanted_row=%d owed_row=%d by=%s waited_frames=%d changes=%d asked=%d start=%s preload=%s held=%d seconds_of_line=%.1f rider=%d ini=%s"),
        bOn ? 1 : 0, *GOurs.KeyName, bKeyOn && Key.IsValid() ? 1 : 0, GOurs.Figures.Num(), *List, *Rows, Missing, Now,
        Shown ? *Shown->GetName() : TEXT("none"), Place + 1, GOurs.Figures.Num(), Wanted, OwedRow, Wanted != INDEX_NONE ? *WantedBy : TEXT("none"), Waited,
        Changes(this), Asked, StartWord == TEXT("0") || StartWord.IsEmpty() || !bKeyOn ? TEXT("the_games_own") : *StartWord,
        !GOurs.bPreload ? TEXT("off") : PreloadTook >= 0. ? *FString::Printf(TEXT("done_in_%.2fs"), PreloadTook) : TEXT("asked"), Kept.Num(),
        GOurs.Seconds, GOurs.bRider ? 1 : 0, GOurs.bFromFile ? TEXT("file") : TEXT("built-in"));
}

bool UPalmOursHero::AskWord(const FString& WordIn, const TCHAR* By)
{
    const FString Word = WordIn.TrimStartAndEnd();
    const UWorld* World = GetWorld();
    const APalmController* PC = World ? Cast<APalmController>(World->GetFirstPlayerController()) : nullptr;
    const AGulfCharacter* Hero = PC ? PC->GetHero() : nullptr;
    const int32 From = Wanted != INDEX_NONE ? Wanted : ShownRow(Hero);
    int32 Row = INDEX_NONE;
    const bool bNext = Word.Equals(TEXT("next"), ESearchCase::IgnoreCase), bPrev = Word.Equals(TEXT("prev"), ESearchCase::IgnoreCase);
    if (bNext || bPrev)
    {
        const int32 Num = GOurs.Figures.Num();
        int32 Place = PlaceOf(From);
        for (int32 Tries = 0; Tries < Num && Row == INDEX_NONE; ++Tries)
        {
            Place = Place == INDEX_NONE ? (bNext ? 0 : Num - 1) : (Place + (bNext ? 1 : Num - 1)) % Num;
            Row = GOurs.Figures[Place].Row;
        }
    }
    else Row = RosterRow(MeshOf(Word));
    if (Row == INDEX_NONE)
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_OURS_HERO ask word=%s by=%s: the roster has no such figure: nothing done (%s)"), *Word, By, *StatusLine());
        return false;
    }
    Wanted = Row;
    WantedBy = By;
    WantedAt = FPlatformTime::Seconds();
    Waited = 0;
    ++Asked;
    return true;
}

namespace
{
int32 GOursChanges = 0;
}

bool UPalmOursHero::TrySet(APalmController& PC, AGulfCharacter& Hero)
{
    UWorld* World = GetWorld();
    if (!World) return false;
    bool bOnFoot = false, bSeated = false, bStill = false;
    APalmVehicle* Car = nullptr;
    if (!MayChange(PC, Hero, bOnFoot, bSeated, bStill, Car)) { ++Waited; return false; }

    const int32 Row = Wanted;
    const int32 Was = ShownRow(&Hero);
    Wanted = INDEX_NONE;
    ReturnLabel(Hero);
    const double T0 = FPlatformTime::Seconds();
    USkeletalMeshComponent* Figure = FigureOf(Hero);
    const USkeletalMesh* Before = Figure ? Figure->GetSkeletalMeshAsset() : nullptr;
    const FGulfPreset* Look = GetDefault<AGulfCharacter>()->GetConfiguredPreset(Row);
    const bool bInMemory = Look && Look->Asset.IsValid();

    const bool bWhole = bStill && Hero.GetPresetIndex() != Row;
    const bool bSet = bWhole ? SetByTheGamesOwnWay(Hero, Row) : (Look && Figure && AGulfCharacter::FitOutfit(Hero.GetMesh(), Figure, *Look));
    OwedRow = bSet && Hero.GetPresetIndex() != Row ? Row : INDEX_NONE;
    OwedFrom = Hero.GetPresetIndex();
    if (OwedRow != INDEX_NONE && Look) LendLabel(Hero, Look->Label);
    int32 Emptied = 0;
    FString Rider = TEXT("none");
    if (bSet && Figure && Figure->GetSkeletalMeshAsset() != Before)
    {

        Emptied = Figure->GetNumOverrideMaterials();
        if (Emptied) Figure->EmptyOverrideMaterials();
        UPalmSkin::Fit(Figure);         // before the one in the car copies him
        if (bSeated) Rider = GOurs.bRider ? RefreshRider(*Car, *Figure) : FString(TEXT("left(ini Rider=0)"));
        ++GOursChanges;
    }
    const double Ms = (FPlatformTime::Seconds() - T0) * 1000.;
    const int32 Place = PlaceOf(Row);
    if (bSet)
    {
        const FString Name = Look ? Look->Label : Hero.CurrentLabel();
        Hero.Feedback(Place != INDEX_NONE
            ? FString::Printf(TEXT("Hero: %s  ·  %d of %d"), *Name, Place + 1, GOurs.Figures.Num())
            : FString::Printf(TEXT("Hero: %s"), *Name), GOurs.Seconds);
    }
    else Hero.Feedback(TEXT("Hero: figure failed to load, kept the previous one"), GOurs.Seconds);
    const USkeletalMesh* Shown = Figure ? Figure->GetSkeletalMeshAsset() : nullptr;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_HERO set ok=%d by=%s how=%s row=%d mesh=%s was_row=%d was_mesh=%s place=%d/%d ms=%.3f in_memory=%d waited_frames=%d on_foot=%d seated=%d rider=%s overrides_emptied=%d walkers_in_his_look=%d cover=%.2f frame=%llu changes=%d"),
        bSet ? 1 : 0, *WantedBy, bWhole ? TEXT("the_games_own_step") : OwedRow != INDEX_NONE ? TEXT("figure_now_the_rest_when_he_stands") : TEXT("figure_alone"),
        Row, Shown ? *Shown->GetName() : TEXT("none"), Was, *MeshOfRow(Was), Place + 1, GOurs.Figures.Num(), Ms,
        bInMemory ? 1 : 0, Waited, bOnFoot ? 1 : 0, bSeated ? 1 : 0, *Rider, Emptied, WalkersInHisLook(*World, Shown), UPalmMapStage::Cover(World),
        (unsigned long long)GFrameCounter, GOursChanges);
    return bSet;
}

void UPalmOursHero::Tick(float DeltaTime)
{
    UWorld* World = GetWorld();
    APalmController* PC = World ? Cast<APalmController>(World->GetFirstPlayerController()) : nullptr;
    AGulfCharacter* Hero = PC ? PC->GetHero() : nullptr;
    if (!Hero || Hero->GetPresetIndex() == INDEX_NONE) return;
    if (!bStartDone)
    {
        bStartDone = true;
        if (bKeyOn && !StartWord.IsEmpty() && StartWord != TEXT("0")) AskWord(StartWord, TEXT("start"));
    }

    if (bKeyOn && Key.IsValid() && !World->IsPaused() && PC->GetScreen() == EPalmScreen::Playing
        && UPalmMapStage::Cover(World) < 1.f && PC->WasInputKeyJustPressed(Key))
        AskWord(TEXT("next"), TEXT("key"));

    const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
    if (Hero->GetVelocity().SizeSquared() > 9.f || (Move && Move->IsFalling())) MovedAt = World->GetTimeSeconds();
    if (Wanted != INDEX_NONE) TrySet(*PC, *Hero);

    if (OwedRow != INDEX_NONE && Wanted == INDEX_NONE)
    {
        bool bOnFoot = false, bSeated = false, bStill = false;
        APalmVehicle* Car = nullptr;
        if (Hero->GetPresetIndex() != OwedFrom) { OwedRow = INDEX_NONE; ReturnLabel(*Hero); }
        else if (MayChange(*PC, *Hero, bOnFoot, bSeated, bStill, Car) && bStill)
        {
            const double T0 = FPlatformTime::Seconds();
            const int32 Row = OwedRow;
            OwedRow = INDEX_NONE;
            ReturnLabel(*Hero);
            const bool bSet = SetByTheGamesOwnWay(*Hero, Row);
            UE_LOG(LogTemp, Display, TEXT("PALM_OURS_HERO rest ok=%d row=%d mesh=%s ms=%.3f stood_s=%.2f on_foot=%d seated=%d frame=%llu (the game's own step after a change made while he moved: the label, the motion driver)"),
                bSet ? 1 : 0, Row, *MeshOfRow(Row), (FPlatformTime::Seconds() - T0) * 1000., World->GetTimeSeconds() - MovedAt, bOnFoot ? 1 : 0, bSeated ? 1 : 0,
                (unsigned long long)GFrameCounter);
        }
    }
}

FString UPalmOursHero::Status(const UObject* WorldContext)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmOursHero* Ours = World ? World->GetSubsystem<UPalmOursHero>() : nullptr;
    return Ours && Ours->bOn ? Ours->StatusLine() : FString(TEXT("on=0"));
}

bool UPalmOursHero::Ask(const UObject* WorldContext, const FString& Word)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    UPalmOursHero* Ours = World ? World->GetSubsystem<UPalmOursHero>() : nullptr;
    return Ours && Ours->bOn && Ours->AskWord(Word, TEXT("test"));
}

int32 UPalmOursHero::Changes(const UObject* WorldContext)
{
    return GOursChanges;
}
