#pragma once
// Just enough of the engine's math for PalmDriveRig.h and PalmBoomEase.h to be built by themselves.
#include <algorithm>
#include <cmath>
#include <cstdint>
using int32 = int32_t; using uint32 = uint32_t;
namespace FMath
{
inline float Exp(float X) { return std::exp(X); }
inline float Sqrt(float X) { return std::sqrt(X); }
inline float Sin(float X) { return std::sin(X); }
inline float Cos(float X) { return std::cos(X); }
inline float Tan(float X) { return std::tan(X); }
inline float Atan(float X) { return std::atan(X); }
inline float Tanh(float X) { return std::tanh(X); }
inline float Abs(float X) { return std::fabs(X); }
inline float Square(float X) { return X * X; }
inline float Sign(float X) { return X > 0.f ? 1.f : X < 0.f ? -1.f : 0.f; }
template <class T> T Min(T A, T B) { return A < B ? A : B; }
template <class T> T Max(T A, T B) { return A > B ? A : B; }
template <class T> T Clamp(T X, T A, T B) { return X < A ? A : X > B ? B : X; }
inline float Lerp(float A, float B, float T) { return A + (B - A) * T; }
inline float UnwindDegrees(float A) { while (A > 180.f) A -= 360.f; while (A < -180.f) A += 360.f; return A; }
inline float FindDeltaAngleDegrees(float A, float B) { return UnwindDegrees(B - A); }
inline float RadiansToDegrees(float A) { return A * 57.29577951f; }
inline float DegreesToRadians(float A) { return A / 57.29577951f; }
}
