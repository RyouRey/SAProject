#pragma once
typedef unsigned long uLongf; typedef unsigned long uLong; typedef unsigned char Bytef;
#define Z_OK 0
extern "C" int uncompress(Bytef* dest, uLongf* destLen, const Bytef* source, uLong sourceLen);
