#pragma once
#include <compare>
#include <ostream>
#include <string>

class DateTime {
public:
    DateTime();
    DateTime(int day, int month, int year, int hour = 0, int minute = 0, int second = 0);
    std::string toString() const;
    bool operator==(const DateTime&) const = default;
    std::strong_ordering operator<=>(const DateTime& other) const;

    friend std::ostream& operator<<(std::ostream& os, const DateTime& dt) {
        os << dt.toString();
        return os;
    }

private:
    int _day;
    int _month;
    int _year;
    int _hour;
    int _minute;
    int _second;
    bool isLeapYear(int year) const;
    int getDaysInMonth(int month, int year) const;
};