#include "PalmArmory.h"
#include "PalmPierArms.h"

#include "GulfCharacter.h"
#include "GulfHUD.h"
#include "PalmController.h"
#include "PalmText.h"
#include "PalmRiftTank.h"
#include "CollisionQueryParams.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"

namespace
{
FLinearColor TideInk(uint32 Hex, float Alpha = 1.f)
{
    FLinearColor C = FLinearColor::FromSRGBColor(FColor(Hex >> 16, (Hex >> 8) & 255, Hex & 255));
    C.A = Alpha;
    return C;
}
}

// The world stays visible. The clips on the wall and the item in the list use the same item index.
bool FPalmArmory::Draw(AGulfHUD& Hud, AGulfCharacter& Hero, float W, float H)
{
    using namespace PalmArmory;
    FPalmArmory* Shop = Find(Hero.GetWorld());
    if (!Shop || !Hero.IsPlayerControlled()) return false;
    const bool Zh = PalmText::Chinese();
    const auto* PC = Cast<APalmController>(Hero.GetController());
    const double Now = Hero.GetWorld()->GetTimeSeconds();
    const float S = FMath::Min(W / 1430.f, H / 935.f);
    const int32 Current = Hero.ShopRow;
    const bool Pad=PC && PC->UsesPad();
    if (Current == INDEX_NONE && PC && PC->ShowsOverlay() && !Hero.IsWeaponWheelOpen()
        && Hero.CanHoldWheel() && Shop->Exhibit && Shop->Exhibit->InReach(Hero.GetActorLocation())
        && !Shop->Exhibit->Busy() && (Shop->Exhibit->CanDrive() || HasBean(Hero.OwnedArms)))
    {
        const bool Reset = Shop->Exhibit->CanRestore();
        const bool Drive = Shop->Exhibit->CanDrive();
        const TCHAR* Guide = Zh ? TEXT("按 N 拿出豆橛子") : TEXT("N   Equip the yardlong");
        if (Drive) Guide = HasBean(Hero.OwnedArms)
            ? (Zh ? TEXT("F  驾驶坦克      N  豆橛子") : TEXT("F   Drive      N   Yardlong"))
            : (Zh ? TEXT("F  驾驶坦克") : TEXT("F   Drive Mantis 07"));
        if (Hero.IsBeanInHand())
        {
            if (Reset) Guide = Zh ? TEXT("F   复原坦克") : TEXT("F   Reset exhibit");
            else
            {
                // One hint trace only while the practice prompt is visible.
                // It never deals damage. The stem sweep decides every hit.
                const FVector Chest = Hero.GetActorLocation()+FVector(0.,0.,33.);
                FHitResult Hit;
                const bool Aimed = Hero.GetWorld()->LineTraceSingleByChannel(Hit,Chest,
                    Chest+Hero.GetActorForwardVector()*285.,ECC_Visibility,
                    FCollisionQueryParams(SCENE_QUERY_STAT(PalmRiftHint),false,&Hero))
                    && Shop->Exhibit->Owns(Hit.GetComponent());
                if (Drive && Aimed && Hit.Distance<=192.f)
                    Guide = Zh ? TEXT("F  驾驶坦克      左键  挥击") : TEXT("F   Drive      LMB   Strike");
                else if (Drive)
                    Guide = Zh ? TEXT("F  驾驶坦克     靠近并对准车身挥击") : TEXT("F   Drive     Face hull to strike");
                else if (!Aimed) Guide = Zh ? TEXT("转身对准车体") : TEXT("Face the hull");
                else if (Hit.Distance>192.f) Guide = Zh ? TEXT("再靠近车身一点") : TEXT("Step closer to the hull");
                else Guide = Zh ? TEXT("按左键挥击坦克") : TEXT("LMB   Strike the hull");
            }
        }
        Hud.DrawRect(TideInk(0x0b1719,.88f),W*.5f-206*S,33*S,412*S,43*S);
        Hud.DrawRect(TideInk(0xff713c),W*.5f-206*S,33*S,4*S,43*S);
        Hud.Label(TEXT("07"),W*.5f-173*S,42*S,1.04f*S,TideInk(0x7df7d0),true);
        Hud.Label(Guide,W*.5f+20*S,42*S,.93f*S,TideInk(0xfff3d9),true);
        return false;
    }
    if (Current == INDEX_NONE && (!PC || !PC->ShowsOverlay() || Hero.IsWeaponWheelOpen() || !Shop->OnLine(Hero.GetActorLocation())))
        return false;

    const FLinearColor White = TideInk(0xfff3d9), Muted = TideInk(0xbbccc9), Pop = TideInk(0xff713c);
    const FLinearColor Mint = TideInk(0x7df7d0), Panel = TideInk(0x0b1719, .965f), Black = TideInk(0x0b1719);
    float X = 48 * S, Y = (H - 812 * S) * .5f;
    auto Block = [&](float Left, float Up, float Wide, float High, const FLinearColor& Color)
    {
        Hud.DrawRect(Color, X + Left*S, Y + Up*S, Wide*S, High*S);
    };
    auto Print = [&](const FString& Text, float Left, float Up, float Size, const FLinearColor& Color, bool Center = false)
    {
        Hud.Label(Text, X + Left*S, Y + Up*S, Size*S, Color, Center);
    };
    auto Reticle = [&](float Left, float Up, float Radius)
    {
        for (int32 I = 0; I < 36; ++I)
        {
            const float A = float(I) * (UE_TWO_PI / 36.f), B = float(I + 1) * (UE_TWO_PI / 36.f);
            for (const float R : {Radius, Radius*.56f})
                Hud.DrawLine(X+(Left+FMath::Cos(A)*R)*S, Y+(Up+FMath::Sin(A)*R)*S,
                    X+(Left+FMath::Cos(B)*R)*S, Y+(Up+FMath::Sin(B)*R)*S, Pop, 2.25f*S);
        }
        Block(Left-3,Up-3,6,6,Pop);
    };
    if (Current == INDEX_NONE)
    {
        X = (W - 472*S)*.5f;
        Y = 30*S;
        Block(0,0,472,85,Panel);
        Block(0,0,4,85,Pop);
        Print(Brand,18,11,.83f,Mint);
        Print(FString::Printf(TEXT("%03d     %s %d / %d"), Shop->ScoreTotal, Zh ? TEXT("命中") : TEXT("HIT"), Shop->Hits, Shop->Attempts),
            194,8,1.3f,White);
        if (Now - Shop->LastShot < 1.2)
            Print(Shop->LastPoints ? FString::Printf(TEXT("+%02d"), Shop->LastPoints) : FString(TEXT("MISS")), 426,7,1.25f,Pop,true);
        using EFeed=FPalmRangeFeed::EPhase;
        const auto State=Shop->Feed.Phase;
        if (State==EFeed::Ready)
            Print(Zh?TEXT("Tab / X  选枪    右键  瞄准    左键  试射    退格  收靶"):
                TEXT("TAB / X  SELECT    RMB  AIM    LMB  FIRE    BKSP  RECALL"),18,48,.83f,Muted);
        else if (State==EFeed::AtBench)
        {
            const int32 Sec=FMath::Max(0,FMath::CeilToInt(Shop->Feed.Dwell-(Now-Shop->Feed.Since)));
            Print(Zh?FString::Printf(TEXT("验靶      退格  换纸送回       %d 秒后自动送回"),Sec):
                FString::Printf(TEXT("INSPECT    BKSP  FRESH SHEET    AUTO RETURN  %ds"),Sec),18,48,.86f,Mint);
            // Read the sheet in view. Measure the physical, displayed holes,
            // including zero-point marks, rather than the centre of the HUD.
            int32 Lane=INDEX_NONE;
            double Best=.73;
            const FVector Facing=Hero.GetControlRotation().Vector();
            for (int32 I=0; I<3; ++I)
            {
                const auto* Plate=Shop->Target[I].Get();
                if (!Plate) continue;
                const FVector Ray=Plate->GetComponentLocation()-Hero.GetPawnViewLocation();
                const double Weight=FVector::DotProduct(Facing,Ray.GetSafeNormal());
                if (Weight<=Best) continue;
                Lane=I;
                Best=Weight;
            }
            if (Lane!=INDEX_NONE)
            {
                const auto& Group=Shop->Patterns[Lane];
                Block(0,87,472,37,Panel);
                Block(0,87,4,37,Mint);
                const FString Span=Group.Count>1 ? FString::Printf(TEXT("%.1f cm"),Group.Span):TEXT("--");
                Print(Zh?FString::Printf(TEXT("%02d 道     可见弹孔 %d     最远间距  %s"),Lane+1,Group.Count,*Span):
                    FString::Printf(TEXT("LANE %02d     %d MARKS     SPAN  %s"),Lane+1,Group.Count,*Span),
                    18,94,.82f,White);
            }
        }
        else
        {
            const bool bIn=State==EFeed::Collect;
            const float Part=float(Shop->Feed.Position(Now));
            Print(bIn?(Zh?TEXT("收靶中    暂停射击"):TEXT("RECALLING    HOLD FIRE")):
                (Zh?TEXT("送回中    暂停射击"):TEXT("RETURNING    HOLD FIRE")),18,48,.85f,Pop);
            Block(257,58,193,4,TideInk(0x3d494b));
            Block(257,58,193*(bIn?Part:1.f-Part),4,Mint);
        }
        return false;
    }
    if (Current < 0 || Current >= Rows) return false;

    Block(5,10,506,812,TideInk(0x020a0d,.35f));
    Block(0,0,506,812,Panel);
    Block(0,0,506,5,Pop);
    Reticle(48,55,23);
    Print(Brand,90,25,1.47f,White);
    const bool AnnexPage=Current>=Annex;
    if (Pad)
        Print(Zh?TEXT("L1 / R1  浏览货架     □  豆橛子"):TEXT("L1 / R1  Browse     □  Yardlong"),92,73,.8f,Muted);
    else Print(AnnexPage ? (Zh?TEXT("02    /    侧墙展柜     7  8  9  0  -  J"):TEXT("02    /    SIDE RACK     7  8  9  0  -  J")) :
        (Zh?TEXT("01    /    主柜     按 7 看侧墙展柜"):TEXT("01    /    MAIN RACK    7  FOR MORE")),92,73,.8f,Muted);
    Print(FString::Printf(TEXT("$%d"), Hero.Cash),430,32,1.52f,Mint,true);
    Block(22,117,462,1,TideInk(0x3f5356));
    Print(Pad ? TEXT("#") : Zh ? TEXT("键位") : TEXT("KEY"),48,131,.78f,Muted,true);
    Print(Zh ? TEXT("装备") : TEXT("INVENTORY"),91,131,.78f,Muted);
    Print(Zh ? TEXT("现有") : TEXT("HELD"),319,131,.78f,Muted,true);
    Print(Zh ? TEXT("售价") : TEXT("COST"),443,131,.78f,Muted,true);
    FTill Till{Hero.OwnedArms, Hero.Cash, Hero.Clips, Hero.Reserves, Hero.Grenades, Hero.Armor};
    const int32 FirstRow=AnnexPage?Annex:0;
    const int32 LastRow=AnnexPage?Rows:Annex;
    for (int32 I=FirstRow; I<LastRow; ++I)
    {
        const float Top = 163.f + (I-FirstRow)*47.f;
        const bool bHere = I == Current;
        const bool Locked = (IsHand(I) || IsGun(I)) && !Owned(Hero.OwnedArms,I);
        const FQuote Bill = Quote(I, Hero.OwnedArms, Till.Count(I), Hero.Cash);
        if (bHere)
        {
            Block(16,Top,474,44,TideInk(0x16433d));
            Block(16,Top,4,44,Mint);
        }
        else if (I & 1) Block(16,Top,474,44,TideInk(0x20302e,.42f));
        Block(32,Top+7,32,30,bHere ? Mint : TideInk(0x314143));
        const FLinearColor KeyColor = bHere ? Black : White;
        if (Pad) Print(I==Bean ? FString(TEXT("□")) : FString::FromInt(I+1),48,Top+8,.92f,KeyColor,true);
        else if (I == Bean)
        {
            // Match the stitched key on the bag. Passing a lone N through
            // the label dictionary gives the Chinese compass direction.
            const float L=X+43.5f*S, R=X+52.5f*S;
            const float A=Y+(Top+14.f)*S, B=Y+(Top+30.f)*S;
            Hud.DrawLine(L,B,L,A,KeyColor,2.65f*S);
            Hud.DrawLine(L,A+.6f*S,R,B-.6f*S,KeyColor,2.65f*S);
            Hud.DrawLine(R,B,R,A,KeyColor,2.65f*S);
        }
        else
        {
            const FString Key = IsGun(I) ? PalmPierArms::Key(SlotOf(I)) : I == Vest ? TEXT("Z") : I==Blade ? TEXT("J") : TEXT("G");
            Print(Key,48,Top+8,1.02f,KeyColor,true);
        }
        Print(Title(I),91,Top+8,.97f,bHere ? Mint : White);
        const FString Count = Locked ? FString(Zh ? TEXT("未购入") : TEXT("NEW"))
            : IsHand(I) ? FString(Zh ? TEXT("已拥有") : TEXT("OWNED"))
            : IsGun(I) ? FString::Printf(TEXT("%d / %d"), Hero.Clips[SlotOf(I)], Hero.Reserves[SlotOf(I)])
            : FString::Printf(TEXT("%d / %d"), Till.Count(I), Stock[I].Limit);
        Print(Count,319,Top+9,.94f,Locked ? Pop : Muted,true);
        Print(IsHand(I) && !Locked ? FString(TEXT("—"))
            : Bill.Deal == EDeal::Full ? FString(Zh ? TEXT("已满") : TEXT("FULL")) : FString::Printf(TEXT("$%d"),Bill.Dollars),
            443,Top+8,1.07f,Bill.Deal == EDeal::Short ? Pop : White,true);
    }
    if (AnnexPage)
    {
        const TCHAR* NotesZh[]={
            TEXT("8 发    /    右键放大视野，适合远处单发"),
            TEXT("21 发    /    轻点一下，连续打出三发"),
            TEXT("2 发    /    散布更宽，两次开火后换弹"),
            TEXT("60 发    /    长按连射，松开后散布收紧"),
            TEXT("15 发    /    枪声较轻，附近仍有人能听见"),
            TEXT("近战    /    右手挥刀，换武器中断挥击")};
        const TCHAR* NotesEn[]={
            TEXT("8    /    Precision zoom    RMB"),
            TEXT("21    /    Three rounds per tap"),
            TEXT("2    /    Wide spread    Fast second shot"),
            TEXT("60    /    Let go to tighten spread"),
            TEXT("15    /    Quiet    Still audible nearby"),
            TEXT("Melee    /    Switch weapons to cancel")};
        static_assert(UE_ARRAY_COUNT(NotesZh)==Rows-Annex && UE_ARRAY_COUNT(NotesEn)==Rows-Annex);
        Block(23,466,461,107,TideInk(0x142c30));
        Print(Zh?NotesZh[Current-Annex]:NotesEn[Current-Annex],37,480,.93f,White);
        if (Pad) Print(Zh?TEXT("□  豆橛子     L2 + R1  手雷"):TEXT("□  Yardlong     L2 + R1  Grenades"),37,529,.78f,Muted);
        else Print(Zh?TEXT("按 1 返回主柜    G 手雷    Z 护甲    N 豆橛子"):TEXT("1  MAIN    G  GRENADES    Z  VEST    N  YARDLONG"),37,529,.78f,Muted);
    }
    const FQuote Bill = Quote(Current, Hero.OwnedArms, Till.Count(Current), Hero.Cash);
    const bool NewGun = IsGun(Current) && !Owned(Hero.OwnedArms, Current);
    const TCHAR* Unit = Current == Vest ? (Zh ? TEXT("护甲") : TEXT("armor"))
        : Current == Grenade ? (Zh ? TEXT("手雷") : TEXT("grenade")) : (Zh ? TEXT("备用弹药") : TEXT("reserve"));
    const FString Detail = Pad && Current==Bean ? FString(Zh?TEXT("近战   ·   不耗弹药   ·   R2 挥击"):TEXT("Reusable    /    R2 to swing"))
        : Pad && Current==Blade ? FString(Zh?TEXT("近战   ·   R2 挥刀"):TEXT("Melee    /    R2 to slash"))
        : Current==Blade ? FString(Zh?TEXT("近战   ·   左键挥击   ·   J 取用"):TEXT("Melee    /    LMB slash    /    J draw"))
        : Current==Bean ? FString(Zh ? TEXT("近战   ·   不耗弹药   ·   N 取用") : TEXT("Melee   /   Reusable   /   N to draw"))
        : NewGun
        ? FString::Printf(TEXT("%s  %d + %d"), Zh ? TEXT("新枪含弹药") : TEXT("New weapon incl."), Bill.Loaded, Bill.Added)
        : Bill.Deal == EDeal::Full ? FString(Zh ? TEXT("库存已满") : TEXT("At capacity"))
        : FString::Printf(TEXT("%s  +%d"), Unit, Bill.Added);
    Print(Now < Hero.ReceiptUntil ? Hero.Receipt : Detail,28,604,1.05f,Mint);
    Block(22,649,462,1,TideInk(0x3f5356));
    const FString Buy = IsHand(Current) && Owned(Hero.OwnedArms,Current) ? FString(Zh ? TEXT("已拥有") : TEXT("OWNED"))
        : Bill.Deal == EDeal::Full ? FString(Zh ? TEXT("已满") : TEXT("FULL"))
        : FString::Printf(TEXT("%s   %s  $%d"), Pad?TEXT("→"):TEXT("E"), Zh ? TEXT("购买") : TEXT("BUY"), Bill.Dollars);
    Block(23,674,199,54,Bill.Accepted() ? Pop : TideInk(0x364842));
    Print(Buy,122,686,1.04f,Bill.Accepted() ? Black : White,true);
    const bool CanEquip = Owned(Hero.OwnedArms,Current) || (Current == Grenade && Hero.Grenades);
    if (Pad) Print(CanEquip ? (Zh ? TEXT("△   装备并退出") : TEXT("△   EQUIP & EXIT")) : (Zh ? TEXT("△   离开") : TEXT("△   EXIT")),351,685,1.05f,White,true);
    else Print(CanEquip ? (Zh ? TEXT("F   装备并退出") : TEXT("F   EQUIP & EXIT")) : (Zh ? TEXT("F   离开") : TEXT("F   EXIT")), 351,685,1.11f,White,true);
    const TCHAR* Practice = Shop->Exhibit
        ? (Zh ? TEXT("店外试打     红沙袋和 07 号坦克     Q  离开") : TEXT("BAG + MANTIS 07 OUTSIDE     Q  EXIT"))
        : (Zh ? TEXT("店外红沙袋试打     左键  挥打     Q  离开") : TEXT("RED BAG OUTSIDE    LMB  SWING    Q  EXIT"));
    if (Pad)
        Print(Zh?TEXT("十字键右  购买     十字键下  直接离开"):TEXT("D-pad right   Buy      Down   Leave"),27,755,.86f,Muted);
    else Print(Current==Grenade ? (Zh?TEXT("G 快投    Tab 选手雷    右键预览轨迹    Q 离开"):TEXT("G  QUICK THROW    TAB  SELECT    RMB  PREVIEW"))
        : Current==Bean ? Practice
        : (Zh ? TEXT("滚轮或键位选择     Q  离开     已有枪械只补弹") : TEXT("SCROLL OR KEYS    Q  EXIT    OWNED GUNS REFILL")),27,755,.86f,Muted);
    return true;
}
