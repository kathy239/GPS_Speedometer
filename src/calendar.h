/* calendar.h - calendar maths (days since 1970-01-01, proleptic Gregorian), integer only */
#ifndef CALENDAR_H
#define CALENDAR_H

#include <stdint.h>

int32_t days_from_civil(int y, int m, int d);
void    civil_from_days(int32_t z, int *y, int *m, int *d);

#endif /* CALENDAR_H */
