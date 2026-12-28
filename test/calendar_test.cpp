// CalendarTest: dates, appointments, reminders, the tile list and every view, driven through a simulated phone.
//   CalendarTest <scratch folder> [font file]
#include "core/app.h"
#include "core/tile.h"
#include "core/util.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <string>

using namespace Cal;

namespace
{
	int g_failed = 0, g_checks = 0;

#define CHECK(cond)                                                       \
	do {                                                                  \
		++g_checks;                                                       \
		if (!(cond)) {                                                    \
			++g_failed;                                                   \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		}                                                                 \
	} while (0)

	std::filesystem::path g_scratch;

	struct FakeHost : Host
	{
		std::string                        page, dialogTag;
		std::vector<std::string>           messages, hud;
		std::map<std::string, std::string> store[2];
		std::map<std::string, std::string> query = { { "name", "Kris" }, { "planet", "Jemison" }, { "place", "The Lodge" } };
		bool                               character = true;
		Date                               date{ 2330, 4, 12 };
		int                                minute = 14 * 60 + 30;
		std::map<std::string, uint32_t>    timers;
		std::deque<Typed>                  typed;
		uint32_t                           pad = 0;
		int                                badge = 0;
		bool                               capture = false;
		int                                w = 636, h = 566;
		Image                              screen;

		void SetPage(const std::string& a_json) override { page = a_json; }
		void SetImage(const std::string&, const Image* a_image) override { screen = *a_image; }
		bool StoreGet(int s, const std::string& k, std::string& v) override
		{
			if (s == kCharacter && !character) return false;
			const auto it = store[s].find(k);
			if (it == store[s].end()) return false;
			v = it->second;
			return true;
		}
		bool StoreSet(int s, const std::string& k, const std::string* v) override
		{
			if (s == kCharacter && !character) return false;
			if (v) store[s][k] = *v;
			else store[s].erase(k);
			return true;
		}
		bool Query(const std::string& k, std::string& v) override
		{
			const auto it = query.find(k);
			if (it == query.end()) return false;
			v = it->second;
			return true;
		}
		bool GameNow(Date& d, int& m) override
		{
			d = date, m = minute;
			return character;
		}
		void SetTimer(const std::string& t, uint32_t ms, bool) override { timers[t] = ms; }
		void Notify(const std::string& a, const std::string& b) override { messages.push_back(a + "|" + b); }
		void Hud(const std::string& a) override { hud.push_back(a); }
		void SetBadge(int n) override { badge = n; }
		void Dialog(const std::string& tag, const std::string&, const std::string&, const std::string&, const std::string&) override { dialogTag = tag; }
		void Sound(const std::string&) override {}
		bool PreferGerman() override { return true; }
		void Post(Job j) override
		{
			if (auto then = j()) then();
		}
		void Log(const std::string&) override {}
		void PressBack() override { ++backs; }
		int  backs = 0;
		void CanvasSize(int& a_w, int& a_h) override { a_w = w, a_h = h; }
		bool Capture(bool on) override
		{
			capture = on;
			return true;
		}
		std::vector<Typed> TakeTyped() override
		{
			std::vector<Typed> out(typed.begin(), typed.end());
			typed.clear();
			return out;
		}
		uint32_t PadButtons() override { return pad; }

		void Type(const std::string& a_utf8)
		{
			for (std::size_t i = 0; i < a_utf8.size();) {
				const std::size_t n = NextCp(a_utf8, i);
				Typed             t;
				t.text = a_utf8.substr(i, n - i);
				typed.push_back(t);
				i = n;
			}
		}
		void Special(Typed::Kind k, bool ctrl = false)
		{
			Typed t;
			t.kind = k;
			t.ctrl = ctrl;
			typed.push_back(t);
		}
	};

	int  Key(App& a, int k, int n = 1)
	{
		int r = 0;
		for (int i = 0; i < n; ++i) r = a.OnEvent({ kKeyEvent, "", k, 0, "" });
		return r;
	}
	void Tick(App& a) { a.OnEvent({ kTimer, "tick", 0, 0, "" }); }
	void Second(App& a) { a.OnEvent({ kTimer, "clock", 0, 0, "" }); }

	void Save(const FakeHost& h, const char* a_name)
	{
		stbi_write_png(Utf8(g_scratch / a_name).c_str(), h.screen.w, h.screen.h, 4, h.screen.rgba.data(), h.screen.w * 4);
	}

	void TestDates()
	{
		CHECK(Weekday({ 2026, 11, 26 }) == 6);  // a Saturday
		CHECK(Weekday({ 2330, 4, 14 }) == 3);
		CHECK(DaysIn(2332, 1) == 29 && DaysIn(2300, 1) == 28);
		for (int64_t n = DayNumber({ 2329, 11, 20 }); n < DayNumber({ 2333, 0, 10 }); ++n) CHECK(DayNumber(FromDayNumber(n)) == n);
		CHECK((AddDays({ 2330, 11, 31 }, 1) == Date{ 2331, 0, 1 }));
		CHECK((AddMonths({ 2330, 0, 31 }, 1) == Date{ 2330, 1, 28 }));
		CHECK((AddMonths({ 2330, 0, 5 }, -1) == Date{ 2329, 11, 5 }));

		Appointment a, b;
		a.id = 3, a.title = "Grüße \"x\"", a.text = "eins\nzwei", a.date = { 2330, 4, 14 }, a.end = 600, a.color = 5, a.remind = 7;
		CHECK(b.Load(a.Save()));
		CHECK(b.title == a.title && b.text == a.text && b.date == a.date && b.end == 600 && b.color == 5 && b.remind == 7);
		CHECK(!b.Load("{}") && !b.Load("x") && !b.Load("{\"id\":1,\"date\":[2330,1,31]}"));
		CHECK(a.RemindAt() == a.Start() - 1440);
		a.saved = a.Start() - 100;  // saved when a day before had passed
		CHECK(a.RemindAt() == a.Start());
	}

	// a list of apps as the phone keeps it, in a block of other data
	void TestTile()
	{
		struct FakeApp
		{
			void*       vtable;
			const char* id;
		};
		const char* ids[] = { "messages", "quests", "profile", "map", "calendar", "camera", "gallery", "music", "charge", "other.app", kAppId, "late.app" };
		std::vector<FakeApp>        apps;
		std::vector<std::uintptr_t> list;
		for (auto* id : ids) apps.push_back({ nullptr, id });
		for (auto& a : apps) list.push_back(reinterpret_cast<std::uintptr_t>(&a));
		const auto begin = reinterpret_cast<std::uintptr_t>(list.data()), end = begin + list.size() * sizeof(void*);
		// only addresses of the list, the apps and their ids can be read
		const Memory mem{ [&](const void* from, void* to, std::size_t n) {
			const auto p = reinterpret_cast<std::uintptr_t>(from);
			bool       ok = p >= begin && p + n <= end;
			ok = ok || (p >= reinterpret_cast<std::uintptr_t>(apps.data()) && p + n <= reinterpret_cast<std::uintptr_t>(apps.data() + apps.size()));
			for (auto* id : ids) ok = ok || (p >= reinterpret_cast<std::uintptr_t>(id) && p + n <= reinterpret_cast<std::uintptr_t>(id) + std::strlen(id) + 1);
			if (ok) std::memcpy(to, from, n);
			return ok;
		} };
		std::vector<std::uintptr_t> data = { 0, 77, 0x123456789, begin, end, end, 0, begin, begin, 5 };
		TileList                    t;
		CHECK(FindTiles(mem, data.data(), data.size(), "calendar", "not.there", t) == 0);
		CHECK(FindTiles(mem, data.data(), data.size(), "calendar", kAppId, t) == 1);
		CHECK(t.oldAt == 4 && t.newAt == 10 && t.count == 12);
		ReplaceTile(t);
		CHECK(data[4] == end - sizeof(void*) && data[3] == begin && data[5] == end);
		CHECK(list[4] == reinterpret_cast<std::uintptr_t>(&apps[10]) && list[9] == reinterpret_cast<std::uintptr_t>(&apps[9]));
		CHECK(list[10] == reinterpret_cast<std::uintptr_t>(&apps[11]));
		CHECK(FindTiles(mem, data.data(), data.size(), "calendar", kAppId, t) == 0);  // done once
	}

	void TestApp()
	{
		FakeHost h;
		App      a(h);
		a.Start();
		CHECK(h.timers["clock"] == 1000);
		a.OnEvent({ kPhone, "", 0, 1, "" });
		a.OnEvent({ kOpen, "", 0, 0, "" });
		CHECK(a.CurrentView() == App::View::kMonth && a.Cursor() == h.date);
		CHECK(h.page.find("mem:screen") != std::string::npos);

		// two days on, an empty day, a new appointment
		Key(a, kRight, 2);
		Key(a, kEnter);
		CHECK(a.CurrentView() == App::View::kDay && a.DayButton() == 0);
		Key(a, kRight);
		CHECK(a.DayButton() == 0);  // nothing to edit or delete
		Save(h, "day_empty.png");
		Key(a, kEnter);
		CHECK(a.CurrentView() == App::View::kForm && a.Typing() && h.capture);
		h.Type("Treffen mit Walter");
		Tick(a);
		Save(h, "form_typing.png");
		h.Special(Typed::kEnter);
		Tick(a);
		CHECK(!a.Typing() && !h.capture && a.FormRowSelected() == App::kDate);
		Key(a, kDown);
		CHECK(a.Editing().start == 540 && a.Editing().end == 600);
		Key(a, kRight);
		CHECK(a.Editing().start == 600 && a.Editing().end == 660);  // the end moves along
		Key(a, kLeft);
		Key(a, kEnter);  // minutes
		Key(a, kRight, 3);
		CHECK(a.Editing().start == 555 && a.Editing().end == 615);
		Key(a, kLeft, 3);
		Key(a, kDown);
		Key(a, kLeft);
		CHECK(a.Editing().end == -1);  // back at the start: open
		Key(a, kRight);
		CHECK(a.Editing().end == 600);
		Key(a, kDown);
		Save(h, "form_place.png");
		Key(a, kRight);
		Key(a, kLeft);
		Key(a, kRight);  // the current place, taken back, taken again
		Key(a, kDown, 3);
		CHECK(a.FormRowSelected() == App::kNotes);
		Key(a, kEnter);
		h.Type("Unterlagen zum neuen Schiffsentwurf mitbringen. Vorher in der Lobby melden und nach dem Stand der Lieferung fragen.");
		h.Special(Typed::kEnter);
		h.Type("Danach Mittagessen.");
		Tick(a);
		Save(h, "write_notes.png");
		h.Special(Typed::kEscape);
		Tick(a);
		Save(h, "form.png");
		Key(a, kDown);
		Key(a, kEnter);
		CHECK(a.CurrentView() == App::View::kDay && a.Appointments().size() == 1);
		CHECK(a.Appointments()[0].place == "The Lodge, Jemison" && a.Appointments()[0].title == "Treffen mit Walter");
		CHECK(h.store[kCharacter]["index"] == "1");

		// more on the same day and others
		auto add = [&](Date d, int start, int color, const char* title, const char* place, int remind) {
			Appointment x;
			x.id = int64_t(a.Appointments().size()) + 1;
			x.date = d, x.start = start, x.color = color, x.title = title, x.place = place, x.remind = remind;
			h.store[kCharacter]["a" + std::to_string(x.id)] = x.Save();
			h.store[kCharacter]["index"] += "," + std::to_string(x.id);
			Second(a);
		};
		add({ 2330, 4, 14 }, 810, 1, "Fracht abliefern", "Akila City", 0);
		add({ 2330, 4, 14 }, 1200, 2, "Abendessen", "The Lodge", 3);
		add({ 2330, 4, 3 }, 600, 0, "A", "", 0);
		add({ 2330, 4, 9 }, 600, 1, "B", "", 0);
		add({ 2330, 4, 12 }, 1000, 4, "Wartung", "", 0);
		add({ 2330, 4, 17 }, 600, 3, "C", "", 0);
		add({ 2330, 4, 22 }, 600, 0, "D", "", 0);
		add({ 2330, 4, 22 }, 700, 5, "E", "", 0);
		CHECK(a.Appointments().size() == 9);
		Key(a, kBack);
		Save(h, "month.png");
		Key(a, kEnter);
		CHECK(a.DaySelection() == 0 && a.DayButton() == 1);
		Save(h, "day.png");
		Key(a, kRight);
		Save(h, "day_delete.png");

		// other screens
		for (auto [w, hh, name] : { std::tuple{ 1332, 737, "wide" }, std::tuple{ 756, 1240, "upright" }, std::tuple{ 1332, 990, "square" } }) {
			h.w = w, h.h = hh;
			Key(a, kUp);
			Save(h, (std::string("day_") + name + ".png").c_str());
		}
		h.w = 64, h.h = 64;
		Key(a, kUp);
		h.w = 636, h.h = 566;

		// a day with more than fits
		for (int i = 0; i < 9; ++i) add({ 2330, 4, 14 }, 1210 + i, i % 6, "Weiterer Termin mit einem sehr langen Titel, der nicht in die Zeile passt", "", 1);
		Key(a, kDown, 8);
		Save(h, "day_many.png");

		// delete the selected one
		const auto n = a.Appointments().size();
		Key(a, kEnter);
		CHECK(h.dialogTag == "delete" && a.Appointments().size() == n);
		a.OnEvent({ kDialog, "delete", 0, 1, "" });
		CHECK(a.Appointments().size() == n);
		a.OnEvent({ kDialog, "delete", 0, 0, "" });
		CHECK(a.Appointments().size() == n - 1);

		// edit: unsaved changes are asked about
		Key(a, kUp, 20);
		CHECK(a.DaySelection() == 0);
		CHECK(a.DayButton() == 1);
		Key(a, kEnter);
		CHECK(!a.Typing() && a.Editing().title == "Treffen mit Walter");
		h.dialogTag.clear();
		Key(a, kBack);
		CHECK(h.dialogTag.empty() && a.CurrentView() == App::View::kDay);
		Key(a, kEnter);
		Key(a, kDown);
		Key(a, kRight);
		Key(a, kBack);
		CHECK(h.dialogTag == "leave" && a.CurrentView() == App::View::kForm);
		a.OnEvent({ kDialog, "leave", 0, -1, "" });
		CHECK(a.CurrentView() == App::View::kForm);
		// put away and taken out again: the form is still there
		a.OnEvent({ kClose, "", 0, 0, "" });
		a.OnEvent({ kOpen, "", 0, 0, "" });
		CHECK(a.CurrentView() == App::View::kForm && a.Editing().date.d == 15);
		a.OnEvent({ kDialog, "leave", 0, 1, "" });
		CHECK((a.Cursor() == Date{ 2330, 4, 14 }));

		// the controller's keyboard
		Key(a, kLeft);
		h.pad = kPadA;
		Key(a, kEnter);
		CHECK(a.OnScreenKeyboard());
		h.pad = 0;
		Key(a, kEnter);
		Save(h, "write_osk.png");
		Key(a, kBack);
		CHECK(!a.Typing() && a.CurrentView() == App::View::kForm);
		a.OnEvent({ kDialog, "leave", 0, 1, "" });

		// months: across the year, six weeks
		Key(a, kBack);
		CHECK(a.CurrentView() == App::View::kMonth);
		CHECK(Key(a, kBack) == 0);  // leaves the app
		Key(a, kDown, 11);          // to August 2330 (a Friday the 1st, six weeks)
		CHECK(a.Cursor().m0 == 6);
		Key(a, kDown, 3);
		CHECK((a.Cursor() == Date{ 2330, 7, 20 }));
		Save(h, "month_other.png");
		a.OnEvent({ kClose, "", 0, 0, "" });
		a.OnEvent({ kOpen, "settings", 0, 0, "" });
		Save(h, "settings.png");
		Key(a, kDown, 3);
		Key(a, kRight);
		CHECK(!a.CurrentSettings().hud && h.store[kGlobal]["settings"].find("\"hud\":false") != std::string::npos);
		Key(a, kRight);
		a.OnEvent({ kClose, "", 0, 0, "" });
		h.character = false;
		a.OnEvent({ kOpen, "", 0, 0, "" });
		CHECK(a.CurrentView() == App::View::kNoCharacter && Key(a, kEnter) == 0);
		Save(h, "no_character.png");
	}

	void TestReminders()
	{
		FakeHost h;
		App      a(h);
		a.Start();
		auto put = [&](int id, Date d, int start, int remind, int64_t saved = 0) {
			Appointment x;
			x.id = id, x.date = d, x.start = start, x.remind = remind, x.title = "T" + std::to_string(id), x.place = "Neon", x.saved = saved;
			h.store[kCharacter]["a" + std::to_string(id)] = x.Save();
			auto& index = h.store[kCharacter]["index"];
			index += (index.empty() ? "" : ",") + std::to_string(id);
		};
		put(1, { 2330, 4, 12 }, 15 * 60, 3);       // 30 minutes before: 14:30, already now
		put(2, { 2330, 4, 12 }, 15 * 60 + 5, 3);   // 14:35
		put(3, { 2330, 4, 13 }, 9 * 60, 1);        // at the start, tomorrow
		put(4, { 2330, 4, 13 }, 10 * 60, 0);       // none
		put(5, { 2330, 4, 13 }, 14 * 60 + 40, 7);  // a day before: 14:40
		Second(a);
		CHECK(h.messages.empty());  // nothing from before
		h.minute += 5;
		Second(a);
		CHECK(h.messages.size() == 1 && h.messages[0] == "Erinnerung: T2|Heute, 15:05 · Neon");
		CHECK(h.hud.size() == 1 && h.badge == 1);
		Second(a);
		CHECK(h.messages.size() == 1);  // once
		// waiting until the next morning
		h.date.d = 13, h.minute = 11 * 60;
		Second(a);
		CHECK(h.messages.size() == 3);
		CHECK(h.messages[1] == "Erinnerung: T3|Begann heute um 09:00 · Neon");
		CHECK(h.messages[2] == "Erinnerung: T5|Heute, 14:40 · Neon");
		// phone in hand: no HUD line; opening the calendar clears the badge
		a.OnEvent({ kPhone, "", 0, 1, "" });
		CHECK(h.badge == 3);
		a.OnEvent({ kOpen, "", 0, 0, "" });
		CHECK(h.badge == 0);
		// an older moment is loaded: silent then, reminded again when the time comes
		a.OnGameLoad();
		h.date.d = 12, h.minute = 14 * 60 + 30;
		Second(a);
		a.OnGameLoaded();
		Second(a);
		CHECK(h.messages.size() == 3);
		h.minute = 14 * 60 + 36;
		Second(a);
		CHECK(h.messages.size() == 4 && h.hud.size() == 3);
		// another character starts elsewhere in time
		h.store[kCharacter].clear();
		h.query["name"] = "Ada";
		put(1, { 2330, 4, 12 }, 16 * 60, 1);
		h.minute = 17 * 60;
		Second(a);
		CHECK(h.messages.size() == 4);
	}

	// the phone's cursor over a target, and a click there; false: it is not on the page
	bool Point(App& a, int a_target, bool a_click)
	{
		Event e;
		if (!a.Targets().Middle(a_target, e.x, e.y)) return false;
		e.type = kPointer;
		a.OnEvent(e);
		if (!a_click) return true;
		if (!a.Targets().Middle(a_target, e.x, e.y)) return false;
		e.type = kKeyEvent;
		e.key = kEnter;
		e.mouse = e.click = true;
		a.OnEvent(e);
		return true;
	}

	void TestMouse()
	{
		using PM = PhoneMouse::Targets;
		FakeHost h;
		App      a(h);
		a.Start();
		a.OnEvent({ kOpen, "", 0, 0, "" });
		a.OnEvent({ kMouse, "", 0, 1, "" });
		CHECK(Point(a, kTargetDate + 20, false) && a.Cursor().d == 20 && a.CurrentView() == App::View::kMonth);
		Save(h, "mouse_1_month.png");
		CHECK(Point(a, kTargetDate + 21, true) && a.Cursor().d == 21 && a.CurrentView() == App::View::kDay);
		CHECK(!Point(a, kTargetDate + 3, true));  // the month under the window is out of reach
		CHECK(!Point(a, kTargetIcon + 1, true) && Point(a, kTargetIcon, true) && a.CurrentView() == App::View::kForm && a.Typing());
		h.Type("Treffen");
		Tick(a);
		CHECK(Point(a, kTargetRow + App::kStart, false) && a.Typing());  // passing over does not end the writing
		CHECK(Point(a, PM::kEnter, true) && !a.Typing() && a.FormRowSelected() == App::kDate);
		const int start = a.Editing().start;
		CHECK(Point(a, kTargetMore + App::kStart, true) && a.Editing().start == start + 60 && a.FormRowSelected() == App::kStart);
		CHECK(Point(a, kTargetRow + App::kStart, true) && Point(a, kTargetLess + App::kStart, true) && a.Editing().start == start + 55);
		CHECK(Point(a, kTargetRow + App::kPlace, false) && Point(a, kTargetMore + App::kPlace, true));
		CHECK(Point(a, kTargetRow + App::kNotes, true) && a.Typing());
		CHECK(Point(a, PM::kEscape, true) && !a.Typing());
		CHECK(Point(a, kTargetRow + App::kTitle, true) && a.Typing() && Point(a, kTargetMore + App::kColor, true) && !a.Typing() && a.Editing().color == 1);
		Save(h, "mouse_2_form.png");
		CHECK(Point(a, PM::kBack, true) && h.backs == 1 && a.CurrentView() == App::View::kForm);
		CHECK(Point(a, kTargetButton, true) && a.CurrentView() == App::View::kDay && a.Appointments().size() == 1);
		CHECK(a.Appointments()[0].title == "Treffen" && a.Appointments()[0].place == "The Lodge, Jemison");
		// a second one: a click selects, a click on the selected one edits it
		CHECK(Point(a, kTargetIcon, true) && Point(a, kTargetButton, true) && a.Appointments().size() == 2);
		const int sel = a.DaySelection(), other = 1 - sel;
		CHECK(Point(a, kTargetItem + other, false) && a.DaySelection() == sel);
		CHECK(Point(a, kTargetItem + other, true) && a.DaySelection() == other && a.CurrentView() == App::View::kDay);
		CHECK(Point(a, kTargetIcon + 2, true) && h.dialogTag == "delete");
		CHECK(Point(a, kTargetItem + other, true) && a.CurrentView() == App::View::kForm && !a.Typing());
		// the right button ends the writing, then leaves
		Event back{ kKeyEvent, "", kBack, 0, "" };
		back.mouse = true;
		CHECK(Point(a, kTargetRow, true) && a.Typing());
		a.OnEvent(back);
		CHECK(!a.Typing() && a.CurrentView() == App::View::kForm);
		// the keyboard on the screen
		h.pad = 1;
		CHECK(Point(a, kTargetRow, true) && a.OnScreenKeyboard());
		h.pad = 0;
		CHECK(Point(a, kTargetKey + 101, true) && Point(a, kTargetKey + 102, true));
		Save(h, "mouse_3_keys.png");
		a.OnEvent(back);
		CHECK(!a.Typing());
		a.OnEvent({ kOpen, "settings", 0, 0, "" });
		const auto osk = a.CurrentSettings().osk;
		CHECK(Point(a, kTargetMore + 1, true) && a.CurrentSettings().osk == osk + 1 && Point(a, kTargetLess + 1, true) && a.CurrentSettings().osk == osk);
	}
}

int main(int argc, char** argv)
{
	if (argc < 2) {
		std::printf("CalendarTest <scratch folder> [font file]\n");
		return 2;
	}
	g_scratch = std::filesystem::path(argv[1]);
	std::filesystem::create_directories(g_scratch);
	if (argc > 2) SetFontSearch({ argv[2] });
	TestDates();
	TestTile();
	TestApp();
	TestReminders();
	TestMouse();
	std::printf("%d checks, %d failed\n", g_checks, g_failed);
	return g_failed ? 1 : 0;
}
