#include "PalmPoliceLook.h"
#include "PalmKit.h"
#include "PalmMap.h"
#include "PalmPed.h"
#include "PalmSkin.h"
#include "PalmWeave.h"
#include "GulfCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
int32 GPalmPoliceLook = 1;
int32 GPalmPoliceLookDiag = 0;
bool GPalmPoliceLookRead = false;
FAutoConsoleVariableRef CVarPalmPoliceLook(TEXT("palm.PoliceLook"), GPalmPoliceLook,
    TEXT("POLICE LOOK: 1 = walkers with the officer or the swat role are made in one uniform (read when a walker is made); 0 = as before."));
FAutoConsoleVariableRef CVarPalmPoliceLookDiag(TEXT("palm.PoliceLook.Diag"), GPalmPoliceLookDiag,
    TEXT("POLICE LOOK: 1 = a log line for a chasing officer who makes no way (what holds him); changes nothing."));

struct FLookSettings
{
    const TCHAR* From = TEXT("code");
    int32 Bodies = 1;
    FString OfficerVest = TEXT("hide"), Shades = TEXT("hide");
    TArray<FString> Lists[6];           // the last two: officers who wear the kit, for it wants a shirt with buttons under it
    FLinearColor Shirt, KitShirt, Trousers, Shoes, Head, SwatAll, SwatVest;
};
FLookSettings GSet;

struct FLookTally
{
    int32 Officers = 0, Swat = 0, OtherBody = 0, Recoloured = 0, Hidden = 0, NoTint = 0;
    int32 Shirt = 0, Trousers = 0, Shoes = 0, Head = 0, Vest = 0, Socks = 0, Shades = 0;
    double LoadMs = 0.;
    TArray<FString> NotRecoloured;
};
FLookTally GTally;
TSet<int32> GUsedBodies;
struct FDressed { TWeakObjectPtr<USkeletalMeshComponent> Outfit; EPalmRole Role; int32 Preset; int32 Shown; };
TSharedPtr<FStreamableHandle> GAhead;
bool GAheadAsked = false;
TArray<FDressed> GDressed;          // whoever is in uniform here, to be dressed again when somebody turns a switch
TMap<FString, double> GHeldSaid;

FLinearColor Hex(const FConfigFile& Ini, const TCHAR* Key, const TCHAR* Default)
{
    FString Text;
    if (!Ini.GetString(TEXT("PalmPoliceLook"), Key, Text) || Text.IsEmpty()) Text = Default;
    return FLinearColor::FromSRGBColor(FColor::FromHex(Text));
}
void Names(const FConfigFile& Ini, const TCHAR* Key, const TCHAR* Default, TArray<FString>& Out)
{
    FString Text;
    if (!Ini.GetString(TEXT("PalmPoliceLook"), Key, Text)) Text = Default;
    Text.ParseIntoArray(Out, TEXT(","), true);
    for (FString& Name : Out) Name.TrimStartAndEndInline();
}

enum class EPiece : uint8 { Keep, Shirt, Vest, Trousers, Shoes, Socks, Head, Shades, Gear };

EPiece Piece(const FString& Name)
{
    auto Has = [&Name](const TCHAR* Word) { return Name.Contains(Word, ESearchCase::IgnoreCase); };
    if (Has(TEXT("basemesh")) || Has(TEXT("prototypeeye")) || Has(TEXT("hair")) || Has(TEXT("scalp"))) return EPiece::Keep;
    if (Has(TEXT("sunglasses")) || Has(TEXT("glasses_aviator"))) return EPiece::Shades;
    if (Has(TEXT("headphones")) || Has(TEXT("backpack"))) return EPiece::Gear;
    if (Has(TEXT("vest"))) return EPiece::Vest;
    if (Has(TEXT("socks"))) return EPiece::Socks;
    if (Has(TEXT("shirt")) || Has(TEXT("hoodie")) || Has(TEXT("jacket")) || Has(TEXT("bomber")) || Has(TEXT("sweater")) || Has(TEXT("jersey")) || Has(TEXT("coat"))) return EPiece::Shirt;
    if (Has(TEXT("pants")) || Has(TEXT("jeans")) || Has(TEXT("shorts")) || Has(TEXT("breeches"))) return EPiece::Trousers;
    if (Has(TEXT("sneakers")) || Has(TEXT("snikers")) || Has(TEXT("boots"))) return EPiece::Shoes;
    if (Has(TEXT("cap_")) || Has(TEXT("hat_")) || Has(TEXT("_hat")) || Has(TEXT("panama"))) return EPiece::Head;
    return EPiece::Keep;
}
}

int32 PalmPoliceLook::Value()
{
    if (!GPalmPoliceLookRead)
    {
        GPalmPoliceLookRead = true;
        FConfigFile Ini;
        Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmPoliceLook.ini"));
        int32 Wanted = 0;
        if (Ini.GetInt(TEXT("PalmPoliceLook"), TEXT("PoliceLook"), Wanted)) { GPalmPoliceLook = Wanted; GSet.From = TEXT("config"); }
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceLook="), Wanted)) { GPalmPoliceLook = Wanted; GSet.From = TEXT("command-line"); }
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceLookDiag="), Wanted)) GPalmPoliceLookDiag = Wanted;
        Ini.GetInt(TEXT("PalmPoliceLook"), TEXT("Bodies"), GSet.Bodies);
        FParse::Value(FCommandLine::Get(), TEXT("-PalmPoliceLookBodies="), GSet.Bodies);
        Ini.GetString(TEXT("PalmPoliceLook"), TEXT("OfficerVest"), GSet.OfficerVest);
        Ini.GetString(TEXT("PalmPoliceLook"), TEXT("SunGlasses"), GSet.Shades);
        Names(Ini, TEXT("OfficerMale"), TEXT("Male_18,Male_05,Male_23,Male_17,Male_03"), GSet.Lists[0]);
        Names(Ini, TEXT("OfficerFemale"), TEXT("Female_02,Female_07,Female_09,Female_01"), GSet.Lists[1]);
        Names(Ini, TEXT("SwatMale"), TEXT("Male_24,Male_22"), GSet.Lists[2]);
        Names(Ini, TEXT("SwatFemale"), TEXT("Female_08,Female_12"), GSet.Lists[3]);
        Names(Ini, TEXT("KitMale"), TEXT("Male_23,Male_05,Male_18,Male_17,Male_03"), GSet.Lists[4]);
        Names(Ini, TEXT("KitFemale"), TEXT("Female_09,Female_01,Female_02,Female_07"), GSet.Lists[5]);
        GSet.Shirt = Hex(Ini, TEXT("Shirt"), TEXT("6FA8E6"));
        GSet.KitShirt = Hex(Ini, TEXT("KitShirt"), TEXT("86A3C8"));
        GSet.Trousers = Hex(Ini, TEXT("Trousers"), TEXT("1B2A55"));
        GSet.Shoes = Hex(Ini, TEXT("Shoes"), TEXT("0D0D0F"));
        GSet.Head = Hex(Ini, TEXT("Head"), TEXT("17244A"));
        GSet.SwatAll = Hex(Ini, TEXT("Swat"), TEXT("141E3F"));
        GSet.SwatVest = Hex(Ini, TEXT("SwatVest"), TEXT("0F1730"));
        CVarPalmPoliceLook->Set(GPalmPoliceLook, ECVF_SetByCode);
        CVarPalmPoliceLookDiag->Set(GPalmPoliceLookDiag, ECVF_SetByCode);
    }
    return GPalmPoliceLook;
}

int32 PalmPoliceLook::Body(int32 Preset, EPalmRole Role, const AGulfCharacter* Hero)
{
    if (On() && GSet.Bodies && UPalmKit::IsOn() && !GAheadAsked)
    {
        GAheadAsked = true;
        // The first walker of all: officers come soon after him, and only measured figures can wear the kit. All of them walk here sooner or later, so nothing more is loaded.
        const AGulfCharacter* const All = GetDefault<AGulfCharacter>();
        TArray<FSoftObjectPath> Wanted;
        for (int32 J = 0; J < All->GetPresetCount(); ++J)
            if (const FGulfPreset* const Look = All->GetConfiguredPreset(J); Look && !Look->Asset.IsNull() && !Look->Asset.IsValid())
                for (int32 I = 0; I < 6; ++I)
                    if (const TArray<FString>& List = GSet.Lists[4 + I % 2]; List.IsValidIndex(I / 2) && Look->Asset.GetAssetName().EndsWith(TEXT("_") + List[I / 2])) Wanted.AddUnique(Look->Asset.ToSoftObjectPath());
        if (Wanted.Num()) GAhead = UAssetManager::GetStreamableManager().RequestAsyncLoad(Wanted);
    }
    if (!On() || (Role != EPalmRole::Officer && Role != EPalmRole::Swat) || !GSet.Bodies) return Preset;
    const AGulfCharacter* Roster = GetDefault<AGulfCharacter>();
    const FGulfPreset* Own = Roster->GetConfiguredPreset(Preset);
    if (!Own) return Preset;
    const int32 Kind = (Role == EPalmRole::Swat ? 2 : UPalmKit::IsOn() ? 4 : 0) + (Own->Asset.ToSoftObjectPath().GetLongPackageName().Contains(TEXT("/Female/")) ? 1 : 0);

    // Only measured figures can wear the kit, so behind the black picture of the start we wait for theirs.
    const bool bWait = UPalmKit::IsOn() && Hero && UPalmMapStage::Cover(Hero->GetWorld()) > .5f;
    int32 Again = INDEX_NONE;
    for (const FString& Name : GSet.Lists[Kind])
    {
        const FString Tail = TEXT("_") + Name;
        for (int32 J = 0; J < Roster->GetPresetCount(); ++J)
        {
            const FGulfPreset* Look = Roster->GetConfiguredPreset(J);
            if (!Look || Look->Asset.IsNull() || !Look->Asset.GetAssetName().EndsWith(Tail)) continue;
            if (Hero && J == Hero->GetPresetIndex()) break;
            if (bWait && !Look->Asset.IsValid()) Look->Asset.LoadSynchronous();
            if (!Look->Asset.IsValid()) break;
            if (!GUsedBodies.Contains(J))
            {
                GUsedBodies.Add(J);
                if (J != Preset) ++GTally.OtherBody;
                return J;
            }
            if (Again == INDEX_NONE) Again = J;
            break;
        }
    }
    if (Again != INDEX_NONE && Again != Preset) ++GTally.OtherBody;
    return Again != INDEX_NONE ? Again : Preset;
}

TArray<FString> PalmPoliceLook::Figures(bool bSwat)
{
    TArray<FString> All;
    if (On()) for (const int32 Sex : { 0, 1 }) All.Append(GSet.Lists[(bSwat ? 2 : 4) + Sex]);
    return All;
}

void PalmPoliceLook::Dress(USkeletalMeshComponent* Outfit, EPalmRole Role, int32 Preset, int32 Shown)
{
    if (!On() || !Outfit || (Role != EPalmRole::Officer && Role != EPalmRole::Swat)) return;
    const double Began = FPlatformTime::Seconds();
    const bool bSwat = Role == EPalmRole::Swat;
    ++(bSwat ? GTally.Swat : GTally.Officers);
    UTexture* White = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
    UMaterialInterface* Hidden = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CasualRoster/PrototypeMaterials/M_Preset_Hidden.M_Preset_Hidden"));
    static const FName TintName(TEXT("Tint")), ColorMapName(TEXT("ColorMap"));
    FString Said;
    int32 Changed = 0, Hid = 0;
    const bool bKit = UPalmKit::IsOn();
    TArray<int32> Hats;
    // One paint, known by the number of its name, is short trousers on some and boots on others. Who has other trousers wears it on his feet.
    // The other is a cloth tied into her hair, which does not go under a cap.
    constexpr uint32 OrBoots = 0x18D73FD2u, HairCloth = 0x4D9F1B9Au;
    bool bTrousers = false;
    for (int32 Slot = 0; Slot < Outfit->GetNumMaterials(); ++Slot)
        if (const UMaterialInterface* const Other = Outfit->GetMaterial(Slot)) bTrousers = bTrousers || (Piece(Other->GetName()) == EPiece::Trousers && FCrc::StrCrc32(*Other->GetName()) != OrBoots);
    for (int32 Slot = 0; Slot < Outfit->GetNumMaterials(); ++Slot)
    {
        UMaterialInterface* Was = Outfit->GetMaterial(Slot);
        if (!Was) continue;
        const FString Name = Was->GetName();
        EPiece Kind = Piece(Name);
        if (bKit && bTrousers && Kind == EPiece::Trousers && FCrc::StrCrc32(*Name) == OrBoots) Kind = EPiece::Shoes;
        if (Kind == EPiece::Head || FCrc::StrCrc32(*Name) == HairCloth) Hats.Add(Slot);
        if (Kind == EPiece::Keep) continue;
        const TCHAR* Word = TEXT("");
        FLinearColor Colour = FLinearColor::Black;
        bool bHide = false;
        switch (Kind)
        {
            case EPiece::Shirt: Word = TEXT("shirt"); Colour = bSwat ? GSet.SwatAll : bKit ? GSet.KitShirt : GSet.Shirt; ++GTally.Shirt; break;
            case EPiece::Trousers: Word = TEXT("trousers"); Colour = bSwat ? GSet.SwatAll : GSet.Trousers; ++GTally.Trousers; break;
            case EPiece::Shoes: Word = TEXT("shoes"); Colour = GSet.Shoes; ++GTally.Shoes; break;
            case EPiece::Socks: Word = TEXT("socks"); Colour = GSet.Shoes; ++GTally.Socks; break;
            case EPiece::Head: Word = TEXT("head"); Colour = bSwat ? GSet.SwatAll : GSet.Head; ++GTally.Head; break;
            case EPiece::Vest: Word = TEXT("vest"); ++GTally.Vest;
                if (bSwat) Colour = GSet.SwatVest;
                else if (GSet.OfficerVest == TEXT("navy")) Colour = GSet.Trousers;
                else if (GSet.OfficerVest == TEXT("shirt")) Colour = GSet.Shirt;
                else bHide = true;
                break;
            case EPiece::Shades: Word = TEXT("sunglasses"); ++GTally.Shades;
                if (bSwat || GSet.Shades != TEXT("hide")) continue;
                bHide = true;
                break;
            case EPiece::Gear: Word = TEXT("gear"); bHide = true; break;
            default: continue;
        }
        if (bHide)
        {
            if (Hidden) { Outfit->SetMaterial(Slot, Hidden); ++Hid; ++GTally.Hidden; Said += FString::Printf(TEXT(" %d:%s=hidden"), Slot, Word); }
            else GTally.NotRecoloured.AddUnique(Name + TEXT("(no M_Preset_Hidden)"));
            continue;
        }
        FLinearColor Old;
        if (!Was->GetVectorParameterValue(FHashedMaterialParameterInfo(TintName), Old))
        {
            ++GTally.NoTint;
            GTally.NotRecoloured.AddUnique(Name);
            Said += FString::Printf(TEXT(" %d:%s=NO_TINT(%s)"), Slot, Word, *Name);
            continue;
        }
        if (UMaterialInstanceDynamic* Dyn = Outfit->CreateDynamicMaterialInstance(Slot, Was))
        {
            // Some trousers have patches or the sign of their maker in their picture, and no uniform has.
            if (!PalmWeave::Dye(*Dyn, Colour, bKit && (Name.Contains(TEXT("Cargo")) || Name.Contains(TEXT("Sport")))))
            {
                if (White) Dyn->SetTextureParameterValue(ColorMapName, White);
                Dyn->SetVectorParameterValue(TintName, Colour);
            }
            ++Changed; ++GTally.Recoloured;
            Said += FString::Printf(TEXT(" %d:%s"), Slot, Word);
        }
    }
    UPalmKit::Equip(Outfit, bSwat, Hats);
    if (!GDressed.ContainsByPredicate([Outfit](const FDressed& Each) { return Each.Outfit == Outfit; })) GDressed.Add({ Outfit, Role, Preset, Shown });
    const double Ms = (FPlatformTime::Seconds() - Began) * 1000.;
    GTally.LoadMs += Ms;
    const USkeletalMesh* Mesh = Outfit->GetSkeletalMeshAsset();
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICELOOK dress role=%s preset=%d body=%d mesh=%s slots=%d recoloured=%d hidden=%d white=%d ms=%.1f pieces:%s"),
        bSwat ? TEXT("swat") : TEXT("officer"), Preset, Shown, Mesh ? *Mesh->GetName() : TEXT("none"), Outfit->GetNumMaterials(), Changed, Hid, White ? 1 : 0, Ms, *Said);
}

int32 PalmPoliceLook::Anew()
{
    GDressed.RemoveAllSwap([](const FDressed& Each) { return !Each.Outfit.IsValid(); });
    const TArray<FDressed> Now = GDressed;
    for (const FDressed& Each : Now)
    {
        USkeletalMeshComponent* const Outfit = Each.Outfit.Get();
        UPalmSkin::Strip(Outfit);
        Outfit->EmptyOverrideMaterials();
        Dress(Outfit, Each.Role, Each.Preset, Each.Shown);
        UPalmSkin::Fit(Outfit);
    }
    return Now.Num();
}

void PalmPoliceLook::RosterDone()
{
    const int32 Now = Value();
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICELOOK start value=%d from=%s officers=%d swat=%d recoloured=%d pieces=shirt:%d,trousers:%d,shoes:%d,socks:%d,head:%d,vest:%d,sunglasses:%d hidden=%d other_body=%d bodies=%d officer_vest=%s no_tint=%d not_recoloured=%s dress_ms=%.1f"),
        Now, GSet.From, GTally.Officers, GTally.Swat, GTally.Recoloured, GTally.Shirt, GTally.Trousers, GTally.Shoes, GTally.Socks, GTally.Head, GTally.Vest, GTally.Shades,
        GTally.Hidden, GTally.OtherBody, GSet.Bodies, *GSet.OfficerVest, GTally.NoTint, GTally.NotRecoloured.Num() ? *FString::Join(GTally.NotRecoloured, TEXT(",")) : TEXT("none"), GTally.LoadMs);
}

void PalmPoliceLook::Reset()
{
    GTally = FLookTally();
    GUsedBodies.Reset();
    GDressed.Reset();
    GAhead.Reset();
    GAheadAsked = false;
    GHeldSaid.Reset();
}

void PalmPoliceLook::Held(const APalmPed& Ped, const FVector& At, const FVector& Last, const FVector& Goal, const AActor* Pawn, const AGulfCharacter* Hero, float Contact)
{
    if (!GPalmPoliceLookDiag || !Pawn || !Hero) return;
    const float Moved = FVector::Dist2D(At, Last);
    if (Moved > 10.f) return;
    UWorld* World = Ped.GetWorld();
    const double Now = World->GetTimeSeconds();
    double& Said = GHeldSaid.FindOrAdd(Ped.GetName(), -100.);
    if (Now - Said < 3.) return;
    Said = Now;
    const FVector Target = Pawn->GetActorLocation();
    const float ToGoal = FVector::Dist2D(At, Goal), ToPlayer = FVector::Dist2D(At, Target);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmPoliceLookHeld), false, &Ped);
    Params.AddIgnoredActor(Pawn); Params.AddIgnoredActor(Hero);
    FHitResult Hit;
    FString Sight = TEXT("clear"), Ahead = TEXT("free"), Low = TEXT("free");

    if (World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 46), Target + FVector(0, 0, 40), ECC_Visibility, Params))
        Sight = FString::Printf(TEXT("blocked_by=%s/%s at_cm=%.0f"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("none"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("none"), Hit.Distance);

    const FVector Dir = (Goal - At).GetSafeNormal2D();
    FCollisionQueryParams Solid(SCENE_QUERY_STAT(PalmPoliceLookBody), false, &Ped);
    if (!Dir.IsNearlyZero() && World->SweepSingleByChannel(Hit, At + FVector(0, 0, 10), At + FVector(0, 0, 10) + Dir * 150.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(30.f, 80.f), Solid))
        Ahead = FString::Printf(TEXT("%s/%s at_cm=%.0f normal=(%.2f,%.2f,%.2f) start_inside=%d"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("none"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("none"),
            Hit.Distance, Hit.ImpactNormal.X, Hit.ImpactNormal.Y, Hit.ImpactNormal.Z, Hit.bStartPenetrating ? 1 : 0);

    if (!Dir.IsNearlyZero() && World->LineTraceSingleByChannel(Hit, At + FVector(0, 0, -67), At + FVector(0, 0, -67) + Dir * 150.f, ECC_Pawn, Solid))
        Low = FString::Printf(TEXT("%s/%s at_cm=%.0f"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("none"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("none"), Hit.Distance);
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICELOOK held officer=%s preset=%d at=(%.0f,%.0f,%.0f) moved_cm=%.1f goal=(%.0f,%.0f) to_goal_cm=%.0f wants_to_move=%d to_player_cm=%.0f player=%s searching=%d last_known=(%.0f,%.0f) wanted=%d contact_s=%.2f sight=%s ahead=%s low=%s t=%.2f"),
        *Ped.GetName(), Ped.GetRosterIndex(), At.X, At.Y, At.Z, Moved, Goal.X, Goal.Y, ToGoal, ToGoal > 115.f ? 1 : 0, ToPlayer, Pawn == Hero ? TEXT("on_foot") : TEXT("in_vehicle"),
        Hero->IsSearching() ? 1 : 0, Hero->GetLastKnownPosition().X, Hero->GetLastKnownPosition().Y, Hero->GetWantedLevel(), Contact, *Sight, *Ahead, *Low, Now);
}
