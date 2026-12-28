// The calendar's page as a picture: the month as the phone's own calendar draws it, with coloured dots for
// appointments, and one window over the dimmed month (a day, a form, a text being written). Drawn on the worker
// thread from the scene alone.
#pragma once

#include "core/canvas.h"
#include "core/date.h"
#include "core/keyboard.h"
#include "core/text.h"

#include <array>
#include <string>
#include <utility>
#include <vector>

namespace Cal
{
	using Prompts = std::vector<std::pair<std::string, std::string>>;  // key help: (key, label)

	Rgb ColorOf(int a_color);

	// what the mouse can point at (Image::targets)
	enum Target
	{
		kTargetDate = 100,      // + day of the month
		kTargetItem = 1000,     // + appointment of the day
		kTargetIcon = 200,      // + Icon
		kTargetRow = 300,       // + row of the form
		kTargetLess = 400,      // + row: its arrows
		kTargetMore = 500,
		kTargetButton = 600,    // + button of the form
		kTargetKey = 5000,      // + row * 100 + column of the keyboard on the screen
	};

	struct MonthScene
	{
		std::string                      title, clock, date;  // "Kalender", "14:30", "12. Mai 2330  Montag"
		int                              year = 2330, m0 = 0, cursor = 1;
		int                              today = 0;  // day of this month, 0 = another month
		std::string                      month;
		std::array<std::string, 7>       weekdays;
		std::array<std::vector<int>, 32> marks;  // colours of the appointments of each day (1..31)
	};

	enum class Icon { kAdd, kEdit, kDelete };

	struct DayScene
	{
		struct Item
		{
			int         color = 0;
			std::string title, time, sub, text;
		};
		std::string       heading, count, empty;
		std::vector<Item> items;
		int               sel = 0;
		bool              buttons = true;
		int               button = 0;  // Icon; only kAdd can be pressed without items
	};

	struct FormRow
	{
		std::string label, value, hint;
		int         color = -1;                 // a colour dot instead of the value
		std::size_t partAt = 0, partLen = 0;    // the part Left / Right change, underlined
		bool        typing = false, tall = false;
		bool        arrows = true;  // the hint is a pair of arrows
		std::size_t cursor = 0;
	};

	struct FormScene
	{
		std::string              heading, note;
		bool                     warn = false;  // the note is a warning
		std::vector<FormRow>     rows;
		int                      sel = 0;  // a row; rows.size(): the buttons
		std::vector<std::string> buttons;
		int                      button = 0;
	};

	struct WriteScene
	{
		std::string heading, note, text;
		bool        warn = false;
		std::size_t cursor = 0;
		bool        osk = false;
		Keyboard    keyboard;
		std::string space, done;
	};

	struct Scene
	{
		enum Window { kNone, kDay, kForm, kWrite };
		MonthScene month;
		Window     window = kNone;
		DayScene   day;
		FormScene  form;
		WriteScene write;
		Prompts    prompts;
	};

	// the write window's text size and width (moving the cursor needs the same wrapping as the picture)
	struct WriteMetrics
	{
		float px = 17;
		int   textW = 470;
	};
	WriteMetrics WriteLayout(int a_w, int a_h);

	Image Draw(const Scene& a_s, int a_w, int a_h);
}
