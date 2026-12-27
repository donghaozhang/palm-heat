// clang++ -std=c++20 -I Source/GulfPrototype Tools/Playtest/armory_stock.cpp -o "$TMPDIR/ph-stock"
#include "PalmArmoryStock.h"

#include <cassert>
#include <initializer_list>
#include <cstdio>
using namespace PalmArmory;

int main()
{
    static_assert(Has(All, 5) && !Has(All, 6) && !Has(All, -1));
    static_assert(Cycle(1, 0, 1) == 0 && Cycle(17, 0, -1) == 4 && Cycle(17, 4, 1) == 0);
    int Cases = 0;
    static_assert(!HasBean(All) && !Has(All | BeanBit, Bean) && Rows == 9);
    // Every initial gun combination, including a starter with only the pistol.
    // Both reasons for refusal must leave all other balances exactly intact.
    for (unsigned Start = 0; Start <= All; ++Start)
    for (int Money = 0; Money <= 120; ++Money)
    {
        unsigned Owned = Start;
        int Clip[Guns] = {7,4,2,1,3,1}, Reserve[Guns] = {11,12,13,14,15,16};
        constexpr int Original[] = {7,4,2,1,3,1};
        int Cash = Money, Bombs = 4;
        float Shield = 31.5f;
        FTill Till{Owned, Cash, Clip, Reserve, Bombs, Shield};
        const bool Affordable = Money >= 8;
        const FQuote First = Till.Buy(Bean);
        assert(First.Deal == (Affordable ? EDeal::Acquire : EDeal::Short));
        assert(First.Dollars == 8 && !First.Added && !First.Loaded);
        assert(Till.Buy(Bean).Deal == (Affordable ? EDeal::Full : EDeal::Short));
        assert(Till.Count(Bean) == int(Affordable));
        assert(Owned == (Affordable ? Start | BeanBit : Start));
        assert(Cash == Money - (Affordable ? 8 : 0) && Bombs == 4 && Shield == 31.5f);
        for (int J = 0; J < Guns; ++J)
        {
            assert(Clip[J] == Original[J] && Reserve[J] == 11 + J);
            assert(Cycle(Owned, J, 1) == Cycle(Start, J, 1));
            assert(Cycle(Owned, J, -1) == Cycle(Start, J, -1));
        }
        ++Cases;
    }
    for (int Row = 0; Row < Bean; ++Row)
    {
        const FItem& S = Stock[Row];
        for (int Have = 0; Have <= S.Limit + 5; ++Have)
        for (int Money : {0, 1, S.Refill - 1, S.Refill, 120})
        {
            int Clip[Guns] = {}, Reserve[Guns] = {}, Cash = Money, Bombs = 0;
            unsigned Owned = All;
            float Shield = 0;
            if (IsGun(Row)) Reserve[Row] = Have;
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
            for (int J = 0; J < Guns; ++J) assert(!Clip[J] && (J == Row || !Reserve[J]));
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
        assert(Clip[Row] == S.Pack && Reserve[Row] == 2 * S.Pack);
        --Clip[Row];
        Cash = S.Price;
        assert(Till.Buy(Row).Deal == EDeal::Refill && Cash == S.Price - S.Refill);
        assert(Clip[Row] == S.Pack - 1 && Reserve[Row] == 3 * S.Pack);
        assert(Till.Buy(-1).Deal == EDeal::Invalid && Till.Buy(Rows).Deal == EDeal::Invalid);
        Shield = 99.5f;
        Cash = 120;
        assert(Till.Buy(Vest).Dollars == 1 && Shield == 100.f);
        assert(Till.Buy(Vest).Deal == EDeal::Full && Cash == 119);
    }
    std::printf("OK %d stock / cash checks, all acquisition and boundary tests\n", Cases);
}
