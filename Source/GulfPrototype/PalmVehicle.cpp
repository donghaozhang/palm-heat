#include "PalmVehicle.h"
#include "PalmCarGrenade.h"
#include "PalmCarPart.h"
#include "PalmCoachLine.h"
#include "PalmCarSound.h"
#include "PalmCarWreck.h"
#include "PalmCrashFx.h"
#include "PalmWantedNow.h"
#include "PalmImpactFeedback.h"
#include "PalmPed.h"
#include "PalmPoliceNear.h"
#include "PalmRide.h"
#include "PalmSound.h"
#include "PalmStagger.h"
#include "PalmTurns.h"
#include "PalmVehicleCabin.h"
#include "PalmCalima.h"
#include "PalmDriverFit.h"
#include "PalmWorldDamage.h"
#include "PalmHullFit.h"

#include "PalmMapBeachFleet.h"

#include "PalmMapBeachCar.h"

#include "PalmMapBeachPalms.h"

#include "PalmMapBeachProps.h"

#include "PalmMapBeachCrash.h"

#include "PalmMapBeachPockets.h"

#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "GulfCharacter.h"
#include "PalmController.h"
#include "PalmCoastMission.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "PalmCalimaLift.inl"
#include "PalmSolanoRail.inl"
#include "PalmPilot.inl"
#include "PalmSU7Console.inl"

namespace
{
int32 GElectricBladeTrace=0;
FAutoConsoleVariableRef CVarElectricBladeTrace(TEXT("palm.EV.BladeTrace"), GElectricBladeTrace,
    TEXT("Report local transforms and speed as the rear aerofoil extends or stows."));

// A car against somebody on foot, in cm/s. Below HurtFrom he is only pushed out of the way; at FellsAt one blow takes all a passer-by has.
constexpr float HurtFrom = 333.f, FellsAt = 1250.f;
// On a slope a car that stands stays where it is with the hand brake on, while somebody gets in or out, and while nobody is in it. It used to run away downhill from under him.
int32 GBoardHold = 1;
FAutoConsoleVariableRef CVarPalmBoardHold(TEXT("palm.Board.Hold"), GBoardHold,
    TEXT("1 = a car that stands on a slope does not roll off with the hand brake on, while somebody gets in or out, or when nobody is in it. 0 = as before."));
constexpr float HoldsUnder = 40.f;        // cm/s: faster than that it is still on its way
// A driver of the traffic still waits behind somebody he touches slower than this; the player's car never gets stuck on a person.
constexpr float TouchOnly = 120.f;
constexpr float PersonKg = 75.f;

struct FPartDescription { FName Name; FVector Offset; };
struct FModelDescription
{
    FString Id, DisplayName;
    EPalmVehicleKind Kind;
    FVector Dimensions;
    float WheelRadius;
    float MassKg;
    TArray<FPartDescription> Parts;
};
const TArray<FModelDescription>& VehicleCatalog()
{
    static const TArray<FModelDescription> Models = {
#include "PalmVehicleData.inl"
    };
    return Models;
}
float Shore(float North)
{
    const float DistanceToTip = 240.f - FMath::Abs(North);
    const float Corner = FMath::Clamp(1.f - DistanceToTip / 38.f, 0.f, 1.f);
    return 130.f + 6.5f * FMath::Sin((North + 40.f) / 61.f) + 2.2f * FMath::Sin((North - 15.f) / 23.f)
        + .9f * FMath::Sin(North / 9.5f + .7f) + 7.f * FMath::Exp(-FMath::Square(North - 150.f) / 2312.f)
        - 38.f * (1.f-FMath::Sqrt(1.f - FMath::Square(Corner)));
}
bool IsWater(const FVector& P)
{
    return FMath::Abs(P.X) > 24000.f || P.Y < -17600.f || P.Y > 100.f * Shore(P.X / 100.f);
}
}

namespace PalmVehicleCabin
{
namespace
{
int32 ReadSwitch()
{

    if (FParse::Param(FCommandLine::Get(),TEXT("PalmOldCars"))) return 1;
    if (FPlatformMisc::GetEnvironmentVariable(TEXT("PALM_OLD_CARS")).TrimStartAndEnd()==TEXT("1")) return 2;
    return 0;
}
int32 Switch()
{
    static const int32 Value=ReadSwitch();
    return Value;
}
const TArray<FPalmCabinRow>& Cabins()
{
    static const TArray<FPalmCabinRow> Rows = {
#include "PalmVehicleCabins.inl"
    };
    return Rows;
}
const TArray<FPalmPackRow>& PackRows()
{
    static const TArray<FPalmPackRow> Rows = {
#include "PalmVehiclePackData.inl"
    };
    return Rows;
}
const TArray<FPalmSeatRow>& PackSeats()
{
    static const TArray<FPalmSeatRow> Rows = {
#include "PalmVehiclePackSeats.inl"
    };
    return Rows;
}

TSet<FString>& RetiredPackRows()
{
    static TSet<FString> Ids;
    return Ids;
}
}
bool UseOldCars() { return Switch()!=0; }
const TCHAR* SwitchSource() { return Switch()==1 ? TEXT("commandline") : Switch()==2 ? TEXT("environment") : TEXT("default"); }
const FPalmPackRow* FindPackRow(const FString& Id)
{
    if (UseOldCars() || RetiredPackRows().Contains(Id)) return nullptr;
    // Resolve the shell, seat anchors and hinge pivots together. All three
    // otherwise resolve to the same front-engine muscle car. Some lightweight
    // cooks only contain the shared fleet, so retain their original setup.
    if (Id == TEXT("Meteora") || Id == TEXT("Scythe") || Id == TEXT("Vespera"))
    {
        static const TSet<FString> Available = []
        {
            TSet<FString> Found;
            if (!FParse::Param(FCommandLine::Get(), TEXT("PalmStockSupers")))
                for (const FString& Name : { FString(TEXT("Meteora")), FString(TEXT("Scythe")), FString(TEXT("Vespera")) })
                {
                    const FString Prefix = TEXT("/Game/PalmVehicles/") + Name + TEXT("/SM_") + Name;
                    bool Complete = true;
                    for (const TCHAR* Part : { TEXT("_Cabin"), TEXT("_Door_L"), TEXT("_Door_R"), TEXT("_Wheel_FL"), TEXT("_Wheel_FR"), TEXT("_Wheel_RL"), TEXT("_Wheel_RR") })
                        if (!FPackageName::DoesPackageExist(Prefix + Part)) { Complete = false; break; }
                    if (Complete) Found.Add(Name);
                }
            return Found;
        }();
        if (Available.Contains(Id)) return nullptr;
    }
    return PackRows().FindByPredicate([&Id](const FPalmPackRow& Row){return Id==Row.Id;});
}
const FPalmSeatRow* FindPackSeat(const FString& Id)
{

    if (!FindPackRow(Id)) return nullptr;
    return PackSeats().FindByPredicate([&Id](const FPalmSeatRow& Row){return Id==Row.Model;});
}
const FPalmCabinRow& ReferenceCabin() { return Cabins()[0]; }
const FPalmCabinRow& FindCabin(const FString& BodyKey)
{
    const FPalmCabinRow* Row=Cabins().FindByPredicate([&BodyKey](const FPalmCabinRow& Item){return BodyKey==Item.Body;});
    return Row ? *Row : ReferenceCabin();
}
int32 NumCabinRows() { return Cabins().Num(); }
int32 NumPackRows() { return PackRows().Num(); }
}

APalmVehicle::APalmVehicle()
{

    static ConstructorHelpers::FObjectFinder<UMaterialInterface> CrashBody(TEXT("/Game/PalmVehicles/Materials/M_PalmCrashBody.M_PalmCrashBody"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> CrashGlass(TEXT("/Game/PalmVehicles/Materials/M_PalmCrashGlass.M_PalmCrashGlass"));
    DamagedBodyMaterial = CrashBody.Object;
    DamagedGlassMaterial = CrashGlass.Object;
    CabinRow = &PalmVehicleCabin::ReferenceCabin();
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    AutoPossessAI = EAutoPossessAI::Disabled;
    Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("VehicleHull"));
    SetRootComponent(Hull);
    Hull->SetBoxExtent(FVector(210,85,55));
    Hull->SetCollisionProfileName(TEXT("Pawn"));
    Hull->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
    Hull->SetGenerateOverlapEvents(false);
    ModelRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VehicleModel"));
    ModelRoot->SetupAttachment(Hull);
    Body = CreateDefaultSubobject<UPalmCarPart>(TEXT("Body"));
    Body->SetupAttachment(ModelRoot);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("ChaseArm"));
    Boom->SetupAttachment(Hull);
    Boom->SetRelativeRotation(FRotator(-11,0,0));
    Boom->bEnableCameraLag = true;
    Boom->CameraLagSpeed = 11.f;
    Boom->ProbeSize = 10.f;
    Boom->bAutoActivate = false;                // it works only while somebody looks through it, see BecomeViewTarget
    Boom->PrimaryComponentTick.bStartWithTickEnabled = false;
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("ChaseCamera"));
    Camera->SetupAttachment(Boom,USpringArmComponent::SocketName);
    Camera->FieldOfView = 76.f;
    Engine = CreateDefaultSubobject<UAudioComponent>(TEXT("VehicleEngine"));
    Engine->SetupAttachment(Hull);
    Engine->bAutoActivate=false;
}

bool APalmVehicle::Configure(const FString& Requested)
{
    const PalmCoachLine::FVariant* Special = PalmCoachLine::Identify(Requested);
    const FString Id = Special ? FString(Special->Body) : Requested;
    const FModelDescription* Model=VehicleCatalog().FindByPredicate([&Id](const auto& Item){return Item.Id==Id;});
    if (!Model) return false;
    ModelId=Model->Id;
    DisplayName = Special ? FString(Special->Badge) : Model->DisplayName;
    if (Special) Tags.AddUnique(FName(Special->Kit));
    Kind=Model->Kind;
    Dimensions=Model->Dimensions;
    if (Kind == EPalmVehicleKind::Car) Hull->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    WheelRadius=FMath::Max(Model->WheelRadius,24.f);
    Road.MassKg=Model->MassKg;

    PackRow=PalmVehicleCabin::FindPackRow(Id);
    if (PackRow && !ConfigurePackBody())
    {

        PalmVehicleCabin::RetiredPackRows().Add(Id);
        PackRow=nullptr;
    }
    CabinRow=&PalmVehicleCabin::FindCabin(GetBodyKey());
    if (PackRow && FCString::Strcmp(CabinRow->Body,PackRow->Body)!=0)
        UE_LOG(LogTemp,Error,TEXT("PALM_FLEET_ERROR id=%s what=cabin-row-missing body=%s used=%s"),*Id,PackRow->Body,CabinRow->Body);
    if (PackRow && !PalmVehicleCabin::FindPackSeat(Id))
        UE_LOG(LogTemp,Error,TEXT("PALM_FLEET_ERROR id=%s what=pack-seat-row-missing body=%s"),*Id,PackRow->Body);
    const FString Prefix=TEXT("/Game/PalmVehicles/")+Id+TEXT("/SM_")+Id;
    const bool bCalima=Id==TEXT("Calima");
    const bool bEV=PalmCalima::Electric(Id);
    if (bCalima || bEV)
    {
        PalmCalima::FPackage Kit;
        if (!PalmCalima::Assemble(this,Kit,Id) || Model->Parts.Num()!=4) return false;
        const auto Attach=[this,&Kit](FName Name,int32 K)
        {
            auto* Piece=NewObject<UPalmCarPart>(this,Name);
            AddInstanceComponent(Piece);
            Piece->SetupAttachment(ModelRoot);
            Piece->SetMobility(EComponentMobility::Movable);
            Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Piece->SetGenerateOverlapEvents(false);
            Piece->SetStaticMesh(Kit.Mesh[K]);
            Piece->SetRelativeLocationAndRotation(Kit.Hinge[K],FRotator(0,180,0));
            Piece->RegisterComponent();
            return Piece;
        };
        Body->SetStaticMesh(Kit.Mesh[0]);
        LeftDoor=Attach(TEXT("Door_L"),1);
        RightDoor=Attach(TEXT("Door_R"),2);
        if (bCalima && (!PalmCalimaLift::Install(*this,*LeftDoor,-1.f) ||
            !PalmCalimaLift::Install(*this,*RightDoor,1.f))) return false;
        for (int32 K=0; K<4; ++K)
        {
            const FPartDescription& Wheel=Model->Parts[K];
            if (!Kit.Hinge[K+3].Equals(Wheel.Offset,.1)) return false;
            Parts.Add(Attach(Wheel.Name,K+3));
            Parts.Last()->SetReceivesDecals(false);     // what lies on the road stays there
            PartNames.Add(Wheel.Name);
            RoadWheels.Add({Wheel.Offset,Parts.Num()-1});
            if (Wheel.Offset.X>0.) Road.FrontAxle=Wheel.Offset.X;
            else Road.RearAxle=-Wheel.Offset.X;
        }
        Extras.Add(Attach(TEXT("CalimaSteering"),7));
        for (int32 K=0; K<4; ++K)
            Extras.Add(Attach(FName(*FString::Printf(TEXT("CalimaCalliper_%d"),K)),K+8));
        if (Kit.Mesh[PalmCalima::BladePart] && Kit.Mesh[PalmCalima::LinkPart])
        {
            // A single swing arm component drives the pair of trunnions.
            // Keep the blade at its original mounting point and parent it
            // to the link, so its hinge cannot slip during suspension travel.
            auto* Link=Attach(TEXT("AeroLink"),PalmCalima::LinkPart);
            auto* Blade=Attach(TEXT("AeroBlade"),PalmCalima::BladePart);
            if (!Blade->AttachToComponent(Link,FAttachmentTransformRules::KeepWorldTransform)) return false;
            Extras.Add(Link);
            Extras.Add(Blade);
        }
        Tags.AddUnique(bEV ? TEXT("PalmEV") : TEXT("Calima"));
        PalmCalima::Drive(Body,Parts,Extras,0.f,false,false,bEV);
    }
    else if (!PackRow && !ConfigureDoors(Prefix))
    {
        UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,*Prefix);
        if (!Mesh)
        {
            UE_LOG(LogTemp,Error,TEXT("PALM_FLEET_ERROR id=%s what=body-mesh-missing asset=%s"),*Id,*Prefix);
            return false;
        }
        Body->SetStaticMesh(Mesh);
    }

    Body->SetRelativeRotation(FRotator(0,180,0));
    GroundOffset=FMath::Clamp(static_cast<float>(Dimensions.Z)*.48f,35.f,145.f);
    const float SkinClearance=Kind==EPalmVehicleKind::Boat ? 20.f : 19.f;

    HullExtentOld=FVector(Dimensions.X*.43f,Dimensions.Y*.43f,FMath::Max(12.f,GroundOffset-SkinClearance));
    Hull->SetBoxExtent(FPalmHullFit::Extent(*this));
    ModelRoot->SetRelativeLocation(FVector(0,0,-GroundOffset));
    if (!bCalima && !bEV) for(const FPartDescription& Part:Model->Parts)
    {
        if (PackRow)
        {

            if (IsRoadVehicle() && Part.Name.ToString().StartsWith(TEXT("Wheel_")))
            {
                if (Part.Offset.X > 0.) Road.FrontAxle = Part.Offset.X;
                else Road.RearAxle = -Part.Offset.X;
            }
            continue;
        }
        UStaticMesh* PartMesh=LoadObject<UStaticMesh>(nullptr,*(Prefix+TEXT("_")+Part.Name.ToString()));
        if (!PartMesh)
        {
            UE_LOG(LogTemp,Error,TEXT("PALM_FLEET_ERROR id=%s what=part-mesh-missing asset=%s_%s"),*Id,*Prefix,*Part.Name.ToString());
            continue;
        }
        auto* Component=NewObject<UPalmCarPart>(this,Part.Name);
        AddInstanceComponent(Component);
        Component->SetupAttachment(ModelRoot);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetStaticMesh(PartMesh);
        Component->SetRelativeLocationAndRotation(Part.Offset,FRotator(0,180,0));
        // The tyres of the bikes and the scooter are plain white: the picture that was to darken them is not in the
        // game. They wear the rubber of the cars instead.
        for (int32 Slot=0; Kind==EPalmVehicleKind::Bike && Slot<Component->GetNumMaterials(); ++Slot)
        {
            const UMaterialInterface* Worn=Component->GetMaterial(Slot);
            if (!Worn || !Worn->GetName().StartsWith(TEXT("MI_A3_Tyre"))) continue;
            if (auto* Rubber=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PalmVehicles/Materials/MI_A1_Tyre"))) Component->SetMaterial(Slot,Rubber);
        }
        Component->RegisterComponent();
        Parts.Add(Component);
        PartNames.Add(Part.Name);
        if (IsRoadVehicle() && Part.Name.ToString().StartsWith(TEXT("Wheel_")))
        {
            Component->SetReceivesDecals(false);
            RoadWheels.Add({Part.Offset, Parts.Num() - 1});
            if (Part.Offset.X > 0.) Road.FrontAxle = Part.Offset.X;
            else Road.RearAxle = -Part.Offset.X;
        }
    }

    if (IsRoadVehicle()) Road.Configure(Id, Kind == EPalmVehicleKind::Bike, Model->Dimensions);
    if (Special)
    {
        Road.MotorAcceleration = Special->Motor;
        Road.TopSpeed = Special->Limit;
        Road.BrakeDeceleration = Special->Stop;
        Road.TyreGrip = Special->Grip;
        UE_LOG(LogTemp, Display, TEXT("PALM_SPECIAL kit=%s body=%s badge=%s motor=%.0f limit=%.0f brake=%.0f grip=%.0f"),
            Special->Kit, *ModelId, *DisplayName, Road.MotorAcceleration, Road.TopSpeed, Road.BrakeDeceleration, Road.TyreGrip);
    }
    if (Kind == EPalmVehicleKind::Bike) ModelRoot->SetRelativeRotation(FRotator(0, 0, StandLean));
    BaseMotorAcceleration = Road.MotorAcceleration;
    BaseTyreGrip = Road.TyreGrip;
    Boom->TargetArmLength=FMath::Clamp(static_cast<float>(Dimensions.X)*1.1f+180.f,410.f,1320.f);
    Boom->SocketOffset=FVector(0,0,FMath::Clamp(static_cast<float>(Dimensions.Z)*.4f,30.f,135.f));
    GeometricWheelbase=!IsRoadVehicle() ? 0.f : PackRow ? float(PackRow->WheelFL.X-PackRow->WheelRL.X) : Road.FrontAxle+Road.RearAxle;
    LogConfiguration(PackRow ? 4 : Model->Parts.Num());
    return true;
}

bool APalmVehicle::ConfigurePackBody()
{

    if (Kind!=EPalmVehicleKind::Car)
    {
        UE_LOG(LogTemp,Error,TEXT("PALM_FLEET_ERROR id=%s what=pack-row-on-non-car body=%s"),*ModelId,PackRow->Body);
        return false;
    }
    const FString Prefix=PackRow->MeshPrefix;
    bool bComplete=true;
    const auto Load=[this,&Prefix,&bComplete](const TCHAR* Piece)
    {
        const FString Path=Prefix+TEXT("_")+Piece;
        UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
        if (!Mesh)
        {
            bComplete=false;
            UE_LOG(LogTemp,Error,TEXT("PALM_FLEET_ERROR id=%s what=pack-mesh-missing asset=%s"),*ModelId,*Path);
        }
        return Mesh;
    };
    UStaticMesh* Cabin=Load(TEXT("Cabin"));
    UStaticMesh* Left=Load(TEXT("Door_L"));
    UStaticMesh* Right=Load(TEXT("Door_R"));
    struct FDrawnWheel { const TCHAR* Name; FVector Offset; UStaticMesh* Mesh; };
    FDrawnWheel Wheels[]={{TEXT("Wheel_FL"),PackRow->WheelFL,nullptr},{TEXT("Wheel_FR"),PackRow->WheelFR,nullptr},
        {TEXT("Wheel_RL"),PackRow->WheelRL,nullptr},{TEXT("Wheel_RR"),PackRow->WheelRR,nullptr}};
    for (FDrawnWheel& Wheel : Wheels) Wheel.Mesh=Load(Wheel.Name);
    if (!bComplete) return false;

    Dimensions=PackRow->Dimensions;
    WheelRadius=FMath::Max(PackRow->TyreRadius,24.f);
    const auto AddPiece=[this](FName Name,UStaticMesh* Mesh,const FVector& Offset)
    {
        auto* Piece=NewObject<UPalmCarPart>(this,Name);
        AddInstanceComponent(Piece);
        Piece->SetupAttachment(ModelRoot);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetStaticMesh(Mesh);
        Piece->SetRelativeLocationAndRotation(Offset,FRotator(0,180,0));

        Piece->SetEvaluateWorldPositionOffset(false);
        Piece->RegisterComponent();
        return Piece;
    };
    Body->SetStaticMesh(Cabin);
    Body->SetEvaluateWorldPositionOffset(false);
    LeftDoor=AddPiece(TEXT("Door_L"),Left,PackRow->LeftHinge);
    RightDoor=AddPiece(TEXT("Door_R"),Right,PackRow->RightHinge);
    for (const FDrawnWheel& Wheel : Wheels)
    {
        Parts.Add(AddPiece(FName(Wheel.Name),Wheel.Mesh,Wheel.Offset));
        Parts.Last()->SetReceivesDecals(false);
        PartNames.Add(FName(Wheel.Name));
        RoadWheels.Add({Wheel.Offset, Parts.Num() - 1});
    }

    for (const TCHAR* Extra : PackRow->Extras)
    {
        const FString Path=Prefix+TEXT("_")+Extra;
        if (UStaticMesh* Mesh=LoadObject<UStaticMesh>(nullptr,*Path)) Extras.Add(AddPiece(FName(Extra),Mesh,FVector::ZeroVector));
        else UE_LOG(LogTemp,Error,TEXT("PALM_FLEET_ERROR id=%s what=pack-extra-missing asset=%s"),*ModelId,*Path);
    }

    if (UMaterialInterface* Paint=LoadObject<UMaterialInterface>(nullptr,PackRow->Paint))
    {
        for (UStaticMeshComponent* Piece : {Body.Get(),LeftDoor.Get(),RightDoor.Get()})
            for (int32 Slot=0; Slot<Piece->GetNumMaterials(); ++Slot)
            {
                const UMaterialInterface* Material=Piece->GetMaterial(Slot);
                if (Material && Material->GetMaterial()==Paint->GetMaterial()) Piece->SetMaterial(Slot,Paint);
            }
    }
    else UE_LOG(LogTemp,Error,TEXT("PALM_FLEET_ERROR id=%s what=pack-paint-missing asset=%s"),*ModelId,PackRow->Paint);
    return true;
}

FString APalmVehicle::GetBodyKey() const
{
    return PackRow ? FString(PackRow->Body) : TEXT("old:")+ModelId;
}

void APalmVehicle::LogConfiguration(int32 PartsExpected) const
{

    const auto Lods=[](const UStaticMeshComponent* Piece){return Piece && Piece->GetStaticMesh() ? Piece->GetStaticMesh()->GetNumLODs() : 0;};
    const bool bDoors=LeftDoor || RightDoor;
    const int32 Expected=(bDoors ? 3 : 1)+PartsExpected;
    const int32 Found=(Body->GetStaticMesh() ? 1 : 0)+(LeftDoor ? 1 : 0)+(RightDoor ? 1 : 0)+Parts.Num();
    FString PieceLods=FString::Printf(TEXT("Body:%d"),Lods(Body));
    if (bDoors) PieceLods+=FString::Printf(TEXT(",Door_L:%d,Door_R:%d"),Lods(LeftDoor),Lods(RightDoor));
    for (int32 I=0;I<Parts.Num();++I) PieceLods+=FString::Printf(TEXT(",%s:%d"),*PartNames[I].ToString(),Lods(Parts[I]));
    FString Wheels;
    for (const FRoadWheel& Wheel : RoadWheels)
        Wheels+=FString::Printf(TEXT("%s(%.9g,%.9g,%.9g)"),Wheels.IsEmpty() ? TEXT("") : TEXT(","),Wheel.Rest.X,Wheel.Rest.Y,Wheel.Rest.Z);
    const TCHAR* KindNames[]={TEXT("Car"),TEXT("Bike"),TEXT("Boat"),TEXT("Helicopter")};

    const TCHAR* Class=!IsRoadVehicle() ? TEXT("none") : Road.bPalmettoPrototype ? TEXT("palmetto") :
        Kind==EPalmVehicleKind::Bike ? TEXT("bike") : Road.TopSpeed==1900.f ? TEXT("heavy") : Road.TopSpeed > 3450.f ? TEXT("super") : Road.TopSpeed==3450.f ? TEXT("sports") : TEXT("standard");
    const FString BodyKey=GetBodyKey();
    const FVector Extent=Hull->GetUnscaledBoxExtent();
    UE_LOG(LogTemp,Display,TEXT("PALM_FLEET_VEHICLE id=%s body=%s mode=%s kind=%s class=%s meshes=%d/%d doors=%d wheels=%d lods=%s dims=(%.9g,%.9g,%.9g) tyre=%.9g groundoffset=%.9g hull=(%.9g,%.9g,%.9g) boom=%.9g boomz=%.9g drawnwheels=%s drawnwheelbase=%.9g axles=%.9g/%.9g paint=%s extras=%d cabin=%s"),
        *ModelId,*BodyKey,PackRow ? TEXT("pack") : TEXT("native"),KindNames[int32(Kind)],Class,Found,Expected,
        bDoors ? 2 : 0,RoadWheels.Num(),*PieceLods,Dimensions.X,Dimensions.Y,Dimensions.Z,WheelRadius,GroundOffset,Extent.X,Extent.Y,Extent.Z,
        Boom->TargetArmLength,Boom->SocketOffset.Z,*Wheels,GeometricWheelbase,Road.FrontAxle,Road.RearAxle,
        PackRow ? PackRow->Paint : TEXT("-"),Extras.Num(),CabinRow->Body);
    const bool bAtRest=Road.Velocity.IsZero() && Road.YawRate==0.f && Road.SteerAngle==0.f && Road.BodyPitch==0.f && Road.BodyRoll==0.f &&
        Road.PitchRate==0.f && Road.RollRate==0.f && Road.LongAcceleration==0.f && Road.LateralAcceleration==0.f && Road.Power==0.f &&
        Road.Handbrake==0.f && Road.FrontCornering==0.f && Road.RearCornering==0.f;
    UE_LOG(LogTemp,Display,TEXT("PALM_FLEET_HANDLING id=%s class=%s palmetto=%d mass=%.9g front=%.9g rear=%.9g top=%.9g motor=%.9g brake=%.9g grip=%.9g lock=%.9g frontdrive=%.9g loadtransfer=%.9g ride=%.9g pitchcompliance=%.9g rollcompliance=%.9g impactpitch=%.9g impactroll=%.9g basemotor=%.9g basegrip=%.9g atrest=%d"),
        *ModelId,Class,Road.bPalmettoPrototype ? 1 : 0,Road.MassKg,Road.FrontAxle,Road.RearAxle,Road.TopSpeed,Road.MotorAcceleration,
        Road.BrakeDeceleration,Road.TyreGrip,Road.SteeringLock,Road.FrontDriveShare,Road.LoadTransferRatio,Road.RideFrequency,
        Road.PitchCompliance,Road.RollCompliance,Road.ImpactPitchScale,Road.ImpactRollScale,BaseMotorAcceleration,BaseTyreGrip,bAtRest ? 1 : 0);
}

namespace PalmDoorMount
{
    struct FDoorPivots { const TCHAR* Id; FVector Left; FVector Right; };
    static const FDoorPivots Doors[] = {
#include "PalmVehicleDoors.inl"
    };
    const FDoorPivots* Find(const FString& Id)
    {
        for (const FDoorPivots& Mount : Doors)
            if (Id == Mount.Id) return &Mount;
        return nullptr;
    }
}

bool APalmVehicle::ConfigureDoors(const FString& MeshPrefix)
{
    if (const auto* Mount = PalmDoorMount::Find(ModelId))
    {
        const auto& Hinges = *Mount;
        UStaticMesh* Cabin = LoadObject<UStaticMesh>(nullptr, *(MeshPrefix + TEXT("_Cabin")));
        UStaticMesh* Left = LoadObject<UStaticMesh>(nullptr, *(MeshPrefix + TEXT("_Door_L")));
        UStaticMesh* Right = LoadObject<UStaticMesh>(nullptr, *(MeshPrefix + TEXT("_Door_R")));
        if (!Cabin || !Left || !Right) return false;
        Body->SetStaticMesh(Cabin);
        auto AddDoor = [this](FName Name, UStaticMesh* Mesh, const FVector& Pivot)
        {
            auto* Door = NewObject<UPalmCarPart>(this, Name);
            AddInstanceComponent(Door);
            Door->SetupAttachment(ModelRoot);
            Door->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Door->SetStaticMesh(Mesh);
            Door->SetRelativeLocationAndRotation(Pivot, FRotator(0, 180, 0));
            Door->RegisterComponent();
            return Door;
        };
        LeftDoor = AddDoor(TEXT("Door_L"), Left, Hinges.Left);
        RightDoor = AddDoor(TEXT("Door_R"), Right, Hinges.Right);
        if (ModelId==TEXT("Meteora")) PalmSolanoRail::Prepare(GetWorld(),Cabin);
        return true;
    }
    return false;
}

void APalmVehicle::SetDoorOpening(float Side, float Fraction)
{
    if (auto* Door = Side < 0.f ? LeftDoor.Get() : RightDoor.Get())
    {
        const float Degrees = 66.f * FMath::Clamp(Fraction, 0.f, 1.f);
        const FRotator Swing(0, 180.f - Side * Degrees, 0);
        if (ActorHasTag(TEXT("Calima")))
            PalmCalimaLift::Swing(*Door,Side,FMath::Clamp(Fraction,0.f,1.f));
        else if (!PackRow && ModelId == TEXT("Meteora"))
        {
            // A short, rising hinge link clears the fixed nose before the
            // long panel swings. Always evaluate from the closed position.
            if (const auto* Mount = PalmDoorMount::Find(ModelId))
            {
                if (Body && LeftDoor && RightDoor)
                    PalmSolanoRail::Swing(*this,*Body,*LeftDoor,*RightDoor,Mount->Left,Mount->Right,Side,Degrees);
                const FVector Shut = Side < 0.f ? Mount->Left : Mount->Right;
                const float Link = FMath::SmoothStep(0.f, 3.f, Degrees);
                Door->SetRelativeLocationAndRotation(Shut + FVector(0., Side < 0.f ? -7. : 7., 1.8) * Link, Swing);
            }
        }
        else Door->SetRelativeRotation(Swing);
    }
    FPalmRide::Door(*this, Side, Fraction);
}

void APalmVehicle::SpawnFleet(UWorld* World)
{
    if (!World || TActorIterator<APalmVehicle>(World)) return;
    const bool bOldCars=PalmVehicleCabin::UseOldCars();
    int32 Failed=0;
    auto Spawn=[World,&Failed](const TCHAR* Id,float North,float East,float Base,float Heading)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* V=World->SpawnActor<APalmVehicle>(APalmVehicle::StaticClass(),FVector(North,East,Base),FRotator(0,Heading,0),Params);

        if (!V) { ++Failed; UE_LOG(LogTemp,Error,TEXT("PALM_FLEET_ERROR id=%s what=not-spawned"),Id); return static_cast<APalmVehicle*>(nullptr); }
        if (!V->Configure(Id)) { ++Failed; UE_LOG(LogTemp,Error,TEXT("PALM_FLEET_ERROR id=%s what=not-configured-and-removed"),Id); V->Destroy(); return static_cast<APalmVehicle*>(nullptr); }
        V->SetActorLocation(FVector(North,East,Base+V->GroundOffset));
        return V;
    };

    if(!FPalmBeachFleet::Spawn(World,Spawn))
    {

    Spawn(TEXT("Ronin"),3100,-430,0,180);
    Spawn(TEXT("SportBike"),1450,-470,0,250);
    Spawn(TEXT("Scooter"),-5200,-470,0,250);
    Spawn(TEXT("Cruiser"),7200,-9640,0,110);
    Spawn(TEXT("SportBike"),-9500,-9640,0,110);
    Spawn(TEXT("Scooter"),14000,2200,15,0);
    Spawn(TEXT("Cruiser"),20600,-12000,15,90);
    Spawn(TEXT("Speedboat"),22100,-19000,-100,0);
    Spawn(TEXT("Speedboat"),20700,-20000,-100,180);
    Spawn(TEXT("JetSki"),19600,-18100,-100,270);
    for(float North : {-28.f,24.f})
        Spawn(TEXT("JetSki"),North*100.f,(Shore(North)+2.2f)*100.f,-100,90);
    Spawn(TEXT("HeliCivil"),22100,-3000,25,20);

    if(auto* PoliceHeli=Spawn(TEXT("HeliPolice"),22200,-5200,25,20))
    {
        PoliceHeli->bPatrolUnit=true;
        PoliceHeli->HomeBase=PoliceHeli->GetActorLocation();
        PoliceHeli->SetActorTickEnabled(true);
        PoliceHeli->SetActorTickInterval(.25f);
    }
    const TCHAR* Parked[]={TEXT("Cabana"),TEXT("Meteora"),TEXT("Vespera"),TEXT("Palmetto"),TEXT("Pico"),TEXT("Brisa"),
        TEXT("ThresherGT"),TEXT("VantaGT"),TEXT("GladesXL"),TEXT("Drover"),TEXT("PalmCab"),TEXT("Scythe"),TEXT("Packhorse"),
        TEXT("PoliceCruiser"),TEXT("PoliceSUV"),TEXT("BoxTruck"),TEXT("Ambulance"),TEXT("FireEngine"),TEXT("SwatTruck"),TEXT("GarbageTruck"),TEXT("IslandBus")};
    for(int32 I=0;I<UE_ARRAY_COUNT(Parked);++I)
    {
        const int32 Row=I%3;
        const float North=(I/3%2==0 ? 1.f:-1.f)*(4160.f+1920.f*(I/6));
        const float East=Row==0 ? -430.f : (Row==1 ? -10550.f : -9650.f);
        Spawn(Parked[I],North,East,0,Row==2 ? 0.f : 180.f);
    }

    auto Traffic=[&](const TCHAR* Id,float South,float North,float West,float East,int32 Start,int32 Offset)
    {
        constexpr float Lane=163.f;
        TArray<FVector> Circuit={FVector(South+Lane,West+Lane,0),FVector(North-Lane,West+Lane,0),
            FVector(North-Lane,East-Lane,0),FVector(South+Lane,East-Lane,0)};
        const FVector A=Circuit[Start], B=Circuit[(Start+1)%4];
        const FVector Direction=(B-A).GetSafeNormal();
        const FVector P=A+Direction*FMath::Min(float(Offset),float((B-A).Size()*.8));
        if(auto* V=Spawn(Id,P.X,P.Y,0,Direction.Rotation().Yaw))
        {
            V->Route=MoveTemp(Circuit);
            V->NextStop=(Start+1)%4;
            V->bPatrolUnit=V->ModelId==TEXT("PoliceCruiser");
            V->TrafficSpeed=Id==FString(TEXT("IslandBus"))?480.f:680.f;
            V->SetActorTickEnabled(true);
        }
    };
    Traffic(TEXT("PalmCab"),0,15000,-10100,0,1,4700);
    Traffic(TEXT("Brisa"),0,15000,-10100,0,2,5700);
    Traffic(TEXT("Cabana"),-15000,0,-10100,0,2,3300);
    Traffic(TEXT("Vespera"),-15000,0,-10100,0,0,5100);
    Traffic(TEXT("IslandBus"),-19200,19200,-16000,-10100,0,11000);
    Traffic(TEXT("Packhorse"),-19200,19200,-16000,-10100,2,12500);
    Traffic(TEXT("PoliceCruiser"),-15000,15000,-16000,-10100,1,2350);
    Traffic(TEXT("Pico"),-19200,19200,-10100,0,3,6800);
    UE_LOG(LogTemp,Display,TEXT("Palm Heat vehicle fleet spawned on the Miami street grid"));

    }
    else FPalmBeachFleet::SpawnBikes(World,Spawn);

    FPalmPoliceNear::ClipFleet(World,Spawn);

    int32 Total=0, OnPack=0, Count[4]={};
    for(TActorIterator<APalmVehicle> It(World);It;++It) { ++Total; ++Count[int32(It->Kind)]; if(It->PackRow) ++OnPack; }
    UE_LOG(LogTemp,Display,TEXT("PALM_FLEET_SUMMARY mode=%s switch=%s vehicles=%d cars=%d bikes=%d boats=%d helicopters=%d failed=%d on_pack_bodies=%d pack_rows=%d cabin_rows=%d"),
        bOldCars ? TEXT("old") : TEXT("pack"),PalmVehicleCabin::SwitchSource(),Total,Count[0],Count[1],Count[2],Count[3],Failed,OnPack,
        PalmVehicleCabin::NumPackRows(),PalmVehicleCabin::NumCabinRows());
    FPalmHullFit::FleetSpawned(World);
    FPalmPoliceNear::FleetSpawned(World);
}

bool APalmVehicle::ClearBoardApproach(const ACharacter* ApproachingHero) const
{
    if (!ApproachingHero || !GetWorld()) return false;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmEscapeBoard),false,ApproachingHero);
    Q.AddIgnoredActor(this);
    const FVector Door = GetActorLocation() + FVector(0.,0.,24.);
    return !GetWorld()->SweepTestByChannel(ApproachingHero->GetActorLocation(),Door,FQuat::Identity,ECC_Pawn,
        FCollisionShape::MakeSphere(8.f),Q);
}

APalmVehicle* APalmVehicle::FindNearest(const ACharacter* C,float MaxDistance)
{
    if (!C || !C->GetWorld()) return nullptr;
    APalmVehicle* Best=nullptr;
    float Nearest=MaxDistance;
    const auto* PlayerPC = Cast<APalmController>(C->GetController());
    const auto* Run = PlayerPC ? PlayerPC->GetCoastRun() : nullptr;
    const auto* Marked = Run && Run->State.Phase == FPalmCoastRun::EPhase::Switch ? Run->GetRide() : nullptr;
    for(TActorIterator<APalmVehicle> It(C->GetWorld());It;++It)
    {
        auto* V=*It;
        if(!IsValid(V)||V->IsHidden()||V->Driver||V->ModelId.IsEmpty()||FMath::Abs(V->Speed)>1250.f) continue;
        // (Hidden: a truck blown up by a grenade stays there unseen and is held to its wreck, picture by picture. Nobody gets into that.)
        if(V->Kind == EPalmVehicleKind::Helicopter && FPalmHeliPort::IsDead(*V)) continue;      // it will not fly again: no "Get in", and it must not hide a good car
        if(V->Kind == EPalmVehicleKind::Car && V->GetSpeedKmh() > BoardingMaxSpeedKmh) continue;
        const FVector Position=C->GetActorLocation();
        const FVector Local=V->GetActorTransform().InverseTransformPositionNoScale(Position);
        if(FMath::Abs(Local.Z)>400.f) continue;
        const FVector Extent=V->Hull->GetUnscaledBoxExtent();
        const float Dist=FVector2D(FMath::Max(FMath::Abs(Local.X)-Extent.X,0.),FMath::Max(FMath::Abs(Local.Y)-Extent.Y,0.)).Size();
        // The hand-off marker is advisory outside interaction range. Prefer
        // its door only when visible on foot, without reaching through a
        // wall or another car. BeginCarEntry still plans the walk and checks
        // the door, occupants and ground exactly as in free roam.
        if(V==Marked && Dist<MaxDistance && !V->IsBoarding() && !V->IsHidden() &&
            V->GetActorEnableCollision() && !V->IsInTraffic() && V->GetSpeedKmh()<=2.8f &&
            V->ClearBoardApproach(C)) return V;
        if(Dist<Nearest){Nearest=Dist;Best=V;}
    }
    return Best;
}

bool APalmVehicle::TryEnter(ACharacter* C)
{
    if(!IsValid(C)||Driver||!C->IsPlayerControlled()||FindNearest(C)!=this) return false;
    auto* PC=Cast<APlayerController>(C->GetController());
    if(!PC) return false;
    if(Kind==EPalmVehicleKind::Car) return !UPalmCrashFx::InAir(*this) && BeginCarEntry(C,PC);
    if(bPatrolUnit) if(auto* Hero=Cast<AGulfCharacter>(C)) Hero->ReportCrime(25.f);
    bPatrolUnit=false; bResponding=false;
    SetActorTickInterval(0);
    Driver=C;
    C->GetCharacterMovement()->StopMovementImmediately();
    C->GetCharacterMovement()->DisableMovement();
    C->SetActorEnableCollision(false);
    C->AttachToComponent(ModelRoot,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    SeatRider(C);
    C->SetActorHiddenInGame(true);
    Route.Reset();
    Steering=Throttle=0;
    bBrake=bDescend=false;
    ExitUnlockTime=GetWorld()->GetTimeSeconds()+.28f;
    SetActorTickEnabled(true);
    PC->Possess(this);
    ViewPitch=-11.f; ViewYaw=0.f;
    Boom->SetRelativeRotation(FRotator(ViewPitch,ViewYaw,0));
    if (!(Kind==EPalmVehicleKind::Helicopter && FPalmHeliPort::OnEnter(*this)))
    {
        if (!ActorHasTag(TEXT("PalmEV"))) PlayCue(Kind==EPalmVehicleKind::Helicopter?TEXT("heli_start"):TEXT("car_start"),.45f);
        SetEngine(true);
    }
    return true;
}

// While it still rolls it brakes to a stop first. A new touch on the throttle calls that off, and so do 5 s.
void APalmVehicle::ExitPressed()
{
    if (Pilot) Pilot->Change(*this,FPalmPilot::EState::Manual,TEXT("exit"));
    const bool bRolls = IsRoadVehicle() && (GetSpeedKmh() > BoardingMaxSpeedKmh || !FPalmRide::Hushed(*this) || UPalmCrashFx::InAir(*this));
    WantsOutUntil = bRolls ? GetWorld()->GetTimeSeconds() + 5. : -1.;
    if (!bRolls) TryExit();
}

bool APalmVehicle::TryExit()
{
    if(!Driver||GetWorld()->GetTimeSeconds()<ExitUnlockTime) return false;
    auto* PC=Cast<APlayerController>(Controller);
    if(!PC || IsBoarding()) return false;
    if (Pilot && Pilot->Active()) Pilot->Change(*this,FPalmPilot::EState::Manual,TEXT("exit"));
    if(Kind==EPalmVehicleKind::Car) return BeginCarExit(PC);
    ACharacter* C=Driver;
    FHitResult Floor;
    const FVector Origin=GetActorLocation();
    bool Aerial=Kind==EPalmVehicleKind::Helicopter && (!Surface(Origin,Floor) || Origin.Z-GroundOffset-Floor.ImpactPoint.Z>220.f);
    FVector ExitVelocity=GetActorForwardVector()*Speed+FVector(0,0,VerticalSpeed);
    if (Kind==EPalmVehicleKind::Helicopter) FPalmHeliPort::ExitMode(*this, Aerial, ExitVelocity);
    const auto* Capsule=C->GetCapsuleComponent();
    const float Half=Capsule->GetScaledCapsuleHalfHeight(), Radius=Capsule->GetScaledCapsuleRadius();
    const float Width=Dimensions.Y*.5f+Radius+24.f;
    const float Length=Dimensions.X*.5f+Radius+24.f;
    const FVector Right=GetActorRightVector(), Front=GetActorForwardVector();
    TArray<FVector> Options={Origin-Right*Width,Origin+Right*Width,Origin-Front*Length,Origin+Front*Length};
    if(Kind==EPalmVehicleKind::Boat && Origin.Y<-17600 && Origin.X>19800 && Origin.X<22900)
        Options.Insert(FVector(21400.f,FMath::Clamp(Origin.Y,-23300.,-17700.),Origin.Z),0);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(VehicleExit),false,this);
    Params.AddIgnoredActor(C);
    FVector Exit=FVector::ZeroVector;
    bool Found=false;
    for(FVector P:Options)
    {
        if(Aerial) P.Z=Origin.Z+10.f;
        else if(Surface(P,Floor)) P.Z=Floor.ImpactPoint.Z+Half+4.f;
        else if(Kind==EPalmVehicleKind::Boat) P.Z=-100.f+Half;
        else continue;
        if(!GetWorld()->OverlapBlockingTestByChannel(P,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(Radius,Half),Params))
        {Exit=P;Found=true;break;}
    }
    if(!Found) return false;
    C->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    C->SetActorLocationAndRotation(Exit,FRotator(0,GetActorRotation().Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
    if (Rider) { Rider->DestroyComponent(); Rider=nullptr; }
    C->SetActorHiddenInGame(false);
    C->SetActorEnableCollision(true);
    C->GetCharacterMovement()->SetMovementMode(Aerial?MOVE_Falling:MOVE_Walking);
    Driver=nullptr;
    PC->Possess(C);
    if(auto* Hero=Cast<AGulfCharacter>(C))
    {
        Hero->OnVehicleExit();
        if(Aerial) Hero->ArmParachute(ExitVelocity);
    }
    PC->SetControlRotation(FRotator(-9.f,GetActorRotation().Yaw,0));
    SetEngine(false); Speed=VerticalSpeed=0; Throttle=Steering=0;
    if(Kind==EPalmVehicleKind::Bike) { Road.ResetMotion(); ModelRoot->SetRelativeRotation(FRotator(0,0,StandLean)); }
    bBrake=bDescend=false;
    SetActorTickEnabled(Aerial);
    if (Kind==EPalmVehicleKind::Helicopter) FPalmHeliPort::OnExit(*this, Aerial);
    FPalmDriveCamPort::OnExit(*this);
    if(Kind==EPalmVehicleKind::Car) PlayCue(TEXT("car_door_close"));
    return true;
}

void APalmVehicle::GrenadePressed() { if (UPalmCarGrenade* N = UPalmCarGrenade::In(this)) N->Throw(*this); }

void APalmVehicle::SetupPlayerInputComponent(UInputComponent* In)
{
    Super::SetupPlayerInputComponent(In);
    In->BindAxis(TEXT("GulfForward"),this,&APalmVehicle::SetThrottle);
    In->BindAxis(TEXT("GulfRight"),this,&APalmVehicle::SetSteering);
    In->BindAxisKey(EKeys::MouseX,this,&APalmVehicle::LookHorizontal);
    In->BindAxisKey(EKeys::MouseY,this,&APalmVehicle::LookVertical);
    In->BindKey(EKeys::F,IE_Pressed,this,&APalmVehicle::ExitPressed);
    In->BindKey(EKeys::SpaceBar,IE_Pressed,this,&APalmVehicle::SetBrake);
    // Letting go counts in the pause as well: otherwise the hand brake is still on after it.
    In->BindKey(EKeys::SpaceBar,IE_Released,this,&APalmVehicle::ReleaseBrake).bExecuteWhenPaused=true;
    In->BindKey(EKeys::LeftControl,IE_Pressed,this,&APalmVehicle::SetDescend);
    In->BindKey(EKeys::LeftControl,IE_Released,this,&APalmVehicle::ReleaseDescend).bExecuteWhenPaused=true;
    In->BindKey(EKeys::H,IE_Pressed,this,&APalmVehicle::Horn);
    In->BindKey(EKeys::Home,IE_Pressed,this,&APalmVehicle::CenterView);
    if (UPalmCarGrenade::Asked()) In->BindKey(EKeys::G,IE_Pressed,this,&APalmVehicle::GrenadePressed);
    if (ActorHasTag(TEXT("PalmEV")))
    {
        In->BindKey(EKeys::Y,IE_Pressed,this,&APalmVehicle::TogglePilot);
        In->BindKey(EKeys::N,IE_Pressed,this,&APalmVehicle::NextPilotRoute);
    }
    FPalmHeliPort::BindInput(*this, In);
    FPalmDriveCamPort::BindInput(*this, In);
}

void APalmVehicle::LookHorizontal(float V)
{
    if (FPalmDriveCamPort::Look(*this, V, 0.f)) return;
    if(FMath::IsFinite(V) && FMath::Abs(V)<=75.f) ViewYaw=FMath::UnwindDegrees(ViewYaw+V*1.45f);
}
void APalmVehicle::LookVertical(float V)
{
    if (FPalmDriveCamPort::Look(*this, 0.f, V)) return;
    if(FMath::IsFinite(V) && FMath::Abs(V)<=75.f) ViewPitch=FMath::Clamp(ViewPitch-V,-60.f,12.f);
}
void APalmVehicle::CenterView(){if (FPalmDriveCamPort::Center(*this)) return; ViewYaw=0.f;ViewPitch=-11.f;}
void APalmVehicle::Horn(){if(Kind==EPalmVehicleKind::Car) PlayCue(TEXT("car_horn_short"));}
void APalmVehicle::PlayCue(const TCHAR* Name,float Volume)
{
    UPalmSound::Play(this,Name,GetActorLocation(),Volume);
}
void APalmVehicle::SetEngine(bool Active)
{
    if(IsRoadVehicle()) { if (Active) FPalmRide::Started(*this); UPalmCarSound::Run(*this,Active); return; }
    if(!Active){Engine->Stop();return;}
    const TCHAR* Sound=Kind==EPalmVehicleKind::Helicopter?TEXT("heli_rotor_loop"):ModelId==TEXT("JetSki")?TEXT("jetski_engine_loop"):TEXT("boat_engine_loop");
    Engine->SetSound(UPalmSound::Find(this,Sound)); Engine->SetVolumeMultiplier(.26f); Engine->Play();
}

bool APalmVehicle::Surface(const FVector& At,FHitResult& Hit) const
{
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmRoadHeight),false,this);
    if(Driver) Q.AddIgnoredActor(Driver);
    return GetWorld()->LineTraceSingleByObjectType(Hit,At+FVector(0,0,170),At-FVector(0,0,24000),
        FCollisionObjectQueryParams(ECC_WorldStatic),Q);
}

void APalmVehicle::DriveTraffic(float Dt)
{
    if (FPalmTrafficPort::Drive(*this, Dt)) return;
    if(Route.IsEmpty()) { Throttle=Steering=0.f; return; }
    FVector Delta=Route[NextStop]-GetActorLocation(); Delta.Z=0;
    const float TurnEntry = FMath::Clamp((Road.FrontAxle + Road.RearAxle) * 1.28f, 265.f, 620.f);
    if(Delta.SizeSquared2D()<FMath::Square(TurnEntry))
    {
        NextStop=(NextStop+1)%Route.Num();
        Delta=Route[NextStop]-GetActorLocation(); Delta.Z=0;
    }
    const FRotator Target(0,Delta.Rotation().Yaw,0);
    const float Turn=FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,Target.Yaw);
    Steering=FMath::Clamp(Turn/35.f,-1.f,1.f);

    FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmTraffic),false,this);
    FHitResult Obstacle;
    const FVector A=GetActorLocation()+GetActorForwardVector()*(Hull->GetUnscaledBoxExtent().X+12.f);
    const bool Blocked=GetWorld()->SweepSingleByChannel(Obstacle,A,A+GetActorForwardVector()*340.f,FQuat::Identity,
        ECC_Pawn,FCollisionShape::MakeSphere(32.f),Q);
    const float TargetSpeed=Blocked?0.f:TrafficSpeed*FMath::Lerp(1.f,.28f,FMath::Clamp(FMath::Abs(Turn)/85.f,0.f,1.f));
    SetTrafficSpeed(TargetSpeed);
}

void APalmVehicle::SetTrafficSpeed(float Desired)
{

    Throttle = FMath::Clamp((Desired - Speed) / 180.f, -1.f, 1.f);
    if (Desired <= 0.f && Speed < 8.f) Throttle = 0.f;
}

bool APalmVehicle::DrivePolice(float Dt)
{
    const bool Heli=Kind==EPalmVehicleKind::Helicopter;
    const FVector Position=GetActorLocation();
    PoliceUpdate-=Dt;
    if(PoliceUpdate<=0.f)
    {
        PoliceUpdate=.55f;
        APalmController* PC=Cast<APalmController>(GetWorld()->GetFirstPlayerController());
        AGulfCharacter* Hero=PC?PC->GetHero():nullptr;
        APawn* TargetPawn=PC?PC->GetPawn():nullptr;
        const bool Wanted=Hero && !Hero->IsDead() && Hero->GetWantedLevel()>=(Heli?3:2) && TargetPawn && TargetPawn!=this;
        if(Wanted)
        {
            FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmPoliceVisibility),false,this);
            Q.AddIgnoredActor(Hero); Q.AddIgnoredActor(TargetPawn);
            const FVector Target=TargetPawn->GetActorLocation();
            const bool Near=FVector::DistSquared(Position,Target)<FMath::Square(Heli?12400.f:6200.f);
            FHitResult Cover;
            if(Near&&(Heli||FPalmPoliceNear::Looks(*this,*Hero,Target))&&!GetWorld()->LineTraceSingleByChannel(Cover,Position+FVector(0,0,85),Target+FVector(0,0,32),ECC_Visibility,Q))
                Hero->WitnessedByPolice();
            const FVector Last=Hero->IsSearching()?Hero->GetLastKnownPosition():Target;
            PoliceTarget=Last;
            if(Heli)
            {
                PoliceTarget.X+=FMath::Cos(Clock*.24f)*1150.f;
                PoliceTarget.Y+=FMath::Sin(Clock*.24f)*1150.f;
                PoliceTarget.Z=FMath::Max(float(Last.Z)+1570.f,1810.f);
            }
            if(!bResponding && PalmWantedNow::On())
                UE_LOG(LogTemp,Display,TEXT("PALM_WANTEDNOW responding unit=%s id=%s siren=%d dist %.0f level %d frame %llu t=%.3f"),*GetName(),*ModelId,
                    Heli?0:1,FVector::Dist(Position,Target),Hero->GetWantedLevel(),(unsigned long long)GFrameCounter,GetWorld()->GetTimeSeconds());
            if(!bResponding) RoadWaypoint=FVector::ZeroVector;
            bResponding=true; SearchRemaining=4.f;
            SetActorTickInterval(0);
        }
        else if(bResponding)
        {
            SearchRemaining-=.55f;
            if(SearchRemaining<=0) { bResponding=false; RoadWaypoint=FVector::ZeroVector; }
        }
    }
    if(!bResponding && !Heli) return false;
    if(Heli && !bResponding)
    {
        const bool AbovePad=FVector::DistSquared2D(Position,HomeBase)<FMath::Square(240.f);
        PoliceTarget=HomeBase;
        if(!AbovePad) PoliceTarget.Z=FMath::Max(float(Position.Z),1550.f);
        else if(Position.Z<HomeBase.Z+8.f){SetActorTickInterval(.25f); Speed=0; return true;}
    }
    if(!Heli && bResponding && FPalmPoliceNear::On()) FPalmPoliceNear::Follow(*this);
    FVector Next=PoliceTarget;
    if(!Heli)
    {
        constexpr float Streets[]={-19200,-15000,0,15000,19200};
        constexpr float Avenues[]={-16000,-10100,0};
        auto Closest=[](float V,const auto& Values)
        {
            float Best=Values[0];
            for(float X:Values) if(FMath::Abs(X-V)<FMath::Abs(Best-V)) Best=X;
            return Best;
        };
        const float SrcX=Closest(Position.X,Streets),SrcY=Closest(Position.Y,Avenues);
        const float DstX=Closest(PoliceTarget.X,Streets),DstY=Closest(PoliceTarget.Y,Avenues);
        const bool OnAvenue=FMath::Abs(Position.Y-SrcY)<FMath::Abs(Position.X-SrcX);
        const bool GoalOnAvenue=FMath::Abs(PoliceTarget.Y-DstY)<FMath::Abs(PoliceTarget.X-DstX);
        const FVector Goal=GoalOnAvenue ? FVector(FMath::Clamp(PoliceTarget.X,-19200.,19200.),DstY,Position.Z):
            FVector(DstX,FMath::Clamp(PoliceTarget.Y,-16000.,0.),Position.Z);

        if((GoalOnAvenue && FMath::Abs(Position.Y-DstY)<340.) || (!GoalOnAvenue&&FMath::Abs(Position.X-DstX)<340.))
            RoadWaypoint=Goal;
        else if(RoadWaypoint.IsNearlyZero() || FVector::DistSquared2D(Position,RoadWaypoint)<FMath::Square(400.f))
        {
            const bool AtJunction=FMath::Abs(Position.X-SrcX)<420.&&FMath::Abs(Position.Y-SrcY)<420.;
            if(AtJunction) RoadWaypoint=GoalOnAvenue ? FVector(SrcX,DstY,Position.Z):FVector(DstX,SrcY,Position.Z);
            else RoadWaypoint=OnAvenue ? FVector(DstX,SrcY,Position.Z):FVector(SrcX,DstY,Position.Z);
            if(FVector::DistSquared2D(RoadWaypoint,Position)<FMath::Square(250.f)) RoadWaypoint=Goal;
        }
        Next=RoadWaypoint;
    }

    if(!Heli) FPalmPoliceNear::ClipNext(*this,Next);

    if(!Heli && FPalmPoliceNear::Swat(*this)) FPalmPoliceNear::SwatNext(*this,Next);
    const FVector Delta=Next-Position;
    if(Delta.SizeSquared2D()<FMath::Square(150.f))
    {
        if (Heli) Speed=FMath::FInterpConstantTo(Speed,0.f,Dt,1250.f);
        else SetTrafficSpeed(0.f);
        return true;
    }
    const float DesiredYaw=Delta.Rotation().Yaw;
    const float Turn=FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,DesiredYaw);
    Steering=FMath::Clamp(Turn/42.f,-1.f,1.f);
    if (Heli) SetActorRotation(FRotator(0,FMath::FixedTurn(GetActorRotation().Yaw,DesiredYaw,60.f*Dt),0));
    const float Top=Heli?1880.f:1540.f;
    float Desired=FMath::Min(Top,float(Delta.Size2D())*.82f)*FMath::Clamp(1.f-FMath::Abs(Turn)/110.f,.14f,1.f);
    if(!Heli && FPalmPoliceNear::On()) Desired=FPalmPoliceNear::Pursuit(*this,Next,Turn,Desired,Dt);
    if(!Heli && FPalmPoliceNear::Swat(*this)) Desired=FPalmPoliceNear::SwatPace(*this,Next,Turn,Desired);
    if (!Heli && FPalmPoliceNear::On()) FPalmPoliceNear::Round(*this,Desired);
    if (Heli) Speed=FMath::FInterpConstantTo(Speed,Desired,Dt,780.f);
    else SetTrafficSpeed(Desired);
    // Backwards, which the traffic never asks for: it would stand still with that wish.
    if (!Heli && Desired<-50.f && FPalmPoliceNear::MayBack()) Throttle=FMath::Clamp((Desired-Speed)/180.f,-1.f,1.f);
    return true;
}

void APalmVehicle::DriveRoad(float Dt)
{
    const FVector P = GetActorLocation();
    const FRotator Chassis = GetActorRotation();
    const FQuat Orientation = Chassis.Quaternion();
    const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
    const FVector Right(-Forward.Y, Forward.X, 0);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmWheelContact), false, this);
    if (Driver) Query.AddIgnoredActor(Driver);
    float Heights[2] = {}, SideHeights[2] = {};
    int32 AxleHits[2] = {}, SideHits[2] = {}, AxleWheels[2] = {};
    float TargetZ = 0.f, TrackWidth = 0.f, NormalGrade = 0.f, NormalCamber = 0.f;
    const bool bKnown = FPalmRide::KnowsGround(*this);
    for (FRoadWheel& Wheel : RoadWheels)
    {
        const int32 Axle = Wheel.Rest.X > 0. ? 0 : 1;
        ++AxleWheels[Axle];
        const FVector Hub = P + Road.Velocity * Dt + Orientation.RotateVector(Wheel.Rest - FVector(0,0,GroundOffset));

        const float Radius = FMath::Clamp(float(Wheel.Rest.Z), WheelRadius * .65f, WheelRadius * 1.4f);
        FHitResult Floor;
        bool bHit = bKnown;
        if (bKnown) { Floor.ImpactPoint = FVector(Hub.X, Hub.Y, Wheel.SupportPoint.Z); Floor.ImpactNormal = Wheel.SupportNormal; }
        else bHit = FPalmRide::Broad(*this, int32(&Wheel - RoadWheels.GetData()), Hub, Radius, Query, Floor, GetWorld()->LineTraceSingleByObjectType(Floor, Hub + FVector(0, 0, 32.f),
            Hub - FVector(0, 0, Radius + 42.f), FCollisionObjectQueryParams(ECC_WorldStatic), Query));
        float Offset = -15.f;
        Wheel.SupportNormal = FVector::ZeroVector;
        if (bHit && Floor.ImpactNormal.Z > .58f)
        {
            Wheel.SupportPoint = Floor.ImpactPoint;
            Wheel.SupportNormal = Floor.ImpactNormal;
            Offset = Floor.ImpactPoint.Z + Radius - Hub.Z;
            const float Level = Floor.ImpactPoint.Z;
            ++AxleHits[Axle];
            Heights[Axle] += Level;
            TargetZ += P.Z + Offset;
            NormalGrade -= FVector::DotProduct(Floor.ImpactNormal, Forward) / Floor.ImpactNormal.Z;
            NormalCamber -= FVector::DotProduct(Floor.ImpactNormal, Right) / Floor.ImpactNormal.Z;
            const int32 Side = Wheel.Rest.Y < 0. ? 0 : 1;
            ++SideHits[Side];
            SideHeights[Side] += Level;
            TrackWidth = FMath::Max(TrackWidth, float(FMath::Abs(Wheel.Rest.Y) * 2.));
        }
        Wheel.SuspensionOffset = FMath::FInterpTo(Wheel.SuspensionOffset, FMath::Clamp(Offset, -15.f, 15.f), Dt, 20.f);
    }
    const int32 WheelsDown = AxleHits[0] + AxleHits[1];

    const float Wheelbase = GeometricWheelbase;
    const float Grade = AxleHits[0] && AxleHits[1]
        ? FMath::Clamp((Heights[0]/AxleHits[0] - Heights[1]/AxleHits[1]) / Wheelbase, -.7f, .7f)
        : FMath::Clamp(NormalGrade / FMath::Max(1, WheelsDown), -.7f, .7f);
    const float Camber = SideHits[0] && SideHits[1] && TrackWidth > 1.f
        ? (SideHeights[1]/SideHits[1] - SideHeights[0]/SideHits[0]) / TrackWidth
        : NormalCamber / FMath::Max(1, WheelsDown);
    const float FrontContact = float(AxleHits[0]) / FMath::Max(1, AxleWheels[0]);
    const float RearContact = float(AxleHits[1]) / FMath::Max(1, AxleWheels[1]);
    float ToePull = 0.f;
    for (const FRoadWheel& Wheel : RoadWheels)
        if (Wheel.Rest.X > 0.) ToePull += FMath::Sign(Wheel.Rest.Y) * Wheel.Damage;
    const float DamagePull = ToePull * .115f * FMath::Clamp(float(Road.Velocity.Size2D()) / 400.f, 0.f, 1.f);
    const float Along = FVector::DotProduct(Road.Velocity, Forward);
    const float Pedal = FPalmRide::Foot(*this, WantsOutUntil < 0. ? Throttle : FMath::Abs(Along) > 60.f ? -FMath::Sign(Along) : 0.f, Along, Dt);
    Road.bHeld = FPalmRide::Catches(*this);
    const bool bHolds = GBoardHold != 0 && (bBrake || IsBoarding() || (!Driver && Route.IsEmpty() && !bPatrolUnit)) && Road.Velocity.SizeSquared2D() < FMath::Square(HoldsUnder);
    const float Downhill = bHolds ? 0.f : Grade;

    if (FPalmBeachCar::Street(GetWorld()))
    {
        FPalmBeachCar::Wheels(*this, Dt);
        const FVector CsPushed = FPalmBeachCar::Park(*this, Dt, Forward, RearContact);
        Road.Step(Dt, Forward, Right, Pedal, FMath::Clamp(Steering + DamagePull, -1.f, 1.f), bBrake, FrontContact, RearContact, Downhill);
        if (!CsPushed.IsZero() && Road.Velocity.IsZero()) Road.Velocity = CsPushed;
    }
    else

    Road.Step(Dt, Forward, Right, Pedal, FMath::Clamp(Steering + DamagePull, -1.f, 1.f), bBrake, FrontContact, RearContact, Downhill);

    if (Road.Crash.bActive || !Road.Crash.Given.IsZero())
        FPalmBeachCrash::Tend(FPalmBeachCrash::FCar{this, Hull, &Road, Driver, ModelId, Dimensions, Kind == EPalmVehicleKind::Car});

    const float SurfaceSpeedZ = FVector::DotProduct(Road.Velocity, Forward) * Grade + FVector::DotProduct(Road.Velocity, Right) * Camber;
    const float SpringAccel = WheelsDown ? (TargetZ / WheelsDown - P.Z) * 130.f + (SurfaceSpeedZ - VerticalSpeed) * 18.f : -980.f;
    VerticalSpeed += FMath::Clamp(SpringAccel, -980.f, 4200.f) * Dt;
    FVector Step = (Road.Velocity + FVector(0, 0, VerticalSpeed)) * Dt;

    if (FPalmBeachFleet::OwnEdge(GetWorld()) ? FPalmBeachFleet::IsWater(*this, P, Step) : IsWater(P + Step))

    {
        Step.X = Step.Y = 0.;
        Road.ResetMotion();
    }
    if (!Road.bPalmettoPrototype)
    {
        Road.BodyPitch = FMath::Clamp(Road.LongAcceleration * .0034f, -4.f, 4.f);
        // A bike leans into the turn as far as it must not to fall over, the body of a car a little out of it.
        Road.BodyRoll = Kind == EPalmVehicleKind::Bike ? FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(Road.LateralAcceleration / 980.f)), -40.f, 40.f)
            : FMath::Clamp(Road.LateralAcceleration * -.0065f, -26.f, 26.f);     // a blow from the side is far more than any turn
    }
    const float Yaw = GetActorRotation().Yaw + FMath::RadiansToDegrees(Road.YawRate * Dt);
    const float Follow = WheelsDown ? 1.f - FMath::Exp(-Dt * 14.f) : 0.f;
    const float Pitch = FMath::Lerp(Chassis.Pitch, FMath::RadiansToDegrees(FMath::Atan(Grade)), Follow);
    const float Roll = FMath::Lerp(Chassis.Roll, -FMath::RadiansToDegrees(FMath::Atan(Camber)), Follow);

    if (FPalmBeachProps::On(GetWorld()))
    {
        const FVector FuLost = FPalmBeachProps::ClearLying(this, Hull.Get(), P, Step, FRotator(Pitch, Yaw, Roll).Quaternion(), Road.Velocity, Road.MassKg);
        if (!FuLost.IsZero())
        {
            Road.Velocity += FuLost;
            Road.ApplyChassisImpulse(FuLost, Forward, Right);
        }
    }

    FHitResult Hit;
    SetActorLocationAndRotation(P + Step, FRotator(Pitch, Yaw, Roll), true, &Hit);

    for (int32 FuInside = 0; FuInside < 4 && Hit.bBlockingHit && Hit.bStartPenetrating && FPalmBeachProps::On(GetWorld()); ++FuInside)
    {
        FVector FuLost;
        if (!FPalmBeachProps::GiveWayInside(Hit, Road.Velocity, this, Road.MassKg, FuLost)) break;
        Road.Velocity += FuLost;
        Road.ApplyChassisImpulse(FuLost, Forward, Right);
        Hit = FHitResult();
        AddActorWorldOffset(Step, true, &Hit);
    }

    // Before the pockets' rule: it can move the car clear of a standing tank, and nothing after it would know.
    if (Hit.bBlockingHit) FPalmBeachCar::Tank(*this, Hit);

    FVector PkOut = FVector::ZeroVector;
    const bool bPkOn = FPalmBeachPockets::On(GetWorld());
    const bool bPkInside = bPkOn && Hit.bBlockingHit && Hit.bStartPenetrating && !Road.Crash.bActive
        && FPalmBeachPockets::MoveOut(*this, Hull.Get(), Hit, Dt, Driver != nullptr, PkOut);
    if (bPkInside && !PkOut.IsZero())
    {
        Hit = FHitResult();
        AddActorWorldOffset(Step, true, &Hit);
    }

    float Unused = Dt;

    for (int32 Breaks = 0; Breaks < 3 && Hit.bBlockingHit && (Hit.ImpactNormal.Z <= .55f || FPalmWorldDamage::IsLooseProp(Hit)); ++Breaks)
    {
        FVector N = Hit.ImpactNormal.GetSafeNormal2D();
        if (N.IsNearlyZero() && FPalmWorldDamage::IsLooseProp(Hit)) N = -Road.Velocity.GetSafeNormal2D();
        const float Closing = -FVector::DotProduct(Road.Velocity, N);
        if (Closing <= 0.f || !FPalmWorldDamage::TryBreak(Hit, Road.Velocity, Closing, this)) break;

        if (FPalmBeachProps::On(GetWorld())) ReportImpact(Hit, nullptr, FPalmBeachProps::DentShare(this, Road.MassKg, .22f));
        else

        ReportImpact(Hit, nullptr, .22f);
        const FVector YieldImpulse = N * FMath::Min(Closing * .16f, 130.f);
        Road.Velocity += YieldImpulse;
        Road.ApplyChassisImpulse(YieldImpulse, Forward, Right);

        if (FPalmBeachProps::On(GetWorld()))
        {
            const FVector FuBack = FPalmBeachProps::PaceByWeight(this, N, Closing, YieldImpulse, Road.MassKg);
            if (!FuBack.IsZero())
            {
                Road.Velocity += FuBack;
                Road.ApplyChassisImpulse(FuBack, Forward, Right);
            }
        }

        Unused *= 1.f - Hit.Time;
        Hit = FHitResult();
        AddActorWorldOffset((Road.Velocity + FVector(0, 0, VerticalSpeed)) * Unused, true, &Hit);
    }

    for (int32 People = 0; People < 3 && Hit.bBlockingHit && Hit.ImpactNormal.Z <= .55f; ++People)
    {
        ACharacter* Person = Cast<ACharacter>(Hit.GetActor());
        const FVector N = Hit.ImpactNormal.GetSafeNormal2D();
        const float Closing = -FVector::DotProduct(Road.Velocity, N);
        if (!Person || Closing < (Driver ? 1.f : TouchOnly)) break;
        const FVector Before = Road.Velocity;
        Knock(*Person, Hit, N, Closing);
        Road.ApplyChassisImpulse((Road.Velocity - Before) * 4.f, Forward, Right);
        Unused *= 1.f - Hit.Time;
        Hit = FHitResult();
        AddActorWorldOffset((Road.Velocity + FVector(0, 0, VerticalSpeed)) * Unused, true, &Hit);
    }

    if (Hit.bBlockingHit && Hit.ImpactNormal.Z > .55f) UPalmMapBeachPalms::WallForCar(*this, Hit, FVector(0., 0., VerticalSpeed * Unused));

    if (Hit.bBlockingHit && FPalmBeachCar::Street(GetWorld())) FPalmBeachCar::Met(*this, Hit);

    if (Hit.bBlockingHit)
    {
        if (Hit.ImpactNormal.Z > .55f && !FPalmWorldDamage::IsLooseProp(Hit))
        {
            const float GroundVz = -FVector::DotProduct(Road.Velocity, Hit.ImpactNormal) / Hit.ImpactNormal.Z;
            VerticalSpeed = FMath::Max(GroundVz, VerticalSpeed);

            const FVector AlongGround = FVector::VectorPlaneProject(Step * ((Unused / Dt) * (1.f - Hit.Time)), Hit.ImpactNormal);
            FHitResult OnTheWay;
            AddActorWorldOffset(AlongGround, true, &OnTheWay);
            if (OnTheWay.bBlockingHit) FPalmBeachCar::Tank(*this, OnTheWay);
        }
        else

        if (FPalmBeachCrash::On(GetWorld()) && [&]() -> bool
            {
                APalmVehicle* Struck = Cast<APalmVehicle>(Hit.GetActor());
                if (Cast<ACharacter>(Hit.GetActor()) || (Struck && (!Struck->IsRoadVehicle() || Struck->IsBoarding()))) return false;
                const FPalmBeachCrash::FCar Mine{this, Hull, &Road, Driver, ModelId, Dimensions, Kind == EPalmVehicleKind::Car};
                FPalmBeachCrash::FCar Theirs;
                if (Struck) Theirs = FPalmBeachCrash::FCar{Struck, Struck->Hull, &Struck->Road, Struck->Driver, Struck->ModelId, Struck->Dimensions, Struck->Kind == EPalmVehicleKind::Car};
                const FPalmBeachCrash::EAnswer Answer = FPalmBeachCrash::Meet(Mine, Struck ? &Theirs : nullptr, Hit);
                if (Answer == FPalmBeachCrash::EAnswer::Base) return false;
                if (Answer == FPalmBeachCrash::EAnswer::Theirs) return true;
                if (Answer == FPalmBeachCrash::EAnswer::First || Answer == FPalmBeachCrash::EAnswer::Next) ReportImpact(Hit, Struck);
                const FVector MineBefore = Road.Velocity, TheirsBefore = Struck ? Struck->Road.Velocity : FVector::ZeroVector;
                FPalmBeachCrash::Take(Mine, Struck ? &Theirs : nullptr, Hit, (1.f - Hit.Time) * Unused, VerticalSpeed);
                Road.ApplyChassisImpulse(Road.Velocity - MineBefore, Forward, Right);
                if (Struck)
                {
                    Struck->Road.ApplyChassisImpulse(Struck->Road.Velocity - TheirsBefore, Struck->GetActorForwardVector(), Struck->GetActorRightVector());
                    Struck->SetActorTickEnabled(true);
                }
                return true;
            }()) {}
        else

        {
            const float ImpactSpeed = -FVector::DotProduct(Road.Velocity, Hit.ImpactNormal.GetSafeNormal2D());
            auto* Other = Cast<APalmVehicle>(Hit.GetActor());
            const bool bPedestrian = Cast<ACharacter>(Hit.GetActor()) != nullptr;

            if (Road.bPalmettoPrototype && !Other && !bPedestrian && ImpactSpeed > 140.f && Hit.GetComponent())
            {
                const FVector Normal = Hit.ImpactNormal.GetSafeNormal2D();
                const float FaceAlignment = FMath::Abs(float(FVector::DotProduct(Normal,Forward)));
                const float SideAlignment = FMath::Abs(float(FVector::DotProduct(Normal,Right)));
                if (FMath::Max(FaceAlignment,SideAlignment) > .9995f)
                {
                    const FVector Tangent(-Normal.Y,Normal.X,0.);
                    const FVector Width = Hull->GetScaledBoxExtent();
                    const double Span = FaceAlignment > SideAlignment ? Width.Y : Width.X;
                    const FVector Centred = Hit.ImpactPoint - Tangent * FVector::DotProduct(Hit.ImpactPoint - GetActorLocation(), Tangent);
                    auto IsSupported = [&](float Side)
                    {
                        const FVector Test = Centred + Tangent * (Side * Span * .86);
                        FHitResult Patch;
                        return Hit.GetComponent()->LineTraceComponent(Patch, Test + Normal * 12.f, Test - Normal * 14.f, Query) &&
                            FVector::DotProduct(Patch.ImpactNormal,Hit.ImpactNormal) > .995 &&
                            FMath::Abs(FVector::DotProduct(Patch.ImpactPoint-Hit.ImpactPoint,Normal)) < 3.;
                    };
                    if (IsSupported(-1.f) && IsSupported(1.f)) Hit.ImpactPoint = Centred;
                }
            }
            const FVector ContactOffset = Hit.ImpactPoint - GetActorLocation();
            if (!bPedestrian) ReportImpact(Hit, Other);
            const FVector VelocityAtContact = Road.Velocity;
            if (Other && Other->IsRoadVehicle() && !Other->IsBoarding())
            {
                const FVector OtherBefore = Other->Road.Velocity;
                Road.ResolveVehicleImpact(Other->Road, Hit.ImpactNormal, ContactOffset, Hit.ImpactPoint - Other->GetActorLocation());
                Other->Road.ApplyChassisImpulse(Other->Road.Velocity - OtherBefore, Other->GetActorForwardVector(), Other->GetActorRightVector());
                Other->SetActorTickEnabled(true);
            }
            else Road.ResolveImpact(Hit.ImpactNormal, ContactOffset);
            Road.ApplyChassisImpulse(Road.Velocity - VelocityAtContact, Forward, Right);

            const FVector Slide = FVector::VectorPlaneProject(Road.Velocity, Hit.ImpactNormal) * ((1.f - Hit.Time) * Unused);
            AddActorWorldOffset(Slide, true);
        }
    }

    if (bPkOn)
        FPalmBeachPockets::End(*this, Hull.Get(), Hit, P, PkOut, Dt, bPkInside, Step.Z < -.05, WheelsDown ? float(P.Z - TargetZ / WheelsDown) : 1000.f,
            Driver != nullptr, Road.Velocity, PkHeld);

    Speed = FVector::DotProduct(Road.Velocity, GetActorForwardVector());
    FPalmRide::Step(*this, Dt);
}

void APalmVehicle::Knock(ACharacter& Person, const FHitResult& Hit, const FVector& Normal, float Closing)
{
    // For a moment the two pass through each other: he would shiver against the box of the car, and the car would stop dead at him.
    Hull->IgnoreActorWhenMoving(&Person, true);
    Person.GetCapsuleComponent()->IgnoreActorWhenMoving(this, true);
    FTimerHandle Later;
    GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateUObject(this, &APalmVehicle::MeetAgain, TWeakObjectPtr<ACharacter>(&Person)), 1.f, false);

    APalmPed* Ped = Cast<APalmPed>(&Person);
    const FVector There = Person.GetActorLocation();
    const FVector Across = GetActorRightVector().GetSafeNormal2D();
    const FVector Side = Across * (FVector::DotProduct(There - GetActorLocation(), Across) < 0. ? -1. : 1.);
    float Damage = 0.f;
    if (Closing >= HurtFrom)
    {
        const FVector2f Least(HurtFrom, FellsAt), Harm = Ped ? FVector2f(25.f, 110.f) : FVector2f(12.f, 60.f);
        Damage = FMath::GetMappedRangeValueClamped(Least, Harm, Closing);
        UGameplayStatics::ApplyDamage(&Person, Damage, Controller, this, nullptr);
        UPalmSound::Play(this, TEXT("body_fall"), Hit.ImpactPoint, .8f);
        if (auto* Feedback = GetWorld()->GetSubsystem<UPalmImpactFeedback>()) Feedback->CarImpact(Hit.ImpactPoint, Normal, Closing * .5f, 0.f, false, Controller);
    }
    UCharacterMovementComponent* Legs = Person.GetCharacterMovement();
    const bool bDown = Legs->MovementMode == MOVE_None;
    if (!bDown)
    {
        const FVector Push = -Normal * FMath::Min(Closing, 900.f) + Side * 240.f;
        if (Damage > 0.f) Person.LaunchCharacter(Push + FVector(0, 0, 150.f), true, true);
        else if (!PalmStagger::Hit(&Person, There - FVector(0., 0., 45.) - Side * 18., (Side - Normal * .6f).GetSafeNormal2D() * (70.f + Closing * .2f), this, EPalmHurt::Car)) Legs->Velocity = Push;      // touched, not hurt: he steps out of its way
        if (Ped) Ped->Alarm(There - Side * 200.f);
    }
    const float Kmh = GetSpeedKmh();
    Road.Velocity += Normal * (Closing * PersonKg / (Road.MassKg + PersonKg));
    if (Damage > 0.f)
        UE_LOG(LogTemp, Display, TEXT("PALM_KNOCK person=%s car=%s player_drives=%d kmh=%.0f into_kmh=%.0f damage=%.0f down=%d kept=%.2f"), *Person.GetName(), *ModelId,
            Driver ? 1 : 0, Kmh, Closing * .036f, Damage, bDown ? 1 : 0, GetSpeedKmh() / FMath::Max(Kmh, 1.f));
}

void APalmVehicle::MeetAgain(TWeakObjectPtr<ACharacter> Who)
{
    ACharacter* Person = Who.Get();
    if (!Person) return;
    UCapsuleComponent* Capsule = Person->GetCapsuleComponent();
    const FVector Apart = GetActorTransform().InverseTransformPositionNoScale(Person->GetActorLocation()).GetAbs();
    const FVector Room = Hull->GetUnscaledBoxExtent() + FVector(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
    if (Person != Driver && Apart.X < Room.X && Apart.Y < Room.Y && Apart.Z < Room.Z)
    {
        FTimerHandle Later;
        GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateUObject(this, &APalmVehicle::MeetAgain, Who), .25f, false);
        return;
    }
    Hull->IgnoreActorWhenMoving(Person, false);
    Capsule->IgnoreActorWhenMoving(this, false);
}

void APalmVehicle::Drive(float Dt)
{
    if (IsRoadVehicle())
    {
        if (!Driver && (!bPatrolUnit || !DrivePolice(Dt))) DriveTraffic(Dt);
        DriveRoad(Dt);
        return;
    }
    if (Kind == EPalmVehicleKind::Helicopter && FPalmHeliPort::Drive(*this, Dt)) return;
    const bool Heli=Kind==EPalmVehicleKind::Helicopter, Boat=Kind==EPalmVehicleKind::Boat;
    if(Driver)
    {
        const float Max=Heli?2550.f:2050.f;
        const float Target=Throttle>=0?Throttle*Max:Throttle*(Heli?1100.f:520.f);
        const bool HardBrake=!Heli&&bBrake;
        const float Motor=Heli?495.f:365.f;
        const float Accel=HardBrake?1950.f:(Throttle*Speed<0?1350.f:(FMath::IsNearlyZero(Throttle)?(Heli?590.f:Boat?185.f:260.f):Motor));
        Speed=FMath::FInterpConstantTo(Speed,HardBrake?0.f:Target,Dt,Accel);
        const float Grip=Heli?1.f:FMath::Clamp(FMath::Abs(Speed)/260.f,0.f,1.f);
        const float Direction=(!Heli&&Speed<0)?-1.f:1.f;
        const float Rate=Heli?70.f:53.f;
        AddActorWorldRotation(FRotator(0,Steering*Grip*Direction*Rate*Dt,0));
    }
    else if (!bPatrolUnit || !DrivePolice(Dt)) DriveTraffic(Dt);
    FVector P=GetActorLocation();
    FVector Next=P+GetActorForwardVector()*Speed*Dt;
    Next.X=FMath::Clamp(Next.X,-51900.,51900.); Next.Y=FMath::Clamp(Next.Y,-46900.,61900.);

    if(FPalmBeachFleet::OwnEdge(GetWorld())) Next=FPalmBeachFleet::Limit(GetWorld(),P+GetActorForwardVector()*Speed*Dt);

    FHitResult Ground;
    if(Heli)
    {
        const float Desired=Driver?(int32(bBrake)-int32(bDescend))*660.f:
            bPatrolUnit ? FMath::Clamp(static_cast<float>((PoliceTarget.Z-P.Z)*.7),-480.f,500.f) : -175.f;
        VerticalSpeed=FMath::FInterpConstantTo(VerticalSpeed,Desired,Dt,530.f);
        const float MinBase=Surface(P,Ground)?Ground.ImpactPoint.Z:-100.f;
        Next.Z=FMath::Clamp(P.Z+VerticalSpeed*Dt,double(MinBase+GroundOffset),12000.);
        if(!Driver && !bPatrolUnit && Next.Z<=MinBase+GroundOffset+1.f) SetActorTickEnabled(false);
    }
    else if(Boat)
    {
        if(!IsWater(Next)){Next=P;Speed=0;}
        Next.Z=-100.f+GroundOffset;
    }
    FHitResult Hit;
    SetActorLocation(Next,true,&Hit);
    if(Hit.bBlockingHit)
    {
        const float Impact=FMath::Abs(Speed);
        if(Driver&&Hit.GetActor()&&Cast<ACharacter>(Hit.GetActor())&&Impact>560.f)
            UGameplayStatics::ApplyDamage(Hit.GetActor(),FMath::Clamp(Impact*.026f,10.f,78.f),Controller,this,nullptr);
        if(Hit.ImpactNormal.Z<.55f) Speed=0;
    }
}

void APalmVehicle::Animate(float Dt)
{
    if (Kind == EPalmVehicleKind::Helicopter && FPalmHeliPort::Animate(*this, Dt)) return;
    const bool bSprung = FPalmRide::On(*this);
    WheelAngle=FMath::UnwindDegrees(WheelAngle+FMath::RadiansToDegrees(Speed*Dt/WheelRadius));
    RotorAngle=FMath::UnwindDegrees(RotorAngle+Dt*990.f);
    for(int32 I=0;I<Parts.Num() && !bSprung;++I)
    {
        const FString Name=PartNames[I].ToString();
        FRotator Rotation(-WheelAngle,Name.StartsWith(TEXT("Wheel_F"))?FMath::RadiansToDegrees(Road.SteerAngle):0.f,0);
        if(Name==TEXT("MainRotor")) Rotation=FRotator(0,RotorAngle,0);
        else if(Name==TEXT("TailRotor")) Rotation=FRotator(RotorAngle*2.2f,0,0);
        Parts[I]->SetRelativeRotation(Rotation.Quaternion()*FRotator(0,180,0).Quaternion());
    }
    const float Forward=FMath::Clamp(Speed/1450.f,-1.f,1.f);
    const float Roll=Kind==EPalmVehicleKind::Bike&&!Driver?StandLean:IsRoadVehicle()?Road.BodyRoll:Kind==EPalmVehicleKind::Boat?-Steering*Forward*8.f:
        Kind==EPalmVehicleKind::Helicopter?-Steering*8.f:0.f;
    const float Pitch=IsRoadVehicle()?Road.BodyPitch:Kind==EPalmVehicleKind::Boat?Forward*4.f+FMath::Sin(Clock*1.7f)*.5f:
        Kind==EPalmVehicleKind::Helicopter?-Forward*8.f:0.f;
    const FRotator BodyAttitude(Pitch, 0, Roll);
    UPalmCarWreck::Before(*this);
    if (!bSprung) FPalmRide::Off(*this);        // after the wreck has put back what it took the body for
    if (bSprung) FPalmRide::Body(*this, Dt);
    else ModelRoot->SetRelativeRotation(Road.bPalmettoPrototype ? BodyAttitude :
        FMath::RInterpTo(ModelRoot->GetRelativeRotation(), BodyAttitude, Dt, 5.f));
    UPalmCarWreck::After(*this, Dt);
    if (bSprung) FPalmRide::Wheels(*this);
    FTransform Frame = ModelRoot->GetComponentTransform();
    if (Kind == EPalmVehicleKind::Bike)
    {
        FRotator Upright = ModelRoot->GetRelativeRotation();
        Upright.Roll = 0.;                      // the wheels of a bike lean with it, the body of a car rolls above its wheels
        Frame.SetRotation(GetActorQuat() * Upright.Quaternion());
    }
    for (const FRoadWheel& Wheel : RoadWheels)
    {
        if (bSprung) break;
        const FVector Hub = GetActorTransform().TransformPosition(Wheel.Rest - FVector(0,0,GroundOffset));
        FVector WorldHub = Hub + GetActorUpVector() * Wheel.SuspensionOffset;
        if (Wheel.SupportNormal.Z > .58f)
        {

            const float Radius = FMath::Clamp(float(Wheel.Rest.Z), WheelRadius * .65f, WheelRadius * 1.4f);
            const float Distance = FVector::DotProduct(Hub - Wheel.SupportPoint, Wheel.SupportNormal);
            const float Travel = FMath::Clamp((Radius - Distance) / float(Wheel.SupportNormal.Z), -22.f, 22.f);
            WorldHub = Hub + FVector(0, 0, Travel);
        }
        const float Side = FMath::Sign(Wheel.Rest.Y);
        const FVector Misalignment(0, -Side * Wheel.Damage * 5.f, -Wheel.Damage * 4.f);
        Parts[Wheel.Part]->SetRelativeLocation(Frame.InverseTransformPosition(WorldHub) + Misalignment);
        if (Wheel.Damage > 0.f)
        {
            const FQuat Bent = FRotator(0, Side * Wheel.Damage * 4.f, Side * Wheel.Damage * 10.f).Quaternion();
            Parts[Wheel.Part]->SetRelativeRotation(Bent * Parts[Wheel.Part]->GetRelativeRotation().Quaternion());
        }
    }
    const bool bElectric=ActorHasTag(TEXT("PalmEV"));
    if (bElectric || ActorHasTag(TEXT("Calima")))
    {
        const bool bSlowing=bBrake || (Speed>120.f && Throttle<-.1f);
        // Short-ratio electric steering: the rim and both wrists share a
        // bounded angle while tyre, brake and chassis dynamics stay intact.
        const float Rack=bElectric ? .37f*FMath::Tanh(Road.SteerAngle/.37f) : Road.SteerAngle;
        PalmCalima::Drive(Body,Parts,Extras,Rack,bSlowing,Driver!=nullptr,bElectric);
        if (bElectric && Extras.Num()==7)
        {
            auto* const Link=Extras[5].Get();
            auto* const Blade=Extras[6].Get();
            // This is a visual animation. Do not change grip, braking or the
            // collision shape. Use forward road speed instead of wheelspin.
            const float Portion=FMath::SmoothStep(1000.f,2000.f,float(Speed));
            const float Was=Link->GetRelativeRotation().Pitch;
            const float Lift=FMath::FInterpConstantTo(Was,39.f*Portion,Dt,47.f);
            if (!FMath::IsNearlyEqual(Lift,Was,.0001f))
            {
                Link->SetRelativeRotation(FRotator(Lift,180.,0.));
                Blade->SetRelativeRotation(FRotator(-.745*Lift,0.,0.));
            }
            if (GElectricBladeTrace && Driver)
            {
                const FTransform Local=Blade->GetComponentTransform().GetRelativeTransform(ModelRoot->GetComponentTransform());
                UE_LOG(LogTemp,Display,TEXT("PALM_AERO model=%s kmh=%.2f arm=%.4f pitch=%.4f x=%.3f z=%.3f dt=%.5f"),
                    *ModelId,Speed*.036f,Link->GetRelativeRotation().Pitch,Local.Rotator().Pitch,Local.GetLocation().X,Local.GetLocation().Z,Dt);
            }
        }
        if (Rider && Driver && !IsBoarding() && FPalmDriverFit::On())
            FPalmDriverFit::Steer(*Rider,GetBodyKey(),Rack*3.2f);
    }
    if(Driver)
    {
        // Getting in again while the view still leaves this car does not make it the view target a second time.
        if (!Boom->IsComponentTickEnabled()) Boom->SetComponentTickEnabled(true);
        Boom->SetRelativeRotation(FRotator(ViewPitch,ViewYaw,0));
        if (!Engine->IsPlaying() && Engine->Sound) Engine->Play();
        Engine->SetPitchMultiplier(.76f+FMath::Clamp(FMath::Abs(Speed)/2150.f,0.f,1.f)*.69f+FMath::Abs(Throttle)*.12f);
    }
}

void APalmVehicle::Tick(float Dt)
{
    // Out of the picture or far off he goes in longer steps, and not in every frame. His time comes with his next turn.
    const PalmTurns::EStep Turn = PalmTurns::Take(*this, float(Dimensions.X) * .6f,
        Driver || IsBoarding() || bResponding || !IsRoadVehicle() || Road.Crash.bActive || !Road.Crash.Given.IsZero(), Dt);
    if (Turn == PalmTurns::EStep::Wait) return;
    const PalmTurns::FWork Work;
    Super::Tick(Dt);
    FPalmDriveCamPort::Tick(*this, Dt);
    if (CabinPanel && (!Driver || IsBoarding() || !IsPlayerControlled())) ResetConsole();
    if (IsBoarding() && FPalmRide::Calm(*this, Dt))
    {
        UPalmCarWreck::Before(*this);
        FPalmRide::Body(*this, Dt);
        UPalmCarWreck::After(*this, Dt);
        FPalmRide::Wheels(*this);
    }
    if (IsBoarding()) UPalmCrashFx::LayNow(*this);          // he goes by the car as one sees it, and a crash has moved that on into its dent
    if (IsBoarding() && Pilot)
    {
        Pilot->Change(*this,FPalmPilot::EState::Manual,TEXT("boarding"));
        Pilot->Display.Next=-1.;
        Pilot->Draw(*this);
        Pilot.Reset();
    }
    if (AdvanceBoarding(Dt)) return;
    // Borrow the stick for this one integration interval only. The next tick
    // must see the human inputs even when an input axis did not fire.
    const float PlayerGas=Throttle,PlayerSteer=Steering;
    const bool PlayerBrake=bBrake;
    if (!Pilot && Driver && ActorHasTag(TEXT("PalmEV")) && IsPlayerControlled()) Pilot=MakeShared<FPalmPilot>();
    if (Pilot)
    {
        Pilot->Tick(*this,Dt);
        Pilot->Draw(*this);
        if (!Driver) Pilot.Reset();
    }
    const bool bAssisted=Pilot && Pilot->Active();
    Clock+=Dt;

    // Equal steps: a frame a hair longer than 1/30 s must not cost a third step that moves the car by a few microseconds.
    const float Total=FMath::Min(Dt,.20f);
    const int32 Steps=Total<=UE_SMALL_NUMBER ? 0 : FMath::Max(1,Turn==PalmTurns::EStep::Coarse ? FMath::CeilToInt(Total/PalmTurns::LongStep) : FMath::CeilToInt(Total*60.f-.1f));
    for(int32 I=0;I<Steps;++I) Drive(Total/Steps);
    Animate(Dt);
    if (FPalmPoliceNear::On()) FPalmPoliceNear::Lights(*this);
    if (WantsOutUntil >= 0.)
    {
        const bool bStands = GetSpeedKmh() <= BoardingMaxSpeedKmh && FPalmRide::Hushed(*this) && !UPalmCrashFx::InAir(*this);
        if (bStands || !Driver || (Throttle > .1f && ThrottleWas <= .1f) || GetWorld()->GetTimeSeconds() > WantsOutUntil) WantsOutUntil = -1.;
        if (bStands) TryExit();
    }
    if (bAssisted) { Throttle=PlayerGas; Steering=PlayerSteer; bBrake=PlayerBrake; }
    ThrottleWas = Throttle;
    if (IsRoadVehicle() && !Driver && Route.IsEmpty() && !bResponding && !bPatrolUnit &&
        Road.Velocity.IsNearlyZero() && FMath::Abs(VerticalSpeed) < .1f && Road.HasSettled() && FPalmRide::Settled(*this))
        SetActorTickEnabled(false);
}
