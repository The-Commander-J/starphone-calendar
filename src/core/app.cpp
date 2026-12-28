#include "core/app.h"

#include "core/util.h"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace Cal
{
	namespace
	{
		constexpr const char* kDot = "  \xC2\xB7  ";
		constexpr const char* kUpDown = "\xE2\x86\x91\xE2\x86\x93";
		constexpr const char* kLeftRight = "\xE2\x86\x90\xE2\x86\x92";
		constexpr const char* kAngles = "\xE2\x80\xB9  \xE2\x80\xBA";
		constexpr int         kSettingRows = 4;
	}

	// ---- settings ----

	std::string Settings::Save() const
	{
		return nlohmann::json{ { "language", language }, { "osk", osk }, { "remind", ReminderMinutes(remind) }, { "hud", hud } }.dump();
	}

	void Settings::Load(const std::string& a_text)
	{
		const auto j = nlohmann::json::parse(a_text, nullptr, false);
		if (!j.is_object()) return;
		try {
			language = std::clamp(j.value("language", 0), 0, 2);
			osk = std::clamp(j.value("osk", 0), 0, 2);
			hud = j.value("hud", true);
			const int before = j.value("remind", 60);
			for (int i = 0; i < kReminders; ++i)
				if (ReminderMinutes(i) == before) remind = i;
		} catch (...) {
		}
	}

	// ---- app ----

	App::App(Host& a_host) :
		m_host(a_host)
	{
		m_title.multiline = m_place.multiline = false;
		m_title.maxBytes = m_place.maxBytes = 200;
		m_notes.maxBytes = 8000;
	}

	bool App::German() const { return m_settings.language == 1 || (m_settings.language == 0 && m_host.PreferGerman()); }

	void App::Start()
	{
		std::string s;
		if (m_host.StoreGet(kGlobal, "settings", s)) m_settings.Load(s);
		m_host.SetTimer("clock", 1000, true);
	}

	// ---- appointments ----

	bool App::Load()
	{
		std::string index;
		if (!m_host.StoreGet(kCharacter, "index", index)) {
			// no character, or one without appointments yet: only a character's store can be written
			std::string v;
			if (!m_host.StoreGet(kCharacter, "created", v)) {
				v = "1";
				if (!m_host.StoreSet(kCharacter, "created", &v)) {
					m_all.clear();
					m_loaded = false;
					return false;
				}
			}
			index.clear();
		}
		std::string name;
		m_host.Query("name", name);
		if (m_loaded && index == m_index && name == m_charName) return true;
		if (m_loaded || name != m_charName) m_last = -1;  // someone else's calendar
		m_index = index;
		m_charName = name;
		m_all.clear();
		m_nextId = 1;
		for (const auto& id : Split(index, ',')) {
			if (id.empty()) continue;
			std::string json;
			Appointment a;
			if (m_host.StoreGet(kCharacter, "a" + id, json) && a.Load(json)) {
				m_nextId = std::max(m_nextId, a.id + 1);
				m_all.push_back(std::move(a));
			}
		}
		Sort();
		m_loaded = true;
		m_host.Log("calendar: " + std::to_string(m_all.size()) + " appointments");
		return true;
	}

	void App::Sort()
	{
		std::stable_sort(m_all.begin(), m_all.end(), [](const Appointment& a, const Appointment& b) {
			if (a.Start() != b.Start()) return a.Start() < b.Start();
			return a.id < b.id;
		});
	}

	void App::SaveIndex()
	{
		std::string index;
		for (const auto& a : m_all) index += (index.empty() ? "" : ",") + std::to_string(a.id);
		m_host.StoreSet(kCharacter, "index", &index);
		m_index = index;
	}

	bool App::Put(Appointment& a_a)
	{
		if (!Load()) return false;
		const bool isNew = a_a.id == 0;
		if (isNew) {
			if (int(m_all.size()) >= kMaxAppointments) return false;
			a_a.id = m_nextId;
		}
		const std::string json = a_a.Save();
		if (!m_host.StoreSet(kCharacter, "a" + std::to_string(a_a.id), &json)) {
			if (isNew) a_a.id = 0;
			return false;
		}
		m_nextId = std::max(m_nextId, a_a.id + 1);
		const auto it = std::find_if(m_all.begin(), m_all.end(), [&](const Appointment& a) { return a.id == a_a.id; });
		if (it != m_all.end()) *it = a_a;
		else m_all.push_back(a_a);
		Sort();
		SaveIndex();
		return true;
	}

	void App::Remove(int64_t a_id)
	{
		m_host.StoreSet(kCharacter, "a" + std::to_string(a_id), nullptr);
		std::erase_if(m_all, [&](const Appointment& a) { return a.id == a_id; });
		SaveIndex();
	}

	std::vector<int> App::OfDay(const Date& a_d) const
	{
		std::vector<int> v;
		for (int i = 0; i < int(m_all.size()); ++i)
			if (m_all[std::size_t(i)].date == a_d) v.push_back(i);
		return v;
	}

	// ---- time ----

	void App::CheckTime()
	{
		Date d;
		int  minute = 0;
		if (m_loading || !m_host.GameNow(d, minute) || !d.Valid() || !Load()) return;
		m_today = d;
		m_minute = minute;
		const int64_t now = Minutes(d, minute);
		if (m_last >= 0 && now > m_last) {
			// after waiting or sleeping everything in between is told at once
			for (const auto& a : m_all) {
				const int64_t at = a.RemindAt();
				if (at > m_last && at <= now) Remind(a, now, d);
			}
		}
		m_last = now;
		if (m_shown && now != m_drawnMinute && m_view != View::kNoCharacter && !m_typing) Show();
	}

	void App::Remind(const Appointment& a, int64_t a_now, const Date& a_today)
	{
		const int64_t days = DayNumber(a.date) - DayNumber(a_today);
		const bool    begun = a_now > a.Start();
		std::string   day;
		if (days == 0) day = T("heute", "today");
		else if (days == 1) day = T("morgen", "tomorrow");
		else if (days == -1) day = T("gestern", "yesterday");
		else day = German() ? "am " + std::to_string(a.date.d) + ". " + MonthName(a.date.m0, true) : "on " + MonthName(a.date.m0, false) + " " + std::to_string(a.date.d);
		std::string when = begun ? T("Begann ", "Began ") + day + T(" um ", " at ") + Clock(a.start) : day + ", " + TimeSpan(a);
		if (!begun && when[0] >= 'a' && when[0] <= 'z') when[0] = char(when[0] - 32);
		if (!a.place.empty()) when += " \xC2\xB7 " + a.place;
		m_host.Notify(T("Erinnerung: ", "Reminder: ") + a.title, when);
		if (!m_phoneOut && m_settings.hud) m_host.Hud(T("Termin: ", "Appointment: ") + Shorten(a.title, 60) + " \xE2\x80\x93 " + when);
		if (!m_shown) m_host.SetBadge(++m_badge);
	}

	void App::OnGameLoad()
	{
		if (m_typing) StopTyping();
		m_loading = true;
		m_loaded = false;
		m_last = -1;
	}

	void App::OnGameLoaded()
	{
		m_loading = false;
		m_last = -1;
	}

	// ---- events ----

	int App::OnEvent(const Event& ev)
	{
		switch (ev.type) {
		case kOpen: {
			m_shown = true;
			m_loading = false;  // the phone only opens in the world
			m_pageSet = false;
			if (m_badge) m_host.SetBadge(m_badge = 0);
			const std::string before = m_charName;
			Date              d;
			int               minute = 0;
			if (!m_host.GameNow(d, minute) || !d.Valid() || !Load()) {
				m_view = View::kNoCharacter;
				Show();
				return 0;
			}
			m_today = d;
			m_minute = minute;
			if (ev.target == "settings") {
				m_view = View::kSettings;
				m_settingsSel = 0;
			} else if (m_view != View::kForm || before != m_charName) {
				// a form left open is still there; else the month at today, like the phone's own calendar
				m_view = View::kMonth;
				m_cur = m_today;
			}
			Show();
			return 0;
		}
		case kClose:
			if (m_typing) StopTyping();
			m_shown = false;
			return 0;
		case kPhone: m_phoneOut = ev.value == 1; return 0;
		case kKeyEvent:
			if (ev.click) return Click(ev.x, ev.y);
			if (ev.mouse && ev.key == kBack && m_typing) {
				StopTyping();
				Show();
				return 1;
			}
			return PressKey(ev.key);
		case kPointer: {
			const int at = Targets().At(ev.x, ev.y);
			if (!m_shown || at == m_hover) return 0;
			m_hover = at;
			if (PointAt(at, false)) Show();
			return 0;
		}
		case kMouse:
			if (m_mouse != (ev.value == 1)) {
				m_mouse = ev.value == 1;
				if (m_shown) Show();
			}
			return 0;
		case kTimer:
			if (ev.target == "tick") OnTick();
			else if (ev.target == "clock") CheckTime();
			return 0;
		case kLanguage:
			if (m_shown) Show();
			return 0;
		case kDialog:
			if (ev.target == "delete" && ev.value == 0 && m_view == View::kDay) {
				const auto v = OfDay(m_cur);
				if (m_daySel < int(v.size())) Remove(m_all[std::size_t(v[std::size_t(m_daySel)])].id);
				const int left = int(OfDay(m_cur).size());
				m_daySel = std::clamp(m_daySel, 0, std::max(0, left - 1));
				m_button = left ? int(Icon::kEdit) : int(Icon::kAdd);
				Show();
			} else if (ev.target == "leave" && m_view == View::kForm) {
				if (ev.value == 0) SaveForm();
				else if (ev.value == 1) LeaveForm();
			}
			return 0;
		default: return 0;
		}
	}

	int App::PressKey(int a_key)
	{
		switch (m_view) {
		case View::kMonth: return MonthKey(a_key);
		case View::kDay: return DayKey(a_key);
		case View::kForm: return FormKey(a_key);
		case View::kSettings: return SettingsKey(a_key);
		case View::kNoCharacter: return 0;
		}
		return 0;
	}

	// ---- mouse ----

	PhoneMouse::Targets App::Targets()
	{
		std::lock_guard lk(m_drawLock);
		return m_targets;
	}

	int App::Click(float a_x, float a_y)
	{
		using PM = PhoneMouse::Targets;
		const int at = Targets().At(a_x, a_y);
		if (at == PM::kNone || at == PM::kIdle) return 0;
		if (at == PM::kBack) {
			m_host.PressBack();
			return 0;
		}
		if (at == PM::kLeft || at == PM::kRight) return PressKey(at == PM::kLeft ? kLeft : kRight);
		if (at == PM::kEscape || (at == PM::kEnter && m_typing && !m_osk)) {
			// the prompts of the PC keyboard
			if (!m_typing) return 0;
			Typed t;
			t.kind = at == PM::kEscape ? Typed::kEscape : Typed::kEnter;
			OnTyped(t);
			Show();
			return 1;
		}
		if (at == PM::kEnter || PointAt(at, true)) return PressKey(kEnter);
		Show();
		return 1;
	}

	// As in the phone's own apps: the cursor passing over a row or a button selects it, a click takes it. The appointments
	// of a day are only selected by a click: the buttons below act on the selected one, and the way there leads over others.
	bool App::PointAt(int a_id, bool a_click)
	{
		const auto in = [&](int a_first, int a_n) { return a_id >= a_first && a_id < a_first + a_n; };
		switch (m_view) {
		case View::kMonth:
			if (!in(kTargetDate + 1, DaysIn(m_cur.y, m_cur.m0)) || (!a_click && m_cur.d == a_id - kTargetDate)) return false;
			m_cur.d = a_id - kTargetDate;
			return true;
		case View::kDay: {
			const int n = int(OfDay(m_cur).size());
			if (in(kTargetItem, n)) {
				if (!a_click) return false;
				if (m_daySel == a_id - kTargetItem) {
					m_button = int(Icon::kEdit);
					return true;
				}
				m_daySel = a_id - kTargetItem;
				return false;
			}
			if (!in(kTargetIcon, n ? 3 : 1)) return false;
			m_button = a_id - kTargetIcon;
			return true;
		}
		case View::kForm:
			if (m_typing && m_osk) {
				if (!in(kTargetKey, 1000)) return false;
				m_kbd.Select((a_id - kTargetKey) / 100, (a_id - kTargetKey) % 100);
				return true;
			}
			if (m_typing) {
				// writing goes on until something else is clicked
				if (!a_click || a_id < kTargetRow || a_id == kTargetRow + m_row) return false;
				StopTyping();
			}
			if (in(kTargetButton, 2)) {
				m_row = kButtons;
				m_formButton = a_id - kTargetButton;
				return true;
			}
			break;
		case View::kSettings: break;
		case View::kNoCharacter: return false;
		}
		const bool less = in(kTargetLess, kButtons), more = in(kTargetMore, kButtons);
		if (!less && !more && !in(kTargetRow, kButtons)) return false;
		const int row = (a_id - kTargetRow) % 100;
		if (m_view == View::kSettings) {
			m_settingsSel = std::min(row, kSettingRows - 1);
			if (a_click && less) SettingsKey(kLeft);
			return !(a_click && less);
		}
		if (m_row != row) m_row = row, m_part = 0;
		if (!a_click || (!less && !more)) return true;
		Change(less ? -1 : 1);
		return false;
	}

	// ---- month ----

	int App::MonthKey(int a_key)
	{
		switch (a_key) {
		case kLeft: m_cur = AddDays(m_cur, -1); break;
		case kRight: m_cur = AddDays(m_cur, 1); break;
		case kUp: m_cur = AddDays(m_cur, -7); break;
		case kDown: m_cur = AddDays(m_cur, 7); break;
		case kEnter: OpenDay(); return 1;
		default: return 0;  // Back leaves the app
		}
		Show();
		return 1;
	}

	// ---- a day ----

	void App::OpenDay(int64_t a_select)
	{
		const auto v = OfDay(m_cur);
		m_daySel = 0;
		for (int i = 0; i < int(v.size()); ++i) {
			const auto& a = m_all[std::size_t(v[std::size_t(i)])];
			if (a_select ? a.id == a_select : a.Start() < Minutes(m_today, m_minute) && i + 1 < int(v.size())) m_daySel = a_select ? i : i + 1;
		}
		m_button = v.empty() ? int(Icon::kAdd) : int(Icon::kEdit);
		m_view = View::kDay;
		Show();
	}

	int App::DayKey(int a_key)
	{
		const auto v = OfDay(m_cur);
		const int  n = int(v.size());
		m_daySel = std::clamp(m_daySel, 0, std::max(0, n - 1));
		switch (a_key) {
		case kUp: m_daySel = std::max(0, m_daySel - 1); break;
		case kDown: m_daySel = std::min(std::max(0, n - 1), m_daySel + 1); break;
		case kLeft:
			if (n) m_button = std::max(0, m_button - 1);
			break;
		case kRight:
			if (n) m_button = std::min(2, m_button + 1);
			break;
		case kEnter:
			if (n == 0 || m_button == int(Icon::kAdd)) {
				Appointment a;
				a.date = m_cur;
				a.remind = m_settings.remind;
				// today: the next full hour
				if (m_cur == m_today) a.start = std::min(23 * 60, (m_minute / 60 + 1) * 60);
				a.end = std::min(1439, a.start + 60);
				StartForm(a, true);
			} else if (m_button == int(Icon::kEdit)) {
				StartForm(m_all[std::size_t(v[std::size_t(m_daySel)])], false);
			} else {
				const auto& a = m_all[std::size_t(v[std::size_t(m_daySel)])];
				m_host.Dialog("delete", T("Termin löschen?", "Delete appointment?"), Shorten(a.title, 60) + kDot + TimeSpan(a), T("Löschen", "Delete"),
					T("Abbrechen", "Cancel"));
			}
			return 1;
		case kBack: m_view = View::kMonth; break;
		default: return 0;
		}
		Show();
		return 1;
	}

	// ---- the form ----

	void App::StartForm(const Appointment& a_a, bool a_new)
	{
		m_edit = a_a;
		m_new = a_new;
		m_title.Set(a_a.title);
		m_place.Set(a_a.place);
		m_notes.Set(a_a.text);
		m_before = a_a;
		m_placeBefore.clear();
		m_length = a_a.end > a_a.start ? a_a.end - a_a.start : 0;
		m_row = kTitle;
		m_part = 0;
		m_formButton = 0;
		m_kbd.Reset();
		m_view = View::kForm;
		if (a_new) StartTyping();  // straight to the title
		Show();
	}

	bool App::Dirty() const
	{
		return m_title.text != m_before.title || m_place.text != m_before.place || m_notes.text != m_before.text || !(m_edit.date == m_before.date) ||
		       m_edit.start != m_before.start || m_edit.end != m_before.end || m_edit.remind != m_before.remind || m_edit.color != m_before.color;
	}

	void App::SaveForm()
	{
		if (m_typing) StopTyping();
		Appointment a = m_edit;
		a.title = Trim(m_title.text);
		a.place = Trim(m_place.text);
		a.text = m_notes.text;
		while (!a.text.empty() && (a.text.back() == '\n' || a.text.back() == ' ')) a.text.pop_back();
		if (a.title.empty()) a.title = T("Termin", "Appointment");
		Date d;
		int  minute = 0;
		if (m_host.GameNow(d, minute)) a.saved = Minutes(d, minute);
		if (!Put(a)) {
			m_host.Dialog("full", T("Nicht gespeichert", "Not saved"),
				int(m_all.size()) >= kMaxAppointments ? T("Der Kalender ist voll. Lösche alte Termine.", "The calendar is full. Delete old appointments.")
				                                      : T("Der Termin konnte nicht abgelegt werden.", "The appointment could not be stored."),
				"", "");
			return;
		}
		m_host.Sound("ok");
		m_cur = a.date;
		OpenDay(a.id);
	}

	void App::LeaveForm()
	{
		if (m_typing) StopTyping();
		OpenDay(m_edit.id);
	}

	std::string App::Here()
	{
		std::string place, planet;
		m_host.Query("place", place);
		m_host.Query("planet", planet);
		if (place == "\xE2\x80\x94") place.clear();
		if (planet == "\xE2\x80\x94") planet.clear();
		if (place.empty()) return planet;
		return planet.empty() || planet == place ? place : place + ", " + planet;
	}

	void App::Change(int d)
	{
		Appointment& a = m_edit;
		switch (m_row) {
		case kDate: a.date = m_part == 0 ? AddDays(a.date, d) : AddMonths(a.date, d); break;
		case kStart:
			a.start = (a.start + d * (m_part == 0 ? 60 : 5) + 1440) % 1440;
			a.end = m_length > 0 && a.start < 1439 ? std::min(1439, a.start + m_length) : -1;
			break;
		case kEnd:
			if (a.end < 0) {
				if (d > 0 && a.start < 1439) a.end = std::min(1439, a.start + (m_part == 0 ? 60 : 5));
			} else {
				a.end = std::min(1439, a.end + d * (m_part == 0 ? 60 : 5));
				if (a.end <= a.start) a.end = -1;
			}
			m_length = a.end < 0 ? 0 : a.end - a.start;
			break;
		case kPlace:
			if (const auto here = Here(); d > 0 && !here.empty() && m_place.text != here) {
				m_placeBefore = m_place.text;
				m_place.Set(here);
			} else if (d < 0 && m_place.text == here) {
				m_place.Set(m_placeBefore);
			}
			break;
		case kRemind: a.remind = (a.remind + d + kReminders) % kReminders; break;
		case kColor: a.color = (a.color + d + kColors) % kColors; break;
		case kButtons: m_formButton = d < 0 ? 0 : 1; break;
		default: break;
		}
	}

	int App::FormKey(int a_key)
	{
		if (m_typing) {
			// the PC keyboard is read directly; keys from the phone here come from the controller
			if (m_osk) OnOskKey(a_key);
			else if (a_key == kBack && (m_host.PadButtons() & kPadB)) StopTyping(), Show();
			return 1;
		}
		switch (a_key) {
		case kUp:
		case kDown:
			m_row = (m_row + (a_key == kUp ? kButtons : 1)) % (kButtons + 1);
			m_part = 0;
			if (m_row == kButtons) m_formButton = 0;
			break;
		case kLeft: Change(-1); break;
		case kRight: Change(1); break;
		case kEnter:
			if (m_row == kTitle || m_row == kPlace || m_row == kNotes) StartTyping();
			else if (m_row == kDate || m_row == kStart || m_row == kEnd) m_part = 1 - m_part;
			else if (m_row == kButtons) {
				m_formButton == 0 ? SaveForm() : LeaveForm();
				return 1;
			} else Change(1);
			break;
		case kBack:
			if (Dirty()) {
				m_host.Dialog("leave", T("Änderungen speichern?", "Save changes?"), Shorten(m_title.text, 60), T("Speichern", "Save"), T("Verwerfen", "Discard"));
				return 1;
			}
			LeaveForm();
			return 1;
		default: return 0;
		}
		Show();
		return 1;
	}

	// ---- write mode ----

	Field* App::TypedField() { return m_row == kTitle ? &m_title : m_row == kPlace ? &m_place : &m_notes; }

	void App::StartTyping()
	{
		Field* f = TypedField();
		f->cursor = f->text.size();
		const uint32_t pad = m_host.PadButtons();
		m_osk = m_settings.osk == 1 || (m_settings.osk == 0 && pad != 0);
		m_padPrev = pad;
		m_captureOk = m_host.Capture(true);
		m_host.TakeTyped();  // keys already on their way belong to what came before
		m_host.SetTimer("tick", 30, true);
		m_typing = true;
	}

	void App::StopTyping()
	{
		if (!m_typing) return;
		m_typing = false;
		m_host.SetTimer("tick", 0, false);
		m_host.Capture(false);
	}

	std::vector<Line> App::Lines(const Canvas& a_measure, float& a_px)
	{
		int w = 0, h = 0;
		m_host.CanvasSize(w, h);
		const WriteMetrics m = WriteLayout(w, h);
		a_px = m.px;
		return WrapLines(a_measure, TypedField()->text, m.px, m.textW);
	}

	void App::OnTyped(const Typed& t)
	{
		Field*       f = TypedField();
		const bool   notes = m_row == kNotes;
		const Canvas measure(1, 1);
		float        px = 0;
		switch (t.kind) {
		case Typed::kChar:
			if (!f->Insert(t.text)) m_host.Sound("back");
			break;
		case Typed::kBackspace:
			if (t.ctrl) {
				const std::size_t end = f->cursor;
				f->WordLeft();
				f->text.erase(f->cursor, end - f->cursor);
			} else {
				f->Backspace();
			}
			break;
		case Typed::kDelete: f->Delete(); break;
		case Typed::kLeft: t.ctrl ? f->WordLeft() : f->Left(); break;
		case Typed::kRight: t.ctrl ? f->WordRight() : f->Right(); break;
		case Typed::kHome:
			if (t.ctrl || !notes) f->cursor = 0;
			else f->Home(Lines(measure, px));
			break;
		case Typed::kEnd:
			if (t.ctrl || !notes) f->cursor = f->text.size();
			else f->End(Lines(measure, px));
			break;
		case Typed::kUp:
		case Typed::kDown:
			if (notes) {
				const auto lines = Lines(measure, px);
				t.kind == Typed::kUp ? f->Up(measure, lines, px) : f->Down(measure, lines, px);
			} else {
				// one-line fields: done, on to the row above or below
				StopTyping();
				m_row = t.kind == Typed::kUp ? std::max(0, m_row - 1) : m_row + 1;
			}
			break;
		case Typed::kEnter:
			if (t.ctrl) {
				SaveForm();
				return;
			}
			if (notes) {
				f->Insert("\n");
				break;
			}
			StopTyping();
			++m_row;
			m_part = 0;
			break;
		case Typed::kTab:
			StopTyping();
			++m_row;
			m_part = 0;
			break;
		case Typed::kEscape: StopTyping(); break;
		}
	}

	void App::OnOskKey(int a_key)
	{
		switch (a_key) {
		case kUp: m_kbd.Move(-1, 0); break;
		case kDown: m_kbd.Move(1, 0); break;
		case kLeft: m_kbd.Move(0, -1); break;
		case kRight: m_kbd.Move(0, 1); break;
		case kBack: StopTyping(); break;
		case kEnter: {
			const Key k = m_kbd.Selected();
			Typed     t;
			switch (k.kind) {
			case Key::kChar:
				t.text = k.text;
				OnTyped(t);
				m_kbd.Typed();
				break;
			case Key::kSpace:
				t.text = " ";
				OnTyped(t);
				break;
			case Key::kBackspace: t.kind = Typed::kBackspace, OnTyped(t); break;
			case Key::kEnter: t.kind = Typed::kEnter, OnTyped(t); break;
			case Key::kLeft: t.kind = Typed::kLeft, OnTyped(t); break;
			case Key::kRight: t.kind = Typed::kRight, OnTyped(t); break;
			case Key::kShift: m_kbd.ToggleShift(); break;
			case Key::kLayer: m_kbd.ToggleLayer(); break;
			case Key::kDone: StopTyping(); break;
			}
			break;
		}
		default: return;
		}
		Show();
	}

	void App::OnTick()
	{
		if (!m_typing) {
			m_host.SetTimer("tick", 0, false);
			return;
		}
		bool changed = false;
		for (const auto& t : m_host.TakeTyped()) {
			OnTyped(t);
			changed = true;
			if (!m_typing) break;
		}
		if (m_typing && m_osk) {
			// X and Y: the phone does not pass them on, so they are read here
			const uint32_t pad = m_host.PadButtons();
			const uint32_t down = pad & ~m_padPrev;
			m_padPrev = pad;
			if (down & kPadX) {
				Typed t;
				t.kind = Typed::kBackspace;
				OnTyped(t);
				changed = true;
			}
			if (down & kPadY) {
				m_kbd.ToggleShift();
				changed = true;
			}
		}
		if (changed) Show();
	}

	// ---- settings ----

	int App::SettingsKey(int a_key)
	{
		Settings& s = m_settings;
		switch (a_key) {
		case kUp: m_settingsSel = (m_settingsSel + kSettingRows - 1) % kSettingRows; break;
		case kDown: m_settingsSel = (m_settingsSel + 1) % kSettingRows; break;
		case kLeft:
		case kRight:
		case kEnter: {
			const int d = a_key == kLeft ? -1 : 1;
			if (m_settingsSel == 0) s.language = (s.language + d + 3) % 3;
			else if (m_settingsSel == 1) s.osk = (s.osk + d + 3) % 3;
			else if (m_settingsSel == 2) s.remind = (s.remind + d + kReminders) % kReminders;
			else s.hud = !s.hud;
			const std::string v = s.Save();
			m_host.StoreSet(kGlobal, "settings", &v);
			break;
		}
		case kBack:
			m_view = View::kMonth;
			m_cur = m_today;
			break;
		default: return 0;
		}
		Show();
		return 1;
	}

	// ---- drawing ----

	void App::Fill(Scene& s)
	{
		const bool        de = German();
		const std::string backKey = T("Rücktaste", "Backspace"), back = T("Zurück", "Back");

		// the month behind everything
		MonthScene& m = s.month;
		const Date  shown = m_cur.Valid() ? m_cur : Date{ 2330, 0, 1 };
		m.title = T("Kalender", "Calendar");
		m.clock = Clock(m_minute);
		m.year = shown.y;
		m.m0 = shown.m0;
		m.month = MonthName(shown.m0, de);
		m.cursor = m_view == View::kNoCharacter ? 0 : shown.d;
		if (m_today.Valid() && m_view != View::kNoCharacter) {
			m.date = LongDate(m_today, de) + "  " + WeekdayLong(Weekday(m_today), de);
			if (m_today.y == shown.y && m_today.m0 == shown.m0) m.today = m_today.d;
		}
		for (int i = 0; i < 7; ++i) m.weekdays[std::size_t(i)] = WeekdayShort(i, de);
		for (const auto& a : m_all)
			if (a.date.y == shown.y && a.date.m0 == shown.m0) m.marks[std::size_t(a.date.d)].push_back(a.color);

		switch (m_view) {
		case View::kNoCharacter:
			m.clock = "--:--";
			s.window = Scene::kDay;
			s.day.heading = T("Kein Kalender geöffnet", "No calendar open");
			s.day.empty = T("Der Kalender gehört seinem Besitzer und öffnet sich, sobald jemand angemeldet ist.",
				"The calendar belongs to its owner and opens as soon as someone is signed in.");
			s.day.buttons = false;
			s.prompts = { { backKey, back } };
			break;
		case View::kMonth:
			s.prompts = { { "\xE2\x86\x90\xE2\x86\x91\xE2\x86\x93\xE2\x86\x92", T("Tag", "Day") }, { "Enter", T("Öffnen", "Open") }, { backKey, back } };
			break;
		case View::kDay: {
			s.window = Scene::kDay;
			DayScene&  d = s.day;
			const auto v = OfDay(m_cur);
			const int  n = int(v.size());
			d.heading = WeekdayLong(Weekday(m_cur), de) + ", " + LongDate(m_cur, de);
			if (n) d.count = std::to_string(n) + (n == 1 ? T(" Termin", " appointment") : T(" Termine", " appointments"));
			d.empty = T("Keine Termine an diesem Tag.", "No appointments on this day.");
			d.sel = std::clamp(m_daySel, 0, std::max(0, n - 1));
			d.button = m_button;
			for (int i : v) {
				const auto& a = m_all[std::size_t(i)];
				std::string sub = a.place;
				if (a.remind > 0) sub += (sub.empty() ? "" : " \xC2\xB7 ") + T("Erinnerung ", "Reminder ") + (a.remind == 1 ? T("zum Beginn", "at the start") : ReminderName(a.remind, de));
				if (sub.empty()) sub = T("Ohne Erinnerung", "No reminder");
				d.items.push_back({ a.color, a.title, TimeSpan(a), sub, a.text });
			}
			if (n) s.prompts = { { kUpDown, T("Termin", "Entry") }, { kLeftRight, T("Aktion", "Action") }, { "Enter", "OK" }, { backKey, back } };
			else s.prompts = { { "Enter", "OK" }, { backKey, back } };
			break;
		}
		case View::kForm: {
			const std::string heading = m_new ? T("Neuer Termin", "New appointment") : T("Termin bearbeiten", "Edit appointment");
			const std::string warn = T("Rücktaste nicht lange halten", "Do not hold Backspace");
			if (m_typing && (m_osk || m_row == kNotes)) {
				s.window = Scene::kWrite;
				WriteScene& w = s.write;
				w.heading = m_row == kTitle ? T("Titel", "Title") : m_row == kPlace ? T("Ort", "Place") : T("Beschreibung", "Description");
				w.warn = !m_osk && !m_captureOk;
				w.note = w.warn ? warn : heading;
				w.text = TypedField()->text;
				w.cursor = TypedField()->cursor;
				w.osk = m_osk;
				w.keyboard = m_kbd;
				w.space = T("Leertaste", "Space");
				w.done = T("Fertig", "Done");
				if (m_osk) s.prompts = { { "A", T("Tippen", "Type") }, { "X", T("Löschen", "Delete") }, { "Y", T("Groß", "Shift") }, { "B", T("Fertig", "Done") } };
				else s.prompts = { { "Enter", T("Absatz", "Paragraph") }, { "Esc", T("Fertig", "Done") } };
				break;
			}
			s.window = Scene::kForm;
			FormScene& f = s.form;
			f.heading = heading;
			f.warn = m_typing && !m_captureOk;
			if (f.warn) f.note = warn;
			f.sel = m_row;
			f.button = m_formButton;
			f.buttons = { T("Speichern", "Save"), T("Verwerfen", "Discard") };
			f.rows.resize(kButtons);
			auto row = [&](int i) -> FormRow& { return f.rows[std::size_t(i)]; };
			row(kTitle) = { .label = T("Titel", "Title"), .value = m_title.text };
			const std::string day = WeekdayShort(Weekday(m_edit.date), de) + ", ", date = LongDate(m_edit.date, de);
			row(kDate) = { .label = T("Datum", "Date"), .value = day + date, .hint = kAngles };
			{
				const std::string part = m_part == 0 ? std::to_string(m_edit.date.d) : MonthName(m_edit.date.m0, de);
				row(kDate).partAt = day.size() + date.find(part);
				row(kDate).partLen = part.size();
			}
			row(kStart) = { .label = T("Beginn", "Start"), .value = Clock(m_edit.start), .hint = kAngles, .partAt = m_part ? 3u : 0u, .partLen = 2 };
			row(kEnd) = { .label = T("Ende", "End"), .value = m_edit.end < 0 ? T("Offen", "Open") : Clock(m_edit.end), .hint = kAngles };
			if (m_edit.end >= 0) row(kEnd).partAt = m_part ? 3 : 0, row(kEnd).partLen = 2;
			row(kPlace) = { .label = T("Ort", "Place"), .value = m_place.text };
			if (m_row == kPlace && !m_typing)
				if (const auto here = Here(); !here.empty() && here != m_place.text) row(kPlace).hint = "\xE2\x80\xBA " + T("Hier: ", "Here: ") + Shorten(here, 18), row(kPlace).arrows = false;
			row(kRemind) = { .label = T("Erinnerung", "Reminder"), .value = ReminderName(m_edit.remind, de), .hint = kAngles };
			row(kColor) = { .label = T("Farbe", "Colour"), .hint = kAngles, .color = m_edit.color };
			row(kNotes) = { .label = T("Beschreibung", "Description"), .value = m_notes.text, .tall = true };
			if (m_typing) {
				row(m_row).typing = true;
				row(m_row).cursor = TypedField()->cursor;
				s.prompts = { { "Enter", T("Weiter", "Next") }, { "Esc", T("Fertig", "Done") } };
			} else if (m_row == kDate || m_row == kStart || m_row == kEnd) {
				const std::string other = m_row == kDate ? (m_part ? T("Tag", "Day") : T("Monat", "Month")) : (m_part ? T("Stunde", "Hour") : T("Minute", "Minute"));
				s.prompts = { { kLeftRight, T("Ändern", "Change") }, { "Enter", other }, { backKey, back } };
			} else if (m_row == kTitle || m_row == kPlace || m_row == kNotes) {
				s.prompts = { { kUpDown, T("Wählen", "Select") }, { "Enter", T("Schreiben", "Write") }, { backKey, back } };
			} else if (m_row == kButtons) {
				s.prompts = { { kLeftRight, T("Wählen", "Select") }, { "Enter", "OK" }, { backKey, back } };
			} else {
				s.prompts = { { kUpDown, T("Wählen", "Select") }, { kLeftRight, T("Ändern", "Change") }, { backKey, back } };
			}
			break;
		}
		case View::kSettings: {
			s.window = Scene::kForm;
			FormScene&               f = s.form;
			static const char* const oskDe[] = { "Mit Controller", "Immer", "Nie" };
			static const char* const oskEn[] = { "With controller", "Always", "Never" };
			f.heading = T("Einstellungen", "Settings");
			f.note = kVersion;
			f.sel = m_settingsSel;
			f.rows = { { .label = T("Sprache", "Language"), .value = m_settings.language == 0 ? T("Automatisch", "Automatic") : m_settings.language == 1 ? "Deutsch" : "English", .hint = kAngles },
				{ .label = T("Bildschirmtastatur", "On-screen keyboard"), .value = de ? oskDe[m_settings.osk] : oskEn[m_settings.osk], .hint = kAngles },
				{ .label = T("Standard-Erinnerung", "Default reminder"), .value = ReminderName(m_settings.remind, de), .hint = kAngles },
				{ .label = T("Hinweis im Sichtfeld", "Notice in view"), .value = m_settings.hud ? T("An", "On") : T("Aus", "Off"), .hint = kAngles } };
			s.prompts = { { kUpDown, T("Wählen", "Select") }, { kLeftRight, T("Ändern", "Change") }, { backKey, back } };
			break;
		}
		}
	}

	void App::Show()
	{
		if (!m_shown) return;
		if (!m_pageSet) {
			// the whole page is our picture; the phone sends us every key
			m_host.SetPage("{ \"id\": \"calendar\", \"canvas\": \"mem:screen\", \"blocks\": [] }");
			m_pageSet = true;
		}
		int w = 0, h = 0;
		m_host.CanvasSize(w, h);
		w = std::clamp(w, 64, 2048);
		h = std::clamp(h, 64, 2048);
		Scene s;
		Fill(s);
		// Enter on the PC keyboard stays Enter while it writes
		for (auto& [key, label] : s.prompts) key = PhoneMouse::PromptName(key, m_mouse && !(m_typing && !m_osk), German());
		if (m_today.Valid()) m_drawnMinute = Minutes(m_today, m_minute);

		// drawn on the worker; a newer scene replaces one that has not started yet
		{
			std::lock_guard lk(m_drawLock);
			m_nextDraw = [s = std::move(s), w, h]() { return Draw(s, w, h); };
			if (m_drawQueued) return;
			m_drawQueued = true;
		}
		m_host.Post([this]() -> std::function<void()> {
			while (true) {
				std::function<Image()> f;
				{
					std::lock_guard lk(m_drawLock);
					f = std::move(m_nextDraw);
					m_nextDraw = nullptr;
					if (!f) {
						m_drawQueued = false;
						return nullptr;
					}
				}
				const Image img = f();
				m_host.SetImage("screen", &img);
				std::lock_guard lk(m_drawLock);
				m_targets = img.targets;
			}
		});
	}
}
