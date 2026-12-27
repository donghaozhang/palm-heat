#pragma once

// Prices, stock limits and per-visit quotes for the single-player beach counter.
// Keep this part free of engine dependencies so the exact till maths can be tested off-line.
namespace PalmArmory
{
    constexpr int Guns = 6;
    constexpr int Grenade = Guns;
    constexpr int Vest = Grenade + 1;
    // Bunches occupy a distinct ownership bit. They must never index the gun
    // arrays or the six-sector ammunition cycle, including on a light start.
    constexpr int Bean = Vest + 1;
    constexpr int Rows = Bean + 1;
    constexpr unsigned BeanBit = 1u << Bean;
    constexpr bool HasBean(unsigned Mask) { return (Mask & BeanBit) != 0; }
    constexpr unsigned All = (1u << Guns) - 1u;

    struct FItem
    {
        int Price;
        int Pack;
        int Refill;
        int Limit;
    };

    // A new sidearm / long arm comes with one full clip and two spare clips.
    // For a gun already carried the counter charges for reserve ammunition only.
    constexpr FItem Stock[Rows] = {
        {20, 12,  4, 180}, {32,  6,  5,  90}, {54, 24,  7, 240},
        {76, 30,  9, 270}, {48,  5,  6,  60}, {98,  1, 18,   9},
        { 0,  1, 10,  10}, { 0, 50, 20, 100}, {8, 1, 0, 1}
    };

    constexpr bool IsGun(int Row) { return Row >= 0 && Row < Guns; }
    constexpr bool Has(unsigned Mask, int Row) { return IsGun(Row) && (Mask & (1u << Row)) != 0; }
    constexpr int Cycle(unsigned Mask, int Current, int Delta)
    {
        if (!IsGun(Current) || (Delta != 1 && Delta != -1)) return Current;
        for (int Step = 1; Step <= Guns; ++Step)
        {
            const int Slot = (Current + Step * Delta + Guns) % Guns;
            if (Has(Mask, Slot)) return Slot;
        }
        return Current;
    }

    enum class EDeal : unsigned char { Invalid, Full, Short, Acquire, Refill };

    struct FQuote
    {
        EDeal Deal = EDeal::Invalid;
        int Dollars = 0;
        int Added = 0;
        int Loaded = 0;
        constexpr bool Accepted() const { return Deal == EDeal::Acquire || Deal == EDeal::Refill; }
    };

    constexpr FQuote Quote(int Row, unsigned Mask, int Have, int Cash)
    {
        if (Row < 0 || Row >= Rows || Have < 0 || Cash < 0) return {};
        const FItem& Item = Stock[Row];
        if (Row == Bean)
        {
            if (HasBean(Mask)) return {EDeal::Full};
            return {Cash < Item.Price ? EDeal::Short : EDeal::Acquire, Item.Price};
        }
        if (IsGun(Row) && !Has(Mask, Row))
            return {Cash < Item.Price ? EDeal::Short : EDeal::Acquire, Item.Price, 2 * Item.Pack, Item.Pack};
        if (Have >= Item.Limit) return {EDeal::Full};
        const int Room = Item.Limit - Have;
        const int Units = Room < Item.Pack ? Room : Item.Pack;
        const int Price = (Item.Refill * Units + Item.Pack - 1) / Item.Pack;
        return {Cash < Price ? EDeal::Short : EDeal::Refill, Price, Units};
    }

    // Re-read the live balances at checkout. A quote on the HUD is never an authority.
    struct FTill
    {
        unsigned& Mask;
        int& Cash;
        int (&Clips)[Guns];
        int (&Reserve)[Guns];
        int& Grenades;
        float& Armor;

        int Count(int Row) const
        {
            if (IsGun(Row)) return Reserve[Row];
            if (Row == Grenade) return Grenades;
            if (Row == Vest) return int(Armor);
            if (Row == Bean) return HasBean(Mask) ? 1 : 0;
            return -1;
        }

        FQuote Buy(int Row)
        {
            const FQuote Q = Quote(Row, Mask, Count(Row), Cash);
            if (!Q.Accepted()) return Q;
            if (Row == Bean) Mask |= BeanBit;
            else if (Q.Deal == EDeal::Acquire)
            {
                Mask |= 1u << Row;
                Clips[Row] = Q.Loaded;
                Reserve[Row] = Q.Added;
            }
            else if (IsGun(Row)) Reserve[Row] += Q.Added;
            else if (Row == Grenade) Grenades += Q.Added;
            else Armor = Armor + Q.Added < 100.f ? Armor + Q.Added : 100.f;
            Cash -= Q.Dollars;
            return Q;
        }
    };
}
