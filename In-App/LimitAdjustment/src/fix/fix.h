// Penghubung LimitAdjustment (C++) dan kumpulan fix (C)
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int  FixesApply(int* skipped);   // jumlah titik yang terpasang (fix.c)
void FixLog(const char* line);   // ke LimitAdjustment.log dan logcat (log.cpp)
#ifdef __cplusplus
}
#endif
