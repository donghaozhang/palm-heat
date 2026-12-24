#include "PalmProp.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
enum EShape : uint8 { Cube, Cylinder, Cone, Sphere, ShapeCount };
enum EPaint : uint8 { White, Dark, Wafer, Newsprint, Ink, Grey, Black, Silver, Wood, Spruce, Pink, Mint, Vanilla, Red, Blue, Yellow, Green, PaintCount, Flavour = 100, Cloth };

const TCHAR* const ShapeNames[ShapeCount] = {TEXT("/Engine/BasicShapes/Cube.Cube"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), TEXT("/Engine/BasicShapes/Cone.Cone"), TEXT("/Engine/BasicShapes/Sphere.Sphere")};
constexpr uint32 Colours[PaintCount] = {0xEFEAE0, 0x3B2A20, 0xC28A48, 0xCFC9B8, 0x26241F, 0x8C887E, 0x141414, 0xA9ABAE, 0x7C3A17, 0xC98A45, 0xE89AAB, 0x9FD6B6, 0xF0E2B4, 0xB3262A, 0x24507E, 0xD9A02B, 0x2E6B4A};

// Centimetres, in the space of the thing: X to where he looks, Y to his right, Z up. A cylinder and a cone stand along their Z.
struct FPart { EPalmProp Of; uint8 Shape, Paint; FVector3f At; FRotator3f Turn; FVector3f Size; };
const FPart AllParts[] = {
    {EPalmProp::Cup,      Cylinder, White,     {0.f, 0.f, 0.f},     {0.f, 0.f, 0.f},    {7.4f, 7.4f, 9.5f}},
    {EPalmProp::Cup,      Cylinder, Dark,      {0.f, 0.f, 4.9f},    {0.f, 0.f, 0.f},    {6.4f, 6.4f, .4f}},
    {EPalmProp::IceCream, Cone,     Wafer,     {0.f, 0.f, 0.f},     {0.f, 0.f, 180.f},  {5.6f, 5.6f, 12.f}},
    {EPalmProp::IceCream, Sphere,   Flavour,   {0.f, 0.f, 7.6f},    {0.f, 0.f, 0.f},    {6.8f, 6.8f, 7.4f}},
    {EPalmProp::Paper,    Cube,     Newsprint, {0.f, -13.2f, 0.f},  {0.f, -12.f, 0.f},  {.4f, 27.f, 37.f}},
    {EPalmProp::Paper,    Cube,     Newsprint, {0.f, 13.2f, 0.f},   {0.f, 12.f, 0.f},   {.4f, 27.f, 37.f}},
    {EPalmProp::Paper,    Cube,     Ink,       {.4f, 13.2f, 13.f},  {0.f, 12.f, 0.f},   {.3f, 22.f, 4.5f}},
    {EPalmProp::Paper,    Cube,     Grey,      {.4f, 13.2f, -1.f},  {0.f, 12.f, 0.f},   {.3f, 20.f, 14.f}},
    {EPalmProp::Paper,    Cube,     Grey,      {.4f, -13.2f, 2.f},  {0.f, -12.f, 0.f},  {.3f, 8.f, 28.f}},
    {EPalmProp::Camera,   Cube,     Black,     {0.f, 0.f, 0.f},     {0.f, 0.f, 0.f},    {4.2f, 13.5f, 8.f}},
    {EPalmProp::Camera,   Cylinder, Black,     {4.4f, 0.f, -.5f},   {90.f, 0.f, 0.f},   {6.4f, 6.4f, 5.f}},
    {EPalmProp::Camera,   Cube,     Silver,    {0.f, 0.f, 4.8f},    {0.f, 0.f, 0.f},    {4.f, 6.f, 2.2f}},
    {EPalmProp::Tray,     Cylinder, Silver,    {0.f, 0.f, 0.f},     {0.f, 0.f, 0.f},    {36.f, 36.f, 1.2f}},
    {EPalmProp::Tray,     Cylinder, White,     {7.f, -6.f, 5.4f},   {0.f, 0.f, 0.f},    {7.4f, 7.4f, 9.5f}},
    {EPalmProp::Tray,     Cylinder, White,     {-6.f, 6.f, 5.4f},   {0.f, 0.f, 0.f},    {7.4f, 7.4f, 9.5f}},
    {EPalmProp::Guitar,   Cylinder, Spruce,    {0.f, 11.f, 0.f},    {90.f, 0.f, 0.f},   {39.f, 39.f, 9.f}},
    {EPalmProp::Guitar,   Cylinder, Spruce,    {0.f, -12.f, 0.f},   {90.f, 0.f, 0.f},   {29.f, 29.f, 9.f}},
    {EPalmProp::Guitar,   Cylinder, Black,     {4.6f, -3.f, 0.f},   {90.f, 0.f, 0.f},   {9.f, 9.f, .6f}},
    {EPalmProp::Guitar,   Cube,     Wood,      {4.f, -46.f, 0.f},   {0.f, 0.f, 0.f},    {3.f, 60.f, 5.f}},
    {EPalmProp::Guitar,   Cube,     Wood,      {3.f, -82.f, 0.f},   {0.f, 0.f, 0.f},    {2.f, 15.f, 8.f}},
    {EPalmProp::Umbrella, Cylinder, Black,     {0.f, 0.f, 28.f},    {0.f, 0.f, 0.f},    {1.8f, 1.8f, 82.f}},
    {EPalmProp::Umbrella, Cone,     Cloth,     {0.f, 0.f, 72.f},    {0.f, 0.f, 0.f},    {114.f, 114.f, 25.f}},
    {EPalmProp::Case,     Cube,     Black,     {0.f, 0.f, 4.f},     {0.f, 0.f, 0.f},    {40.f, 106.f, 8.f}},
    {EPalmProp::Case,     Cube,     Red,       {0.f, 0.f, 8.2f},    {0.f, 0.f, 0.f},    {34.f, 100.f, .6f}},
    {EPalmProp::Case,     Cube,     Black,     {-26.f, 0.f, 22.f},  {-28.f, 0.f, 0.f},  {5.f, 106.f, 40.f}},
    {EPalmProp::Case,     Cube,     Newsprint, {5.f, 14.f, 8.8f},   {0.f, 24.f, 0.f},   {7.f, 15.f, .4f}},
    {EPalmProp::Case,     Cube,     Newsprint, {-4.f, -9.f, 8.8f},  {0.f, -37.f, 0.f},  {7.f, 15.f, .4f}},
    {EPalmProp::Case,     Cylinder, Silver,    {8.f, -24.f, 8.9f},  {0.f, 0.f, 0.f},    {4.f, 4.f, .6f}},
};
}

bool FPalmPropShop::Open(UObject& Owner, TArray<TObjectPtr<UObject>>& Kept)
{
    if (IsOpen()) return true;
    UMaterialInterface* const Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    TArray<UStaticMesh*> Found;
    for (const TCHAR* const Name : ShapeNames) if (UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, Name)) Found.Add(Mesh);
    if (!Plain || Found.Num() != ShapeCount) return false;
    for (const uint32 Hex : Colours)
    {
        UMaterialInstanceDynamic* const Paint = UMaterialInstanceDynamic::Create(Plain, &Owner);
        Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor(uint8(Hex >> 16), uint8(Hex >> 8), uint8(Hex))));
        Paints.Add(Paint);
        Kept.Add(Paint);
    }
    for (UStaticMesh* const Mesh : Found) Kept.Add(Mesh);
    Shapes = MoveTemp(Found);
    return true;
}

void FPalmHeld::Give(const FPalmPropShop& Shop, ACharacter& Body, EPalmProp Want, int32 Which)
{
    if (Want == Prop || !Shop.IsOpen()) return;
    Follow(Body, false);
    Prop = Want;
    InUse = 0;
    if (Want == EPalmProp::None) return;
    static constexpr EPaint Flavours[] = {Pink, Mint, Vanilla, Dark}, Cloths[] = {Red, Blue, Yellow, Green, Black};
    for (const FPart& Its : AllParts)
    {
        if (Its.Of != Want) continue;
        UStaticMeshComponent* Part = Parts.IsValidIndex(InUse) ? Parts[InUse].Get() : nullptr;
        if (!Part)
        {
            // Everything of it is absolute: it follows the hands and not the capsule.
            Part = NewObject<UStaticMeshComponent>(&Body, NAME_None, RF_Transient);
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->SetGenerateOverlapEvents(false);
            Part->SetCanEverAffectNavigation(false);
            Part->SetReceivesDecals(false);
            Part->SetVisibleInRayTracing(false);
            Part->bAffectDistanceFieldLighting = false;
            Part->SetCullDistance(5000.f);
            Part->SetVisibility(false);
            Part->SetupAttachment(Body.GetRootComponent());
            Part->SetUsingAbsoluteLocation(true);
            Part->SetUsingAbsoluteRotation(true);
            Part->SetUsingAbsoluteScale(true);
            Part->RegisterComponent();
            if (Parts.IsValidIndex(InUse)) Parts[InUse] = Part; else Parts.Add(Part);
        }
        const int32 Paint = Its.Paint == Flavour ? Flavours[Which % UE_ARRAY_COUNT(Flavours)] : Its.Paint == Cloth ? Cloths[Which % UE_ARRAY_COUNT(Cloths)] : Its.Paint;
        Part->SetStaticMesh(Shop.Shapes[Its.Shape]);
        Part->SetMaterial(0, Shop.Paints[Paint]);
        Part->SetCastShadow(Want == EPalmProp::Guitar || Want == EPalmProp::Umbrella);
        Part->SetWorldScale3D(FVector(Its.Size) * .01);
        ++InUse;
    }
    At = FTransform(FVector(0., 0., -1.e6));
}

void FPalmHeld::Follow(const ACharacter& Body, bool bShow)
{
    bShow = bShow && Prop != EPalmProp::None;
    if (bShow != bShown)
    {
        bShown = bShow;
        for (int32 I = 0; I < InUse; ++I) if (UStaticMeshComponent* const Part = Parts[I].Get()) Part->SetVisibility(bShow);
    }
    if (!bShow) return;

    static const FName HandL(TEXT("hand_l")), HandR(TEXT("hand_r")), ForeL(TEXT("lowerarm_l")), ForeR(TEXT("lowerarm_r")), Waist(TEXT("spine_03"));
    const USkeletalMeshComponent* const Mesh = Body.GetMesh();
    const auto Palm = [Mesh](FName Hand, FName Fore) { const FVector P = Mesh->GetSocketLocation(Hand); return P + (P - Mesh->GetSocketLocation(Fore)).GetSafeNormal() * 9.; };
    const double Yaw = Body.GetActorRotation().Yaw;
    FTransform Goal(FRotator(0., Yaw, 0.));
    switch (Prop)
    {
    case EPalmProp::Paper:
        Goal = FTransform(FRotator(-17., Yaw, 0.), (Palm(HandL, ForeL) + Palm(HandR, ForeR)) * .5 + FVector(0., 0., 9.));
        break;
    case EPalmProp::Camera:
        Goal.SetLocation((Palm(HandL, ForeL) + Palm(HandR, ForeR)) * .5);
        break;
    case EPalmProp::Guitar:
    {
        const FRotator Way(0., Yaw, 0.);
        Goal = FTransform(FRotator(0., Yaw, 28.), Mesh->GetSocketLocation(Waist) + Way.RotateVector(FVector(15., 5., -8.)));
        break;
    }
    case EPalmProp::Case:
        Goal.SetLocation(Body.GetActorLocation() + FRotator(0., Yaw, 0.).RotateVector(FVector(92., 0., -93.)));
        break;
    default:
        Goal.SetLocation(Palm(HandR, ForeR) + FVector(0., 0., Prop == EPalmProp::Tray ? 4. : 1.));
        break;
    }
    if (Goal.GetLocation().Equals(At.GetLocation(), .12) && Goal.GetRotation().AngularDistance(At.GetRotation()) < .012) return;
    At = Goal;
    int32 I = 0;
    for (const FPart& Its : AllParts)
    {
        if (Its.Of != Prop) continue;
        if (UStaticMeshComponent* const Part = Parts.IsValidIndex(I) ? Parts[I].Get() : nullptr)
            Part->SetWorldLocationAndRotationNoPhysics(Goal.TransformPositionNoScale(FVector(Its.At)), (Goal.GetRotation() * FQuat(FRotator(Its.Turn))).Rotator());
        ++I;
    }
}

void FPalmHeld::Destroy()
{
    for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Parts) if (UStaticMeshComponent* const Part = Each.Get()) Part->DestroyComponent();
    Parts.Reset();
    Prop = EPalmProp::None;
    InUse = 0;
    bShown = false;
}
