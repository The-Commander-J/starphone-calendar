// The calendar app: the month, the window of a day with its appointments, the form for one, reminders and settings.
// It talks to the phone and the game only through Host, so the tests can drive it without the game.
//
// Threads: every App function runs under the caller's lock (the plugin holds one mutex for events). Pictures are
// drawn on the worker (Host::Post); the newest picture wins.
#pragma once

#include "core/date.h"
#include "core/draw.h"
#include "core/keyboard.h"
#include "core/text.h"

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace Cal
{
	inline constexpr const char* kAppId = "commanderj.calendar";
	inline constexpr const char* kVersion = "0.2.0";
	inline constexpr int         kMaxAppointments = 950;  // the phone keeps at most 1000 values per app and character

	// the phone's event numbers and keys (StarPhoneAPI.h)
	enum EventType { kOpen = 1, kClose = 2, kLink = 3, kKeyEvent = 4, kLanguage = 5, kPhone = 6, kText = 7, kDialog = 8, kTimer = 9,
		kPointer = 100,  // ours: the mouse cursor is at x, y of the canvas
		kMouse = 101 };  // ours: value 1 the mouse was used last, 0 the keys: the prompts name what is in use
	enum KeyCode { kUp = 1, kDown = 2, kLeft = 3, kRight = 4, kEnter = 5, kBack = 6 };
	enum Scope { kGlobal = 0, kCharacter = 1 };
	// controller buttons (XInput masks)
	enum PadButton : uint32_t { kPadLB = 0x100, kPadRB = 0x200, kPadA = 0x1000, kPadB = 0x2000, kPadX = 0x4000, kPadY = 0x8000 };

	struct Event
	{
		int         type = 0;
		std::string target;
		int         key = 0;
		int         value = 0;
		std::string text;
		bool        mouse = false;  // kKey: from the mouse
		bool        click = false;  // kKey, Enter: the left mouse button at x, y
		float       x = 0, y = 0;
	};

	// a key from the PC keyboard while the app has it (write mode)
	struct Typed
	{
		enum Kind { kChar, kBackspace, kDelete, kLeft, kRight, kUp, kDown, kHome, kEnd, kEnter, kTab, kEscape };
		Kind        kind = kChar;
		std::string text;  // kChar: the character(s), UTF-8
		bool        ctrl = false, shift = false;
	};

	using Job = std::function<std::function<void()>()>;

	class Host
	{
	public:
		virtual ~Host() = default;
		virtual void SetPage(const std::string& a_json) = 0;
		virtual void SetImage(const std::string& a_name, const Image* a_image) = 0;  // any thread
		virtual bool StoreGet(int a_scope, const std::string& a_key, std::string& a_value) = 0;
		virtual bool StoreSet(int a_scope, const std::string& a_key, const std::string* a_value) = 0;  // nullptr removes
		virtual bool Query(const std::string& a_key, std::string& a_value) = 0;
		virtual bool GameNow(Date& a_date, int& a_minute) = 0;  // the calendar now; false in the main menu
		virtual void SetTimer(const std::string& a_tag, uint32_t a_ms, bool a_repeat) = 0;  // 0 ms stops it
		virtual void Notify(const std::string& a_title, const std::string& a_text) = 0;  // the phone's Messages
		virtual void Hud(const std::string& a_text) = 0;  // a line on the HUD, for when the phone is put away
		virtual void SetBadge(int a_count) = 0;
		virtual void Dialog(const std::string& a_tag, const std::string& a_title, const std::string& a_text, const std::string& a_button0,
			const std::string& a_button1) = 0;
		virtual void Sound(const std::string& a_name) = 0;
		virtual bool PreferGerman() = 0;
		virtual void Post(Job a_job) = 0;
		virtual void Log(const std::string& a_text) = 0;
		virtual void PressBack() {}  // as if the right mouse button was pressed: the phone sends Back (or leaves the app)
		virtual void CanvasSize(int& a_w, int& a_h) = 0;

		// write mode: on = the PC keyboard goes to the app (TakeTyped) and the game's controls are off. Returns true if
		// the phone's own key reading (Back held, arrows, Enter) is off too.
		virtual bool               Capture(bool a_on) = 0;
		virtual std::vector<Typed> TakeTyped() = 0;
		virtual uint32_t           PadButtons() = 0;  // controller buttons held now (PadButton), 0 without one
	};

	struct Settings
	{
		int  language = 0;  // 0 automatic, 1 German, 2 English
		int  osk = 0;       // on-screen keyboard: 0 with the controller, 1 always, 2 never
		int  remind = 4;    // the reminder of a new appointment (ReminderMinutes)
		bool hud = true;    // reminders on the HUD while the phone is put away

		std::string Save() const;
		void        Load(const std::string& a_text);
	};

	class App
	{
	public:
		explicit App(Host& a_host);

		void Start();  // after registering: settings, the clock

		// a phone event; the return value is the answer for a key (1 = used)
		int OnEvent(const Event& a_event);

		// a save is being loaded: leave write mode, no reminders until it is there
		void OnGameLoad();
		void OnGameLoaded();

		enum class View { kMonth, kDay, kForm, kSettings, kNoCharacter };
		enum Row { kTitle, kDate, kStart, kEnd, kPlace, kRemind, kColor, kNotes, kButtons };

		View                            CurrentView() const { return m_view; }
		const std::vector<Appointment>& Appointments() const { return m_all; }
		const Appointment&              Editing() const { return m_edit; }
		Date                            Cursor() const { return m_cur; }
		bool                            Typing() const { return m_typing; }
		bool                            OnScreenKeyboard() const { return m_osk; }
		int                             FormRowSelected() const { return m_row; }
		int                             DayButton() const { return m_button; }
		int                             DaySelection() const { return m_daySel; }
		const Settings&                 CurrentSettings() const { return m_settings; }
		PhoneMouse::Targets             Targets();  // of the picture shown last

	private:
		bool        German() const;
		std::string T(const char* a_de, const char* a_en) const { return German() ? a_de : a_en; }

		// appointments in the phone's store (per character): "index" = ids, "a<id>" = one as JSON
		bool             Load();  // false: no character
		void             SaveIndex();
		bool             Put(Appointment& a_a);
		void             Remove(int64_t a_id);
		void             Sort();
		std::vector<int> OfDay(const Date& a_d) const;  // indices into m_all, by time

		void CheckTime();  // once a second: reminders, the clock on the page
		void Remind(const Appointment& a_a, int64_t a_now, const Date& a_today);

		int  MonthKey(int a_key);
		int  DayKey(int a_key);
		int  FormKey(int a_key);
		int  SettingsKey(int a_key);
		int  PressKey(int a_key);
		// the mouse on a target: selects it. a_click: true when Enter is still to follow
		bool PointAt(int a_id, bool a_click);
		int  Click(float a_x, float a_y);
		void OpenDay(int64_t a_select = 0);
		void StartForm(const Appointment& a_a, bool a_new);
		void SaveForm();
		void LeaveForm();
		bool Dirty() const;
		void Change(int a_dir);
		std::string Here();  // where the player is, "" unknown

		Field* TypedField();
		void   StartTyping();  // the selected row: title, place or notes
		void   StopTyping();
		void   OnTyped(const Typed& a_t);
		void   OnOskKey(int a_key);
		void   OnTick();
		std::vector<Line> Lines(const Canvas& a_measure, float& a_px);

		void Show();
		void Fill(Scene& a_s);

		Host&    m_host;
		Settings m_settings;
		View     m_view = View::kMonth;
		bool     m_shown = false, m_phoneOut = false, m_pageSet = false;

		std::vector<Appointment> m_all;  // by time
		std::string              m_index, m_charName;
		bool                     m_loaded = false, m_loading = false;
		int64_t                  m_nextId = 1;
		int64_t                  m_last = -1;  // the last moment reminders were checked, -1 none
		int                      m_badge = 0;
		int64_t                  m_drawnMinute = -1;

		Date m_cur, m_today;
		int  m_minute = 0;

		int m_daySel = 0, m_button = 0;

		Appointment m_edit, m_before;
		bool        m_new = false;
		int         m_row = 0, m_formButton = 0;
		int         m_part = 0;      // the date's day / month, the time's hours / minutes
		int         m_length = 60;   // kept when the start moves; 0 = no end
		std::string m_placeBefore;   // the typed place while the current one is taken over
		Field       m_title, m_place, m_notes;
		bool        m_typing = false, m_osk = false, m_captureOk = false;
		Keyboard    m_kbd;
		uint32_t    m_padPrev = 0;

		int m_settingsSel = 0;

		// drawing: the newest scene waits for the worker
		std::mutex             m_drawLock;
		std::function<Image()> m_nextDraw;
		bool                   m_drawQueued = false;

		PhoneMouse::Targets m_targets;  // of the picture shown last (m_drawLock)
		int                 m_hover = PhoneMouse::Targets::kNone;
		bool                m_mouse = false;  // the prompts name the mouse buttons
	};
}
