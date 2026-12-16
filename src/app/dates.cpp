#include "app/dates.h"

// Howard Hinnant's civil calendar algorithms
int32_t days_from_civil(int y, int m, int d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t)doe - 719468;
}

void civil_from_days(int32_t z, int &y, int &m, int &d) {
  z += 719468;
  const int era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = (int)(doy - (153 * mp + 2) / 5 + 1);
  m = (int)(mp < 10 ? mp + 3 : mp - 9);
  y = (int)yoe + era * 400 + (m <= 2);
}

DateTime split_time(int64_t epoch) {
  DateTime t;
  int64_t days = epoch / 86400;
  int64_t secs = epoch % 86400;
  if (secs < 0) { secs += 86400; days--; }
  t.days = (int32_t)days;
  civil_from_days(t.days, t.year, t.month, t.day);
  t.hour = (int)(secs / 3600);
  t.minute = (int)(secs / 60 % 60);
  t.second = (int)(secs % 60);
  t.weekday = weekday_of(t.days);
  return t;
}

int days_in_month(int y, int m) {
  static const uint8_t dim[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
  return dim[(m - 1) % 12];
}

static const char *const WD[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
static const char *const WL[7] = {"M", "T", "W", "T", "F", "S", "S"};
static const char *const MS[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char *const ML[12] = {"January", "February", "March", "April", "May", "June",
                                   "July", "August", "September", "October", "November", "December"};

const char *weekday_short(int wd) { return WD[(wd % 7 + 7) % 7]; }
const char *weekday_letter(int wd) { return WL[(wd % 7 + 7) % 7]; }
const char *month_short(int m) { return MS[(m - 1 + 12) % 12]; }
const char *month_long(int m) { return ML[(m - 1 + 12) % 12]; }
