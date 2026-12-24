#include "PalmWeaponCarry.h"
#include "GulfCharacter.h"
#include "PalmCrouchPose.h"
#include "PalmWeaponFit.h"
#include "TwoBoneIK.h"
#include "AnimationRuntime.h"
#include "BoneContainer.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include <atomic>

namespace
{
    TAutoConsoleVariable<int32> CVarPalmWeaponCarry(TEXT("palm.WeaponCarry"), 0,
        TEXT("0: with a weapon out he plays the aiming clips whether he aims or not (the build without this part). ")
        TEXT("1: not aiming he moves as he moves unarmed and an upper-body layer carries the weapon low; aiming and a moment after a shot from the hip: as 0. ")
        TEXT("Rows: Config/DefaultPalmWeaponCarry.ini."),
        ECVF_Default);

    struct FCarryPose
    {
        float Anchor = 0.f;
        FVector Grip = FVector(6., 22., -8.);
        FQuat Aim = FQuat::Identity;
        float Swing = 0.f;
        float Left = 0.f;
        float Weight = 1.f;
        FVector ElbowR = FVector(-1., .4, -.3), ElbowL = FVector(0., -.6, -.8);
    };

    FCarryPose CarryBlend(const FCarryPose& A, const FCarryPose& B, float T)
    {
        FCarryPose Out;
        Out.Anchor = FMath::Lerp(A.Anchor, B.Anchor, T);
        Out.Grip = FMath::Lerp(A.Grip, B.Grip, double(T));
        Out.Aim = FQuat::Slerp(A.Aim, B.Aim, T).GetNormalized();
        Out.Swing = FMath::Lerp(A.Swing, B.Swing, T);
        Out.Left = FMath::Lerp(A.Left, B.Left, T);
        Out.Weight = FMath::Lerp(A.Weight, B.Weight, T);
        Out.ElbowR = FMath::Lerp(A.ElbowR, B.ElbowR, double(T));
        Out.ElbowL = FMath::Lerp(A.ElbowL, B.ElbowL, double(T));
        return Out;
    }

    struct FCarryHand
    {
        FQuat InHand = FQuat::Identity;
        FVector GripInHand = FVector::ZeroVector;
        int32 Family = 0;
    };

    struct FCarryClip
    {
        bool bReady = false;
        TArray<FName> RightNames, LeftNames;
        TArray<FQuat> RightTurns, LeftTurns;
        FTransform LeftInRight = FTransform::Identity;
        bool bHold = false;
        FVector HandFromChest = FVector::ZeroVector;
        FQuat HandTurn = FQuat::Identity;
    };

    struct FCarryShared
    {
        const USkeletalMeshComponent* Body = nullptr;
        float Alpha = 0.f;
        FCarryPose Pose;
        FCarryHand Hand;
        const FCarryClip* Clip = nullptr;
        float Fire = 0.f;
        bool bLine = false;
        FVector Muzzle = FVector::ZeroVector, Butt = FVector::ZeroVector;
        float LegMargin = -1.f;
        float LegMost = 10.f;
        double Time = 0.;
        uint32 Lowering = 0;
        bool bLower = false;
    };

    struct FCarryState
    {
        TWeakObjectPtr<AGulfCharacter> Hero;
        TWeakObjectPtr<UStaticMeshComponent> Item;
        bool bLow = false, bArmed = false, bSprint = false, bPose = false, bWasAiming = false;
        float Lin = 0.f, RowT = 1.f;
        double HipUntil = -1., LastShot = -100., AimEnded = -100.;
        FString Id, Row;
        FCarryPose From, To, Now;
        FCarryHand Hand;
        TMap<FString, FTransform> AtRest;
        TMap<FString, TPair<FVector, FVector>> Lines;
        bool bFire = false;
        double FireUntil = -1.;
        bool bBody = false;
        bool bAir = false;
        double LandUntil = -1.;
        int32 Off = 0;
    };

    bool GCarryRead = false, GCarryTrace = false;
    const TCHAR* GCarryFrom = TEXT("code");
    int32 GCarryValue = 0;
    float GCarryUp = .15f, GCarryDown = .30f, GCarryHip = 1.f, GCarryHipMaxDeg = 50.f, GCarryRowSeconds = .25f;
    float GCarrySprintFrom = 260.f, GCarrySprintTo = 235.f;
    float GCarryFireHold = .25f, GCarryLegMargin = 1.f, GCarryLegMost = 10.f;
    int32 GCarryLegClear = 1;

    int32 GCarryCrouchOff = 1, GCarryAirOff = 1, GCarryLandBody = 0;
    float GCarryLandHold = .35f, GCarryOff = .15f, GCarryAirRise = 100.f, GCarryAirFall = 190.f;
    TMap<FString, FCarryPose> GCarryRows;
    TMap<FString, FCarryHand> GCarryHands;
    FCarryClip GCarryClips[2];
    FCarryState GCarry;
    FCriticalSection GCarryLock;
    FCarryShared GCarryShared;
    std::atomic<bool> GCarryLive{false};
    std::atomic<const USkeletalMeshComponent*> GCarryBody{nullptr};
    double GCarryPush = 0., GCarryPushAt = -1.;
    uint32 GCarryLowering = 0;
    float GCarryGoal = 0.f;

    FTransform GCarryDrawn[6], GCarryArmFrom[6];
    double GCarryDrawnAt[6] = {-1., -1., -1., -1., -1., -1.};
    uint32 GCarryLoweringSeen = 0;
    bool GCarryHasFrom = false;
    const TCHAR* const GCarryIds[] = {TEXT("pistol"), TEXT("revolver"), TEXT("smg"), TEXT("rifle"), TEXT("shotgun"), TEXT("rpg")};
    const FName GCarryHandR(TEXT("hand_r")), GCarryHandL(TEXT("hand_l"));

    bool CarryVector(const FString& Text, FVector& Out)
    {
        TArray<FString> Parts;
        Text.ParseIntoArray(Parts, TEXT(","));
        if (Parts.Num() != 3) return false;
        Out = FVector(FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2]));
        return true;
    }

    void CarryTokens(const FString& Line, TMap<FString, FString>& Keys)
    {
        TArray<FString> Parts;
        Line.ParseIntoArrayWS(Parts);
        for (const FString& Part : Parts)
        {
            FString Key, Text;
            if (Part.Split(TEXT("="), &Key, &Text) && !Key.IsEmpty()) Keys.Add(Key.ToLower(), Text);
        }
    }

    const TCHAR* CarryClass(const FString& Id)
    {
        if (Id == TEXT("smg")) return TEXT("short");
        if (Id == TEXT("rifle") || Id == TEXT("shotgun")) return TEXT("two");
        if (Id == TEXT("rpg")) return TEXT("launcher");
        return TEXT("one");
    }

    void CarryLoadRows()
    {
        GCarryRows.Reset();
        GCarryHands.Reset();
        FConfigFile Ini;
        Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmWeaponCarry.ini"));
        const TCHAR* Section = TEXT("PalmWeaponCarry");
        float Number = 0.f;
        if (Ini.GetFloat(Section, TEXT("UpSeconds"), Number)) GCarryUp = FMath::Clamp(Number, .01f, 2.f);
        if (Ini.GetFloat(Section, TEXT("DownSeconds"), Number)) GCarryDown = FMath::Clamp(Number, .01f, 2.f);
        if (Ini.GetFloat(Section, TEXT("HipSeconds"), Number)) GCarryHip = FMath::Clamp(Number, 0.f, 5.f);
        if (Ini.GetFloat(Section, TEXT("HipMaxDeg"), Number)) GCarryHipMaxDeg = FMath::Clamp(Number, 0.f, 180.f);
        if (Ini.GetFloat(Section, TEXT("RowSeconds"), Number)) GCarryRowSeconds = FMath::Clamp(Number, .01f, 2.f);
        if (Ini.GetFloat(Section, TEXT("SprintFrom"), Number)) GCarrySprintFrom = FMath::Clamp(Number, 0.f, 2000.f);
        if (Ini.GetFloat(Section, TEXT("SprintTo"), Number)) GCarrySprintTo = FMath::Clamp(Number, 0.f, GCarrySprintFrom);
        if (Ini.GetFloat(Section, TEXT("FireHold"), Number)) GCarryFireHold = FMath::Clamp(Number, 0.f, 1.f);
        if (Ini.GetFloat(Section, TEXT("LegMargin"), Number)) GCarryLegMargin = FMath::Clamp(Number, 0.f, 10.f);
        if (Ini.GetFloat(Section, TEXT("LegMost"), Number)) GCarryLegMost = FMath::Clamp(Number, 0.f, 30.f);
        int32 Whole = 0;
        if (Ini.GetInt(Section, TEXT("LegClear"), Whole)) GCarryLegClear = Whole != 0 ? 1 : 0;
        if (Ini.GetInt(Section, TEXT("CrouchOff"), Whole)) GCarryCrouchOff = Whole != 0 ? 1 : 0;
        if (Ini.GetInt(Section, TEXT("AirOff"), Whole)) GCarryAirOff = Whole != 0 ? 1 : 0;
        if (Ini.GetInt(Section, TEXT("LandBody"), Whole)) GCarryLandBody = Whole != 0 ? 1 : 0;
        if (Ini.GetFloat(Section, TEXT("LandHold"), Number)) GCarryLandHold = FMath::Clamp(Number, 0.f, 3.f);
        if (Ini.GetFloat(Section, TEXT("OffSeconds"), Number)) GCarryOff = FMath::Clamp(Number, .01f, 2.f);
        if (Ini.GetFloat(Section, TEXT("AirRise"), Number)) GCarryAirRise = FMath::Clamp(Number, 0.f, 5000.f);
        if (Ini.GetFloat(Section, TEXT("AirFall"), Number)) GCarryAirFall = FMath::Clamp(Number, 0.f, 5000.f);
        static const TCHAR* const Names[] = {TEXT("one"), TEXT("short"), TEXT("two"), TEXT("launcher"),
            TEXT("sprint-one"), TEXT("sprint-short"), TEXT("sprint-two"), TEXT("sprint-launcher"),
            TEXT("crouch-one"), TEXT("crouch-short"), TEXT("crouch-two"), TEXT("crouch-launcher")};
        for (const TCHAR* Name : Names)
        {
            FString Text;
            if (!Ini.GetString(Section, Name, Text)) continue;
            TMap<FString, FString> Keys;
            CarryTokens(Text, Keys);
            FCarryPose Row;
            auto Scalar = [&Keys](const TCHAR* Key, float& Out, float Low, float High)
            {
                if (const FString* Found = Keys.Find(FString(Key))) Out = FMath::Clamp(FCString::Atof(**Found), Low, High);
            };
            auto Vector = [&Keys](const TCHAR* Key, FVector& Out)
            {
                FVector Read;
                if (const FString* Found = Keys.Find(FString(Key))) if (CarryVector(*Found, Read)) Out = Read;
            };
            Scalar(TEXT("anchor"), Row.Anchor, 0.f, 1.f);
            Scalar(TEXT("swing"), Row.Swing, 0.f, 1.f);
            Scalar(TEXT("left"), Row.Left, 0.f, 1.f);
            Scalar(TEXT("weight"), Row.Weight, 0.f, 1.f);
            Vector(TEXT("grip"), Row.Grip);
            Vector(TEXT("elbowr"), Row.ElbowR);
            Vector(TEXT("elbowl"), Row.ElbowL);
            FVector Turn(0., 0., 0.);
            Vector(TEXT("aim"), Turn);
            Row.Aim = FRotator(Turn.X, Turn.Y, Turn.Z).Quaternion();
            if (Row.ElbowR.IsNearlyZero()) Row.ElbowR = FVector(-1., .4, -.3);
            if (Row.ElbowL.IsNearlyZero()) Row.ElbowL = FVector(0., -.6, -.8);
            GCarryRows.Add(FString(Name), Row);
        }

        FConfigFile Fit;
        Fit.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmWeaponFit.ini"));
        FString Shared;
        Fit.GetString(TEXT("PalmWeaponFit"), TEXT("Hand"), Shared);
        static const TCHAR* const Ids[] = {TEXT("pistol"), TEXT("revolver"), TEXT("smg"), TEXT("rifle"), TEXT("shotgun"), TEXT("rpg"), TEXT("grenade")};
        for (const TCHAR* Id : Ids)
        {
            FString Text;
            Fit.GetString(TEXT("PalmWeaponFit"), Id, Text);
            const bool bOne = FCString::Strcmp(CarryClass(FString(Id)), TEXT("one")) == 0;
            TMap<FString, FString> Keys;
            CarryTokens(Shared, Keys);
            if (FCString::Strcmp(Id, TEXT("grenade")) != 0) CarryTokens(Text, Keys);
            FVector Barrel(-1., 0., 0.), Sights(0., 0., 1.), Palm(-8.3, 2., -2.), Nudge(0., 0., 0.), Trim(0., 0., 0.);
            if (const FString* Found = Keys.Find(TEXT("barrel"))) CarryVector(*Found, Barrel);
            if (const FString* Found = Keys.Find(TEXT("sights"))) CarryVector(*Found, Sights);
            if (const FString* Found = Keys.Find(TEXT("palm"))) CarryVector(*Found, Palm);
            if (const FString* Found = Keys.Find(TEXT("nudge"))) CarryVector(*Found, Nudge);
            if (const FString* Found = Keys.Find(TEXT("trim"))) CarryVector(*Found, Trim);
            if (Barrel.IsNearlyZero()) Barrel = FVector(-1., 0., 0.);
            if (Sights.IsNearlyZero() || FMath::Abs(FVector::DotProduct(Barrel.GetSafeNormal(), Sights.GetSafeNormal())) > .98) Sights = FVector(0., 0., 1.);
            FCarryHand Hand;
            Hand.InHand = FRotationMatrix::MakeFromXZ(Barrel.GetSafeNormal(), Sights.GetSafeNormal()).ToQuat() * FRotator(Trim.X, Trim.Y, Trim.Z).Quaternion();
            Hand.GripInHand = Palm + Hand.InHand.RotateVector(Nudge);
            Hand.Family = bOne ? 0 : 1;
            GCarryHands.Add(FString(Id), Hand);
        }
    }

    void CarryReadClips()
    {
        static const TCHAR* const Paths[] = {
            TEXT("/Game/Characters/Mannequins/Anims/Pistol/MF_Pistol_Idle_ADS.MF_Pistol_Idle_ADS"),
            TEXT("/Game/Characters/Mannequins/Anims/Rifle/MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS")};
        for (int32 Family = 0; Family < 2; ++Family)
        {
            FCarryClip& Clip = GCarryClips[Family];
            if (Clip.bReady) continue;
            UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, Paths[Family]);
            const USkeleton* Skeleton = Sequence ? Sequence->GetSkeleton() : nullptr;
            if (!Skeleton)
            {
                UE_LOG(LogTemp, Warning, TEXT("PALM_CARRY the aiming idle clip is missing: %s"), Paths[Family]);
                continue;
            }
            Sequence->AddToRoot();
            const FReferenceSkeleton& Bones = Skeleton->GetReferenceSkeleton();
            const int32 Count = Bones.GetNum();
            TArray<FTransform> Local, InBody;
            Local.SetNum(Count);
            InBody.SetNum(Count);
            for (int32 B = 0; B < Count; ++B)
            {
                const int32 Parent = Bones.GetParentIndex(B);
                if (Parent == INDEX_NONE) Local[B] = Bones.GetRefBonePose()[B];
                else Sequence->GetBoneTransform(Local[B], FSkeletonPoseBoneIndex(B), FAnimExtractContext(0.), false);
                InBody[B] = Parent == INDEX_NONE ? Local[B] : Local[B] * InBody[Parent];
            }
            const int32 Right = Bones.FindBoneIndex(GCarryHandR), Left = Bones.FindBoneIndex(GCarryHandL);
            if (Right == INDEX_NONE || Left == INDEX_NONE) continue;
            Clip.LeftInRight = InBody[Left].GetRelativeTransform(InBody[Right]);
            Clip.LeftInRight.SetScale3D(FVector::OneVector);
            const int32 ChestBone = Bones.FindBoneIndex(FName(TEXT("spine_05")));
            if (ChestBone != INDEX_NONE)
            {
                Clip.HandFromChest = InBody[Right].GetLocation() - InBody[ChestBone].GetLocation();
                Clip.HandTurn = InBody[Right].GetRotation();
                Clip.bHold = true;
            }
            for (int32 B = 0; B < Count; ++B)
            {
                bool bOfRight = false, bOfLeft = false;
                for (int32 Up = Bones.GetParentIndex(B); Up != INDEX_NONE; Up = Bones.GetParentIndex(Up))
                {
                    if (Up == Right) { bOfRight = true; break; }
                    if (Up == Left) { bOfLeft = true; break; }
                }
                if (bOfRight) { Clip.RightNames.Add(Bones.GetBoneName(B)); Clip.RightTurns.Add(Local[B].GetRotation()); }
                if (bOfLeft) { Clip.LeftNames.Add(Bones.GetBoneName(B)); Clip.LeftTurns.Add(Local[B].GetRotation()); }
            }
            Clip.bReady = true;
            const FVector At = Clip.LeftInRight.GetLocation();
            UE_LOG(LogTemp, Display, TEXT("PALM_CARRY clip family=%d %s fingers right=%d left=%d left_hand_in_right=(%.2f,%.2f,%.2f)"),
                Family, *Sequence->GetName(), Clip.RightNames.Num(), Clip.LeftNames.Num(), At.X, At.Y, At.Z);
        }
    }

    void CarryReadStart()
    {
        GCarryRead = true;
        int32 Value = 0;
        FConfigFile Ini;
        Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmWeaponCarry.ini"));
        int32 FromIni = 0;
        if (Ini.GetInt(TEXT("PalmWeaponCarry"), TEXT("WeaponCarry"), FromIni)) { Value = FromIni; GCarryFrom = TEXT("config"); }
        int32 FromLine = 0;
        const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmWeaponCarry="), FromLine);
        if (bLine) { Value = FromLine; GCarryFrom = TEXT("command-line"); }
        int32 Trace = 0;
        GCarryTrace = FParse::Value(FCommandLine::Get(), TEXT("-PalmWeaponCarryTrace="), Trace) && Trace != 0;
        CarryLoadRows();
        {
            int32 Whole = 0;
            float Number = 0.f;
            if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWeaponCarryCrouchOff="), Whole)) GCarryCrouchOff = Whole != 0 ? 1 : 0;
            if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWeaponCarryAirOff="), Whole)) GCarryAirOff = Whole != 0 ? 1 : 0;
            if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWeaponCarryLandBody="), Whole)) GCarryLandBody = Whole != 0 ? 1 : 0;
            if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWeaponCarryLandHold="), Number)) GCarryLandHold = FMath::Clamp(Number, 0.f, 3.f);
            if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWeaponCarryOffSeconds="), Number)) GCarryOff = FMath::Clamp(Number, .01f, 2.f);
        }
        IConsoleVariable* Variable = CVarPalmWeaponCarry.AsVariable();
        const EConsoleVariableFlags How = bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting;
        if ((Variable->GetFlags() & ECVF_SetByMask) <= How) Variable->Set(Value != 0 ? 1 : 0, How);
        else GCarryFrom = TEXT("console");
        GCarryValue = Variable->GetInt() != 0 ? 1 : 0;
        Variable->OnChangedDelegate().AddLambda([](IConsoleVariable* Changed)
        {
            const int32 Now = Changed->GetInt() != 0 ? 1 : 0;
            if (Now == GCarryValue) return;
            GCarryValue = Now;
            if (!Now)
            {
                GCarryLive.store(false);
                GCarryBody.store(nullptr);
                FScopeLock Lock(&GCarryLock);
                GCarryShared = FCarryShared();
                GCarry = FCarryState();
            }
            UE_LOG(LogTemp, Display, TEXT("PALM_CARRY changed value=%d"), GCarryValue);
        });
        UE_LOG(LogTemp, Display, TEXT("PALM_CARRY start value=%d from=%s rows=%d up=%.2f down=%.2f hip=%.2f trace=%d legs=%d margin=%.1f most=%.0f firehold=%.2f crouchoff=%d airoff=%d landhold=%.2f landbody=%d offseconds=%.2f"),
            GCarryValue, GCarryFrom, GCarryRows.Num(), GCarryUp, GCarryDown, GCarryHip, GCarryTrace ? 1 : 0, GCarryLegClear, GCarryLegMargin, GCarryLegMost, GCarryFireHold,
            GCarryCrouchOff, GCarryAirOff, GCarryLandHold, GCarryLandBody, GCarryOff);
    }

    UStaticMeshComponent* CarryItem(USkeletalMeshComponent& Body)
    {
        if (UStaticMeshComponent* Known = GCarry.Item.Get()) if (Known->GetAttachParent() == &Body) return Known;
        for (USceneComponent* Child : Body.GetAttachChildren())
            if (UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Child))
                if (Mesh->GetAttachSocketName() == GCarryHandR) { GCarry.Item = Mesh; return Mesh; }
        return nullptr;
    }

    double CarryInside(const FVector& A, const FVector& B, const FVector& P, const FVector& Q, double Radius)
    {
        FVector OnWeapon, OnLimb;
        FMath::SegmentDistToSegmentSafe(A, B, P, Q, OnWeapon, OnLimb);
        return FMath::Max(0., Radius + 2. - FVector::Dist(OnWeapon, OnLimb));
    }

    void CarryTraceLine(AGulfCharacter& Hero, USkeletalMeshComponent& Body, double Now, float Dt, bool bSprinting)
    {
        auto Bone = [&Body](const TCHAR* Name) { return Body.GetSocketTransform(FName(Name), RTS_Component).GetLocation(); };
        auto Said = [](const FVector& V) { return FVector(V.Y, -V.X, V.Z); };
        const FVector Pelvis = Bone(TEXT("pelvis")), FootL = Said(Bone(TEXT("foot_l"))), FootR = Said(Bone(TEXT("foot_r")));
        const FVector HandL = Bone(TEXT("hand_l")), HandRAt = Said(Bone(TEXT("hand_r")));
        const FVector Place = Hero.GetActorLocation();
        const bool bAiming = Hero.IsAiming();
        FString Weapon = TEXT("none");
        FString Tail;
        UStaticMeshComponent* Item = CarryItem(Body);
        const UStaticMesh* Mesh = Item && Item->IsVisible() ? Item->GetStaticMesh() : nullptr;
        if (Mesh && (Hero.GetEquippedSlot() > 0 || Hero.IsGrenadeInHand()))
        {
            Weapon = Hero.IsGrenadeInHand() ? FString(TEXT("grenade")) : FString(GCarryIds[FMath::Clamp(Hero.GetEquippedSlot() - 1, 0, 5)]);
            const FTransform InBody = Item->GetComponentTransform().GetRelativeTransform(Body.GetComponentTransform());
            const FBoxSphereBounds Box = Mesh->GetBounds();
            const FVector Muzzle = InBody.TransformPosition(Box.Origin - FVector(0., Box.BoxExtent.Y, 0.));
            const FVector Butt = InBody.TransformPosition(Box.Origin + FVector(0., Box.BoxExtent.Y, 0.));
            const FVector Grip = InBody.GetLocation();
            const FVector Dir = Said((Muzzle - Butt).GetSafeNormal());
            const double Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Dir.Z, -1., 1.))), Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));

            const bool bAtRest = !bAiming && Now > GCarry.LastShot + 1.2 && Now > GCarry.AimEnded + .6;
            if (bAtRest) GCarry.AtRest.Add(Weapon, Item->GetRelativeTransform());
            double LeftOff = -1.;
            const FCarryHand* Hand = GCarryHands.Find(Weapon);
            const FTransform* Rest = GCarry.AtRest.Find(Weapon);
            if (Hand && Rest && Hand->Family == 1 && GCarryClips[1].bReady)
            {
                const FVector InMesh = Rest->InverseTransformPosition(GCarryClips[1].LeftInRight.GetLocation());
                LeftOff = FVector::Dist(InBody.TransformPosition(InMesh), HandL);
            }
            const double Torso = CarryInside(Muzzle, Butt, Pelvis, Bone(TEXT("neck_01")), 12.);
            const double Legs = FMath::Max(
                FMath::Max(CarryInside(Muzzle, Butt, Bone(TEXT("thigh_r")), Bone(TEXT("calf_r")), 8.), CarryInside(Muzzle, Butt, Bone(TEXT("thigh_l")), Bone(TEXT("calf_l")), 8.)),
                FMath::Max(CarryInside(Muzzle, Butt, Bone(TEXT("calf_r")), Bone(TEXT("foot_r")), 5.5), CarryInside(Muzzle, Butt, Bone(TEXT("calf_l")), Bone(TEXT("foot_l")), 5.5)));
            const FVector Head = Bone(TEXT("head"));
            const double HeadIn = CarryInside(Muzzle, Butt, Head, Head + FVector(0., 0., 8.), 10.);
            const FVector M = Said(Muzzle - Pelvis), G = Said(Grip - Pelvis);
            Tail = FString::Printf(TEXT(" muz=(%.2f,%.2f,%.2f) grip=(%.2f,%.2f,%.2f) dir=(%.2f,%.2f) lh=%.2f low_end=%.2f torso=%.2f legs=%.2f head=%.2f"),
                M.X, M.Y, M.Z, G.X, G.Y, G.Z, Pitch, Yaw, LeftOff, FMath::Min(Muzzle.Z, Butt.Z), Torso, Legs, HeadIn);
        }
        const FVector Across = Bone(TEXT("thigh_r")) - Bone(TEXT("thigh_l"));
        UE_LOG(LogTemp, Display, TEXT("PALM_CARRY trace gf=%llu t=%.4f dt=%.4f id=%s row=%s low=%d aim=%d sprint=%d lin=%.3f at=(%.2f,%.2f,%.2f) yaw=%.2f pelvis_up=%.2f fl=(%.2f,%.2f,%.2f) fr=(%.2f,%.2f,%.2f) hr=(%.2f,%.2f,%.2f) hips=%.1f%s cr=%d air=%d off=%d"),
            (unsigned long long)GFrameCounter, Now, Dt, *Weapon, GCarry.Row.IsEmpty() ? TEXT("-") : *GCarry.Row, GCarry.bLow ? 1 : 0, bAiming ? 1 : 0, bSprinting ? 1 : 0, GCarry.Lin,
            Place.X, Place.Y, Place.Z, Hero.GetActorRotation().Yaw, Pelvis.Z, FootL.X, FootL.Y, FootL.Z, FootR.X, FootR.Y, FootR.Z,
            HandRAt.X - Pelvis.Y, HandRAt.Y + Pelvis.X, HandRAt.Z - Pelvis.Z, FMath::RadiansToDegrees(FMath::Atan2(-Across.Y, -Across.X)), *Tail,
            Hero.bIsCrouched ? 1 : 0, Hero.GetCharacterMovement() && !Hero.GetCharacterMovement()->IsMovingOnGround() ? 1 : 0, GCarry.Off);
    }
}

int32 FPalmWeaponCarry::Value()
{
    if (!GCarryRead) CarryReadStart();
    return GCarryValue;
}

bool FPalmWeaponCarry::IsLow(const AGulfCharacter& Hero)
{
    return GCarryValue != 0 && GCarry.bBody && GCarry.Hero.Get() == &Hero;
}

void FPalmWeaponCarry::Fired(AGulfCharacter& Hero)
{
    const UWorld* World = Hero.GetWorld();
    if (!World || GCarry.Hero.Get() != &Hero) return;
    GCarry.LastShot = World->GetTimeSeconds();
    if (GCarryValue == 0 || Hero.IsAiming()) return;
    GCarry.HipUntil = GCarry.LastShot + double(GCarryHip);

    if (GCarryFireHold > 0.f && GCarry.bLow && GCarry.Lin > .5f && GCarry.Id == TEXT("rpg") && GCarryClips[1].bHold)
    {
        GCarry.bFire = true;
        GCarry.FireUntil = GCarry.LastShot + double(GCarryFireHold);
        {
            FScopeLock Lock(&GCarryLock);
            GCarryShared.Fire = 1.f;
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_CARRY fire id=rpg hold=%.2f t=%.3f"), GCarryFireHold, GCarry.LastShot);
    }
}

FTransform FPalmWeaponCarry::LaunchPose(const AGulfCharacter& Hero, const FTransform& InHand, const FTransform& Drawn)
{
    const UWorld* World = Hero.GetWorld();
    const USkeletalMeshComponent* Body = Hero.GetMesh();
    if (GCarryValue == 0 || !World || !Body || GCarry.Hero.Get() != &Hero || !GCarry.bFire || GCarry.LastShot != World->GetTimeSeconds() || !GCarryClips[1].bHold) return Drawn;

    const FTransform& Mesh = Body->GetComponentTransform();
    const FTransform Hand(Mesh.GetRotation() * GCarryClips[1].HandTurn,
        Body->GetSocketLocation(FName(TEXT("spine_05"))) + Mesh.TransformVector(GCarryClips[1].HandFromChest), Mesh.GetScale3D());
    return InHand * Hand;
}

int32 FPalmWeaponCarry::HipShot(const AGulfCharacter& Hero)
{
    if (GCarryValue == 0 || GCarry.Hero.Get() != &Hero || !GCarry.bArmed || GCarry.Lin <= .01f) return 0;
    const AController* Pilot = Hero.GetController();
    if (!Pilot) return 2;
    FVector Eye;
    FRotator Look;
    Pilot->GetPlayerViewPoint(Eye, Look);
    const double Along = FVector::DotProduct(Look.Vector(), Hero.GetActorForwardVector());
    return Along >= FMath::Cos(FMath::DegreesToRadians(double(GCarryHipMaxDeg))) ? 1 : 2;
}

bool FPalmWeaponCarry::Tick(AGulfCharacter& Hero, float Dt, bool bSprinting, bool bGone)
{
    const int32 On = Value();
    if (!On && !GCarryTrace) return false;
    USkeletalMeshComponent* Body = Hero.GetMesh();
    const UWorld* World = Hero.GetWorld();
    if (!Body || !World || !Hero.IsLocallyControlled()) return false;
    if (GCarry.Hero.Get() != &Hero) { GCarry = FCarryState(); GCarry.Hero = &Hero; }
    const double Now = World->GetTimeSeconds();
    if (!GCarryClips[0].bReady || !GCarryClips[1].bReady) CarryReadClips();
    const bool bAimingNow = Hero.IsAiming();
    if (GCarry.bWasAiming && !bAimingNow) GCarry.AimEnded = Now;
    GCarry.bWasAiming = bAimingNow;
    if (GCarryTrace) CarryTraceLine(Hero, *Body, Now, Dt, bSprinting);
    if (!On) return false;

    const int32 Slot = Hero.GetEquippedSlot();
    const bool bGrenade = Hero.IsGrenadeInHand();
    const bool bArmed = (Slot > 0 || bGrenade) && !Hero.IsDead() && !Hero.IsSwimmingNow() && !bGone && !Hero.IsFirstPerson() && FPalmWeaponFit::Value() != 0;
    const double Speed = Hero.GetVelocity().Size2D();
    const bool bSprint = bSprinting && Speed > double(GCarry.bSprint ? GCarrySprintTo : GCarrySprintFrom);
    FString Id = GCarry.Id, Row = GCarry.Row;
    if (bArmed)
    {
        Id = bGrenade ? FString(TEXT("grenade")) : FString(GCarryIds[FMath::Clamp(Slot - 1, 0, 5)]);
        const FString Class(CarryClass(Id));
        Row = bSprint && GCarryRows.Contains(FString(TEXT("sprint-")) + Class) ? FString(TEXT("sprint-")) + Class : Class;
        if (Hero.bIsCrouched && !bGrenade && FPalmCrouchPose::On() && GCarryRows.Contains(FString(TEXT("crouch-")) + Class)) Row = FString(TEXT("crouch-")) + Class;
    }
    const FCarryPose* Wanted = GCarryRows.Find(Row);
    const FCarryHand* Hand = GCarryHands.Find(Id);

    const bool bCarry = bArmed && !bAimingNow && !Hero.IsReloading() && Now >= GCarry.HipUntil && Wanted && Hand && GCarryClips[Hand->Family].bReady;

    const UCharacterMovementComponent* Move = Hero.GetCharacterMovement();
    const bool bOffGround = Move && !Move->IsMovingOnGround();
    const double Rise = Hero.GetVelocity().Z;
    const bool bAir = GCarryAirOff != 0 && bOffGround && (GCarry.bAir || Rise > double(GCarryAirRise) || -Rise > double(GCarryAirFall));
    if (GCarry.bAir && !bAir) GCarry.LandUntil = Now + double(GCarryLandHold);
    GCarry.bAir = bAir;
    const bool bCrouch = GCarryCrouchOff != 0 && Hero.bIsCrouched && !FPalmCrouchPose::On();        // bent over as the crouching clips are, no low hold fits
    const bool bLand = !bAir && Now < GCarry.LandUntil;
    const int32 Off = bCrouch ? 1 : bAir ? 2 : bLand ? 3 : 0;
    const bool bLow = bCarry && Off == 0;
    const bool bBody = bLow || (bCarry && Off == 3 && GCarryLandBody != 0);
    if (Id != GCarry.Id) GCarry.bFire = false;
    const bool bHold = GCarry.bFire && bArmed && Now < GCarry.FireUntil;
    if (GCarry.bFire && !bHold && GCarry.Lin <= 0.f) GCarry.bFire = false;

    if (bLow && GCarryLegClear != 0 && Now > GCarry.LastShot + 1.2 && Now > GCarry.AimEnded + .6)
        if (UStaticMeshComponent* Item = CarryItem(*Body))
            if (const UStaticMesh* Mesh = Item->IsVisible() ? Item->GetStaticMesh() : nullptr)
            {
                const FBoxSphereBounds Box = Mesh->GetBounds();
                const FTransform InHand = Item->GetRelativeTransform();
                GCarry.Lines.Add(Id, TPair<FVector, FVector>(InHand.TransformPosition(Box.Origin - FVector(0., Box.BoxExtent.Y, 0.)),
                    InHand.TransformPosition(Box.Origin + FVector(0., Box.BoxExtent.Y, 0.))));
            }
    if (Wanted && Hand)
    {
        if (!GCarry.bPose || GCarry.Lin <= 0.f) { GCarry.From = GCarry.To = GCarry.Now = *Wanted; GCarry.RowT = 1.f; GCarry.bPose = true; }
        else if (Row != GCarry.Row) { GCarry.From = GCarry.Now; GCarry.To = *Wanted; GCarry.RowT = 0.f; }
        GCarry.Hand = *Hand;
    }
    if (GCarry.RowT < 1.f)
    {
        GCarry.RowT = FMath::Min(1.f, GCarry.RowT + Dt / FMath::Max(.01f, GCarryRowSeconds));
        GCarry.Now = CarryBlend(GCarry.From, GCarry.To, FMath::SmoothStep(0.f, 1.f, GCarry.RowT));
    }
    const float Goal = bLow || bHold ? 1.f : 0.f;
    if (Goal > GCarryGoal) ++GCarryLowering;
    GCarryGoal = Goal;
    if (Dt > 0.f) GCarry.Lin = FMath::FInterpConstantTo(GCarry.Lin, Goal, Dt, 1.f / FMath::Max(.01f, Goal > GCarry.Lin ? GCarryDown : bCarry && Off != 0 ? GCarryOff : GCarryUp));
    static const TCHAR* const OffNames[] = {TEXT("no"), TEXT("crouch"), TEXT("air"), TEXT("landing")};
    if (bLow != GCarry.bLow || bArmed != GCarry.bArmed || Row != GCarry.Row || Id != GCarry.Id || bSprint != GCarry.bSprint || (bArmed && Off != GCarry.Off))
        UE_LOG(LogTemp, Display, TEXT("PALM_CARRY state low=%d id=%s row=%s aiming=%d sprint=%d armed=%d t=%.3f off=%s"),
            bLow ? 1 : 0, Id.IsEmpty() ? TEXT("-") : *Id, Row.IsEmpty() ? TEXT("-") : *Row, bAimingNow ? 1 : 0, bSprint ? 1 : 0, bArmed ? 1 : 0, Now, OffNames[Off]);
    GCarry.bLow = bLow;
    GCarry.bBody = bBody;
    GCarry.Off = Off;
    GCarry.bArmed = bArmed;
    GCarry.bSprint = bSprint;
    GCarry.Id = Id;
    GCarry.Row = Row;
    {
        FScopeLock Lock(&GCarryLock);
        GCarryShared.Body = Body;
        GCarryShared.Alpha = GCarry.bPose ? FMath::SmoothStep(0.f, 1.f, GCarry.Lin) : 0.f;
        GCarryShared.Pose = GCarry.Now;
        GCarryShared.Hand = GCarry.Hand;
        GCarryShared.Clip = GCarryClips[GCarry.Hand.Family].bReady ? &GCarryClips[GCarry.Hand.Family] : nullptr;
        GCarryShared.Fire = GCarry.bFire ? 1.f : 0.f;
        const TPair<FVector, FVector>* Line = GCarryLegClear != 0 ? GCarry.Lines.Find(GCarry.Id) : nullptr;
        GCarryShared.bLine = Line != nullptr;
        if (Line) { GCarryShared.Muzzle = Line->Key; GCarryShared.Butt = Line->Value; }
        GCarryShared.LegMargin = GCarryLegClear != 0 ? GCarryLegMargin : -1.f;
        GCarryShared.LegMost = GCarryLegMost;
        GCarryShared.Time = Now;
        GCarryShared.Lowering = GCarryLowering;
        GCarryShared.bLower = Goal > .5f && GCarry.Lin < 1.f;
    }
    GCarryBody.store(Body);
    GCarryLive.store(true);
    return bBody;
}

void FPalmWeaponCarry::Layer(FPoseContext& Output)
{
    if (!GCarryLive.load(std::memory_order_relaxed)) return;

    if (!Output.AnimInstanceProxy || Output.AnimInstanceProxy->GetSkelMeshComponent() != GCarryBody.load(std::memory_order_relaxed)) return;
    FCarryShared S;
    {
        FScopeLock Lock(&GCarryLock);
        S = GCarryShared;
    }
    if (!S.Body || !S.Clip || !Output.AnimInstanceProxy || Output.AnimInstanceProxy->GetSkelMeshComponent() != S.Body) return;
    const float A = S.Alpha * S.Pose.Weight;
    if (A <= .0001f) return;
    const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
    auto Find = [&Bones](const FName& Name)
    {
        const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
        return Index != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)) : FCompactPoseBoneIndex(INDEX_NONE);
    };
    static const FName NPelvis(TEXT("pelvis")), NChest(TEXT("spine_05")), NUpR(TEXT("upperarm_r")), NLoR(TEXT("lowerarm_r")),
        NUpL(TEXT("upperarm_l")), NLoL(TEXT("lowerarm_l"));
    const FCompactPoseBoneIndex Pelvis = Find(NPelvis), Chest = Find(NChest), UpR = Find(NUpR), LoR = Find(NLoR), HandR = Find(GCarryHandR),
        UpL = Find(NUpL), LoL = Find(NLoL), HandL = Find(GCarryHandL);
    if (!Pelvis.IsValid() || !Chest.IsValid() || !UpR.IsValid() || !LoR.IsValid() || !HandR.IsValid() || !UpL.IsValid() || !LoL.IsValid() || !HandL.IsValid()) return;
    const FCompactPoseBoneIndex RootR = Bones.GetParentBoneIndex(UpR), RootL = Bones.GetParentBoneIndex(UpL);
    if (!RootR.IsValid() || !RootL.IsValid()) return;
    FCSPose<FCompactPose> CS;
    CS.InitPose(Output.Pose);

    const FQuat InMesh = FRotator(0.f, 90.f, 0.f).Quaternion();
    const FVector Anchor = FMath::Lerp(CS.GetComponentSpaceTransform(Pelvis).GetLocation(), CS.GetComponentSpaceTransform(Chest).GetLocation(), double(S.Pose.Anchor));
    FQuat HandTurn = ((InMesh * S.Pose.Aim) * S.Hand.InHand.Inverse()).GetNormalized();

    const FCompactPoseBoneIndex Arms[6] = {UpR, LoR, HandR, UpL, LoL, HandL};
    if (S.Lowering != GCarryLoweringSeen)
    {
        GCarryLoweringSeen = S.Lowering;
        for (int32 Slot = 0; Slot < 6; ++Slot)
            GCarryArmFrom[Slot] = GCarryDrawnAt[Slot] >= 0. && S.Time - GCarryDrawnAt[Slot] >= 0. && S.Time - GCarryDrawnAt[Slot] < .12 ? GCarryDrawn[Slot] : Output.Pose[Arms[Slot]];
        GCarryHasFrom = true;
    }
    const bool bFromDrawn = S.bLower && GCarryHasFrom;

    const float Late = FMath::SmoothStep(.6f, 1.f, S.Alpha) * FMath::Clamp((1.f - S.Pose.Weight) * 10.f, 0.f, 1.f);
    auto Mix = [&Output, &Arms, &S, bFromDrawn, Late](int32 Slot, const FTransform& To, float W)
    {
        FTransform& Bone = Output.Pose[Arms[Slot]];
        FQuat Turn = Bone.GetRotation();
        FVector At = Bone.GetTranslation();
        if (bFromDrawn)
        {
            Turn = FQuat::Slerp(GCarryArmFrom[Slot].GetRotation(), Turn, Late).GetNormalized();
            At = FMath::Lerp(GCarryArmFrom[Slot].GetTranslation(), At, double(Late));
        }
        Bone.SetRotation(FQuat::Slerp(Turn, To.GetRotation(), W).GetNormalized());
        Bone.SetTranslation(FMath::Lerp(At, To.GetTranslation(), double(W)));
        GCarryDrawn[Slot] = Bone;
        GCarryDrawnAt[Slot] = S.Time;
    };
    auto Fingers = [&Output, &Find](const TArray<FName>& Names, const TArray<FQuat>& Turns, float W)
    {
        for (int32 I = 0; I < Names.Num(); ++I)
        {
            const FCompactPoseBoneIndex Index = Find(Names[I]);
            if (!Index.IsValid()) continue;
            FTransform& Bone = Output.Pose[Index];
            Bone.SetRotation(FQuat::Slerp(Bone.GetRotation(), Turns[I], W).GetNormalized());
        }
    };

    const FTransform ParentR = CS.GetComponentSpaceTransform(RootR);
    FTransform Upper = CS.GetComponentSpaceTransform(UpR), Lower = CS.GetComponentSpaceTransform(LoR), Hand = CS.GetComponentSpaceTransform(HandR);
    FVector HandAt = Anchor + InMesh.RotateVector(S.Pose.Grip) - HandTurn.RotateVector(S.Hand.GripInHand);
    HandAt = FMath::Lerp(HandAt, Hand.GetLocation(), double(S.Pose.Swing));

    bool bPushed = false;
    if (S.bLine && S.LegMargin >= 0.f && S.Pose.Left < .5f)
    {
        static const FName Names[6] = {TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l")};
        FVector At[6];
        bool bAll = true;
        for (int32 I = 0; I < 6 && bAll; ++I)
        {
            const FCompactPoseBoneIndex Index = Find(Names[I]);
            bAll = Index.IsValid();
            if (bAll) At[I] = CS.GetComponentSpaceTransform(Index).GetLocation();
        }
        if (bAll)
        {
            const FVector Out = InMesh.RotateVector(FVector(0., 1., 0.));
            const FVector ToMuzzle = HandTurn.RotateVector(S.Muzzle), ToButt = HandTurn.RotateVector(S.Butt);
            double Push = 0.;
            for (int32 Pass = 0; Pass < 2; ++Pass)
                for (int32 Limb = 0; Limb < 4; ++Limb)
                {
                    const int32 From = Limb < 2 ? Limb : Limb + 1;
                    const double Radius = (Limb % 2 == 0 ? 8. : 5.5) + 2. + double(S.LegMargin);
                    const FVector Base = HandAt + Out * Push;
                    FVector OnWeapon, OnLimb;
                    FMath::SegmentDistToSegmentSafe(Base + ToMuzzle, Base + ToButt, At[From], At[From + 1], OnWeapon, OnLimb);
                    const FVector Apart = OnWeapon - OnLimb;
                    const double Far = Apart.Size();
                    if (Far >= Radius) continue;
                    const double Along = FVector::DotProduct(Apart, Out);
                    const double Need = FMath::Sqrt(FMath::Max(0., Radius * Radius - FMath::Max(0., Far * Far - Along * Along))) - Along;
                    Push += FMath::Max(0., Need) * FMath::SmoothStep(0., 2., Radius - Far);
                }

            const double Step = GCarryPushAt >= 0. && S.Time > GCarryPushAt ? FMath::Min(S.Time - GCarryPushAt, .2) : 0.;
            const double Want = FMath::Min(Push, double(S.LegMost));
            GCarryPush = Want > GCarryPush ? FMath::Min(Want, GCarryPush + 150. * Step) : FMath::Max(Want, GCarryPush - 50. * Step);
            bPushed = true;
            HandAt += Out * GCarryPush;
        }
    }
    if (!bPushed) GCarryPush = 0.;
    GCarryPushAt = S.Time;

    if (S.Fire > 0.f && S.Clip->bHold)
    {
        HandAt = FMath::Lerp(HandAt, CS.GetComponentSpaceTransform(Chest).GetLocation() + S.Clip->HandFromChest, double(S.Fire));
        HandTurn = FQuat::Slerp(HandTurn, S.Clip->HandTurn, S.Fire).GetNormalized();
    }
    AnimationCore::SolveTwoBoneIK(Upper, Lower, Hand, Upper.GetLocation() + InMesh.RotateVector(S.Pose.ElbowR).GetSafeNormal() * 1000., HandAt, false, 1., 1.);
    Hand.SetRotation(HandTurn);
    Mix(0, Upper.GetRelativeTransform(ParentR), A);
    Mix(1, Lower.GetRelativeTransform(Upper), A);
    Mix(2, Hand.GetRelativeTransform(Lower), A);
    Fingers(S.Clip->RightNames, S.Clip->RightTurns, A);

    const float WL = S.Pose.Left * FMath::SmoothStep(0.f, .35f, A);
    if (WL > .0001f)
    {
        const FTransform FinalUpper = Output.Pose[UpR] * ParentR, FinalLower = Output.Pose[LoR] * FinalUpper, FinalHand = Output.Pose[HandR] * FinalLower;
        const FTransform Want = S.Clip->LeftInRight * FinalHand;
        const FTransform ParentL = CS.GetComponentSpaceTransform(RootL);
        FTransform UpperL = CS.GetComponentSpaceTransform(UpL), LowerL = CS.GetComponentSpaceTransform(LoL), HandLeft = CS.GetComponentSpaceTransform(HandL);
        AnimationCore::SolveTwoBoneIK(UpperL, LowerL, HandLeft, UpperL.GetLocation() + InMesh.RotateVector(S.Pose.ElbowL).GetSafeNormal() * 1000., Want.GetLocation(), false, 1., 1.);
        HandLeft.SetRotation(Want.GetRotation());
        Mix(3, UpperL.GetRelativeTransform(ParentL), WL);
        Mix(4, LowerL.GetRelativeTransform(UpperL), WL);
        Mix(5, HandLeft.GetRelativeTransform(LowerL), WL);
        Fingers(S.Clip->LeftNames, S.Clip->LeftTurns, WL);
    }
}
