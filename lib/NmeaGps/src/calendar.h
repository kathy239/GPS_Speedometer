/* calendar.h - calendar maths (days since 1970-01-01, proleptic Gregorian), integer only */
#ifndef CALENDAR_H
#define CALENDAR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int32_t days_from_civil(int y, int m, int d);
void    civil_from_days(int32_t z, int *y, int *m, int *d);
void    time_of_day(uint32_t epoch, uint8_t *hh, uint8_t *mm, uint8_t *ss);   /* epoch seconds -> hh:mm:ss */

#ifdef __cplusplus
}
#endif

#endif /* CALENDAR_H */
