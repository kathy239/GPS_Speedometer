/* calendar.c - calendar maths (days since 1970-01-01, proleptic Gregorian) (part of NmeaGps) */
#include "calendar.h"

int32_t days_from_civil(int y, int m, int d)
{
	y -= (m <= 2);
	int era = y / 400;
	int yoe = y - era * 400;
	int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return (int32_t)era * 146097 + doe - 719468;
}

void civil_from_days(int32_t z, int *y, int *m, int *d)
{
	z += 719468;
	int era = z / 146097;
	int doe = z - era * 146097;
	int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	int mp = (5 * doy + 2) / 153;
	*d = doy - (153 * mp + 2) / 5 + 1;
	*m = mp < 10 ? mp + 3 : mp - 9;
	*y = yoe + era * 400 + (*m <= 2);
}

void time_of_day(uint32_t epoch, uint8_t *hh, uint8_t *mm, uint8_t *ss)
{
	uint32_t sod = epoch % 86400u;
	*hh = (uint8_t)(sod / 3600u); *mm = (uint8_t)(sod / 60u % 60u); *ss = (uint8_t)(sod % 60u);
}
