// Kategori 2 - Streaming
#include "limitadjustment.h"

static volatile int* s_bufSize;   // satuan sektor 2048 byte
static volatile int* s_requested; // antrean model
static volatile int* s_vehDesired;
static int s_peakReq;

void StreamingInit() {
    s_bufSize    = (int*)GameSym("_ZN10CStreaming22ms_streamingBufferSizeE");
    s_requested  = (int*)GameSym("_ZN10CStreaming21ms_numModelsRequestedE");
    s_vehDesired = (int*)GameSym("_ZN10CStreaming24desiredNumVehiclesLoadedE");
}
void StreamingSecond() {
    if (s_requested && *s_requested > s_peakReq) s_peakReq = *s_requested;
}
void StreamingTable() {
    Log("[2] STREAMING: buffer %d KB per kanal | antrean model %d (puncak %d) | target jenis kendaraan dimuat %d",
        s_bufSize ? *s_bufSize * 2 : -1, s_requested ? *s_requested : -1, s_peakReq,
        s_vehDesired ? *s_vehDesired : -1);
}
