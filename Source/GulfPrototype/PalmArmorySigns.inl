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
