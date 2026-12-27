// clang++ -std=c++20 -I Source/GulfPrototype Tools/Playtest/armory_stock.cpp -o "$TMPDIR/ph-stock"
#include "PalmArmoryStock.h"

#include <cassert>
#include <initializer_list>
#include <cstdio>
using namespace PalmArmory;

int main()
{
    static_assert(Has(All, 5) && Has(All, 6) && Has(All, 10) && !Has(All, 11) && !Has(All, -1));
    static_assert(Cycle(1, 0, 1) == 0 && Cycle(17, 0, -1) == 4 && Cycle(17, 4, 1) == 0);
    int Cases = 0;
    static_assert(!HasBean(All) && !HasBlade(All) && !Has(BeanBit | BladeBit, Twin) && Rows == 15);
    // Every initial gun combination, including a starter with only the pistol.
    // Both reasons for refusal must leave all other balances exactly intact.
    for (int I=0; I<Guns; ++I)
    {
        assert(SlotOf(RowFor(I)) == I && Has(All,I));
        assert(RangeSafe(I) == (I != 5));
        assert(Cycle(All,I,1) == (I+1)%Guns);
        assert(Cycle(All,I,-1) == (I+Guns-1)%Guns);
        assert(Cycle(1u<<RowFor(I),I,1) == I);
    }
    for (int Row : {Bean,Blade})
    for (unsigned Start = 0; Start <= All; Start = (Start - All) & All)
    {
        const int Price = Stock[Row].Price;
        for (int Money = 0; Money <= 120; ++Money)
        {
            unsigned Owned = Start;
            int Clip[Guns] = {7,4,2,1,3,1,2,4,1,11,7}, Reserve[Guns] = {11,12,13,14,15,16,17,18,19,20,21};
            constexpr int Original[] = {7,4,2,1,3,1,2,4,1,11,7};
            int Cash = Money, Bombs = 4;
            float Shield = 31.5f;
            FTill Till{Owned, Cash, Clip, Reserve, Bombs, Shield};
            const bool Affordable = Money >= Price;
            const FQuote First = Till.Buy(Row);
            assert(First.Deal == (Affordable ? EDeal::Acquire : EDeal::Short));
            assert(First.Dollars == Price && !First.Added && !First.Loaded);
            assert(Till.Buy(Row).Deal == (Affordable ? EDeal::Full : EDeal::Short));
            assert(Till.Count(Row) == int(Affordable));
            assert(Owned == (Affordable ? Start | (1u << Row) : Start));
            assert(Cash == Money - (Affordable ? Price : 0) && Bombs == 4 && Shield == 31.5f);
            for (int J = 0; J < Guns; ++J)
            {
                assert(Clip[J] == Original[J] && Reserve[J] == 11 + J);
                assert(Cycle(Owned, J, 1) == Cycle(Start, J, 1));
                assert(Cycle(Owned, J, -1) == Cycle(Start, J, -1));
            }
            ++Cases;
        }
        if (Start == All) break;
    }
    for (int Row = 0; Row < Rows; ++Row)
    {
        if (IsHand(Row)) continue;
        const FItem& S = Stock[Row];
        for (int Have = 0; Have <= S.Limit + 5; ++Have)
        for (int Money : {0, 1, S.Refill - 1, S.Refill, 120})
        {
            int Clip[Guns] = {}, Reserve[Guns] = {}, Cash = Money, Bombs = 0;
            unsigned Owned = All;
            float Shield = 0;
            if (IsGun(Row)) Reserve[SlotOf(Row)] = Have;
            else if (Row == Grenade) Bombs = Have;
            else Shield = float(Have);
            FTill Till{Owned, Cash, Clip, Reserve, Bombs, Shield};
            const auto Q = Till.Buy(Row);
            assert(Owned == All && Cash >= 0);
            if (Q.Accepted())
            {
                assert(Q.Deal == EDeal::Refill && Q.Added <= S.Pack && Q.Added > 0);
                assert(Till.Count(Row) == Have + Q.Added && Till.Count(Row) <= S.Limit);
                assert(Money - Cash == Q.Dollars && Q.Dollars > 0 && Q.Dollars <= S.Refill);
                assert(Q.Dollars * S.Pack >= Q.Added * S.Refill);
                assert((Q.Dollars - 1) * S.Pack < Q.Added * S.Refill);
            }
            else
            {
                assert((Have >= S.Limit) ? Q.Deal == EDeal::Full : Q.Deal == EDeal::Short && Q.Dollars > Money);
                assert(Cash == Money && Till.Count(Row) == Have);
            }
            for (int J = 0; J < Guns; ++J) assert(!Clip[J] && (J == SlotOf(Row) || !Reserve[J]));
            ++Cases;
        }
        if (!IsGun(Row)) continue;
        unsigned Owned = 0;
        int Clip[Guns] = {}, Reserve[Guns] = {}, Cash = S.Price - 1, Bombs = 0;
        float Shield = 0;
        FTill Till{Owned, Cash, Clip, Reserve, Bombs, Shield};
        assert(Till.Buy(Row).Deal == EDeal::Short && !Owned && Cash == S.Price - 1);
        ++Cash;
        assert(Till.Buy(Row).Deal == EDeal::Acquire && Cash == 0 && Owned == (1u << Row));
        assert(Clip[SlotOf(Row)] == S.Pack && Reserve[SlotOf(Row)] == 2 * S.Pack);
        --Clip[SlotOf(Row)];
        Cash = S.Price;
        assert(Till.Buy(Row).Deal == EDeal::Refill && Cash == S.Price - S.Refill);
        assert(Clip[SlotOf(Row)] == S.Pack - 1 && Reserve[SlotOf(Row)] == 3 * S.Pack);
        assert(Till.Buy(-1).Deal == EDeal::Invalid && Till.Buy(Rows).Deal == EDeal::Invalid);
        Shield = 99.5f;
        Cash = 120;
        assert(Till.Buy(Vest).Dollars == 1 && Shield == 100.f);
        assert(Till.Buy(Vest).Deal == EDeal::Full && Cash == 119);
    }
    std::printf("OK %d stock / cash checks, all acquisition and boundary tests\n", Cases);
}
