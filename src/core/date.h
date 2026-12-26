// The game's calendar (years, months, days as the phone shows them) and one appointment.
#pragma once

#include <cstdint>
#include <string>

namespace Cal
{
	struct Date
	{
		int y = 0, m0 = 0, d = 0;  // month 0..11, day 1..31

		bool Valid() const { return y > 0; }
		bool operator==(const Date&) const = default;
	};

	int     DaysIn(int a_y, int a_m0);
	int     Weekday(const Date& a_d);  // 0 = Sunday
	int64_t DayNumber(const Date& a_d);  // days since 1970-01-01 (Gregorian)
	Date    FromDayNumber(int64_t a_n);
	Date    AddDays(const Date& a_d, int a_n);
	Date    AddMonths(const Date& a_d, int a_n);  // the day is cut to the month's length

	// a moment as minutes since 1970-01-01 00:00 on the game's calendar
	int64_t Minutes(const Date& a_d, int a_minuteOfDay);

	std::string MonthName(int a_m0, bool a_german);
	std::string WeekdayShort(int a_wd, bool a_german);
	std::string WeekdayLong(int a_wd, bool a_german);
	std::string LongDate(const Date& a_d, bool a_german);   // "14. Mai 2330" / "May 14, 2330"
	std::string Clock(int a_minuteOfDay);                   // "09:00"

	inline constexpr int kColors = 6;     // blue, orange, yellow, red, green, violet
	inline constexpr int kReminders = 8;  // choices: none, at the start, 15 and 30 minutes, 1, 3, 12 hours, a day before
	int         ReminderMinutes(int a_choice);  // -1 none
	std::string ReminderName(int a_choice, bool a_german);

	struct Appointment
	{
		int64_t     id = 0;
		std::string title, place, text;  // UTF-8; paragraphs in text are separated by '\n'
		Date        date;
		int         start = 9 * 60;  // minutes of the day
		int         end = -1;        // after start on the same day; -1 none
		int         remind = 4;      // a choice of ReminderMinutes
		int         color = 0;
		int64_t     saved = 0;  // when it was last saved, Minutes() of the game's calendar

		int64_t Start() const { return Minutes(date, start); }
		// when to remind, or -1. A time that had passed when it was saved falls back to the start.
		int64_t RemindAt() const;

		std::string Save() const;                 // JSON
		bool        Load(const std::string& a);  // false if it is not an appointment
	};

	std::string TimeSpan(const Appointment& a_a);  // "09:00 – 10:00" or "13:30"
}
