// Bent neon tubing in the same right / up / out coordinates as the municipal shop mesh.
// Points on a 6 by 9 grid, separated strokes leave dark breaks between letters.
namespace TideNeon
{
using Ink = EPalmInk;

const char* Path(TCHAR Letter)
{
    switch (Letter)
    {
        case 'T': return "0969 3930";
        case 'I': return "1959 3930 1050";
        case 'D': return "00094968624100";
        case 'E': return "69090060 0555";
        case 'A': return "00294960 1353";
        case 'R': return "00095968665505 3460";
        case 'M': return "0009356960";
        case 'S': return "69190806155564615000";
        case 'N': return "00096069";
        case 'G': return "691908010050616434";
        case 'P': return "00095968665505";
        case 'O': return "105061685919080110";
        case 'L': return "090060";
        case 'Y': return "093469 3430";
        case 'C': return "691908011060";
        case 'U': return "090110506169";
        case '0': return "105061685919080110 0158";
        case '1': return "173930 1050";
        case '2': return "081959686555010060";
        case '3': return "095968665565615000 2555";
        case '4': return "490363 4940";
        case '5': return "690905556461501000";
        case '6': return "59190801105061645505";
        case '7': return "096920";
        case '8': return "1050616455150809195968665515040110";
        case '9': return "6059681909055566";
        case 'Z': return "09690060";
        case '/': return "0069";
    case '-': return "0464";
    case 'J': return "0969 49411001";
    case 'V': return "093069";
    case 'W': return "0910335069";
    case 'H': return "0900 0565 6960";
    case 'B': return "00094968655505 5564615000";
        default: return "";
    }
}

void Sign(FPalmModel& M, const TCHAR* Text, const FVector& Center, double Height,
          Ink Colour, bool bLit = true, double Stroke = .043)
{
    const double Unit = Height/9.;
    const double W = (FCString::Strlen(Text)*9. - 3.) * Unit;
    for (int32 I = 0; Text[I]; ++I)
    {
        const FVector Corner = Center + FVector(I*9.*Unit - W*.5, -Height*.5, 0.);
        FVector From;
        bool Pen = false;
        for (const char* It = Path(Text[I]); *It; )
        {
            if (*It == ' ') { ++It; Pen = false; continue; }
            if (!It[1] || It[1] == ' ') break;
            const FVector To = Corner + FVector((It[0]-'0')*Unit, (It[1]-'0')*Unit, 0.);
            if (Pen && !From.Equals(To))
            {
                if (bLit && Height >= 34.)
                    M.Pipe(From - FVector(0,0,4), To - FVector(0,0,4), Height*Stroke*1.6, Ink::Coal, .65f, 5);
                M.Pipe(From, To, Height*Stroke, Colour, 1.2f, 7, bLit ? FPalmModel::Lamp : FPalmModel::Solid);
            }
            Pen = true;
            From = To;
            It += 2;
        }
    }
}

// Original single-stroke shop lettering. Plot each glyph in its own
// 100-unit square, viewed from outside, with the origin at its upper left.
// One break in the name separates two independent neon circuits.
void ShopName(FPalmModel& M, const FVector& Center, double Height)
{
    constexpr double Advance = 116., Gap = 53.;
    constexpr double Width = 8. * Advance - (Advance - 100.) + Gap;
    const double Scale = Height / 100.;
    double Left = -.5 * Width;
    Ink Colour = Ink::Warm;
    for (const TCHAR* Word = FPalmArmory::Brand; *Word; ++Word)
    {
        if (*Word == TEXT(' '))
        {
            Left += Gap;
            Colour = Ink::Mint;
            continue;
        }
        const auto Stroke = [&](std::initializer_list<FVector2D> Line)
        {
            FVector Start = FVector::ZeroVector;
            bool First = true;
            for (const FVector2D& P : Line)
            {
                const FVector End = Center + FVector((Left + P.X)*Scale, (50. - P.Y)*Scale, 0.);
                if (!First)
                {
                    const FVector Join = (End - Start).GetSafeNormal() * (2.34*Scale);
                    const FVector Back(0., 0., 6.*Scale);
                    if (Height > 50.)
                        M.Pipe(Start-Join-Back,End+Join-Back,4.3*Scale,Ink::Coal,.65f,5);
                    M.Pipe(Start-Join,End+Join,3.14*Scale,Colour,1.07f,7,FPalmModel::Lamp);
                }
                Start = End;
                First = false;
            }
        };

        switch (*Word)
        {
        case TEXT('幻'):
            Stroke({{33,5},{19,30},{8,43},{36,40}});
            Stroke({{47,23},{25,57},{7,81},{47,74}});
            Stroke({{39,59},{52,88}});
            Stroke({{52,15},{94,15},{92,65},{89,87},{84,92},{68,90}});
            break;
        case TEXT('想'):
            Stroke({{6,18},{46,18}});
            Stroke({{28,4},{28,56}});
            Stroke({{27,20},{17,35},{5,46}});
            Stroke({{29,24},{45,39}});
            Stroke({{56,7},{56,55}});
            Stroke({{56,7},{91,7},{91,55}});
            for (const double Y : {22.,37.,52.}) Stroke({{56,Y},{91,Y}});
            Stroke({{15,68},{11,81},{5,89}});
            Stroke({{31,65},{31,84},{35,91},{66,91},{72,88},{74,79}});
            Stroke({{46,60},{59,73}});
            Stroke({{81,64},{94,82}});
            break;
        case TEXT('起'):
            Stroke({{9,20},{48,20}});
            Stroke({{29,4},{29,39}});
            Stroke({{5,39},{51,39}});
            Stroke({{31,39},{31,77}});
            Stroke({{31,57},{49,57}});
            Stroke({{15,51},{13,71},{5,93}});
            Stroke({{13,65},{25,77},{40,85},{56,89},{94,89}});
            Stroke({{58,10},{89,10},{89,43}});
            Stroke({{59,39},{89,39}});
            Stroke({{59,39},{59,66},{63,72},{87,72},{92,67},{93,58}});
            break;
        case TEXT('点'):
            Stroke({{46,4},{46,39}});
            Stroke({{47,19},{88,19}});
            Stroke({{18,39},{83,39},{83,66},{18,66},{18,39}});
            Stroke({{17,77},{7,93}});
            Stroke({{36,78},{40,92}});
            Stroke({{57,77},{64,92}});
            Stroke({{79,76},{92,92}});
            break;
        case TEXT('自'):
            Stroke({{46,4},{36,19}});
            Stroke({{17,19},{17,94}});
            Stroke({{17,19},{84,19},{84,94}});
            for (const double Y : {42.,65.,89.}) Stroke({{17,Y},{84,Y}});
            break;
        case TEXT('由'):
            Stroke({{12,26},{12,94}});
            Stroke({{12,26},{88,26},{88,94}});
            Stroke({{50,4},{50,89}});
            Stroke({{12,57},{88,57}});
            Stroke({{12,89},{88,89}});
            break;
        case TEXT('之'):
            Stroke({{41,5},{55,19}});
            Stroke({{13,32},{84,32},{66,50},{42,67},{30,73}});
            Stroke({{5,92},{19,75},{27,70},{37,75},{50,84},{65,89},{94,89}});
            break;
        case TEXT('路'):
            Stroke({{8,10},{38,10},{38,37},{8,37},{8,10}});
            Stroke({{26,37},{26,79}});
            Stroke({{26,57},{40,57}});
            Stroke({{10,51},{10,84}});
            Stroke({{5,88},{41,76}});
            Stroke({{64,4},{55,21},{46,32}});
            Stroke({{59,14},{89,14},{81,30},{68,44},{46,56}});
            Stroke({{54,25},{67,40},{82,49},{96,53}});
            Stroke({{53,61},{53,94}});
            Stroke({{53,61},{89,61},{89,94}});
            Stroke({{53,90},{89,90}});
            break;
        default: break;
        }
        Left += Advance;
    }
}

void Circle(FPalmModel& M, const FVector& C, double Radius, double Wire, Ink Colour, bool bLit)
{
    const auto At = [&](int32 I) {
        const double A = I*(UE_DOUBLE_TWO_PI/48.);
        return C + FVector(Radius*FMath::Cos(A), Radius*FMath::Sin(A), 0.);
    };
    for (int32 I = 0; I < 48; ++I)
        M.Pipe(At(I), At(I+1), Wire, Colour, 1.1f, 6, bLit ? FPalmModel::Lamp : FPalmModel::Solid);
}
}
