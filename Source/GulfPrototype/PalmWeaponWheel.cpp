#include "PalmWeaponWheel.h"
#include "PalmPierArms.h"
#include "PalmArmoryStock.h"
#include "GulfCharacter.h"
#include "GulfHUD.h"
#include "PalmAction.h"
#include "PalmController.h"
#include "PalmText.h"
#include "Algo/Sort.h"
#include "Application/SlateApplicationBase.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RawIndexBuffer.h"
#include "Rendering/SlateRenderer.h"
#include "Rendering/PositionVertexBuffer.h"
#include "StaticMeshResources.h"
#include "TextureResource.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif

DEFINE_LOG_CATEGORY(LogPalmWheel);

namespace
{
TAutoConsoleVariable<int32> CVarPalmWeaponWheel(TEXT("palm.WeaponWheel"), 1,
    TEXT("The weapon wheel. 1 = Tab or X held opens a wheel of eight sectors in slow motion, the mouse picks, letting go takes; ")
    TEXT("the launcher loads by itself, shows a reticle and its rocket flies to the point the camera's centre looks at. ")
    TEXT("0 = the game as it was: Tab freezes him and shows a text line, the launcher fires from his chest parallel to the view."),
    ECVF_Default);
bool GStartRead = false;

TAutoConsoleVariable<float> CVarPalmArmingCm(TEXT("palm.ArmingCm"), 150.f,
    TEXT("The launcher's arming distance in cm (with palm.WeaponWheel 1). Within it of the muzzle a rocket does not burst on a walker ")
    TEXT("(a pawn that is not a vehicle): it flies on through the launch point to the aimed point, which is found as if that walker ")
    TEXT("were not there. Walls, the ground, cars and everything further away burst it as before. 0 = none: the launcher as it was."),
    ECVF_Default);
bool GArmingRead = false;

TAutoConsoleVariable<int32> CVarPalmWheelFix(TEXT("palm.WheelFix"), 3,
    TEXT("The weapon wheel's small repairs, a sum of bits. 1 = a mouse push made in the very frame in which the wheel's key is let go and ")
    TEXT("the left button is clicked counts (it was lost and the old item fired). 2 = the key digits stand on small tabs on the rim, in the ")
    TEXT("middle of their sector, and the medallion has a thin lighter rim line. 0 = the wheel as it was."),
    ECVF_Default);
bool GFixRead = false;

bool GHolds = false;
float GNoted = 1.f;
TWeakObjectPtr<UWorld> GHeldWorld;

float Dilation(const UWorld* World) { return World ? UGameplayStatics::GetGlobalTimeDilation(World) : 1.f; }
}

bool FPalmWeaponWheel::Enabled()
{
    if (!GStartRead)
    {
        GStartRead = true;
        int32 Value = GetDefault<UPalmWeaponSettings>()->WheelDefault;
        const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmWeaponWheel="), Value);
        CVarPalmWeaponWheel->Set(Value != 0 ? 1 : 0, bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        UE_LOG(LogPalmWheel, Log, TEXT("PALM_WHEEL start value=%d from=%s now=%d"), Value != 0 ? 1 : 0,
            bLine ? TEXT("command-line") : TEXT("config"), CVarPalmWeaponWheel.GetValueOnGameThread());
        ArmingCm();
        Fix();
    }
    return CVarPalmWeaponWheel.GetValueOnGameThread() != 0;
}

float FPalmWeaponWheel::ArmingCm()
{
    if (!GArmingRead)
    {
        GArmingRead = true;
        float Value = GetDefault<UPalmWeaponSettings>()->ArmingCm;
        const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmArmingCm="), Value);
        Value = FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.f, 1000.f) : 0.f;
        CVarPalmArmingCm->Set(Value, bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);

        UE_LOG(LogPalmWheel, Log, TEXT("PALM_ARMING start cm=%.1f from=%s now=%.1f"), Value, bLine ? TEXT("command-line") : TEXT("config"),
            CVarPalmArmingCm.GetValueOnGameThread());
    }
    const float Now = CVarPalmArmingCm.GetValueOnGameThread();
    return FMath::IsFinite(Now) ? FMath::Clamp(Now, 0.f, 1000.f) : 0.f;
}

int32 FPalmWeaponWheel::Fix()
{
    if (!GFixRead)
    {
        GFixRead = true;
        int32 Value = GetDefault<UPalmWeaponSettings>()->WheelFix;
        const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmWheelFix="), Value);
        Value &= 3;
        CVarPalmWheelFix->Set(Value, bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        UE_LOG(LogPalmWheel, Log, TEXT("PALM_WFIX start value=%d from=%s now=%d"), Value, bLine ? TEXT("command-line") : TEXT("config"),
            CVarPalmWheelFix.GetValueOnGameThread());
    }
    return CVarPalmWheelFix.GetValueOnGameThread() & 3;
}

void FPalmWeaponWheel::Slow(UWorld* World)
{
    if (!World || GHolds) return;
    GNoted = Dilation(World);
    GHolds = true;
    GHeldWorld = World;
    UGameplayStatics::SetGlobalTimeDilation(World, FMath::Clamp(GetDefault<UPalmWeaponSettings>()->SlowMotion, .05f, 1.f));
}

void FPalmWeaponWheel::Restore(UWorld* World, const TCHAR* Why)
{
    if (!GHolds) return;
    GHolds = false;
    UWorld* Held = GHeldWorld.Get();
    const float Found = Dilation(Held);
    if (Held) UGameplayStatics::SetGlobalTimeDilation(Held, GNoted);
    UE_LOG(LogPalmWheel, Log, TEXT("PALM_WHEEL time frame=%llu why=%s dilation %.4f -> %.4f"), (unsigned long long)GFrameCounter,
        Why ? Why : TEXT("?"), Found, Dilation(Held));
}

void FPalmWeaponWheel::Guard(UWorld* World, bool bWheelOpen)
{
    if (GHolds && (!bWheelOpen || GHeldWorld.Get() != World)) Restore(World, TEXT("guard"));
}

bool FPalmWeaponWheel::Holds() { return GHolds; }
float FPalmWeaponWheel::Noted() { return GNoted; }

void FPalmWeaponWheel::Open(UWorld* World, int32 InHand)
{
    const float Before = Dilation(World);
    bOpen = true;
    Highlight = FMath::Clamp(InHand, 0, Sectors - 1);
    Pointer = FVector2D::ZeroVector;
    Pending = FVector2D::ZeroVector;
    bPointing = false;
    bRelease = false;
    KeyUpFrames = 0;
    ++Opens;
    OpenedReal = World ? World->GetRealTimeSeconds() : 0.;
    ClosedReal = -1.;
    Slow(World);
    UE_LOG(LogPalmWheel, Log, TEXT("PALM_WHEEL open frame=%llu hand=%d dilation %.4f -> %.4f"), (unsigned long long)GFrameCounter, InHand,
        Before, Dilation(World));
}

void FPalmWeaponWheel::Close(UWorld* World, const TCHAR* Why, bool bFade)
{
    if (!bOpen) return;
    AlphaAtClose = bFade ? Alpha(World) : 0.f;
    bOpen = false;
    bRelease = false;
    Pending = FVector2D::ZeroVector;
    ClosedFrame = GFrameCounter;
    ++Closes;
    LastClose = Why ? Why : TEXT("?");
    ClosedReal = bFade && World ? World->GetRealTimeSeconds() : -1.;
    const float Before = Dilation(World);
    Restore(World, Why);
    UE_LOG(LogPalmWheel, Log, TEXT("PALM_WHEEL close frame=%llu why=%s highlight=%d dilation %.4f -> %.4f"),
        (unsigned long long)GFrameCounter, *LastClose, Highlight, Before, Dilation(World));
}

float FPalmWeaponWheel::Alpha(const UWorld* World) const
{
    if (!World) return 0.f;
    const float Fade = FMath::Clamp(GetDefault<UPalmWeaponSettings>()->FadeSeconds, .01f, .15f);
    const double Now = World->GetRealTimeSeconds();
    if (bOpen) return FMath::Clamp(.4f + .6f * float((Now - OpenedReal) / Fade), 0.f, 1.f);
    if (ClosedReal < 0.) return 0.f;
    return AlphaAtClose * .6f * FMath::Clamp(1.f - float((Now - ClosedReal) / Fade), 0.f, 1.f);
}

void FPalmWeaponWheel::AddMouse(float X, float Y)
{
    if (!bOpen || !FMath::IsFinite(X) || !FMath::IsFinite(Y)) return;
    Pending.X = FMath::Clamp(Pending.X + double(X), -1.e6, 1.e6);
    Pending.Y = FMath::Clamp(Pending.Y + double(Y), -1.e6, 1.e6);
}

void FPalmWeaponWheel::Commit()
{
    const FVector2D Move = Pending;
    Pending = FVector2D::ZeroVector;
    if (!bOpen || Move.IsZero()) return;
    const UPalmWeaponSettings* Set = GetDefault<UPalmWeaponSettings>();
    const float Radius = FMath::Max(.5f, Set->PointerRadius);
    Pointer += Move;
    if (Pointer.SizeSquared() > Radius * Radius) Pointer = Pointer.GetSafeNormal() * Radius;
    const bool bWas = bPointing;
    bPointing = Pointer.Size() > FMath::Clamp(Set->DeadZone, 0.f, Radius * .9f);
    if (!bPointing) return;
    const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Pointer.X, Pointer.Y));

    if (bWas && FMath::Abs(FMath::FindDeltaAngleDegrees(Highlight * 45.f, Angle)) <= 26.f) return;
    Highlight = ((FMath::RoundToInt(Angle / 45.f) % Sectors) + Sectors) % Sectors;
}

void FPalmWeaponWheel::Step(int32 Direction)
{
    if (!bOpen) return;
    Highlight = ((Highlight + Direction) % Sectors + Sectors) % Sectors;
    Pointer = FVector2D::ZeroVector;
    Pending = FVector2D::ZeroVector;
    bPointing = false;
}

void FPalmWeaponWheel::Jump(int32 Sector)
{
    if (!bOpen) return;
    Highlight = FMath::Clamp(Sector, 0, Sectors - 1);
    Pointer = FVector2D::ZeroVector;
    Pending = FVector2D::ZeroVector;
    bPointing = false;
}

namespace
{
APlayerController* ProbeController(const UObject* WorldContext)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    return World ? World->GetFirstPlayerController() : nullptr;
}
}

bool UPalmInputProbe::Key(const UObject* WorldContext, FName KeyName, int32 Event)
{
    APlayerController* PC = ProbeController(WorldContext);
    const FKey TheKey(KeyName);
    if (!PC || !TheKey.IsValid() || TheKey.IsAnalog()) return false;
    auto Send = [PC, &TheKey](EInputEvent What)
    {
        const FInputKeyEventArgs Args = FInputKeyEventArgs::CreateSimulated(TheKey, What, What == IE_Released ? 0.f : 1.f, 0);
        PC->InputKey(Args);
    };
    switch (Event)
    {
    case 0: Send(IE_Pressed); break;
    case 1: Send(IE_Released); break;
    case 2: Send(IE_Repeat); break;
    case 3: Send(IE_Pressed); Send(IE_Released); break;
    default: return false;
    }
    return true;
}

bool UPalmInputProbe::Mouse(const UObject* WorldContext, float X, float Y)
{
    APlayerController* PC = ProbeController(WorldContext);
    if (!PC) return false;
    if (X != 0.f) PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX, IE_Axis, X, 1));
    if (Y != 0.f) PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseY, IE_Axis, Y, 1));
    return true;
}

bool UPalmInputProbe::IsDown(const UObject* WorldContext, FName KeyName)
{
    const APlayerController* PC = ProbeController(WorldContext);
    const FKey TheKey(KeyName);
    return PC && TheKey.IsValid() && PC->IsInputKeyDown(TheKey);
}

AActor* UPalmInputProbe::TestBlock(const UObject* WorldContext, FVector Center, float Yaw, FVector Size)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!World || !Cube) return nullptr;
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AStaticMeshActor* Block = World->SpawnActor<AStaticMeshActor>(Center, FRotator(0.f, Yaw, 0.f), Spawn);
    if (!Block) return nullptr;
    UStaticMeshComponent* Shape = Block->GetStaticMeshComponent();
    Shape->SetMobility(EComponentMobility::Movable);
    Shape->SetStaticMesh(Cube);
    Shape->SetWorldScale3D(Size / 100.);
    Shape->SetCollisionProfileName(TEXT("BlockAll"));
    return Block;
}

struct FPalmWheelArt
{
    float Scale = 0.f;
    int32 Half = 0;
    float Inner = 0.f, Outer = 0.f, Pop = 0.f, Disc = 0.f;
    UTexture2D* Ring = nullptr;
    bool bRimArt = false;
    UTexture2D* Rim = nullptr;
    UTexture2D* Tab = nullptr;
    UTexture2D* TabEdge = nullptr;
    int32 TabSize = 0;
    UTexture2D* Wedge[8] = {};
    FIntRect WedgeBox[8];
    UTexture2D* Icon[15] = {};
    FIntPoint IconSize[15];
    UTexture2D* IconHot[15] = {};
    FIntPoint IconHotSize[15];
    UTexture2D* Dot = nullptr;
    int32 DotSize = 0;
    UTexture2D* Reticle = nullptr;
    UTexture2D* ReticleHalo = nullptr;
    int32 ReticleSize = 0;
};

namespace
{

const FLinearColor WCream(.99f, .92f, .72f, 1), WCoral(.99f, .39f, .24f, 1), WMint(.42f, .86f, .72f, 1);
const FLinearColor WDark(.018f, .034f, .046f, 1);
const TCHAR* const IconIds[8] = {TEXT(""), TEXT("pistol"), TEXT("revolver"), TEXT("smg"), TEXT("rifle"), TEXT("shotgun"), TEXT("rpg"), TEXT("grenade")};

UTexture2D* MaskTexture(int32 W, int32 H, const TArray<float>& Coverage)
{
    if (W <= 0 || H <= 0 || Coverage.Num() < W * H) return nullptr;
    UTexture2D* Texture = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
    if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0) return nullptr;
    Texture->SRGB = false;
    Texture->Filter = TF_Bilinear;
    Texture->AddressX = TA_Clamp;
    Texture->AddressY = TA_Clamp;
    Texture->NeverStream = true;
    FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
    if (uint8* Data = static_cast<uint8*>(Mip.BulkData.Lock(LOCK_READ_WRITE)))
    {
        for (int32 I = 0; I < W * H; ++I)
        {
            Data[I * 4 + 0] = 255; Data[I * 4 + 1] = 255; Data[I * 4 + 2] = 255;
            Data[I * 4 + 3] = uint8(FMath::Clamp(Coverage[I], 0.f, 1.f) * 255.f + .5f);
        }
    }
    Mip.BulkData.Unlock();
    Texture->UpdateResource();
    return Texture;
}

float WedgeCoverage(float X, float Y, int32 K, float Inner, float Outer, float Gap)
{
    const float R = FMath::Sqrt(X * X + Y * Y);
    float D = FMath::Max(Inner - R, R - Outer);
    const float Mid = K * PI / 4.f;
    const FVector2D Middle(FMath::Sin(Mid), -FMath::Cos(Mid));
    for (int32 Side = -1; Side <= 1; Side += 2)
    {
        const float A = Mid + Side * PI / 8.f;
        const FVector2D Ray(FMath::Sin(A), -FMath::Cos(A));
        FVector2D In(-Ray.Y, Ray.X);
        if (FVector2D::DotProduct(In, Middle) < 0.) In = -In;
        D = FMath::Max(D, Gap * .5f - float(X * In.X + Y * In.Y));
    }
    return FMath::Clamp(.5f - D, 0.f, 1.f);
}

float RoundBox(float X, float Y, float Cx, float Cy, float Hx, float Hy, float Radius)
{
    const float Qx = FMath::Abs(X - Cx) - (Hx - Radius), Qy = FMath::Abs(Y - Cy) - (Hy - Radius);
    return FMath::Sqrt(FMath::Square(FMath::Max(Qx, 0.f)) + FMath::Square(FMath::Max(Qy, 0.f))) + FMath::Min(FMath::Max(Qx, Qy), 0.f) - Radius;
}

void FistCoverage(int32 Size, TArray<float>& Out)
{
    Out.SetNumZeroed(Size * Size);
    const float Unit = Size * .5f;
    for (int32 Py = 0; Py < Size; ++Py) for (int32 Px = 0; Px < Size; ++Px)
    {
        const float X = (Px + .5f) / Unit - 1.f, Y = (Py + .5f) / Unit - 1.f;
        float Body = RoundBox(X, Y, 0.f, .10f, .60f, .44f, .20f);
        for (int32 F = 0; F < 4; ++F)
            Body = FMath::Min(Body, RoundBox(X, Y, -.455f + F * .303f, -.36f - (F == 1 || F == 2 ? .05f : 0.f), .135f, .30f, .125f));
        Body = FMath::Min(Body, RoundBox(X, Y, -.04f, .74f, .40f, .24f, .08f));
        const float Thumb = RoundBox(X, Y, .13f, .06f, .50f, .165f, .16f);
        const float D = FMath::Min(FMath::Max(Body, .075f - Thumb), Thumb);
        Out[Py * Size + Px] = FMath::Clamp(.5f - D * Unit, 0.f, 1.f);
    }
}

template<typename TIndices>
bool ProjectMask(const TArray<FVector2f>& Flat, const TIndices& Indices, const FBox2f& Area,
    int32 MaxW,int32 MaxH,TArray<float>& Out,FIntPoint& Size)
{
    const int32 Points = Flat.Num();
    const FVector2f Span = Area.GetSize();
    if (Span.X < KINDA_SMALL_NUMBER || Span.Y < KINDA_SMALL_NUMBER) return false;
    const float Fit = FMath::Min((MaxW - 2) / Span.X, (MaxH - 2) / Span.Y);
    Size = FIntPoint(FMath::Clamp(FMath::CeilToInt(Span.X * Fit) + 2, 3, MaxW), FMath::Clamp(FMath::CeilToInt(Span.Y * Fit) + 2, 3, MaxH));
    constexpr int32 Sub = 3;
    const int32 SW = Size.X * Sub, SH = Size.Y * Sub;
    TArray<uint8> Fine;
    Fine.SetNumZeroed(SW * SH);
    const float Zoom = Fit * Sub;
    const FVector2f Origin = Area.Min - FVector2f(1.f / Fit, 1.f / Fit);
    for (int32 T = 0; T + 2 < Indices.Num(); T += 3)
    {
        const uint32 Ia = Indices[T], Ib = Indices[T + 1], Ic = Indices[T + 2];
        if (Ia >= uint32(Points) || Ib >= uint32(Points) || Ic >= uint32(Points)) continue;
        const FVector2f A = (Flat[Ia] - Origin) * Zoom, B = (Flat[Ib] - Origin) * Zoom, C = (Flat[Ic] - Origin) * Zoom;
        const float Twice = (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
        const int32 X0 = FMath::Clamp(FMath::FloorToInt(FMath::Min3(A.X, B.X, C.X)), 0, SW - 1), X1 = FMath::Clamp(FMath::CeilToInt(FMath::Max3(A.X, B.X, C.X)), 0, SW - 1);
        const int32 Y0 = FMath::Clamp(FMath::FloorToInt(FMath::Min3(A.Y, B.Y, C.Y)), 0, SH - 1), Y1 = FMath::Clamp(FMath::CeilToInt(FMath::Max3(A.Y, B.Y, C.Y)), 0, SH - 1);
        if (FMath::Abs(Twice) < 1e-6f)
        {

            continue;
        }
        const float Sign = Twice > 0.f ? 1.f : -1.f;
        for (int32 Y = Y0; Y <= Y1; ++Y) for (int32 X = X0; X <= X1; ++X)
        {
            const float Px = X + .5f, Py = Y + .5f;
            const float E0 = ((B.X - A.X) * (Py - A.Y) - (B.Y - A.Y) * (Px - A.X)) * Sign;
            const float E1 = ((C.X - B.X) * (Py - B.Y) - (C.Y - B.Y) * (Px - B.X)) * Sign;
            const float E2 = ((A.X - C.X) * (Py - C.Y) - (A.Y - C.Y) * (Px - C.X)) * Sign;
            if (E0 >= -.01f && E1 >= -.01f && E2 >= -.01f) Fine[Y * SW + X] = 1;
        }
    }
    Out.SetNumZeroed(Size.X * Size.Y);
    int32 Filled = 0;
    for (int32 Y = 0; Y < Size.Y; ++Y) for (int32 X = 0; X < Size.X; ++X)
    {
        int32 Sum = 0;
        for (int32 J = 0; J < Sub; ++J) for (int32 I = 0; I < Sub; ++I) Sum += Fine[(Y * Sub + J) * SW + X * Sub + I];
        Out[Y * Size.X + X] = Sum / float(Sub * Sub);
        Filled += Sum > 0 ? 1 : 0;
    }
    return Filled > 8;
}

bool AnnexCoverage(int32 Slot,int32 MaxW,int32 MaxH,TArray<float>& Out,FIntPoint& Size)
{
    TArray<FVector2f> Flat;
    if (!PalmPierArms::Profile(Slot,Flat)) return false;
    FBox2f Area(ForceInit);
    TArray<uint32> Indices;
    Indices.Reserve(Flat.Num());
    for (int32 K=0;K<Flat.Num();++K) { Area += Flat[K]; Indices.Add(uint32(K)); }
    return ProjectMask(Flat,Indices,Area,MaxW,MaxH,Out,Size);
}

bool MeshCoverage(UStaticMesh* Mesh, const FString& Turns, int32 MaxW, int32 MaxH, TArray<float>& Out, FIntPoint& Size)
{
    if (!Mesh) return false;
#if WITH_EDITOR
    if (Mesh->IsCompiling())
    {
        UStaticMesh* One[] = {Mesh};
        FStaticMeshCompilingManager::Get().FinishCompilation(One);
    }
#endif
    const FStaticMeshRenderData* Data = Mesh->GetRenderData();
    if (!Data || Data->LODResources.Num() == 0) return false;
    const FStaticMeshLODResources& LOD = Data->LODResources[0];
    const FPositionVertexBuffer& Positions = LOD.VertexBuffers.PositionVertexBuffer;

    if (FPlatformProperties::RequiresCookedData() && (!Positions.GetAllowCPUAccess() || !LOD.IndexBuffer.GetAllowCPUAccess())) return false;
    const int32 Points = Positions.GetNumVertices();
    const FIndexArrayView Indices = LOD.IndexBuffer.GetArrayView();
    if (Points < 3 || Indices.Num() < 3) return false;
    FBox3f Box(ForceInit);
    for (int32 I = 0; I < Points; ++I) Box += Positions.VertexPosition(I);
    const FVector3f Extent = Box.GetSize();
    int32 Order[3] = {0, 1, 2};
    Algo::Sort(Order, [&Extent](int32 A, int32 B) { return Extent[A] > Extent[B]; });
    const int32 AxisU = Order[0], AxisV = Order[1];

    float M00 = 1, M01 = 0, M10 = 0, M11 = 1;
    for (const TCHAR Letter : Turns)
    {
        if (Letter == 'X') { M00 = -M00; M01 = -M01; }
        else if (Letter == 'Y') { M10 = -M10; M11 = -M11; }
        else if (Letter == 'R') { const float A = M00, B = M01; M00 = -M10; M01 = -M11; M10 = A; M11 = B; }
    }
    TArray<FVector2f> Flat;
    Flat.SetNumUninitialized(Points);
    FBox2f Area(ForceInit);
    for (int32 I = 0; I < Points; ++I)
    {
        const FVector3f P = Positions.VertexPosition(I);
        const float U = P[AxisU], V = -P[AxisV];
        Flat[I] = FVector2f(M00 * U + M01 * V, M10 * U + M11 * V);
        Area += Flat[I];
    }
    return ProjectMask(Flat,Indices,Area,MaxW,MaxH,Out,Size);
}

FString TurnsFor(const TCHAR* Id)
{
    const FString Prefix = FString(Id) + TEXT(":");
    for (const FString& Entry : GetDefault<UPalmWeaponSettings>()->IconTurns)
        if (Entry.StartsWith(Prefix)) return Entry.Mid(Prefix.Len()).ToUpper();
    return FString();
}

void DrawMask(UCanvas* Canvas, UTexture2D* Texture, float X, float Y, float W, float H, const FLinearColor& Color)
{
    if (!Canvas || !Texture || !Texture->GetResource() || Color.A <= 0.f) return;
    FCanvasTileItem Tile(FVector2D(X, Y), Texture->GetResource(), FVector2D(W, H), Color);
    Tile.BlendMode = SE_BLEND_Translucent;
    Canvas->DrawItem(Tile);
}

FLinearColor Faded(FLinearColor Color, float Alpha) { Color.A *= Alpha; return Color; }

TSharedRef<FCompositeFont> WheelFont(const TCHAR* Filename)
{
    auto Font = MakeShared<FCompositeFont>(NAME_None, FPaths::ProjectContentDir() / TEXT("PalmHeat/Fonts") / Filename,
        EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    FCompositeSubFont& Cyrillic = Font->SubTypefaces.AddDefaulted_GetRef();
    Cyrillic.CharacterRanges.Add(FInt32Range::Inclusive(0x0400, 0x052F));
    Cyrillic.Typeface.AppendFont(NAME_None, FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-Regular.ttf"),
        EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    PalmText::AddHan(*Font);
    return Font;
}

void WheelText(UCanvas* Canvas, const FString& English, float X, float Y, float Pixels, const FLinearColor& Color, bool bHeading, float MaxWidth = 0.f)
{
    if (!Canvas || English.IsEmpty() || Color.A <= 0.f) return;
    const FString Value = PalmText::T(English);
    static const auto Heading = WheelFont(TEXT("Anton-Regular.ttf"));
    static const auto Body = WheelFont(TEXT("BarlowCondensed-SemiBold.ttf"));
    FSlateFontInfo Font(bHeading ? Heading : Body, FMath::Max(7.f, Pixels));
    FVector2D Size(Value.Len() * Pixels * .6f, Pixels * 1.25f);
    if (FSlateApplicationBase::IsInitialized() && FSlateApplicationBase::Get().GetRenderer())
    {
        const TSharedRef<FSlateFontMeasure> Measure = FSlateApplicationBase::Get().GetRenderer()->GetFontMeasureService();
        Size = Measure->Measure(Value, Font);
        if (MaxWidth > 0.f && Size.X > MaxWidth)
        {
            Font.Size = FMath::Max(7.f, Pixels * MaxWidth / float(Size.X));
            Size = Measure->Measure(Value, Font);
        }
    }
    FCanvasTextItem Text(FVector2D(FMath::RoundToFloat(X - Size.X * .5f), FMath::RoundToFloat(Y - Size.Y * .5f)), FText::FromString(Value), Font, Color);
    Text.Font = GEngine->GetMediumFont();
    Text.EnableShadow(FLinearColor(0, 0, 0, .55f * Color.A), FVector2D(1, 1));
    Canvas->DrawItem(Text);
}
}

void AGulfHUD::PrepareWheelArt(float S)
{
    if (!FPalmWeaponWheel::Enabled()) return;
    const bool bRimArt = (FPalmWeaponWheel::Fix() & 2) != 0;
    if (WheelArt.IsValid())
    {
        if (FMath::IsNearlyEqual(WheelArt->Scale, S, .001f) && WheelArt->bRimArt == bRimArt) return;
        if (WheelArt->bRimArt == bRimArt)
        {

            static float Asked = 0.f;
            static double AskedAt = 0.;
            const double Now = FPlatformTime::Seconds();
            if (!FMath::IsNearlyEqual(Asked, S, .001f)) { Asked = S; AskedAt = Now; return; }
            if (Now - AskedAt < .5) return;
        }
    }
    const double Began = FPlatformTime::Seconds();
    WheelArt = MakeShared<FPalmWheelArt>();
    WheelTextures.Reset();
    FPalmWheelArt& Art = *WheelArt;
    Art.Scale = S;
    Art.bRimArt = bRimArt;
    Art.Outer = FMath::RoundToFloat(234.f * S);
    Art.Inner = FMath::RoundToFloat(119.f * S);
    Art.Pop = FMath::RoundToFloat(9.f * S);
    Art.Disc = Art.Inner - FMath::RoundToFloat(7.f * S);
    const float Gap = FMath::Max(3.f, FMath::RoundToFloat(4.f * S));
    Art.Half = FMath::CeilToInt(Art.Outer + Art.Pop) + 2;
    const int32 Side = Art.Half * 2;
    TArray<float> Ring;
    Ring.SetNumZeroed(Side * Side);

    const float Hair = FMath::Max(1.5f, 1.6f * S);
    TArray<float> RimLine;
    if (bRimArt) RimLine.SetNumZeroed(Side * Side);
    TArray<float> Wedges[8];
    FIntRect Boxes[8];
    for (int32 K = 0; K < 8; ++K) { Wedges[K].SetNumZeroed(Side * Side); Boxes[K] = FIntRect(Side, Side, 0, 0); }
    for (int32 Py = 0; Py < Side; ++Py) for (int32 Px = 0; Px < Side; ++Px)
    {
        const float X = Px + .5f - Art.Half, Y = Py + .5f - Art.Half;
        const float R = FMath::Sqrt(X * X + Y * Y);

        float All = FMath::Max(FMath::Clamp(.5f - (R - Art.Outer), 0.f, 1.f) * .62f, FMath::Clamp(.5f - (R - Art.Disc), 0.f, 1.f) * .97f);
        if (R > Art.Inner - Art.Pop - 2.f)
        {

            const float Angle = FMath::Atan2(X, -Y);
            const int32 Near = ((FMath::RoundToInt(Angle / (PI / 4.f)) % 8) + 8) % 8;
            for (int32 Step = -1; Step <= 1; ++Step)
            {
                const int32 K = (Near + Step + 8) % 8;
                All = FMath::Max(All, WedgeCoverage(X, Y, K, Art.Inner, Art.Outer, Gap));
                const float Lifted = WedgeCoverage(X, Y, K, Art.Inner - FMath::RoundToFloat(3.f * S), Art.Outer + Art.Pop, Gap - 1.f);
                if (Lifted > 0.f)
                {
                    Wedges[K][Py * Side + Px] = Lifted;
                    Boxes[K].Min.X = FMath::Min(Boxes[K].Min.X, Px); Boxes[K].Min.Y = FMath::Min(Boxes[K].Min.Y, Py);
                    Boxes[K].Max.X = FMath::Max(Boxes[K].Max.X, Px + 1); Boxes[K].Max.Y = FMath::Max(Boxes[K].Max.Y, Py + 1);
                }
            }
        }
        Ring[Py * Side + Px] = All;
        if (bRimArt) RimLine[Py * Side + Px] = FMath::Clamp(.5f - (FMath::Abs(R - (Art.Outer - Hair * .5f)) - Hair * .5f), 0.f, 1.f);
    }
    Art.Ring = MaskTexture(Side, Side, Ring);
    WheelTextures.Add(Art.Ring);
    if (bRimArt)
    {
        Art.Rim = MaskTexture(Side, Side, RimLine);
        WheelTextures.Add(Art.Rim);

        const float Radius = 11.5f * S;
        Art.TabSize = FMath::CeilToInt(Radius + 1.5f) * 2;
        const int32 N = Art.TabSize;
        const float C = N * .5f;
        TArray<float> Fill, Edge;
        Fill.SetNumZeroed(N * N);
        Edge.SetNumZeroed(N * N);
        for (int32 Y = 0; Y < N; ++Y) for (int32 X = 0; X < N; ++X)
        {
            const float R = FMath::Sqrt(FMath::Square(X + .5f - C) + FMath::Square(Y + .5f - C));
            Fill[Y * N + X] = FMath::Clamp(.5f - (R - Radius), 0.f, 1.f);
            Edge[Y * N + X] = FMath::Clamp(.5f - (FMath::Abs(R - (Radius - Hair * .5f)) - Hair * .5f), 0.f, 1.f);
        }
        Art.Tab = MaskTexture(N, N, Fill);
        Art.TabEdge = MaskTexture(N, N, Edge);
        WheelTextures.Add(Art.Tab);
        WheelTextures.Add(Art.TabEdge);
    }
    for (int32 K = 0; K < 8; ++K)
    {
        const FIntRect Box = Boxes[K];
        if (Box.Width() <= 0 || Box.Height() <= 0) continue;
        TArray<float> Cut;
        Cut.SetNumUninitialized(Box.Width() * Box.Height());
        for (int32 Y = 0; Y < Box.Height(); ++Y)
            FMemory::Memcpy(&Cut[Y * Box.Width()], &Wedges[K][(Box.Min.Y + Y) * Side + Box.Min.X], Box.Width() * sizeof(float));
        Art.Wedge[K] = MaskTexture(Box.Width(), Box.Height(), Cut);
        Art.WedgeBox[K] = Box;
        WheelTextures.Add(Art.Wedge[K]);
    }

    int32 Made = 0;
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        const float Z = S * (Pass == 0 ? 1.f : 1.14f);
        const int32 IconW = FMath::RoundToInt(92.f * Z), IconH = FMath::RoundToInt(62.f * Z), LongW = FMath::RoundToInt(106.f * Z);
        UTexture2D** Icons = Pass == 0 ? Art.Icon : Art.IconHot;
        FIntPoint* Sizes = Pass == 0 ? Art.IconSize : Art.IconHotSize;
        {
            TArray<float> Fist;
            const int32 Size = FMath::RoundToInt(58.f * Z);
            FistCoverage(Size, Fist);
            Icons[0] = MaskTexture(Size, Size, Fist);
            Sizes[0] = FIntPoint(Size, Size);
            WheelTextures.Add(Icons[0]);
        }
        for (int32 K = 1; K < 15; ++K)
        {
            TArray<float> Shape;
            FIntPoint Size(0, 0);
            const bool bGrenade = K == 7;
            UStaticMesh* Mesh = K<8 ? PalmAction::EquipmentMesh(FName(*(FString(TEXT("W_")) + IconIds[K]))) : nullptr;
            const int32 BoxW = bGrenade ? FMath::RoundToInt(56.f * Z) : K >= 3 ? LongW : IconW;
            if (K<8 ? MeshCoverage(Mesh, TurnsFor(IconIds[K]), BoxW, IconH, Shape, Size) :
                AnnexCoverage(PalmArmory::Classics+K-8,BoxW,IconH,Shape,Size))
            {
                Icons[K] = MaskTexture(Size.X, Size.Y, Shape);
                Sizes[K] = Size;
                WheelTextures.Add(Icons[K]);
                Made += Pass == 0 ? 1 : 0;
            }
            else if (Pass == 0) UE_LOG(LogPalmWheel, Warning, TEXT("PALM_WHEEL art: no silhouette of W_%s (mesh %s)"), K<8?IconIds[K]:TEXT("ANNEX"), Mesh ? TEXT("loaded") : TEXT("missing"));
        }
    }
    {
        Art.DotSize = FMath::Max(6, FMath::RoundToInt(9.f * S));
        TArray<float> Dot;
        Dot.SetNumZeroed(Art.DotSize * Art.DotSize);
        const float C = Art.DotSize * .5f;
        for (int32 Y = 0; Y < Art.DotSize; ++Y) for (int32 X = 0; X < Art.DotSize; ++X)
            Dot[Y * Art.DotSize + X] = FMath::Clamp(.5f - (FMath::Sqrt(FMath::Square(X + .5f - C) + FMath::Square(Y + .5f - C)) - (C - 1.f)), 0.f, 1.f);
        Art.Dot = MaskTexture(Art.DotSize, Art.DotSize, Dot);
        WheelTextures.Add(Art.Dot);
    }
    {

        Art.ReticleSize = FMath::RoundToInt(27.f * S) * 2;
        const int32 N = Art.ReticleSize;
        const float C = N * .5f, Radius = 15.f * S, Thick = FMath::Max(2.f, 2.2f * S);
        TArray<float> Shape, Halo;
        Shape.SetNumZeroed(N * N);
        Halo.SetNumZeroed(N * N);
        for (int32 Y = 0; Y < N; ++Y) for (int32 X = 0; X < N; ++X)
        {
            const float Dx = X + .5f - C, Dy = Y + .5f - C, R = FMath::Sqrt(Dx * Dx + Dy * Dy);
            float D = FMath::Abs(R - Radius) - Thick * .5f;
            const float Diagonal = FMath::Min(FMath::Abs(Dx - Dy), FMath::Abs(Dx + Dy)) * .7071f;
            D = FMath::Max(D, 3.2f * S - Diagonal);
            const float Tick = FMath::Max(FMath::Min(FMath::Abs(Dx), FMath::Abs(Dy)) - Thick * .5f, FMath::Max(Radius + 2.f * S - R, R - (Radius + 9.f * S)));
            D = FMath::Min(D, Tick);
            D = FMath::Min(D, R - 1.5f * S);
            Shape[Y * N + X] = FMath::Clamp(.5f - D, 0.f, 1.f);
            Halo[Y * N + X] = FMath::Clamp(.5f - (D - 1.7f * S), 0.f, 1.f);
        }
        Art.Reticle = MaskTexture(N, N, Shape);
        Art.ReticleHalo = MaskTexture(N, N, Halo);
        WheelTextures.Add(Art.Reticle);
        WheelTextures.Add(Art.ReticleHalo);
    }
    UE_LOG(LogPalmWheel, Log, TEXT("PALM_WHEEL art scale=%.3f ring=%dpx silhouettes=%d of 14 textures=%d made in %.1f ms"), S, Side, Made,
        WheelTextures.Num(), (FPlatformTime::Seconds() - Began) * 1000.);
}

bool AGulfHUD::DrawRackIcon(int32 Sector, float X, float Y, float W, float H)
{
    if (!Canvas || Sector<1 || Sector>7 || !WheelArt.IsValid()) return false;
    const int32 K=Sector+7;
    UTexture2D* Shape=WheelArt->IconHot[K];
    const FIntPoint Size=WheelArt->IconHotSize[K];
    if (!Shape || Size.X<1 || Size.Y<1) return false;
    const float Fit=FMath::Min(W/Size.X,H/Size.Y);
    DrawMask(Canvas,Shape,X+(W-Size.X*Fit)*.5f,Y+(H-Size.Y*Fit)*.5f,Size.X*Fit,Size.Y*Fit,FLinearColor::White);
    return true;
}

bool AGulfHUD::WeaponWheel(float W, float H, float S)
{
    auto* PC = Cast<APalmController>(GetOwningPlayerController());
    AGulfCharacter* Hero = PC ? PC->GetHero() : nullptr;
    if (!Canvas || !Hero || !FPalmWeaponWheel::Enabled()) return false;
    PrepareWheelArt(S);
    FPalmWheelView View;
    Hero->GetWheelView(View);
    if (View.Alpha <= 0.f || !WheelArt.IsValid()) return false;
    const FPalmWheelArt& Art = *WheelArt;
    const float A = View.Alpha;
    const float Cx = FMath::RoundToFloat(W * .5f), Cy = FMath::RoundToFloat(H * .5f);
    DrawRect(FLinearColor(.006f, .014f, .022f, GetDefault<UPalmWeaponSettings>()->Veil * A), 0, 0, W, H);
    DrawMask(Canvas, Art.Ring, Cx - Art.Half, Cy - Art.Half, Art.Half * 2.f, Art.Half * 2.f, Faded(FLinearColor(WDark.R, WDark.G, WDark.B, .88f), A));

    const bool bRim = Art.bRimArt && Art.Rim && Art.Tab && Art.TabEdge;
    const FLinearColor RimTint(WCream.R, WCream.G, WCream.B, .40f);
    if (bRim) DrawMask(Canvas, Art.Rim, Cx - Art.Half, Cy - Art.Half, Art.Half * 2.f, Art.Half * 2.f, Faded(RimTint, A));
    const int32 Hl = FMath::Clamp(View.Highlight, 0, 7);
    if (Art.Wedge[Hl])
    {
        const FIntRect& Box = Art.WedgeBox[Hl];
        DrawMask(Canvas, Art.Wedge[Hl], Cx - Art.Half + Box.Min.X, Cy - Art.Half + Box.Min.Y, Box.Width(), Box.Height(), Faded(WCoral, A));
    }
    const float Middle = (Art.Inner + Art.Outer) * .5f;
    for (int32 K = 0; K < 8; ++K)
    {
        const FPalmWheelItem& Item = View.Items[K];
        const float Angle = K * PI / 4.f;
        const FVector2D Dir(FMath::Sin(Angle), -FMath::Cos(Angle));
        const bool bHot = K == Hl;
        const float At = Middle + (bHot ? Art.Pop * .5f : 0.f);
        const FVector2D Center(Cx + Dir.X * At, Cy + Dir.Y * At);
        FLinearColor Tint = bHot ? FLinearColor(.03f, .045f, .06f, Item.bEmpty ? .42f : 1.f) : FLinearColor(WCream.R, WCream.G, WCream.B, Item.bEmpty ? .24f : .95f);
        const int32 SeenIcon = View.bAnnex && K>0 ? K+7 : K;
        UTexture2D* Shape = bHot && Art.IconHot[SeenIcon] ? Art.IconHot[SeenIcon] : Art.Icon[SeenIcon];
        if (Shape)
        {
            const FIntPoint Size = Shape == Art.Icon[SeenIcon] ? Art.IconSize[SeenIcon] : Art.IconHotSize[SeenIcon];
            DrawMask(Canvas, Shape, FMath::RoundToFloat(Center.X - Size.X * .5f), FMath::RoundToFloat(Center.Y - Size.Y * .5f), Size.X, Size.Y, Faded(Tint, A));
        }
        else WheelText(Canvas, Item.Name, Center.X, Center.Y, 12.f * S, Faded(Tint, A), false, 96.f * S);
        if (!Item.Key.IsEmpty() && bRim)
        {

            const float Rim = Art.Outer + 5.f * S + (bHot ? Art.Pop * .5f : 0.f);
            const float Tx = FMath::RoundToFloat(Cx + Dir.X * Rim), Ty = FMath::RoundToFloat(Cy + Dir.Y * Rim), N = Art.TabSize;
            DrawMask(Canvas, Art.Tab, Tx - N * .5f, Ty - N * .5f, N, N, Faded(bHot ? WCoral : FLinearColor(WDark.R, WDark.G, WDark.B, .96f), A));
            if (!bHot) DrawMask(Canvas, Art.TabEdge, Tx - N * .5f, Ty - N * .5f, N, N, Faded(RimTint, A));
            WheelText(Canvas, Item.Key, Tx, Ty, 14.f * S,
                Faded(bHot ? FLinearColor(.03f, .045f, .06f, .9f) : FLinearColor(WMint.R, WMint.G, WMint.B, Item.bEmpty ? .35f : .9f), A), false);
        }
        else if (!Item.Key.IsEmpty())
        {

            const float Corner = Angle - 16.5f * PI / 180.f, Rim = Art.Outer - 14.f * S + (bHot ? Art.Pop * .5f : 0.f);
            WheelText(Canvas, Item.Key, Cx + FMath::Sin(Corner) * Rim, Cy - FMath::Cos(Corner) * Rim, 14.f * S,
                Faded(bHot ? FLinearColor(.03f, .045f, .06f, .9f) : FLinearColor(WMint.R, WMint.G, WMint.B, Item.bEmpty ? .35f : .9f), A), false);
        }
    }

    WheelText(Canvas,View.bAnnex ? TEXT("X    /    02") : TEXT("TAB    /    01"),
        Cx,Cy-70.f*S,13.5f*S,Faded(WMint,A),false);
    WheelText(Canvas,View.bAnnex ? TEXT("TAB    1   2   3   4   5   6   G") : TEXT("X    7   8   9   0   -   J   N"),
        Cx,Cy+(Art.Outer+45.f*S),16.f*S,Faded(WCream,A),false);
    const FPalmWheelItem& Hot = View.Items[Hl];
    const float Wide = Art.Disc * 2.f - 34.f * S;
    WheelText(Canvas, Hot.Name, Cx, Cy - (Hot.Count.IsEmpty() ? 16.f : 30.f) * S, 27.f * S, Faded(WCream, A), true, Wide * .93f);
    if (!Hot.Count.IsEmpty()) WheelText(Canvas, Hot.Count, Cx, Cy + 7.f * S, 21.f * S, Faded(Hot.bEmpty ? WCoral : WMint, A), false, Wide);
    WheelText(Canvas, Hot.bEmpty ? TEXT("empty") : Hl == View.InHand ? TEXT("in hand") : TEXT("release the key to equip"), Cx, Cy + 41.f * S, 12.5f * S,
        Faded(FLinearColor(WCream.R, WCream.G, WCream.B, .7f), A), false, Wide * .86f);
    if (View.bPointing && Art.Dot)
    {
        const FVector2D P = View.Pointer.GetSafeNormal();
        const float At = Art.Inner - 1.f * S;
        DrawMask(Canvas, Art.Dot, FMath::RoundToFloat(Cx + P.X * At - Art.DotSize * .5f), FMath::RoundToFloat(Cy - P.Y * At - Art.DotSize * .5f),
            Art.DotSize, Art.DotSize, Faded(WCream, A));
    }
    return true;
}

bool AGulfHUD::LauncherReticle(float W, float H, float S)
{
    auto* PC = Cast<APalmController>(GetOwningPlayerController());
    AGulfCharacter* Hero = PC ? Cast<AGulfCharacter>(PC->GetPawn()) : nullptr;
    if (!Canvas || !Hero || !Hero->InputEnabled() || !FPalmWeaponWheel::Enabled()) return false;
    FPalmWheelView View;
    Hero->GetWheelView(View);
    if (!View.bReticle) return false;
    PrepareWheelArt(S);
    if (!WheelArt.IsValid() || !WheelArt->Reticle) return false;
    const float Show = 1.f - View.Alpha;
    if (Show <= 0.f) return true;
    const float Cx = FMath::RoundToFloat(W * .5f), Cy = FMath::RoundToFloat(H * .5f), N = WheelArt->ReticleSize;

    DrawMask(Canvas, WheelArt->ReticleHalo, Cx - N * .5f, Cy - N * .5f, N, N, FLinearColor(.01f, .02f, .03f, (View.bLoaded ? .62f : .4f) * Show));
    DrawMask(Canvas, WheelArt->Reticle, Cx - N * .5f, Cy - N * .5f, N, N, Faded(View.bLoaded ? WCream : FLinearColor(WCream.R, WCream.G, WCream.B, .55f), Show));
    if (View.Reload > 0.f)
    {
        const float Bw = 44.f * S, Bh = FMath::Max(2.f, 3.f * S), Bx = Cx - Bw * .5f, By = Cy + N * .5f + 6.f * S;
        DrawRect(FLinearColor(WDark.R, WDark.G, WDark.B, .8f * Show), Bx - 1, By - 1, Bw + 2, Bh + 2);
        DrawRect(Faded(WMint, Show), Bx, By, Bw * FMath::Clamp(View.Reload, 0.f, 1.f), Bh);
    }
    return true;
}
