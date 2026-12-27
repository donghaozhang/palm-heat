#include "PalmWeaponFit.h"
#include "PalmPierArms.h"
#include "PalmArmoryStock.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
    TAutoConsoleVariable<int32> CVarPalmWeaponFit(TEXT("palm.WeaponFit"), 0,
        TEXT("0: every weapon mesh sits on the hand bone at zero offset, turned (0,90,0), its longest side a fixed length (the build without this part). ")
        TEXT("1: its grip lies in his closed hand, its barrel along the hand's aiming direction, its length the real weapon's; while he aims it turns to the shot's line. ")
        TEXT("Rows: Config/DefaultPalmWeaponFit.ini, palm.WeaponFit.Row, palm.WeaponFit.Reload."),
        ECVF_Default);
    TAutoConsoleVariable<int32> CVarPalmWeaponFitHold(TEXT("palm.WeaponFit.Hold"), 0,
        TEXT("A test aid. 1: the point the weapon turns to is kept as it is (for a still through a camera that is not his own)."),
        ECVF_Default);

    struct FWfRow
    {
        TMap<FString, FString> Keys;
        float Len = 0.f;
        FVector Fwd = FVector::ForwardVector, Top = FVector::UpVector;
        float GripAlong = .25f, GripDown = .7f, GripSide = 0.f, BoreDown = .2f;
        FVector Palm = FVector::ZeroVector;
        FVector Barrel = FVector::ForwardVector, Sights = FVector::UpVector;
        FRotator Trim = FRotator::ZeroRotator;
        FVector Nudge = FVector::ZeroVector;
        float Point = 1.f;
        float Pivot = 0.f;
    };

    struct FWfHeld
    {
        TWeakObjectPtr<AGulfCharacter> Hero;
        TWeakObjectPtr<UStaticMeshComponent> Comp;
        TWeakObjectPtr<USkeletalMeshComponent> Body;
        FString Id;
        FTransform Hip = FTransform::Identity;
        FVector Grip = FVector::ZeroVector, Muzzle = FVector::ZeroVector, Fwd = FVector::ForwardVector;
        float Point = 1.f;
        float Alpha = 0.f;
        double PointUntil = -1.;
        FVector Target = FVector::ZeroVector;
        bool bTarget = false, bTurned = false;
    };

    bool GWfRead = false, GWfTicking = false;
    const TCHAR* GWfFrom = TEXT("code");
    int32 GWfValue = 0;
    FName GWfBone(TEXT("hand_r"));
    float GWfTurnIn = .10f, GWfTurnOut = .22f, GWfHipShotSeconds = .45f, GWfHipShotMaxDeg = 50.f, GWfLaunchMaxDeg = 25.f;
    TMap<FString, FWfRow> GWfRows;
    TArray<FWfHeld> GWfHeld;
    const TCHAR* const GWfIds[] = {TEXT("pistol"), TEXT("revolver"), TEXT("smg"), TEXT("rifle"), TEXT("shotgun"), TEXT("rpg"), TEXT("grenade")};

    bool WfVector(const FString& Text, FVector& Out)
    {
        TArray<FString> Parts;
        Text.ParseIntoArray(Parts, TEXT(","));
        if (Parts.Num() != 3) return false;
        Out = FVector(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2]));
        return true;
    }

    bool WfAxis(const FString& Text, FVector& Out)
    {
        if (Text.Len() != 2) return false;
        const double Sign = Text[0] == TEXT('-') ? -1. : 1.;
        const TCHAR Letter = FChar::ToUpper(Text[1]);
        if (Letter == TEXT('X')) Out = FVector(Sign, 0., 0.);
        else if (Letter == TEXT('Y')) Out = FVector(0., Sign, 0.);
        else if (Letter == TEXT('Z')) Out = FVector(0., 0., Sign);
        else return false;
        return true;
    }

    void WfTokens(const FString& Line, TMap<FString, FString>& Keys)
    {
        TArray<FString> Parts;
        Line.ParseIntoArrayWS(Parts);
        for (const FString& Part : Parts)
        {
            FString Key, Text;
            if (Part.Split(TEXT("="), &Key, &Text) && !Key.IsEmpty()) Keys.Add(Key.ToLower(), Text);
        }
    }

    void WfParse(FWfRow& Row)
    {
        auto Number = [&Row](const TCHAR* Key, float& Out, float Low, float High)
        {
            if (const FString* Text = Row.Keys.Find(FString(Key))) Out = FMath::Clamp(FCString::Atof(**Text), Low, High);
        };
        auto Vector = [&Row](const TCHAR* Key, FVector& Out)
        {
            FVector Read;
            if (const FString* Text = Row.Keys.Find(FString(Key))) if (WfVector(*Text, Read)) Out = Read;
        };
        Number(TEXT("len"), Row.Len, 0.f, 300.f);
        Number(TEXT("gripalong"), Row.GripAlong, -.5f, 1.5f);
        Number(TEXT("gripdown"), Row.GripDown, -.5f, 1.5f);
        Number(TEXT("gripside"), Row.GripSide, -30.f, 30.f);
        Number(TEXT("boredown"), Row.BoreDown, 0.f, 1.f);
        Number(TEXT("point"), Row.Point, 0.f, 1.f);
        Number(TEXT("pivot"), Row.Pivot, 0.f, 1.f);
        if (const FString* Text = Row.Keys.Find(FString(TEXT("fwd")))) WfAxis(*Text, Row.Fwd);
        if (const FString* Text = Row.Keys.Find(FString(TEXT("top")))) WfAxis(*Text, Row.Top);
        if (FMath::Abs(FVector::DotProduct(Row.Fwd, Row.Top)) > .5) Row.Top = FMath::Abs(Row.Fwd.Z) > .5 ? FVector(1., 0., 0.) : FVector(0., 0., 1.);
        Vector(TEXT("palm"), Row.Palm);
        Vector(TEXT("barrel"), Row.Barrel);
        Vector(TEXT("sights"), Row.Sights);
        Vector(TEXT("nudge"), Row.Nudge);
        FVector Turn;
        if (const FString* Text = Row.Keys.Find(FString(TEXT("trim")))) if (WfVector(*Text, Turn)) Row.Trim = FRotator(Turn.X, Turn.Y, Turn.Z);
        if (Row.Barrel.IsNearlyZero()) Row.Barrel = FVector::ForwardVector;
        if (Row.Sights.IsNearlyZero() || FMath::Abs(FVector::DotProduct(Row.Barrel.GetSafeNormal(), Row.Sights.GetSafeNormal())) > .98)
            Row.Sights = FMath::Abs(Row.Barrel.GetSafeNormal().Z) > .7 ? FVector(1., 0., 0.) : FVector(0., 0., 1.);
    }

    void WfLoadRows()
    {
        GWfRows.Reset();
        FConfigFile Ini;
        Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmWeaponFit.ini"));
        FString Text;
        if (Ini.GetString(TEXT("PalmWeaponFit"), TEXT("Bone"), Text) && !Text.TrimStartAndEnd().IsEmpty()) GWfBone = FName(*Text.TrimStartAndEnd());
        float Number = 0.f;
        if (Ini.GetFloat(TEXT("PalmWeaponFit"), TEXT("TurnIn"), Number)) GWfTurnIn = FMath::Clamp(Number, .01f, 2.f);
        if (Ini.GetFloat(TEXT("PalmWeaponFit"), TEXT("TurnOut"), Number)) GWfTurnOut = FMath::Clamp(Number, .01f, 2.f);
        if (Ini.GetFloat(TEXT("PalmWeaponFit"), TEXT("HipShotSeconds"), Number)) GWfHipShotSeconds = FMath::Clamp(Number, 0.f, 5.f);
        if (Ini.GetFloat(TEXT("PalmWeaponFit"), TEXT("HipShotMaxDeg"), Number)) GWfHipShotMaxDeg = FMath::Clamp(Number, 0.f, 180.f);
        if (Ini.GetFloat(TEXT("PalmWeaponFit"), TEXT("LaunchMaxDeg"), Number)) GWfLaunchMaxDeg = FMath::Clamp(Number, 0.f, 180.f);
        FString Shared;
        Ini.GetString(TEXT("PalmWeaponFit"), TEXT("Hand"), Shared);
        for (const TCHAR* Id : GWfIds)
        {
            if (!Ini.GetString(TEXT("PalmWeaponFit"), Id, Text)) continue;
            FWfRow Row;
            WfTokens(Shared, Row.Keys);
            WfTokens(Text, Row.Keys);
            WfParse(Row);
            GWfRows.Add(FString(Id), Row);
        }
    }

    FWfHeld* WfFind(const UStaticMeshComponent* Comp)
    {
        return GWfHeld.FindByPredicate([Comp](const FWfHeld& Held) { return Held.Comp.Get() == Comp; });
    }

    void WfForget(const UStaticMeshComponent* Comp)
    {
        GWfHeld.RemoveAll([Comp](const FWfHeld& Held) { return Held.Comp.Get() == Comp || !Held.Comp.IsValid(); });
    }

    // Both views use the same end of the same mesh. Local height is in
    // centimetres for the five commissioned side-rack models.
    constexpr double PierBore[] = {6.75,6.4,7.16,7.,6.72};
    static_assert(UE_ARRAY_COUNT(PierBore)==PalmArmory::Guns-PalmArmory::Classics);

    void WfSolve(FWfHeld& Held, const FWfRow& Row, const UStaticMesh& Mesh)
    {
        const FBoxSphereBounds Box = Mesh.GetBounds();
        const FVector F = Row.Fwd, U = Row.Top, S = FVector::CrossProduct(U, F);
        const double HalfF = FVector::DotProduct(Box.BoxExtent, F.GetAbs()), HalfU = FVector::DotProduct(Box.BoxExtent, U.GetAbs());
        const double Scale = double(Row.Len) / FMath::Max(1., HalfF * 2.);
        Held.Fwd = F;
        Held.Point = Row.Point;
        Held.Grip = (Row.Pivot > 0.f ? FVector::ZeroVector : Box.Origin + F * ((double(Row.GripAlong) * 2. - 1.) * HalfF) + U * ((1. - double(Row.GripDown) * 2.) * HalfU))
            + S * (double(Row.GripSide) / Scale);
        Held.Muzzle = Box.Origin + F * HalfF + U * ((1. - double(Row.BoreDown) * 2.) * HalfU);
        const FQuat MeshAxes = FRotationMatrix::MakeFromXZ(F, U).ToQuat();
        const FQuat InHand = FRotationMatrix::MakeFromXZ(Row.Barrel.GetSafeNormal(), Row.Sights.GetSafeNormal()).ToQuat() * Row.Trim.Quaternion();
        const FQuat Turn = InHand * MeshAxes.Inverse();
        const FVector Place = Row.Palm + InHand.RotateVector(Row.Nudge) - Turn.RotateVector(Held.Grip * Scale);
        Held.Hip = FTransform(Turn, Place, FVector(Scale));
    }

    bool WfDelta(FWfHeld& Held, FTransform& OutPose, FVector& OutGrip, FQuat& OutDelta)
    {
        const AGulfCharacter* Hero = Held.Hero.Get();
        const USkeletalMeshComponent* Body = Held.Body.Get();
        const AController* Pilot = Hero ? Hero->GetController() : nullptr;
        UWorld* World = Hero ? Hero->GetWorld() : nullptr;
        if (!Body || !Pilot || !World) return false;
        OutPose = Held.Hip * Body->GetSocketTransform(GWfBone, RTS_World);
        OutGrip = OutPose.TransformPosition(Held.Grip);
        const FVector Barrel = OutPose.TransformVectorNoScale(Held.Fwd).GetSafeNormal();
        if (!Held.bTarget || CVarPalmWeaponFitHold.GetValueOnGameThread() == 0)
        {
            FVector Eye;
            FRotator Look;
            Pilot->GetPlayerViewPoint(Eye, Look);
            const FVector Dir = Look.Vector();

            const double Least = FMath::Max(0., FVector::DotProduct(OutGrip - Eye, Dir)) + 250.;
            double Far = 11500.;
            FHitResult Hit;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmWeaponFit), false, Hero);
            if (World->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * 11500., ECC_Visibility, Params)) Far = Hit.Distance;
            Held.Target = Eye + Dir * FMath::Max(Least, Far);
            Held.bTarget = true;
        }
        const FVector Off = OutPose.TransformVector(Held.Muzzle - Held.Grip);
        const FVector Across = Off - Barrel * FVector::DotProduct(Off, Barrel);
        OutDelta = FQuat::Identity;
        for (int32 Pass = 0; Pass < 3; ++Pass)
        {
            const FVector Want = (Held.Target - (OutGrip + OutDelta.RotateVector(Across))).GetSafeNormal();
            if (Want.IsNearlyZero()) break;
            OutDelta = FQuat::FindBetweenNormals(Barrel, Want);
        }
        return true;
    }

    void WfPoint(FWfHeld& Held, float Dt, bool bSnap)
    {
        UStaticMeshComponent* Comp = Held.Comp.Get();
        const AGulfCharacter* Hero = Held.Hero.Get();
        if (!Comp || !Hero) return;
        const UWorld* World = Hero->GetWorld();
        const double Now = World ? World->GetTimeSeconds() : 0.;
        const bool bWant = Held.Point > 0.f && !Hero->IsDead() && !Hero->IsReloading() && (Hero->IsAiming() || Now < Held.PointUntil);
        if (!bSnap && Held.Id == TEXT("rpg") && Hero->GetLauncherFireTime() >= 0.
            && Now - Hero->GetLauncherFireTime() < .44) return;
        const float Goal = bWant ? 1.f : 0.f;
        if (bSnap) Held.Alpha = Goal;
        else if (Dt > 0.f) Held.Alpha = FMath::FInterpConstantTo(Held.Alpha, Goal, Dt, 1.f / FMath::Max(.01f, Goal > Held.Alpha ? GWfTurnIn : GWfTurnOut));
        FTransform Pose;
        FVector Grip;
        FQuat Delta;
        if (Held.Alpha <= 0.f || !WfDelta(Held, Pose, Grip, Delta))
        {
            if (Held.bTurned) { Comp->SetRelativeTransform(Held.Hip); Held.bTurned = false; }
            if (Held.Alpha <= 0.f) Held.bTarget = false;
            return;
        }
        const FQuat Turn = FQuat::Slerp(FQuat::Identity, Delta, Held.Alpha) * Pose.GetRotation();
        const FVector At = Grip - Turn.RotateVector(Held.Grip * Pose.GetScale3D());
        Comp->SetWorldLocationAndRotation(At, Turn);
        Held.bTurned = true;
    }

    void WfTick(UWorld* World, ELevelTick, float Dt)
    {
        for (int32 Index = GWfHeld.Num() - 1; Index >= 0; --Index)
        {
            FWfHeld& Held = GWfHeld[Index];
            if (!Held.Comp.IsValid() || !Held.Hero.IsValid()) { GWfHeld.RemoveAtSwap(Index); continue; }
            if (Held.Hero->GetWorld() == World) WfPoint(Held, Dt, false);
        }
    }

    void WfReadStart();

    void WfRowCommand(const TArray<FString>& Args)
    {
        if (!GWfRead) WfReadStart();
        if (Args.Num() < 1) return;
        const FString Id = Args[0].ToLower();
        FWfRow& Row = GWfRows.FindOrAdd(Id);
        for (int32 Index = 1; Index < Args.Num(); ++Index) WfTokens(Args[Index], Row.Keys);
        WfParse(Row);
        FString Said;
        for (const TPair<FString, FString>& Pair : Row.Keys) Said += FString::Printf(TEXT(" %s=%s"), *Pair.Key, *Pair.Value);
        UE_LOG(LogTemp, Display, TEXT("PALM_WFIT row id=%s%s"), *Id, *Said);
        FPalmWeaponFit::RefitAll();
    }

    void WfReloadCommand()
    {
        if (!GWfRead) WfReadStart();
        WfLoadRows();
        UE_LOG(LogTemp, Display, TEXT("PALM_WFIT reload rows=%d bone=%s"), GWfRows.Num(), *GWfBone.ToString());
        FPalmWeaponFit::RefitAll();
    }

    FAutoConsoleCommand CmdPalmWeaponFitRow(TEXT("palm.WeaponFit.Row"),
        TEXT("palm.WeaponFit.Row <id> key=value ...: change values of one weapon's row for this session (the keys of Config/DefaultPalmWeaponFit.ini)."),
        FConsoleCommandWithArgsDelegate::CreateStatic(&WfRowCommand));
    FAutoConsoleCommand CmdPalmWeaponFitReload(TEXT("palm.WeaponFit.Reload"),
        TEXT("Read Config/DefaultPalmWeaponFit.ini again and fit what he holds."),
        FConsoleCommandDelegate::CreateStatic(&WfReloadCommand));

    void WfReadStart()
    {
        GWfRead = true;
        int32 Value = 0;
        FConfigFile Ini;
        Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmWeaponFit.ini"));
        int32 FromIni = 0;
        if (Ini.GetInt(TEXT("PalmWeaponFit"), TEXT("WeaponFit"), FromIni)) { Value = FromIni; GWfFrom = TEXT("config"); }
        int32 FromLine = 0;
        const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmWeaponFit="), FromLine);
        if (bLine) { Value = FromLine; GWfFrom = TEXT("command-line"); }
        WfLoadRows();
        IConsoleVariable* Variable = CVarPalmWeaponFit.AsVariable();
        const EConsoleVariableFlags How = bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting;
        if ((Variable->GetFlags() & ECVF_SetByMask) <= How) Variable->Set(Value != 0 ? 1 : 0, How);
        else GWfFrom = TEXT("console");
        GWfValue = Variable->GetInt() != 0 ? 1 : 0;
        Variable->OnChangedDelegate().AddLambda([](IConsoleVariable* Changed)
        {
            const int32 Now = Changed->GetInt() != 0 ? 1 : 0;
            if (Now == GWfValue) return;
            GWfValue = Now;
            UE_LOG(LogTemp, Display, TEXT("PALM_WFIT changed value=%d"), GWfValue);
            FPalmWeaponFit::RefitAll();
        });
        if (!GWfTicking)
        {
            GWfTicking = true;
            FWorldDelegates::OnWorldPostActorTick.AddStatic(&WfTick);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_WFIT start value=%d from=%s rows=%d bone=%s"), GWfValue, GWfFrom, GWfRows.Num(), *GWfBone.ToString());
    }
}

int32 FPalmWeaponFit::Value()
{
    if (!GWfRead) WfReadStart();
    return GWfValue;
}

void FPalmWeaponFit::RefitAll()
{
    if (!GEngine) return;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (!World || !World->IsGameWorld()) continue;
        for (TActorIterator<AGulfCharacter> It(World); It; ++It) It->RefitEquipment();
    }
}

bool FPalmWeaponFit::Refit(AGulfCharacter& Hero, const TCHAR* SlotId)
{
    const int32 On = Value();
    UStaticMeshComponent* Comp = Hero.Equipment;
    if (!Comp) return false;
    const bool bFirst = Hero.bFirstPerson && !Hero.bBailout;
    const bool bGrenade = Hero.bGrenadeHand && !Hero.bSwimming && !Hero.bBailout;
    const bool bNothing = !bGrenade && (Hero.bHolstered || Hero.bSwimming || Hero.bBailout);
    if (!On || bFirst || bNothing) { WfForget(Comp); return false; }
    const FString Id = bGrenade ? FString(TEXT("grenade")) : FString(SlotId);
    const FWfRow* Row = GWfRows.Find(Id);
    FWfRow Profile;
    UStaticMesh* Mesh = nullptr;
    if (!bGrenade && Hero.Slot>=PalmArmory::Classics && PalmArmory::IsSlot(Hero.Slot))
    {
        Mesh = PalmAction::EquipmentMesh(FName(*(FString(TEXT("W_")) + Id)));
        const FWfRow* Parent = GWfRows.Find(FString(PalmPierArms::ClassId(Hero.Slot)));
        if (Mesh && Parent)
        {
            // New props have their own authored origin. Borrow the body
            // pose, then compute the actual end along that sight line.
            const FBoxSphereBounds Box = Mesh->GetBounds();
            Profile = *Parent;
            Profile.Len = float(2.*Box.BoxExtent.Y);
            Profile.Pivot = 1.f;
            Profile.GripSide = 0.f;
            Profile.BoreDown = float((Box.Origin.Z+Box.BoxExtent.Z-PierBore[Hero.Slot-PalmArmory::Classics])/
                FMath::Max(1.,Box.BoxExtent.Z*2.));
            Row = &Profile;
        }
        else Mesh = nullptr;
    }
    else if (Row && Row->Len>0.f) Mesh = PalmAction::EquipmentMesh(FName(*(FString(TEXT("W_")) + Id)));
    USkeletalMeshComponent* Body = Hero.GetMesh();
    if (!Mesh || !Body) { WfForget(Comp); return false; }
    Comp->SetStaticMesh(Mesh);
    Comp->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, GWfBone);
    FWfHeld* Held = WfFind(Comp);
    if (!Held) Held = &GWfHeld.AddDefaulted_GetRef();
    if (Held->Id != Id) { Held->Alpha = 0.f; Held->PointUntil = -1.; Held->bTarget = false; }
    Held->Hero = &Hero;
    Held->Comp = Comp;
    Held->Body = Body;
    Held->Id = Id;
    WfSolve(*Held, *Row, *Mesh);
    Comp->SetRelativeTransform(Held->Hip);
    Held->bTurned = false;
    WfPoint(*Held, 0.f, false);
    const FRotator Turn = Held->Hip.GetRotation().Rotator();
    UE_LOG(LogTemp, Display, TEXT("PALM_WFIT state value=%d id=%s mesh=%s len_cm=%.1f scale=%.5f rel_loc=(%.2f,%.2f,%.2f) rel_rot=(%.2f,%.2f,%.2f) grip_local=(%.2f,%.2f,%.2f) muzzle_local=(%.2f,%.2f,%.2f) aim=%d"),
        On, *Id, *Mesh->GetName(), Row->Len, Held->Hip.GetScale3D().X, Held->Hip.GetTranslation().X, Held->Hip.GetTranslation().Y, Held->Hip.GetTranslation().Z,
        Turn.Pitch, Turn.Yaw, Turn.Roll, Held->Grip.X, Held->Grip.Y, Held->Grip.Z, Held->Muzzle.X, Held->Muzzle.Y, Held->Muzzle.Z, Hero.IsAiming() ? 1 : 0);
    return true;
}

void FPalmWeaponFit::Fired(AGulfCharacter& Hero)
{
    if (!Value()) return;
    FWfHeld* Held = WfFind(Hero.Equipment);
    if (!Held || Held->Point <= 0.f) return;
    if (CVarPalmWeaponFitHold.GetValueOnGameThread() == 0) Held->bTarget = false;
    if (!Hero.IsAiming())
    {

        FTransform Pose;
        FVector Grip;
        FQuat Delta;
        if (const int32 Low = FPalmWeaponCarry::HipShot(Hero)) { if (Low == 1) if (const UWorld* World = Hero.GetWorld()) Held->PointUntil = World->GetTimeSeconds() + double(GWfHipShotSeconds); return; }
        if (!WfDelta(*Held, Pose, Grip, Delta) || FMath::RadiansToDegrees(Delta.GetAngle()) > GWfHipShotMaxDeg) return;
        if (const UWorld* World = Hero.GetWorld()) Held->PointUntil = World->GetTimeSeconds() + double(GWfHipShotSeconds);
    }
    WfPoint(*Held, 0.f, true);
}

bool FPalmWeaponFit::InHand(UStaticMeshComponent& Gun, USkeletalMeshComponent& Body, const TCHAR* Id, FVector& OutMuzzle)
{
    Value();
    const FWfRow* Row = GWfRows.Find(FString(Id));
    UStaticMesh* Mesh = Row && Row->Len > 0.f ? PalmAction::EquipmentMesh(FName(*(FString(TEXT("W_")) + Id))) : nullptr;
    if (!Mesh) return false;
    FWfHeld Held;
    WfSolve(Held, *Row, *Mesh);
    Gun.SetStaticMesh(Mesh);
    Gun.AttachToComponent(&Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, GWfBone);
    Gun.SetRelativeTransform(Held.Hip);
    OutMuzzle = Held.Muzzle;
    return true;
}

bool FPalmWeaponFit::MuzzlePoint(const AGulfCharacter& Hero, FVector& Out)
{
    if (!Value()) return false;
    // A camera-attached weapon intentionally has no third-person hand
    // record. Returning the shoulder here previously lost brass, tracers,
    // flash and the shoulder-to-muzzle obstruction check in the first view.
    if (Hero.IsFirstPerson() && !Hero.bBailout && !Hero.bHolstered && !Hero.bGrenadeHand &&
        PalmArmory::RangeSafe(Hero.Slot))
    {
        const UStaticMeshComponent* Item=Hero.Equipment;
        const UStaticMesh* Visual=Item && Item->IsVisible()?Item->GetStaticMesh():nullptr;
        if (!Visual) return false;
        const auto Box=Visual->GetBounds();
        double Height=0.;
        if (Hero.Slot<PalmArmory::Classics)
        {
            const FWfRow* Row=GWfRows.Find(FString(PalmPierArms::MeshId(Hero.Slot)));
            if (!Row) return false;
            Height=Box.Origin.Z+Box.BoxExtent.Z*(1.-2.*Row->BoreDown);
        }
        else Height=PierBore[Hero.Slot-PalmArmory::Classics];
        Out=Item->GetComponentTransform().TransformPosition(FVector(Box.Origin.X,Box.Origin.Y-Box.BoxExtent.Y,Height));
        return true;
    }
    const FWfHeld* Held = WfFind(Hero.Equipment);
    const UStaticMeshComponent* Comp = Held ? Held->Comp.Get() : nullptr;
    if (!Comp || !Comp->IsVisible()) return false;
    Out = Comp->GetComponentTransform().TransformPosition(Held->Muzzle);
    return true;
}

void FPalmWeaponFit::LaunchPoint(const AGulfCharacter& Hero, FVector& InOutMuzzle)
{
    if (!Value()) return;
    const FWfHeld* Held = WfFind(Hero.Equipment);
    const UStaticMeshComponent* Comp = Held ? Held->Comp.Get() : nullptr;
    const AController* Pilot = Hero.GetController();
    if (!Comp || !Pilot || !Comp->IsVisible() || Held->Id != TEXT("rpg")) return;
    FVector Eye;
    FRotator Look;
    Pilot->GetPlayerViewPoint(Eye, Look);
    const FTransform Now = FPalmWeaponCarry::LaunchPose(Hero, Held->Hip, Comp->GetComponentTransform());

    const double Along = FVector::DotProduct(Now.TransformVectorNoScale(Held->Fwd).GetSafeNormal(), Look.Vector());
    if (Along < FMath::Cos(FMath::DegreesToRadians(double(GWfLaunchMaxDeg)))) return;
    InOutMuzzle = Now.TransformPosition(Held->Muzzle);
}
