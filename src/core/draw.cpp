#include "core/draw.h"

#include <algorithm>
#include <cmath>

namespace Cal
{
	namespace
	{
		constexpr Rgb kGold = kStripe[2];
		constexpr Rgb kField{ 21, 26, 33 };
		constexpr Rgb kFieldSel{ 40, 48, 60 };
		constexpr Rgb kButton{ 38, 45, 56 };
		constexpr Rgb kDark{ 14, 17, 22 };
		constexpr Rgb kRed{ 226, 74, 56 };

		struct Geo
		{
			int   W = 0, H = 0;
			float full = 0;  // height of the phone's whole screen (with the status bar), which its own pages scale with
			int   pad = 0;
			float u = 1;  // window scale: 1 on a 636 x 566 page
			int   promptTop = 0, promptH = 0;
			int   winX = 0, winW = 0, in = 0;  // the window and its inner margin
			int   P(float a) const { return int(std::lround(a * u)); }
		};

		Geo Layout(int W, int H)
		{
			Geo g;
			g.W = W, g.H = H;
			g.full = float(H) / 0.9235f;
			g.pad = int(float(W) * 0.05f);
			g.u = std::min(float(W) / 636.0f, float(H) / 566.0f);
			g.promptH = int(g.full * 0.08f);
			g.promptTop = H - g.promptH - int(g.full * 0.015f);
			g.winW = std::min(W - g.P(32), std::max(g.P(542), int(float(W) * 0.7f)));
			g.winX = (W - g.winW) / 2;
			g.in = g.P(20);
			return g;
		}

		// the phone's prompt bar: the same place, size and spacing on every page
		void DrawPrompts(Canvas& c, const Geo& g, const Prompts& v)
		{
			float pf = std::max(12.0f, g.full * 0.034f);
			auto  width = [&](float f) {
				int w = 0;
				for (const auto& [key, label] : v)
					w += c.TextWidth(label, f) + c.TextWidth(key, f * 0.85f) + int(f * 0.8f) + int(f * 0.4f) + int(f * 1.1f);
				return w - int(f * 1.1f);
			};
			while (pf > 8.0f && width(pf) > g.W - 2 * g.pad) pf *= 0.94f;
			c.Fill(g.pad, g.promptTop, g.W - 2 * g.pad, 1, kLine);
			const int boxH = int(pf * 1.45f), by = g.promptTop + (g.promptH - boxH) / 2;
			int       x = g.W - g.pad;
			for (auto it = v.rbegin(); it != v.rend(); ++it) {
				x -= c.TextWidth(it->second, pf);
				c.Text(x, by + int(pf * 0.2f), it->second, pf, kInk);
				const int kw = c.TextWidth(it->first, pf * 0.85f) + int(pf * 0.8f);
				x -= kw + int(pf * 0.4f);
				c.Frame(x, by, kw, boxH, 2, kInk);
				c.Text(x + int(pf * 0.4f), by + int(pf * 0.28f), it->first, pf * 0.85f, kInk);
				PhoneMouse::AddPrompt(c.Targets(), it->first, x, by, kw, kw + int(pf * 0.4f) + c.TextWidth(it->second, pf), boxH);
				x -= int(pf * 1.1f);
			}
		}

		// a filled box with round corners
		void Round(Canvas& c, int x, int y, int w, int h, float r, Rgb col)
		{
			const int n = int(std::ceil(r));
			c.Fill(x + n, y, w - 2 * n, h, col);
			c.Fill(x, y + n, n, h - 2 * n, col);
			c.Fill(x + w - n, y + n, n, h - 2 * n, col);
			for (int j = 0; j < n; ++j)
				for (int i = 0; i < n; ++i) {
					const float a = std::clamp(r + 0.5f - std::hypot(r - float(i) - 0.5f, r - float(j) - 0.5f), 0.0f, 1.0f);
					if (a <= 0) continue;
					c.Fill(x + i, y + j, 1, 1, col, a);
					c.Fill(x + w - 1 - i, y + j, 1, 1, col, a);
					c.Fill(x + i, y + h - 1 - j, 1, 1, col, a);
					c.Fill(x + w - 1 - i, y + h - 1 - j, 1, 1, col, a);
				}
		}

		// lines with round ends in a box of 24 x 24 units, centred at a_cx, a_cy
		using Stroke = std::array<float, 4>;
		void Strokes(Canvas& c, int a_cx, int a_cy, float a_size, const std::vector<Stroke>& a_lines, float a_thick, Rgb a_col)
		{
			const float k = a_size / 24.0f, half = a_thick * k / 2.0f;
			const int   n = int(a_size / 2) + 2;
			for (int dy = -n; dy <= n; ++dy)
				for (int dx = -n; dx <= n; ++dx) {
					const float x = float(dx) + 0.5f, y = float(dy) + 0.5f;
					float       d = 1e9f;
					for (const auto& l : a_lines) {
						const float ax = (l[0] - 12) * k, ay = (l[1] - 12) * k, vx = (l[2] - l[0]) * k, vy = (l[3] - l[1]) * k;
						const float len = vx * vx + vy * vy;
						const float t = len > 0 ? std::clamp(((x - ax) * vx + (y - ay) * vy) / len, 0.0f, 1.0f) : 0.0f;
						d = std::min(d, std::hypot(x - ax - t * vx, y - ay - t * vy));
					}
					const float a = std::clamp(half - d + 0.5f, 0.0f, 1.0f);
					if (a > 0) c.Fill(a_cx + dx, a_cy + dy, 1, 1, a_col, a);
				}
		}

		void Dot(Canvas& c, float a_cx, float a_cy, float a_r, Rgb a_col)
		{
			for (int y = int(a_cy - a_r) - 1; y <= int(a_cy + a_r) + 1; ++y)
				for (int x = int(a_cx - a_r) - 1; x <= int(a_cx + a_r) + 1; ++x) {
					const float a = std::clamp(a_r + 0.5f - std::hypot(float(x) + 0.5f - a_cx, float(y) + 0.5f - a_cy), 0.0f, 1.0f);
					if (a > 0) c.Fill(x, y, 1, 1, a_col, a);
				}
		}

		const std::vector<Stroke>& IconLines(Icon a_i)
		{
			static const std::vector<Stroke> kPlus = { { 12, 4, 12, 20 }, { 4, 12, 20, 12 } };
			static const std::vector<Stroke> kPen = { { 4, 20, 5.2f, 14.8f }, { 5.2f, 14.8f, 16.2f, 3.8f }, { 16.2f, 3.8f, 20.2f, 7.8f }, { 20.2f, 7.8f, 9.2f, 18.8f },
				{ 9.2f, 18.8f, 4, 20 }, { 13.4f, 6.6f, 17.4f, 10.6f } };
			static const std::vector<Stroke> kBin = { { 4, 6.5f, 20, 6.5f }, { 9, 6, 9, 3.5f }, { 9, 3.5f, 15, 3.5f }, { 15, 3.5f, 15, 6 }, { 6, 7, 7, 20.5f },
				{ 7, 20.5f, 17, 20.5f }, { 17, 20.5f, 18, 7 }, { 10, 10.5f, 10.3f, 17 }, { 14, 10.5f, 13.7f, 17 } };
			return a_i == Icon::kAdd ? kPlus : a_i == Icon::kEdit ? kPen : kBin;
		}

		// the phone's calendar page (apps/calendar.cpp of StarPhone Pro Max): same sizes and places
		void DrawMonth(Canvas& c, const Geo& g, const MonthScene& v)
		{
			const float H = g.full, W = float(g.W);
			const int   pad = g.pad;
			// header
			const float tf = std::max(18.0f, H * 0.062f);
			int         y = int(H * 0.03f);
			const int   bw = std::max(3, int(H * 0.009f)), gap = std::max(2, bw / 2);
			for (int i = 0; i < 4; ++i) c.Fill(pad + i * (bw + gap), y + int(tf * 0.18f), bw, int(tf * 0.95f), kStripe[i]);
			c.Text(pad + 4 * (bw + gap) + int(tf * 0.35f), y, v.title, tf, kInk);
			const std::string year = std::to_string(v.year);
			c.Text(g.W - pad - c.TextWidth(year, tf * 0.55f), y + int(tf * 0.42f), year, tf * 0.55f, kDim);
			y += int(tf * 1.45f);
			c.Fill(pad, y, g.W - 2 * pad, 1, kLine);
			y += int(H * 0.025f);
			// time and date
			const float clockF = std::min(H * 0.1f, W * 0.16f);
			c.Text(pad, y, v.clock, clockF, kInk);
			y += int(clockF * 1.05f);
			const float dateF = std::max(13.0f, H * 0.038f);
			c.Text(pad, y, v.date, dateF, kDim);
			y += int(dateF * 1.8f);
			// month
			const float mf = std::max(13.0f, H * 0.042f);
			c.Text(pad, y, v.month, mf, kStripe[1]);
			const int mw = c.TextWidth(v.month, mf) + int(mf * 0.6f);
			c.Fill(pad + mw, y + int(mf * 0.62f), g.W - 2 * pad - mw, 1, kLine);
			y += int(mf * 1.6f);
			const int   cellW = (g.W - 2 * pad) / 7;
			const float cf = std::max(11.0f, std::min(H * 0.036f, float(cellW) * 0.42f));
			for (int i = 0; i < 7; ++i) c.TextCentered(pad + i * cellW + cellW / 2, y, v.weekdays[std::size_t(i)], cf * 0.9f, i == 0 || i == 6 ? kStripe[1] : kDim);
			y += int(cf * 1.7f);
			const int first = Weekday({ v.year, v.m0, 1 }), days = DaysIn(v.year, v.m0);
			const int weeks = (first + days + 6) / 7;
			// six weeks do not fit above the prompt bar at the original's row height: those months get closer rows
			const int cellH = std::min(int(cf * 2.0f), (g.promptTop - y - int(cf * 0.1f)) / weeks);
			const int boxTop = int(cf * 0.3f), boxH = std::min(int(cf * 1.6f), cellH - 1);
			for (int d = 1; d <= days; ++d) {
				const int slot = first + d - 1;
				const int x = pad + (slot % 7) * cellW, cy = y + (slot / 7) * cellH;
				const int bx = x + int(float(cellW) * 0.08f), bw2 = cellW - int(float(cellW) * 0.16f);
				if (d == v.today) c.Fill(bx, cy - boxTop, bw2, boxH, kInk);
				c.Target(kTargetDate + d, x, cy - boxTop, cellW, cellH);
				if (d == v.cursor) c.Frame(bx, cy - boxTop, bw2, boxH, std::max(2, int(cf * 0.13f)), kGold);
				const auto& marks = v.marks[std::size_t(d)];
				// a day with dots: the number a little higher, the dots below it
				c.TextCentered(x + cellW / 2, cy - int(cf * (marks.empty() ? 0.05f : 0.2f)), std::to_string(d), cf, d == v.today ? kDark : kInk);
				const int   n = std::min(5, int(marks.size()));
				const float r = cf * 0.115f, step = cf * 0.4f;
				for (int i = 0; i < n; ++i)
					Dot(c, float(x) + float(cellW) / 2 + (float(i) - float(n - 1) / 2) * step, float(cy - boxTop + boxH) - cf * 0.33f, r, ColorOf(marks[std::size_t(i)]));
			}
		}

		// the window's frame; returns the y where its content starts
		int DrawWindow(Canvas& c, const Geo& g, int a_y, int a_h)
		{
			c.Fill(0, 0, g.W, g.H, { 0, 0, 0 }, 0.6f);
			c.Fill(0, g.promptTop - 1, g.W, g.H - g.promptTop + 1, kBgBottom);
			c.Targets().Clear();  // the month below is out of reach
			const float r = 9.0f * g.u;
			const int   t = std::max(2, g.P(2)), top = g.P(6);
			Round(c, g.winX, a_y, g.winW, a_h, r, kGold);
			Round(c, g.winX + t, a_y + top, g.winW - 2 * t, a_h - top - t, r - float(t), kPanel);
			return a_y + top + g.P(12);
		}

		void Heading(Canvas& c, const Geo& g, int y, const std::string& a_text, const std::string& a_right, Rgb a_rightColor = kDim)
		{
			const int   x = g.winX + g.in, w = g.winW - 2 * g.in;
			const float f = 23.0f * g.u, rf = 15.0f * g.u;
			const int   rw = a_right.empty() ? 0 : c.TextWidth(a_right, rf) + g.P(12);
			const auto  text = c.Fit(a_text, f, w - std::min(rw, w / 2));
			c.Text(x, y, text, f, kInk);
			if (!a_right.empty()) {
				const auto right = c.Fit(a_right, rf, w - c.TextWidth(text, f) - g.P(12));
				c.Text(x + w - c.TextWidth(right, rf), y + g.P(6), right, rf, a_rightColor);
			}
		}

		void SelFrame(Canvas& c, const Geo& g, int x, int y, int w, int h) { c.Frame(x - g.P(3), y - g.P(3), w + 2 * g.P(3), h + 2 * g.P(3), std::max(2, g.P(3)), kInk); }

		void DrawDay(Canvas& c, const Geo& g, const DayScene& v)
		{
			const int   n = int(v.items.size());
			const int   maxTop = g.P(14), maxH = g.promptTop - 2 * maxTop;
			const int   headH = g.P(6 + 12 + 40), btnH = v.buttons ? g.P(38 + 14) : 0, foot = g.P(18);
			const int   x = g.winX + g.in, w = g.winW - 2 * g.in, gap = g.P(8);
			const int   rowH = g.P(55);
			const float tf = 17.0f * g.u, sf = 14.0f * g.u, pf = 14.5f * g.u;
			const int   lh = int(pf * 1.42f);
			const int   areaMax = maxH - headH - btnH - foot;

			// the selected appointment shows its text, as much of it as there is room for
			std::vector<std::string> lines;
			if (n > 0) {
				const auto& it = v.items[std::size_t(v.sel)];
				const int   fit = std::max(1, (areaMax - rowH - g.P(8)) / lh);
				const auto  all = WrapLines(c, it.text, pf, w - g.P(30));
				if (!it.text.empty())
					for (int i = 0; i < int(all.size()) && i < fit; ++i) {
						std::string l = it.text.substr(all[std::size_t(i)].start, all[std::size_t(i)].end - all[std::size_t(i)].start);
						if (i + 1 == fit && int(all.size()) > fit) l = c.Fit(l + " \xE2\x80\xA6", pf, w - g.P(30));
						lines.push_back(l);
					}
			}
			const int selH = rowH + (lines.empty() ? 0 : int(lines.size()) * lh + g.P(6));
			auto      height = [&](int i) { return i == v.sel ? selH : rowH; };
			// the first one shown: as few as possible are scrolled away above the selected one
			int top = 0;
			auto span = [&](int a, int b) {
				int s = 0;
				for (int i = a; i <= b; ++i) s += height(i) + (i > a ? gap : 0);
				return s;
			};
			while (top < v.sel && span(top, v.sel) > areaMax) ++top;
			int last = std::max(top, v.sel);
			while (last + 1 < n && span(top, last + 1) <= areaMax) ++last;
			const int area = n > 0 ? span(top, last) : g.P(46);

			const int H = headH + area + btnH + foot;
			const int wy = std::max(maxTop, (g.promptTop - H) / 2);
			int       y = DrawWindow(c, g, wy, H);
			Heading(c, g, y, v.heading, v.count);
			y = wy + headH;
			if (n == 0) {
				int ly = y + g.P(4);
				for (const auto& l : c.Wrap(v.empty, tf, w, 2)) {
					c.Text(x, ly, l, tf, kDim);
					ly += int(tf * 1.35f);
				}
			}
			for (int i = top; i <= last && i < n; ++i) {
				const auto& it = v.items[std::size_t(i)];
				const int   h = height(i);
				c.Target(kTargetItem + i, x, y, w, h + gap);
				c.Fill(x, y, w, h, i == v.sel ? kFieldSel : kField);
				c.Fill(x, y, g.P(5), h, ColorOf(it.color));
				const int tw = c.TextWidth(it.time, tf);
				c.Text(x + g.P(18), y + g.P(8), c.Fit(it.title, tf, w - tw - g.P(48)), tf, kInk);
				c.Text(x + w - g.P(12) - tw, y + g.P(8), it.time, tf, kInk);
				c.Text(x + g.P(18), y + g.P(31), c.Fit(it.sub, sf, w - g.P(30)), sf, kDim);
				if (i == v.sel) {
					int ly = y + g.P(54);
					for (const auto& l : lines) {
						c.Text(x + g.P(18), ly, l, pf, kInk);
						ly += lh;
					}
					SelFrame(c, g, x, y, w, h);
				}
				y += h + gap;
			}
			// more above / below
			if (n > 0 && (top > 0 || last + 1 < n)) {
				const int bx = g.winX + g.winW - g.P(11), by = wy + headH;
				c.Fill(bx, by, g.P(4), area, kField);
				c.Fill(bx, by + area * top / n, g.P(4), std::max(g.P(8), area * (last - top + 1) / n), kDim);
			}
			if (!v.buttons) return;
			const int bw = (w - 2 * g.P(10)) / 3, bh = g.P(38), by = wy + H - foot - bh;
			for (int i = 0; i < 3; ++i) {
				const int  bx = x + i * (bw + g.P(10));
				const bool enabled = i == 0 || n > 0, on = enabled && i == v.button;
				if (enabled) c.Target(kTargetIcon + i, bx, by, bw, bh);
				if (on) c.Fill(bx, by, bw, bh, kInk);
				else c.Frame(bx, by, bw, bh, std::max(1, g.P(2)), enabled ? kLine : kButton);
				const Rgb col = !enabled ? Rgb{ 74, 82, 92 } : i == int(Icon::kDelete) ? (on ? Rgb{ 190, 40, 28 } : kRed) : on ? kDark : kInk;
				Strokes(c, bx + bw / 2, by + bh / 2, 24.0f * g.u, IconLines(Icon(i)), 2.0f, col);
			}
		}

		void DrawForm(Canvas& c, const Geo& g, const FormScene& v)
		{
			const int   x = g.winX + g.in, w = g.winW - 2 * g.in, rh = g.P(35), gap = g.P(5), tall = g.P(56);
			const float f = 16.0f * g.u;
			const int   headH = g.P(6 + 12 + 40), btn = v.buttons.empty() ? 0 : g.P(36 + 6), foot = g.P(16);
			int         rows = 0;
			for (const auto& r : v.rows) rows += (r.tall ? tall : rh) + gap;
			const int H = headH + rows + btn + foot, wy = std::max(g.P(6), (g.promptTop - H) / 2);
			int       y = DrawWindow(c, g, wy, H);
			Heading(c, g, y, v.heading, v.note, v.warn ? kGold : kDim);
			y = wy + headH;
			int labelW = g.P(124);
			for (const auto& r : v.rows) labelW = std::max(labelW, c.TextWidth(r.label, f) + g.P(18));
			for (int i = 0; i < int(v.rows.size()); ++i) {
				const auto& r = v.rows[std::size_t(i)];
				const int   h = r.tall ? tall : rh, ty = y + (rh - int(f)) / 2 - g.P(1);
				const bool  on = i == v.sel;
				c.Fill(x, y, w, h, on ? kFieldSel : kField);
				c.Text(x + g.P(12), ty, r.label, f, kDim);
				c.Target(kTargetRow + i, x, y, w, h + gap);
				const int vx = x + g.P(12) + labelW;
				const int hw = r.hint.empty() ? 0 : c.TextWidth(r.hint, f * 0.92f);
				const int vw = x + w - g.P(12) - vx - (hw ? hw + g.P(10) : 0);
				if (hw) {
					// the arrows; a hint without them is one value to take
					const int ax = x + w - g.P(12) - hw - g.P(10), aw = x + w - ax, less = r.arrows ? aw / 2 : 0;
					c.Text(x + w - g.P(12) - hw, ty, r.hint, f * 0.92f, on ? kInk : kDim);
					c.Target(kTargetLess + i, ax, y, less, h + gap);
					c.Target(kTargetMore + i, ax + less, y, aw - less, h + gap);
				}
				if (r.color >= 0) {
					Dot(c, float(vx + g.P(8)), float(y) + float(h) / 2, 7.5f * g.u, ColorOf(r.color));
				} else if (r.tall) {
					int ly = ty;
					for (const auto& l : c.Wrap(r.value, f * 0.92f, vw, 2)) {
						c.Text(vx, ly, l, f * 0.92f, kInk);
						ly += int(f * 1.35f);
					}
				} else if (r.typing) {
					// one line, moved left so the cursor shows
					const auto        pos = c.Positions(r.value, f);
					std::size_t       from = 0;
					while (from < r.cursor && pos[r.cursor] - pos[from] > float(vw - g.P(6))) from = NextCp(r.value, from);
					std::size_t to = r.value.size();
					while (to > r.cursor && pos[to] - pos[from] > float(vw)) to = PrevCp(r.value, to);
					c.Text(vx, ty, r.value.substr(from, to - from), f, kInk);
					c.Fill(vx + int(pos[r.cursor] - pos[from]), ty - g.P(1), std::max(2, g.P(2)), int(f * 1.2f), kGold);
				} else {
					c.Text(vx, ty, c.Fit(r.value, f, vw), f, kInk);
					if (on && r.partLen > 0) {
						const int px = vx + c.TextWidth(r.value.substr(0, r.partAt), f);
						c.Fill(px, ty + int(f * 1.12f), c.TextWidth(r.value.substr(r.partAt, r.partLen), f), std::max(2, g.P(2)), kGold);
					}
				}
				if (on) SelFrame(c, g, x, y, w, h);
				y += h + gap;
			}
			const int nb = int(v.buttons.size());
			for (int i = 0; i < nb; ++i) {
				const int  bw = (w - (nb - 1) * g.P(10)) / nb, bx = x + i * (bw + g.P(10)), bh = g.P(36), by = y + g.P(6);
				const bool on = v.sel == int(v.rows.size()) && i == v.button;
				c.Target(kTargetButton + i, bx, by, bw, bh);
				if (on) c.Fill(bx, by, bw, bh, kInk);
				else c.Frame(bx, by, bw, bh, std::max(1, g.P(2)), kLine);
				c.TextCentered(bx + bw / 2, by + (bh - int(f * 1.15f)) / 2, v.buttons[std::size_t(i)], f, on ? kDark : kInk);
			}
		}

		void DrawWrite(Canvas& c, const Geo& g, const WriteScene& v)
		{
			const WriteMetrics m = WriteLayout(g.W, g.H);
			const int          wy = g.P(14), H = g.promptTop - 2 * wy, x = g.winX + g.in, w = g.winW - 2 * g.in;
			int                y = DrawWindow(c, g, wy, H);
			Heading(c, g, y, v.heading, v.note, v.warn ? kGold : kDim);
			y = wy + g.P(6 + 12 + 40);
			const int bottom = wy + H - g.P(18);
			const int bh = v.osk ? g.P(110) : bottom - y;
			c.Fill(x, y, w, bh, kField);
			c.Frame(x, y, w, bh, std::max(2, g.P(3)), kInk);
			const auto lines = WrapLines(c, v.text, m.px, m.textW);
			const int  lh = int(m.px * 1.42f), fit = std::max(1, (bh - g.P(20)) / lh), at = LineOf(lines, v.cursor), top = std::max(0, at - fit + 1);
			for (int i = top; i < int(lines.size()) && i < top + fit; ++i) {
				const Line& l = lines[std::size_t(i)];
				const int   ly = y + g.P(10) + (i - top) * lh;
				c.Text(x + g.P(14), ly, v.text.substr(l.start, l.end - l.start), m.px, kInk);
				if (i == at) {
					const int cx = c.TextWidth(v.text.substr(l.start, std::min(v.cursor, l.end) - l.start), m.px);
					c.Fill(x + g.P(14) + cx, ly - g.P(1), std::max(2, g.P(2)), int(m.px * 1.2f), kGold);
				}
			}
			if (!v.osk) return;
			y += bh + g.P(10);
			const auto& rows = v.keyboard.Rows();
			const int   gap = g.P(5), cols = 12, kw = (w - (cols - 1) * gap) / cols, kh = (bottom - y - 4 * gap) / 5;
			for (int r = 0; r < int(rows.size()); ++r) {
				int kx = x;
				for (int k = 0; k < int(rows[std::size_t(r)].size()); ++k) {
					const Key& key = rows[std::size_t(r)][std::size_t(k)];
					const int  bw = key.span * kw + (key.span - 1) * gap;
					const bool sel = r == v.keyboard.Row() && k == v.keyboard.Col();
					const bool lit = key.kind == Key::kShift && v.keyboard.CurrentLayer() == Keyboard::kUpper;
					c.Fill(kx, y, bw, kh, sel ? kInk : lit ? Rgb{ 70, 84, 104 } : key.kind != Key::kChar ? kButton : kField);
					c.Target(kTargetKey + r * 100 + k, kx, y, bw + gap, kh + gap);
					const std::string label = key.kind == Key::kSpace ? v.space : key.kind == Key::kDone ? v.done : key.text;
					const float       tf = (label.size() > 3 ? 15.0f : 20.0f) * g.u;
					c.TextCentered(kx + bw / 2, y + kh / 2 - int(tf * 0.58f), label, tf, sel ? kDark : kInk);
					kx += bw + gap;
				}
				y += kh + gap;
			}
		}
	}

	Rgb ColorOf(int a_color)
	{
		static constexpr Rgb k[kColors] = { { 62, 148, 220 }, kStripe[1], kStripe[2], kRed, { 92, 176, 92 }, { 168, 112, 214 } };
		return k[std::clamp(a_color, 0, kColors - 1)];
	}

	WriteMetrics WriteLayout(int W, int H)
	{
		const Geo g = Layout(W, H);
		return { 18.0f * g.u, g.winW - 2 * g.in - g.P(28) };
	}

	Image Draw(const Scene& a_s, int W, int H)
	{
		Canvas    c(W, H);
		const Geo g = Layout(W, H);
		c.VGradient(0, 0, W, H, kBgTop, kBgBottom);
		DrawMonth(c, g, a_s.month);
		if (a_s.window == Scene::kDay) DrawDay(c, g, a_s.day);
		else if (a_s.window == Scene::kForm) DrawForm(c, g, a_s.form);
		else if (a_s.window == Scene::kWrite) DrawWrite(c, g, a_s.write);
		DrawPrompts(c, g, a_s.prompts);
		return c.Take();
	}
}
