#include "dateTime.h"
#include "exceptions/exception.h"
#include <format>
#include <tuple>

DateTime::DateTime() : _day(1), _month(1), _year(2026), _hour(0), _minute(0), _second(0) {}

DateTime::DateTime(int day, int month, int year, int hour, int minute, int second) {
    if (year < 1900 || year > 2100 || month < 1 || month > 12 || hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59)
        throw InvalidDataException("неверная дата/время");
    int maxDays = getDaysInMonth(month, year);
    if (day < 1 || day > maxDays) throw InvalidDataException("неверный день");
    _day = day; _month = month; _year = year; _hour = hour; _minute = minute; _second = second;
}

bool DateTime::isLeapYear(int year) const { return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0); }
int DateTime::getDaysInMonth(int month, int year) const {
    if (month == 2) return isLeapYear(year) ? 29 : 28;
    if (month == 4 || month == 6 || month == 9 || month == 11) return 30;
    return 31;
}

std::string DateTime::toString() const {
    return std::format("{:02d}.{:02d}.{:02d} {:02d}:{:02d}:{:02d}",
                       _day, _month, _year, _hour, _minute, _second);
}

std::strong_ordering DateTime::operator<=>(const DateTime& other) const {
    return std::tie(_year, _month, _day, _hour, _minute, _second)
       <=> std::tie(other._year, other._month, other._day, other._hour, other._minute, other._second);
}

std::ostream& operator<<(std::ostream& os, const DateTime& dt) { os << dt.toString(); return os; }