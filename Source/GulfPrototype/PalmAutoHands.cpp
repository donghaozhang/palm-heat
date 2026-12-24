#include "PalmAutoHands.h"
#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "Components/SkeletalMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmAutoHands, Log, All);

void FPalmAutoHands::Tick(AGulfCharacter& Hero, UObject& Owner, TArray<TObjectPtr<UObject>>& Kept, EPalmPose Pose, EPalmProp Prop, bool bGesture, double Clock)
{
    if (Whose.Get() != &Hero) { Drop(Whose.Get()); Whose = &Hero; }
    // Both hands free, on dry ground, and nobody after him.
    if (Hero.IsDead() || Hero.IsHidden() || Hero.GetEquippedSlot() != 0 || Hero.IsGrenadeInHand() || Hero.bIsCrouched || Hero.IsSwimmingNow() || Hero.IsBoardWalking() || Hero.GetWantedLevel() > 0) Pose = EPalmPose::None;
    if (Pose == EPalmPose::None && Shown == EPalmPose::None) return;
    UPalmMotionAnimInstance* const Its = Hero.GetMesh() ? Cast<UPalmMotionAnimInstance>(Hero.GetMesh()->GetAnimInstance()) : nullptr;
    if (!Its) Pose = EPalmPose::None;
    if (Pose != Shown)
    {
        Shown = Pose;
        ShownAt = Clock;
        UE_LOG(LogPalmAutoHands, Display, TEXT("PALM_AUTO hands %s t=%.1f"), PalmPose::Name(Pose), Clock);
    }
    if (Its)
    {
        Its->Pose.Kind = Pose;
        Its->Pose.bGesture = bGesture;
        Its->Pose.Seed = 0.f;           // from the beginning of the movement
    }
    if (Pose == EPalmPose::None) Prop = EPalmProp::None;
    if (Prop != EPalmProp::None && !bTried)
    {
        bTried = true;
        Shop.Open(Owner, Kept);
        PalmCity::Did(TEXT("his things"));
    }
    if (Prop != EPalmProp::None) Held.Give(Shop, Hero, Prop, 0);
    Held.Follow(Hero, Prop != EPalmProp::None && Held.Has() == Prop && Clock > ShownAt + .3 && !(bGesture && Prop == EPalmProp::Camera));
}

void FPalmAutoHands::Drop(AGulfCharacter* Hero)
{
    if (Shown != EPalmPose::None && Hero && Hero->GetMesh())
        if (UPalmMotionAnimInstance* const Its = Cast<UPalmMotionAnimInstance>(Hero->GetMesh()->GetAnimInstance())) Its->Pose = FPalmPoseAsk();
    Shown = EPalmPose::None;
    Held.Destroy();
}
