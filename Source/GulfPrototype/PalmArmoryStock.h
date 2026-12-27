#pragma once

// Prices, stock limits and per-visit quotes for the single-player beach counter.
// Keep this part free of engine dependencies so the exact till maths can be tested off-line.
namespace PalmArmory
{
    // Keep the original counter rows and ownership bits intact. New
    // firearms have dense inventory slots but live on a second rack.
    constexpr int Classics = 6;
    constexpr int Grenade = Classics;
    constexpr int Vest = Grenade + 1;
    constexpr int Bean = Vest + 1;
    constexpr int Annex = Bean + 1;
    constexpr int Marksman = Classics, Triple = 7, Twin = 8, Support = 9, Hush = 10;
    constexpr int Guns = Hush + 1;
    constexpr int Blade = Annex + Guns - Classics;
    constexpr int Rows = Blade + 1;
    constexpr unsigned BeanBit = 1u << Bean;
    constexpr unsigned BladeBit = 1u << Blade;
    constexpr bool HasBean(unsigned Mask) { return (Mask & BeanBit) != 0; }
    constexpr bool HasBlade(unsigned Mask) { return (Mask & BladeBit) != 0; }
    constexpr unsigned All = ((1u << Classics) - 1u) | ((1u << Blade) - (1u << Annex));
    constexpr bool IsSlot(int Slot) { return Slot >= 0 && Slot < Guns; }
    constexpr bool IsGun(int Row) { return (Row >= 0 && Row < Classics) || (Row >= Annex && Row < Blade); }
    constexpr int RowFor(int Slot) { return !IsSlot(Slot) ? -1 : Slot < Classics ? Slot : Annex + Slot - Classics; }
    constexpr int SlotOf(int Row) { return !IsGun(Row) ? -1 : Row < Classics ? Row : Classics + Row - Annex; }
    constexpr bool Has(unsigned Mask, int Slot) { return IsSlot(Slot) && (Mask & (1u << RowFor(Slot))) != 0; }
    constexpr bool Owned(unsigned Mask, int Row) { return Row >= 0 && Row < Rows && (Mask & (1u << Row)) != 0; }
    constexpr bool IsHand(int Row) { return Row == Bean || Row == Blade; }
    constexpr bool Sidearm(int Slot) { return Slot == 0 || Slot == 1 || Slot == Hush; }
    constexpr bool Shells(int Slot) { return Slot == 4 || Slot == Twin; }
    constexpr bool Precision(int Slot) { return Slot == Marksman; }
    constexpr bool RangeSafe(int Slot) { return IsSlot(Slot) && Slot != 5; }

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
        { 0,  1, 10,  10}, { 0, 50, 20, 100}, {8, 1, 0, 1},
        {94, 8, 9, 80}, {68, 21, 7, 210}, {40, 2, 3, 48},
        {112, 60, 18, 300}, {38, 15, 5, 150}, {12, 1, 0, 1}
    };

    constexpr int Cycle(unsigned Mask, int Current, int Delta)
    {
        if (!IsSlot(Current) || (Delta != 1 && Delta != -1)) return Current;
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
        if (IsHand(Row))
        {
            if (Owned(Mask, Row)) return {EDeal::Full};
            return {Cash < Item.Price ? EDeal::Short : EDeal::Acquire, Item.Price};
        }
        if (IsGun(Row) && !Owned(Mask, Row))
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
            if (IsGun(Row)) return Reserve[SlotOf(Row)];
            if (Row == Grenade) return Grenades;
            if (Row == Vest) return int(Armor);
            if (IsHand(Row)) return Owned(Mask, Row) ? 1 : 0;
            return -1;
        }

        FQuote Buy(int Row)
        {
            const FQuote Q = Quote(Row, Mask, Count(Row), Cash);
            if (!Q.Accepted()) return Q;
            if (IsHand(Row)) Mask |= 1u << Row;
            else if (Q.Deal == EDeal::Acquire)
            {
                Mask |= 1u << Row;
                Clips[SlotOf(Row)] = Q.Loaded;
                Reserve[SlotOf(Row)] = Q.Added;
            }
            else if (IsGun(Row)) Reserve[SlotOf(Row)] += Q.Added;
            else if (Row == Grenade) Grenades += Q.Added;
            else Armor = Armor + Q.Added < 100.f ? Armor + Q.Added : 100.f;
            Cash -= Q.Dollars;
            return Q;
        }
    };
}
