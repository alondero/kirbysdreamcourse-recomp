#ifndef KDC_DAILY_HOST_H
#define KDC_DAILY_HOST_H

#include <stdint.h>

/* The screen of the daily challenge, and what happens around its hole. docs/daily-challenge.md. */
void KdcDailyInitialize(void);
void KdcDailyFrame(const uint8_t *ram);
/* Each frame of the window: back to the screen after the hole. */
void KdcDailyReturn(void);
void KdcDailyOpen(void);
const char *KdcDailyWhyNot(void);

#endif
