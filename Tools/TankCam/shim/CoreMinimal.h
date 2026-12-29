#pragma once
// Just enough of the engine's math for PalmMantisBoom.h to be built by itself.
#include <algorithm>
#include <cmath>
#include <cstdint>
using int32 = int32_t;
struct FVector
{
    double X = 0., Y = 0., Z = 0.;
    static const FVector ZeroVector;
    FVector() = default;
    FVector(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
    FVector operator+(const FVector& B) const { return { X + B.X, Y + B.Y, Z + B.Z }; }
    FVector operator-(const FVector& B) const { return { X - B.X, Y - B.Y, Z - B.Z }; }
    FVector operator*(double K) const { return { X * K, Y * K, Z * K }; }
    double SizeSquared() const { return X * X + Y * Y + Z * Z; }
    double Size() const { return std::sqrt(SizeSquared()); }
    double Size2D() const { return std::hypot(X, Y); }
    static double DistSquared(const FVector& A, const FVector& B) { return (A - B).SizeSquared(); }
    static double DotProduct(const FVector& A, const FVector& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
};
inline const FVector FVector::ZeroVector{};
namespace FMath
{
inline double Exp(double X) { return std::exp(X); }
inline double Sqrt(double X) { return std::sqrt(X); }
inline double Square(double X) { return X * X; }
inline double Sin(double X) { return std::sin(X); }
inline double Cos(double X) { return std::cos(X); }
inline double Abs(double X) { return std::fabs(X); }
inline double Min(double A, double B) { return A < B ? A : B; }
inline double Max(double A, double B) { return A > B ? A : B; }
inline double Clamp(double X, double A, double B) { return X < A ? A : X > B ? B : X; }
inline double SmoothStep(double A, double B, double X) { X = Clamp((X - A) / (B - A), 0., 1.); return X * X * (3. - 2. * X); }
inline double DegreesToRadians(double A) { return A * 0.017453292519943295; }
inline double UnwindDegrees(double A) { while (A > 180.) A -= 360.; while (A < -180.) A += 360.; return A; }
inline double FindDeltaAngleDegrees(double A, double B) { return UnwindDegrees(B - A); }
}
