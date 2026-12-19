#ifndef GUARD_TIME_CAPSULE_TC_LOG_H
#define GUARD_TIME_CAPSULE_TC_LOG_H

#include "global.h"
#include "config/time_capsule.h"

extern u32 gTcLogFrame;

#if TIME_CAPSULE_DEBUG_LOG
#include "gba/isagbprint.h"

// ERROR is used so the trace is captured even when mGBA's log filter hides
// info/debug messages.  Every line includes the frame counter so durations can
// be measured and aligned with the crystal/GBA protocol sequence.  Keep each
// call below MGBA_REG_DEBUG_MAX (256 bytes).
#define TC_LOGI(fmt, ...) DebugPrintfLevel(MGBA_LOG_ERROR, "TC f=%lu " fmt, gTcLogFrame, ##__VA_ARGS__)
#else
#define TC_LOGI(fmt, ...) ((void)0)
#endif

#endif // GUARD_TIME_CAPSULE_TC_LOG_H
