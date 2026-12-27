#include "PalmArmory.h"

#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmController.h"
#include "Camera/PlayerCameraManager.h"
#include "PalmShopFronts.h"
#include "PalmRiftTank.h"
#include "PalmStagger.h"
#include "PalmText.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

static void CutToRack(const AGulfCharacter& Hero)
{
    if (const auto* Controller = Cast<APlayerController>(Hero.GetController()))
        if (Controller->PlayerCameraManager) Controller->PlayerCameraManager->SetGameCameraCutThisFrame();
}

FPalmArmory* FPalmArmory::Find(const UWorld* World)
{
    const UPalmShopFronts* Fronts = World ? World->GetSubsystem<UPalmShopFronts>() : nullptr;
    return Fronts ? Fronts->Armory() : nullptr;
}

bool FPalmArmory::RestoreExhibit(AGulfCharacter& Hero)
{
    if (!Hero.IsBeanInHand() || !Hero.CanHoldWheel() || Hero.IsWheelOpen()
        || !Hero.GetCharacterMovement()->IsMovingOnGround() || PalmStagger::IsDown(Hero)) return false;
    FPalmArmory* Shop = Find(Hero.GetWorld());
    if (!Shop || !Shop->Exhibit || !Shop->Exhibit->CanRestore()
        || !Shop->Exhibit->InReach(Hero.GetActorLocation())) return false;
    const bool Restored = Shop->Exhibit->Restore(Hero);
    Hero.Feedback(Restored
        ? (PalmText::Chinese() ? TEXT("试验台   ·   已复位") : TEXT("Mantis 07   /   Restored"))
        : (PalmText::Chinese() ? TEXT("请退出裂缝，再按 F") : TEXT("Clear the opening and press F")),1.1f);
    return true;
}

bool FPalmArmory::CanTrade(const AGulfCharacter& Hero)
{
    const FPalmArmory* Shop = Find(Hero.GetWorld());
    return Shop && Shop->AtCounter(Hero.GetActorLocation()) && Hero.CanHoldWheel() && !Hero.IsWheelOpen()
        && Hero.GetCharacterMovement()->IsMovingOnGround() && !PalmStagger::IsDown(Hero);
}

void FPalmArmory::Browse(AGulfCharacter& Hero, int32 Row)
{
    if (!CanTrade(Hero)) { Leave(Hero, false); return; }
    const bool bNew = Hero.ShopRow == INDEX_NONE;
    Hero.ShopRow = (Row + PalmArmory::Rows) % PalmArmory::Rows;
    Hero.ReceiptUntil = 0.;
    if (bNew)
    {
        Hero.StowHandTools();
        Hero.EndAim();
        Hero.bFiring = false;
        Hero.ShotWaits = 0;
        Hero.WantsCarUntil = 0.;
        Hero.HintEnds = 0.;
        Hero.ReloadEnds = 0.;
        Hero.bHolstered = true;
        Hero.bGrenadeHand = false;
        Hero.RefitEquipment();
    }
    FPalmArmory* Shop = Find(Hero.GetWorld());
    Shop->FocusStart = Hero.GetWorld()->GetTimeSeconds();
    CutToRack(Hero);
    for (int32 I = 0; I < PalmArmory::Rows; ++I)
        if (auto* Card = Shop->Signal[I].Get()) Card->SetVisibility(I == Hero.ShopRow);
    PalmAction::Sound(&Hero, TEXT("weapon_switch"), bNew ? .42f : .18f);
    UE_LOG(LogTemp, Display, TEXT("PALM_STORE %s row=%d cash=%d mask=%u"), bNew ? TEXT("open") : TEXT("select"), Hero.ShopRow, Hero.Cash, Hero.OwnedArms);
}

void FPalmArmory::Accept(AGulfCharacter& Hero)
{
    using namespace PalmArmory;
    if (Hero.ShopRow == INDEX_NONE) return;
    if (!CanTrade(Hero)) { Leave(Hero, false); return; }

    const int32 Row = Hero.ShopRow;
    FTill Sale{Hero.OwnedArms, Hero.Cash, Hero.Clips, Hero.Reserves, Hero.Grenades, Hero.Armor};
    const int32 Was = Hero.Cash;
    const FQuote Q = Sale.Buy(Row);
    const bool Zh = PalmText::Chinese();
    const TCHAR* Action = TEXT("invalid");
    switch (Q.Deal)
    {
    case EDeal::Full:
        if (IsHand(Row)) Hero.Receipt = Zh ? TEXT("已经拥有，未扣款") : TEXT("Already owned. No charge.");
        else Hero.Receipt = Zh ? TEXT("库存已满，未扣款") : TEXT("At capacity. No charge.");
        Action = TEXT("full");
        break;
    case EDeal::Short:
        Hero.Receipt = (Zh ? FString(TEXT("余额不足，还差 $")) : FString(TEXT("Short by $"))) + FString::FromInt(Q.Dollars - Was);
        Action = TEXT("short");
        break;
    case EDeal::Acquire:
        Hero.Receipt = (Zh ? FString(TEXT("已购入  ")) : FString(TEXT("Purchased  "))) + Title(Row);
        Action = TEXT("acquire");
        break;
    case EDeal::Refill:
        Hero.Receipt = FString::Printf(TEXT("%s +%d     /     -$%d"), Title(Row), Q.Added, Q.Dollars);
        Action = TEXT("refill");
        break;
    default: return;
    }
    Hero.ReceiptUntil = Hero.GetWorld()->GetTimeSeconds() + 2.1;
    PalmAction::Sound(&Hero, Q.Accepted() ? TEXT("cash") : TEXT("dry_fire"), .56f);
    UE_LOG(LogTemp, Display, TEXT("PALM_STORE sale=%s row=%d before=%d paid=%d balance=%d stock=%d clip=%d mask=%u"),
        Action, Row, Was, Was - Hero.Cash, Hero.Cash, Sale.Count(Row), IsGun(Row) ? Hero.Clips[SlotOf(Row)] : 0, Hero.OwnedArms);
}

void FPalmArmory::Leave(AGulfCharacter& Hero, bool bEquip)
{
    const int32 Row = Hero.ShopRow;
    if (Row == INDEX_NONE) return;
    const bool bTake = bEquip && CanTrade(Hero);
    if (FPalmArmory* Shop = Find(Hero.GetWorld()))
        for (auto& Indicator : Shop->Signal) if (auto* Card = Indicator.Get()) Card->SetVisibility(false);
    CutToRack(Hero);
    Hero.ShopRow = INDEX_NONE;
    Hero.ReceiptUntil = 0.;
    Hero.NextPromptAt = 0.;
    if (bTake && Row==PalmArmory::Bean && PalmArmory::HasBean(Hero.OwnedArms)) Hero.ToggleBean();
    else if (bTake && Row==PalmArmory::Blade && PalmArmory::HasBlade(Hero.OwnedArms)) Hero.ToggleBlade();
    else if (bTake && PalmArmory::IsGun(Row)) Hero.SelectSlot(PalmArmory::SlotOf(Row));
    else if (bTake && Row == PalmArmory::Grenade && Hero.Grenades > 0)
    {
        Hero.bAnnex=false;
        Hero.TakeFromWheel(7);
    }
    if (Hero.GetWorld())
        UE_LOG(LogTemp, Display, TEXT("PALM_STORE close row=%d equipped=%d clip=%d reserve=%d cash=%d mask=%u"),
            Row, Hero.GetEquippedSlot(), Hero.GetAmmo(), Hero.GetReserveAmmo(), Hero.Cash, Hero.OwnedArms);
}
