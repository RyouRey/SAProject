#pragma once
extern "C" { float sinf(float); float cosf(float); float sqrtf(float); float fabsf(float); float floorf(float); float fmodf(float, float); }
inline float fminf(float a, float b) { return a < b ? a : b; }
inline float fmaxf(float a, float b) { return a > b ? a : b; }
