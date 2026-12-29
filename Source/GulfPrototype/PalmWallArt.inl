// The bills, the paint and the dirt themselves; part of PalmWallArt.cpp. Every name, number and creature is made up.

// ---- creatures and things that are used more than once, one unit tall or long round their middle

const V Bird[] = {V(-.16f, .02f), V(-.1f, -.1f), V(.06f, -.13f), V(.2f, -.08f), V(.36f, .02f), V(.22f, .06f), V(.1f, .12f), V(-.06f, .13f)};
const V BirdNeck[] = {V(-.1f, -.02f), V(-.2f, -.1f), V(-.16f, -.24f), V(-.04f, -.34f), V(-.06f, -.45f), V(-.15f, -.46f)};
const V BirdBeak[] = {V(-.15f, -.5f), V(-.24f, -.47f), V(-.29f, -.38f), V(-.25f, -.39f), V(-.2f, -.43f), V(-.14f, -.43f)};
const V BirdLeg0[] = {V(.02f, .1f), V(.03f, .3f), V(.0f, .5f)};
const V BirdLeg1[] = {V(.08f, .1f), V(.17f, .24f), V(.04f, .3f)};
const V SharkBody[] = {V(-.5f, .02f), V(-.4f, -.08f), V(-.2f, -.13f), V(-.06f, -.145f), V(.03f, -.2f), V(.09f, -.19f), V(.1f, -.12f), V(.3f, -.07f), V(.42f, -.185f), V(.5f, -.19f), V(.43f, -.03f), V(.49f, .11f), V(.36f, .04f), V(.1f, .1f), V(.03f, .175f), V(-.06f, .17f), V(-.08f, .13f), V(-.3f, .12f), V(-.44f, .09f)};
const V Hound[] = {V(-.5f, -.1f), V(-.42f, -.15f), V(-.36f, -.18f), V(-.3f, -.15f), V(-.2f, -.05f), V(-.05f, -.07f), V(.12f, -.1f), V(.27f, -.08f), V(.36f, -.1f), V(.5f, -.02f), V(.37f, -.05f), V(.34f, .03f), V(.46f, .15f), V(.52f, .24f), V(.42f, .2f), V(.27f, .1f), V(.14f, .04f), V(.0f, .09f), V(-.13f, .08f), V(-.27f, .15f), V(-.42f, .2f), V(-.5f, .18f), V(-.4f, .13f), V(-.29f, .05f), V(-.33f, -.05f), V(-.4f, -.08f)};
const V Boat[] = {V(-.5f, -.1f), V(-.2f, -.09f), V(-.02f, -.16f), V(.1f, -.16f), V(.12f, -.09f), V(.44f, -.08f), V(.46f, .06f), V(-.12f, .07f), V(-.36f, .0f)};
const V Plane[] = {V(-.5f, .03f), V(-.44f, -.03f), V(-.3f, -.055f), V(.28f, -.05f), V(.4f, -.2f), V(.48f, -.2f), V(.44f, -.03f), V(.5f, .0f), V(.3f, .05f), V(-.38f, .06f)};
const V PlaneWing[] = {V(-.1f, .0f), V(.06f, .0f), V(.24f, .24f), V(.14f, .25f)};
const V Boot[] = {V(-.13f, -.4f), V(.13f, -.4f), V(.14f, -.12f), V(.24f, .02f), V(.33f, .08f), V(.33f, .2f), V(-.17f, .2f), V(-.17f, .0f)};
const V GloveFist[] = {V(-.34f, .14f), V(-.36f, -.1f), V(-.24f, -.3f), V(.0f, -.36f), V(.24f, -.3f), V(.35f, -.1f), V(.3f, .12f), V(.06f, .22f), V(-.2f, .24f)};
const V GloveThumb[] = {V(-.18f, .06f), V(-.08f, -.08f), V(.1f, -.12f), V(.22f, -.04f), V(.14f, .1f), V(-.04f, .14f)};
const V Bottle[] = {V(-.055f, -.5f), V(.055f, -.5f), V(.055f, -.32f), V(.16f, -.2f), V(.17f, .44f), V(.13f, .5f), V(-.13f, .5f), V(-.17f, .44f), V(-.16f, -.2f), V(-.055f, -.32f)};
const V Skull[] = {V(-.3f, -.1f), V(-.24f, -.36f), V(.0f, -.47f), V(.24f, -.36f), V(.3f, -.1f), V(.22f, .1f), V(.16f, .16f), V(.15f, .34f), V(-.15f, .34f), V(-.16f, .16f), V(-.22f, .1f)};
const V Elephant[] = {V(-.44f, -.06f), V(-.4f, -.24f), V(-.24f, -.32f), V(-.12f, -.24f), V(.08f, -.3f), V(.3f, -.24f), V(.38f, -.06f), V(.38f, .28f), V(.24f, .28f), V(.22f, .1f), V(.02f, .1f), V(.0f, .28f), V(-.14f, .28f), V(-.16f, .06f), V(-.32f, .04f), V(-.36f, .2f), V(-.46f, .3f), V(-.5f, .26f), V(-.44f, .16f)};
const V Trumpet[] = {V(-.5f, -.17f), V(-.36f, -.05f), V(.3f, -.03f), V(.3f, .03f), V(-.36f, .05f), V(-.5f, .17f)};
const V Glass[] = {V(-.3f, -.36f), V(.3f, -.36f), V(.03f, .0f), V(.03f, .32f), V(.18f, .38f), V(-.18f, .38f), V(-.03f, .32f), V(-.03f, .0f)};
const V Guitar[] = {V(.0f, -.1f), V(.13f, -.06f), V(.1f, .08f), V(.19f, .24f), V(.12f, .42f), V(-.12f, .42f), V(-.19f, .24f), V(-.1f, .08f), V(-.13f, -.06f)};
const V Bolt[] = {V(.1f, -.5f), V(-.28f, .08f), V(-.04f, .06f), V(-.14f, .5f), V(.28f, -.12f), V(.04f, -.1f)};
const V Heart[] = {V(.0f, .42f), V(-.4f, .02f), V(-.38f, -.28f), V(-.16f, -.36f), V(.0f, -.18f), V(.16f, -.36f), V(.38f, -.28f), V(.4f, .02f)};
const V Crown[] = {V(-.42f, .26f), V(-.5f, -.22f), V(-.22f, .02f), V(.0f, -.34f), V(.22f, .02f), V(.5f, -.22f), V(.42f, .26f)};

void Crab(FBill& P, float X, float Y, float S, uint32 Shell, uint32 Dark)
{
    const FLinearColor C = PalmRgb(Shell), D = PalmRgb(Dark);
    for (const float Hand : {-1.f, 1.f})
    {
        for (int32 K = 0; K < 3; ++K)
        {
            const V Leg[] = {V(Hand * .2f, .08f + K * .03f), V(Hand * (.42f - K * .03f), .04f + K * .1f), V(Hand * (.47f - K * .05f), .18f + K * .09f)};
            P.B.Path(Leg, X, Y, S, S * .035f, C, true);
        }
        const V Arm[] = {V(Hand * .22f, -.04f), V(Hand * .38f, -.12f), V(Hand * .36f, -.26f)};
        P.B.Path(Arm, X, Y, S, S * .055f, C, true);
        const V Claw[] = {V(Hand * .36f, -.22f), V(Hand * .24f, -.34f), V(Hand * .3f, -.5f), V(Hand * .36f, -.38f), V(Hand * .44f, -.5f), V(Hand * .5f, -.34f)};
        P.B.Shape(Claw, X, Y, S, C, true);
        const V Stalk[] = {V(Hand * .08f, -.1f), V(Hand * .09f, -.22f)};
        P.B.Path(Stalk, X, Y, S, S * .024f, C, false);
        P.B.Disc(X + Hand * .09f * S / P.A, Y - .23f * S, .035f * S, .035f * S, PalmRgb(0xffffff));
        P.B.Disc(X + Hand * .09f * S / P.A, Y - .23f * S, .016f * S, .016f * S, D);
    }
    P.B.Disc(X, Y + .03f * S, .28f * S, .18f * S, C);
    const V Smile[] = {V(-.1f, .07f), V(.0f, .11f), V(.1f, .07f)};
    P.B.Path(Smile, X, Y, S, S * .018f, D, true);
}
void Glove(FBill& P, float X, float Y, float S, float Hand, uint32 Ink, uint32 Dark, uint32 Light)
{
    TArray<V> Fist, Thumb;
    for (const V& Q : GloveFist) Fist.Add(V(Q.X * Hand, Q.Y));
    for (const V& Q : GloveThumb) Thumb.Add(V(Q.X * Hand, Q.Y));
    const V Cuff[] = {V(-.36f * Hand, .08f), V(-.2f * Hand, .3f), V(-.42f * Hand, .5f), V(-.58f * Hand, .26f)};
    P.B.Shape(Cuff, X, Y, S, PalmRgb(Light), false);
    P.B.Shape(Fist, X + .012f, Y + .012f, S, PalmRgb(Dark), true);
    P.B.Shape(Fist, X, Y, S, PalmRgb(Ink), true);
    P.B.Shape(Thumb, X + .008f * Hand, Y + .012f, S, PalmRgb(Dark), true);
    P.B.Shape(Thumb, X, Y, S, PalmRgb(Ink), true);
    const V Shine[] = {V(-.18f * Hand, -.22f), V(.0f, -.28f), V(.16f * Hand, -.24f)};
    P.B.Path(Shine, X, Y, S, S * .035f, PalmRgb(Light, .75f), true);
}
void Bather(FBill& P, float X, float Y, float S, uint32 Pink, uint32 Dark, float Legs = .022f)
{
    P.B.Path(BirdLeg0, X, Y, S, S * Legs, PalmRgb(Dark), true);
    P.B.Path(BirdLeg1, X, Y, S, S * Legs, PalmRgb(Dark), false);
    P.B.Path(BirdNeck, X, Y, S, S * .062f, PalmRgb(Pink), true);
    P.B.Shape(Bird, X, Y, S, PalmRgb(Pink), true);
    P.B.Disc(X - .13f * S / P.A, Y - .465f * S, .05f * S, .042f * S, PalmRgb(Pink));
    P.B.Shape(BirdBeak, X, Y, S, PalmRgb(Dark), true);
    P.B.Disc(X - .125f * S / P.A, Y - .475f * S, .009f * S, .009f * S, PalmRgb(Dark));
}
void Dancer(FBill& P, float X, float Y, float S, float Hand, uint32 Ink)
{
    const FLinearColor C = PalmRgb(Ink);
    const V Body[] = {V(-.05f * Hand, -.26f), V(.07f * Hand, -.27f), V(.05f * Hand, -.1f), V(.12f * Hand, .06f), V(-.1f * Hand, .06f), V(-.03f * Hand, -.1f)};
    P.B.Shape(Body, X, Y, S, C, false);
    P.B.Disc(X + .03f * Hand * S / P.A, Y - .35f * S, .05f * S, .06f * S, C);
    const V Up[] = {V(.06f * Hand, -.25f), V(.17f * Hand, -.33f), V(.13f * Hand, -.48f)}, Out[] = {V(-.04f * Hand, -.25f), V(-.18f * Hand, -.17f), V(-.25f * Hand, -.28f)};
    const V Leg0[] = {V(-.05f * Hand, .04f), V(-.12f * Hand, .26f), V(-.09f * Hand, .48f)}, Leg1[] = {V(.07f * Hand, .04f), V(.19f * Hand, .22f), V(.11f * Hand, .44f)};
    P.B.Path(Up, X, Y, S, S * .035f, C, true); P.B.Path(Out, X, Y, S, S * .035f, C, true);
    P.B.Path(Leg0, X, Y, S, S * .05f, C, true); P.B.Path(Leg1, X, Y, S, S * .05f, C, true);
}

void PaintBill(FBill& P, int32 I)
{
    FPalmBrush& B = P.B;
    switch (I)
    {
    case 0:     // a band
        P.Ground(0x2c1b63, 0xff6a45);
        P.Sun(.5f, .46f, .235f, 0xffe27a, 0xff2f7e, 7);
        B.Box(-.01f, .64f, 1.01f, 1.01f, PalmRgb(0x1b1147));
        for (int32 K = 0; K < 6; ++K) B.Box(.5f - .3f / (1 + K * .55f), .652f + K * .017f, .5f + .3f / (1 + K * .55f), .657f + K * .017f, PalmRgb(0xff5d8a, .85f - K * .1f));
        P.Palm(.13f, .68f, .5f, 0x150c36, .09f); P.Palm(.9f, .69f, .42f, 0x150c36, -.1f);
        P.Loud(TEXT("THE TIDE KINGS"), .06f, .055f, .92f, .185f, 0xfff1c9, 0xff2d78, .012f);
        P.Say(TEXT("LIVE ON THE PIER"), .1f, .765f, .9f, .81f, 0x62e3e8);
        P.Say(TEXT("SAT JULY 19  8 PM"), .1f, .825f, .9f, .875f, 0xffe27a);
        P.Band(.905f, 1.01f, 0xff2d78);
        P.Say(TEXT("NEON COAST RADIO"), .12f, .93f, .88f, .972f, 0xffffff);
        break;
    case 1:     // a fight
        P.Ground(0xf6d65f, 0xeeb234);
        P.Rays(.5f, .5f, 14, 0xffffff, .28f);
        P.Band(-.01f, .19f, 0xbf1d25);
        P.Loud(TEXT("FIGHT NIGHT"), .05f, .035f, .94f, .155f, 0xfff6dc, 0x5a0a10, .01f);
        Glove(P, .3f, .42f, .33f, 1.f, 0xc8202a, 0x6a0c12, 0xfff2df);
        Glove(P, .7f, .42f, .33f, -1.f, 0x1f4fa3, 0x0d2350, 0xfff2df);
        P.Burst(.5f, .41f, .075f, .115f, 12, 0x15110f);
        P.Say(TEXT("VS"), .42f, .372f, .58f, .448f, 0xffd84d);
        P.Say(TEXT("KID CORAL"), .06f, .6f, .94f, .685f, 0xbf1d25);
        P.Say(TEXT("IRON MANGO"), .06f, .705f, .94f, .79f, 0x1b3f86);
        P.Band(.825f, .9f, 0x15110f);
        P.Say(TEXT("12 ROUNDS"), .22f, .84f, .78f, .885f, 0xffd84d);
        P.Say(TEXT("BEACH ARENA  FRI 9 PM"), .07f, .925f, .93f, .97f, 0x15110f);
        break;
    case 2:     // a motel
    {
        P.Ground(0x18b0ad, 0x0c5f78);
        P.Dots(0.f, .55f, 1.f, 1.f, .022f, .05f, .34f, 0x0a4a60, .7f);
        const V Sign[] = {V(-.3f, -.16f), V(.24f, -.22f), V(.24f, .02f), V(-.02f, .06f), V(.02f, .2f), V(-.13f, .23f), V(-.17f, .1f), V(-.3f, .12f)};
        B.Shape(Sign, .53f, .28f, 1.02f, PalmRgb(0x083746), false);
        B.Shape(Sign, .51f, .265f, 1.02f, PalmRgb(0xffd23f), false);
        P.Say(TEXT("PELICAN"), .14f, .1f, .82f, .23f, 0xd2213a, true, -.11f);
        P.Say(TEXT("MOTEL"), .12f, .262f, .47f, .345f, 0x123a52, true, -.11f);
        for (int32 K = 0; K < 11; ++K) B.Disc(.12f + K * .068f, .087f + .062f - K * .0062f - .015f, .011f, .011f, PalmRgb(K & 1 ? 0xffffff : 0xff7a3d));
        P.Burst(.67f, .63f, .15f, .19f, 16, 0xf23d5b, .1f);
        P.Say(TEXT("ROOMS"), .53f, .55f, .81f, .6f, 0xffffff, true, -.09f);
        P.Say(TEXT("$18"), .5f, .61f, .84f, .72f, 0xffe27a, true, -.09f);
        P.Palm(.2f, .86f, .46f, 0x06303f, .1f);
        P.Band(.86f, .95f, 0xfdf3d8);
        P.Say(TEXT("COLOR TV  POOL  ICE"), .06f, .88f, .94f, .93f, 0x0c5f78);
        break;
    }
    case 3:     // second-hand cars
        P.Ground(0xfbf3df, 0xf4e3bd);
        P.Rays(.5f, .5f, 18, 0xf6c445, .55f);
        P.Band(-.01f, .16f, 0x1c3f94);
        P.Say(TEXT("LUCKY LOU"), .08f, .035f, .92f, .13f, 0xffdf55);
        P.Loud(TEXT("USED CARS"), .05f, .19f, .94f, .345f, 0xd5202b, 0x2a0a0c, .012f);
        P.Car(.5f, .52f, .62f, 0xd5202b, 0x9fd6e8, 0x191414, 0xe9e4d8);
        P.Burst(.74f, .71f, .125f, .16f, 14, 0xffdf55, .2f);
        P.Say(TEXT("NO CASH?"), .57f, .685f, .91f, .735f, 0x1c3f94, true, -.12f);
        P.Loud(TEXT("NO PROBLEM!"), .05f, .8f, .94f, .885f, 0x1c3f94, 0xf6c445, .008f);
        P.Say(TEXT("OPEN SUNDAYS"), .06f, .665f, .5f, .71f, 0x191414);
        P.Band(.915f, 1.01f, 0xd5202b);
        for (int32 K = 0; K < 7; ++K) P.Star(.08f + K * .14f, .958f, .026f, 0xfff6dc);
        break;
    case 4:     // crab
        P.Ground(0x14598c, 0x052a4a);
        for (int32 K = 0; K < 4; ++K) P.Wave(.34f + K * .13f, .02f, .16f, K * .37f, K & 1 ? 0x0d4676 : 0x10507f);
        P.Loud(TEXT("KING CRAB"), .06f, .05f, .94f, .17f, 0xffffff, 0xd8432b, .01f);
        Crab(P, .5f, .47f, .62f, 0xf2562f, 0x3b0d08);
        P.Loud(TEXT("ALL YOU CAN EAT"), .05f, .71f, .94f, .8f, 0xffd84d, 0x3b0d08, .008f);
        P.Burst(.8f, .27f, .085f, .11f, 12, 0xffd84d);
        P.Say(TEXT("$7.95"), .68f, .245f, .92f, .297f, 0xb3261c, true, -.1f);
        for (int32 K = 0; K < 36; ++K) B.Box((K % 18) / 18.f, .86f + (K / 18) * .038f, (K % 18 + 1) / 18.f, .898f + (K / 18) * .038f, PalmRgb((K % 18 + K / 18) & 1 ? 0xffffff : 0xd8432b));
        P.Say(TEXT("OPEN SUNDAYS"), .2f, .95f, .8f, .985f, 0xffffff);
        break;
    case 5:     // a dance hall
        P.Ground(0x130926, 0x46105c);
        P.Rays(.5f, .3f, 11, 0x2fd9e6, .2f, .15f); P.Rays(.5f, .3f, 7, 0xff3f9d, .22f, .6f);
        B.Line(.5f, 0.f, .5f, .2f, .005f, PalmRgb(0xd9d2f0));
        B.Disc(.5f, .3f, .125f, .125f, PalmRgb(0xb9b4da));
        for (int32 Y = -4; Y <= 4; ++Y) for (int32 X = -4; X <= 4; ++X)
        {
            const float R = FMath::Sqrt(float(X * X + Y * Y)) / 4.4f;
            if (R < 1.f) B.Box(.5f + (X * .0262f - .0105f) / P.A, .3f + Y * .0262f - .0105f, .5f + (X * .0262f + .0105f) / P.A, .3f + Y * .0262f + .0105f, PalmRgb((X * 7 + Y * 13 + 91) % 5 == 0 ? 0xffffff : (X * 5 + Y * 3 + 70) % 3 == 0 ? 0x6fd8ec : (X + Y) & 1 ? 0x7d6fb8 : 0xe06fb4));
        }
        Dancer(P, .27f, .67f, .36f, 1.f, 0x0a0414); Dancer(P, .74f, .67f, .36f, -1.f, 0x0a0414); Dancer(P, .5f, .7f, .32f, 1.f, 0x0a0414);
        P.Say(TEXT("CLUB"), .1f, .045f, .36f, .11f, 0x6fe8f0);
        P.Loud(TEXT("MIRAGE"), .06f, .47f, .94f, .6f, 0xff4fa8, 0x3b0a4c, .012f);
        P.Band(.86f, 1.01f, 0x0a0414);
        P.Say(TEXT("LADIES FREE TIL 10"), .08f, .875f, .92f, .925f, 0xffe27a);
        P.Say(TEXT("DRESS SHARP"), .26f, .945f, .74f, .98f, 0x6fe8f0);
        break;
    case 6:     // an election
    {
        P.Ground(0xf6f1e4, 0xeee6d2);
        P.Band(-.01f, .1f, 0x1f3f8f);
        for (int32 K = 0; K < 6; ++K) P.Star(.1f + K * .16f, .05f, .03f, 0xffffff);
        const V Bust[] = {V(-.4f, .5f), V(-.36f, .26f), V(-.13f, .14f), V(.13f, .14f), V(.36f, .26f), V(.4f, .5f)};
        const V Hair[] = {V(-.17f, -.06f), V(-.21f, -.26f), V(-.13f, -.44f), V(.07f, -.48f), V(.22f, -.36f), V(.19f, -.06f)}, Neck[] = {V(-.075f, .0f), V(.085f, .0f), V(.1f, .17f), V(.0f, .25f), V(-.09f, .17f)}, Shirt[] = {V(-.13f, .13f), V(.0f, .24f), V(.13f, .13f), V(.1f, .34f), V(.0f, .5f), V(-.1f, .34f)};
        B.Disc(.5f, .33f, .235f, .235f, PalmRgb(0xcfe0ee));
        B.Shape(Bust, .5f, .37f, .42f, PalmRgb(0x1f3f8f), false); B.Shape(Shirt, .5f, .37f, .42f, PalmRgb(0xffffff), false);
        B.Shape(Hair, .5f, .37f, .42f, PalmRgb(0x4d2c16), true); B.Shape(Neck, .5f, .37f, .42f, PalmRgb(0xdcb28f), false);
        const V Face[] = {V(-.15f, -.08f), V(-.15f, -.24f), V(-.02f, -.32f), V(.13f, -.28f), V(.16f, -.1f), V(.08f, .06f), V(-.07f, .06f)};
        B.Shape(Face, .5f, .37f, .42f, PalmRgb(0xf3d2b3), true);
        B.Box(.41f, .29f, .485f, .315f, PalmRgb(0x14100f), .006f); B.Box(.52f, .29f, .595f, .315f, PalmRgb(0x14100f), .006f); B.Line(.48f, .298f, .525f, .298f, .005f, PalmRgb(0x14100f));
        const V Grin[] = {V(-.07f, -.02f), V(.01f, .01f), V(.09f, -.03f)};
        B.Path(Grin, .5f, .37f, .42f, .009f, PalmRgb(0xffffff), true);
        const V Tie[] = {V(-.035f, .14f), V(.035f, .14f), V(.06f, .44f), V(.0f, .5f), V(-.06f, .44f)};
        B.Shape(Tie, .5f, .37f, .42f, PalmRgb(0xd3202e), false);
        P.Loud(TEXT("DELMAR"), .05f, .59f, .94f, .74f, 0xd3202e, 0x1f3f8f, .01f);
        P.Say(TEXT("FOR MAYOR"), .14f, .77f, .86f, .845f, 0x1f3f8f);
        P.Band(.875f, 1.01f, 0xd3202e);
        P.Say(TEXT("CLEAN BEACHES"), .06f, .905f, .5f, .965f, 0xffffff); P.Say(TEXT("CLEAN HANDS"), .56f, .905f, .94f, .965f, 0xffffff);
        break;
    }
    case 7:     // a circus
        P.Ground(0xf7c531, 0xf2a01f);
        P.Rays(.5f, .5f, 16, 0xd2222d, 1.f, .1f);
        B.Disc(.5f, .47f, .275f, .275f, PalmRgb(0xfbeecb)); B.Ring(.5f, .47f, .275f, .012f, PalmRgb(0x1d3f7d));
        B.Disc(.5f, .665f, .085f, .085f, PalmRgb(0x1d3f7d)); B.Disc(.5f, .665f, .085f, .03f, PalmRgb(0xf7c531));
        B.Shape(Elephant, .51f, .45f, .4f, PalmRgb(0x5d6f8c), true);
        B.Disc(.4f, .39f, .05f, .065f, PalmRgb(0x7f90aa)); B.Disc(.33f, .355f, .008f, .008f, PalmRgb(0x10131c));
        B.Shape(Crown, .405f, .3f, .1f, PalmRgb(0xd2222d), false);
        P.Band(.03f, .17f, 0x1d3f7d);
        P.Say(TEXT("GRAND CIRCUS"), .07f, .055f, .93f, .145f, 0xfbeecb);
        P.Loud(TEXT("ZANZARA"), .05f, .765f, .94f, .895f, 0xfbeecb, 0x1d3f7d, .014f);
        P.Band(.925f, 1.01f, 0x1d3f7d);
        P.Say(TEXT("3 RINGS  40 CLOWNS  1 ELEPHANT"), .05f, .945f, .95f, .98f, 0xf7c531);
        break;
    case 8:     // speedboats
    {
        P.Ground(0xffcf4a, 0xff6f52);
        P.Sun(.72f, .36f, .17f, 0xfff3c0, 0xffa13d, 0);
        P.Wave(.6f, .02f, .2f, .2f, 0x0f6f8f); P.Wave(.66f, .025f, .26f, .6f, 0x0a4f70); P.Wave(.74f, .02f, .2f, .1f, 0x083a56);
        const V Spray[] = {V(-.06f, .06f), V(.2f, -.05f), V(.55f, -.24f), V(.46f, -.06f), V(.7f, -.05f), V(.5f, .07f)};
        B.Shape(Spray, .52f, .57f, .5f, PalmRgb(0xffffff, .92f), true);
        B.Shape(Boat, .46f, .53f, .56f, PalmRgb(0xffffff), false);
        const V Stripe[] = {V(-.44f, -.06f), V(.44f, -.035f), V(.45f, .02f), V(-.3f, .0f)};
        B.Shape(Stripe, .46f, .53f, .56f, PalmRgb(0xe2244f), false);
        B.Disc(.45f, .42f, .02f, .024f, PalmRgb(0x1a1a22));
        P.Loud(TEXT("BAY 200"), .06f, .05f, .92f, .22f, 0xffffff, 0xe2244f, .014f);
        P.Say(TEXT("SPEEDBOAT RACE"), .07f, .775f, .93f, .855f, 0xffcf4a);
        P.Say(TEXT("SUNDAY NOON"), .2f, .89f, .8f, .95f, 0xffffff);
        break;
    }
    case 9:     // a film with teeth
    {
        P.Ground(0x06140d, 0x1f5a34);
        P.Sun(.5f, .3f, .2f, 0xe9f7c4, 0x9ed06a, 0);
        const V Head[] = {V(-.5f, .3f), V(-.46f, .06f), V(-.28f, -.05f), V(-.18f, -.18f), V(-.04f, -.1f), V(.04f, -.1f), V(.18f, -.18f), V(.28f, -.05f), V(.46f, .06f), V(.5f, .3f), V(.3f, .22f), V(.0f, .26f), V(-.3f, .22f)};
        B.Shape(Head, .5f, .5f, .74f, PalmRgb(0x12361f), true);
        for (const float Hand : {-1.f, 1.f}) { B.Disc(.5f + Hand * .185f, .4f, .035f, .025f, PalmRgb(0xffd53a)); B.Disc(.5f + Hand * .185f, .4f, .007f, .024f, PalmRgb(0x120a05)); }
        for (int32 K = 0; K < 11; ++K)
        {
            const V Tooth[] = {V(-.035f, .0f), V(.035f, .0f), V(.0f, .085f + .03f * (K & 1))};
            B.Shape(Tooth, .06f + K * .088f, .66f + .012f * FMath::Abs(K - 5), 1.f, PalmRgb(0xf4f0d8), false);
        }
        B.Box(-.01f, .77f, 1.01f, 1.01f, PalmRgb(0x040a06));
        P.Loud(TEXT("CROC NIGHT"), .05f, .05f, .94f, .19f, 0xe5262b, 0x2a0405, .012f);
        for (int32 K = 0; K < 9; ++K) B.Box(.1f + K * .097f, .17f, .113f + K * .097f, .205f + .035f * ((K * 5) % 4), PalmRgb(0xe5262b), .008f);
        P.Say(TEXT("IT CAME UP THE DRAIN"), .08f, .8f, .92f, .85f, 0xe9f7c4);
        P.Say(TEXT("DRIVE-IN ALL WEEK"), .16f, .89f, .84f, .945f, 0xffd53a);
        break;
    }
    case 10:    // a film with a road
    {
        P.Ground(0x0a1030, 0x3c4a8c);
        for (int32 K = 0; K < 40; ++K) B.Disc(FPalmBrush::Noise(K * 3.7f, .5f, 5u), .02f + .42f * FPalmBrush::Noise(K * 5.3f, .5f, 9u), .0022f, .0022f, PalmRgb(0xffffff, .8f));
        P.Sun(.73f, .21f, .085f, 0xfff7da, 0xf4dca0, 0);
        B.Box(-.01f, .52f, 1.01f, 1.01f, PalmRgb(0x0c2a4c));
        const V Road[] = {V(-.03f, -.22f), V(.03f, -.22f), V(.62f, .5f), V(-.62f, .5f)};
        B.Shape(Road, .5f, .74f, 1.f, PalmRgb(0x15151d), false);
        for (int32 K = 0; K < 5; ++K) { const float Y = .54f + K * K * .017f, D = .006f + K * .006f; const V Dash[] = {V(-D * .22f, .0f), V(D * .22f, .0f), V(D * .3f, D), V(-D * .3f, D)}; B.Shape(Dash, .5f, Y, 1.f, PalmRgb(0xf5d24a), false); }
        const V Front[] = {V(-.3f, .1f), V(-.3f, -.03f), V(-.2f, -.06f), V(-.14f, -.17f), V(.14f, -.17f), V(.2f, -.06f), V(.3f, -.03f), V(.3f, .1f)};
        B.Shape(Front, .5f, .76f, .62f, PalmRgb(0x07070c), false);
        for (const float Hand : {-1.f, 1.f}) { B.Disc(.5f + Hand * .2f, .775f, .055f, .04f, PalmRgb(0xfff3b8, .35f), .06f); B.Disc(.5f + Hand * .2f, .775f, .026f, .016f, PalmRgb(0xfffbe6)); }
        B.Box(.32f, .79f, .68f, .797f, PalmRgb(0xe2244f));
        P.Loud(TEXT("MIDNIGHT"), .06f, .055f, .64f, .15f, 0xff4f7d, 0x240a2c, .008f);
        P.Loud(TEXT("CAUSEWAY"), .06f, .33f, .94f, .47f, 0xffffff, 0xe2244f, .01f);
        P.Say(TEXT("HE HAS UNTIL DAWN"), .15f, .92f, .85f, .965f, 0xf5d24a);
        break;
    }
    case 11:    // roller skates
        P.Ground(0xff5fa5, 0xff8a5c);
        for (int32 K = 0; K < 3; ++K) { const V Stripe[] = {V(-.8f, .5f - K * .07f), V(.8f, -.4f - K * .07f), V(.8f, -.455f - K * .07f), V(-.8f, .445f - K * .07f)}; B.Shape(Stripe, .5f, .56f, 1.f, PalmRgb(K == 0 ? 0xffe05a : K == 1 ? 0x36d0d8 : 0x6a2fa0), false); }
        B.Shape(Boot, .5f, .47f, .52f, PalmRgb(0xffffff), true);
        B.Box(.36f, .575f, .74f, .6f, PalmRgb(0x6a2fa0), .01f);
        for (const float At : {.41f, .67f}) { B.Disc(At, .635f, .042f, .042f, PalmRgb(0xffe05a)); B.Disc(At, .635f, .016f, .016f, PalmRgb(0x6a2fa0)); }
        for (int32 K = 0; K < 5; ++K) B.Line(.44f, .31f + K * .035f, .56f, .325f + K * .035f, .007f, PalmRgb(0xe2244f));
        P.Loud(TEXT("ROLLER"), .06f, .05f, .7f, .165f, 0xffffff, 0x6a2fa0, .012f);
        P.Loud(TEXT("DISCO"), .34f, .73f, .94f, .86f, 0xffffff, 0x6a2fa0, .012f);
        P.Band(.9f, 1.01f, 0x3a1560);
        P.Say(TEXT("SKATE TIL 2 AM"), .14f, .925f, .86f, .972f, 0xffe05a);
        break;
    case 12:    // surf
    {
        P.Ground(0xfdeec2, 0xf9d890);
        P.Sun(.3f, .34f, .16f, 0xff8b3d, 0xf2464f, 5);
        const V Curl[] = {V(-.7f, .42f), V(-.7f, .16f), V(-.36f, .1f), V(-.1f, -.1f), V(.14f, -.27f), V(.38f, -.25f), V(.46f, -.1f), V(.36f, -.05f), V(.3f, -.13f), V(.2f, -.1f), V(.18f, .06f), V(.34f, .2f), V(.7f, .24f), V(.7f, .42f)};
        B.Shape(Curl, .5f, .6f, 1.f, PalmRgb(0x0e8f9a), true);
        B.Path(TConstArrayView<V>(Curl + 2, 6), .5f, .615f, 1.f, .012f, PalmRgb(0xffffff), true);
        for (int32 K = 0; K < 4; ++K) { const V In[] = {V(-.4f + K * .09f, .3f - K * .015f), V(-.12f + K * .07f, .1f - K * .03f), V(.1f + K * .03f, -.08f - K * .03f)}; B.Path(In, .5f, .62f, 1.f, .006f, PalmRgb(0x8fe0dc, .8f), true); }
        const V Rider[] = {V(-.03f, -.05f), V(.0f, -.11f), V(.03f, -.05f), V(.055f, .02f), V(.02f, .0f), V(-.05f, .035f)};
        B.Shape(Rider, .36f, .575f, 1.1f, PalmRgb(0x2a1420), true); B.Disc(.365f, .445f, .016f, .018f, PalmRgb(0x2a1420));
        B.Line(.24f, .655f, .47f, .6f, .014f, PalmRgb(0xf2464f));
        P.Loud(TEXT("SURF CLASSIC"), .05f, .05f, .94f, .165f, 0x0b5d74, 0xffb14a, .01f);
        P.Band(.89f, 1.01f, 0x0b5d74);
        P.Say(TEXT("FIRST HEAT 7 AM"), .13f, .92f, .87f, .97f, 0xfdeec2);
        break;
    }
    case 13:    // oil
        P.Ground(0xffa443, 0xffd876);
        P.Rays(.5f, .52f, 20, 0xfff0b0, .5f);
        B.Disc(.5f, .5f, .27f, .27f, PalmRgb(0xfff3c4));
        B.Shape(Bottle, .515f, .53f, .56f, PalmRgb(0x7a3209, .55f), true);
        B.Shape(Bottle, .5f, .515f, .56f, PalmRgb(0xb5570f), true);
        B.Box(.445f, .22f, .555f, .29f, PalmRgb(0x4b1d06), .008f);
        B.Box(.385f, .43f, .615f, .67f, PalmRgb(0xffe9a8), .008f);
        P.Sun(.5f, .55f, .07f, 0xff7a2d, 0xe23a3f, 4);
        B.Line(.405f, .39f, .405f, .72f, .012f, PalmRgb(0xffcf8a, .8f));
        P.Loud(TEXT("SOLAZO"), .06f, .045f, .93f, .19f, 0xffffff, 0xc23b12, .012f);
        P.Say(TEXT("TANNING OIL"), .14f, .815f, .86f, .885f, 0x8a2f08);
        P.Say(TEXT("GOLD IN A BOTTLE"), .18f, .92f, .82f, .96f, 0xc23b12);
        break;
    case 14:    // a soda
        P.Ground(0xfaf0d6, 0xf3dfb4);
        B.Disc(.5f, .47f, .33f, .33f, PalmRgb(0xff8a1f)); B.Disc(.5f, .47f, .265f, .265f, PalmRgb(0xffc23a));
        B.Shape(Bottle, .5f, .48f, .72f, PalmRgb(0xe2430f), true);
        B.Box(.435f, .11f, .565f, .145f, PalmRgb(0xd8d2c4), .006f);
        B.Box(.333f, .42f, .667f, .69f, PalmRgb(0xffffff));
        P.Say(TEXT("MANGO"), .35f, .45f, .65f, .54f, 0xe2430f); P.Say(TEXT("FIZZ"), .38f, .56f, .62f, .66f, 0x1a7a4c);
        for (int32 K = 0; K < 26; ++K) B.Ring(.14f + .74f * FPalmBrush::Noise(K * 7.1f, .5f, 3u), .16f + .6f * FPalmBrush::Noise(K * 4.3f, .5f, 4u), .005f + .009f * FPalmBrush::Noise(K * 2.9f, .5f, 6u), .0035f, PalmRgb(0xffffff, .9f));
        B.Line(.375f, .3f, .375f, .4f, .013f, PalmRgb(0xffb08a, .8f));
        P.Loud(TEXT("ICE COLD"), .06f, .835f, .93f, .96f, 0x1a7a4c, 0xffc23a, .01f);
        break;
    case 15:    // a feast
        P.Ground(0xdb2a3f, 0xb01438);
        for (int32 K = 0; K < 5; ++K) P.Wave(.52f + K * .07f, .035f, .3f, K * .23f, K & 1 ? 0xffb42e : K == 2 ? 0x17a2a8 : 0xff6a2b);
        B.Shape(Trumpet, .5f, .4f, .56f, PalmRgb(0x7c0c22), true, -.38f);
        B.Shape(Trumpet, .49f, .385f, .56f, PalmRgb(0xffd23f), true, -.38f);
        for (int32 K = 0; K < 3; ++K) B.Line(.47f + K * .055f, .33f - K * .016f, .49f + K * .055f, .4f - K * .016f, .02f, PalmRgb(0xffe99a));
        for (const float At : {.2f, .82f}) { B.Line(At, .62f, At + (At < .5f ? .06f : -.06f), .78f, .016f, PalmRgb(0xf4e2bd)); B.Disc(At, .59f, .05f, .065f, PalmRgb(0x17a2a8)); B.Box(At - .065f, .575f, At + .065f, .59f, PalmRgb(0xffe99a)); }
        P.Loud(TEXT("SALSA"), .05f, .045f, .94f, .215f, 0xffe99a, 0x5e0a1e, .014f);
        P.Say(TEXT("ON THE SAND"), .18f, .815f, .82f, .875f, 0x5e0a1e);
        P.Band(.905f, 1.01f, 0x5e0a1e);
        P.Say(TEXT("3 NIGHTS  12 BANDS"), .1f, .93f, .9f, .975f, 0xffd23f);
        break;
    case 16:    // flights
    {
        P.Ground(0x57c4e5, 0xf8f0cf);
        for (int32 K = 0; K < 5; ++K) B.Disc(.12f + .2f * K, .3f + .05f * (K * 3 % 4), .07f, .018f, PalmRgb(0xffffff, .75f), .01f);
        P.Wave(.8f, .015f, .13f, 0.f, 0x1692ad); P.Wave(.83f, .015f, .17f, .5f, 0x0f7691);
        const V Isle[] = {V(-.24f, .05f), V(-.12f, -.03f), V(.02f, -.055f), V(.14f, -.025f), V(.24f, .05f)};
        B.Shape(Isle, .5f, .76f, 1.f, PalmRgb(0xf2d48a), true);
        P.Palm(.47f, .725f, .33f, 0x186a4b, .1f); P.Palm(.6f, .735f, .22f, 0x1f7d59, -.08f);
        B.Shape(Plane, .52f, .33f, .6f, PalmRgb(0xffffff), true, -.2f);
        B.Shape(PlaneWing, .5f, .335f, .6f, PalmRgb(0xd8dfe6), false, -.2f);
        const V Cheat[] = {V(-.44f, .0f), V(.42f, .0f)};
        TArray<V> Turned; for (const V& Q : Cheat) Turned.Add(V(Q.X * .98f + Q.Y * .2f, Q.X * -.2f + Q.Y * .98f));
        B.Path(Turned, .52f, .33f, .6f, .012f, PalmRgb(0xff5a3c), false);
        P.Loud(TEXT("ISLA AIR"), .06f, .045f, .93f, .17f, 0xff5a3c, 0xffffff, .008f);
        P.Band(.87f, 1.01f, 0xff5a3c);
        P.Say(TEXT("3 ISLANDS"), .06f, .9f, .5f, .97f, 0xffffff); P.Say(TEXT("1 TICKET"), .57f, .9f, .94f, .97f, 0xffe58a);
        break;
    }
    case 17:    // wrestlers
    {
        P.Ground(0xffd911, 0xf9b80a);
        P.Dots(0.f, .1f, 1.f, .75f, .03f, .1f, .36f, 0xf07d12, .8f);
        const V Head[] = {V(-.3f, -.1f), V(-.26f, -.36f), V(.0f, -.48f), V(.26f, -.36f), V(.3f, -.1f), V(.24f, .2f), V(.1f, .4f), V(-.1f, .4f), V(-.24f, .2f)};
        B.Shape(Head, .515f, .445f, .56f, PalmRgb(0x171026), true);
        B.Shape(Head, .5f, .43f, .56f, PalmRgb(0x2246b8), true);
        const V Mid[] = {V(-.05f, -.46f), V(.05f, -.46f), V(.1f, -.14f), V(.055f, .1f), V(-.055f, .1f), V(-.1f, -.14f)};
        B.Shape(Mid, .5f, .43f, .56f, PalmRgb(0xe2213c), false);
        for (const float Hand : {-1.f, 1.f})
        {
            const V Flame[] = {V(Hand * .06f, -.02f), V(Hand * .1f, -.18f), V(Hand * .2f, -.24f), V(Hand * .29f, -.22f), V(Hand * .24f, -.06f), V(Hand * .14f, .0f)};
            B.Shape(Flame, .5f, .43f, .56f, PalmRgb(0xffffff), true);
            const V Eye[] = {V(Hand * .09f, -.05f), V(Hand * .14f, -.13f), V(Hand * .23f, -.15f), V(Hand * .2f, -.06f)};
            B.Shape(Eye, .5f, .43f, .56f, PalmRgb(0x171026), true);
        }
        B.Disc(.5f, .555f, .075f, .038f, PalmRgb(0xffffff)); B.Disc(.5f, .555f, .055f, .022f, PalmRgb(0x7c1020));
        P.Loud(TEXT("MASKED"), .06f, .035f, .94f, .15f, 0xe2213c, 0x171026, .012f);
        P.Loud(TEXT("MAYHEM"), .06f, .73f, .94f, .865f, 0x2246b8, 0x171026, .012f);
        P.Band(.905f, 1.01f, 0x171026);
        P.Say(TEXT("EL PULPO VS DR SUNBURN"), .06f, .93f, .94f, .975f, 0xffd911);
        break;
    }
    case 18:    // she sees all
    {
        P.Ground(0x571f7c, 0x1a0a33);
        for (int32 K = 0; K < 22; ++K) P.Star(.04f + .92f * FPalmBrush::Noise(K * 3.1f, .5f, 21u), .2f + .56f * FPalmBrush::Noise(K * 6.7f, .5f, 22u), .006f + .012f * FPalmBrush::Noise(K * 1.9f, .5f, 23u), 0xf5d060);
        const V Palm[] = {V(-.18f, .42f), V(-.2f, .12f), V(-.33f, .0f), V(-.36f, -.12f), V(-.29f, -.13f), V(-.19f, -.02f), V(-.18f, -.32f), V(-.1f, -.33f), V(-.08f, -.06f), V(-.05f, -.42f), V(.035f, -.42f), V(.04f, -.06f), V(.09f, -.36f), V(.165f, -.34f), V(.14f, -.02f), V(.21f, -.22f), V(.28f, -.19f), V(.22f, .12f), V(.17f, .42f)};
        B.Shape(Palm, .5f, .49f, .62f, PalmRgb(0xf3c9a8), true);
        const V Lid[] = {V(-.14f, .0f), V(-.06f, -.07f), V(.06f, -.07f), V(.14f, .0f), V(.06f, .06f), V(-.06f, .06f)};
        B.Shape(Lid, .5f, .575f, .62f, PalmRgb(0xffffff), true); B.Path(Lid, .5f, .575f, .62f, .009f, PalmRgb(0x3a0f52), true, true);
        B.Disc(.5f, .572f, .034f, .034f, PalmRgb(0x1fa7a0)); B.Disc(.5f, .572f, .015f, .015f, PalmRgb(0x12061f));
        P.Say(TEXT("MADAME ZOLA"), .06f, .05f, .94f, .16f, 0xf5d060);
        P.Loud(TEXT("SEES ALL"), .14f, .785f, .86f, .885f, 0xff6fae, 0x2a0a40, .008f);
        P.Say(TEXT("PALMS  CARDS  LOST KEYS"), .08f, .925f, .92f, .965f, 0xf5d060);
        break;
    }
    case 19:    // a gym
    {
        P.Ground(0x0fbab4, 0x0a8f9c);
        const V Slash[] = {V(-.6f, .34f), V(.6f, -.22f), V(.6f, .1f), V(-.6f, .66f)};
        B.Shape(Slash, .5f, .45f, 1.f, PalmRgb(0xff4d8d), false);
        const float Tilt = -.42f;
        const auto Bar = [&](float X0, float X1, float Half, uint32 Ink) { const V Is[] = {V(X0, -Half), V(X1, -Half), V(X1, Half), V(X0, Half)}; B.Shape(Is, .5f, .46f, 1.f, PalmRgb(Ink), false, Tilt); };
        Bar(-.36f, .36f, .016f, 0x23252e);
        for (const float Hand : {-1.f, 1.f}) { Bar(FMath::Min(Hand * .17f, Hand * .215f), FMath::Max(Hand * .17f, Hand * .215f), .13f, 0x23252e); Bar(FMath::Min(Hand * .23f, Hand * .275f), FMath::Max(Hand * .23f, Hand * .275f), .1f, 0xffe14d); Bar(FMath::Min(Hand * .29f, Hand * .32f), FMath::Max(Hand * .29f, Hand * .32f), .065f, 0x23252e); }
        P.Loud(TEXT("SUNSET GYM"), .05f, .05f, .94f, .18f, 0xffffff, 0x23252e, .01f);
        P.Burst(.27f, .72f, .1f, .13f, 14, 0xffe14d); P.Star(.27f, .72f, .06f, 0xff4d8d);
        P.Band(.86f, 1.01f, 0x23252e);
        P.Say(TEXT("FIRST WEEK FREE"), .07f, .89f, .93f, .965f, 0xffe14d);
        break;
    }
    case 20:    // another band
    {
        P.Ground(0xf7f1e2, 0xefe6d0);
        for (int32 K = 0; K < 12; ++K) { B.Line(0.f, .26f + K * .028f, .62f, .26f + K * .028f, .0025f, PalmRgb(0x222230)); B.Line(K * .052f, .24f, K * .052f, .59f, .0025f, PalmRgb(0x222230)); }
        const V Tri[] = {V(-.24f, .2f), V(.0f, -.24f), V(.24f, .2f)};
        B.Shape(Tri, .58f, .47f, 1.05f, PalmRgb(0xff4f79), false); B.Path(Tri, .55f, .455f, 1.05f, .01f, PalmRgb(0x222230), false, true);
        B.Disc(.26f, .34f, .085f, .085f, PalmRgb(0x18b7b5)); P.Dots(.62f, .6f, 1.f, .78f, .024f, .2f, .3f, 0x222230);
        for (int32 K = 0; K < 3; ++K) { const V Zig[] = {V(-.12f, .0f), V(-.08f, -.03f), V(-.04f, .0f), V(.0f, -.03f), V(.04f, .0f), V(.08f, -.03f), V(.12f, .0f)}; B.Path(Zig, .2f + K * .28f, .7f - K * .2f, 1.f, .012f, PalmRgb(K == 1 ? 0x18b7b5 : 0xffc62e), true); }
        P.Palm(.58f, .64f, .34f, 0x222230, .05f);
        P.Say(TEXT("GLASS"), .05f, .04f, .66f, .185f, 0x222230);
        P.Say(TEXT("PALMS"), .34f, .775f, .95f, .895f, 0xff4f79);
        P.Say(TEXT("LIVE AT THE LAGOON"), .06f, .925f, .94f, .97f, 0x222230);
        break;
    }
    case 21:    // hounds
        P.Ground(0x1d6b3c, 0x0c3a20);
        for (int32 K = 0; K < 7; ++K) B.Line(-.02f, .33f + K * .055f + .01f * (K & 1), .3f + .08f * (K % 3), .33f + K * .055f + .01f * (K & 1), .006f, PalmRgb(0xf6f1df, .55f));
        B.Shape(Hound, .53f, .505f, .66f, PalmRgb(0x06210f), true);
        B.Shape(Hound, .515f, .49f, .66f, PalmRgb(0xf6f1df), true);
        B.Box(.43f, .435f, .6f, .53f, PalmRgb(0xe2303a), .01f); P.Say(TEXT("4"), .47f, .447f, .56f, .518f, 0xffffff);
        P.Loud(TEXT("DOG TRACK"), .05f, .05f, .94f, .205f, 0xffd548, 0x06210f, .012f);
        P.Band(.74f, .76f, 0xffd548); P.Band(.775f, .785f, 0xffd548);
        P.Say(TEXT("RACES NIGHTLY 8 PM"), .06f, .83f, .94f, .91f, 0xf6f1df);
        break;
    case 22:    // somebody wants his car back
        P.Ground(0xf3eedf, 0xe9e1cb);
        B.Frame(.04f, .028f, .96f, .972f, .008f, PalmRgb(0x17151a));
        P.Say(TEXT("HAVE YOU SEEN"), .09f, .07f, .91f, .16f, 0x17151a);
        P.Say(TEXT("THIS CAR?"), .09f, .185f, .91f, .3f, 0xc31f27);
        B.Box(.09f, .33f, .91f, .625f, PalmRgb(0xc9c1ab), PalmRgb(0x9e9682));
        P.Car(.5f, .5f, .54f, 0x232127, 0x6d685c, 0x0e0d10, 0xd8d0bb);
        P.Dots(.09f, .33f, .91f, .625f, .012f, .2f, .27f, 0x17151a, .3f);
        P.Say(TEXT("REWARD"), .09f, .665f, .91f, .81f, 0x17151a);
        P.Say(TEXT("CALL 555-0142"), .12f, .85f, .88f, .925f, 0xc31f27);
        break;
    default:    // two for one
        P.Ground(0x10304e, 0x1d6a80);
        P.Sun(.5f, .44f, .22f, 0xff9a5a, 0xf23d6d, 6);
        B.Shape(Glass, .5f, .46f, .56f, PalmRgb(0xeaf6f5, .95f), false);
        { const V Drink[] = {V(-.24f, -.29f), V(.24f, -.29f), V(.0f, -.01f)}; B.Shape(Drink, .5f, .46f, .56f, PalmRgb(0xffb52e), false); }
        B.Line(.6f, .16f, .47f, .42f, .009f, PalmRgb(0xf23d6d));
        { const V Shade[] = {V(-.13f, .04f), V(-.08f, -.05f), V(.0f, -.085f), V(.08f, -.05f), V(.13f, .04f)}; B.Shape(Shade, .34f, .235f, 1.f, PalmRgb(0x25c2b8), true, -.35f); B.Line(.34f, .235f, .42f, .37f, .006f, PalmRgb(0xe9d8b0)); }
        B.Disc(.665f, .265f, .04f, .04f, PalmRgb(0xffe27a)); B.Ring(.665f, .265f, .032f, .005f, PalmRgb(0xf59b22));
        P.Loud(TEXT("HAPPY HOUR"), .05f, .04f, .94f, .145f, 0xffe27a, 0xf23d6d, .01f);
        P.Loud(TEXT("2 FOR 1"), .12f, .725f, .88f, .86f, 0xffffff, 0xf23d6d, .012f);
        P.Say(TEXT("THE LEAKY BOAT"), .12f, .905f, .88f, .96f, 0x7fe3da);
        break;
    }
}

// Paper and a pen, or the copying machine at the library: strips to tear off along the foot of some.
void PaintFlyer(FBill& P, int32 I)
{
    FPalmBrush& B = P.B;
    static const uint32 Papers[] = {0xf5f1e6, 0xf5f1e6, 0xf7e98a, 0xf9b36b, 0xa8e08a, 0x9fd8ee, 0xf7a9c4, 0xf5f1e6};
    P.Ground(Papers[I], Papers[I]);
    const uint32 Ink = 0x1c1a20;
    switch (I)
    {
    case 0:
        P.Say(TEXT("LOST DOG"), .07f, .05f, .93f, .19f, Ink);
        B.Box(.15f, .23f, .85f, .67f, PalmRgb(0xb9b3a2));
        for (const float Hand : {-1.f, 1.f}) B.Disc(.5f + Hand * .23f, .43f, .06f, .115f, PalmRgb(0x574836));
        B.Disc(.5f, .43f, .155f, .165f, PalmRgb(0x9a7f5c)); B.Disc(.5f, .505f, .085f, .07f, PalmRgb(0xd9c7a6)); B.Disc(.5f, .47f, .03f, .022f, PalmRgb(Ink));
        for (const float Hand : {-1.f, 1.f}) B.Disc(.5f + Hand * .09f, .39f, .018f, .02f, PalmRgb(Ink));
        P.Say(TEXT("ANSWERS TO BISCUIT"), .07f, .7f, .93f, .765f, Ink);
        break;
    case 1:
    {
        P.Say(TEXT("LOST PARROT"), .06f, .05f, .94f, .17f, 0xc3202c);
        const V Body[] = {V(-.1f, -.34f), V(.06f, -.36f), V(.15f, -.22f), V(.14f, .04f), V(.04f, .2f), V(.0f, .46f), V(-.07f, .44f), V(-.08f, .16f), V(-.17f, -.04f), V(-.18f, -.24f)};
        B.Shape(Body, .5f, .45f, .56f, PalmRgb(0x2f9e44), true);
        const V Wing[] = {V(.02f, -.14f), V(.14f, -.1f), V(.12f, .08f), V(.03f, .24f), V(-.02f, .04f)};
        B.Shape(Wing, .5f, .45f, .56f, PalmRgb(0x1b6fb5), true);
        B.Disc(.425f, .3f, .035f, .038f, PalmRgb(0xffffff)); B.Disc(.42f, .3f, .012f, .012f, PalmRgb(Ink));
        const V Beak[] = {V(-.13f, -.33f), V(-.25f, -.3f), V(-.25f, -.17f), V(-.18f, -.22f), V(-.12f, -.22f)};
        B.Shape(Beak, .5f, .45f, .56f, PalmRgb(0xf2a01f), true);
        P.Say(TEXT("SWEARS A LOT"), .12f, .715f, .88f, .785f, Ink);
        break;
    }
    case 2:
    {
        P.Say(TEXT("ROOM TO RENT"), .06f, .06f, .94f, .2f, Ink);
        const V House[] = {V(-.24f, .2f), V(-.24f, -.03f), V(.0f, -.22f), V(.24f, -.03f), V(.24f, .2f)};
        B.Path(House, .5f, .45f, 1.f, .02f, PalmRgb(Ink), false, true);
        B.Box(.43f, .5f, .57f, .645f, PalmRgb(Ink)); B.Frame(.26f, .47f, .37f, .55f, .012f, PalmRgb(Ink)); B.Frame(.63f, .47f, .74f, .55f, .012f, PalmRgb(Ink));
        P.Say(TEXT("NO DRUMMERS"), .1f, .7f, .9f, .775f, 0xc3202c);
        break;
    }
    case 3:
        P.Say(TEXT("GUITAR LESSONS"), .06f, .06f, .94f, .19f, Ink);
        B.Shape(Guitar, .5f, .46f, .54f, PalmRgb(0x8a3b12), true, .6f);
        { const V Neck[] = {V(-.02f, -.52f), V(.02f, -.52f), V(.02f, .02f), V(-.02f, .02f)}; B.Shape(Neck, .5f, .46f, .54f, PalmRgb(Ink), false, .6f); }
        B.Disc(.46f, .5f, .036f, .036f, PalmRgb(Ink));
        P.Say(TEXT("555-0142"), .16f, .72f, .84f, .79f, Ink);
        break;
    case 4:
        P.Say(TEXT("YARD SALE"), .06f, .08f, .94f, .33f, Ink);
        P.Say(TEXT("SATURDAY"), .14f, .4f, .86f, .52f, 0xc3202c);
        { const V Arrow[] = {V(-.3f, -.05f), V(.06f, -.05f), V(.06f, -.14f), V(.31f, .0f), V(.06f, .14f), V(.06f, .05f), V(-.3f, .05f)}; B.Shape(Arrow, .5f, .75f, 1.f, PalmRgb(Ink), false); }
        break;
    case 5:
        P.Say(TEXT("SAVE THE PIER"), .06f, .06f, .94f, .21f, 0x12406b);
        P.Sun(.5f, .43f, .13f, 0xffffff, 0xffffff, 5);
        B.Box(.08f, .5f, .92f, .53f, PalmRgb(0x12406b)); for (int32 K = 0; K < 7; ++K) B.Box(.12f + K * .12f, .52f, .15f + K * .12f, .67f, PalmRgb(0x12406b));
        P.Wave(.68f, .02f, .16f, .2f, 0x3f8fbb);
        B.Box(0.f, .78f, 1.f, 1.f, PalmRgb(0x12406b));
        P.Say(TEXT("SATURDAY"), .2f, .84f, .8f, .93f, 0xffffff);
        break;
    case 6:
        P.Say(TEXT("DRUMMER WANTED"), .06f, .06f, .94f, .19f, Ink);
        B.Box(.24f, .4f, .76f, .62f, PalmRgb(0xc3202c)); B.Disc(.5f, .62f, .19f, .055f, PalmRgb(0xc3202c)); B.Disc(.5f, .4f, .19f, .055f, PalmRgb(0xffffff)); B.Ring(.5f, .4f, .001f, .001f, PalmRgb(Ink));
        B.Line(.24f, .42f, .24f, .61f, .012f, PalmRgb(Ink)); B.Line(.76f, .42f, .76f, .61f, .012f, PalmRgb(Ink));
        B.Line(.2f, .24f, .52f, .4f, .018f, PalmRgb(Ink)); B.Line(.82f, .24f, .5f, .39f, .018f, PalmRgb(Ink));
        P.Say(TEXT("555-0142"), .16f, .72f, .84f, .785f, Ink);
        break;
    default:
        P.Band(-.01f, .27f, 0x1f5fa8);
        P.Say(TEXT("MOVING?"), .08f, .06f, .92f, .21f, 0xffffff);
        B.Box(.12f, .4f, .64f, .66f, PalmRgb(0xf0a21e)); { const V Cab[] = {V(.0f, .13f), V(.0f, -.06f), V(.09f, -.06f), V(.16f, .02f), V(.16f, .13f)}; B.Shape(Cab, .65f, .53f, 1.f, PalmRgb(0x1f5fa8), false); }
        for (const float At : {.27f, .74f}) { B.Disc(At, .67f, .045f, .045f, PalmRgb(Ink)); B.Disc(At, .67f, .018f, .018f, PalmRgb(0xd8d2c4)); }
        P.Say(TEXT("555-0142"), .1f, .79f, .9f, .92f, 0x1f5fa8);
        break;
    }
    if (I == 0 || I == 1 || I == 2 || I == 3 || I == 6)
    {
        // Eight numbers to take along; some are gone.
        for (int32 K = 0; K < 8; ++K)
        {
            const float X = K / 8.f;
            if ((K * 5 + I * 3) % 7 < 2) { P.Cut(X + .004f, .825f, X + .121f, 1.f); continue; }
            B.Line(X, .82f, X, 1.f, .004f, PalmRgb(Ink, .7f));
            P.Say(TEXT("555-0142"), X - .03f, .89f, X + .155f, .93f, Ink, true, UE_PI * .5f);
        }
    }
}

// ---- out of a spray can

// The way the can goes for a letter; one tall round its middle, about .7 wide.
TConstArrayView<V> Letter(TCHAR C, int32 Stroke)
{
#define PALM_WAY(...) { static const V Way[] = {__VA_ARGS__}; return Way; }
    switch (C)
    {
    case 'A': if (Stroke == 0) PALM_WAY(V(-.33f, .44f), V(-.16f, .0f), V(.0f, -.44f), V(.16f, .0f), V(.33f, .44f)) if (Stroke == 1) PALM_WAY(V(-.2f, .16f), V(.2f, .16f)) break;
    case 'D': if (Stroke == 0) PALM_WAY(V(-.25f, -.42f), V(-.25f, .42f), V(.1f, .36f), V(.3f, .0f), V(.1f, -.36f), V(-.25f, -.42f)) break;
    case 'E': if (Stroke == 0) PALM_WAY(V(.26f, -.42f), V(-.16f, -.4f), V(-.24f, .0f), V(-.16f, .4f), V(.28f, .42f)) if (Stroke == 1) PALM_WAY(V(-.22f, .0f), V(.18f, .0f)) break;
    case 'F': if (Stroke == 0) PALM_WAY(V(.28f, -.42f), V(-.14f, -.4f), V(-.24f, -.1f), V(-.24f, .44f)) if (Stroke == 1) PALM_WAY(V(-.22f, .02f), V(.18f, .0f)) break;
    case 'H': if (Stroke == 0) PALM_WAY(V(-.27f, -.44f), V(-.25f, .0f), V(-.27f, .44f)) if (Stroke == 1) PALM_WAY(V(.27f, -.44f), V(.25f, .0f), V(.27f, .44f)) if (Stroke == 2) PALM_WAY(V(-.25f, .02f), V(.25f, -.02f)) break;
    case 'I': if (Stroke == 0) PALM_WAY(V(.0f, -.44f), V(-.02f, .0f), V(.0f, .44f)) break;
    case 'K': if (Stroke == 0) PALM_WAY(V(-.25f, -.44f), V(-.25f, .44f)) if (Stroke == 1) PALM_WAY(V(.27f, -.42f), V(-.16f, .02f), V(.29f, .43f)) break;
    case 'L': if (Stroke == 0) PALM_WAY(V(-.22f, -.44f), V(-.24f, .1f), V(-.16f, .4f), V(.28f, .4f)) break;
    case 'M': if (Stroke == 0) PALM_WAY(V(-.36f, .44f), V(-.28f, -.4f), V(.0f, .16f), V(.28f, -.4f), V(.36f, .44f)) break;
    case 'O': if (Stroke == 0) PALM_WAY(V(.0f, -.43f), V(-.29f, -.2f), V(-.29f, .2f), V(.0f, .43f), V(.29f, .2f), V(.29f, -.2f), V(.0f, -.43f)) break;
    case 'P': if (Stroke == 0) PALM_WAY(V(-.22f, .46f), V(-.24f, -.4f), V(.12f, -.42f), V(.27f, -.2f), V(.1f, .04f), V(-.2f, .04f)) break;
    case 'R': if (Stroke == 0) PALM_WAY(V(-.24f, .46f), V(-.25f, -.4f), V(.1f, -.42f), V(.24f, -.2f), V(.06f, .0f), V(-.18f, .02f)) if (Stroke == 1) PALM_WAY(V(.0f, .04f), V(.28f, .44f)) break;
    case 'S': if (Stroke == 0) PALM_WAY(V(.26f, -.34f), V(.0f, -.44f), V(-.25f, -.26f), V(.0f, .0f), V(.25f, .24f), V(.0f, .44f), V(-.27f, .32f)) break;
    case 'T': if (Stroke == 0) PALM_WAY(V(-.33f, -.4f), V(.33f, -.42f)) if (Stroke == 1) PALM_WAY(V(.0f, -.4f), V(.02f, .0f), V(.0f, .44f)) break;
    case 'U': if (Stroke == 0) PALM_WAY(V(-.27f, -.44f), V(-.27f, .16f), V(.0f, .43f), V(.27f, .16f), V(.27f, -.44f)) break;
    case 'X': if (Stroke == 0) PALM_WAY(V(-.28f, -.43f), V(.28f, .43f)) if (Stroke == 1) PALM_WAY(V(.28f, -.43f), V(-.28f, .43f)) break;
    case 'Z': if (Stroke == 0) PALM_WAY(V(-.29f, -.4f), V(.27f, -.4f), V(-.27f, .4f), V(.31f, .4f)) break;
    default: break;
    }
#undef PALM_WAY
    return TConstArrayView<V>();
}

struct FSpray
{
    FBill& P;
    uint32 Seed = 1u;
    float Hasty = 0.f;      // the can goes to and fro on a slant, and one sees it

    /** Along a way, from one colour at the top of the cell into another; the edge is a mist. Mist: how far that reaches, in widths of the line. */
    void Line(TConstArrayView<V> Way, float X, float Y, float Size, float Pen, uint32 Top, uint32 Low, float Mist = .12f, float Alpha = 1.f, bool bSmooth = true, float Lean = 0.f, float Wide = 1.f, bool bClosed = false)
    {
        FPalmBrush& B = P.B;
        const float W = B.Across(), H = B.Down(), Half = Pen * H * .5f, Soft = FMath::Max(1.2f, Half * Mist * 2.f);
        TArray<V> At;
        const int32 Many = Way.Num();
        if (Many < 2) return;
        const auto Of = [&](int32 I) { const V Q = bClosed ? Way[(I + Many) % Many] : Way[FMath::Clamp(I, 0, Many - 1)]; return V(X * W + (Q.X * Wide - Q.Y * Lean) * Size * H, Y * H + Q.Y * Size * H); };
        const int32 Steps = bSmooth && Many > 2 ? 7 : 1;
        for (int32 I = 0; I < (bClosed ? Many : Many - 1); ++I)
        {
            const V Pa = Of(I - 1), Pb = Of(I), Pc = Of(I + 1), Pd = Of(I + 2);
            for (int32 S = 0; S < Steps; ++S)
            {
                const float T = float(S) / Steps, T2 = T * T, T3 = T2 * T;
                At.Add((Pb * 2.f + (Pc - Pa) * T + (Pa * 2.f - Pb * 5.f + Pc * 4.f - Pd) * T2 + (Pb * 3.f - Pa - Pc * 3.f + Pd) * T3) * .5f);
            }
        }
        At.Add(Of(bClosed ? 0 : Many - 1));
        V Low2(1.e6f, 1.e6f), Top2(-1.e6f, -1.e6f);
        for (const V& Q : At) { Low2 = V(FMath::Min(Low2.X, Q.X), FMath::Min(Low2.Y, Q.Y)); Top2 = V(FMath::Max(Top2.X, Q.X), FMath::Max(Top2.Y, Q.Y)); }
        const FLinearColor Ct = PalmRgb(Top, Alpha), Cl = PalmRgb(Low, Alpha);
        const uint32 Its = Seed;
        const float Uneven = Hasty;
        B.Put(Low2.X - Half, Low2.Y - Half, Top2.X + Half, Top2.Y + Half, Soft, [&](float Px, float Py)
            {
                float Near = 1.e12f;
                for (int32 I = 0; I + 1 < At.Num(); ++I)
                {
                    const V Along = At[I + 1] - At[I], Off = V(Px, Py) - At[I];
                    const float Long = Along.X * Along.X + Along.Y * Along.Y, T = Long > 0.f ? FMath::Clamp((Off.X * Along.X + Off.Y * Along.Y) / Long, 0.f, 1.f) : 0.f;
                    const float Dx = Off.X - Along.X * T, Dy = Off.Y - Along.Y * T;
                    Near = FMath::Min(Near, Dx * Dx + Dy * Dy);
                }
                return FMath::Sqrt(Near) - Half * (.93f + .14f * FPalmBrush::Noise(Px * .035f, Py * .035f, Its));
            }, [=](float Px, float Py)
            {
                FLinearColor Is = FMath::Lerp(Ct, Cl, FMath::Clamp((Py / H - .1f) / .8f, 0.f, 1.f));
                if (Uneven > 0.f)
                {
                    const float K = 1.f + Uneven * (FPalmBrush::Noise((Py * .8f + Px * .6f) * .052f, (Px * .8f - Py * .6f) * .007f, Its + 5u) + .5f * FPalmBrush::Noise(Px * .3f, Py * .3f, Its + 6u) - .85f);
                    Is = FLinearColor(Is.R * K, Is.G * K, Is.B * K, Is.A);
                }
                return Is;
            });
    }
    /** Too much paint in one place: it runs. */
    void Run(float X, float Y, float Long, float Pen, uint32 Ink)
    {
        // From the lowest paint above that place; where there is none, nothing runs.
        const int32 Px = P.Cell.Min.X + FMath::Clamp(FMath::FloorToInt32(X * P.Cell.Width()), 0, P.Cell.Width() - 1);
        int32 Row = FMath::Min(P.Cell.Height() - 1, FMath::FloorToInt32((Y + .16f) * P.Cell.Height()));
        const int32 Stop = FMath::FloorToInt32((Y - .3f) * P.Cell.Height());
        const FColor Is = PalmRgb(Ink).ToFColor(false);
        const auto Wet = [&](const FColor& C) { return C.A > 235 && FMath::Abs(C.R - Is.R) + FMath::Abs(C.G - Is.G) + FMath::Abs(C.B - Is.B) < 60; };
        while (Row > Stop && !Wet(P.On.Px[(P.Cell.Min.Y + Row) * P.On.Wide + Px])) --Row;
        if (Row <= Stop) return;
        Y = float(Row) / P.Cell.Height() - .012f;
        const V Way[] = {V(0.f, 0.f), V(0.f, Long)}; Line(Way, X, Y, 1.f, Pen, Ink, Ink, .1f, 1.f, false);
        P.B.Disc(X, Y + Long, Pen * .75f, Pen * .95f, PalmRgb(Ink));
    }
    /** A name in fat letters: a cloud behind it, a dark edge, a colour that turns into another, and light on its shoulders. */
    void Name(const TCHAR* Text, float X0, float X1, float Y, float High, float Pen, uint32 Top, uint32 Low, uint32 Edge, uint32 Cloud, bool bShine = true)
    {
        int32 Many = 0;
        while (Text[Many]) ++Many;
        const float Step = (X1 - X0) / Many, Wide = Step * P.A / (High * .86f);
        const auto Each = [&](float Much, uint32 A, uint32 B2, float Mist, float Alpha, float Dx, float Dy)
        {
            for (int32 I = 0; I < Many; ++I) for (int32 S = 0; S < 3; ++S)
            {
                const TConstArrayView<V> Way = Letter(Text[I], S);
                if (Way.Num()) Line(Way, X0 + Step * (I + .5f) + Dx, Y + (I & 1 ? .025f : -.02f) + Dy, High * (I & 1 ? .95f : 1.f), Much, A, B2, Mist, Alpha, true, -.08f, Wide);
            }
        };
        if (Cloud) Each(Pen * 1.95f, Cloud, Cloud, .5f, .9f, 0.f, 0.f);
        Each(Pen * 1.42f, Edge, Edge, .06f, 1.f, .012f, .018f);
        for (int32 I = 0; I < Many; ++I)
        {
            // Letter by letter, so that each lies over the one before.
            for (int32 Lay = 0; Lay < 3; ++Lay) for (int32 S = 0; S < 3; ++S)
            {
                const TConstArrayView<V> Way = Letter(Text[I], S);
                if (!Way.Num()) continue;
                const float X = X0 + Step * (I + .5f), Yy = Y + (I & 1 ? .025f : -.02f), Big = High * (I & 1 ? .95f : 1.f);
                if (Lay == 0) Line(Way, X, Yy, Big, Pen * 1.3f, Edge, Edge, .05f, 1.f, true, -.08f, Wide);
                else if (Lay == 1) { Hasty = bShine ? .16f : .3f; Line(Way, X, Yy, Big, Pen, Top, Low, .07f, 1.f, true, -.08f, Wide); Hasty = 0.f; }
                else if (bShine) Line(Way, X - Pen * .2f / P.A, Yy - Pen * .24f, Big * .97f, Pen * .12f, 0xffffff, 0xffffff, .35f, .8f, true, -.08f, Wide);
            }
        }
    }
};

/** Paint that has been in the sun: thinner here and there, and not as loud. */
void Worn(FPalmPicture& On, const FIntRect& Cell, float Much, uint32 Seed)
{
    for (int32 Y = Cell.Min.Y; Y < Cell.Max.Y; ++Y) for (int32 X = Cell.Min.X; X < Cell.Max.X; ++X)
    {
        FColor& C = On.Px[Y * On.Wide + X];
        if (!C.A) continue;
        const float N = FPalmBrush::Clouds(X * .016f, Y * .016f, Seed), Fine = FPalmBrush::Noise(X * .55f, Y * .55f, Seed + 3u);
        const float Grey = .3f * C.R + .59f * C.G + .11f * C.B, K = Much * (.25f + .5f * N);
        const auto Mix = [&](uint8 Is) { return uint8(FMath::Clamp(FMath::Lerp(float(Is), Grey * .6f + 88.f, K), 0.f, 255.f)); };
        const int32 Edge = FMath::Min(FMath::Min(X - Cell.Min.X, Cell.Max.X - 1 - X), FMath::Min(Y - Cell.Min.Y, Cell.Max.Y - 1 - Y));
        const float A = C.A * (1.f - Much * FMath::Clamp((N - .42f) * 1.5f, 0.f, .6f)) * (Fine > .86f ? .8f : 1.f) * FMath::Min(1.f, Edge / 14.f);
        C = FColor(Mix(C.R), Mix(C.G), Mix(C.B), uint8(A));
    }
}

void PaintPiece(FBill& P, int32 I)
{
    FSpray S{P, 40u + I};
    switch (I)
    {
    case 0:
        S.Name(TEXT("HEAT"), .06f, .95f, .47f, .66f, .21f, 0xffd24a, 0xff2f86, 0x2a0f4f, 0x39c9d6);
        for (int32 K = 0; K < 7; ++K) S.Run(.11f + K * .131f, .78f, .05f + .045f * ((K * 3) % 4), .013f, 0x2a0f4f);
        P.Star(.045f, .2f, .07f, 0xffffff); P.Star(.965f, .72f, .055f, 0xffffff);
        break;
    case 1:     // an evening, as wide as a car
    {
        const float W = P.B.Across(), H = P.B.Down();
        P.B.Put(0.f, 0.f, W, H, H * .07f, [=](float X, float Y)
            {
                const float Dx = FMath::Abs(X - W * .5f) - W * .455f, Dy = FMath::Abs(Y - H * .5f) - H * .4f;
                return FMath::Max(Dx, Dy) + (FPalmBrush::Clouds(X * .02f, Y * .02f, 77u) - .5f) * H * .16f;
            }, [=](float, float Y)
            {
                const float K = Y / H;
                return K < .3f ? FMath::Lerp(PalmRgb(0x5b2a86), PalmRgb(0xe0407b), K / .3f) : K < .62f ? FMath::Lerp(PalmRgb(0xe0407b), PalmRgb(0xffb347), (K - .3f) / .32f) : FMath::Lerp(PalmRgb(0x1d7f9c), PalmRgb(0x123c63), (K - .62f) / .38f);
            });
        P.Sun(.52f, .6f, .27f, 0xfff0a0, 0xff7a3c, 0);
        P.B.Box(.06f, .62f, .94f, .87f, PalmRgb(0x176c8c), PalmRgb(0x123c63), .04f);
        for (int32 K = 0; K < 8; ++K) P.B.Box(.52f - .07f / (1 + K * .3f), .635f + K * .028f, .52f + .07f / (1 + K * .3f), .648f + K * .028f, PalmRgb(0xffc56a, .85f));
        P.Palm(.17f, .9f, .92f, 0x1b1230, .12f); P.Palm(.27f, .9f, .68f, 0x1b1230, -.08f); P.Palm(.86f, .9f, .84f, 0x1b1230, -.12f);
        P.B.Shape(Boat, .68f, .625f, .14f, PalmRgb(0x1b1230), false);
        for (int32 K = 0; K < 3; ++K) { const V Gull[] = {V(-.05f, -.015f), V(-.025f, -.035f), V(.0f, .0f), V(.025f, -.035f), V(.05f, -.015f)}; P.B.Path(Gull, .38f + K * .05f, .22f + .04f * (K & 1), 1.f, .012f, PalmRgb(0x1b1230), true); }
        break;
    }
    case 2:
        S.Name(TEXT("PALM"), .05f, .94f, .47f, .64f, .2f, 0x7ff0e0, 0x1b62c9, 0x0b1533, 0xf6e04c);
        for (int32 K = 0; K < 5; ++K) S.Run(.16f + K * .17f, .79f, .04f + .05f * ((K * 2) % 3), .012f, 0x0b1533);
        break;
    case 3:
        S.Name(TEXT("SOL"), .3f, .945f, .48f, .68f, .22f, 0xfff06a, 0xff6a1f, 0x7a1030, 0);
        for (int32 K = 0; K < 12; ++K) { const float T = UE_TWO_PI * K / 12.f; const V Ray[] = {V(FMath::Cos(T) * .3f, FMath::Sin(T) * .3f), V(FMath::Cos(T) * .41f, FMath::Sin(T) * .41f)}; S.Line(Ray, .155f, .49f, 1.f, .06f, 0xff6a1f, 0xff6a1f, .2f, 1.f, false); }
        P.B.Disc(.155f, .49f, .265f, .265f, PalmRgb(0x7a1030)); P.B.Disc(.155f, .49f, .24f, .24f, PalmRgb(0xffdc3a));
        for (const float Hand : {-1.f, 1.f}) P.B.Box(.155f + Hand * .036f - .03f, .4f, .155f + Hand * .036f + .03f, .51f, PalmRgb(0x18122a), .03f);
        P.B.Line(.1f, .42f, .21f, .42f, .022f, PalmRgb(0x18122a));
        { const V Grin[] = {V(-.11f, .08f), V(.0f, .15f), V(.11f, .08f)}; S.Line(Grin, .155f, .5f, 1.f, .026f, 0x7a1030, 0x7a1030); }
        break;
    case 4:     // a shark along the wall
        P.B.Shape(SharkBody, .505f, .53f, 2.55f, PalmRgb(0x0d1c30), true);
        P.B.Shape(SharkBody, .5f, .5f, 2.46f, PalmRgb(0x4e88a8), true);
        { const V Belly[] = {V(-.47f, .04f), V(-.3f, .065f), V(-.05f, .07f), V(.14f, .04f), V(.05f, .1f), V(-.1f, .125f), V(-.3f, .115f), V(-.44f, .085f)}; P.B.Shape(Belly, .5f, .5f, 2.46f, PalmRgb(0xe9eef0), true); }
        { const V Mouth[] = {V(-.455f, .035f), V(-.39f, .0f), V(-.3f, -.0f), V(-.24f, .03f), V(-.33f, .075f), V(-.42f, .075f)}; P.B.Shape(Mouth, .5f, .5f, 2.46f, PalmRgb(0x7c1024), true); }
        for (int32 K = 0; K < 7; ++K) { const V Tooth[] = {V(-.032f, .0f), V(.032f, .0f), V(.0f, .075f)}; P.B.Shape(Tooth, .125f + K * .0215f, .515f - .02f * FMath::Min(K, 6 - K), 1.f, PalmRgb(0xffffff), false); }
        P.B.Disc(.215f, .385f, .036f, .036f, PalmRgb(0xffffff)); P.B.Disc(.21f, .39f, .018f, .02f, PalmRgb(0x0a0a10));
        { const V Brow[] = {V(-.05f, -.04f), V(.07f, -.005f)}; S.Line(Brow, .212f, .345f, 1.f, .03f, 0x0d1c30, 0x0d1c30, .1f, 1.f, false); }
        for (int32 K = 0; K < 3; ++K) { const V Gill[] = {V(.02f, -.09f), V(-.012f, .0f), V(.02f, .08f)}; S.Line(Gill, .335f + K * .024f, .5f, 1.f, .016f, 0x0d1c30, 0x0d1c30); }
        for (int32 K = 0; K < 4; ++K) S.Run(.28f + K * .13f, .74f, .06f + .05f * (K & 1), .012f, 0x0d1c30);
        break;
    default:    // two colours in a hurry
        S.Name(TEXT("REEF"), .06f, .94f, .48f, .68f, .2f, 0xe9eaee, 0xb7bcc9, 0x14131a, 0, false);
        for (int32 K = 0; K < 6; ++K) S.Run(.13f + K * .15f, .8f, .03f + .06f * ((K * 5) % 3), .012f, 0x14131a);
        { const V Under[] = {V(-1.2f, .06f), V(-.4f, .0f), V(.5f, .04f), V(1.25f, -.05f)}; S.Line(Under, .5f, .93f, 1.f, .035f, 0x14131a, 0x14131a, .3f); }
        break;
    }
}

void PaintFigure(FBill& P, int32 I)
{
    FSpray S{P, 60u + I};
    switch (I)
    {
    case 0:
        P.B.Disc(.5f, .43f, .3f, .3f, PalmRgb(0x29c0c4), .02f);
        Bather(P, .47f, .515f, .9f, 0x3a0f33, 0x3a0f33, .05f);
        Bather(P, .46f, .505f, .87f, 0xff5d9e, 0x3a0f33);
        { const V Fold[] = {V(-.06f, .02f), V(.08f, .05f), V(.24f, .02f)}; S.Line(Fold, .46f, .505f, .87f, .02f, 0xc22b6d, 0xc22b6d); const V Fold2[] = {V(-.04f, .07f), V(.06f, .09f), V(.16f, .07f)}; S.Line(Fold2, .46f, .505f, .87f, .016f, 0xc22b6d, 0xc22b6d); }
        for (int32 K = 0; K < 4; ++K) S.Run(.36f + K * .1f, .62f, .05f + .05f * ((K * 3) % 2), .008f, 0xff5d9e);
        break;
    case 1:
        P.B.Disc(.5f, .37f, .245f, .245f, PalmRgb(0xff7a2f), .012f); P.B.Disc(.5f, .37f, .2f, .2f, PalmRgb(0xffd23f), .012f);
        P.Palm(.45f, .94f, .9f, 0x0f3b2c, .06f); P.Palm(.435f, .93f, .88f, 0x1e9e5f, .06f);
        { const V Sand[] = {V(-.3f, .03f), V(-.1f, -.025f), V(.12f, -.02f), V(.3f, .035f)}; S.Line(Sand, .5f, .93f, 1.f, .03f, 0xe8b04a, 0xe8b04a, .3f); }
        break;
    case 2:     // with sunglasses and a crown
        P.B.Shape(Skull, .515f, .535f, .84f, PalmRgb(0x17131f), true); P.B.Shape(Skull, .5f, .52f, .8f, PalmRgb(0xf4f1e6), true);
        for (const float Hand : {-1.f, 1.f}) P.B.Box(.5f + Hand * .175f - .15f, .4f, .5f + Hand * .175f + .15f, .53f, PalmRgb(0x17131f), .045f);
        P.B.Line(.2f, .425f, .8f, .425f, .02f, PalmRgb(0x17131f));
        for (const float Hand : {-1.f, 1.f}) P.B.Line(.5f + Hand * .175f - .07f, .5f, .5f + Hand * .175f + .05f, .43f, .012f, PalmRgb(0xff4fa0));
        { const V Nose[] = {V(.0f, -.045f), V(.035f, .03f), V(-.035f, .03f)}; P.B.Shape(Nose, .5f, .6f, 1.f, PalmRgb(0x17131f), false); }
        for (int32 K = 0; K < 6; ++K) P.B.Line(.355f + K * .058f, .685f, .355f + K * .058f, .775f, .01f, PalmRgb(0x17131f));
        P.B.Line(.32f, .73f, .68f, .73f, .008f, PalmRgb(0x17131f));
        P.B.Shape(Crown, .5f, .115f, .36f, PalmRgb(0x17131f), false); P.B.Shape(Crown, .495f, .105f, .32f, PalmRgb(0xffc928), false);
        for (int32 K = 0; K < 3; ++K) S.Run(.36f + K * .14f, .8f, .06f + .04f * (K & 1), .009f, 0x17131f);
        break;
    default:    // straight from the sky
        P.B.Shape(Bolt, .53f, .515f, .94f, PalmRgb(0x1a1440), false); P.B.Shape(Bolt, .5f, .5f, .88f, PalmRgb(0xffe23d), false);
        { const V Side[] = {V(.04f, -.4f), V(-.2f, .04f), V(-.02f, .03f), V(-.08f, .3f)}; S.Line(Side, .5f, .5f, .88f, .018f, 0xffffff, 0xffffff, .3f, .85f, false); }
        for (int32 K = 0; K < 4; ++K) { const V Way[] = {V(-.05f, .0f), V(.05f, -.03f)}; S.Line(Way, .17f + .62f * (K & 1), .24f + K * .16f, 1.f, .016f, 0xff3f86, 0xff3f86, .3f, 1.f, false); }
        for (int32 K = 0; K < 3; ++K) S.Run(.42f + K * .08f, .62f + .06f * K, .08f, .008f, 0xffe23d);
        break;
    }
}

// One line and gone.
void PaintTag(FBill& P, int32 I)
{
    FSpray S{P, 80u + I};
    const auto Scrawl = [&](const TCHAR* Text, float X0, float X1, float Y, float High, float Pen, uint32 Ink)
    {
        int32 Many = 0;
        while (Text[Many]) ++Many;
        const float Step = (X1 - X0) / Many;
        for (int32 K = 0; K < Many; ++K) for (int32 T = 0; T < 3; ++T)
        {
            const TConstArrayView<V> Way = Letter(Text[K], T);
            if (Way.Num()) S.Line(Way, X0 + Step * (K + .5f), Y - .05f * K, High, Pen, Ink, Ink, .3f, .96f, true, -.24f, Step * P.A / High * 1.25f);
        }
    };
    switch (I)
    {
    case 0: Scrawl(TEXT("ZAP"), .08f, .66f, .56f, .62f, .07f, 0x17151c); P.B.Shape(Bolt, .82f, .48f, .74f, PalmRgb(0x17151c), false); break;
    case 1: Scrawl(TEXT("KAI"), .16f, .82f, .66f, .52f, .075f, 0x1d3fae); P.B.Path(Crown, .5f, .19f, .3f, .035f, PalmRgb(0x1d3fae), false, true); break;
    case 2:
    {
        const V Loop[] = {V(-1.2f, .1f), V(-.8f, -.24f), V(-.5f, .12f), V(-.72f, .28f), V(-.74f, -.06f), V(-.2f, -.22f), V(.1f, .14f), V(-.08f, .28f), V(-.12f, .0f), V(.5f, -.14f), V(1.05f, -.02f)};
        S.Line(Loop, .47f, .5f, 1.f, .07f, 0xc4202e, 0xc4202e, .3f);
        const V Head[] = {V(.84f, -.22f), V(1.1f, -.02f), V(.82f, .18f)};
        S.Line(Head, .47f, .5f, 1.f, .07f, 0xc4202e, 0xc4202e, .3f, 1.f, false);
        break;
    }
    case 3: P.B.Path(Heart, .17f, .5f, .74f, .07f, PalmRgb(0xe0337f), true, true); Scrawl(TEXT("LUZ"), .36f, .94f, .58f, .56f, .07f, 0xe0337f); break;
    case 4: Scrawl(TEXT("MIX"), .06f, .74f, .56f, .62f, .08f, 0x0f7a4a); { const V Bang[] = {V(.04f, -.36f), V(.0f, .1f)}; S.Line(Bang, .86f, .5f, 1.f, .085f, 0x0f7a4a, 0x0f7a4a, .3f, 1.f, false); } P.B.Disc(.85f, .8f, .055f, .055f, PalmRgb(0x0f7a4a)); break;
    case 5:
    {
        TArray<V> Star;
        for (int32 K = 0; K < 5; ++K) { const float T = -UE_PI * .5f + UE_TWO_PI * (K * 2 % 5) / 5.f; Star.Add(V(FMath::Cos(T) * .38f, FMath::Sin(T) * .38f)); }
        P.B.Path(Star, .19f, .52f, 1.f, .06f, PalmRgb(0x5a2a9c), false, true);
        const V Way[] = {V(-.75f, .1f), V(-.5f, -.2f), V(-.35f, .22f), V(-.12f, -.24f), V(.04f, .2f), V(.26f, -.2f), V(.42f, .14f), V(.8f, -.12f)};
        S.Line(Way, .66f, .5f, 1.f, .065f, 0x5a2a9c, 0x5a2a9c, .3f);
        break;
    }
    case 6:     // somebody looks over the wall
        for (const float X : {.33f, .64f}) { P.B.Disc(X, .5f, .33f, .4f, PalmRgb(0x17151c)); P.B.Disc(X, .5f, .28f, .35f, PalmRgb(0xf6f4ec)); P.B.Disc(X + .035f, .58f, .13f, .17f, PalmRgb(0x17151c)); P.B.Disc(X + .055f, .5f, .04f, .05f, PalmRgb(0xffffff)); }
        break;
    default: Scrawl(TEXT("REEF"), .06f, .8f, .6f, .56f, .07f, 0xe0601c); { const V Under[] = {V(-1.f, .1f), V(-.3f, .0f), V(.4f, .05f), V(1.1f, -.12f)}; S.Line(Under, .48f, .86f, 1.f, .055f, 0xe0601c, 0xe0601c, .3f); } break;
    }
}

// ---- weather and time

/** A sheet that was glued on wet and has hung in the sun and the rain since. */
float Crumple(float X, float Y, uint32 Seed)
{
    // Long soft ridges that run across each other, X and Y in heights of the sheet.
    const float A = FPalmBrush::Clouds(X * 5.f + Y * 1.3f, Y * 3.2f, Seed), C = FPalmBrush::Clouds(X * 11.f - Y * 3.f, Y * 9.f + X * 2.f, Seed + 31u);
    return (1.f - FMath::Abs(A * 2.f - 1.f)) * .7f + (1.f - FMath::Abs(C * 2.f - 1.f)) * .3f;
}
struct FFolds { float X[2] = {-9.f, -9.f}, Y[3] = {-9.f, -9.f, -9.f}; };
FFolds FoldsOf(uint32 Seed)
{
    FFolds F;
    const FRandomStream Rng(int32(Seed * 7919u));
    // Folded for the post, or never.
    if (Rng.FRand() < .72f) { F.X[0] = .5f + Rng.FRandRange(-.015f, .015f); for (int32 K = 0; K < 3; ++K) F.Y[K] = (K + 1) * .25f + Rng.FRandRange(-.012f, .012f); }
    else if (Rng.FRand() < .5f) F.Y[1] = Rng.FRandRange(.3f, .7f);
    return F;
}
/** How far from the nearest edge or rip, in heights: below 0 it is gone. */
float Whole(float U, float D, float A, uint32 Seed, float Much)
{
    const float X = U * A, Edge = FMath::Min(FMath::Min(X, A - X), FMath::Min(D, 1.f - D));
    const float N = FPalmBrush::Clouds(X * 9.f, D * 9.f, Seed + 5u) * .75f + FPalmBrush::Noise(X * 70.f, D * 70.f, Seed + 6u) * .25f;
    // A bite here and there, and a corner that is missing.
    const float Bite = FMath::Max(0.f, FPalmBrush::Noise(X * 3.1f, D * 3.1f, Seed + 8u) - .62f) * .55f;
    return Edge + .004f - (FMath::Max(0.f, N - .42f) * .05f + Bite * N * .5f) * Much;
}
void Age(FPalmPicture& On, const FIntRect& Cell, uint32 Seed, float Much, float Rips)
{
    const float W = float(Cell.Width()), H = float(Cell.Height()), A = W / H;
    const FFolds F = FoldsOf(Seed);
    const float Step = 1.5f / H;
    for (int32 Py = 0; Py < Cell.Height(); ++Py) for (int32 Px = 0; Px < Cell.Width(); ++Px)
    {
        FColor& Is = On.Px[(Cell.Min.Y + Py) * On.Wide + Cell.Min.X + Px];
        if (!Is.A) continue;
        const float U = (Px + .5f) / W, D = (Py + .5f) / H, X = U * A;
        const float Left = Whole(U, D, A, Seed, Rips);
        if (Left <= 0.f) { Is.A = 0; continue; }
        float C[3] = {Is.R / 255.f, Is.G / 255.f, Is.B / 255.f};
        const float Paper[3] = {.91f, .875f, .775f}, Grey = .3f * C[0] + .59f * C[1] + .11f * C[2];
        const float Sun = Much * (.08f + .27f * FPalmBrush::Clouds(U * 2.3f, D * 2.1f, Seed + 1u));
        // The ridges catch the light from above, and lose their ink first.
        const float Bump = Crumple(X, D, Seed), Slope = Crumple(X + Step, D + Step * 1.6f, Seed) - Bump;
        float Light = 1.f - FMath::Clamp(Slope * 5.5f, -.16f, .16f), White = FMath::Clamp((Bump - .84f) * 2.2f, 0.f, .3f) * Much;
        const auto Fold = [&](float Off, float Along)
        {
            if (FMath::Abs(Off) > 7.f) return;
            const float K = 1.f - FMath::Abs(Off) / 7.f;
            Light += (Off > 0.f ? .09f : -.1f) * K;
            const float N = FPalmBrush::Noise(Along * .11f, Seed * .37f, Seed + 2u);
            if (FMath::Abs(Off) < .5f + 1.7f * N) White = FMath::Max(White, FMath::Clamp(N * 1.5f - .3f, 0.f, .9f));
        };
        for (const float Fx : F.X) Fold((U - Fx) * W, float(Py));
        for (const float Fy : F.Y) Fold((D - Fy) * H, float(Px));
        // Water that came down behind it, and dirt from below.
        const float Wet = FMath::Clamp((FPalmBrush::Clouds(U * 6.f, D * 1.1f, Seed + 3u) - .58f) * 3.f, 0.f, 1.f) * .2f * Much, Foot = FMath::Clamp((D - .82f) / .18f, 0.f, 1.f) * .22f * Much * FPalmBrush::Clouds(U * 5.f, D * 8.f, Seed + 4u);
        const float Speck = FPalmBrush::Noise(Px * .8f, Py * .8f, Seed + 9u) > .965f ? .12f * Much : 0.f;
        const float Rim = FMath::Clamp(1.f - Left * H / (2.f + 3.f * FPalmBrush::Noise(Px * .2f, Py * .2f, Seed + 11u)), 0.f, 1.f) * FMath::Min(1.f, Rips);
        for (int32 K = 0; K < 3; ++K)
        {
            float V1 = FMath::Lerp(C[K], C[K] * .55f + Grey * .45f, Sun * .8f);
            V1 = FMath::Lerp(V1, Paper[K], Sun * .62f);
            V1 = FMath::Lerp(V1, Paper[K] * .98f, White);
            V1 *= FMath::Clamp(Light, .7f, 1.2f) * (1.f - Wet * (K == 2 ? 1.25f : 1.f)) * (1.f - Foot) * (1.f - Speck);
            C[K] = FMath::Lerp(V1, Paper[K] * 1.03f, Rim);
        }
        Is = FColor(uint8(FMath::Clamp(C[0], 0.f, 1.f) * 255.f), uint8(FMath::Clamp(C[1], 0.f, 1.f) * 255.f), uint8(FMath::Clamp(C[2], 0.f, 1.f) * 255.f), Left * H < 1.f ? uint8(Left * H * 255.f) : Is.A);
    }
}

/** Every point of a cell; Is gives its colour for a place from 0 to 1 across and down. */
template <typename FIs> void Each(FPalmPicture& On, const FIntRect& Cell, FIs&& Is)
{
    const float W = float(Cell.Width()), H = float(Cell.Height());
    for (int32 Y = 0; Y < Cell.Height(); ++Y) for (int32 X = 0; X < Cell.Width(); ++X)
    {
        const FLinearColor C = Is((X + .5f) / W, (Y + .5f) / H);
        const auto Byte = [](float K) { return uint8(FMath::Clamp(K, 0.f, 1.f) * 255.f + .5f); };
        On.Px[(Cell.Min.Y + Y) * On.Wide + Cell.Min.X + X] = FColor(Byte(C.R), Byte(C.G), Byte(C.B), Byte(C.A));
    }
}
/** Its left and its right end are the same. */
float Round(float X, float Y, float Wide, uint32 Seed, uint32 Ends)
{
    // Whichever strip comes next, it begins as this one ends.
    const float Off = FMath::Min(X, 1.f - X), K = FMath::Clamp(Off / .1f, 0.f, 1.f);
    return FMath::Lerp(FPalmBrush::Clouds((X < .5f ? X : X - 1.f) * Wide, Y, Ends), FPalmBrush::Clouds(X * Wide, Y, Seed), K * K * (3.f - 2.f * K));
}

void PaintDrip(FPalmPicture& On, const FIntRect& Cell, int32 I)
{
    struct FRun { float X, Wide, Long, Much; };
    TArray<FRun> Runs;
    const FRandomStream Rng(900 + I * 17);
    const int32 Many = 5 + I * 2;
    for (int32 K = 0; K < Many; ++K) Runs.Add({Rng.FRandRange(.12f, .88f), Rng.FRandRange(.008f, .04f), FMath::Pow(Rng.FRand(), 1.4f) * .7f + .24f, Rng.FRandRange(.28f, .72f)});
    const uint32 Seed = 300u + I;
    const FLinearColor Soot = PalmRgb(I == 2 || I == 5 ? 0x5a3a22 : 0x2f2a24);        // two of them have run over rust
    Each(On, Cell, [&](float U, float D)
        {
            float Left = 1.f;
            for (const FRun& R : Runs)
            {
                if (D > R.Long) continue;
                const float X = R.X + (FPalmBrush::Noise(D * 9.f, R.X * 40.f, Seed) - .5f) * .035f, W = R.Wide * (1.f + .8f * FPalmBrush::Noise(D * 14.f, R.X * 91.f, Seed + 1u)) * (1.f - .45f * D / R.Long);
                const float Off = (U - X) / W, Fade = 1.f - D / R.Long;
                Left *= 1.f - R.Much * FMath::Exp(-Off * Off) * FMath::Pow(Fade, .8f) * (.55f + .45f * FPalmBrush::Noise(U * 60.f, D * 26.f, Seed + 2u));
            }
            // Under the edge itself it is dark all along.
            const float Side = FMath::Clamp(FMath::Min(U, 1.f - U) / .16f, 0.f, 1.f), Head = FMath::Exp(-D * 20.f) * .5f * (.4f + .6f * FPalmBrush::Clouds(U * 7.f, D * 9.f, Seed + 3u));
            const float A = (1.f - Left * (1.f - Head)) * Side * FMath::Clamp((1.f - D) / .08f, 0.f, 1.f);
            FLinearColor C = Soot;
            C.A = A * .82f;
            return C;
        });
}

void PaintPatch(FPalmPicture& On, const FIntRect& Cell, int32 I)
{
    const float A = float(Cell.Width()) / Cell.Height();
    const uint32 Seed = 400u + I * 9u;
    // How far a point is outside, in heights of the cell.
    const auto Outside = [=](float X, float D)
    {
        const float N = FPalmBrush::Clouds(X * 3.2f, D * 3.2f, Seed), Mid = FPalmBrush::Clouds(X * 11.f, D * 11.f, Seed + 7u), Fine = FPalmBrush::Noise(X * 70.f, D * 70.f, Seed + 1u);
        const float Bx = FMath::Abs(X - A * .5f) - A * .5f + .3f, By = FMath::Abs(D - .5f) - .5f + .3f;
        const float Box = FMath::Sqrt(FMath::Square(FMath::Max(Bx, 0.f)) + FMath::Square(FMath::Max(By, 0.f))) + FMath::Min(FMath::Max(Bx, By), 0.f);
        return Box - .2f + (N - .5f) * .62f + (Mid - .5f) * .16f + (Fine - .5f) * .012f;
    };
    Each(On, Cell, [&](float U, float D)
        {
            const float X = U * A, Out = Outside(X, D), Edge = FMath::Min(FMath::Min(X, A - X), FMath::Min(D, 1.f - D));
            const float N = FPalmBrush::Clouds(X * 5.f, D * 5.f, Seed + 3u), Fine = FPalmBrush::Noise(X * 120.f, D * 120.f, Seed + 1u), Free = FMath::Clamp(Edge * 40.f, 0.f, 1.f);
            if (I == 2)
            {
                // The paint is gone first, then the plaster, down to the blocks; the light comes from above on the left.
                if (Out > .05f) return FLinearColor(.5f, .47f, .42f, 0.f);
                const float Up = Outside(X - .012f, D - .016f), Bare = FMath::Clamp((.05f - Out) * 90.f, 0.f, 1.f), Wall = FMath::Clamp((-.012f - Out + (N - .5f) * .05f) * 90.f, 0.f, 1.f);
                const float Row = D * 9.f, Of = FMath::Frac(Row), Along = X * 3.1f + (FMath::FloorToInt32(Row) & 1) * .5f, Bond = FMath::Frac(Along), Which = FPalmBrush::Noise(FMath::FloorToInt32(Along) + .5f, FMath::FloorToInt32(Row) + .5f, Seed + 4u);
                const bool bJoint = Of < .13f || Bond < .05f;
                const float Chip = FPalmBrush::Clouds(X * 26.f, D * 26.f, Seed + 5u);
                FLinearColor C = bJoint ? PalmRgb(0x857d70) : FMath::Lerp(PalmRgb(0x7a4737), PalmRgb(0xab7459), Which);
                const float K = (.72f + .5f * Chip) * (.92f + .16f * Fine) * (bJoint ? .86f : 1.f);
                const float Low = (.86f + .2f * N) * (.95f + .1f * Fine);
                FLinearColor Is = FMath::Lerp(FLinearColor(.66f * Low, .625f * Low, .565f * Low), FLinearColor(C.R * K, C.G * K, C.B * K), Wall);
                // What stands over the hole throws a shadow into it, and the lower lip shines.
                const float Dark = Wall * FMath::Clamp((Up + .012f) * 60.f, 0.f, 1.f) * .62f, Lip = (1.f - Wall) * Bare * FMath::Clamp((-.02f - Up) * 60.f, 0.f, 1.f) * .4f;
                Is = FMath::Lerp(FMath::Lerp(Is, FLinearColor(.09f, .075f, .07f), Dark), FLinearColor(.95f, .92f, .86f), Lip);
                Is.A = Bare * Free;
                return Is;
            }
            // Put on with a trowel, in sweeps, and pulled out thin at its ends.
            const float Turn = I == 0 ? .5f : I == 1 ? -.35f : .15f, Sx = X * FMath::Cos(Turn) + D * FMath::Sin(Turn), Sy = D * FMath::Cos(Turn) - X * FMath::Sin(Turn);
            const float Sweep = FPalmBrush::Noise(Sx * 2.2f, Sy * 15.f, Seed + 2u), Fibre = FPalmBrush::Noise(Sx * 5.f, Sy * 80.f, Seed + 6u);
            const float Thick = FMath::Clamp((.05f - Out) / (.05f + .13f * Sweep), 0.f, 1.f), Pit = 1.f - .3f * FMath::Clamp((FPalmBrush::Noise(X * 58.f, D * 58.f, Seed + 8u) - .86f) * 9.f, 0.f, 1.f);
            if (Thick <= 0.f) return FLinearColor(.6f, .57f, .52f, 0.f);
            const FLinearColor C = I == 0 ? PalmRgb(0x9c968a) : I == 1 ? PalmRgb(0xb7ab98) : PalmRgb(0xa9a59d);
            const float K = (.82f + .22f * N + .2f * (Sweep - .4f)) * (.95f + .1f * Fibre) * (.96f + .08f * Fine) * Pit;
            return FLinearColor(C.R * K, C.G * K, C.B * K, FMath::Clamp(Thick * 1.5f * (.6f + .7f * Fibre), 0.f, .96f) * Free);
        });
}

void PaintGhost(FPalmPicture& On, const FIntRect& Cell, const FPalmLetters& L, int32 I, bool bGone = false)
{
    // The bill that once hung here, or what is left of it.
    FPalmPicture Was;
    Was.Start(Cell.Width(), Cell.Height());
    // bGone: one that hangs nowhere any more, or the scraps would show the same again beside a whole one.
    const int32 Which[] = {bGone ? 18 : 4, bGone ? 19 : 1, bGone ? 20 : 16, bGone ? 21 : 11};
    {
        FBill P(Was, FIntRect(0, 0, Was.Wide, Was.High), L);
        PaintBill(P, Which[I]);
        Age(Was, FIntRect(0, 0, Was.Wide, Was.High), 500u + I, 1.5f, 1.f);
    }
    const float A = float(Cell.Width()) / Cell.Height(), Much = I == 0 ? .4f : I == 1 ? .52f : I == 2 ? .47f : .6f;
    const uint32 Seed = 520u + I * 7u;
    Each(On, Cell, [&](float U, float D)
        {
            const float X = U * A, N = FPalmBrush::Clouds(X * 4.2f, D * 4.2f, Seed) * .8f + FPalmBrush::Noise(X * 34.f, D * 34.f, Seed + 1u) * .2f;
            const float Edge = FMath::Min(FMath::Min(X, A - X), FMath::Min(D, 1.f - D)), Here = N - Much + FMath::Clamp(.12f - Edge, 0.f, .12f) * 1.1f;
            if (Here > 0.f && Edge > .006f)
            {
                const FColor& C = Was.Px[FMath::Min(Was.High - 1, FMath::FloorToInt32(D * Was.High)) * Was.Wide + FMath::Min(Was.Wide - 1, FMath::FloorToInt32(U * Was.Wide))];
                const float Rim = FMath::Clamp(1.f - Here * 26.f, 0.f, 1.f);
                if (C.A > 60) return FMath::Lerp(FLinearColor(C.R / 255.f, C.G / 255.f, C.B / 255.f, 1.f), FLinearColor(.9f, .87f, .79f, 1.f), Rim);
            }
            // Paste, put on with a broad brush, and a film of paper that would not come off.
            const float Brush = FPalmBrush::Noise(X * 3.f, D * 46.f, Seed + 2u) * .6f + FPalmBrush::Noise(X * 9.f, D * 120.f, Seed + 3u) * .4f, Film = FMath::Clamp((N - Much + .16f) * 6.f, 0.f, 1.f);
            const float In = FMath::Clamp(Edge * 40.f - N, 0.f, 1.f);
            return FMath::Lerp(FLinearColor(.45f, .38f, .28f, .26f * Brush * In), FLinearColor(.83f, .79f, .7f, .62f * In), Film);
        });
}

void PaintFoot(FPalmPicture& On, const FIntRect& Cell, int32 I)
{
    const uint32 Seed = 600u + I * 13u;
    const float Ends = float(Spare) / Cell.Width();
    Each(On, Cell, [&](float Across, float D)
        {
            const float U = (Across - Ends) / (1.f - 2.f * Ends);
            const float Up = 1.f - D, N = Round(U, Up * 2.4f, 9.f, Seed, 205u), Tall = .22f + .75f * Round(U, 3.3f, 5.f, Seed + 1u, 91u);
            float A = FMath::Clamp(1.f - Up / Tall, 0.f, 1.f);
            A = A * A * (.35f + .95f * N) + FMath::Exp(-Up * 16.f) * .55f;
            // Drops from the wheels in the gutter.
            for (int32 K = 0; K < 2; ++K)
            {
                const float Cx = U * (K ? 230.f : 90.f), Cy = Up * (K ? 31.f : 12.f), Px = FMath::FloorToFloat(Cx), Py = FMath::FloorToFloat(Cy), R = FPalmBrush::Noise(Px, Py, Seed + 2u + K * 40u);
                const float Big = .06f + .24f * FMath::Square(FPalmBrush::Noise(Px, Py, Seed + 5u + K * 40u)), Dx = Cx - Px - FMath::Lerp(Big, 1.f - Big, FPalmBrush::Noise(Px, Py, Seed + 3u + K * 40u)), Dy = Cy - Py - FMath::Lerp(Big, 1.f - Big, FPalmBrush::Noise(Px, Py, Seed + 4u + K * 40u));
                if (R > .45f + .6f * Up) A = FMath::Max(A, FMath::Clamp((Big - FMath::Sqrt(Dx * Dx + Dy * Dy * .7f)) * 9.f, 0.f, 1.f) * (.62f - .42f * Up));
            }
            const float Moss = FMath::Clamp((Round(U, Up * 3.f, 7.f, Seed + 6u, 96u) - .56f) * 6.f, 0.f, 1.f) * FMath::Clamp(1.f - Up * 2.6f, 0.f, 1.f) * (I == 1 ? 1.f : .35f);
            FLinearColor C = FMath::Lerp(FMath::Lerp(PalmRgb(0x3c3022), PalmRgb(0x75634a), FMath::Clamp(Up * 1.5f, 0.f, 1.f)), PalmRgb(0x4b5a2c), Moss);
            C.A = FMath::Clamp(FMath::Max(A, Moss * .6f), 0.f, .88f) * FMath::Clamp((1.f - Up) * 8.f, 0.f, 1.f);
            return C;
        });
}

void PaintRag(FPalmPicture& On, const FIntRect& Cell, int32 I)
{
    const uint32 Seed = 700u + I * 11u;
    Each(On, Cell, [&](float U, float D)
        {
            const float Fine = Round(U, D * 3.f, 160.f, Seed, 90u), Top = .1f + .3f * Round(U, .5f, 26.f, Seed + 1u, 91u) + .12f * Fine, Low = .46f + .42f * Round(U, 1.5f, 40.f, Seed + 2u, 92u) + .16f * (Fine - .5f);
            const float A = FMath::Clamp((D - Top) * 26.f, 0.f, 1.f) * FMath::Clamp((Low - D) * 22.f, 0.f, 1.f), K = .9f + .14f * Fine - .16f * FMath::Clamp((D - Low + .16f) * 5.f, 0.f, 1.f);
            return FLinearColor(.94f * K, .915f * K, .85f * K, A);
        });
}

void PaintRest(FPalmPicture& On, EPalmWall Kind)
{
    const FIntRect Cell = Whole(Kind, 0);
    Each(On, Cell, [&](float U, float D)
        {
            const float N = FPalmBrush::Clouds(U * 5.f, D * 3.f, 810u + uint32(Kind)), Fine = FPalmBrush::Noise(U * 190.f, D * 110.f, 820u);
            switch (Kind)
            {
            case EPalmWall::Bleach: return FLinearColor(.86f, .79f, .64f, .03f + .2f * N * N);
            case EPalmWall::Grime: return FLinearColor(.16f, .135f, .1f, FMath::Clamp((N - .3f) * .85f, 0.f, .5f) * (.8f + .4f * Fine));
            case EPalmWall::Blank: { const float K = .86f + .16f * N + .05f * Fine; return FLinearColor(.86f * K, .82f * K, .72f * K, 1.f); }
            case EPalmWall::Shade: return FLinearColor(.05f, .045f, .05f, .62f * FMath::Square(1.f - D));
            default: { const float Ends = FMath::Min(U, 1.f - U) * 24.f - Fine; return FLinearColor(.83f, .74f, .5f, FMath::Clamp(Ends, 0.f, 1.f) * (.72f + .2f * N) * (D > .06f && D < .94f ? 1.f : 0.f)); }
            }
        });
}

// ---- which way it leans, at half the size

FColor Leaning(float Dx, float Dy, float Smooth)
{
    // Green runs down the picture, as the engine wants it.
    const float Long = FMath::Sqrt(Dx * Dx + Dy * Dy + 1.f);
    return FColor(uint8(FMath::Clamp(127.5f - 127.f * Dx / Long, 0.f, 255.f)), uint8(FMath::Clamp(127.5f - 127.f * Dy / Long, 0.f, 255.f)), 255, uint8(FMath::Clamp(Smooth, 0.f, 1.f) * 255.f));
}
// ---- a wall that has been painted again and again

/** As FPalmBrush::Noise, but after so many steps to the side it begins anew. */
float Ring(float X, float Y, int32 Steps, uint32 Seed)
{
    const int32 Ix = FMath::FloorToInt32(X), Iy = FMath::FloorToInt32(Y);
    const auto At = [Seed, Steps](int32 Px, int32 Py)
    {
        uint32 N = uint32((Px % Steps + Steps) % Steps) * 374761393u + uint32(Py) * 668265263u + Seed * 2246822519u;
        N = (N ^ (N >> 13)) * 1274126177u;
        return float((N ^ (N >> 16)) & 0xffffu) / 65535.f;
    };
    const float Fx = X - Ix, Fy = Y - Iy, Sx = Fx * Fx * (3.f - 2.f * Fx), Sy = Fy * Fy * (3.f - 2.f * Fy);
    return FMath::Lerp(FMath::Lerp(At(Ix, Iy), At(Ix + 1, Iy), Sx), FMath::Lerp(At(Ix, Iy + 1), At(Ix + 1, Iy + 1), Sx), Sy);
}
float Rings(float X, float Y, int32 Steps, uint32 Seed) { return Ring(X, Y, Steps, Seed) * .55f + Ring(X * 2.f, Y * 2.f, Steps * 2, Seed + 7u) * .3f + Ring(X * 4.f, Y * 4.f, Steps * 4, Seed + 13u) * .15f; }

void Over(FLinearColor& Is, const FLinearColor& Ink, float A)
{
    const float All = A + Is.A * (1.f - A);
    if (A <= 0.f || All <= 0.f) return;
    const float K = A / All;
    Is = FLinearColor(FMath::Lerp(Is.R, Ink.R, K), FMath::Lerp(Is.G, Ink.G, K), FMath::Lerp(Is.B, Ink.B, K), All);
}

/** What the wall was painted with last, what shows where that has come off, and what under that. Body 0: nobody has painted it, only time has been there. */
struct FCoat { uint32 Ink, Under, Deep; float Body, Peel, Block; };
const FCoat CoatOf[] = {
    {0, 0xa3b8ad, 0x938a7e, 0.f, .1f, .5f},
    {0x82aea4, 0xddd2b9, 0x9a9186, .93f, .5f, .3f},     // sea green
    {0xc98d78, 0xb5c4b6, 0x9a9186, .93f, .42f, .3f},    // salmon
    {0xaaaba6, 0xcdb988, 0x8f877c, .9f, .2f, 1.f},      // the grey of those who paint over
    {0, 0xc69a86, 0x8f877c, 0.f, .3f, .9f},
    {0x8ba6b3, 0xddd5c2, 0x9a9186, .93f, .44f, .4f},    // sky
    {0xd0b06e, 0xa9beb1, 0x968d81, .92f, .36f, .3f},    // butter
    {0xb98391, 0xdcd1ba, 0x9a9186, .92f, .5f, .4f}};    // pink

/** Eight metres of wall, two and a half high; its ends meet. Part of Parts, side by side. */
void PaintCoat(FPalmPicture& On, const FIntRect& Cell, int32 I, int32 Part, int32 Parts)
{
    constexpr float Long = 800.f, High = 250.f;
    constexpr int32 Rim = 2;
    const FCoat& Its = CoatOf[I];
    const uint32 Seed = 700u + I * 31u;
    const int32 W = Cell.Width(), H = Cell.Height(), X0 = W * Part / Parts, X1 = W * (Part + 1) / Parts, Wide = X1 - X0 + Rim;
    const float Px = Long / W, Py = High / H;
    // How far the paint is gone: above 0 it is.
    TArray<float> Gone;
    Gone.SetNumUninitialized(Wide * (H + Rim));
    for (int32 Y = -Rim; Y < H; ++Y) for (int32 X = X0 - Rim; X < X1; ++X)
    {
        const float Xc = (X + .5f) * Px, Yc = (Y + .5f) * Py, Up = High - Yc, Joint = FMath::Abs(FMath::Frac(Xc / 400.f + .5f) - .5f) * 400.f;
        const float Dx = (Rings(Xc / 25.f, Yc / 25.f, 32, Seed + 1u) - .5f) * 26.f, Dy = (Rings(Xc / 25.f, Yc / 25.f, 32, Seed + 2u) - .5f) * 26.f;
        const float F = Rings((Xc + Dx) / 50.f, (Yc + Dy) / 50.f, 16, Seed + 3u) * .62f + Rings((Xc + Dx) / 12.5f, (Yc + Dy) / 12.5f, 64, Seed + 4u) * .38f;
        const float Where = Ring(Xc / 100.f, Yc / 80.f, 8, Seed + 5u);
        Gone[(Y + Rim) * Wide + X - X0 + Rim] = F + (Where - .5f) * .24f + .11f * FMath::Exp(-Up / 24.f) + .05f * FMath::Exp(-Yc / 10.f) + .05f * FMath::Exp(-Joint / 9.f) - (.76f - Its.Peel * .1f);
    }
    // Where carts, bicycles and bumpers have been along.
    struct FScrape { float X, Y, Dx, Dy, Pen; bool bDark; };
    TArray<FScrape> Scrapes;
    const FRandomStream Rng(int32(Seed * 131u));
    for (int32 K = 0; K < 18; ++K)
    {
        const float Far = Rng.FRandRange(10.f, 74.f), Lean = Rng.FRandRange(-.12f, .12f);
        Scrapes.Add({Rng.FRandRange(8.f, Long - 84.f), High - Rng.FRandRange(26.f, 104.f), Far, Far * Lean, Rng.FRandRange(.25f, 1.1f), Rng.FRand() < .5f});
    }
    const FLinearColor Ink = PalmRgb(Its.Ink), Under = PalmRgb(Its.Under), Deep = PalmRgb(Its.Deep);
    for (int32 Y = 0; Y < H; ++Y) for (int32 X = X0; X < X1; ++X)
    {
        const float Xc = (X + .5f) * Px, Yc = (Y + .5f) * Py, Up = High - Yc;
        const int32 At = (Y + Rim) * Wide + X - X0 + Rim;
        const float Here = Gone[At], Before = Gone[At - Rim * Wide - Rim], In = FMath::Clamp(Here * 120.f + .5f, 0.f, 1.f), InBefore = FMath::Clamp(Before * 120.f + .5f, 0.f, 1.f);
        const float Slow = Rings(Xc / 100.f, Yc / 62.5f, 8, Seed + 8u), Mid = Rings(Xc / 20.f, Yc / 20.f, 40, Seed + 9u), Fine = Ring(Xc / 2.5f, Yc / 2.5f, 320, Seed + 10u), Grain = FPalmBrush::Noise(X * .93f, Y * .93f, Seed + 11u);
        const float Rough = .05f * (Fine - .5f) + .09f * (Grain - .5f);
        const auto Times = [](const FLinearColor& C, float K) { return FLinearColor(C.R * K, C.G * K, C.B * K, 1.f); };
        FLinearColor Is(.34f, .29f, .22f, 0.f);
        if (Its.Body > 0.f)
        {
            // The sun has been at it, and the roller left its laps.
            const float Pale = FMath::Clamp((Slow * .5f + Mid * .28f + Ring(Xc / 5.f, Yc / 12.5f, 160, Seed + 15u) * .22f - .43f) * 1.7f, 0.f, .36f), Lap = FMath::Abs(FMath::Frac(Xc / 25.f + .06f * Mid) - .5f) > .455f ? .022f : 0.f;
            Is = Times(FMath::Lerp(Ink, FLinearColor(.93f, .89f, .8f), Pale), 1.f + .1f * (Mid - .5f) - Lap + Rough);
            Is.A = Its.Body;
        }
        else
        {
            // It came down the wall, and dried in long tongues.
            const float Tongue = Rings(Xc / 20.f, Yc / 125.f, 40, Seed + 15u);
            Over(Is, FLinearColor(.33f, .275f, .21f), .3f * FMath::Clamp((Slow * .45f + Tongue * .55f - .5f) * 5.f, 0.f, 1.f) * (.35f + 1.1f * Mid));
            Over(Is, FLinearColor(.97f, .94f, .87f), .26f * FMath::Clamp((.47f - Slow * .6f - Mid * .4f) * 5.f, 0.f, 1.f));
            Over(Is, FLinearColor(.2f, .17f, .14f), FMath::Clamp(.07f - Rough, 0.f, .14f));
        }
        // The blocks it is built of come through the plaster.
        const int32 Row = FMath::FloorToInt32(Yc / 20.f);
        const float Ly = FMath::Abs(FMath::Frac(Yc / 20.f + .5f) - .5f) * 20.f, Lx = FMath::Abs(FMath::Frac(Xc / 40.f + (Row & 1) * .5f + .5f) - .5f) * 40.f;
        const float Line = FMath::Max(FMath::Exp(-Ly * Ly * .9f), FMath::Exp(-Lx * Lx * .9f)), Thin = FMath::Clamp((Rings(Xc / 80.f, Yc / 50.f, 10, Seed + 12u) - .4f) * 4.f, 0.f, 1.f);
        Over(Is, FLinearColor(.2f, .17f, .14f), .3f * Its.Block * Line * Thin * (.45f + .9f * Fine));
        // Paint that has come off: the older one, and where that is gone, too, the plaster.
        Over(Is, Times(Under, .97f + .12f * (Mid - .5f) + Rough), In * .97f);
        Over(Is, Times(Deep, .86f + .3f * (Mid - .5f) + Rough * 2.2f), FMath::Clamp((Here - .03f - .05f * Fine) * 80.f, 0.f, 1.f) * .97f);
        Over(Is, FLinearColor(.1f, .085f, .08f), .6f * In * (1.f - InBefore));
        Over(Is, FLinearColor(1.f, .97f, .9f), .42f * (1.f - In) * InBefore);
        // A groove every four metres, so that it may crack there and nowhere else.
        // Most of it is full of paint: one straight black line from top to bottom would look like a fault of the picture.
        const float Side = (FMath::Frac(Xc / 400.f + .5f) - .5f) * 400.f;
        const float Open = FMath::Clamp((FPalmBrush::Noise(Yc / 27.f, 7.3f * (FMath::RoundToInt32(Xc / 400.f) & 1), Seed + 16u) - .5f) * 5.f, 0.f, 1.f);
        Over(Is, Times(Is, .62f), (.3f + .45f * Open) * FMath::Exp(-Side * Side * 1.6f));
        Over(Is, FLinearColor(.12f, .1f, .09f), .5f * Open * FMath::Exp(-Side * Side * 2.4f));
        Over(Is, FLinearColor(1.f, .97f, .9f), (.06f + .16f * Open) * FMath::Exp(-FMath::Square(Side - 1.15f) * 6.f));
        for (const FScrape& S : Scrapes)
        {
            if (FMath::Abs(Yc - S.Y) > 10.f || Xc < S.X - 1.f || Xc > S.X + S.Dx + 1.f) continue;
            const float T = FMath::Clamp((Xc - S.X) / S.Dx, 0.f, 1.f), Off = (Yc - S.Y - S.Dy * T) / (S.Pen * (.4f + 1.2f * T * (1.f - T) * 2.f));
            Over(Is, S.bDark ? FLinearColor(.13f, .11f, .1f) : FLinearColor(.93f, .9f, .84f), .38f * FMath::Exp(-Off * Off) * FMath::Clamp(Fine * 1.4f - .1f, 0.f, 1.f) * FMath::Min(1.f, 6.f * FMath::Min(T, 1.f - T)));
        }
        // Dust below, soot under the cap.
        Over(Is, FLinearColor(.24f, .185f, .12f), FMath::Clamp(.44f * FMath::Exp(-Up / 15.f) * (.4f + 1.1f * Mid) + .2f * FMath::Exp(-Up / 60.f) * (.3f + 1.2f * Slow), 0.f, .7f));
        Over(Is, FLinearColor(.13f, .115f, .1f), FMath::Clamp(.42f * FMath::Exp(-Yc / 5.f) * (.3f + 1.2f * Mid) + .16f * FMath::Exp(-Yc / 42.f) * (.2f + 1.4f * Rings(Xc / 12.5f, Yc / 125.f, 64, Seed + 14u)), 0.f, .6f));
        // How much it covers tells CoatRelief where the paint is gone.
        Is.A = FMath::Lerp(Its.Body > 0.f ? Its.Body : FMath::Min(Is.A, .84f), .97f, In);
        const auto Byte = [](float K) { return uint8(FMath::Clamp(K, 0.f, 1.f) * 255.f + .5f); };
        On.Px[(Cell.Min.Y + Y) * On.Wide + Cell.Min.X + X] = FColor(Byte(Is.R), Byte(Is.G), Byte(Is.B), Byte(Is.A));
    }
}

/** Three metres of it, one high. */
void PaintCrack(FPalmPicture& On, const FIntRect& Cell, int32 I)
{
    FPalmBrush B(On, Cell);
    const float A = B.Across() / B.Down();
    const FRandomStream Rng(5100 + I * 97);
    struct FArm { V At; float Way, Long, Pen; int32 Deep; };
    TArray<FArm> Arms;
    TArray<TArray<V>> Lines;
    TArray<float> Pens;
    if (I == 0)
    {
        // From joint to joint of the blocks, as a stair.
        V At(.06f, .06f);
        TArray<V> P;
        P.Add(At);
        while (At.X < A - .5f && At.Y < .84f)
        {
            const float Far = Rng.FRand() < .3f ? .2f : .6f;      // half a block or one and a half: so it goes down where two of them meet
            for (const V& Step : {V(Far, 0.f), V(0.f, .2f)})
            {
                const V To = At + Step;
                for (int32 K = 1; K <= 4; ++K) P.Add(V(FMath::Lerp(At.X, To.X, K / 4.f) + Rng.FRandRange(-.007f, .007f), FMath::Min(.95f, FMath::Lerp(At.Y, To.Y, K / 4.f) + Rng.FRandRange(-.007f, .007f))));
                At = To;
                if (Rng.FRand() < .3f) Arms.Add({At, Rng.FRandRange(-.6f, 2.f), Rng.FRandRange(.1f, .35f), .0055f, 1});
            }
        }
        Lines.Add(P);
        Pens.Add(.0125f);
    }
    else Arms.Add({I == 1 ? V(.08f, .1f) : I == 2 ? V(.08f, .5f) : V(A - .1f, .12f), I == 1 ? .26f : I == 2 ? .02f : 2.86f, I == 2 ? 2.9f : 2.6f, .0105f, 0});
    for (int32 K = 0; K < Arms.Num() && K < 40; ++K)
    {
        const FArm Arm = Arms[K];
        V At = Arm.At;
        float Way = Arm.Way;
        TArray<V> P;
        P.Add(At);
        for (float Far = 0.f; Far < Arm.Long; )
        {
            const float Step = Rng.FRandRange(.018f, .055f);
            Way = FMath::Lerp(Way, Arm.Way, .22f) + Rng.FRandRange(-.6f, .6f);
            At = At + V(FMath::Cos(Way) * Step, FMath::Sin(Way) * Step);
            if (At.X < .02f || At.X > A - .02f || At.Y < .02f || At.Y > .98f) break;
            Far += Step;
            P.Add(At);
            if (Arm.Deep < 2 && Rng.FRand() < .075f) Arms.Add({At, Way + (Rng.FRand() < .5f ? -1.f : 1.f) * Rng.FRandRange(.6f, 1.4f), Arm.Long * Rng.FRandRange(.08f, .28f), Arm.Pen * .6f, Arm.Deep + 1});
        }
        Lines.Add(P);
        Pens.Add(Arm.Pen);
    }
    if (I == 3)
    {
        // Somebody has been over it with a putty knife: grey as mortar is, broad here and thin there, and smeared out along its edge.
        const TArray<V>& P = Lines[0];
        Each(On, Cell, [&](float U, float D)
            {
                const V Here(U * A, D);
                float Least = .1f, Came = 0.f;
                for (int32 K = 0; K + 1 < P.Num(); ++K)
                {
                    if (Here.X < FMath::Min(P[K].X, P[K + 1].X) - .1f || Here.X > FMath::Max(P[K].X, P[K + 1].X) + .1f) continue;
                    const V Way = P[K + 1] - P[K], To = Here - P[K];
                    const float Part = FMath::Clamp((To.X * Way.X + To.Y * Way.Y) / FMath::Max(1.e-6f, Way.X * Way.X + Way.Y * Way.Y), 0.f, 1.f), Far = (To - Way * Part).Size();
                    if (Far < Least) { Least = Far; Came = K + Part; }
                }
                const float Broad = FPalmBrush::Clouds(Came * .33f, 2.5f, 5300u), Edge = FPalmBrush::Clouds(Here.X * 13.f, Here.Y * 17.f, 5301u), Drag = FPalmBrush::Clouds(Here.X * 5.f + Edge, Here.Y * 46.f, 5302u);
                const float In = .008f + .052f * Broad + .034f * (Edge - .5f) - Least, Is = FMath::Clamp(In * 110.f, 0.f, 1.f), Rim = FMath::Clamp(1.f - FMath::Abs(In - .004f) * 170.f, 0.f, 1.f);
                const FLinearColor Ink = FMath::Lerp(PalmRgb(0x767a76), PalmRgb(0xa0a29b), FMath::Clamp(Drag * 1.3f - .15f, 0.f, 1.f)) * (1.f - .22f * Rim);
                return FLinearColor(Ink.R, Ink.G, Ink.B, .94f * Is);
            });
    }
    // The lip that catches the light, then the gap.
    for (int32 Turn = 0; Turn < 2; ++Turn)
        for (int32 K = 0; K < Lines.Num(); ++K)
            for (int32 N = 0; N + 1 < Lines[K].Num(); ++N)
            {
                const float Pen = Pens[K] * (1.f - .72f * N / Lines[K].Num()) * Rng.FRandRange(.65f, 1.3f), Off = Turn ? 0.f : .006f;
                if (I == 3 && K == 0 && Turn && N % 7 < 4) continue;
                B.Line((Lines[K][N].X + Off) / A, Lines[K][N].Y + Off, (Lines[K][N + 1].X + Off) / A, Lines[K][N + 1].Y + Off, Pen, Turn ? PalmRgb(0x1b1714, .82f) : PalmRgb(0xf6efe0, .3f));
            }
    // Splinters that have dropped out beside it.
    for (int32 K = 0; K < 12; ++K)
    {
        const TArray<V>& P = Lines[Rng.RandHelper(FMath::Min(3, Lines.Num()))];
        const V At = P[Rng.RandHelper(P.Num())];
        V Bit[5];
        for (int32 N = 0; N < 5; ++N) { const float T = UE_TWO_PI * N / 5.f, R = Rng.FRandRange(.35f, 1.f); Bit[N] = V(FMath::Cos(T) * R, FMath::Sin(T) * R); }
        const float Size = Rng.FRandRange(.01f, .034f);
        B.Shape(Bit, At.X / A, At.Y, Size, PalmRgb(0x2b2520, .8f), false);
        B.Shape(Bit, (At.X + Size * .22f) / A, At.Y + Size * .22f, Size * .9f, PalmRgb(0x968c7e), false);
    }
}

/** A name, and whoever had to paint over it did not look for the right colour. Three metres. */
void PaintBuff(FBill& P, int32 I)
{
    const float A = P.A;
    PaintTag(P, I == 0 ? 0 : I == 1 ? 3 : I == 2 ? 1 : 7);
    static const uint32 Inks[] = {0xcac4b6, 0xa9a9a4, 0xbba58d, 0xa7b4b8};
    const uint32 Seed = 900u + I * 23u;
    const FRandomStream Rng(6100 + I * 71);
    struct FStroke { float X, Y0, Y1, Tone; };
    TArray<FStroke> Strokes;
    constexpr float Roll = .245f;       // as wide as the roller
    for (int32 Coat = 0; Coat < 2; ++Coat)
    {
        const float From = Coat ? A * Rng.FRandRange(.08f, .5f) : .1f, To = Coat ? FMath::Min(A - .1f, From + A * Rng.FRandRange(.3f, .5f)) : A - .1f, Tone = Rng.FRandRange(-.035f, .035f);
        const float Top = Coat ? Rng.FRandRange(.08f, .3f) : .2f, Low = Coat ? Rng.FRandRange(.68f, .92f) : .84f;
        for (float X = From + Roll * .5f; X < To; X += Roll * Rng.FRandRange(.72f, .96f)) Strokes.Add({X, FMath::Max(.05f, Top + Rng.FRandRange(-.07f, .07f)), FMath::Min(.95f, Low + Rng.FRandRange(-.09f, .07f)), Tone + Rng.FRandRange(-.018f, .018f)});
    }
    const FLinearColor Ink = PalmRgb(Inks[I]);
    for (int32 Y = 0; Y < P.Cell.Height(); ++Y) for (int32 X = 0; X < P.Cell.Width(); ++X)
    {
        const float U = (X + .5f) / P.Cell.Height(), D = (Y + .5f) / P.Cell.Height();
        const float Nap = FPalmBrush::Noise(X * .5f, Y * .06f, Seed) * .6f + FPalmBrush::Noise(X * .9f, Y * .9f, Seed + 1u) * .4f, Slow = FPalmBrush::Clouds(U * 3.f, D * 3.f, Seed + 2u);
        FColor& C = P.On.Px[(P.Cell.Min.Y + Y) * P.On.Wide + P.Cell.Min.X + X];
        FLinearColor Is(C.R / 255.f, C.G / 255.f, C.B / 255.f, C.A / 255.f * .8f);
        for (const FStroke& S : Strokes)
        {
            const float Off = FMath::Abs(U - S.X) - Roll * .5f + (FPalmBrush::Noise(S.X * 91.f, D * 60.f, Seed + 3u) - .5f) * .012f;
            if (Off > 0.f) continue;
            // It runs dry towards its ends.
            const float Ends = FMath::Min(D - S.Y0, S.Y1 - D) + (Nap - .5f) * .075f;
            if (Ends <= 0.f) continue;
            const float Seam = Off > -.014f ? -.03f : 0.f, K = 1.f + S.Tone + Seam + .07f * (Slow - .5f) + .06f * (Nap - .5f);
            Over(Is, FLinearColor(Ink.R * K, Ink.G * K, Ink.B * K), FMath::Clamp(Ends * 11.f, 0.f, 1.f) * (.78f + .16f * Slow) * FMath::Clamp(-Off * 160.f, 0.f, 1.f));
        }
        const auto Byte = [](float K) { return uint8(FMath::Clamp(K, 0.f, 1.f) * 255.f + .5f); };
        C = FColor(Byte(Is.R), Byte(Is.G), Byte(Is.B), Byte(Is.A));
    }
}

// ---- what lies before it. On these the wall is above and the road below

/** One leaf and its shadow; X, Y and Size are parts of the cell's height. */
void Leaf(FPalmBrush& B, const FRandomStream& Rng, float X, float Y, float Size)
{
    static const uint32 Inks[] = {0x8a6632, 0x6b4a26, 0xad8d49, 0x7a3f22, 0x5f5a2c, 0x9c7a55};
    const V Is[] = {{-1.f, 0.f}, {-.45f, -.42f}, {.3f, -.4f}, {1.05f, 0.f}, {.3f, .38f}, {-.45f, .4f}};
    const float A = B.Across() / B.Down(), Turn = Rng.FRandRange(0.f, UE_TWO_PI), Dx = FMath::Cos(Turn) * Size, Dy = FMath::Sin(Turn) * Size;
    B.Shape(Is, (X + Size * .2f) / A, Y + Size * .28f, Size, PalmRgb(0x120f0c, .45f), true, Turn);
    B.Shape(Is, X / A, Y, Size, PalmRgb(Inks[Rng.RandHelper(UE_ARRAY_COUNT(Inks))]), true, Turn);
    B.Line((X - Dx * 1.25f) / A, Y - Dy * 1.25f, (X + Dx * .8f) / A, Y + Dy * .8f, .0028f, PalmRgb(0xd9bf86, .6f));
}


/** Eight metres of pavement, and one out from the wall: what the wind brings and no broom takes away. Its ends meet, and those of the other one. */
void PaintDust(FPalmPicture& On, const FIntRect& Cell, int32 I)
{
    const uint32 Seed = 1100u + I * 29u;
    const int32 W = Cell.Width(), H = Cell.Height();
    for (int32 Y = 0; Y < H; ++Y) for (int32 X = 0; X < W; ++X)
    {
        const float Xc = (X + .5f) * 800.f / W, Out = (Y + .5f) * 100.f / H;
        const float Own = FMath::Clamp(FMath::Min(Xc, 800.f - Xc) / 60.f, 0.f, 1.f);
        const auto Cloud = [Xc, Seed, Own](float Size, float Down, uint32 Of)
        {
            const float Common = Own < 1.f ? Rings(Xc / Size, Down, FMath::RoundToInt32(800.f / Size), 1090u + Of) : 0.f;
            return Own > 0.f ? FMath::Lerp(Common, Rings(Xc / Size, Down, FMath::RoundToInt32(800.f / Size), Seed + Of), Own) : Common;
        };
        const float Slow = Cloud(50.f, Out / 50.f, 0u), Mid = Cloud(12.5f, Out / 12.5f, 1u), Grain = FPalmBrush::Noise(X * .9f, Y * .9f, Seed + 2u), Far = Out * (.55f + 1.1f * Slow);
        FLinearColor Is(.23f, .185f, .135f, FMath::Clamp((.8f * FMath::Exp(-Far / 5.f) * (.6f + Mid) + .62f * FMath::Exp(-Far / 24.f) * FMath::Clamp((Mid - .3f) * 2.4f, 0.f, 1.3f) + .16f * Slow * FMath::Exp(-Out / 55.f)) * (.72f + .56f * Grain), 0.f, .82f));
        // Sand from the beach lies in pale drifts, deep against the wall and thin where the feet go.
        const float Drift = FMath::Clamp((Cloud(133.33f, .5f, 4u) - .32f) * 2.8f, 0.f, 1.f), Reach = 9.f + 62.f * Drift * (.45f + 1.1f * Slow);
        const float Sand = FMath::Clamp((1.f - Out / Reach) * 1.9f + (Mid - .5f) * 1.6f + (Grain - .5f) * 1.1f, 0.f, 1.f);
        Over(Is, FMath::Lerp(FLinearColor(.60f, .51f, .38f), FLinearColor(.83f, .74f, .58f), FMath::Clamp(.5f * Grain + .7f * Mid - .1f, 0.f, 1.f)), .84f * Sand);
        // Moss and weeds stand in the joint.
        const float Green = FMath::Clamp((Cloud(25.f, .5f, 3u) - .5f) * 7.f, 0.f, 1.f) * FMath::Exp(-Out / (2.5f + 6.f * Mid));
        Over(Is, FMath::Lerp(FLinearColor(.17f, .21f, .09f), FLinearColor(.33f, .37f, .16f), Grain), .85f * Green);
        // Grit.
        if (Grain > .93f && Mid * FMath::Exp(-Out / 32.f) > .2f) Over(Is, Grain > .965f ? FLinearColor(.6f, .55f, .47f) : FLinearColor(.14f, .115f, .09f), .55f);
        Is.A *= FMath::Clamp((97.f - Out) / 22.f, 0.f, 1.f);
        const auto Byte = [](float K) { return uint8(FMath::Clamp(K, 0.f, 1.f) * 255.f + .5f); };
        On.Px[(Cell.Min.Y + Y) * On.Wide + Cell.Min.X + X] = FColor(Byte(Is.R), Byte(Is.G), Byte(Is.B), Byte(Is.A));
    }
    FPalmBrush B(On, Cell);
    const FRandomStream Rng(7100 + I * 53);
    const float A = B.Across() / B.Down();
    // Blades of grass in tufts, then leaves, most of them where the wind stops.
    for (int32 K = 0; K < 13; ++K)
    {
        const float X = Rng.FRandRange(.2f, A - .2f);
        for (int32 N = Rng.RandRange(4, 13); N > 0; --N)
        {
            const float From = X + Rng.FRandRange(-.05f, .05f), Way = Rng.FRandRange(-1.1f, 1.1f), Long = Rng.FRandRange(.04f, .15f);
            B.Line(From / A, .004f, (From + FMath::Sin(Way) * Long) / A, .004f + FMath::Cos(Way) * Long, Rng.FRandRange(.006f, .011f), FMath::Lerp(PalmRgb(0x55682c), PalmRgb(0xa39a55), Rng.FRand()));
        }
    }
    for (int32 K = 0; K < 74; ++K) Leaf(B, Rng, Rng.FRandRange(.08f, A - .08f), .02f + .55f * FMath::Cube(Rng.FRand()), Rng.FRandRange(.017f, .036f));
    // Large ones in heaps, as they come off the almond trees.
    for (int32 K = 0; K < 7; ++K)
    {
        const float X = Rng.FRandRange(.5f, A - .5f);
        for (int32 N = Rng.RandRange(3, 9); N > 0; --N) Leaf(B, Rng, X + (Rng.FRand() + Rng.FRand() - 1.f) * .38f, .07f + .42f * FMath::Square(Rng.FRand()), Rng.FRandRange(.044f, .082f));
    }
}

/** Hundred centimetres wide, seventy-five deep. */
void PaintLitter(FPalmPicture& On, const FIntRect& Cell, int32 I)
{
    FPalmBrush B(On, Cell);
    const float A = B.Across() / B.Down();
    const FRandomStream Rng(7500 + I * 37);
    const uint32 Seed = 1200u + I * 17u;
    switch (I)
    {
    case 0:
        // Somebody spilt something, twice; it dried from the outside, and the edge is darker.
        Each(On, Cell, [&](float U, float D)
            {
                const float N = FPalmBrush::Clouds(U * 5.f, D * 3.8f, Seed), Fine = FPalmBrush::Noise(U * 90.f, D * 68.f, Seed + 1u);
                float A0 = 0.f;
                for (int32 K = 0; K < 6; ++K)
                {
                    // Two that ran together, and what splashed.
                    static const float At[6][4] = {{.36f, .46f, .33f, .3f}, {.68f, .66f, .24f, .17f}, {.86f, .3f, .035f, .032f}, {.74f, .2f, .05f, .036f}, {.12f, .86f, .042f, .03f}, {.9f, .84f, .028f, .028f}};
                    const float X = (U - At[K][0]) * A / At[K][2], Y = (D - At[K][1]) / At[K][3], Off = 1.f - FMath::Sqrt(X * X + Y * Y) + (N - .5f) * (K < 2 ? 1.5f : .5f);
                    if (Off > 0.f) A0 = FMath::Max(A0, .22f * FMath::Clamp(Off * 5.f, 0.f, 1.f) + .13f * FMath::Exp(-FMath::Square((Off - .16f) * 8.f)) + .2f * FMath::Clamp(Off * 1.2f - .35f, 0.f, 1.f) * N * 2.f);
                }
                const float Free = FMath::Clamp(FMath::Min(FMath::Min(U * A, (1.f - U) * A), FMath::Min(D, 1.f - D)) * 12.f, 0.f, 1.f);
                return FLinearColor(.13f, .11f, .09f, A0 * (.92f + .16f * Fine) * Free);
            });
        break;
    case 1:
        // A handful of the beach, blown along the wind in thin tongues. It is laid down several times as large as the other things, and longer still.
        Each(On, Cell, [&](float U, float D)
            {
                const float N = FPalmBrush::Clouds(U * 3.1f, D * 5.2f, Seed), Streak = FPalmBrush::Clouds(U * 3.4f + N * 1.8f, D * 17.f, Seed + 1u), Thin = FPalmBrush::Clouds(U * 9.f, D * 44.f, Seed + 3u), Fine = FPalmBrush::Noise(U * 256.f, D * 192.f, Seed + 2u);
                const float X = (U - .5f) * 2.f, Y = (D - .5f) * 2.f, Off = FMath::Sqrt(X * X + Y * Y) + (N - .5f) * .9f;
                const float Lies = FMath::Clamp((1.f - Off) * 1.1f + (Streak - .5f) * 3.4f + (Thin - .5f) * 1.1f - .22f, 0.f, 1.f);
                // At its rim there are grains, not a veil.
                const float Is = FMath::Clamp(Lies * 1.2f + (Fine - .5f) * (1.2f - Lies), 0.f, 1.f), Free = FMath::Clamp((1.02f - Off) * 2.2f, 0.f, 1.f) * FMath::Clamp((1.f - FMath::Max(FMath::Abs(X), FMath::Abs(Y))) * 6.f, 0.f, 1.f);
                const FLinearColor Ink = FMath::Lerp(FLinearColor(.55f, .46f, .335f), FLinearColor(.82f, .73f, .56f), FMath::Clamp(.45f * Fine + .7f * Streak - .1f, 0.f, 1.f));
                return FLinearColor(Ink.R, Ink.G, Ink.B, .66f * Is * Free);
            });
        break;
    case 2:
        // Chewing gum, trodden black, and what is left of cigarettes.
        for (int32 K = 0; K < 17; ++K) B.Disc(Rng.FRandRange(.05f, .95f), Rng.FRandRange(.06f, .94f), Rng.FRandRange(.011f, .021f), Rng.FRandRange(.011f, .021f), FMath::Lerp(PalmRgb(0x26231f, .8f), PalmRgb(0x6d665c, .7f), FMath::Square(Rng.FRand())), .006f);
        for (int32 K = 0; K < 7; ++K)
        {
            const float X = Rng.FRandRange(.1f, .9f) * A, Y = Rng.FRandRange(.1f, .9f), Way = Rng.FRandRange(0.f, UE_TWO_PI), Dx = FMath::Cos(Way) * .017f, Dy = FMath::Sin(Way) * .017f;
            B.Line((X - Dx + .004f) / A, Y - Dy + .005f, (X + Dx + .004f) / A, Y + Dy + .005f, .011f, PalmRgb(0x1a1612, .5f));
            B.Line((X - Dx) / A, Y - Dy, X / A, Y, .0095f, PalmRgb(0xc98a4a));
            B.Line(X / A, Y, (X + Dx) / A, Y + Dy, .0095f, PalmRgb(0xe6e0d2));
        }
        break;
    case 3:
        // The end of a palm leaf, dry.
        for (int32 Turn = 0; Turn < 2; ++Turn)
        {
            const FRandomStream Same(7711);
            const float Off = Turn ? 0.f : .014f;
            const auto Mid = [A](float T) { return V(FMath::Lerp(.05f, A - .1f, T), .52f - .16f * FMath::Sin(T * 2.6f)); };
            for (int32 K = 0; K < 64; ++K)
            {
                const float T = K / 64.f, Side = K & 1 ? 1.f : -1.f, Long = .34f * FMath::Sin(FMath::Lerp(.75f, 2.9f, T)) * Same.FRandRange(.75f, 1.f), Way = Side * FMath::Lerp(1.15f, .5f, T) + Same.FRandRange(-.12f, .12f);
                const V From = Mid(T), To = From + V(FMath::Cos(Way), FMath::Sin(Way)) * Long;
                const FLinearColor Ink = FMath::Lerp(PalmRgb(0x8d713c), PalmRgb(0xc2aa6b), Same.FRand());
                const V Bend[] = {From, (From + To) * .5f + V(.012f, 0.f), To};
                B.Path(Bend, Off / A, Off, 1.f, .0085f, Turn ? Ink : PalmRgb(0x120f0c, .4f));
            }
            V Rib[9];
            for (int32 K = 0; K < 9; ++K) Rib[K] = Mid(K / 8.f);
            B.Path(Rib, Off / A, Off, 1.f, .015f, Turn ? PalmRgb(0x9a7b45) : PalmRgb(0x120f0c, .4f));
        }
        break;
    case 4: case 5:
        // It dripped from the can, and the mist came down.
        for (int32 K = 0; K < 190; ++K)
        {
            static const uint32 Inks[2][4] = {{0xe0458f, 0x5b2a86, 0xf08a3c, 0x2b2030}, {0x2fb3bd, 0xf2c744, 0xefe9dc, 0x23303c}};
            const float X = .5f + (Rng.FRand() + Rng.FRand() - 1.f) * .46f, Y = .05f + .8f * FMath::Square(Rng.FRand()), R = K < 5 ? Rng.FRandRange(.01f, .017f) : K < 40 ? Rng.FRandRange(.0035f, .0085f) : Rng.FRandRange(.0014f, .0034f);
            const FLinearColor Ink = PalmRgb(Inks[I - 4][FMath::Min(3, FMath::FloorToInt32(4.f * FMath::Square(Rng.FRand())))], K < 40 ? .88f : .7f);
            B.Disc(X, Y, R, R * Rng.FRandRange(.8f, 1.25f), Ink, .002f);
        }
        break;
    case 6:
        // Leaves of the sea grape, large and round, and small ones among them.
        for (int32 K = 0; K < 30; ++K) Leaf(B, Rng, FMath::Clamp(A * .5f + (Rng.FRand() + Rng.FRand() - 1.f) * .55f, .1f, A - .1f), FMath::Clamp(.42f + (Rng.FRand() + Rng.FRand() - 1.f) * .42f, .08f, .92f), Rng.FRandRange(.024f, .046f));
        for (int32 K = 0; K < 6; ++K)
        {
            const float X = Rng.FRandRange(.14f, A - .14f), Y = Rng.FRandRange(.14f, .86f), R = Rng.FRandRange(.045f, .064f), Way = Rng.FRandRange(0.f, UE_TWO_PI);
            const FLinearColor Ink = FMath::Lerp(PalmRgb(0x8a3f22), PalmRgb(0xb98a3e), Rng.FRand());
            B.Disc((X + .008f) / A, Y + .01f, R, R * .92f, PalmRgb(0x120f0c, .5f), .01f);
            B.Disc(X / A, Y, R, R * .92f, Ink, .003f);
            for (int32 N = -2; N <= 2; ++N) { const float To = Way + N * .55f; B.Line((X - FMath::Cos(Way) * R * .8f) / A, Y - FMath::Sin(Way) * R * .8f, (X + FMath::Cos(To) * R * .72f) / A, Y + FMath::Sin(To) * R * .72f, .0035f, PalmRgb(0xe0c48a, .55f)); }
        }
        break;
    default:
        // A paper cup that a car went over, a napkin, three bottle caps.
        {
            const V Cup[] = {{-.62f, -.4f}, {.6f, -.52f}, {.72f, .5f}, {-.55f, .36f}}, Rim[] = {{.5f, -.62f}, {.78f, -.58f}, {.9f, .58f}, {.62f, .62f}}, Napkin[] = {{-.8f, -.5f}, {-.1f, -.72f}, {.7f, -.45f}, {.86f, .3f}, {.2f, .7f}, {-.66f, .5f}};
            B.Shape(Napkin, .74f, .3f, .1f, PalmRgb(0x120f0c, .45f), false, .52f);
            B.Shape(Napkin, .733f, .29f, .098f, PalmRgb(0xe9e4d8), false, .5f);
            for (int32 K = 0; K < 5; ++K) { const float X = .733f + Rng.FRandRange(-.05f, .05f), Y = .29f + Rng.FRandRange(-.06f, .06f), Way = Rng.FRandRange(0.f, 6.f); B.Line(X, Y, X + FMath::Cos(Way) * .035f, Y + FMath::Sin(Way) * .05f, .004f, PalmRgb(0xb9b2a4, .8f)); }
            B.Shape(Cup, .336f, .55f, .15f, PalmRgb(0x120f0c, .5f), false, -.42f);
            B.Shape(Cup, .33f, .54f, .148f, PalmRgb(0xeae4d6), false, -.42f);
            B.Shape(Rim, .33f, .54f, .148f, PalmRgb(0xcfc7b6), false, -.42f);
            B.Line(.262f, .5f, .4f, .44f, .035f, PalmRgb(0xd4493a));
            B.Line(.275f, .58f, .415f, .52f, .014f, PalmRgb(0x2f8f9d));
            for (int32 K = 0; K < 3; ++K)
            {
                const float X = Rng.FRandRange(.1f, .9f), Y = Rng.FRandRange(.1f, .9f);
                B.Disc(X + .003f, Y + .005f, .0215f, .0215f, PalmRgb(0x120f0c, .5f), .004f);
                B.Disc(X, Y, .0205f, .0205f, PalmRgb(K == 0 ? 0xc6a24a : K == 1 ? 0xb8433a : 0x3f7f5a), .002f);
                B.Ring(X, Y, .0165f, .003f, PalmRgb(0xffffff, .35f));
            }
        }
        break;
    }
}

void FlatRelief(FPalmPicture& To, const FIntRect& Cell, float Smooth)
{
    for (int32 Y = Cell.Min.Y / 2; Y < (Cell.Max.Y + 1) / 2; ++Y) for (int32 X = Cell.Min.X / 2; X < (Cell.Max.X + 1) / 2; ++X) To.Px[Y * To.Wide + X] = Leaning(0.f, 0.f, Smooth);
}
void PaperRelief(FPalmPicture& To, const FIntRect& Cell, uint32 Seed, float Smooth)
{
    const FIntRect Half(Cell.Min.X / 2, Cell.Min.Y / 2, (Cell.Max.X + 1) / 2, (Cell.Max.Y + 1) / 2);
    const int32 W = Half.Width(), H = Half.Height();
    const float A = float(Cell.Width()) / Cell.Height();
    TArray<float> High;
    High.SetNumUninitialized((W + 1) * (H + 1));
    for (int32 Y = 0; Y <= H; ++Y) for (int32 X = 0; X <= W; ++X) High[Y * (W + 1) + X] = Crumple((X * 2.f - (Cell.Min.X & 1) + .5f) / Cell.Width() * A, (Y * 2.f - (Cell.Min.Y & 1) + .5f) / Cell.Height(), Seed);
    const FFolds F = FoldsOf(Seed);
    for (int32 Y = 0; Y < H; ++Y) for (int32 X = 0; X < W; ++X)
    {
        const float Here = High[Y * (W + 1) + X];
        // As high as .02 of the sheet, a finger's breadth on a bill.
        float Dx = (High[Y * (W + 1) + X + 1] - Here) * .02f * H, Dy = (High[(Y + 1) * (W + 1) + X] - Here) * .02f * H;
        const auto Fold = [](float Off) { return FMath::Abs(Off) < 3.f ? (Off > 0.f ? -.3f : .3f) * (1.f - FMath::Abs(Off) / 3.f) : 0.f; };
        for (const float Fx : F.X) Dx += Fold((X + .5f) - Fx * W);
        for (const float Fy : F.Y) Dy += Fold((Y + .5f) - Fy * H);
        To.Px[(Half.Min.Y + Y) * To.Wide + Half.Min.X + X] = Leaning(FMath::Clamp(Dx, -.8f, .8f), FMath::Clamp(Dy, -.8f, .8f), Smooth * (.8f + .4f * Here));
    }
}
/** From how light it is painted: the dark is deep. */
void RoughRelief(const FPalmPicture& From, FPalmPicture& To, const FIntRect& Cell, float Much, float Smooth)
{
    const auto High = [&](int32 X, int32 Y)
    {
        const FColor& C = From.Px[FMath::Clamp(Y, Cell.Min.Y, Cell.Max.Y - 1) * From.Wide + FMath::Clamp(X, Cell.Min.X, Cell.Max.X - 1)];
        return (.3f * C.R + .59f * C.G + .11f * C.B) / 255.f * C.A / 255.f;
    };
    for (int32 Y = Cell.Min.Y / 2; Y < (Cell.Max.Y + 1) / 2; ++Y) for (int32 X = Cell.Min.X / 2; X < (Cell.Max.X + 1) / 2; ++X)
        To.Px[Y * To.Wide + X] = Leaning(FMath::Clamp((High(X * 2 + 2, Y * 2) - High(X * 2 - 1, Y * 2)) * Much * .33f, -.6f, .6f), FMath::Clamp((High(X * 2, Y * 2 + 2) - High(X * 2, Y * 2 - 1)) * Much * .33f, -.6f, .6f), Smooth);
}

/** A coat of paint is a skin: where it has come off the wall lies deeper, however light it is there. What has come off covers more than what is left. */
void CoatRelief(const FPalmPicture& From, FPalmPicture& To, const FIntRect& Cell, float Body)
{
    const float Skin = Body > 0.f ? Body + .005f : .85f;
    const auto High = [&](int32 X, int32 Y)
    {
        const FColor& C = From.Px[FMath::Clamp(Y, Cell.Min.Y, Cell.Max.Y - 1) * From.Wide + FMath::Clamp(X, Cell.Min.X, Cell.Max.X - 1)];
        const float A = C.A / 255.f, Bare = FMath::Clamp((A - Skin) / (.965f - Skin), 0.f, 1.f);
        return .8f * (1.f - A * (1.f - (.3f * C.R + .59f * C.G + .11f * C.B) / 255.f)) * (1.f - Bare) - .4f * Bare;
    };
    for (int32 Y = Cell.Min.Y / 2; Y < (Cell.Max.Y + 1) / 2; ++Y) for (int32 X = Cell.Min.X / 2; X < (Cell.Max.X + 1) / 2; ++X)
        To.Px[Y * To.Wide + X] = Leaning(FMath::Clamp((High(X * 2 + 2, Y * 2) - High(X * 2 - 1, Y * 2)) * 1.1f, -.6f, .6f), FMath::Clamp((High(X * 2, Y * 2 + 2) - High(X * 2, Y * 2 - 1)) * 1.1f, -.6f, .6f), .07f + .05f * FMath::Clamp(High(X * 2, Y * 2), 0.f, 1.f));
}
