#include "core/date.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>

namespace Cal
{
	namespace
	{
		constexpr int kReminderMinutes[kReminders] = { -1, 0, 15, 30, 60, 180, 720, 1440 };
	}

	int DaysIn(int y, int m0)
	{
		static constexpr int k[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
		m0 = ((m0 % 12) + 12) % 12;
		return m0 == 1 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : k[m0];
	}

	// days from civil / civil from days (the usual era arithmetic)
	int64_t DayNumber(const Date& a)
	{
		const int     m = a.m0 + 1;
		const int64_t y = int64_t(a.y) - (m <= 2 ? 1 : 0);
		const int64_t era = (y >= 0 ? y : y - 399) / 400;
		const int64_t yoe = y - era * 400;
		const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + a.d - 1;
		const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
		return era * 146097 + doe - 719468;
	}

	Date FromDayNumber(int64_t z)
	{
		z += 719468;
		const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
		const int64_t doe = z - era * 146097;
		const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
		const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
		const int64_t mp = (5 * doy + 2) / 153;
		const int     m = int(mp < 10 ? mp + 3 : mp - 9);
		return { int(yoe + era * 400 + (m <= 2 ? 1 : 0)), m - 1, int(doy - (153 * mp + 2) / 5 + 1) };
	}

	int  Weekday(const Date& a) { return int(((DayNumber(a) + 4) % 7 + 7) % 7); }
	Date AddDays(const Date& a, int n) { return FromDayNumber(DayNumber(a) + n); }

	Date AddMonths(const Date& a, int n)
	{
		const int t = a.y * 12 + a.m0 + n;
		Date      r{ t / 12, t % 12, 1 };
		r.d = std::min(a.d, DaysIn(r.y, r.m0));
		return r;
	}

	int64_t Minutes(const Date& a, int m) { return DayNumber(a) * 1440 + m; }

	std::string MonthName(int m0, bool de)
	{
		static const char* const kDe[12] = { "Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober", "November", "Dezember" };
		static const char* const kEn[12] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
		m0 = ((m0 % 12) + 12) % 12;
		return de ? kDe[m0] : kEn[m0];
	}

	std::string WeekdayShort(int wd, bool de)
	{
		static const char* const kDe[7] = { "So", "Mo", "Di", "Mi", "Do", "Fr", "Sa" };
		static const char* const kEn[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
		return (de ? kDe : kEn)[((wd % 7) + 7) % 7];
	}

	std::string WeekdayLong(int wd, bool de)
	{
		static const char* const kDe[7] = { "Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag" };
		static const char* const kEn[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
		return (de ? kDe : kEn)[((wd % 7) + 7) % 7];
	}

	std::string LongDate(const Date& a, bool de)
	{
		return de ? std::to_string(a.d) + ". " + MonthName(a.m0, true) + " " + std::to_string(a.y)
		          : MonthName(a.m0, false) + " " + std::to_string(a.d) + ", " + std::to_string(a.y);
	}

	std::string Clock(int m)
	{
		char buf[24];
		std::snprintf(buf, sizeof(buf), "%02d:%02d", m / 60 % 24, m % 60);
		return buf;
	}

	int ReminderMinutes(int c) { return kReminderMinutes[std::clamp(c, 0, kReminders - 1)]; }

	std::string ReminderName(int c, bool de)
	{
		static const char* const kDe[kReminders] = { "Keine", "Zum Beginn", "15 Minuten vorher", "30 Minuten vorher", "1 Stunde vorher", "3 Stunden vorher",
			"12 Stunden vorher", "1 Tag vorher" };
		static const char* const kEn[kReminders] = { "None", "At the start", "15 minutes before", "30 minutes before", "1 hour before", "3 hours before",
			"12 hours before", "1 day before" };
		return (de ? kDe : kEn)[std::clamp(c, 0, kReminders - 1)];
	}

	int64_t Appointment::RemindAt() const
	{
		const int before = ReminderMinutes(remind);
		if (before < 0) return -1;
		const int64_t at = Start() - before;
		return at > saved ? at : Start();
	}

	std::string Appointment::Save() const
	{
		nlohmann::json j = { { "id", id }, { "title", title }, { "place", place }, { "text", text }, { "date", { date.y, date.m0, date.d } },
			{ "start", start }, { "end", end }, { "remind", ReminderMinutes(remind) }, { "color", color }, { "saved", saved } };
		return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
	}

	bool Appointment::Load(const std::string& a)
	{
		const auto j = nlohmann::json::parse(a, nullptr, false);
		if (!j.is_object()) return false;
		try {
			id = j.value("id", int64_t(0));
			title = j.value("title", std::string());
			place = j.value("place", std::string());
			text = j.value("text", std::string());
			const auto it = j.find("date");
			if (it == j.end() || !it->is_array() || it->size() != 3) return false;
			date = { (*it)[0].get<int>(), (*it)[1].get<int>(), (*it)[2].get<int>() };
			if (date.y < 1 || date.m0 < 0 || date.m0 > 11 || date.d < 1 || date.d > DaysIn(date.y, date.m0)) return false;
			start = std::clamp(j.value("start", 540), 0, 1439);
			end = j.value("end", -1);
			if (end <= start || end > 1439) end = -1;
			const int before = j.value("remind", -1);
			remind = 0;
			for (int i = 0; i < kReminders; ++i)
				if (kReminderMinutes[i] == before) remind = i;
			color = std::clamp(j.value("color", 0), 0, kColors - 1);
			saved = j.value("saved", int64_t(0));
		} catch (...) {
			return false;
		}
		return id > 0;
	}

	std::string TimeSpan(const Appointment& a) { return a.end > a.start ? Clock(a.start) + " \xE2\x80\x93 " + Clock(a.end) : Clock(a.start); }
}
