#include "GulfCharacter.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "Misc/Paths.h"
#include "PalmWantedNow.h"
#include "PalmArmory.h"
#include "PalmRiftTank.h"
#include "PalmMantisPawn.h"
#include "PalmBean.h"
#include "PalmPierArms.h"
#include "PalmToss.h"
#include "PalmSound.h"
#include "PalmText.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PalmAction.h"
#include "PalmClips.h"
#include "PalmCrouchPose.h"
#include "PalmCrashFx.h"
#include "PalmFootGround.h"
#include "PalmImpactFeedback.h"
#include "PalmMap.h"

#include "PalmMapBeachEdges.h"

#include "PalmPed.h"
#include "PalmRun2B.h"
#include "PalmRun2SeamB.h"
#include "PalmRun2Game.h"
#include "PalmGait.h"
#include "PalmPopulation.h"
#include "PalmController.h"
#include "PalmMelee.h"
#include "PalmReact.h"
#include "PalmVehicle.h"
#include "PalmWeaponFit.h"
#include "PalmShotLine.h"
#include "PalmStrayThread.h"
#include "PalmWeaponWheel.h"
#include "PalmWorldDamage.h"
#include "PalmLoco2B.h"
#include "PalmBody.h"
#include "PalmGaze.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/ConstructorHelpers.h"
#include "PalmLoco2A.h"
#include "PalmStagger.h"

namespace
{
// Impact: of one pellet. Kick: degrees the view jumps up, and the seconds it takes to come back; the launcher has its own in CalcCamera.
struct FArcadeSlot { const TCHAR* Id; const TCHAR* Display; int32 Capacity; float Cooldown; float Impact; float Kick; float KickTime; int32 Pellets = 1; };
constexpr FArcadeSlot Arsenal[] = {
    {TEXT("pistol"), TEXT("KESTREL 9"), 12, .24f, 25.f, .5f, .12f},
    {TEXT("revolver"), TEXT("BISHOP .357"), 6, .52f, 45.f, 1.1f, .16f},
    {TEXT("smg"), TEXT("CORAL SMG"), 24, .105f, 17.f, .28f, .08f},
    {TEXT("rifle"), TEXT("HAVOC AR"), 30, .15f, 26.f, .38f, .10f},
    {TEXT("shotgun"), TEXT("BRUTE 12"), 5, .78f, 13.f, 1.6f, .20f, 8},
    {TEXT("rpg"), TEXT("BULLHORN RPG"), 1, 1.2f, 70.f, 0.f, 0.f},
    {TEXT("tern"), TEXT("TERN 8"), 8, .67f, 74.f, 1.41f, .21f},
    {TEXT("palma"), TEXT("PALMA B3"), 21, .33f, 21.f, .34f, .084f},
    {TEXT("twins"), TEXT("TWIN SAIL"), 2, .31f, 11.f, 1.84f, .22f, 10},
    {TEXT("breaker"), TEXT("BREAKER 60"), 60, .117f, 24.f, .47f, .123f},
    {TEXT("dusk"), TEXT("DUSK 15"), 15, .195f, 20.f, .27f, .09f}};
static_assert(UE_ARRAY_COUNT(Arsenal) == PalmArmory::Guns);
static_assert([]{
    for (int32 I = 0; I < PalmArmory::Guns; ++I)
        if (Arsenal[I].Capacity != PalmArmory::Stock[PalmArmory::RowFor(I)].Pack) return false;
    return true;
}(), "A refill must match the magazine used by FireOnce");
constexpr float Thresholds[] = {15,45,110,200,320};
constexpr float ClearTimes[] = {0,12,20,30,40,50}, LongClearTimes[] = {0,20,45,62,75,90};
TAutoConsoleVariable<int32> CVarStarsLong(TEXT("palm.Stars.Long"), 1, TEXT("0: nobody looks for him any more after 12 to 50 seconds, by the number of stars (as before). 1: after 20 to 90, so that they get round to the passages and the cars before they give up"));
float ClearTime(int32 Stars) { return (CVarStarsLong.GetValueOnGameThread()!=0?LongClearTimes:ClearTimes)[FMath::Clamp(Stars,0,int32(UE_ARRAY_COUNT(ClearTimes))-1)]; }
TAutoConsoleVariable<int32> CVarStarSteps(TEXT("palm.Stars.Steps"), 1, TEXT("0: all the stars go out in the same moment (as before). 1: one after the other while he hides, the last one at the time at which all of them used to"));
TAutoConsoleVariable<int32> CVarRideLimp(TEXT("palm.RideEnd.Limp"), 1, TEXT("0: he who dies in a car or at its door lies beside it in the next picture, stiff (as before). 1: he goes limp where he is put down and falls"));
}

void AGulfCharacter::SetupAnimationDriver(USkeletalMeshComponent* Leader)
{
    Leader->SetRelativeLocationAndRotation(FVector(0,0,-92), FRotator(0,-90,0));
    Leader->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Leader->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(
        TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"));
    static ConstructorHelpers::FClassFinder<UAnimInstance> Anim(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
    if (Body.Succeeded()) Leader->SetSkeletalMeshAsset(Body.Object);
    if (Anim.Succeeded()) Leader->SetAnimInstanceClass(Anim.Class);
}

void AGulfCharacter::ConfigureGroundContact(UCharacterMovementComponent* Movement)
{

    Movement->bUseSeparateBrakingFriction = true;
    Movement->BrakingFriction = Movement->GroundFriction;
    Movement->GroundFriction = 5.f;
    Movement->MaxStepHeight = 38.f;
    Movement->SetWalkableFloorAngle(45.f);
    Movement->bMaintainHorizontalGroundVelocity = false;
    Movement->bUseFlatBaseForFloorChecks = true;
    Movement->PerchRadiusThreshold = 10.f;
    Movement->PerchAdditionalHeight = 15.f;
}

AGulfCharacter::AGulfCharacter()
{
    PrimaryActorTick.bCanEverTick = true;
    GetCapsuleComponent()->InitCapsuleSize(38.f, 92.f);
    bUseControllerRotationYaw = false;
    auto* Move = GetCharacterMovement();
    Move->bOrientRotationToMovement = true;
    Move->GetNavAgentPropertiesRef().bCanCrouch = true;
    Move->SetCrouchedHalfHeight(59.f);
    Move->MaxWalkSpeedCrouched = 150.f;
    Move->RotationRate = FRotator(0, 480.f, 0);
    Move->MaxWalkSpeed = 370.f;
    Move->MaxAcceleration = 900.f;
    Move->GroundFriction = 2.5f;
    Move->BrakingDecelerationWalking = 650.f;
    ConfigureGroundContact(Move);
    Move->JumpZVelocity = 620.f;
    Move->GravityScale = 2.05f;
    Move->AirControl = .34f;
    SetupAnimationDriver(GetMesh());
    Outfit = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Outfit"));
    Outfit->SetupAttachment(GetMesh());
    Outfit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Outfit->SetGenerateOverlapEvents(false);
    Outfit->SetCanEverAffectNavigation(false);
    Equipment = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Equipment"));
    Equipment->SetupAttachment(GetMesh(), TEXT("hand_r"));
    Equipment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Equipment->SetRelativeRotation(FRotator(0,90,0));
    Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
    Arm->SetupAttachment(GetRootComponent());
    Arm->bUsePawnControlRotation = true;
    Arm->TargetArmLength = 325.f;
    Arm->SocketOffset = FVector(0,32,12);
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(Arm, USpringArmComponent::SocketName);
    Camera->FieldOfView = 78.f;
    ViewGrip=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewGrip"));
    ViewSupport=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewSupport"));
    ViewCarrier=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ViewCarrier"));
    for (UStaticMeshComponent* Piece : {ViewGrip.Get(),ViewSupport.Get(),ViewCarrier.Get()})
    {
        Piece->SetupAttachment(Camera);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetGenerateOverlapEvents(false);
        Piece->SetCanEverAffectNavigation(false);
        Piece->SetOnlyOwnerSee(true);
        Piece->SetCastShadow(false);
        Piece->SetReceivesDecals(false);
    }
    Canopy = CreateDefaultSubobject<USceneComponent>(TEXT("Parachute"));
    Canopy->SetupAttachment(GetRootComponent());
    Canopy->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> PanelShape(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> LineShape(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Red(TEXT("/Game/PalmVehicles/Materials/MI_A1_SeatRed.MI_A1_SeatRed"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> White(TEXT("/Game/PalmVehicles/Materials/MI_A3_RotorWhite.MI_A3_RotorWhite"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Black(TEXT("/Game/PalmVehicles/Materials/MI_A3_Rubber.MI_A3_Rubber"));
    auto MakeParts = [this](FName Name,UStaticMesh* Mesh,UMaterialInterface* Material)
    {
        auto* Parts=CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
        Parts->SetupAttachment(Canopy);
        Parts->SetStaticMesh(Mesh);
        Parts->SetMaterial(0,Material);
        Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Parts->SetCanEverAffectNavigation(false);
        Parts->SetGenerateOverlapEvents(false);
        Parts->SetVisibility(false);
        return Parts;
    };
    auto* RedPanels=MakeParts(TEXT("CanopyRed"),PanelShape.Object,Red.Object);
    auto* WhitePanels=MakeParts(TEXT("CanopyWhite"),PanelShape.Object,White.Object);
    auto* Lines=MakeParts(TEXT("CanopyLines"),LineShape.Object,Black.Object);
    for (int32 I=-4; I<=4; ++I)
    {
        const float Side=I/4.f;
        const float Z=520.f-78.f*Side*Side;
        const FRotator Bank(-4.f,0.f,Side*20.f);
        auto* Panels=(I==0 || FMath::Abs(I)==3) ? WhitePanels : RedPanels;
        Panels->AddInstance(FTransform(Bank,FVector(-25.f,70.f*I,Z),FVector(3.0f-.42f*Side*Side,1.25f,.60f)));
        if (I==0) continue;
        for (int32 End : {-1,1})
        {
            const FVector A(4.f+End*8.f,FMath::Sign(Side)*22.f,48.f);
            const FVector B(-25.f+End*75.f,70.f*I,Z-12.f);
            FVector D=B-A;
            Lines->AddInstance(FTransform(FQuat::FindBetweenNormals(FVector::UpVector,D.GetSafeNormal()),
                (A+B)*.5f,FVector(.018f,.018f,D.Size()/100.f)));
        }
    }
}

const TCHAR* FPalmArmory::Title(int32 Row)
{
    if (PalmArmory::IsGun(Row)) return PalmPierArms::Label(PalmArmory::SlotOf(Row),PalmText::Chinese());
    if (Row==PalmArmory::Blade) return PalmText::Chinese() ? TEXT("马林短刀") : TEXT("MARLIN");
    if (Row == PalmArmory::Bean) return PalmText::Chinese() ? TEXT("豆橛子") : TEXT("YARDLONG");
    if (Row == PalmArmory::Grenade) return PalmText::Chinese() ? TEXT("手雷") : TEXT("GRENADES");
    return PalmText::Chinese() ? TEXT("防弹衣") : TEXT("BODY ARMOR");
}

void AGulfCharacter::BeginPlay()
{
    Super::BeginPlay();
    // His movement lets go of his own turn and of his body's at the same moment, and which came first was left to chance. Now and
    // then the body was posed before he had moved: for one frame the legs were those of the last, and planted shoes slipped 3 cm.
    GetMesh()->AddTickPrerequisiteActor(this);
    // Keep sandbox saves and other maps intact. Apply a light start only
    // once, after there is a real counter where the player can buy equipment.
    bStarterPending = FParse::Param(FCommandLine::Get(), TEXT("PalmStarterKit"))
        || FParse::Param(FCommandLine::Get(), TEXT("PalmMantisStart"))
        || FParse::Param(FCommandLine::Get(), TEXT("PalmRangeStart"))
        || FParse::Param(FCommandLine::Get(), TEXT("PalmCalimaStart"))
        || FParse::Param(FCommandLine::Get(), TEXT("PalmSU7Start"))
        || FParse::Param(FCommandLine::Get(), TEXT("PalmLoungeStart"));
    OnCharacterMovementUpdated.AddDynamic(this, &AGulfCharacter::AfterMovement);
    for (const bool bPistol : {true, false}) ReloadClip(bPistol);           // now, not in the middle of a fight
    if (!StartingAppearance.IsNull())
    {
        const int32 Index = Presets.IndexOfByPredicate([this](const FGulfPreset& Preset)
        {
            return Preset.Asset == StartingAppearance;
        });
        if (Index != INDEX_NONE && ApplyPreset(Index)) return;
    }
    NextPreset();
}

bool AGulfCharacter::FitOutfit(USkeletalMeshComponent* Leader, USkeletalMeshComponent* Visible, const FGulfPreset& Preset)
{
    USkeletalMesh* Mesh = Preset.Asset.LoadSynchronous();
    if (!Mesh) return false;
    if (const int32 Tied = PalmStrayThread::Tie(*Mesh)) UE_LOG(LogTemp,Display,TEXT("PALM_THREAD tied mesh=%s pieces=%d"),*Mesh->GetName(),Tied);
    Leader->SetVisibility(false, false);
    // The leader is never drawn, so its level of detail says nothing: what is seen chooses its own by its size on the screen.
    Visible->bIgnoreLeaderPoseComponentLOD = true;
    Visible->bSyncAttachParentLOD = false;
    Visible->SetSkeletalMeshAsset(Mesh);
    Visible->SetLeaderPoseComponent(Leader, true);
    return true;
}

bool AGulfCharacter::ApplyPreset(int32 Index)
{
    const FGulfPreset& Preset = Presets[Index];
    if (!FitOutfit(GetMesh(), Outfit, Preset)) return false;
    for (int32 I = 0; I < Outfit->GetSkeletalMeshAsset()->GetMaterials().Num(); ++I)
    {
        UMaterialInterface* Material = Outfit->GetSkeletalMeshAsset()->GetMaterials()[I].MaterialInterface;
        if (!Material || !Material->GetName().StartsWith(TEXT("MI_Shirt_Classic_Blue"))) continue;
        static TWeakObjectPtr<UTexture2D> Cloth;
        if (!Cloth.IsValid())
            Cloth = FImageUtils::ImportFileAsTexture2D(FPaths::ProjectDir() / TEXT("Resources/PalmDetail/Shirt_Detail.png"));
        if (Cloth.IsValid())
        {
            UMaterialInstanceDynamic* Shirt = Outfit->CreateDynamicMaterialInstance(I, Material);
            Shirt->SetTextureParameterValue(TEXT("ColorMap"), Cloth.Get());
            Shirt->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.35f,1.40f,1.45f,1.f));
        }
    }
    PresetIndex = Index;
    Motion.AllowLeads();
    Motion.Configure(GetMesh(), Preset.Asset.ToSoftObjectPath(), Index);
    return true;
}

void AGulfCharacter::CyclePreset(int32 Dir)
{
    if (LoungeRest.Active()) return;
    const int32 Start = PresetIndex == INDEX_NONE ? (Dir > 0 ? -1 : 0) : PresetIndex;
    for (int32 N = 0; N < Presets.Num(); ++N)
    {
        const int32 Candidate = (Start + (N+1)*Dir + Presets.Num()*2) % Presets.Num();
        if (ApplyPreset(Candidate)) break;
    }
}

void AGulfCharacter::NextPreset() { CyclePreset(1); }
void AGulfCharacter::PreviousPreset() { CyclePreset(-1); }
FString AGulfCharacter::CurrentLabel() const { return Presets.IsValidIndex(PresetIndex) ? Presets[PresetIndex].Label : TEXT("Player"); }

void AGulfCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    static bool bAxes = false;
    if (!bAxes)
    {
        UPlayerInput::AddEngineDefinedAxisMapping(FInputAxisKeyMapping("GulfForward", EKeys::W, 1));
        UPlayerInput::AddEngineDefinedAxisMapping(FInputAxisKeyMapping("GulfForward", EKeys::S,-1));
        UPlayerInput::AddEngineDefinedAxisMapping(FInputAxisKeyMapping("GulfRight", EKeys::D, 1));
        UPlayerInput::AddEngineDefinedAxisMapping(FInputAxisKeyMapping("GulfRight", EKeys::A,-1));
        // The left stick of a gamepad: he walks and drives with it by degrees.
        UPlayerInput::AddEngineDefinedAxisMapping(FInputAxisKeyMapping("GulfForward", EKeys::Gamepad_LeftY, 1));
        UPlayerInput::AddEngineDefinedAxisMapping(FInputAxisKeyMapping("GulfRight", EKeys::Gamepad_LeftX, 1));
        bAxes = true;
    }
    // Letting go counts while the game is paused too: the engine does not send the missed release afterwards.
    const auto Release = [this, Input](const FKey& Key, auto Method) { Input->BindKey(Key, IE_Released, this, Method).bExecuteWhenPaused = true; };
    Input->BindAxis("GulfForward", this, &AGulfCharacter::MoveForward);
    Input->BindAxis("GulfRight", this, &AGulfCharacter::MoveRight);
    Input->BindAxisKey(EKeys::MouseX, this, &AGulfCharacter::Turn);
    Input->BindAxisKey(EKeys::MouseY, this, &AGulfCharacter::LookUp);
    Input->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AGulfCharacter::PlayerJump);
    Release(EKeys::SpaceBar, &ACharacter::StopJumping);
    Input->BindKey(EKeys::LeftShift, IE_Pressed, this, &AGulfCharacter::StartSprint);
    Release(EKeys::LeftShift, &AGulfCharacter::EndSprint);
    Input->BindKey(EKeys::LeftAlt, IE_Pressed, this, &AGulfCharacter::StartWalk);
    Release(EKeys::LeftAlt, &AGulfCharacter::EndWalk);
    Input->BindKey(EKeys::C, IE_Pressed, this, &AGulfCharacter::ToggleCrouch);
    Input->BindKey(EKeys::LeftControl, IE_Pressed, this, &AGulfCharacter::ToggleCrouch);
    Input->BindKey(EKeys::V, IE_Pressed, this, &AGulfCharacter::ToggleCamera);
    Input->BindKey(EKeys::BackSpace, IE_Pressed, this, &AGulfCharacter::CallRange);
    Input->BindKey(EKeys::LeftBracket, IE_Pressed, this, &AGulfCharacter::PreviousPreset);
    Input->BindKey(EKeys::RightBracket, IE_Pressed, this, &AGulfCharacter::NextPreset);
    Input->BindKey(EKeys::F, IE_Pressed, this, &AGulfCharacter::Interact);
    Input->BindKey(EKeys::E, IE_Pressed, this, &AGulfCharacter::PurchaseStock).bConsumeInput = false;
    Input->BindKey(EKeys::T, IE_Pressed, this, &AGulfCharacter::Greet);
    Input->BindKey(EKeys::Y, IE_Pressed, this, &AGulfCharacter::Taunt);
    Input->BindKey(EKeys::Z, IE_Pressed, this, &AGulfCharacter::Melee);
    Input->BindKey(EKeys::N, IE_Pressed, this, &AGulfCharacter::ToggleBean);
    Input->BindKey(EKeys::G, IE_Pressed, this, &AGulfCharacter::ThrowGrenade);
    Input->BindKey(EKeys::Q, IE_Pressed, this, &AGulfCharacter::Holster);
    Release(EKeys::Q, &AGulfCharacter::ReleaseHolsterKey);
    Input->BindKey(EKeys::R, IE_Pressed, this, &AGulfCharacter::Reload);
    Input->BindKey(EKeys::Tab, IE_Pressed, this, &AGulfCharacter::WheelOn);
    Input->BindKey(EKeys::Tab, IE_Released, this, &AGulfCharacter::WheelOff);

    Input->BindKey(EKeys::X, IE_Pressed, this, &AGulfCharacter::WheelOnSecond);
    Input->BindKey(EKeys::X, IE_Released, this, &AGulfCharacter::WheelOffSecond);
    Input->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AGulfCharacter::NextWeapon);
    Input->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AGulfCharacter::PreviousWeapon);
    Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AGulfCharacter::StartFire);
    Release(EKeys::LeftMouseButton, &AGulfCharacter::EndFire);
    Input->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AGulfCharacter::BeginAim);
    Release(EKeys::RightMouseButton, &AGulfCharacter::ReleaseAim);
    const FKey Numbers[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six};
    for (int32 I = 0; I < UE_ARRAY_COUNT(Numbers); ++I)
    {
        FInputKeyBinding Binding(FInputChord(Numbers[I]), IE_Pressed);
        Binding.KeyDelegate.GetDelegateForManualSet().BindUObject(this, &AGulfCharacter::DigitKey, I);
        Input->KeyBindings.Add(MoveTemp(Binding));
    }
}

void AGulfCharacter::MoveForward(float V)
{
    if (LoungeRest.Active()) { LoungeRest.Move(V); return; }
    GlideForward=V;

    if (BoardCar.IsValid() && !BoardWalkKey(V, BoardHeld.X, BoardUpSince.X))
    {
        if (!BoardInput.IsNearlyZero()) AddMovementInput(BoardInput, 1.f);
        return;
    }
    if (bChute) return;
    if (!IsDead() && !bWheel) AddMovementInput(FRotator(0,GetControlRotation().Yaw,0).Vector(), V);
}
void AGulfCharacter::MoveRight(float V)
{
    if (LoungeRest.Active()) { LoungeRest.Move(V); return; }
    GlideTurn=V;
    if (BoardCar.IsValid() && !BoardWalkKey(V, BoardHeld.Y, BoardUpSince.Y))
    {

        Motion.NoteKeys(BoardInput.IsNearlyZero() ? FVector2D::ZeroVector : FVector2D(1., 0.), GetWorld()->GetTimeSeconds());
        ForeseeMotion();
        return;
    }
    if (bChute) return;
    if (!IsDead() && !bWheel) AddMovementInput(FRotationMatrix(FRotator(0,GetControlRotation().Yaw,0)).GetUnitAxis(EAxis::Y), V);
    PalmRun2SeamB::Keys(*this, GlideForward, GlideTurn);

    Motion.NoteKeys(IsDead() || bWheel ? FVector2D::ZeroVector : FVector2D(GlideForward, GlideTurn), GetWorld()->GetTimeSeconds());
    ForeseeMotion();
    FPalmLoco2B::Steer(*this);
}

void AGulfCharacter::BeginBoardWalk(APalmVehicle* Car)
{
    CloseWeaponWheel(TEXT("boarding"));
    BoardCar = Car;
    BoardInput = FVector::ZeroVector;
    BoardHeld = FVector2D(GlideForward, GlideTurn);
    BoardUpSince = FVector2D(-1., -1.);
    BoardPace = 1;

    bBoardAimHeld = IsAimHeld();
    BoardAimUpSince = -1.;
    if (bAiming) EndAim(); else UpdateSpeed();
}
bool AGulfCharacter::IsAimHeld() const
{
    return bAiming || (AimPressedAt >= 0. && GetWorld() && GetWorld()->GetTimeSeconds() - AimPressedAt < .12);
}
void AGulfCharacter::EndBoardWalk(const TCHAR* Why)
{
    if (!BoardCar.IsValid() && BoardPace == 0) return;
    if (APalmVehicle* Car = BoardCar.Get()) if (Why) Car->AbandonBoardWalk(this, Why);
    BoardCar.Reset();
    BoardInput = FVector::ZeroVector;
    BoardPace = 0;
    bBoardAimHeld = false;
    UpdateSpeed();
}

bool AGulfCharacter::BoardWalkKey(float Value, double& Held, double& UpSince)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Value == 0.f)
    {
        if (UpSince < 0.) UpSince = Now;
        if (Now - UpSince >= .12) Held = 0.;
        return false;
    }
    UpSince = -1.;

    if (FMath::Sign(Value) == FMath::Sign(float(Held))) return false;
    EndBoardWalk(TEXT("movement-key"));
    return true;
}
void AGulfCharacter::UpdateBoardWalk(float Dt)
{
    APalmVehicle* Car = BoardCar.Get();
    if (!Car) { EndBoardWalk(nullptr); return; }
    if (bAiming || bSwimming || bBailout) { EndBoardWalk(TEXT("other-action")); return; }
    FVector Direction = FVector::ZeroVector;
    bool bJog = false;
    const APalmVehicle::EBoardWalk State = Car->StepBoardWalk(this, !Motion.GetCommand().bActive, Dt, Direction, bJog);
    if (State != APalmVehicle::EBoardWalk::Walk)
    {
        EndBoardWalk(nullptr);
        return;
    }
    BoardInput = Direction;
    const int32 Pace = bJog ? 2 : 1;
    if (Pace != BoardPace) { BoardPace = Pace; UpdateSpeed(); }
}

void AGulfCharacter::ForeseeMotion()
{

    if (IsDead() || bBailout || bSwimming || bIsCrouched || bUseControllerRotationYaw || !GetCharacterMovement()->IsMovingOnGround()) return;
    if (!bHolstered && !(bSprinting && !bAiming) && !FPalmWeaponCarry::IsLow(*this)) return;
    const int32 Kind = Motion.Foresee(*this, GetPendingMovementInputVector().GetSafeNormal2D());
    if (Kind == 0) return;
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (!bCommanded)
    {
        bCommanded = true;
        SavedGroundFriction = Move->GroundFriction;
        SavedBrakingFriction = Move->BrakingFriction;
        SavedBraking = Move->BrakingDecelerationWalking;
    }
    Move->BrakingFriction = 0.f;
    Move->BrakingDecelerationWalking = 0.f;
    if (Kind == 2) ConsumeMovementInputVector();
}

static float WheelAxis(const AController* Pilot, const FKey& Axis)
{
    const APlayerController* PC=Cast<APlayerController>(Pilot);
    if (!PC || !PC->PlayerInput) return 0.f;
    const UInputSettings* Input=GetDefault<UInputSettings>();
    const float Field=Input->bEnableFOVScaling && PC->PlayerCameraManager ? Input->FOVScale*PC->PlayerCameraManager->GetFOVAngle() : 1.f;
    const float Sensitivity=Axis==EKeys::MouseX ? PC->PlayerInput->GetMouseSensitivityX() : PC->PlayerInput->GetMouseSensitivityY();
    return PC->PlayerInput->GetRawKeyValue(Axis)*Sensitivity*Field;
}
void AGulfCharacter::Turn(float V)
{
    if (LoungeRest.Active()) { LoungeRest.Look = FMath::Clamp(LoungeRest.Look + V, -52.f, 52.f); return; }
    if (IsWheelOpen()) { Wheel->AddMouse(WheelAxis(GetController(),EKeys::MouseX),0.f); return; }
    if (Wheel.IsValid() && Wheel->ClosedFrame==GFrameCounter) return;
    if (!bWheel && FMath::Abs(V)<=75.f) AddControllerYawInput(V);
}
void AGulfCharacter::LookUp(float V)
{
    if (LoungeRest.Active()) { LoungeRest.Tilt = FMath::Clamp(LoungeRest.Tilt + V, -26.f, 20.f); return; }
    if (IsWheelOpen()) { Wheel->AddMouse(0.f,WheelAxis(GetController(),EKeys::MouseY)); return; }
    if (Wheel.IsValid() && Wheel->ClosedFrame==GFrameCounter) return;
    if (!bWheel && FMath::Abs(V)<=75.f) AddControllerPitchInput(-V);
}
void AGulfCharacter::StartSprint() { if (LoungeRest.Active()) return; bSprinting=true; UpdateSpeed(); }
void AGulfCharacter::EndSprint() { bSprinting=false; UpdateSpeed(); }
void AGulfCharacter::StartWalk() { if (LoungeRest.Active()) return; bWalking=true; UpdateSpeed(); }
void AGulfCharacter::EndWalk() { bWalking=false; UpdateSpeed(); }
void AGulfCharacter::ToggleCrouch() { if (LoungeRest.Active()) return; if (!IsDead() && !bSwimming) { if (bIsCrouched) UnCrouch(); else { PalmRun2Game::CrouchAsked(*this); Crouch(); } } }
void AGulfCharacter::UpdateSpeed()
{

    const FPalmMotionPlan& Plan = UPalmMotionLibrary::ActivePlan();
    SpeedPlan = UPalmMotionLibrary::ActivePlanIndex();

    GetCharacterMovement()->MaxWalkSpeed = bAiming ? 170.f : BoardPace == 1 ? Plan.WalkSpeed : BoardPace == 2 ? Plan.JogSpeed :
        bSprinting && !bHipFire ? PalmRun2B::SprintSpeed(Plan.SprintSpeed) : bWalking ? Plan.WalkSpeed : Plan.JogSpeed;
    GetCharacterMovement()->MaxFlySpeed = bSprinting ? 250.f : 150.f;
    PalmLoco2A::SpeedSet(*this);
    PalmRun2Game::SpeedSet(*this);
}
void AGulfCharacter::PlayerJump()
{
    if (LoungeRest.Active()) { LoungeRest.Stand(); return; }
    if (IsDead()) return;
    if (bBailout)
    {
        if (!bChute && Clearance()>600.f) OpenParachute();
        return;
    }
    if (GetCharacterMovement()->IsFalling() && GetVelocity().Z < -550.f && !bChute)
    {
        FHitResult Hit;
        const FVector P = GetActorLocation();
        if (!GetWorld()->LineTraceSingleByObjectType(Hit, P, P - FVector(0,0,1000),
            FCollisionObjectQueryParams(ECC_WorldStatic)))
        {
            ArmParachute(GetVelocity()); OpenParachute(); return;
        }
    }
    if (bSwimming)
    {
        const FVector P=GetActorLocation(), Ahead=P+GetActorForwardVector()*105.f;
        FHitResult Ledge;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmClimbOut),false,this);
        if (GetWorld()->LineTraceSingleByObjectType(Ledge,FVector(Ahead.X,Ahead.Y,65.f),FVector(Ahead.X,Ahead.Y,-85.f),
            FCollisionObjectQueryParams(ECC_WorldStatic),Query) && Ledge.ImpactNormal.Z>.68f)
        {
            const FVector Top=Ledge.ImpactPoint+FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.f);
            if (GetWorld()->OverlapBlockingTestByChannel(Top,FQuat::Identity,ECC_Pawn,
                GetCapsuleComponent()->GetCollisionShape(),Query)) return;
            bSwimming = false; GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            SetActorLocation(Top); return;
        }
        return;
    }
    if (bIsCrouched) UnCrouch();
    // Who sits on his heels only stands up, as ever: bIsCrouched is still true here, and Jump() does nothing then.
    if (!bIsCrouched && FPalmBody::JumpsFromTheKnees() && GetCharacterMovement()->IsMovingOnGround())
    {
        if (JumpIn <= 0.f && JumpAsks == 0) JumpIn = GetVelocity().Size2D() > 250.f ? .055f : .11f;        // who runs has a knee bent already
        return;
    }
    Jump();
}
void AGulfCharacter::Landed(const FHitResult& Hit)
{
    const float Down = -GetVelocity().Z;
    Super::Landed(Hit);
    if (!bChute && Down > 1450.f && !bSwimming)
        UGameplayStatics::ApplyDamage(this, (Down-1450.f)*.09f, nullptr, this, nullptr);
    if (Down > 300.f && !bSwimming) PalmAction::Sound(this, TEXT("jump_land"), FMath::Clamp(Down/1400.f, .25f, .8f));
    if (Down > 500.f && !bSwimming) UPalmMeleeJolt::Shake(GetController(), FMath::Clamp(Down/2400.f, .2f, .6f), .16f, 0.f);
    CloseParachute();
}
float AGulfCharacter::Clearance() const
{
    const FVector Here=GetActorLocation();
    const FVector Feet=Here-FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmChuteHeight),false,this);
    const bool bHit=GetWorld()->LineTraceSingleByObjectType(Hit,Here,Here-FVector(0,0,20000),
        FCollisionObjectQueryParams(ECC_WorldStatic),Query);
    const double Surface=bHit ? FMath::Max(-100.,Hit.ImpactPoint.Z) : -100.;
    return FMath::Max(0.,Feet.Z-Surface);
}
void AGulfCharacter::ArmParachute(FVector ExitVelocity)
{
    if (IsDead() || bBailout) return;
    StowHandTools();
    bBailout=true;
    bHolstered=true; bGrenadeHand=false;
    bFiring=false;
    EndAim();
    BailoutTime=0.f;
    GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    GetCharacterMovement()->Velocity=ExitVelocity;
    GetCharacterMovement()->GravityScale=1.38f;
    Feedback(TEXT("Parachute jump · Space — open chute"),1.6f);
    const float Height=Clearance();
    if (Height>=600.f && Height<1600.f) OpenParachute();
}
void AGulfCharacter::OnVehicleExit()
{

    bSwimming=false;

    NextInteractAt=GetWorld()->GetTimeSeconds()+.60;

    Motion.LeaveOff();
    Motion.Displaced();
    ReleaseMotionCommand();

    // Shot at the wheel or with one leg out of the door: nobody saw him then, and his limbs were not let go of. Here he stands in the street again.
    if (IsDead() && CVarRideLimp.GetValueOnGameThread()!=0 && FPalmMelee::HeroDown(*this,0.f,FDamageEvent(),nullptr))
    {
        Outfit->SetRelativeRotation(FRotator::ZeroRotator);
        UE_LOG(LogTemp,Display,TEXT("PALM_RIDEEND limp at=%.0f,%.0f,%.0f"),GetActorLocation().X,GetActorLocation().Y,GetActorLocation().Z);
    }
}
void AGulfCharacter::OpenParachute()
{
    if (!bBailout || bChute) return;
    bChute=true;
    OpeningTime=0.f;
    GetCharacterMovement()->GravityScale=.09f;
    GetCharacterMovement()->bOrientRotationToMovement=false;
    Canopy->SetRelativeScale3D(FVector(.06f));
    Canopy->SetVisibility(true,true);
    UpdateView();
    PalmAction::Sound(this,TEXT("chute_open"),.85f);
    Feedback(TEXT("Parachute · A/D steer · W/S speed · F cut away"),4.f);
}
void AGulfCharacter::CloseParachute()
{
    if (!bBailout) return;
    bChute=false;
    bBailout=false;
    Canopy->SetVisibility(false,true);
    GetCharacterMovement()->GravityScale=2.05f;
    UpdateView();
}
void AGulfCharacter::UpdateParachute(float Dt)
{
    BailoutTime+=Dt;
    if (!bChute)
    {
        if (BailoutTime>=.9f && Clearance()>=900.f) OpenParachute();
        return;
    }
    OpeningTime=FMath::Min(1.f,OpeningTime+Dt/.70f);
    Canopy->SetRelativeScale3D(FVector(FMath::Max(.06f,OpeningTime)));
    Canopy->SetRelativeRotation(FRotator(0,0,-GlideTurn*10.f));
    FRotator Heading(0,GetActorRotation().Yaw+GlideTurn*66.f*Dt,0);
    SetActorRotation(Heading);
    const bool bFlare=GlideForward<.5f && Clearance()<380.f;
    const float Speed=bFlare?320.f:1050.f+GlideForward*500.f;
    const float Sink=bFlare?110.f:(GlideForward>=0.f ? 370.f+350.f*GlideForward : 370.f+120.f*GlideForward);
    const FVector Target=Heading.Vector()*Speed-FVector(0,0,Sink+FMath::Abs(GlideTurn)*140.f);
    auto* Move=GetCharacterMovement();
    Move->Velocity=FMath::VInterpTo(Move->Velocity,Target,Dt,5.f);
}
namespace { int32 GFallsInARow = 0, GGroundTicks = 0; }
void AGulfCharacter::UpdateWater()
{
    const FVector P = GetActorLocation();

    if (FPalmBeachSea Water; UPalmMapBeachEdges::Sea(*this, bSwimming, Water))
    {
        UCharacterMovementComponent* Move = GetCharacterMovement();
        if (!bSwimming && Water.Depth >= Water.SwimDepth)
        {

            StowHandTools(); CloseParachute(); bSwimming=true; bHolstered=true; bGrenadeHand=false; bFiring=false; EndAim();
            Move->SetMovementMode(MOVE_Flying);
            Move->Velocity.Z = 0.f;
            if (Water.bSplash) PalmAction::Sound(this,TEXT("splash_big"),.60f);
            UpdateSpeed();
        }
        else if (bSwimming && Water.Depth < Water.SwimDepth - Water.StandBand)
        {
            bSwimming=false;
            Move->GravityScale=2.05f;
            Move->SetMovementMode(MOVE_Falling);
        }
        if (bSwimming) Move->Velocity.Z = FMath::Clamp((Water.FloatZ-float(P.Z))*4.f,-160.f,160.f);
        else if (Water.WadeMax > 0.f)
        {
            if (const double Pace = Move->Velocity.Size2D(); Pace > Water.WadeMax)
            {
                Move->Velocity.X *= Water.WadeMax / Pace;
                Move->Velocity.Y *= Water.WadeMax / Pace;
            }
        }
        UPalmMapBeachEdges::SeaStop(*this, Move->Velocity, Water.WadeMax);
        return;
    }

    const bool Offshore = PalmMap::Of(GetWorld()).bSeaRule && (P.Y>100.f*APalmController::Coast(P.X/100.f) || P.Y < -17600.f || FMath::Abs(P.X)>24000.f);
    if (!bSwimming && Offshore && P.Z < -8.f)
    {
        StowHandTools(); CloseParachute(); bSwimming=true; bHolstered=true; bGrenadeHand=false; bFiring=false; EndAim();
        GetCharacterMovement()->SetMovementMode(MOVE_Flying);
        GetCharacterMovement()->StopMovementImmediately();
        PalmAction::Sound(this,TEXT("splash_big"),.60f);
        UpdateSpeed();
    }
    else if (bSwimming && !Offshore)
    {
        bSwimming=false;
        GetCharacterMovement()->GravityScale=2.05f;
        GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    }
    if (bSwimming)
    {
        GetCharacterMovement()->Velocity.Z = FMath::Clamp((-63.f-P.Z)*4.f,-160.f,160.f);
    }
}
void AGulfCharacter::BeginAim()
{
    if (LoungeRest.Active()) return;
    if (ShopRow != INDEX_NONE) return;

    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.;
    AimPressedAt = Now;
    if (bBoardAimHeld)
    {
        if (BoardAimUpSince < 0. || Now - BoardAimUpSince < .12) { BoardAimUpSince = -1.; return; }
        bBoardAimHeld = false;
    }

    if (!IsDead()) { bAiming=true; if (!bGrenadeHand && !bBlade && !IsBeanInHand()) bHolstered=false; RefitEquipment(); UpdateView(); UpdateSpeed(); }
}
void AGulfCharacter::EndAim() { bAiming=false; UpdateView(); UpdateSpeed(); }
void AGulfCharacter::ReleaseAim()
{

    if (bBoardAimHeld) { if (BoardAimUpSince < 0. && GetWorld()) BoardAimUpSince = GetWorld()->GetTimeSeconds(); return; }
    EndAim();
}
void AGulfCharacter::ToggleCamera() { if (LoungeRest.Active()) return; bFirstPerson=!bFirstPerson; UpdateView(); }
void AGulfCharacter::PlaceCamera()
{
    // Out of AimView and never out of the arm itself: what keeps the camera clear of walls moves the arm as well, and takes what it did not write for the new length.
    Arm->TargetArmLength = bChute ? 900.f : bFirstPerson ? 0.f : FMath::Lerp(325.f, 190.f, AimView);
    Arm->SocketOffset = bChute ? FVector(0,25,210) : bFirstPerson ? FVector(12,0,65) : FMath::Lerp(FVector(0,32,12), FVector(0,42,38), AimView);
    const float Focus = !bHolstered && PalmArmory::Precision(Slot) ? 33.f : 61.f;
    Camera->SetFieldOfView(FMath::Lerp(78.f, Focus, AimView));
}
void AGulfCharacter::EaseAim(float Dt)
{
    const float Want = bAiming ? 1.f : 0.f;
    if (AimView == Want) return;
    AimView += (Want - AimView) * (1.f - FMath::Exp(-Dt / .045f));
    if (FMath::IsNearlyEqual(AimView, Want, .004f)) AimView = Want;
    PlaceCamera();
}
void AGulfCharacter::UpdateView()
{
    PlaceCamera();
    Arm->bDoCollisionTest = bChute || !bFirstPerson;
    Outfit->SetOwnerNoSee(bFirstPerson && !bChute);

    const bool bFollowed = bUseControllerRotationYaw;
    bUseControllerRotationYaw = !bChute && (bAiming || bFirstPerson || bHipFire);
    bTurnsToView = bUseControllerRotationYaw && (bTurnsToView || !bFollowed) && !bFirstPerson;
    GetCharacterMovement()->bOrientRotationToMovement = !bChute && !bUseControllerRotationYaw;
    RefitEquipment();
}

/** He turns to where he looks, in a fifth of a second at most, instead of facing there from one picture to the next. */
void AGulfCharacter::FaceRotation(FRotator View, float Dt)
{
    if (bTurnsToView && bUseControllerRotationYaw)
    {
        const float Yaw = GetActorRotation().Yaw, Off = FRotator::NormalizeAxis(View.Yaw - Yaw), Step = FMath::Max(540.f, 14.f * FMath::Abs(Off)) * Dt;
        if (FMath::Abs(Off) <= Step) bTurnsToView = false;
        else View.Yaw = Yaw + FMath::Clamp(Off, -Step, Step);
    }
    Super::FaceRotation(View, Dt);
}

/** Shooting without aiming turns him to where he looks. False while his back is still turned: the shot waits for the gun to point the right way. */
bool AGulfCharacter::FacesShot()
{
    if (bAiming || bFirstPerson || bChute || bSwimming) return true;
    HipUntil = GetWorld()->GetTimeSeconds() + .8;
    if (!bHipFire) { bHipFire = true; UpdateView(); UpdateSpeed(); }
    return FMath::Abs(FRotator::NormalizeAxis(GetControlRotation().Yaw - GetActorRotation().Yaw)) <= 35.f;
}

void AGulfCharacter::Feedback(const FString& Text, float Duration)
{
    Hint = Text;
    HintEnds = GetWorld()->GetTimeSeconds() + Duration;
}
FString AGulfCharacter::GetInteractionHint() const
{
    if (GetWorld() && GetWorld()->GetTimeSeconds() < HintEnds) return Hint;
    return FString();
}
/** What F does where he stands: the same choice as Interact, made a few times a second and not for every picture. */
const TCHAR* AGulfCharacter::GetPrompt() const
{
    const double Now = GetWorld()->GetRealTimeSeconds();
    if (Now < NextPromptAt) return Prompt;
    NextPromptAt = Now + .12;
    Prompt = TEXT("");
    if (LoungeRest.Active()) return Prompt = PalmText::Chinese() ? TEXT("F  ·  起身") : TEXT("F  ·  Stand");
    if (IsDead() || !InputEnabled() || BoardCar.IsValid() || !GetCharacterMovement()->IsMovingOnGround()) return Prompt;
    if (FPalmArmory::CanTrade(*this))
    {
        static const FString Counter = FString(TEXT("F  ·  ")) + FPalmArmory::Brand;
        return Prompt = *Counter;
    }
    if (const auto* Shop = FPalmArmory::Find(GetWorld()); Shop && Shop->Exhibit && Shop->Exhibit->CanDrive()
        && Shop->Exhibit->InReach(GetActorLocation())) return Prompt; // the 07 strip also describes the swing
    if (FPalmLoungeRest::Nearby(*this)) return Prompt = PalmText::Chinese() ? TEXT("F  ·  坐下") : TEXT("F  ·  Sit");
    if (APalmVehicle::FindNearest(this)) return Prompt = TEXT("F  ·  Get in");
    const APalmPopulation* Pop = APalmPopulation::Find(GetWorld());
    const APalmPed* Ped = Pop ? Pop->Closest(GetActorLocation(), 320.f) : nullptr;
    if (!Ped) return Prompt;
    if (Ped->GetRole() == EPalmRole::Vendor)
    {
        if (Cash >= 5 && Health < 100.f) Prompt = TEXT("F  ·  Ice cream $5");
        return Prompt;
    }
    // Only when both stand still, face to face: in a busy street the words would come and go all the time.
    const FVector To = Ped->GetActorLocation() - GetActorLocation();
    const bool bStill = GetVelocity().SizeSquared2D() < 100. && Ped->GetVelocity().SizeSquared2D() < 900.;
    if (bStill && To.SizeSquared2D() < FMath::Square(190.) && (To.GetSafeNormal2D() | GetActorForwardVector()) > .5) Prompt = TEXT("F  ·  Talk");
    return Prompt;
}
FString AGulfCharacter::GetWeaponLabel() const
{
    if (bBlade) return FPalmArmory::Title(PalmArmory::Blade);
    if (IsBeanInHand()) return FPalmArmory::Title(PalmArmory::Bean);
    if (!bHolstered && Slot>=PalmArmory::Classics) return PalmPierArms::Label(Slot,PalmText::Chinese());
    return bGrenadeHand ? TEXT("Grenades") : bHolstered ? TEXT("Unarmed") : FString(Arsenal[Slot].Display);
}
bool AGulfCharacter::Board(APalmVehicle& Car)
{
    if (!Car.TryEnter(this)) return false;
    WantsCarUntil = HipUntil = 0.; ShotWaits = 0;
    CloseWeaponWheel(TEXT("boarding")); EndFire(); EndAim(); EndSprint(); EndWalk(); ReleaseHolsterKey();
    return true;
}
/** Somebody walked past the door, or a car did, when he pressed F: he gets in as soon as it is free, unless he goes away. */
void AGulfCharacter::WaitForDoor()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextDoorTry) return;
    NextDoorTry = Now + .1;
    APalmVehicle* Car = APalmVehicle::FindNearest(this);
    // Only the car he pressed F at, never the one next to it, which nobody asked for. Blown up or gone, the wait is over. Not the nearest for a moment, it goes on (TryEnter refuses until it is again).
    if (Car && Car != WantsCar.Get()) Car = WantsCar.IsValid() && !WantsCar->IsHidden() ? WantsCar.Get() : nullptr;
    const FVector Pace = GetVelocity();
    if (Car && Pace.SizeSquared2D() > 2500. && (Pace | (Car->GetActorLocation() - GetActorLocation())) < 0.) Car = nullptr;
    const double Left = WantsCarUntil - Now;
    if (Car && Left > 0.)
    {
        if (Board(*Car)) UE_LOG(LogTemp, Display, TEXT("PALM_DOOR free after=%.1f"), 2.5 - Left);
        return;
    }
    WantsCarUntil = 0.;
    if (Car) Feedback(TEXT("The door is blocked"));
}
void AGulfCharacter::PurchaseStock()
{
    if (ShopRow != INDEX_NONE) FPalmArmory::Accept(*this);
}
void AGulfCharacter::Interact()
{
    if (LoungeRest.Active()) { LoungeRest.Stand(); return; }
    if (ShopRow != INDEX_NONE) { FPalmArmory::Leave(*this, true); return; }
    if (FPalmArmory::CanTrade(*this)) { FPalmArmory::Browse(*this, bBlade ? PalmArmory::Blade : IsBeanInHand() ? PalmArmory::Bean :
        bGrenadeHand ? PalmArmory::Grenade : PalmArmory::RowFor(Slot)); return; }
    if (FPalmArmory::RestoreExhibit(*this)) return;
    if (IsDead() || GetWorld()->GetTimeSeconds()<NextInteractAt) return;
    if (LoungeRest.Sit(*this)) return;
    if (BoardCar.IsValid()) return;
    if (bBailout)
    {
        if (bChute && OpeningTime>=.65f) CloseParachute();
        return;
    }
    if (const auto* Shop = FPalmArmory::Find(GetWorld()); Shop && Shop->Exhibit && Shop->Exhibit->CanDrive()
        && Shop->Exhibit->InReach(GetActorLocation()) && CanHoldWheel() && !bWheel && !IsWheelOpen()
        && !PalmStagger::IsDown(*this))
    {
        if (APalmMantisPawn::Board(*this,Shop->Exhibit))
        {
            WantsCarUntil = HipUntil = HintEnds = ReloadEnds = 0.;
            ShotWaits = 0;
            CloseWeaponWheel(TEXT("mantis"));
            EndFire(); EndAim(); EndSprint(); EndWalk(); ReleaseHolsterKey(); StowHandTools();
            StreetSight.Reset();
            return;
        }
        if (!APalmVehicle::FindNearest(this))
        {
            Feedback(PalmText::Chinese() ? TEXT("请从坦克旁的空地上车") : TEXT("Approach from the open side"),1.1f);
            return;
        }
    }
    if (auto* Vehicle = APalmVehicle::FindNearest(this))
    {
        StowHandTools();
        if (Board(*Vehicle)) return;
        WantsCarUntil = GetWorld()->GetTimeSeconds() + 2.5;
        WantsCar = Vehicle;
        UE_LOG(LogTemp, Display, TEXT("PALM_DOOR waits car=%s kmh=%.1f ground=%d"), *Vehicle->GetDisplayName(), Vehicle->GetSpeedKmh(), GetCharacterMovement()->IsMovingOnGround() ? 1 : 0);
        return;      // "Get in" was what it said: not an ice cream or a talk besides
    }
    if (auto* Pop = APalmPopulation::Find(GetWorld()))
        if (auto* Ped = Pop->Closest(GetActorLocation(), 320.f))
        {
            if (Ped->GetRole() == EPalmRole::Vendor && Cash >= 5)
            {
                if (Health >= 100.f) { Feedback(TEXT("You're not hurt: keep your $5")); return; }
                Cash -= 5; Health=FMath::Min(100.f,Health+15.f); Feedback(TEXT("Ice cream  −$5")); PalmAction::Sound(this,TEXT("cash")); return;
            }
            Motion.Gesture(TEXT("Talk")); Ped->Speak(this,true); UPalmGaze::Talk(this,Ped,5.f); UPalmGaze::Say(Ped,2.2f); return;
        }
}
void AGulfCharacter::Greet()
{
    if (LoungeRest.Active()) return;
    if (!IsDead()) if (auto* Pop = APalmPopulation::Find(GetWorld()))
    {
        APalmPed* Ped = UPalmGaze::Meant(*this, 500.f);
        if (!Ped) Ped = Pop->Closest(GetActorLocation(), 500.f);
        if (Ped)
        {
            Motion.Gesture(TEXT("Wave"));
            Ped->Speak(this,true);
            UPalmGaze::Talk(this,Ped,5.f);
            UPalmGaze::Say(this,.7f);
            UPalmGaze::Say(Ped,2.2f);
        }
    }
}
void AGulfCharacter::Taunt()
{
    if (LoungeRest.Active()) return;
    if (!IsDead()) if (auto* Pop = APalmPopulation::Find(GetWorld()))
    {
        APalmPed* Ped = UPalmGaze::Meant(*this, 500.f);
        if (!Ped) Ped = Pop->Closest(GetActorLocation(), 500.f);
        if (Ped) { Ped->Speak(this,false); UPalmGaze::Talk(this,Ped,2.f); UPalmGaze::Say(this,1.3f); }
    }
}
void AGulfCharacter::UseAnnexKey(const FKey& Key)
{
    if (LoungeRest.Active()) return;
    if (!CanHoldWheel()) return;
    if (Key==EKeys::J)
    {
        if (IsWheelOpen()) { bAnnex=true; Wheel->Jump(6); }
        else ToggleBlade();
        return;
    }
    const FKey Extra[] = {EKeys::Seven,EKeys::Eight,EKeys::Nine,EKeys::Zero,EKeys::Hyphen};
    static_assert(UE_ARRAY_COUNT(Extra)==PalmArmory::Guns-PalmArmory::Classics);
    for (int32 I=0;I<UE_ARRAY_COUNT(Extra);++I)
        if (Extra[I]==Key) { DigitKey(PalmArmory::Classics+I); return; }
}

void AGulfCharacter::ToggleBlade()
{
    if (LoungeRest.Active()) return;
    if (ShopRow!=INDEX_NONE) { FPalmArmory::Browse(*this,PalmArmory::Blade); return; }
    if (bBlade) { StowBlade(); return; }
    if (!CanHoldWheel() || bWheel || IsWheelOpen() || PalmStagger::IsDown(*this)) return;
    if (!PalmArmory::HasBlade(OwnedArms))
    {
        Feedback(FString(PalmText::Chinese()?TEXT("马林短刀  ·  请到 "):TEXT("Marlin  /  "))+FPalmArmory::Brand,1.6f);
        UE_LOG(LogTemp,Display,TEXT("PALM_BLADE locked cash=%d mask=%u"),Cash,OwnedArms);
        return;
    }
    StowHandTools();
    EndFire();
    bGrenadeHand=bHipFire=false;
    bHolstered=bBlade=true;
    ShotWaits=0;
    ReloadEnds=0.;
    BladeStart=-10.;
    ++GripSerial;
    EndAim();
    PalmAction::Sound(this,TEXT("weapon_switch"),.36f);
    UE_LOG(LogTemp,Display,TEXT("PALM_BLADE equipped serial=%u mesh=%d cash=%d mask=%u"),
        GripSerial,int32(Equipment->GetStaticMesh()!=nullptr),Cash,OwnedArms);
}

void AGulfCharacter::StowBlade()
{
    if (!bBlade) return;
    bBlade=false;
    EndFire();
    ShotWaits=0;
    EndAim();
    UE_LOG(LogTemp,Display,TEXT("PALM_BLADE stowed serial=%u"),GripSerial);
}

static FTransform MarlinGrip()
{
    const FQuat Palm=FRotationMatrix::MakeFromXZ(FVector(-.986,.054,-.158),FVector(-.157,.011,.987)).ToQuat();
    return FTransform(Palm*FRotator(0.,90.,0.).Quaternion(),FVector(-8.4,2.3,-1.2));
}

FVector AGulfCharacter::BladeTip() const
{
    const FTransform Hand=GetMesh()->GetSocketTransform(TEXT("hand_r"));
    return Hand.TransformPosition(MarlinGrip().TransformPosition(FVector(0.,-25.1,.41)));
}

void AGulfCharacter::PlayKnifeSwing(float Windup)
{
    BladeStart=GetWorld()->GetTimeSeconds();
    BladeBeat=FMath::Max(.08f,Windup);
}

void AGulfCharacter::BladeView(double Now)
{
    const double T=Now-BladeStart;
    const double Hit=FMath::SmoothStep(0.,double(BladeBeat),T)*(1.-FMath::SmoothStep(double(BladeBeat)+.025,double(BladeBeat)+.31,T));
    const double Lag=FMath::Sin(UE_DOUBLE_PI*FMath::Clamp(T/(BladeBeat+.3),0.,1.));
    Equipment->SetRelativeLocationAndRotation(FVector(31.+17.*Hit,14.-17.*Hit,-10.+2.7*Lag),
        FRotator(4.+10.*Hit,54.-12.*Hit,24.-26.*Lag));
}

void AGulfCharacter::StowHandTools()
{
    DropToss();
    Volley.Cancel();
    StowBlade();
    if (!BeanGrip) return;
    BeanGrip->Store();
    BeanGrip.Reset();
    bFiring=false;
    ShotWaits=0;
    EndAim();
    UE_LOG(LogTemp,Display,TEXT("PALM_BEAN stowed cash=%d mask=%u"),Cash,OwnedArms);
}

void AGulfCharacter::ToggleBean()
{
    if (LoungeRest.Active()) return;
    if (IsWheelOpen()) { bAnnex=true; Wheel->Jump(7); return; }
    if (ShopRow!=INDEX_NONE) { FPalmArmory::Browse(*this,PalmArmory::Bean); return; }
    if (BeanGrip) { StowHandTools(); return; }
    const auto* Shop=FPalmArmory::Find(GetWorld());
    if (!Shop || !CanHoldWheel() || bWheel || IsWheelOpen() || PalmStagger::IsDown(*this)) return;
    if (!PalmArmory::HasBean(OwnedArms))
    {
        Feedback(FString(PalmText::Chinese() ? TEXT("豆橛子  ·  请到 ") : TEXT("Yardlong  /  ")) + FPalmArmory::Brand,1.8f);
        UE_LOG(LogTemp,Display,TEXT("PALM_BEAN locked cash=%d mask=%u"),Cash,OwnedArms);
        return;
    }
    Volley.Cancel();
    StowBlade();
    BeanGrip=FPalmBeanGrip::Take(*this,*Camera,Shop->Produce);
    if (!BeanGrip) return;
    bHolstered=true;
    bGrenadeHand=false;
    bFiring=false;
    bHipFire=false;
    ShotWaits=0;
    ReloadEnds=0.;
    EndAim();
    PalmAction::Sound(this,TEXT("weapon_switch"),.32f);
    if (Shop->Exhibit)
    {
        const bool Inside = Shop->InShowroom(GetActorLocation());
        Feedback(PalmText::Chinese()
            ? (Inside ? TEXT("豆橛子   ·   出门左转找 07 号坦克") : TEXT("豆橛子   ·   左键挥击   ·   N 收起"))
            : (Inside ? TEXT("Yardlong   /   Turn left outside for Mantis 07") : TEXT("Yardlong   /   LMB swing   /   N stow")),2.5f);
    }
    else Feedback(PalmText::Chinese() ? TEXT("豆橛子   ·   左键挥打   ·   店外红沙袋试用")
        : TEXT("Yardlong   /   LMB swing   /   Red practice bag outside"),2.5f);
    UE_LOG(LogTemp,Display,TEXT("PALM_BEAN equipped links=%d cash=%d mask=%u clip=%d reserve=%d"),
        FPalmBeanGrip::Links,Cash,OwnedArms,Clips[Slot],Reserves[Slot]);
}

void AGulfCharacter::Melee()
{
    if (LoungeRest.Active()) return;
    if (ShopRow != INDEX_NONE) { FPalmArmory::Browse(*this, PalmArmory::Vest); return; }
    if (const auto* Store = FPalmArmory::Find(GetWorld()); Store && Store->InShowroom(GetActorLocation()))
    {
        if (IsBeanInHand())
        {
            if (Store->Exhibit)
                Feedback(PalmText::Chinese() ? TEXT("请到店外试打红沙袋或 07 号坦克") : TEXT("Try the bag or Mantis 07 outside"),1.5f);
            else Feedback(PalmText::Chinese() ? TEXT("请到店外的红沙袋试用") : TEXT("Try the red bag outside"),1.5f);
        }
        return;
    }
    LastThreat=GetWorld()->GetTimeSeconds();
    if (IsBeanInHand() || bBlade)
    {
        if (CanHoldWheel() && !bWheel && !IsWheelOpen() && !PalmStagger::IsDown(*this))
            FPalmMelee::Swing(*this,Motion);
        return;
    }
    if (FPalmMelee::Enabled()) { FPalmMelee::Swing(*this, Motion); return; }
    if (IsDead() || PalmStagger::IsDown(*this) || GetWorld()->GetTimeSeconds()<NextFire) return;
    NextFire=GetWorld()->GetTimeSeconds()+.65f;
    if (auto* Pop = APalmPopulation::Find(GetWorld())) if (auto* Ped = Pop->Closest(GetActorLocation(),205.f))
    {
        UGameplayStatics::ApplyDamage(Ped, 24.f, GetController(), this, nullptr);
        PalmAction::Sound(this,TEXT("punch_hit"));
    }
}
void AGulfCharacter::ThrowGrenade()
{
    if (LoungeRest.Active()) return;
    // In the wheel, G is a selection, never a live throw. Dedicated
    // keys and mouse sectors share the release/commit path.
    if (IsWheelOpen()) { bAnnex=false; Wheel->Jump(7); return; }
    if (ShopRow != INDEX_NONE) { FPalmArmory::Browse(*this, PalmArmory::Grenade); return; }
    if (const auto* Store = FPalmArmory::Find(GetWorld()); Store && Store->InShowroom(GetActorLocation()))
    {
        Feedback(PalmText::Chinese() ? TEXT("店内禁止投掷") : TEXT("No throws indoors"));
        return;
    }
    if (Lob.Active() || IsDead() || bSwimming || bBailout || !IsPlayerControlled() ||
        PalmStagger::IsDown(*this) || GetWorld()->GetTimeSeconds()<NextFire) return;
    if (Grenades<=0) { Feedback(TEXT("No grenades"),1.6f); return; }
    StowHandTools();
    if (!FacesShot()) { ShotWaits=2; return; }
    const FPalmToss Toss(*this);
    if (!Toss.Clear)
    {
        Feedback(PalmText::Chinese()?TEXT("投掷受阻   ·   离开掩体再扔"):TEXT("Move clear before throwing"),1.3f);
        UE_LOG(LogTemp,Display,TEXT("PALM_TOSS blocked left=%d"),Grenades);
        return;
    }
    EndFire();
    Volley.Cancel();
    ShotWaits=0;
    const double Now=GetWorld()->GetTimeSeconds();
    if (!Lob.Begin(Now,!bGrenadeHand)) return;
    if (Lob.Quick)
    {
        bGrenadeHand=true;
        RefitEquipment();
    }
    UE_LOG(LogTemp,Display,TEXT("PALM_TOSS wind t=%.3f quick=%d left=%d"),Now,int32(Lob.Quick),Grenades);
}

void AGulfCharacter::DropToss()
{
    if (!Lob.Active()) return;
    const bool bRestore=Lob.Quick || Grenades<=0;
    if (!Lob.Released)
        UE_LOG(LogTemp,Display,TEXT("PALM_TOSS cancel t=%.3f left=%d"),GetWorld()->GetTimeSeconds(),Grenades);
    if (Lob.Released) Equipment->SetHiddenInGame(false);
    Lob.Reset();
    if (bRestore && bGrenadeHand) { bGrenadeHand=false; RefitEquipment(); }
}

void AGulfCharacter::TickToss(double Now)
{
    if (!Lob.Active()) return;
    const bool bClear=bGrenadeHand && IsPlayerControlled() && !IsDead() && !bSwimming && !bBailout &&
        !BoardCar.IsValid() && BoardPace==0 && !IsWeaponWheelOpen() && ShopRow==INDEX_NONE &&
        !PalmStagger::IsDown(*this) && (Grenades>0 || Lob.Released);
    using EStep=FPalmLobClock::EStep;
    const EStep Step=Lob.Advance(Now,bClear);
    if (Step==EStep::None) return;
    if (Step!=EStep::Release) { DropToss(); return; }

    // Re-evaluate the actor's current position and facing on the release
    // frame. Turning behind a wall cannot resurrect the earlier clear path.
    const FPalmToss Toss(*this);
    const auto* Store=FPalmArmory::Find(GetWorld());
    if (!Toss.Clear || (Store && Store->InShowroom(GetActorLocation())))
    {
        Lob.Released=false;
        UE_LOG(LogTemp,Display,TEXT("PALM_TOSS blocked left=%d phase=release"),Grenades);
        Feedback(PalmText::Chinese()?TEXT("投掷受阻   ·   离开掩体再扔"):TEXT("Move clear before throwing"),1.3f);
        DropToss();
        return;
    }
    EndFire();
    Equipment->SetHiddenInGame(true);
    --Grenades;
    NextFire=Now+.8;
    APalmArcadeProjectile::Launch(this,Toss.Start,Toss.Way,true);
    PalmAction::Sound(this,TEXT("grenade_throw"));
    const int32 WasLevel=WantedLevel; const float WasHeat=Heat; WantedNowShot(PalmWantedNow::Least(true));
    ReportCrime(18.f);
    LastThreat=GetWorld()->GetTimeSeconds();
    WantedNowSaid(TEXT("grenade"),WasLevel,WasHeat);
}

void AGulfCharacter::GrenadeAtWheel()
{
    if (LoungeRest.Active()) return;
    if (IsDead() || Grenades<=0) return;
    --Grenades;
    PalmAction::Sound(this,TEXT("grenade_throw"));
    const int32 WasLevel=WantedLevel; const float WasHeat=Heat;
    if (const int32 Least=PalmWantedNow::Least(true)) ReportCrime(Thresholds[FMath::Min(Least,int32(UE_ARRAY_COUNT(Thresholds)))-1]-Heat);
    ReportCrime(18.f);
    LastThreat=GetWorld()->GetTimeSeconds();
    WantedNowSaid(TEXT("grenade"),WasLevel,WasHeat);
    if (bGrenadeHand && Grenades<=0) { bGrenadeHand=false; RefitEquipment(); }
}
void AGulfCharacter::SelectSlot(int32 Index)
{
    if (LoungeRest.Active()) return;
    if (IsDead() || Index<0 || Index>=UE_ARRAY_COUNT(Arsenal)) return;
    if (!PalmArmory::Has(OwnedArms, Index))
    {
        Feedback(FString(PalmText::Chinese() ? TEXT("尚未购入  ·  请到 ") : TEXT("Available at ")) + FPalmArmory::Brand, 1.6f);
        return;
    }
    StowHandTools();
    if (Slot!=Index || bHolstered || bGrenadeHand) PalmAction::Sound(this,TEXT("weapon_switch"),.5f);
    if (Slot!=Index || bHolstered || bGrenadeHand) { EndFire(); ShotWaits=0; }
    Slot=Index; bHolstered=false; bGrenadeHand=false; ReloadEnds=0.; UpdateView();
    UE_LOG(LogTemp,Display,TEXT("PALM_LOADOUT id=%s slot=%d loaded=%d reserve=%d mesh=%d first=%d"),
        Arsenal[Slot].Id,Slot,Clips[Slot],Reserves[Slot],int32(Equipment->GetStaticMesh()!=nullptr),int32(bFirstPerson));

    if (Slot==5 && Clips[5]<=0 && FPalmWeaponWheel::Enabled()) Reload();
}
void AGulfCharacter::ReleaseHolsterKey() { bHolsterKeyDown=false; }
void AGulfCharacter::Holster()
{
    if (LoungeRest.Active()) return;
    if (ShopRow != INDEX_NONE) { FPalmArmory::Leave(*this, false); return; }
    if (bHolsterKeyDown) return;
    bHolsterKeyDown=true;
    PalmAction::Sound(this,TEXT("weapon_switch"),.4f);
    Volley.Cancel();
    if (IsBeanInHand() || bBlade) { StowHandTools(); return; }
    if (bGrenadeHand) { DropToss(); bGrenadeHand=false; bFiring=false; RefitEquipment(); return; }
    bHolstered=!bHolstered; bFiring=false; ReloadEnds=0.;
    if (bHolstered) EndAim();
    RefitEquipment();
}

void AGulfCharacter::WheelOn() { if (LoungeRest.Active()) return; if (ShopRow != INDEX_NONE) return; if (FPalmWeaponWheel::Enabled()) { OpenWheel(); return; } if (!IsDead()) bWheel=true; }
void AGulfCharacter::WheelOff() { bWheel=false; WheelKeyUp(); }
void AGulfCharacter::NextWeapon()
{
    if (ShopRow != INDEX_NONE) { FPalmArmory::Browse(*this, ShopRow - 1); return; }
    if (IsWheelOpen()) { Wheel->Step(1); return; }
    SelectSlot(PalmArmory::Cycle(OwnedArms, Slot, 1));
}
void AGulfCharacter::PreviousWeapon()
{
    if (ShopRow != INDEX_NONE) { FPalmArmory::Browse(*this, ShopRow + 1); return; }
    if (IsWheelOpen()) { Wheel->Step(-1); return; }
    SelectSlot(PalmArmory::Cycle(OwnedArms, Slot, -1));
}

bool AGulfCharacter::IsWheelOpen() const { return Wheel.IsValid() && Wheel->bOpen; }
int32 AGulfCharacter::InHandSector() const
{
    if (bAnnex) return bBlade ? 6 : IsBeanInHand() ? 7 :
        !bHolstered && Slot>=PalmArmory::Classics ? Slot-PalmArmory::Classics+1 : 0;
    return bGrenadeHand ? 7 : bHolstered || Slot>=PalmArmory::Classics ? 0 : Slot+1;
}

bool AGulfCharacter::CanHoldWheel() const
{
    if (LoungeRest.Active()) return false;
    const UWorld* World=GetWorld();
    const APalmController* Screens=Cast<APalmController>(GetController());
    if ((World && World->IsPaused()) || (Screens && Screens->GetScreen()!=EPalmScreen::Playing)) return false;
    return !IsDead() && IsPlayerControlled() && InputEnabled() && !BoardCar.IsValid() && BoardPace==0 && !bSwimming && !bBailout && !bChute;
}
void AGulfCharacter::OpenWheel(bool Annex)
{

    if (IsWheelOpen() && Wheel->bRelease) CloseWeaponWheel(TEXT("released"),true);
    if (ShopRow != INDEX_NONE || IsWheelOpen() || !CanHoldWheel()) return;
    if (!Wheel.IsValid()) Wheel=MakeShared<FPalmWeaponWheel>();
    bAnnex=Annex;
    Volley.Cancel();
    EndFire();
    ShotWaits=0;
    Wheel->Open(GetWorld(),InHandSector());
    UE_LOG(LogTemp,Display,TEXT("PALM_LOADOUT wheel=%s"),bAnnex?TEXT("annex"):TEXT("classic"));
}
void AGulfCharacter::WheelKeyUp()
{
    if (!IsWheelOpen()) return;
    const APlayerController* PC=Cast<APlayerController>(GetController());
    if (PC && (PC->IsInputKeyDown(EKeys::Tab) || PC->IsInputKeyDown(EKeys::X))) return;

    Wheel->bRelease=true;
}
void AGulfCharacter::WheelOnSecond() { if (FPalmWeaponWheel::Enabled()) OpenWheel(true); }
void AGulfCharacter::WheelOffSecond() { WheelKeyUp(); }
void AGulfCharacter::DigitKey(int32 Index)
{
    if (!PalmArmory::IsSlot(Index)) return;
    if (ShopRow != INDEX_NONE) FPalmArmory::Browse(*this, PalmArmory::RowFor(Index));
    else if (IsWheelOpen())
    {
        bAnnex=Index>=PalmArmory::Classics;
        Wheel->Jump(bAnnex?Index-PalmArmory::Classics+1:Index+1);
    }
    else SelectSlot(Index);
}
void AGulfCharacter::CloseWeaponWheel(const TCHAR* Why, bool bTake)
{
    if (!Wheel.IsValid()) return;
    if (Wheel->bOpen)
    {
        Wheel->Commit();
        const bool bPick=bTake || Wheel->bRelease;
        const int32 Pick=Wheel->Highlight;
        Wheel->Close(GetWorld(),Why,bTake);
        if (bPick && !IsDead()) TakeFromWheel(Pick);
    }
    if (!bTake) { Wheel->ClosedReal=-1.; GradeOff(); }
}
void AGulfCharacter::TakeFromWheel(int32 Sector)
{
    if (Sector==0 && (IsBeanInHand() || bBlade)) { StowHandTools(); return; }
    if (Sector==InHandSector() && Sector!=0) return;
    if (bAnnex && Sector>0)
    {
        if (Sector==6) ToggleBlade();
        else if (Sector==7) ToggleBean();
        else SelectSlot(Sector-1+PalmArmory::Classics);
        return;
    }
    if (Sector==0)
    {
        bHolstered=true; bGrenadeHand=false; bFiring=false; ReloadEnds=0.;
        EndAim();
        RefitEquipment();
    }
    else if (Sector==7)
    {
        if (Grenades<=0) { Feedback(TEXT("No grenades"),1.6f); return; }
        StowHandTools();
        bGrenadeHand=true; bHolstered=true; bFiring=false; ReloadEnds=0.;
        RefitEquipment();
        UE_LOG(LogTemp,Display,TEXT("PALM_TOSS selected left=%d mesh=%d t=%.3f"),
            Grenades,int32(Equipment->GetStaticMesh()!=nullptr),GetWorld()->GetTimeSeconds());
    }
    else SelectSlot(Sector-1);
}
void AGulfCharacter::GradeOff()
{
    if (!bWheelGrade) return;
    bWheelGrade=false;
    FPostProcessSettings& Grade=Camera->PostProcessSettings;
    Grade.bOverride_ColorSaturation=false; Grade.ColorSaturation=FVector4(1,1,1,1);
    Grade.bOverride_ColorGain=false; Grade.ColorGain=FVector4(1,1,1,1);
    Camera->PostProcessBlendWeight=1.f;
}

void AGulfCharacter::TickWeaponWheel()
{
    UWorld* World=GetWorld();
    if (!World) return;
    if (IsWheelOpen())
    {
        const APlayerController* PC=Cast<APlayerController>(GetController());
        Wheel->Commit();
        if (Wheel->bRelease) CloseWeaponWheel(TEXT("released"),true);
        else if (!FPalmWeaponWheel::Enabled()) CloseWeaponWheel(TEXT("switched-off"));
        else if (!CanHoldWheel()) CloseWeaponWheel(TEXT("state"));
        else if (!PC || (!PC->IsInputKeyDown(EKeys::Tab) && !PC->IsInputKeyDown(EKeys::X)))
        {

            if (++Wheel->KeyUpFrames>=2) CloseWeaponWheel(TEXT("no-key"),true);
        }
        else Wheel->KeyUpFrames=0;
    }
    FPalmWeaponWheel::Guard(World,IsWheelOpen());

    const float Alpha=Wheel.IsValid() ? Wheel->Alpha(World) : 0.f;
    if (Alpha>0.f)
    {
        if (!bWheelGrade)
        {
            const UPalmWeaponSettings* Set=GetDefault<UPalmWeaponSettings>();
            const float Colour=FMath::Clamp(Set->Saturation,0.f,1.f), Light=FMath::Clamp(Set->Gain,.2f,1.f);
            FPostProcessSettings& Grade=Camera->PostProcessSettings;
            Grade.bOverride_ColorSaturation=true; Grade.ColorSaturation=FVector4(Colour,Colour,Colour,1);
            Grade.bOverride_ColorGain=true; Grade.ColorGain=FVector4(Light,Light,Light,1);
            bWheelGrade=true;
        }
        Camera->PostProcessBlendWeight=Alpha;
    }
    else GradeOff();
    if (bGrenadeHand && !Lob.Active() && (Grenades<=0 || !FPalmWeaponWheel::Enabled())) { bGrenadeHand=false; RefitEquipment(); }
}
void AGulfCharacter::GetWheelView(FPalmWheelView& Out) const
{
    Out=FPalmWheelView();
    Out.InHand=InHandSector();
    const UWorld* World=GetWorld();
    if (Wheel.IsValid() && World)
    {
        Out.bOpen=Wheel->bOpen; Out.Alpha=Wheel->Alpha(World); Out.Highlight=Wheel->Highlight;
        Out.Pointer=Wheel->Pointer/FMath::Max(.5f,GetDefault<UPalmWeaponSettings>()->PointerRadius); Out.bPointing=Wheel->bPointing;
    }
    if (Out.Alpha>0.f)
    {
        Out.bAnnex=bAnnex;
        Out.Items[0].Name=TEXT("Unarmed");
        const int32 Start=bAnnex?PalmArmory::Classics:0;
        const int32 Stop=bAnnex?PalmArmory::Guns:PalmArmory::Classics;
        for (int32 I=Start; I<Stop; ++I)
        {
            FPalmWheelItem& Item=Out.Items[I-Start+1];
            Item.Name=PalmPierArms::Label(I,PalmText::Chinese());
            Item.Count=FString::Printf(TEXT("%d / %d"),Clips[I],Reserves[I]);
            Item.Key=PalmPierArms::Key(I);
            Item.bEmpty=Clips[I]+Reserves[I]<=0;
            if (!PalmArmory::Has(OwnedArms, I))
            {
                Item.bEmpty = true;
                Item.Count = PalmText::Chinese() ? TEXT("未购入") : TEXT("LOCKED");
            }
        }
        if (bAnnex)
        {
            for (int32 Index : {6,7})
            {
                const int32 Row=Index==6?PalmArmory::Blade:PalmArmory::Bean;
                auto& Hand=Out.Items[Index];
                Hand.Name=FPalmArmory::Title(Row);
                Hand.Key=Index==6?TEXT("J"):TEXT("N");
                Hand.bEmpty=!PalmArmory::Owned(OwnedArms,Row);
                Hand.Count=Hand.bEmpty ? (PalmText::Chinese()?TEXT("未购入"):TEXT("LOCKED")) :
                    (PalmText::Chinese()?TEXT("近战"):TEXT("MELEE"));
            }
        }
        else
        {
            Out.Items[7].Name=PalmText::Chinese()?TEXT("手榴弹"):TEXT("Grenades");
            Out.Items[7].Key=TEXT("G");
            Out.Items[7].Count=FString::Printf(TEXT("× %d"),Grenades);
            Out.Items[7].bEmpty=Grenades<=0;
        }
    }
    Out.bReticle=FPalmWeaponWheel::Enabled() && !bHolstered && Slot==5 && !IsDead() && !bSwimming && !bBailout;
    if (Out.bReticle && World)
    {
        Out.bLoaded=Clips[5]>0 && ReloadEnds<=0.;
        Out.Reload=ReloadEnds>0. ? FMath::Clamp(1.f-float((ReloadEnds-World->GetTimeSeconds())/1.25),.02f,1.f) : 0.f;
    }
}

FString AGulfCharacter::GetWeaponWheelState() const
{
    const UWorld* World=GetWorld();
    FString Line=FString::Printf(TEXT("on=%d open=%d hl=%d hand=%d slot=%d holstered=%d grenade=%d grenades=%d clip=%d reserve=%d reload=%.3f firing=%d aiming=%d old_wheel=%d"),
        FPalmWeaponWheel::Enabled()?1:0,IsWheelOpen()?1:0,Wheel.IsValid()?Wheel->Highlight:-1,InHandSector(),Slot,bHolstered?1:0,bGrenadeHand?1:0,Grenades,
        Clips[Slot],Reserves[Slot],ReloadEnds>0. && World ? float(ReloadEnds-World->GetTimeSeconds()) : 0.f,bFiring?1:0,bAiming?1:0,bWheel?1:0);
    if (Wheel.IsValid()) Line+=FString::Printf(TEXT(" ptr=%.3f,%.3f pointing=%d opens=%d closes=%d last=%s alpha=%.3f"),Wheel->Pointer.X,Wheel->Pointer.Y,
        Wheel->bPointing?1:0,Wheel->Opens,Wheel->Closes,Wheel->LastClose.IsEmpty()?TEXT("-"):*Wheel->LastClose,World?Wheel->Alpha(World):0.f);
    Line+=FString::Printf(TEXT(" holds_time=%d noted=%.4f dilation=%.4f grade=%d health=%.1f"),FPalmWeaponWheel::Holds()?1:0,FPalmWeaponWheel::Noted(),
        World?UGameplayStatics::GetGlobalTimeDilation(World):-1.f,bWheelGrade?1:0,Health);
    if (!bHolstered && Slot==5 && FPalmWeaponWheel::Enabled())
    {
        FVector From,Way,Aim; bool bFromView=false; TArray<AActor*> Through;
        if (LauncherLine(From,Way,Aim,bFromView,&Through))
        {
            Line+=FString::Printf(TEXT(" rocket_from=%.1f,%.1f,%.1f rocket_way=%.5f,%.5f,%.5f rocket_aim=%.1f,%.1f,%.1f rocket_line=%s"),
                From.X,From.Y,From.Z,Way.X,Way.Y,Way.Z,Aim.X,Aim.Y,Aim.Z,bFromView?TEXT("view"):TEXT("launcher"));

            if (FPalmWeaponWheel::ArmingCm()>0.f) Line+=FString::Printf(TEXT(" arming=%.1f through=%d"),FPalmWeaponWheel::ArmingCm(),Through.Num());
        }
    }
    return Line;
}

bool AGulfCharacter::LauncherLine(FVector& From, FVector& Way, FVector& Aim, bool& bFromView, TArray<AActor*>* Through) const
{
    const AController* Pilot=GetController();
    UWorld* World=GetWorld();
    if (!Pilot || !World) return false;
    FVector Eye; FRotator Look;
    Pilot->GetPlayerViewPoint(Eye,Look);
    const FVector Dir=Look.Vector();
    const FVector Chest=GetActorLocation()+FVector(0,0,45);
    FVector Muzzle=Chest+Dir*90;
    FPalmWeaponFit::LaunchPoint(*this,Muzzle);
    const FName Solid(TEXT("BlockAllDynamic"));
    const FCollisionShape Ball=FCollisionShape::MakeSphere(8.f);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmLauncherLine),false,this);

    for (TActorIterator<APalmArcadeProjectile> Own(World); Own; ++Own) if (Own->GetOwner()==this) Params.AddIgnoredActor(*Own);
    if (Through) Through->Reset();
    const float Arming=FPalmWeaponWheel::ArmingCm();
    if (Arming>0.f)
    {
        TArray<AActor*> Walkers;
        TArray<FOverlapResult> Near;
        World->OverlapMultiByProfile(Near,Muzzle,FQuat::Identity,Solid,FCollisionShape::MakeSphere(Arming),Params);
        for (const FOverlapResult& Body : Near)
        {
            AActor* Who=Body.GetActor();
            if (Who && Who->IsA<APawn>() && !Who->IsA<APalmVehicle>()) Walkers.AddUnique(Who);
        }
        Params.AddIgnoredActors(Walkers);
        if (Through) *Through=Walkers;
    }
    FHitResult Hit;

    const FVector Level=Eye+Dir*FMath::Max(0.,FVector::DotProduct(Muzzle-Eye,Dir));
    const float Range=FMath::Max(1000.f,GetDefault<UPalmWeaponSettings>()->AimRange);
    Aim=Level+Dir*Range;

    if (World->LineTraceSingleByProfile(Hit,Level,Aim,Solid,Params))
        Aim=Hit.bStartPenetrating ? Level+Dir*20. : FVector(Hit.ImpactPoint);
    auto Reach=[&](const FVector& Point)
    {
        FHitResult Stop;
        if (!World->SweepSingleByProfile(Stop,Chest,Point,FQuat::Identity,Solid,Ball,Params)) return Point;
        return Chest+(Point-Chest).GetSafeNormal()*FMath::Max(0.f,Stop.Distance-2.f);
    };
    From=Reach(Muzzle);
    bFromView=false;
    FVector To=Aim-From;
    double Length=To.Size();
    bool bBlocked=FVector::DotProduct(To,Dir)<1.;
    if (!bBlocked && Length>40.)
        bBlocked=World->LineTraceSingleByProfile(Hit,From,From+To*((Length-25.)/Length),Solid,Params);
    if (bBlocked)
    {
        From=Reach(Level);
        bFromView=true;
        To=Aim-From;
        Length=To.Size();
    }
    Way=Length>5. && FVector::DotProduct(To,Dir)>0. ? To/Length : Dir;
    return true;
}
#include "PalmFirstPerson.inl"

void AGulfCharacter::RefitEquipment()
{
    if (Lob.Released) Equipment->SetHiddenInGame(true);
    for (UStaticMeshComponent* Piece : {ViewGrip.Get(),ViewSupport.Get(),ViewCarrier.Get()})
        if (Piece->GetStaticMesh()) Piece->SetStaticMesh(nullptr);
    if (FPalmWeaponFit::Refit(*this,Arsenal[Slot].Id)) return;
    const bool First=bFirstPerson && !bBailout;
    if (bBlade && !bSwimming && !bBailout)
    {
        Equipment->SetStaticMesh(PalmAction::EquipmentMesh(TEXT("W_marlin")));
        if (First)
        {
            Equipment->AttachToComponent(Camera,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
            Equipment->SetRelativeScale3D(FVector::OneVector);
            ViewGrip->SetStaticMesh(PalmPierArms::Find(TEXT("W_grip_edge")));
            FitFirstPerson();
        }
        else
        {
            Equipment->AttachToComponent(GetMesh(),FAttachmentTransformRules::SnapToTargetNotIncludingScale,TEXT("hand_r"));
            Equipment->SetRelativeTransform(MarlinGrip());
        }
        return;
    }
    if (bGrenadeHand && !bSwimming && !bBailout)
    {

        UStaticMesh* Grenade=PalmAction::EquipmentMesh(TEXT("W_grenade"));
        Equipment->SetStaticMesh(Grenade);
        if (!Grenade) return;
        const float Size=FMath::Max(1.f,Grenade->GetBounds().BoxExtent.GetMax()*2.f);
        if (First)
        {

            Equipment->AttachToComponent(Camera,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
            ViewGrip->SetStaticMesh(PalmPierArms::Find(TEXT("W_grip_lob")));
            FitFirstPerson();
        }
        else
        {
            Equipment->AttachToComponent(GetMesh(),FAttachmentTransformRules::SnapToTargetNotIncludingScale,TEXT("hand_r"));
            Equipment->SetRelativeLocationAndRotation(GetDefault<UPalmWeaponSettings>()->GrenadeInHand,FRotator(0,90,0));
            Equipment->SetRelativeScale3D(FVector(15.f/Size));
        }
        return;
    }
    UStaticMesh* Mesh=bHolstered || bSwimming || bBailout ? nullptr :
        PalmAction::EquipmentMesh(FName(*(FString(TEXT("W_"))+Arsenal[Slot].Id)));
    Equipment->SetStaticMesh(Mesh);
    if (!Mesh) return;
    if (First)
    {

        Equipment->AttachToComponent(Camera,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        const bool Short=PalmArmory::Sidearm(Slot);
        if (PalmArmory::RangeSafe(Slot))
        {
            ViewSupport->SetStaticMesh(PalmPierArms::Find(Short?TEXT("W_grip_brace"):
                Slot==PalmArmory::Support?TEXT("W_grip_cradle"):TEXT("W_grip_support")));
            if (ViewSupport->GetStaticMesh() && FPalmLoadPose::Split(Slot))
            {
                const FString Id=Arsenal[Slot].Id;
                UStaticMesh* Body=PalmPierArms::Find(FString(TEXT("W_view_"))+Id);
                UStaticMesh* Part=PalmPierArms::Find(FString(TEXT("W_load_"))+Id);
                if (Body && Part)
                {
                    Mesh=Body;
                    Equipment->SetStaticMesh(Body);
                    ViewCarrier->SetStaticMesh(Part);
                }
            }
            else if (Short && Slot!=1 && ViewSupport->GetStaticMesh())
                ViewCarrier->SetStaticMesh(PalmPierArms::Find(TEXT("W_load_short")));
        }
        ViewGrip->SetStaticMesh(PalmPierArms::Find(Short || ViewSupport->GetStaticMesh()?
            TEXT("W_grip_short"):TEXT("W_grip_long")));
        FitFirstPerson();
        const FBoxSphereBounds Bounds=Mesh->GetBounds();
        UE_LOG(LogTemp,Display,TEXT("PALM_HAND slot=%d item=%s center=%s half=%s scale=%.3f grip=%d support=%d carrier=%d"),
            Slot,*Mesh->GetName(),*Bounds.Origin.ToCompactString(),*Bounds.BoxExtent.ToCompactString(),
            Equipment->GetRelativeScale3D().X,ViewGrip->GetStaticMesh()?1:0,
            int32(ViewSupport->GetStaticMesh()!=nullptr),int32(ViewCarrier->GetStaticMesh()!=nullptr));
    }
    else
    {
        const float Cm[] = {22.f,25.f,45.f,74.f,69.f,85.f};
        const float Scale = Slot>=PalmArmory::Classics ? 1.f : Cm[Slot]/FMath::Max(1.f,Mesh->GetBounds().BoxExtent.GetMax()*2.f);
        Equipment->AttachToComponent(GetMesh(),FAttachmentTransformRules::SnapToTargetNotIncludingScale,TEXT("hand_r"));
        Equipment->SetRelativeLocationAndRotation(FVector::ZeroVector,FRotator(0,90,0));
        Equipment->SetRelativeScale3D(FVector(Scale));
    }
}

void AGulfCharacter::ApplyMotionCommand()
{
    const FPalmCapsuleCommand& Ask = Motion.GetCommand();
    if (!Ask.bActive)
    {
        ReleaseMotionCommand();
        return;
    }
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (!bCommanded)
    {
        bCommanded = true;
        SavedGroundFriction = Move->GroundFriction;
        SavedBrakingFriction = Move->BrakingFriction;
        SavedBraking = Move->BrakingDecelerationWalking;
    }
    Move->Velocity = FVector(Ask.Velocity.X, Ask.Velocity.Y, Move->Velocity.Z);
    Move->GroundFriction = 0.f;
    Move->BrakingFriction = 0.f;
    Move->BrakingDecelerationWalking = 0.f;
    Move->MaxAcceleration = 8.f;
    PendingYaw = 0.f;
    if (Ask.bOwnYaw)
    {
        Move->RotationRate.Yaw = 0.f;
        PendingYaw = Ask.YawStep;
    }
}
void AGulfCharacter::ReleaseMotionCommand()
{
    PendingYaw = 0.f;
    if (!bCommanded) return;
    bCommanded = false;
    UCharacterMovementComponent* Move = GetCharacterMovement();
    Move->GroundFriction = SavedGroundFriction;
    Move->BrakingFriction = SavedBrakingFriction;
    Move->BrakingDecelerationWalking = SavedBraking;
}
void AGulfCharacter::AfterMovement(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
    if (PendingYaw == 0.f) return;
    SetActorRotation(FRotator(0.f, GetActorRotation().Yaw + PendingYaw, 0.f));
    PendingYaw = 0.f;
}
UAnimSequence* AGulfCharacter::ReloadClip(bool bPistol)
{
    TObjectPtr<UAnimSequence>& Clip=EquipmentPoses.FindOrAdd(bPistol?24:25);        // the walks and stands of the two take up to 23
    if (!Clip) Clip=LoadObject<UAnimSequence>(nullptr,bPistol?TEXT("/Game/Characters/Mannequins/Anims/Pistol/MM_Pistol_Reload.MM_Pistol_Reload"):TEXT("/Game/Characters/Mannequins/Anims/Rifle/MM_Rifle_Reload.MM_Rifle_Reload"));
    return Clip;
}
void AGulfCharacter::UpdateEquipmentPose(float Dt)
{
    const bool bCarryLow = FPalmWeaponCarry::Tick(*this, Dt, bSprinting, bBailout);

    if (bHolstered || IsDead() || bBailout || bSwimming || (bIsCrouched && !FPalmCrouchPose::On()) || !GetCharacterMovement()->IsMovingOnGround())
    {
        if (bBailout || bSwimming || IsDead()) Motion.Suspend(GetMesh());
        else Motion.Update(*this, Dt);
        return;
    }
    const FVector Local=GetActorRotation().UnrotateVector(GetVelocity());
    const float Speed=Local.Size2D();
    if (IsReloading() && Slot!=5 && Speed<18.f)
    {
        if (UAnimSequence* Clip=ReloadClip(PalmArmory::Sidearm(Slot)))
        {
            Motion.EquipmentPose(GetMesh(), Clip, false, Clip->GetPlayLength()/CurrentReloadSpan()*.98f);      // a touch slow, or it starts over before the gun is loaded
            return;
        }
    }
    if (bCarryLow) { Motion.Update(*this, Dt); return; }

    if (bSprinting && !bAiming && (Speed > 18.f || !GetCharacterMovement()->GetCurrentAcceleration().IsNearlyZero()))
    {
        Motion.Update(*this, Dt);
        return;
    }
    const int32 Mode=Speed<18 ? 0 : PalmRun2Game::Shown(*this, Speed)<240 ? 1 : 2;
    const bool bLong=!PalmArmory::Sidearm(Slot);
    const int32 Cardinal=Mode==0?0:FMath::Abs(Local.Y)>FMath::Abs(Local.X)?(Local.Y>0?1:2):(Local.X>=0?0:3);
    const int32 Key=(bLong?12:0)+Mode*4+Cardinal;
    if (!EquipmentPoses.Contains(Key))
    {
        const TCHAR* Family=bLong?TEXT("Rifle"):TEXT("Pistol");
        constexpr const TCHAR* Directions[]={TEXT("Fwd"),TEXT("Right"),TEXT("Left"),TEXT("Bwd")};
        const TCHAR* Gait=Mode==1?TEXT("Walk"):TEXT("Jog");
        const FString Clip=Mode==0 ? FString::Printf(TEXT("MF_%s_Idle_ADS"),Family) :
            FString::Printf(TEXT("MF_%s_%s_%s"),Family,Gait,Directions[Cardinal]);
        const FString Folder=FString(TEXT("/Game/Characters/Mannequins/Anims/"))+Family+TEXT("/")+
            (Mode ? FString(Gait)+TEXT("/") : FString());
        EquipmentPoses.Add(Key,LoadObject<UAnimSequence>(nullptr,*(Folder+Clip+TEXT(".")+Clip)));
    }
    if (UAnimSequence* Pose=EquipmentPoses[Key])
    {
        const float Rate = Mode == 0 ? 1.f : FMath::Clamp(Speed / (Mode == 1 ? 155.f : 370.f), .1f, 2.f);
        Motion.EquipmentPose(GetMesh(), Pose, Mode != 0, Rate);
    }
    else Motion.Update(*this, Dt);
}
void AGulfCharacter::SoundLater(FTimerHandle& When,FName Name,float Volume,float Delay)
{
    GetWorldTimerManager().SetTimer(When,FTimerDelegate::CreateWeakLambda(this,[this,Name,Volume] { PalmAction::Sound(this,Name,Volume); }),Delay,false);
}
void AGulfCharacter::Reload()
{
    if (LoungeRest.Active()) return;
    if (ShopRow != INDEX_NONE)
    {
        // The controller's square button previews the vine at the counter.
        // Purchase still requires a separate press on the right D-pad.
        const auto* PC=Cast<APalmController>(GetController());
        if (PC && PC->UsesPad()) FPalmArmory::Browse(*this,PalmArmory::Bean);
        return;
    }
    if (IsDead() || bHolstered || ReloadEnds>0. || Clips[Slot]>=Arsenal[Slot].Capacity || Reserves[Slot]<=0) return;
    BurstClock.Reset();
    Volley.Cancel();
    ReloadEnds=GetWorld()->GetTimeSeconds()+CurrentReloadSpan();
    Feedback(TEXT("Reloading"),CurrentReloadSpan());
    if (Slot==5) return;
    PalmAction::Sound(this,FName(*(FString(PalmPierArms::ClassId(Slot))+TEXT("_reload"))),.65f);
    SoundLater(MagDrop,Slot==1 ? TEXT("shell_drop") : PalmArmory::Shells(Slot) ? TEXT("shotgun_shell_insert") : TEXT("mag_drop"),.3f,.45f);
}

void AGulfCharacter::StartFire()
{
    if (LoungeRest.Active()) return;
    if (ShopRow != INDEX_NONE) return;

    if (IsWheelOpen())
    {
        if (!Wheel->bRelease) return;
        if (FPalmWeaponWheel::Fix()&1) Wheel->AddMouse(WheelAxis(GetController(),EKeys::MouseX),WheelAxis(GetController(),EKeys::MouseY));
        CloseWeaponWheel(TEXT("released"),true);
    }
    if (IsBeanInHand() || bBlade) { Melee(); return; }
    if (Volley.Tail>0) return;
    if (!bFiring) BurstClock.Reset();
    if (!bWheel && !IsDead()) { bFiring=true; if (bGrenadeHand) ThrowGrenade(); else if(bHolstered) Melee(); else FireOnce(); }
}
void AGulfCharacter::EndFire() { bFiring=false; BurstClock.Reset(); }

void AGulfCharacter::CallRange()
{
    if (LoungeRest.Active()) return;
    if (!IsPlayerControlled() || IsDead() || IsWeaponWheelOpen() || ShopRow!=INDEX_NONE ||
        bSwimming || bBailout || BoardCar.IsValid() || BoardPace!=0) return;
    auto* Gallery=FPalmArmory::Find(GetWorld());
    if (!Gallery || !Gallery->OnLine(GetActorLocation())) return;
    EndFire();
    Volley.Cancel();
    ShotWaits=0;
    Gallery->CallPaper(GetWorld()->GetTimeSeconds());
}
void AGulfCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& View)
{
    Super::CalcCamera(DeltaTime, View);
    if (LoungeRest.Active()) { LoungeRest.Frame(*this,View); return; }
    if (ShopRow != INDEX_NONE)
    {
        if (const FPalmArmory* Shop = FPalmArmory::Find(GetWorld()))
        {
            Shop->Inspect(ShopRow, GetWorld()->GetTimeSeconds(), View);
            return;
        }
    }
    FPalmStepView::Apply(*this, DeltaTime, View.Location);
    if (!bFirstPerson && !bChute && GetController() && !IsDead())
    {
        StreetSight.Resolve(*this, View, DeltaTime, bAiming);
        LoungeRest.KeepIn(*this, View.Location);
    }
    else StreetSight.Reset();
    if (LauncherFireTime < 0. || GetEquippedSlot() != 6) return;
    const double T = GetWorld()->GetTimeSeconds() - LauncherFireTime;
    const double Kick = FMath::SmoothStep(0., .085, T) * (1. - FMath::SmoothStep(.10, .34, T));
    View.Rotation.Pitch += .70 * Kick;
}

float AGulfCharacter::ShotBloom() const
{
    if (ShotAt < 0. || ShotSlot != Slot || bHolstered || bGrenadeHand || !PalmArmory::RangeSafe(Slot) || !GetWorld()) return 0.f;
    const double Age = GetWorld()->GetTimeSeconds() - ShotAt;
    if (Age < 0.) return 0.f;
    const FArcadeSlot& Firearm = Arsenal[Slot];
    const float Life = Firearm.KickTime + .046f;
    const float Impulse = FMath::Clamp(9.f + Firearm.Kick * 10.f, 8.f, 24.f);
    return Impulse * FMath::Square(FMath::Clamp(1.f - float(Age) / Life, 0.f, 1.f));
}

float AGulfCharacter::CurrentBloom() const
{
    return !bHolstered && Slot==PalmArmory::Support && GetWorld() ? Volley.Heat(GetWorld()->GetTimeSeconds()) : 0.f;
}

bool AGulfCharacter::BarrelCovered() const
{
    if (!bAiming || bHolstered || bGrenadeHand || !PalmArmory::RangeSafe(Slot) || IsBeanInHand() ||
        IsDead() || !IsPlayerControlled() || bWheel || ShopRow != INDEX_NONE || !GetController())
        return false;
    FVector Eye;
    FRotator Look;
    GetController()->GetPlayerViewPoint(Eye, Look);
    const FVector Aim = Look.Vector();
    FHitResult Block;
    return FPalmShotLine(*this, Eye, Aim).Resolve(Aim, Block).Cover;
}

float AGulfCharacter::ContactPulse() const
{
    if (ConfirmedSlot != Slot || IsDead() || bHolstered || bGrenadeHand || IsBeanInHand()) return 0.f;
    const double Age = GetWorld()->GetTimeSeconds() - ConfirmedAt;
    if (Age < 0. || Age >= .185) return 0.f;
    return 1.f - FMath::SmoothStep(.043f, .185f, float(Age));
}

void AGulfCharacter::FireOnce()
{
    const double Now=GetWorld()->GetTimeSeconds();
    if (!GetController() || IsDead() || PalmStagger::IsDown(*this) || bHolstered || ReloadEnds>0.
        || !IsPlayerControlled() || bSwimming || bBailout || BoardCar.IsValid() || IsWheelOpen()
        || ShopRow != INDEX_NONE || !PalmArmory::Has(OwnedArms, Slot))
    {
        Volley.Cancel();
        BurstClock.Reset();
        return;
    }
    if (!BurstClock.Ready(Now, Slot, NextFire)) return;
    FPalmArmory* Range = FPalmArmory::Find(GetWorld());
    const bool bPractice = Range && Range->Practice(GetActorLocation(), GetControlRotation().Vector(), Slot);
    if (Range && Range->InShowroom(GetActorLocation()) && !bPractice)
    {
        bFiring = false;
        Volley.Cancel();
        if (!Range->Feed.Live())
        {
            UE_LOG(LogTemp,Display,TEXT("PALM_BAYS hold t=%.3f slot=%d rounds=%d"),Now,Slot,Clips[Slot]);
            Feedback(PalmText::Chinese()?TEXT("请等靶纸就位"):TEXT("Wait for the fresh sheet"),.88f);
        }
        else Feedback(PalmText::Chinese() ? TEXT("请站在射击线内对准靶纸   ·   禁用爆炸物") : TEXT("Face the targets from the line   /   No explosives"), 1.6f);
        return;
    }
    if (Clips[Slot]<=0)
    {
        Reload();
        if (Reserves[Slot]>0) return;
        bFiring=false;          // one click for one pull of the trigger, not one for every shot it would have been
        Feedback(TEXT("Out of ammo"),1.2f);
        PalmAction::Sound(this,TEXT("dry_fire"),.6f);
        return;
    }
    if (!FacesShot()) { BurstClock.Reset(); ShotWaits=1; return; }
    --Clips[Slot];
    ++RoundsFired;
    NextFire=Now+Volley.Fired(Slot,Clips[Slot],Now,Arsenal[Slot].Cooldown);
    if (bFiring) BurstClock.Fired(Now, Slot, Arsenal[Slot].Cooldown);
    if (Slot == 5) LauncherFireTime = Now;
    FPalmWeaponCarry::Fired(*this);
    FPalmWeaponFit::Fired(*this);
    FVector Start; FRotator Look;
    GetController()->GetPlayerViewPoint(Start,Look);
    const FVector Dir=Look.Vector();
    if (Slot==5)
    {
        FVector From=GetActorLocation()+Dir*90+FVector(0,0,45), Way=Dir, Aim=FVector::ZeroVector;
        bool bFromView=false;
        TArray<AActor*> Through;

        if (FPalmWeaponWheel::Enabled() && LauncherLine(From,Way,Aim,bFromView,&Through))
        {
            UE_LOG(LogPalmWheel,Log,TEXT("PALM_WHEEL rocket frame=%llu from=%.1f,%.1f,%.1f way=%.5f,%.5f,%.5f aim=%.1f,%.1f,%.1f line=%s hero=%.1f,%.1f,%.1f"),
                (unsigned long long)GFrameCounter,From.X,From.Y,From.Z,Way.X,Way.Y,Way.Z,Aim.X,Aim.Y,Aim.Z,bFromView?TEXT("view"):TEXT("launcher"),
                GetActorLocation().X,GetActorLocation().Y,GetActorLocation().Z);
            if (FPalmWeaponWheel::ArmingCm()>0.f)
                UE_LOG(LogPalmWheel,Log,TEXT("PALM_ARMING rocket frame=%llu cm=%.1f walkers=%d first=%s"),(unsigned long long)GFrameCounter,
                    FPalmWeaponWheel::ArmingCm(),Through.Num(),Through.Num()>0 && Through[0] ? *Through[0]->GetName() : TEXT("-"));
        }
        APalmArcadeProjectile::Launch(this,From,Way,false,&Through);
    }
    else
    {
        const FArcadeSlot& Gun=Arsenal[Slot];
        ShotAt = Now;
        ShotSlot = Slot;
        const FPalmShotLine Line(*this, Start, Dir);
        const FVector Muzzle = Line.Muzzle;
        FVector FirstEnd = Muzzle;
        bool bCaught = false;
        int32 Contacts = 0;
        ConfirmedSlot = INDEX_NONE;
        auto* Feels=GetWorld()->GetSubsystem<UPalmImpactFeedback>();
        // All pellets that strike the same thing are one blow: one cry, one dent, one crime.
        struct FStruck { FHitResult Hit; int32 Pellets; };
        TArray<FStruck,TInlineAllocator<8>> Struck;
        EPalmGround Ground=EPalmGround::None;
        int32 BestRing=-1;
        FHitResult OnPaper;
        for (int32 I=0; I<Gun.Pellets; ++I)
        {
            const float Cone=Slot==PalmArmory::Twin ? 3.65f : Gun.Pellets>1 ? 2.2f :
                Slot==PalmArmory::Support ? CurrentBloom()*(bAiming?.86f:1.36f) : 0.f;
            const FVector Way=Cone>0.f ? FMath::VRandCone(Dir,FMath::DegreesToRadians(Cone)) : Dir;
            FHitResult Hit;
            const auto Flight = Line.Resolve(Way, Hit);
            bCaught |= Flight.Cover;
            const bool bHit = Flight.Hit;
            const FVector From = Flight.From, End = Flight.End;
            const FVector Path = (End - From).GetSafeNormal(UE_SMALL_NUMBER, Way);
            if (I == 0) FirstEnd = End;
            const EPalmGround Its=Feels ? Feels->Bullet(From,Path,bHit ? &Hit : nullptr,I<2) : EPalmGround::None;
            if (I==0) Ground=Its;
            if (!bHit) continue;
            if (bPractice)
            {
                const int32 Ring=Range->Mark(Hit,Now);
                if (Ring>BestRing) { BestRing=Ring; OnPaper=Hit; }
            }
            FStruck* Same=Struck.FindByPredicate([&Hit](const FStruck& Other)
            {
                return Other.Hit.GetActor()==Hit.GetActor() && (Cast<APawn>(Hit.GetActor()) || (Other.Hit.GetComponent()==Hit.GetComponent() && Other.Hit.Item==Hit.Item));
            });
            if (Same) ++Same->Pellets; else Struck.Add({Hit,1});
        }
        if (bPractice)
        {
            // Use the normal trace, spread, recoil, ammo and feedback. The
            // range scores the best ring once per discharge, never per pellet.
            const FHitResult* Contact = BestRing>=0 ? &OnPaper : nullptr;
            Range->Score(Contact, Slot, Now);
            if (Contact) ++Contacts;
        }
        else for (const FStruck& One : Struck)
        {
            const float Amount=Gun.Impact*One.Pellets;
            if (FPalmWorldDamage::TryPointDamage(One.Hit,Dir,Amount,this)) continue;
            AActor* const Other = One.Hit.GetActor();
            const APalmPed* Person = Cast<APalmPed>(Other);
            const bool Opponent = Person && Person->IsAvailable() && Person->IsOfficer();
            const float Dealt = UGameplayStatics::ApplyPointDamage(Other,Amount,Dir,One.Hit,GetController(),this,nullptr);
            if (Opponent && Dealt > 0.f) ++Contacts;
        }
        // One tick of feedback per trigger, independent of pellet count.
        // Reflections, traffic and the crowd never light up the sights.
        if (Contacts > 0)
        {
            ConfirmedSlot = Slot;
            ConfirmedAt = Now;
#if !UE_BUILD_SHIPPING
            UE_LOG(LogTemp, Display, TEXT("PALM_CONFIRM gun=%s contacts=%d range=%d t=%.3f"),
                Gun.Id, Contacts, bPractice ? 1 : 0, Now);
#endif
        }
        if (Line.Fitted && !Line.Jammed && FVector::DotProduct(FirstEnd - Muzzle, Dir) > 0.)
        {
            if (Slot!=PalmArmory::Hush)
                PalmAction::Effect(this, Slot==1 || PalmArmory::Shells(Slot) || PalmArmory::Precision(Slot) ?
                    TEXT("MuzzleBig") : TEXT("Muzzle"), Muzzle, Dir, .2f);
            if (auto* FX = UPalmCrashFx::In(this))
                FX->Round(*this, Muzzle, FirstEnd, Slot, Slot!=PalmArmory::Hush &&
                    (!FPalmBurstClock::Automatic(Slot) || Clips[Slot] % 3 == 2));
        }
        if (bCaught)
            UE_LOG(LogTemp, Display, TEXT("PALM_COVER gun=%s barrel=%d at_cm=%.1f"), Gun.Id, Line.Jammed ? 1 : 0, FVector::Dist(FirstEnd, GetActorLocation()));
        UE_LOG(LogTemp,Display,TEXT("PALM_SHOT gun=%s pellets=%d struck=%d ground=%d first=%s fitted=%d jam=%d pov=%d"),
            Gun.Id,Gun.Pellets,Struck.Num(),int32(Ground),Struck.Num()?*GetNameSafe(Struck[0].Hit.GetActor()):TEXT("-"),
            int32(Line.Fitted),int32(Line.Jammed),int32(bFirstPerson));
    }
    const bool Hushed=Slot==PalmArmory::Hush;
    const float Volume=Hushed?.21f:Slot==PalmArmory::Support?.58f:.7f;
    PalmAction::Sound(this,Slot==5 ? FName(TEXT("rocket_launch")) :
        FName(*(FString(PalmPierArms::ClassId(Slot))+TEXT("_shot"))),Volume);
    if (Slot==PalmArmory::Marksman || Slot==PalmArmory::Twin) PalmAction::Sound(this,TEXT("revolver_shot"),.22f);
    if (Slot==PalmArmory::Support) PalmAction::Sound(this,TEXT("smg_shot"),.19f);
    if (Slot>=PalmArmory::Classics)
        UE_LOG(LogTemp,Display,TEXT("PALM_EXTRA shot=%s left=%d tail=%d spread=%.2f t=%.3f"),
            Arsenal[Slot].Id,Clips[Slot],Volley.Tail,CurrentBloom(),Now);
    if (Slot!=5)
    {
        UPalmMeleeJolt::Shake(GetController(),-Arsenal[Slot].Kick,Arsenal[Slot].KickTime,FMath::FRandRange(-1.f,1.f));
        const bool bPump=Slot==4;
        FTimerHandle Pump;
        if (bPump) SoundLater(Pump,TEXT("shotgun_pump"),.5f,.33f);
        // Keep the open street's trailing report outside. In a booth the
        // first short reflection comes from the far baffle of this lane.
        if (!Hushed && bPractice)
        {
            const FVector From=Range->Frame.InverseTransformPosition(GetActorLocation());
            const FVector Wall=Range->Frame.TransformPosition(FVector(-1395.,From.Y,181.));
            const float Delay=float(FMath::Clamp(FVector::Distance(GetActorLocation(),Wall)*2./34300.,.033,.08));
            GetWorldTimerManager().SetTimer(ShotTail,FTimerDelegate::CreateWeakLambda(this,[this,Wall]
            {
                UPalmSound::Play(this,TEXT("shot_tail"),Wall,.21f,1.25f,UPalmSound::Passing);
            }),Delay,false);
        }
        else if (!Hushed) SoundLater(ShotTail,TEXT("shot_tail"),.35f,.12f);
        // The revolver keeps its shells. In a burst not every one is heard.
        if (Slot!=1 && Slot!=PalmArmory::Twin && !GetWorldTimerManager().IsTimerActive(ShellDrop)) SoundLater(ShellDrop,TEXT("shell_drop"),.25f,bPump ? .85f : .4f);
    }
    if (bPractice) return;
    // Witnesses and direct hits still count. A quiet shot in an empty
    // street does not notify the entire block.
    const int32 WasLevel=WantedLevel; const float WasHeat=Heat;
    if (!Hushed) WantedNowShot(PalmWantedNow::Least(Slot==5));
    if (auto* Pop=APalmPopulation::Find(GetWorld()))
    {
        if (Pop->Closest(GetActorLocation(),Hushed?1050.f:4600.f)) ReportCrime(6.f);
        if (!Hushed) Pop->BroadcastAlarm(GetActorLocation());
    }
    LastThreat=GetWorld()->GetTimeSeconds();
    WantedNowSaid(Arsenal[Slot].Id,WasLevel,WasHeat);

    if (Slot==5 && Clips[5]<=0 && FPalmWeaponWheel::Enabled()) Reload();
}
void AGulfCharacter::WitnessedByPolice()
{
    SeenAt=GetWorld()->GetTimeSeconds();
    const APlayerController* PC=GetWorld()->GetFirstPlayerController();
    const APawn* Driven=PC ? PC->GetPawn().Get() : nullptr;
    LastKnownPosition=Driven ? Driven->GetActorLocation() : GetActorLocation();
    bSearching=false;
}

void AGulfCharacter::WantedNowShot(int32 Least)
{

    if (!PalmWantedNow::Rises(this)) return;

    if (Least<=0 || IsDead() || !IsPlayerControlled()) return;
    Heat=FMath::Max(Heat,Thresholds[FMath::Min(Least,int32(UE_ARRAY_COUNT(Thresholds)))-1]);
    const int32 Was=WantedLevel;
    for(int32 I=0; I<UE_ARRAY_COUNT(Thresholds); ++I) if(Heat>=Thresholds[I]) WantedLevel=I+1;
    if (WantedLevel>FMath::Max(Was,1)) PalmClips::Mark(TEXT("chase"),12.f);
    WitnessedByPolice();
}
void AGulfCharacter::WantedNowSaid(const TCHAR* Weapon, int32 Was, float Had) const
{
    if (PalmWantedNow::On() && (WantedLevel!=Was || Heat!=Had))
        UE_LOG(LogTemp,Display,TEXT("PALM_WANTEDNOW raise weapon=%s level %d>%d heat %.0f>%.0f frame %llu t=%.3f"),
            Weapon,Was,WantedLevel,Had,Heat,(unsigned long long)GFrameCounter,GetWorld()->GetTimeSeconds());
}
void AGulfCharacter::ReportCrime(float Amount)
{

    if (!PalmWantedNow::Rises(this)) return;

    if (IsDead() || Amount<=0) return;
    Heat=FMath::Min(350.f,Heat+Amount);
    const int32 Was=WantedLevel;
    for(int32 I=0; I<UE_ARRAY_COUNT(Thresholds); ++I) if(Heat>=Thresholds[I]) WantedLevel=I+1;
    if (WantedLevel>FMath::Max(Was,1)) PalmClips::Mark(TEXT("chase"),12.f);        // from two stars on: they come out of their cars
    WitnessedByPolice();
}
float AGulfCharacter::TakeDamage(float Damage,const FDamageEvent& Event,AController* Source,AActor* Causer)
{
    if (IsDead() || Damage<=0) return 0.f;
    const float Applied=Super::TakeDamage(Damage,Event,Source,Causer);
    if (Applied>0.f && LoungeRest.Active()) LoungeRest.Abort(*this);
    const float Absorbed=FMath::Min(Armor,Applied); Armor-=Absorbed;
    Health=FMath::Max(0.f,Health-Applied+Absorbed);
    if (IsDead())
    {
        StowHandTools();
        CloseParachute();
        bFiring=false; EndAim(); bWheel=false;
        CloseWeaponWheel(TEXT("dead"));
        if (!FPalmMelee::HeroDown(*this, Damage, Event, Causer))
        {
            GetCharacterMovement()->DisableMovement();
            Outfit->SetRelativeRotation(FRotator(0,0,-65.f));
            Motion.Suspend(GetMesh());
        }
        DeathEnds=GetWorld()->GetTimeSeconds()+4.2;
        Feedback(TEXT("Blacked out"),4.2f);
        PalmClips::Mark(TEXT("down"),4.f);
        if (UPalmReact* const React=UPalmReact::Of(GetWorld())) React->Happened(GetActorLocation(),TEXT("somebody down"));
    }
    else
    {
        FPalmMelee::HeroHurt(*this, Motion, Applied, Causer);
        Wince(Applied,Causer);
    }
    return Applied;
}
void AGulfCharacter::Wince(float Applied,const AActor* Causer)
{
    FVector Shown;
    const float Still=HurtShown(Shown);
    const double Now=GetWorld()->GetTimeSeconds();
    HurtDeep=FMath::Max(Still,FMath::GetMappedRangeValueClamped(FVector2f(3.f,30.f),FVector2f(.4f,1.f),Applied));
    HurtAt=Now;
    HurtFrom=Causer && Causer!=this ? (Causer->GetActorLocation()-GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
    APlayerController* View=GetWorld()->GetFirstPlayerController();      // while he drives, the car holds it and not he
    const float Side=View ? float(FRotationMatrix(FRotator(0.,View->GetControlRotation().Yaw,0.)).GetUnitAxis(EAxis::Y)|HurtFrom) : 0.f;
    UPalmMeleeJolt::Shake(View,.4f+.9f*HurtDeep,.2f,-Side);
    if (Now>=MoanAt+.8) { MoanAt=Now; PalmAction::Sound(this,TEXT("pain_m"),.5f+.3f*HurtDeep); }
    UE_LOG(LogTemp,Display,TEXT("PALM_HURT by=%s took=%.0f health=%.0f armor=%.0f deep=%.2f side=%.1f"),
        *GetNameSafe(Causer),Applied,Health,Armor,HurtDeep,Side);
}
void AGulfCharacter::NoticeRound(const FVector& MuzzleAt, bool bContact)
{
    if (IsDead() || !IsPlayerControlled()) return;
    const FVector Relative = MuzzleAt - GetActorLocation();
    const double AtTime = GetWorld()->GetTimeSeconds();
    Incoming.Mark(AtTime, Relative.X, Relative.Y, bContact);
#if !UE_BUILD_SHIPPING
    UE_LOG(LogTemp, Display, TEXT("PALM_BEARING hit=%d yaw=%.1f t=%.3f"),
        bContact ? 1 : 0, Relative.Rotation().Yaw, AtTime);
#endif
}
float AGulfCharacter::HurtShown(FVector& From) const
{
    From=HurtFrom;
    const double Age=GetWorld()->GetTimeSeconds()-HurtAt;
    return Age>=0. && Age<.8 ? HurtDeep*FMath::Square(1.f-float(Age/.8)) : 0.f;
}
void AGulfCharacter::Arrest()
{
    if (IsDead() || WantedLevel<=0 || !IsPlayerControlled()) return;
    PalmClips::Mark(TEXT("arrest"),2.f);
    Respawn(true);
}
void AGulfCharacter::Respawn(bool bAtPolice)
{
    if (LoungeRest.Active()) LoungeRest.Abort(*this);
    ++RestartCount;
    EndBoardWalk(TEXT("respawn"));
    CloseParachute();
    Heat=0; WantedLevel=0; bSearching=false; DeathEnds=0; ReloadEnds=0; WantsCarUntil=0; HipUntil=0; ShotWaits=0; HurtAt=-10;
    Incoming = {};
    ConfirmedSlot = INDEX_NONE;
    ConfirmedAt = -10.;
    StowHandTools();
    LastThreat=-10.;
    Health=100; Armor=0; bSwimming=false; bChute=false; EndFire(); NextFire=0.; bHolstered=true;
    bSprinting=false; bWalking=false; bHolsterKeyDown=false; bWheel=false;
    CloseWeaponWheel(TEXT("respawn")); bGrenadeHand=false;
    UnCrouch(); EndAim(); UpdateSpeed(); RefitEquipment();
    FPalmMelee::HeroUp(*this, Motion);
    Outfit->SetRelativeRotation(FRotator::ZeroRotator);
    GetCharacterMovement()->GravityScale=2.05f;
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    const FPalmMapRecord& Map=PalmMap::Of(GetWorld());
    const FVector Where=bAtPolice?Map.Police:Map.Clinic;
    SetActorLocation(PalmAction::Floor(GetWorld(),Where,94.f,this),false,nullptr,ETeleportType::TeleportPhysics);
    GetCharacterMovement()->StopMovementImmediately();
    Motion.Displaced();
    ReleaseMotionCommand();
    if (bAtPolice) Cash=FMath::Max(0,Cash-60);
    Feedback(bAtPolice?TEXT("Released at the station"):TEXT("Discharged from the clinic"),3.f);
}
void AGulfCharacter::AddPickup(FName Item)
{
    Motion.Gesture(TEXT("Pickup"));
    if (Item==TEXT("medkit")) { Health=FMath::Min(100.f,Health+45); Feedback(TEXT("First-aid kit")); }
    else if (Item==TEXT("vest")) { Armor=FMath::Min(100.f,Armor+50); Feedback(TEXT("Armor +50")); }
    else if (Item==TEXT("cash")) { Cash+=25; Feedback(TEXT("+$25")); }
    else
    {
        for (int32 I=0; I<PalmArmory::Guns; ++I)
            if (PalmArmory::Has(OwnedArms,I))
            {
                const int32 Limit=PalmArmory::Stock[PalmArmory::RowFor(I)].Limit;
                if (Reserves[I]<Limit) Reserves[I]=FMath::Min(Limit,Reserves[I]+8);
            }
        if (Grenades<PalmArmory::Stock[PalmArmory::Grenade].Limit) ++Grenades;
        Feedback(TEXT("Ammo restocked"));
    }
    PalmAction::Sound(this,Item==TEXT("cash")?TEXT("cash"):TEXT("pickup"),.7f);
}
float AGulfCharacter::GetEscapeLeft() const
{
    if (!bSearching || WantedLevel<=0) return -1.f;
    return FMath::Max(0.f,ClearTime(FMath::Max(WantedLevel,LostLevel))-float(GetWorld()->GetTimeSeconds()-SeenAt));
}
void AGulfCharacter::StarsGoDown()
{
    if (IsDead() || WantedLevel<=0) return;
    const double Now=GetWorld()->GetTimeSeconds();
    bSearching=Now-SeenAt>3.;
    if (!bSearching) LostLevel=WantedLevel;
    const int32 From=FMath::Max(WantedLevel,LostLevel);
    if (Now-SeenAt>ClearTime(From)) { Heat=0; WantedLevel=LostLevel=0; bSearching=false; Feedback(TEXT("You lost them")); return; }
    if (!bSearching || CVarStarSteps.GetValueOnGameThread()==0) return;
    const int32 Left=FMath::Max(1,From-FMath::FloorToInt32((Now-SeenAt-3.)*From/(ClearTime(From)-3.)));
    if (Left>=WantedLevel) return;
    UE_LOG(LogTemp,Display,TEXT("PALM_STARS down from=%d to=%d hidden=%.1f t=%.2f"),WantedLevel,Left,Now-SeenAt,Now);
    WantedLevel=Left; Heat=Thresholds[Left-1];
}
void AGulfCharacter::Tick(float Dt)
{
    Super::Tick(Dt);
    if (LoungeRest.Active())
    {
        LoungeRest.Tick(*this,Dt);
        return;
    }
    const double Now=GetWorld()->GetTimeSeconds();
    if (bStarterPending && IsPlayerControlled())
    {
        if (const auto* Store = FPalmArmory::Find(GetWorld()))
        {
            // A separate, opt-in practice entry. Normal starts still buy
            // the bundle over the counter. Never force a swing or a reset.
            const bool Demo = Store->Exhibit && FParse::Param(FCommandLine::Get(), TEXT("PalmMantisStart"));
            const bool Visit=!Demo && FParse::Param(FCommandLine::Get(),TEXT("PalmRangeStart"));
            const bool SU7=FParse::Param(FCommandLine::Get(),TEXT("PalmSU7Start"));
            const bool Garage=!Demo && !Visit && (SU7 || FParse::Param(FCommandLine::Get(),TEXT("PalmCalimaStart")));
            const bool Lounge=!Demo && !Visit && !Garage && FParse::Param(FCommandLine::Get(),TEXT("PalmLoungeStart"));
            if ((!Demo && !Visit && !Garage && !Lounge) || CanHoldWheel())
            {
                bStarterPending = false;
                if (FParse::Param(FCommandLine::Get(), TEXT("PalmStarterKit")))
                {
                    OwnedArms = 1;
                    Grenades = 0;
                    for (int32 I = 1; I < PalmArmory::Guns; ++I) Clips[I] = Reserves[I] = 0;
                    if (Slot || bGrenadeHand) SelectSlot(0);
                    UE_LOG(LogTemp, Display, TEXT("PALM_STORE start light=1 mask=%u cash=%d"), OwnedArms, Cash);
                }
                if (Lounge)
                {
                    // In the clear strip between the counter and practice bays. Use
                    // the surveyed shop floor rather than a street or absolute Z.
                    const FVector Start=Store->Frame.TransformPosition(FVector(-143.,-148.,111.));
                    const FRotator Face=Store->Frame.TransformVectorNoScale(FVector(-.035,-1.,0.)).Rotation();
                    if (TeleportTo(Start,Face))
                    {
                        GetCharacterMovement()->StopMovementImmediately();
                        GetController()->SetControlRotation(FRotator(-10.,Face.Yaw,0.));
                        // This entrance is for the seats, not the live lane.
                        // Keep the loadout and start with both hands free.
                        bFirstPerson=true;
                        StowHandTools();
                        EndFire();
                        Slot=0;
                        bGrenadeHand=false;
                        bHolstered=true;
                        ReloadEnds=0.;
                        EndAim();
                        Arrival = EPalmFirstStop::Window;
                        UE_LOG(LogTemp,Display,TEXT("PALM_LOUNGE visit at=%s first=1 stowed=%d"),
                            *GetActorLocation().ToString(),int32(GetEquippedSlot()==0));
                    }
                }
                if (Garage)
                {
                    bool bAtDoor=false;
                    for (TActorIterator<APalmVehicle> It(GetWorld()); It; ++It)
                    {
                        if (SU7 ? It->GetBodyKey()!=TEXT("old:SU7") : !It->ActorHasTag(TEXT("Calima"))) continue;
                        const FVector Door=It->DriversDoor();
                        const FVector Out=-It->GetActorRightVector();
                        const FRotator Face=(-Out).Rotation();
                        const FVector Here=Door+Out*86.+FVector::UpVector*(GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+7.f);
                        if (TeleportTo(Here,Face))
                        {
                            GetCharacterMovement()->StopMovementImmediately();
                            GetController()->SetControlRotation(Face);
                            bFirstPerson=false;
                            Arrival = EPalmFirstStop::Garage;
                            bAtDoor=true;
                        }
                        break;
                    }
                    UE_LOG(LogTemp,Display,TEXT("PALM_CALIMA visit door=%d at=%s"),int32(bAtDoor),*GetActorLocation().ToString());
                }
                if (Visit && Store->Target[1].IsValid())
                {
                    // Offset from the real centre lane. The surveyed deck
                    // height is set by the tenant when its floor is fitted.
                    const double Across=Store->Frame.InverseTransformPosition(
                        Store->Target[1]->GetComponentLocation()).Y;
                    const FVector Start=Store->Frame.TransformPosition(FVector(-567.,Across,134.));
                    const FRotator Facing=Store->Frame.TransformVectorNoScale(-FVector::ForwardVector).Rotation();
                    if (TeleportTo(Start,Facing))
                    {
                        GetCharacterMovement()->StopMovementImmediately();
                        GetController()->SetControlRotation(Facing);
                        bFirstPerson=true;
                        SelectSlot(0);
                        Arrival = EPalmFirstStop::Range;
                        UE_LOG(LogTemp,Display,TEXT("PALM_BAYS visit lane=2 online=%d first=%d cash=%d"),
                            int32(Store->OnLine(GetActorLocation())),int32(bFirstPerson),Cash);
                    }
                }
                if (Demo)
                {
                    // In the marked practice view, line up the physical swing
                    // with the join. Orbit only the camera so the player's
                    // shoulder clears both halves. The ordinary tour keeps
                    // its broadside view of the full track and off-axis hit.
                    const bool bBadgeView = FParse::Param(FCommandLine::Get(), TEXT("PalmBadgeView"));
                    const FRotator Face(0.,1.,0.);
                    const FVector Stance(3128., bBadgeView ? 5156. : 5076., 212.);
                    if (TeleportTo(Stance, Face))
                    {
                        GetCharacterMovement()->StopMovementImmediately();
                        GetController()->SetControlRotation(bBadgeView ? FRotator(-3.,-38.,0.) : Face);
                        OwnedArms |= PalmArmory::BeanBit;
                        if (!BeanGrip) ToggleBean();
                        Arrival = EPalmFirstStop::Exhibit;
                        UE_LOG(LogTemp,Display,TEXT("PALM_RIFT practice at=%s equipped=%d cash=%d"),
                            *GetActorLocation().ToCompactString(),int32(BeanGrip.IsValid()),Cash);
                    }
                }
            }
        }
    }
    if ((BeanGrip || bBlade) && (!IsPlayerControlled() || IsDead() || bBailout || bSwimming || BoardCar.IsValid() || BoardPace!=0))
        StowHandTools();
    if (ShopRow != INDEX_NONE && !FPalmArmory::CanTrade(*this)) FPalmArmory::Leave(*this, false);
    if (!IsPlayerControlled() || IsDead() || bBailout || bSwimming || BoardCar.IsValid() || BoardPace!=0)
        Volley.Cancel();
    TickToss(Now);
    EaseAim(Dt);
    if (bFirstPerson && !bBailout && !bSwimming && Equipment->GetAttachParent()==Camera)
        FitFirstPerson();
    if (IsDead() || !IsPlayerControlled()) { JumpIn = 0.f; JumpAsks = 0; }
    if (IsDead()) { EndBoardWalk(TEXT("dead")); ReleaseMotionCommand(); if (Now>=DeathEnds && IsPlayerControlled()) Respawn(false); return; }
    StarsGoDown();
    // Six seconds out of the fire and he gets his breath back, but only half of him: the rest is for the first-aid kits and the ice cream.
    if (Health<50.f && Now>=HurtAt+6.) Health=FMath::Min(50.f,Health+6.f*Dt);
    if (!IsPlayerControlled()) { EndFire(); ReleaseMotionCommand(); return; }
    if (SpeedPlan != UPalmMotionLibrary::ActivePlanIndex()) UpdateSpeed();
    UpdateWater();
    UCharacterMovementComponent* Movement = GetCharacterMovement();
    const bool bGrounded = Movement->IsMovingOnGround();
    Movement->MaxAcceleration = bGrounded ? 900.f : 1100.f;
    if (JumpIn > 0.f && (JumpIn -= Dt) <= 0.f) { JumpIn = 0.f; JumpAsks = 3; }
    if (JumpAsks > 0)
    {
        --JumpAsks;
        if (!bGrounded || bSwimming || bBailout || BoardPace != 0) JumpAsks = 0;
        else Jump();
    }
    PalmLoco2A::Momentum(*this, Dt);
    PalmRun2SeamB::Limit(*this, Dt);
    PalmRun2Game::Tick(*this, Dt);
    if (bGrounded)
    {

        Movement->RotationRate.Yaw = FMath::GetMappedRangeValueClamped(
            FVector2D(155.f, 690.f), FVector2D(480.f, 265.f), GetVelocity().Size2D());
    }
    else
    {
        Movement->RotationRate.Yaw = 480.f;
    }
    if (WantsCarUntil > 0.)
    {
        WaitForDoor();
        if (!IsActorTickEnabled() || !IsPlayerControlled()) return;
    }
    if (BoardPace != 0)
    {

        UpdateBoardWalk(Dt);
        if (!IsActorTickEnabled()) return;
    }
    UpdateEquipmentPose(Dt);
    ApplyMotionCommand();
    PalmGait::Measure(*this, Dt);
    if (bBailout) UpdateParachute(Dt);

    GGroundTicks = bGrounded ? GGroundTicks + 1 : 0;
    if (GGroundTicks >= 15) GFallsInARow = 0;
    if (const FPalmMapRecord& Map=PalmMap::Of(GetWorld()); GetActorLocation().Z<Map.FallOutZ)
    {
        Respawn(false);
        GGroundTicks = 0;
        if (Map.bFallStop && ++GFallsInARow>=2)
        {
            SetActorLocation(PalmAction::Floor(GetWorld(),Map.Start,94.f,this),false,nullptr,ETeleportType::TeleportPhysics);
            if (GFallsInARow>=3) { GetCharacterMovement()->SetMovementMode(MOVE_Flying); GetCharacterMovement()->StopMovementImmediately(); }
            UE_LOG(LogTemp,Warning,TEXT("PALM_MAP fall_stop falls_in_a_row=%d put=start at=(%.0f,%.0f,%.0f) held=%d"),GFallsInARow,
                GetActorLocation().X,GetActorLocation().Y,GetActorLocation().Z,GFallsInARow>=3?1:0);
        }
        return;
    }
    if (ReloadEnds>0. && Now>=ReloadEnds)
    {
        const int32 Count=FMath::Min(Arsenal[Slot].Capacity-Clips[Slot],Reserves[Slot]);
        Clips[Slot]+=Count; Reserves[Slot]-=Count; ReloadEnds=0.;
        if (Slot>=PalmArmory::Classics)
            UE_LOG(LogTemp,Display,TEXT("PALM_EXTRA reload=%s moved=%d left=%d reserve=%d t=%.3f"),
                Arsenal[Slot].Id,Count,Clips[Slot],Reserves[Slot],Now);
    }
    if (const uint8 Waited=ShotWaits) { ShotWaits=0; if (Waited==2) ThrowGrenade(); else FireOnce(); }
    else if ((bFiring && FPalmBurstClock::Automatic(Slot)) || (Slot==PalmArmory::Triple && Volley.Tail>0)) FireOnce();
    if (bHipFire && Now>HipUntil) { bHipFire=false; UpdateView(); UpdateSpeed(); }
}
