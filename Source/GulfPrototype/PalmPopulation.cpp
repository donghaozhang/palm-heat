#include "PalmPopulation.h"
#include "PalmAction.h"
#include "PalmCrowd.h"
#include "PalmFear.h"
#include "PalmPed.h"
#include "PalmPoliceLook.h"
#include "PalmReact.h"
#include "PalmSound.h"
#include "GulfCharacter.h"
#include "PHPedMap.h"

#include "PalmMapBeachWk.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/SkeletalMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

namespace
{
struct FMark { uint8 Kind; float X,Y,Z,Yaw; };
const FMark Markers[] = {
#include "PalmPopulationSpots.inl"
};
int32 RosterIndex(int32 Ordinal, int32 Total)
{

    return Total>=60 ? (Ordinal<60 ? ((Ordinal+1)*17)%60 : Ordinal) : Ordinal;
}
int32 KindFor(EPalmRole Role)
{
    switch(Role)
    {
        case EPalmRole::Vendor:return 7;
        case EPalmRole::Lifeguard:return 12;
        case EPalmRole::Musician:return 14;
        case EPalmRole::Waiter:return 13;
        case EPalmRole::Beachgoer:return 4;
        case EPalmRole::Officer:case EPalmRole::Swat:return 15;
        default:return 2;
    }
}
EPalmRole RoleFor(int32 I)
{

    if (PalmBeachWalk::Active()) return PalmBeachWalk::RoleFor(I);

    if (I==16 || I==46) return EPalmRole::Swat;
    if (I%9==3) return EPalmRole::Officer;
    if (I%12==1) return EPalmRole::Vendor;
    if (I%23==9) return EPalmRole::Lifeguard;
    if (I%19==11) return EPalmRole::Waiter;
    if (I%27==14) return EPalmRole::Musician;
    if (I%4==2) return EPalmRole::Beachgoer;
    return EPalmRole::Resident;
}

void RosterSpot(int32 I,EPalmRole Role,FVector& P,FVector& Along)
{

    if (PalmBeachWalk::Active()) { PalmBeachWalk::RosterSpot(I,Role,P,Along); return; }

    if (I<7 || (Role==EPalmRole::Resident && I%3!=0))
    {

        const float Sidewalks[]={-765.f,745.f,-9440.f,-10800.f,-16800.f,3220.f};
        if (I<7) P=FVector(2670.f+I*255.f,(I%3==2?745.f:-765.f)+(I%2)*52.f,15.f);
        else P=FVector(((I*3919)%33300)-16500.f,Sidewalks[I%UE_ARRAY_COUNT(Sidewalks)],15.f);
        Along=FVector(I%2?1.f:-1.f,0,0);
    }
    else
    {
        const int32 Kind=KindFor(Role);
        TArray<int32,TInlineAllocator<160>> Choices;
        for (int32 J=0;J<UE_ARRAY_COUNT(Markers);++J) if (Markers[J].Kind==Kind) Choices.Add(J);

        if (Choices.IsEmpty()) for (int32 J=0;J<UE_ARRAY_COUNT(Markers);++J) if (Markers[J].Kind==2) Choices.Add(J);
        const FMark& M=Markers[Choices[(I*11+I/8)%Choices.Num()]];
        Along=FRotator(0,M.Yaw,0).Vector();
        P=FVector(M.X,M.Y,M.Z)+Along*(Role==EPalmRole::Beachgoer?110.f:85.f);
    }
}

void HeroMeshes(const AGulfCharacter* Hero,TArray<FSoftObjectPath>& Out)
{
    if (!Hero) return;
    TInlineComponentArray<USkeletalMeshComponent*> Bodies(Hero);
    for (const USkeletalMeshComponent* Body:Bodies)
        if (Body && Body->IsVisible() && Body->GetSkeletalMeshAsset()) Out.AddUnique(FSoftObjectPath(Body->GetSkeletalMeshAsset()));
}
bool IsHeroLook(const AGulfCharacter* Hero,const TArray<FSoftObjectPath>& Meshes,int32 Preset)
{
    if (!Hero) return false;
    if (Preset==Hero->GetPresetIndex()) return true;
    const FGulfPreset* Look=GetDefault<AGulfCharacter>()->GetConfiguredPreset(Preset);
    return Look && !Look->Asset.IsNull() && Meshes.Contains(Look->Asset.ToSoftObjectPath());
}

int32 OtherLook(int32 I,int32 Total,const AGulfCharacter* Hero,const TArray<FSoftObjectPath>& Meshes,int32& Wearer,float& ApartCm)
{
    const AGulfCharacter* Roster=GetDefault<AGulfCharacter>();
    FVector Mine,Dir;
    RosterSpot(I,RoleFor(I),Mine,Dir);
    int32 Best=INDEX_NONE;
    for (int32 Pass=0;Pass<2 && Best==INDEX_NONE;++Pass)
    {
        float BestSq=-1.f;
        for (int32 J=0;J<(Pass==0?I:Total);++J)
        {
            if (J==I) continue;
            const int32 Preset=RosterIndex(J,Total);
            const FGulfPreset* Look=Roster->GetConfiguredPreset(Preset);
            if (!Look || Look->Asset.IsNull() || (Pass==0 && !Look->Asset.IsValid()) || IsHeroLook(Hero,Meshes,Preset)) continue;
            FVector Theirs;
            RosterSpot(J,RoleFor(J),Theirs,Dir);
            const float Sq=FVector::DistSquared2D(Mine,Theirs);
            if (Sq>BestSq) { BestSq=Sq; Best=Preset; Wearer=J; }
        }
        if (Best!=INDEX_NONE) ApartCm=FMath::Sqrt(BestSq);
    }
    return Best;
}

float WayExtent(EPalmRole Role,int32 Preset)
{
    if (Role==EPalmRole::Vendor || Role==EPalmRole::Lifeguard || Role==EPalmRole::Musician) return 0.f;
    return Role==EPalmRole::Waiter?220.f:Role==EPalmRole::Beachgoer?340.f:680.f+(Preset%5)*73.f;
}
bool OnRoadway(const FVector& P,float Margin)
{

    for (int32 A=-1;A<=1;++A) for (int32 B=-1;B<=1;++B)
        if (PHPedMap::IsCarriageway(float(P.Y+A*Margin)*.01f,float(P.X+B*Margin)*.01f)) return true;
    return false;
}

float WayOnRoad(const FVector& Home,const FVector& Along,float Extent,float Margin)
{
    if (Extent<=0.f) return OnRoadway(Home,Margin)?1.f:0.f;
    const int32 N=FMath::CeilToInt32(2.f*Extent/10.f);
    int32 On=0;
    for (int32 K=0;K<=N;++K) if (OnRoadway(Home+Along*(-Extent+2.f*Extent*K/N),Margin)) ++On;
    return On*2.f*Extent/N;
}

int32 ClearOfRoads(int32 I,int32 Preset,EPalmRole Role,FVector& P,FVector& Along)
{
    constexpr float kBody=45.f, kSlide=250.f;
    const float Extent=WayExtent(Role,Preset);
    if (WayOnRoad(P,Along,Extent,kBody)<=0.f) return 0;
    const FVector Was=P, WasAlong=Along;
    const float OnRoad=WayOnRoad(Was,WasAlong,Extent,0.f);
    FString How=TEXT("kept");
    bool bDone=false;

    for (float S=10.f;S<=kSlide && Extent>0.f && !bDone;S+=10.f)
        for (const float Sign:{-1.f,1.f})
            if (!bDone && WayOnRoad(Was+WasAlong*(S*Sign),WasAlong,Extent,kBody)<=0.f) { P=Was+WasAlong*(S*Sign); How=TEXT("slid_back_along_its_own_line"); bDone=true; }

    if (!bDone)
    {
        FVector Home,Dir; FString Lane;
        if (FPalmCrowd::SidewalkFor(Was,WasAlong,Extent,Home,Dir,Lane) && WayOnRoad(Home,Dir,Extent,kBody)<=0.f) { P=Home; Along=Dir; How=TEXT("laid_along_")+Lane; bDone=true; }
    }
    FPalmCrowd::Say(FString::Printf(TEXT("PALM_PEOPLE no_road_way walker=%d preset=%d role=%d way_cm=%.0f on_carriageway_cm=%.0f how=%s from=(%.0f,%.0f) yaw=%.0f to=(%.0f,%.0f) yaw=%.0f moved_cm=%.0f"),
        I,Preset,int32(Role),2.f*Extent,OnRoad,*How,Was.X,Was.Y,WasAlong.Rotation().Yaw,P.X,P.Y,Along.Rotation().Yaw,FVector::Dist2D(Was,P)));
    return bDone?1:-1;
}
}

APalmPopulation::APalmPopulation() { PrimaryActorTick.bCanEverTick=true; }
APalmPopulation* APalmPopulation::Find(UWorld* World)
{
    if (World) { TActorIterator<APalmPopulation> It(World); if (It) return *It; }
    return nullptr;
}
APalmPopulation* APalmPopulation::SpawnPopulation(UWorld* World)
{
    if (!World) return nullptr;
    if (auto* Existing=Find(World)) return Existing;

    PalmBeachWalk::Begin(World);

    return World->SpawnActor<APalmPopulation>();
}
APalmPed* APalmPopulation::Closest(const FVector& Position,float Radius) const
{
    APalmPed* Best=nullptr;
    float BestDist=FMath::Square(Radius);
    for (APalmPed* Ped:People) if (IsValid(Ped) && Ped->IsAvailable() && !FPalmCrowd::IsAway(Ped))
    {
        const float D=FVector::DistSquared(Ped->GetActorLocation(),Position);
        if (D<BestDist) { BestDist=D; Best=Ped; }
    }
    return Best;
}
APalmPed* APalmPopulation::Invite(int32 Preset,EPalmRole Role,const FVector& Place,const FVector& Way)
{
    const FGulfPreset* Look=GetDefault<AGulfCharacter>()->GetConfiguredPreset(Preset);
    if (!Hero.IsValid() || !Look || !Look->Asset.IsValid()) return nullptr;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Ped=GetWorld()->SpawnActor<APalmPed>(Place,Way.Rotation(),Params);
    if (Ped && Ped->InitializePed(Preset,Role,Way,Hero.Get())) { People.Add(Ped); return Ped; }
    if (Ped) Ped->Destroy();
    return nullptr;
}
void APalmPopulation::BroadcastAlarm(const FVector& Point)
{
    if (UPalmReact* const React=UPalmReact::Of(GetWorld())) React->Happened(Point,TEXT("alarm"));
    UPalmFear* const Fear=UPalmFear::IsOn()?UPalmFear::Of(GetWorld()):nullptr;
    if (Fear) Fear->Heard(Point);       // it tells them one after the other
    TArray<APalmPed*,TInlineAllocator<48>> Frightened;
    for (APalmPed* Ped:People) if (IsValid(Ped) && !FPalmCrowd::IsAway(Ped))
    {
        const double Away=FVector::DistSquared2D(Ped->GetActorLocation(),Point);
        if (Away>=FMath::Square(3800.)) continue;
        if (!Fear) Ped->Alarm(Point);
        if (Away<FMath::Square(2600.) && Ped->IsAvailable() && !Ped->IsOfficer()) Frightened.Add(Ped);
    }

    // Shots follow each other faster than people scream: two or three of the closest at a time, one after the other.
    const double Now=GetWorld()->GetTimeSeconds();
    if (Now<NextScream || Frightened.IsEmpty()) return;
    NextScream=Now+1.6;
    Frightened.Sort([&Point](const APalmPed& A,const APalmPed& B) { return FVector::DistSquared2D(A.GetActorLocation(),Point)<FVector::DistSquared2D(B.GetActorLocation(),Point); });
    int32 Heard=0;
    float Delay=FMath::FRandRange(.05f,.25f);
    for (int32 I=0; I<Frightened.Num() && Heard<(Frightened.Num()<6?2:3); ++I) if (Frightened[I]->Scream(Delay))
    {
        ++Heard;
        Delay+=FMath::FRandRange(.35f,.6f);
    }
    const bool bPanic=Frightened.Num()>=8 && Now>=NextPanic;
    if (bPanic)
    {
        NextPanic=Now+9.;
        UPalmSound::Play(this,TEXT("ped_panic"),Frightened[Frightened.Num()/2]->GetActorLocation(),.3f);
    }
    if (Heard || bPanic) UE_LOG(LogTemp,Display,TEXT("PALM_PANIC frightened=%d screams=%d crowd=%d"),Frightened.Num(),Heard,bPanic?1:0);
}
bool APalmPopulation::MayShout()
{
    const double Now=GetWorld()->GetTimeSeconds();
    if (Now<NextShout) return false;
    NextShout=Now+FMath::FRandRange(4.f,7.f);
    return true;
}
void APalmPopulation::PlacePickups()
{

    if (PalmBeachWalk::Active()) { PalmBeachWalk::PlacePickups(GetWorld()); return; }

    struct FPick { const TCHAR* Type; FVector P; };
    const FPick Places[]={
        {TEXT("cash"),{3950,-760,15}}, {TEXT("ammo"),{7400,-760,15}}, {TEXT("medkit"),{-16900,-9600,15}},
        {TEXT("vest"),{16700,-9600,15}}, {TEXT("ammo"),{14400,3200,35}}, {TEXT("cash"),{15100,7500,230}},
        {TEXT("medkit"),{400,6600,30}}, {TEXT("cash"),{18300,-16700,30}}};
    for (const auto& Entry:Places)
        if (auto* Pickup=GetWorld()->SpawnActor<APalmPickup>(PalmAction::Floor(GetWorld(),Entry.P,58.f),FRotator::ZeroRotator))
            Pickup->SetItem(FName(Entry.Type));
}
void APalmPopulation::SpawnOne()
{
    const int32 Total=GetDefault<AGulfCharacter>()->GetPresetCount();
    if (!Hero.IsValid() || NextIndex>=Total) return;
    const int32 I=NextIndex++;

    int32 Preset=RosterIndex(I,Total);
    EPalmRole Role=RoleFor(I);
    FVector P,Along;
    RosterSpot(I,Role,P,Along);

    const bool bNoHeroLook=FPalmCrowd::NoHeroLook();
    if (bNoHeroLook)
    {
        TArray<FSoftObjectPath> Meshes;
        HeroMeshes(Hero.Get(),Meshes);
        if (IsHeroLook(Hero.Get(),Meshes,Preset))
        {
            int32 Wearer=INDEX_NONE;
            float Apart=0.f;
            const int32 Other=OtherLook(I,Total,Hero.Get(),Meshes,Wearer,Apart);
            const FGulfPreset* Was=GetDefault<AGulfCharacter>()->GetConfiguredPreset(Preset);
            const FGulfPreset* Now=GetDefault<AGulfCharacter>()->GetConfiguredPreset(Other);
            FPalmCrowd::Say(FString::Printf(TEXT("PALM_PEOPLE no_hero_look walker=%d preset=%d mesh=%s is_the_players new_preset=%d new_mesh=%s its_walker=%d apart_m=%.0f at=(%.0f,%.0f)"),
                I,Preset,Was?*Was->Asset.GetAssetName():TEXT("none"),Other,Now?*Now->Asset.GetAssetName():TEXT("none"),Wearer,Apart*.01f,P.X,P.Y));
            if (Other!=INDEX_NONE) { Preset=Other; ++LooksChanged; }
        }
    }

    const bool bNoRoadWay=FPalmCrowd::NoRoadWay() && !PalmBeachWalk::Active();

    if (bNoRoadWay)
    {
        const int32 Cleared=ClearOfRoads(I,Preset,Role,P,Along);
        if (Cleared>0) ++WaysMoved; else if (Cleared<0) ++WaysKept;
    }
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
    auto* Ped=GetWorld()->SpawnActor<APalmPed>(PalmAction::Floor(GetWorld(),P,94.f),Along.Rotation(),Params);
    if (Ped && Ped->InitializePed(Preset,Role,Along,Hero.Get())) People.Add(Ped);
    else if (Ped) Ped->Destroy();

    if (PalmBeachWalk::Active())
    {
        PalmBeachWalk::Made(I,Role,People.Num() && People.Last()==Ped?Ped:nullptr);
        if (NextIndex==Total) PalmBeachWalk::RosterEnded(GetWorld(),Total);
    }

    if (NextIndex==Total && bNoRoadWay)
        FPalmCrowd::Say(FString::Printf(TEXT("PALM_PEOPLE no_road_way state=done walkers=%d ways_moved=%d ways_still_on_a_carriageway=%d"),People.Num(),WaysMoved,WaysKept));
    if (NextIndex==Total) UE_LOG(LogTemp,Display,TEXT("Palm Heat population: %d NPCs, %d configured character presets"),People.Num(),Total);
    if (NextIndex==Total) PalmPoliceLook::RosterDone();
    if (NextIndex==Total && bNoHeroLook)
    {

        TArray<FSoftObjectPath> Meshes;
        HeroMeshes(Hero.Get(),Meshes);
        int32 Wearing=0;
        for (const APalmPed* Each:People) if (IsValid(Each))
        {
            TArray<FSoftObjectPath> Theirs;
            TInlineComponentArray<USkeletalMeshComponent*> Bodies(Each);
            for (const USkeletalMeshComponent* Body:Bodies)
                if (Body && Body->IsVisible() && Body->GetSkeletalMeshAsset()) Theirs.AddUnique(FSoftObjectPath(Body->GetSkeletalMeshAsset()));
            bool bSame=Each->GetRosterIndex()==Hero->GetPresetIndex();
            for (const FSoftObjectPath& Mesh:Theirs) bSame=bSame || Meshes.Contains(Mesh);
            if (bSame) ++Wearing;
        }
        FPalmCrowd::Say(FString::Printf(TEXT("PALM_PEOPLE no_hero_look state=done walkers=%d changed=%d wear_the_players_look=%d player_preset=%d player_mesh=%s"),
            People.Num(),LooksChanged,Wearing,Hero->GetPresetIndex(),Meshes.Num()?*Meshes[0].GetAssetName():TEXT("none")));
    }
}
void APalmPopulation::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!Hero.IsValid()) { TActorIterator<AGulfCharacter> It(GetWorld()); if (It) Hero=*It; }
    if (!Hero.IsValid()) return;

    if (PalmBeachWalk::Active() && !PalmBeachWalk::Ready(GetWorld())) return;

    if (!bPickupsReady) { PlacePickups(); bPickupsReady=true; }
    SpawnTick(Dt);

    if (PalmBeachWalk::Active())
    {
        for (int32 More=0;More<3 && PalmBeachWalk::Hurry(GetWorld(),NextIndex);++More) SpawnTick(0.f);
        PalmBeachWalk::Tick(GetWorld(),People,Hero.Get(),Dt);
        ExtraMade=FPalmCrowd::ExtraWanted();
    }

    bool bRosterDone=NextIndex>=GetDefault<AGulfCharacter>()->GetPresetCount();
    if (bRosterDone && ExtraMade<FPalmCrowd::ExtraWanted())
    {
        bRosterDone=false;
        ExtraClock-=Dt;
        if (ExtraClock<=0.f) { SpawnExtra(); ExtraClock=.18f; }
    }
    FPalmCrowd::Tick(GetWorld(),People,Hero.Get(),Dt,bRosterDone);
}
void APalmPopulation::SpawnExtra()
{

    const auto* Roster=GetDefault<AGulfCharacter>();
    const int32 K=ExtraMade++;
    const int32 Preset=FPalmCrowd::ExtraPreset(K,Roster->GetPresetCount(),Hero.IsValid()?Hero->GetPresetIndex():INDEX_NONE);
    const FGulfPreset* Look=Roster->GetConfiguredPreset(Preset);
    if (!Look || !Look->Asset.IsValid()) return;
    const FVector P(((K*3919+1777)%33300)-16500.f,-16800.f,15.f);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
    auto* Ped=GetWorld()->SpawnActor<APalmPed>(PalmAction::Floor(GetWorld(),P,94.f),FRotator::ZeroRotator,Params);
    if (Ped && Ped->InitializePed(Preset,EPalmRole::Resident,FVector::ForwardVector,Hero.Get())) { People.Add(Ped); FPalmCrowd::NoteExtra(Ped); }
    else if (Ped) Ped->Destroy();
}
void APalmPopulation::EndPlay(const EEndPlayReason::Type Reason)
{
    FPalmCrowd::Reset();
    PalmPoliceLook::Reset();

    PalmBeachWalk::End();

    Super::EndPlay(Reason);
}
FString APalmPopulation::GetPeopleState() const { return FPalmCrowd::Describe(); }
FString APalmPopulation::GetPeopleRows() const { return FPalmCrowd::Rows(); }
void APalmPopulation::SpawnTick(float Dt)
{

    SpawnClock-=Dt;
    const auto* Roster = GetDefault<AGulfCharacter>();
    const int32 Total = Roster->GetPresetCount();
    if (SpawnClock<=0.f && NextIndex<Total)
    {

        if (PalmBeachWalk::Active())
        {
            while (NextIndex<Total && !PalmBeachWalk::Makes(NextIndex)) ++NextIndex;
            if (NextIndex>=Total)
            {
                PalmBeachWalk::RosterEnded(GetWorld(),Total);
                UE_LOG(LogTemp,Display,TEXT("Palm Heat population: %d NPCs, %d configured character presets"),People.Num(),Total);
                PalmPoliceLook::RosterDone();
                return;
            }
        }

        const int32 Index = RosterIndex(NextIndex,Total);
        const FGulfPreset* Preset = Roster->GetConfiguredPreset(Index);
        if (Preset && !Preset->Asset.IsValid() && !PendingAppearance.IsValid())
        {
            PendingAppearance = UAssetManager::GetStreamableManager().RequestAsyncLoad(Preset->Asset.ToSoftObjectPath());
        }
        if (PendingAppearance.IsValid() && !PendingAppearance->HasLoadCompleted()) return;
        if (Preset && Preset->Asset.IsValid()) SpawnOne();
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("Palm Heat could not load NPC roster index %d"), Index);
            ++NextIndex;
        }
        PendingAppearance.Reset();
        SpawnClock=.18f;

        if (PalmBeachWalk::Active() && PalmBeachWalk::Hurry(GetWorld(),NextIndex)) SpawnClock=0.f;

    }
}
