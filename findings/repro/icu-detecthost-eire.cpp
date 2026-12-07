#include <unicode/timezone.h>
#include <unicode/unistr.h>
#include <iostream>
int main() {
  icu::TimeZone* tz = icu::TimeZone::detectHostTimeZone();
  icu::UnicodeString id; tz->getID(id); std::string s; id.toUTF8String(s);
  UErrorCode st = U_ZERO_ERROR; int32_t raw, dst;
  tz->getOffset(1736942400000.0 /*2025-01-15T12:00Z*/, false, raw, dst, st);
  std::cout << "detectHostTimeZone id=" << s << " raw=" << raw/1000 << " dst=" << dst/1000 << "\n";
  icu::TimeZone* d = icu::TimeZone::createTimeZone("Eire");
  d->getOffset(1736942400000.0, false, raw, dst, st);
  std::cout << "createTimeZone(Eire) raw=" << raw/1000 << " dst=" << dst/1000 << "\n";
}
