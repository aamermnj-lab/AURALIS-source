#include "Menu/AuralisSkin.h"

#include <imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <utility>

namespace Auralis
{
	namespace
	{
		const ImVec4 kGold(1.0f, 0.80f, 0.22f, 1.0f);

		ImGuiWindow* g_menu = nullptr;
		bool g_reduced = false;
		float g_speed = 1.0f;
		bool g_lastToggleRow = false;

		ImGuiID g_rowId = 0;
		ImGuiWindow* g_rowWindow = nullptr;
		ImVec2 g_rowPrevLine;
		ImGuiWindow* g_gutterWindow = nullptr;
		ImVec2 g_gutterPos;

		const char* const* g_stepNames = nullptr;
		int g_steps = 0;
		int g_stepNow = 0;
		int g_stepPick = -1;

		constexpr ImGuiID kInlineSalt = 0x41555241u;
		constexpr ImGuiID kValueSalt = 0x4C495300u;
		constexpr ImGuiID kFrameSalt = 0x53554E21u;

		ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t)
		{
			return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
		}

		ImVec4 Accent(float alpha = 1.0f)
		{
			ImVec4 c = ImGui::GetStyleColorVec4(ImGuiCol_Header);
			c.w = alpha;
			return c;
		}

		ImVec4 White(float alpha = 1.0f)
		{
			ImVec4 c = ImGui::GetStyleColorVec4(ImGuiCol_Text);
			c.w *= alpha;
			return c;
		}

		ImU32 U32(const ImVec4& c) { return ImGui::GetColorU32(c); }

		float Glide(ImGuiID id, float target, float rate)
		{
			ImGuiStorage* st = ImGui::GetStateStorage();
			const int frame = ImGui::GetFrameCount();
			const bool fresh = st->GetInt(id ^ kFrameSalt, -10) < frame - 1;
			st->SetInt(id ^ kFrameSalt, frame);
			float v = fresh ? target : st->GetFloat(id ^ kValueSalt, target);
			if (g_reduced || std::abs(target - v) < 0.001f)
				v = target;
			else
				v += (target - v) * (1.0f - std::exp(-ImGui::GetIO().DeltaTime * rate * g_speed));
			st->SetFloat(id ^ kValueSalt, v);
			return v;
		}

		void GradQuad(ImDrawList* dl, const ImVec2& a, const ImVec2& b, const ImVec2& c, const ImVec2& d, ImU32 ca, ImU32 cb, ImU32 cc, ImU32 cd)
		{
			const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
			dl->PrimReserve(6, 4);
			const ImDrawIdx i = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
			for (int k : { 0, 1, 2, 0, 2, 3 })
				dl->PrimWriteIdx(static_cast<ImDrawIdx>(i + k));
			dl->PrimWriteVtx(a, uv, ca);
			dl->PrimWriteVtx(b, uv, cb);
			dl->PrimWriteVtx(c, uv, cc);
			dl->PrimWriteVtx(d, uv, cd);
		}

		void Sun(ImDrawList* dl, const ImVec2& c, float size, float turn, float lit)
		{
			const float r = size * 0.42f;
			for (int i = 3; i > 0 && lit > 0.0f; --i)
				dl->AddCircleFilled(c, size * (0.62f + 0.22f * i), U32(Accent(0.09f * lit)));
			for (int i = 0; i < 12; ++i) {
				const float a = turn + i * IM_PI / 6.0f;
				const float reach = size * ((i % 3 ? 0.74f : 0.98f) + lit * 0.08f);
				const ImVec2 d(std::cos(a), std::sin(a));
				dl->AddLine(ImVec2(c.x + d.x * size * 0.55f, c.y + d.y * size * 0.55f), ImVec2(c.x + d.x * reach, c.y + d.y * reach), U32(White(0.9f)), ImMax(1.0f, size * 0.09f));
			}
			dl->AddCircleFilled(c, r, U32(ImVec4(0.012f, 0.02f, 0.027f, 1.0f)));
			dl->AddCircle(c, r, U32(Mix(White(), Accent(), lit * 0.35f)), 0, ImMax(1.5f, size * 0.13f));
		}

		void Beam(ImDrawList* dl, float x0, float x1, float at, float y, float lit)
		{
			const float thick = ImMax(2.0f, ImTrunc(ImGui::GetFontSize() * 0.16f));
			const float top = ImTrunc(y - thick * 0.5f);
			dl->AddRectFilled(ImVec2(x0, ImTrunc(y)), ImVec2(x1, ImTrunc(y) + 1.0f), U32(Accent(0.28f + lit * 0.15f)));
			const float mid = x0 + (at - x0) * 0.6f;
			const ImU32 none = U32(Accent(0.0f)), blue = U32(Accent(0.95f)), hot = U32(White());
			dl->AddRectFilledMultiColor(ImVec2(x0, top), ImVec2(mid, top + thick), none, blue, blue, none);
			dl->AddRectFilledMultiColor(ImVec2(mid, top), ImVec2(at, top + thick), blue, hot, hot, blue);
		}

		struct Row
		{
			bool on = false;
			float width = 0.0f;
			float labelWidth = 0.0f;
			float controlX = 0.0f;
		};

		Row PlanRow(ImGuiWindow* window, ImGuiID id, const char* label, float control)
		{
			Row row;
			ImGuiContext& g = *ImGui::GetCurrentContext();
			row.labelWidth = ImGui::CalcTextSize(label, nullptr, true).x;
			const ImVec2 cursor = window->DC.CursorPos;
			const bool afterGutter = g_gutterWindow == window && g_gutterPos.x == cursor.x && g_gutterPos.y == cursor.y;
			const bool grouped = g.GroupStack.Size > 0 && g.GroupStack.back().WindowID == window->ID;
			if (!g_menu || window->RootWindow != g_menu || row.labelWidth <= 0.0f || (window->DC.IsSameLine && !afterGutter) || g.CurrentTable || window->DC.CurrentColumns || grouped ||
				(window->Flags & ImGuiWindowFlags_AlwaysAutoResize) || (window->ChildFlags & (ImGuiChildFlags_AutoResizeX)) || window->StateStorage.GetBool(id ^ kInlineSalt))
				return row;

			const float em = ImGui::GetFontSize();
			const float left = window->DC.CursorStartPos.x;
			const float full = ImTrunc(ImMin(cursor.x + ImGui::GetContentRegionAvail().x - left, em * 40.0f));
			if (full < em * 12.0f)
				return row;
			row.width = left + full - cursor.x;
			row.controlX = ImTrunc(left + full - (control > 0.0f ? control : full * 0.55f));
			row.on = row.labelWidth + em * 0.8f <= row.controlX - cursor.x;
			return row;
		}

		void RememberRow(ImGuiWindow* window, ImGuiID id)
		{
			g_rowId = id;
			g_rowWindow = window;
			g_rowPrevLine = window->DC.CursorPosPrevLine;
		}

		const char* Decode(const char* s, const char* end, unsigned int* c)
		{
			const int n = ImTextCharFromUtf8(c, s, end);
			return s + ImMax(n, 1);
		}
	}

	void BeginMenu(ImGuiWindow* window, bool reducedMotion, float speed)
	{
		g_menu = window;
		g_reduced = reducedMotion;
		g_speed = speed;
	}

	void NoteSameLine()
	{
		ImGuiWindow* window = ImGui::GetCurrentContext()->CurrentWindow;
		if (g_rowId && window == g_rowWindow && window->DC.CursorPosPrevLine.y == g_rowPrevLine.y && window->DC.CursorPosPrevLine.x == g_rowPrevLine.x)
			window->StateStorage.SetBool(g_rowId ^ kInlineSalt, true);
		g_rowId = 0;
	}

	void NoteGutter()
	{
		g_gutterWindow = ImGui::GetCurrentContext()->CurrentWindow;
		g_gutterPos = g_gutterWindow->DC.CursorPos;
	}

	bool LastToggleWasRow() { return g_lastToggleRow; }

	float ToggleLabelInset() { return g_lastToggleRow ? 0.0f : ImTrunc(ImGui::GetFrameHeight() * 1.05f) + ImGui::GetStyle().ItemInnerSpacing.x; }

	float SpacedText(ImDrawList* dl, ImFont* font, float size, const ImVec2& pos, ImU32 color, const char* text, float tracking, bool upper)
	{
		const char* end = ImGui::FindRenderedTextEnd(text);
		float x = pos.x;
		while (text < end) {
			unsigned int c = 0;
			const char* next = Decode(text, end, &c);
			char up[5] = {};
			const char *a = text, *b = next;
			if (upper && c >= 'a' && c <= 'z') {
				up[0] = static_cast<char>(c - 32);
				a = up;
				b = up + 1;
			}
			const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, a, b).x;
			if (dl)
				dl->AddText(font, size, ImVec2(x, pos.y), color, a, b);
			x += w + (next < end ? tracking : 0.0f);
			text = next;
		}
		return x - pos.x;
	}

	void FadeLine(ImDrawList* dl, float x0, float x1, float y, float thickness, ImU32 left, ImU32 right)
	{
		if (x1 > x0)
			dl->AddRectFilledMultiColor(ImVec2(x0, y), ImVec2(x1, y + ImMax(1.0f, thickness)), left, right, right, left);
	}

	void RowGlow(ImDrawList* dl, const ImVec2& min, const ImVec2& max, float hover, float selected, float press)
	{
		const float s = ImClamp(selected * 0.16f + hover * 0.09f + press * 0.08f, 0.0f, 0.4f);
		if (s <= 0.0f)
			return;
		const float mid = min.x + (max.x - min.x) * 0.55f;
		dl->AddRectFilledMultiColor(min, ImVec2(mid, max.y), U32(Accent(s)), U32(Accent(s * 0.55f)), U32(Accent(s * 0.55f)), U32(Accent(s)));
		dl->AddRectFilledMultiColor(ImVec2(mid, min.y), max, U32(Accent(s * 0.55f)), U32(Accent(0.0f)), U32(Accent(0.0f)), U32(Accent(s * 0.55f)));
		if (selected > 0.0f)
			FadeLine(dl, min.x, min.x + (max.x - min.x) * selected, max.y - 1.0f, 1.0f, U32(White(selected)), U32(Accent(0.0f)));
	}

	Shell MeasureShell(const ImVec2& min, const ImVec2& max, bool wide, bool panel)
	{
		Shell s;
		s.panel = panel;
		wide |= panel;
		const float w = max.x - min.x, h = max.y - min.y;
		s.min = min;
		s.max = max;
		s.k = ImMin(w / 1600.0f, h / 900.0f);
		s.centre = ImVec2(min.x, min.y + h * 0.5f);
		s.listMin = ImVec2(min.x + 600.0f * s.k, min.y + 110.0f * s.k);
		s.listMax = ImVec2(min.x + 872.0f * s.k, max.y - 70.0f * s.k);
		const float left = min.x + 890.0f * s.k;
		const float right = ImMin(max.x - 40.0f * s.k, left + (wide ? 1100.0f : 500.0f) * s.k);
		s.pageMin = ImVec2(left, min.y + 60.0f * s.k);
		s.pageMax = ImVec2(right, max.y - 116.0f * s.k);
		return s;
	}

	void Veil(ImDrawList* dl, const Shell& s)
	{
		const float w = s.max.x - s.min.x;
		const float solid = s.min.x + w * 0.40f, body = s.pageMin.x + (s.pageMax.x - s.pageMin.x) * 0.55f;
		const float edge = ImMin(s.max.x, s.pageMax.x + 14.0f * s.k), end = ImMin(s.max.x, edge + w * 0.12f);
		const ImU32 a = IM_COL32(3, 5, 7, 247), b = IM_COL32(3, 5, 7, 240), c = IM_COL32(3, 5, 7, 230), d = IM_COL32(3, 5, 7, 186), e = IM_COL32(3, 5, 7, 0);
		const float alpha = ImGui::GetStyle().Alpha;
		const auto dim = [alpha](ImU32 col) { return (col & ~IM_COL32_A_MASK) | (static_cast<ImU32>((col >> IM_COL32_A_SHIFT) * alpha) << IM_COL32_A_SHIFT); };
		const auto band = [&](float x0, float x1, ImU32 l, ImU32 r) {
			if (x1 > x0)
				dl->AddRectFilledMultiColor(ImVec2(x0, s.min.y), ImVec2(x1, s.max.y), dim(l), dim(r), dim(r), dim(l));
		};
		if (s.panel) {
			const float round = 14.0f * s.k;
			dl->AddRectFilled(s.min, s.max, dim(IM_COL32(3, 5, 7, 244)), round);
			dl->AddRect(ImVec2(s.min.x + 0.5f, s.min.y + 0.5f), ImVec2(s.max.x - 0.5f, s.max.y - 0.5f), U32(Accent(0.35f)), round, 0, 1.0f);
			return;
		}
		band(s.min.x, solid, a, b);
		band(solid, body, b, c);
		band(body, edge, c, d);
		band(edge, end, d, e);
	}

	void SunDial(ImDrawList* dl, const Shell& s, const Picture& sun, const Picture& name, int current)
	{
		const float turn = Glide(ImGui::GetID("##SunTurn"), static_cast<float>(current) * 12.0f * IM_PI / 180.0f, 6.0f);
		const float w = 620.0f * s.k;
		if (sun.texture && sun.size.x > 0.0f) {
			const float h = w * sun.size.y / sun.size.x;
			const float cs = std::cos(turn), sn = std::sin(turn);
			const auto at = [&](float u, float v) {
				const float x = (u - 0.498f) * w, y = (v - 0.431f) * h;
				return ImVec2(s.centre.x + x * cs - y * sn, s.centre.y + x * sn + y * cs);
			};
			dl->AddImageQuad(sun.texture, at(0, 0), at(1, 0), at(1, 1), at(0, 1), ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1), U32(ImVec4(1, 1, 1, 1)));
		} else {
			Sun(dl, s.centre, w * 0.42f, turn, 0.0f);
		}
		dl->AddCircle(s.centre, 400.0f * s.k, U32(Accent(0.28f)), 160, 1.0f);
		if (name.texture && name.size.y > 0.0f) {
			const float h = 74.0f * s.k;
			const ImVec2 p(s.min.x + 46.0f * s.k, s.min.y + 28.0f * s.k);
			dl->AddImage(name.texture, p, ImVec2(p.x + h * name.size.x / name.size.y, p.y + h), ImVec2(0, 0), ImVec2(1, 1), U32(White()));
		}
	}

	int Orbit(const Shell& s, const char* const* names, int count, int current)
	{
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		ImDrawList* dl = window->DrawList;
		ImFont* font = ImGui::GetFont();
		const float size = ImMax(22.0f * s.k, ImGui::GetFontSize());
		int picked = -1;
		for (int i = 0; i < count; ++i) {
			const float a = (static_cast<float>(i) - (count - 1) * 0.5f) * 12.0f * IM_PI / 180.0f;
			const ImVec2 dot(s.centre.x + std::cos(a) * 400.0f * s.k, s.centre.y + std::sin(a) * 400.0f * s.k);
			const float r = 7.0f * s.k, half = 22.0f * s.k;
			const float textX = dot.x + r * 3.0f;
			const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, names[i]).x;
			const ImRect bb(ImVec2(dot.x - half, dot.y - half), ImVec2(textX + w + r, dot.y + half));
			const ImGuiID id = window->GetID(names[i]);
			ImGui::SetCursorScreenPos(bb.Min);
			ImGui::ItemSize(bb);
			if (!ImGui::ItemAdd(bb, id))
				continue;
			bool hovered = false, held = false;
			if (ImGui::ButtonBehavior(bb, id, &hovered, &held))
				picked = i;
			if (hovered)
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			const float on = Glide(id, i == current ? 1.0f : 0.0f, 12.0f);
			const float lit = ImMax(on, Glide(id + 1, hovered ? 1.0f : 0.0f, 18.0f));
			for (int g = 3; g > 0 && on > 0.0f; --g)
				dl->AddCircleFilled(dot, r + r * 0.6f * g, U32(Accent(0.12f * on)));
			dl->AddCircleFilled(dot, r, U32(Mix(ImVec4(0.012f, 0.02f, 0.027f, 1.0f), White(), on)));
			dl->AddCircle(dot, r, U32(Mix(Accent(), White(), on)), 0, ImMax(1.0f, 1.5f * s.k));
			dl->AddText(font, size, ImVec2(ImTrunc(textX), ImTrunc(dot.y - size * 0.5f)), U32(Mix(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled), White(), lit)), names[i]);
			ImGui::RenderNavCursor(bb, id);
		}
		return picked;
	}

	float OrbitRowHeight() { return ImTrunc(ImGui::GetFontSize() * 1.85f); }

	bool OrbitRow(const char* label, bool selected, const ImVec4& color, bool selectOnNav)
	{
		ImGuiContext& g = *ImGui::GetCurrentContext();
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		if (window->SkipItems)
			return false;
		const float em = g.FontSize, h = OrbitRowHeight();
		const ImGuiID id = window->GetID(label);
		const ImVec2 pos = window->DC.CursorPos;
		const char* end = ImGui::FindRenderedTextEnd(label);
		const float on = Glide(id, selected ? 1.0f : 0.0f, 14.0f);
		const float inset = em * (1.1f + on * 1.35f);
		const float w = ImGui::CalcTextSize(label, end).x;
		const ImRect bb(pos, ImVec2(ImMax(window->WorkRect.Max.x, pos.x + em), pos.y + h));
		ImGui::ItemSize(ImVec2(inset + w, h), (h - em) * 0.5f);
		if (!ImGui::ItemAdd(bb, id))
			return false;
		bool hovered = false, held = false;
		bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held, ImGuiButtonFlags_AllowOverlap);
		if (selectOnNav && g.NavJustMovedToId == id && g.NavJustMovedToFocusScopeId == g.CurrentFocusScopeId)
			pressed = true;
		if (hovered)
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		const float lit = Glide(id + 1, hovered ? 1.0f : 0.0f, 18.0f);
		const float y = ImTrunc(pos.y + h * 0.5f);
		const float reach = em * ImMax(on * 1.8f, lit * 0.6f);
		if (reach > 1.0f)
			window->DrawList->AddRectFilled(ImVec2(pos.x, y), ImVec2(pos.x + reach, y + ImMax(1.0f, em * 0.06f)), U32(Mix(Accent(), White(), on)));
		ImVec4 ink = color;
		ink.w *= 0.62f + 0.38f * ImMax(on, lit);
		window->DrawList->AddText(ImVec2(pos.x + inset, ImTrunc(pos.y + (h - ImGui::GetTextLineHeight()) * 0.5f)), U32(ink), label, end);
		ImGui::RenderNavCursor(bb, id);
		return pressed;
	}

	void AboutCard(const Picture& picture, const char* title, const char* body, const char* quote, float width)
	{
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		if (window->SkipItems)
			return;
		ImFont* font = ImGui::GetFont();
		const float em = ImGui::GetFontSize(), pad = ImTrunc(em * 0.7f), side = em * 1.4f;
		const ImVec2 pos = window->DC.CursorPos;
		const float pw = width - pad * 2.0f;
		const float ph = picture.texture && picture.size.x > 0.0f ? ImTrunc(pw * picture.size.y / picture.size.x) : 0.0f;
		const float wrap = width - side * 2.0f;
		const float bodyH = font->CalcTextSizeA(em, FLT_MAX, wrap, body).y;
		const ImVec2 quoteSize = font->CalcTextSizeA(em * 0.95f, FLT_MAX, wrap, quote);
		const float total = pad + ph + em * 0.9f + em * 1.7f + bodyH + em * 0.7f + quoteSize.y + em * 1.2f;
		const ImRect bb(pos, ImVec2(pos.x + width, pos.y + total));
		ImGui::ItemSize(bb);
		if (!ImGui::ItemAdd(bb, 0))
			return;

		ImDrawList* dl = window->DrawList;
		const float round = em * 0.55f;
		dl->AddRectFilled(bb.Min, bb.Max, U32(Accent(0.05f)), round);
		dl->AddRect(bb.Min, bb.Max, U32(Accent(0.55f)), round, 0, 1.2f);
		float y = pos.y + pad;
		if (ph > 0.0f) {
			const ImVec2 a(pos.x + pad, y), b(pos.x + pad + pw, y + ph);
			dl->AddImageRounded(picture.texture, a, b, ImVec2(0, 0), ImVec2(1, 1), U32(ImVec4(1, 1, 1, 1)), round * 0.7f);
			dl->AddRect(a, b, U32(Accent(0.45f)), round * 0.7f);
			y += ph;
		}
		y += em * 0.9f;
		const float track = em * 0.10f;
		const float tw = SpacedText(nullptr, font, em, pos, 0, title, track);
		const float tx = pos.x + (width - tw) * 0.5f;
		SpacedText(dl, font, em, ImVec2(ImTrunc(tx), ImTrunc(y)), U32(White()), title, track);
		const float ly = ImTrunc(y + em * 0.5f);
		FadeLine(dl, pos.x + pad, tx - em * 0.7f, ly, 1.0f, U32(Accent(0.1f)), U32(Accent(0.8f)));
		FadeLine(dl, tx + tw + em * 0.7f, bb.Max.x - pad, ly, 1.0f, U32(Accent(0.8f)), U32(Accent(0.1f)));
		y += em * 1.7f;
		dl->AddText(font, em, ImVec2(ImTrunc(pos.x + side), ImTrunc(y)), U32(White(0.92f)), body, nullptr, wrap);
		y += bodyH + em * 0.7f;

		const ImVec2 qp(ImTrunc(pos.x + (width - quoteSize.x) * 0.5f), ImTrunc(y));
		const int v0 = dl->VtxBuffer.Size;
		dl->AddText(font, em * 0.95f, qp, U32(Mix(Accent(), White(), 0.2f)), quote, nullptr, wrap);
		for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
			ImDrawVert& v = dl->VtxBuffer[i];
			v.pos.x += (em * 0.75f - ImFmod(v.pos.y - qp.y, em)) * 0.18f;
		}
	}

	float PillButtonWidth(const char* label, bool gold)
	{
		return ImTrunc(ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetFontSize() * (gold ? 3.4f : 1.0f));
	}

	bool PillButton(const char* label, bool gold, bool flash)
	{
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		if (window->SkipItems)
			return false;
		const float em = ImGui::GetFontSize(), h = ImTrunc(em * 2.3f);
		const ImVec2 pos = window->DC.CursorPos;
		const ImRect bb(pos, ImVec2(pos.x + PillButtonWidth(label, gold), pos.y + h));
		const ImGuiID id = window->GetID(label);
		ImGui::ItemSize(bb.GetSize(), (h - em) * 0.5f);
		if (!ImGui::ItemAdd(bb, id))
			return false;
		bool hovered = false, held = false;
		const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
		if (hovered)
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		const float lit = ImMax(Glide(id, hovered ? 1.0f : 0.0f, 18.0f), flash ? 1.0f : 0.0f);
		ImDrawList* dl = window->DrawList;
		const char* end = ImGui::FindRenderedTextEnd(label);
		const ImVec2 size = ImGui::CalcTextSize(label, end);
		const ImVec2 text(ImTrunc(bb.GetCenter().x - size.x * 0.5f), ImTrunc(bb.GetCenter().y - size.y * 0.5f));
		if (gold) {
			const auto tone = [](float a) { return U32(ImVec4(kGold.x, kGold.y, kGold.z, a)); };
			for (int i = 3; i > 0; --i)
				dl->AddRect(ImVec2(bb.Min.x - i * 1.5f, bb.Min.y - i * 1.5f), ImVec2(bb.Max.x + i * 1.5f, bb.Max.y + i * 1.5f), tone(0.05f + lit * 0.07f), h, 0, 3.0f);
			dl->AddRectFilled(bb.Min, bb.Max, tone(0.06f + lit * 0.20f + (held ? 0.2f : 0.0f)), h);
			dl->AddRect(bb.Min, bb.Max, tone(1.0f), h, 0, ImMax(1.0f, em * 0.07f));
			dl->AddText(text, tone(1.0f), label, end);
		} else {
			dl->AddText(text, U32(Mix(White(0.72f), White(), lit)), label, end);
			const float half = size.x * 0.5f * lit, y = ImTrunc(text.y + size.y + em * 0.12f), x = bb.GetCenter().x;
			if (half > 1.0f)
				dl->AddRectFilled(ImVec2(x - half, y), ImVec2(x + half, y + 1.0f), U32(Accent()));
		}
		ImGui::RenderNavCursor(bb, id);
		return pressed;
	}

	bool Slider(SliderFn real, const char* label, ImGuiDataType type, void* data, const void* min, const void* max, const char* format, ImGuiSliderFlags flags)
	{
		ImGuiContext& g = *ImGui::GetCurrentContext();
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		if (window->SkipItems || (flags & ImGuiSliderFlags_Vertical))
			return real(label, type, data, min, max, format, flags);

		const ImGuiStyle& style = g.Style;
		const ImGuiID id = window->GetID(label);
		const float em = g.FontSize;
		const Row row = PlanRow(window, id, label, em * 5.0f);
		const float w = ImGui::CalcItemWidth();
		const ImU32 marker = (g.NextItemData.HasFlags & ImGuiNextItemDataFlags_HasColorMarker) ? g.NextItemData.ColorMarker : 0;
		const ImVec2 pos = window->DC.CursorPos;
		const float h = ImGui::GetFrameHeight();
		const ImVec2 labelSize = ImGui::CalcTextSize(label, nullptr, true);

		ImRect frame(pos, ImVec2(pos.x + w, pos.y + h));
		ImRect total(frame.Min, ImVec2(frame.Max.x + (labelSize.x > 0.0f ? style.ItemInnerSpacing.x + labelSize.x : 0.0f), frame.Max.y));
		const float topLine = ImTrunc(em * 1.45f);
		const float knob = ImTrunc(em * 0.7f);
		if (row.on) {
			frame = ImRect(ImVec2(pos.x, pos.y + topLine), ImVec2(pos.x + row.width, pos.y + topLine + ImTrunc(em * 1.45f)));
			total = ImRect(pos, frame.Max);
		}
		const bool canType = !(flags & ImGuiSliderFlags_NoInput);
		ImGui::ItemSize(total, row.on ? 0.0f : style.FramePadding.y);
		if (row.on)
			RememberRow(window, id);
		if (!ImGui::ItemAdd(total, id, &frame, canType ? ImGuiItemFlags_Inputable : 0))
			return false;
		if (!format)
			format = ImGui::DataTypeGetInfo(type)->PrintFmt;

		char text[64];
		const char* textEnd = text + ImGui::DataTypeFormatString(text, IM_COUNTOF(text), type, data, format);
		const float big = ImTrunc(em * 1.35f);
		const float valueW = row.on ? g.Font->CalcTextSizeA(big, FLT_MAX, 0.0f, text, textEnd).x : ImGui::CalcTextSize(text, textEnd).x;
		const bool tiny = !row.on && frame.GetWidth() < valueW + em * 4.5f;
		ImRect track = frame;
		if (!tiny && !row.on)
			track.Max.x = frame.Max.x - ImTrunc(ImMax(valueW + em * 0.7f, em * 3.2f));
		if (!tiny && track.GetWidth() < em * 2.0f)
			track = frame;
		ImRect value(ImVec2(track.Max.x + em * 0.5f, frame.Min.y), frame.Max);
		if (row.on)
			value = ImRect(ImVec2(pos.x + row.width - ImMax(valueW, em * 4.5f), pos.y), ImVec2(pos.x + row.width, pos.y + topLine));

		const bool hovered = ImGui::ItemHoverable(total, id, g.LastItemData.ItemFlags);
		const bool overValue = !tiny && value.Contains(g.IO.MousePos);
		const bool overTrack = frame.Contains(g.IO.MousePos);
		bool typing = canType && ImGui::TempInputIsActive(id);
		if (!typing) {
			const bool clicked = hovered && (overValue || overTrack) && ImGui::IsMouseClicked(0, ImGuiInputFlags_None, id);
			const bool activate = clicked || g.NavActivateId == id;
			if (activate && clicked)
				ImGui::SetKeyOwner(ImGuiKey_MouseLeft, id);
			if (activate && canType && ((clicked && (g.IO.KeyCtrl || overValue)) || (g.NavActivateId == id && (g.NavActivateFlags & ImGuiActivateFlags_PreferInput))))
				typing = true;
			if (activate)
				memcpy(&g.ActiveIdValueOnActivation, data, ImGui::DataTypeGetInfo(type)->Size);
			if (activate && !typing) {
				ImGui::SetActiveID(id, window);
				ImGui::SetFocusID(id, window);
				ImGui::FocusWindow(window);
				g.ActiveIdUsingNavDirMask |= (1 << ImGuiDir_Left) | (1 << ImGuiDir_Right);
			}
		}

		ImDrawList* dl = window->DrawList;
		const float textY = pos.y + style.FramePadding.y;
		if (row.on)
			ImGui::RenderText(ImVec2(pos.x, ImTrunc(pos.y + topLine - em * 1.05f)), label);
		if (typing) {
			const bool clamp = (flags & ImGuiSliderFlags_ClampOnInput) != 0;
			const bool opening = row.on && !ImGui::TempInputIsActive(id);
			const ImRect box = row.on && !opening ? ImRect(ImVec2(frame.Max.x - ImMin(em * 9.0f, row.width), pos.y), ImVec2(frame.Max.x, pos.y + h)) : row.on ? total : frame;
			if (opening)
				ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.0f);
			const bool changed = ImGui::TempInputScalar(box, id, label, type, data, format, clamp ? min : nullptr, clamp ? max : nullptr);
			if (opening)
				ImGui::PopStyleVar();
			return changed;
		}

		ImRect grab;
		ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, tiny ? em * 0.4f : knob * 2.0f);
		const bool changed = ImGui::SliderBehavior(track, id, type, data, min, max, format, flags, &grab);
		ImGui::PopStyleVar();
		if (changed) {
			ImGui::MarkItemEdited(id);
			textEnd = text + ImGui::DataTypeFormatString(text, IM_COUNTOF(text), type, data, format);
		}

		const bool active = g.ActiveId == id;
		const float span = ImMax(1.0f, track.GetWidth());
		const float target = grab.Max.x > grab.Min.x ? ((grab.Min.x + grab.Max.x) * 0.5f - track.Min.x) / span : 0.0f;
		const float part = ImSaturate(Glide(id, target, active ? 50.0f : 22.0f));
		const float knobX = track.Min.x + span * part;
		const float lit = Glide(id + 1, active || (hovered && overTrack) ? 1.0f : 0.0f, 18.0f);
		const float midY = tiny ? frame.Max.y - em * 0.15f : (frame.Min.y + frame.Max.y) * 0.5f;
		Beam(dl, track.Min.x, track.Max.x, knobX, midY, lit);
		if (marker)
			dl->AddCircleFilled(ImVec2(track.Min.x + em * 0.2f, tiny ? frame.Min.y + h * 0.5f : midY), em * 0.18f, ImGui::GetColorU32(marker));
		if (!tiny)
			Sun(dl, ImVec2(knobX, ImTrunc(midY) + 0.5f), knob, part * IM_PI, active ? 1.0f : lit * 0.5f);
		ImGui::RenderNavCursor(row.on ? total : frame, id);

		if (row.on) {
			const float shown = g.Font->CalcTextSizeA(big, FLT_MAX, 0.0f, text, textEnd).x;
			const bool warm = hovered && overValue;
			dl->AddText(g.Font, big, ImVec2(ImTrunc(frame.Max.x - shown), ImTrunc(pos.y + topLine - big * 1.02f)), U32(Mix(White(), Accent(), warm ? 0.6f : 0.0f)), text, textEnd);
		} else if (tiny) {
			ImGui::RenderTextClipped(frame.Min, frame.Max, text, textEnd, nullptr, ImVec2(0.5f, 0.5f));
		} else {
			const float shown = ImGui::CalcTextSize(text, textEnd).x;
			ImGui::RenderTextClipped(ImVec2(ImMax(track.Max.x, frame.Max.x - shown), frame.Min.y), frame.Max, text, textEnd, nullptr, ImVec2(1.0f, 0.5f));
		}
		if (!row.on && labelSize.x > 0.0f)
			ImGui::RenderText(ImVec2(frame.Max.x + style.ItemInnerSpacing.x, textY), label);
		return changed;
	}

	void Moon(ImDrawList* dl, const ImVec2& c, float r, float on, float lit)
	{
		for (int i = 3; i > 0 && on > 0.0f; --i)
			dl->AddCircleFilled(c, r + r * 0.22f * i, U32(Accent((0.09f + lit * 0.04f) * on)));
		dl->AddCircleFilled(c, r, U32(White()));
		const float d = r * 1.6f * on;
		const float dir = -0.44f;
		const ImU32 dark = U32(ImVec4(0.039f, 0.055f, 0.078f, 1.0f));
		if (d < 0.5f) {
			dl->AddCircleFilled(c, r, dark);
		} else {
			const float half = std::acos(ImMin(1.0f, d / (2.0f * r)));
			dl->PathArcTo(ImVec2(c.x + std::cos(dir) * d, c.y + std::sin(dir) * d), r, dir + IM_PI - half, dir + IM_PI + half);
			dl->PathArcTo(c, r, dir - half, dir + half);
			dl->PathFillConvex(dark);
		}
		dl->AddCircle(c, r + 1.0f, U32(Mix(White(0.45f + lit * 0.4f), Accent(), on)), 0, ImMax(1.2f, r * 0.12f));
	}

	bool Toggle(CheckboxFn real, const char* label, bool* value)
	{
		ImGuiContext& g = *ImGui::GetCurrentContext();
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		g_lastToggleRow = false;
		const float labelW = ImGui::CalcTextSize(label, nullptr, true).x;
		if (window->SkipItems || labelW <= 0.0f || ((g.CurrentItemFlags | g.NextItemData.ItemFlags) & (ImGuiItemFlags_MixedValue | ImGuiItemFlags_IsMultiSelect)))
			return real(label, value);

		const ImGuiStyle& style = g.Style;
		const ImGuiID id = window->GetID(label);
		const float h = ImMax(ImGui::GetFrameHeight(), ImTrunc(g.FontSize * 1.75f));
		const float wide = ImTrunc(g.FontSize * 2.0f);
		const Row row = PlanRow(window, id, label, wide);
		const float pillW = row.on ? wide : ImTrunc(h * 1.05f);
		const ImVec2 pos = window->DC.CursorPos;
		const ImRect total(pos, ImVec2(pos.x + (row.on ? row.width : pillW + style.ItemInnerSpacing.x + labelW), pos.y + h));
		ImGui::ItemSize(total, style.FramePadding.y);
		if (row.on)
			RememberRow(window, id);
		g_lastToggleRow = row.on;
		if (!ImGui::ItemAdd(total, id))
			return false;

		bool hovered = false, held = false;
		const bool pressed = ImGui::ButtonBehavior(total, id, &hovered, &held);
		if (pressed) {
			*value = !*value;
			ImGui::MarkItemEdited(id);
		}

		const float on = Glide(id, *value ? 1.0f : 0.0f, 14.0f);
		const float lit = Glide(id + 1, hovered ? 1.0f : 0.0f, 18.0f);
		const float r = ImTrunc(row.on ? g.FontSize * 0.78f : h * 0.36f);
		const ImVec2 c(row.on ? pos.x + row.width - ImTrunc(r * 1.35f) : pos.x + pillW * 0.5f, pos.y + h * 0.5f);
		Moon(window->DrawList, c, r, on, lit);
		ImGui::RenderNavCursor(total, id);
		ImGui::RenderText(ImVec2(row.on ? pos.x : pos.x + pillW + style.ItemInnerSpacing.x, ImTrunc(pos.y + (h - g.FontSize) * 0.5f)), label);
		return pressed;
	}

	void OfferSteps(const char* const* names, int count, int current)
	{
		g_stepNames = names;
		g_steps = names && count > 1 && count <= 6 ? count : 0;
		g_stepNow = current;
		g_stepPick = -1;
	}

	bool FinishSteps(int* current, bool changed)
	{
		const int pick = std::exchange(g_stepPick, -1);
		g_steps = 0;
		if (pick < 0 || pick == *current)
			return changed;
		*current = pick;
		ImGui::MarkItemEdited(ImGui::GetItemID());
		return true;
	}

	bool BeginCombo(BeginComboFn real, const char* label, const char* preview, ImGuiComboFlags flags)
	{
		ImGuiContext& g = *ImGui::GetCurrentContext();
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		const int steps = std::exchange(g_steps, 0);
		if (window->SkipItems || (flags & (ImGuiComboFlags_NoPreview | ImGuiComboFlags_NoArrowButton | ImGuiComboFlags_WidthFitPreview | static_cast<ImGuiComboFlags>(ImGuiComboFlags_CustomPreview))))
			return real(label, preview, flags);

		const ImGuiNextWindowDataFlags keep = g.NextWindowData.HasFlags;
		g.NextWindowData.ClearFlags();
		const ImGuiStyle& style = g.Style;
		const ImGuiID id = window->GetID(label);
		const Row row = PlanRow(window, id, label, 0.0f);
		const float w = ImGui::CalcItemWidth();
		const float h = ImGui::GetFrameHeight();
		const ImVec2 pos = window->DC.CursorPos;
		const float labelW = ImGui::CalcTextSize(label, nullptr, true).x;
		ImRect bb(pos, ImVec2(pos.x + w, pos.y + h));
		ImRect total(pos, ImVec2(bb.Max.x + (labelW > 0.0f ? style.ItemInnerSpacing.x + labelW : 0.0f), bb.Max.y));
		if (row.on) {
			bb = ImRect(ImVec2(row.controlX, pos.y), ImVec2(pos.x + row.width, pos.y + h));
			total = ImRect(pos, bb.Max);
		}
		ImGui::ItemSize(total, style.FramePadding.y);
		if (row.on)
			RememberRow(window, id);
		if (!ImGui::ItemAdd(total, id, &bb))
			return false;

		const float em = g.FontSize, gap = em * 0.95f, dotR = em * 0.25f;
		const float dotsW = steps * gap;
		float nameW = preview ? ImGui::CalcTextSize(preview, nullptr, true).x : 0.0f;
		for (int i = 0; i < steps; ++i)
			nameW = ImMax(nameW, ImGui::CalcTextSize(g_stepNames[i], nullptr, true).x);
		const float chevron = em * 1.1f;
		const bool dots = steps > 0 && dotsW + nameW + chevron + em * 0.6f <= bb.GetWidth();
		const float nameX = ImMax(bb.Min.x + (row.on ? 0.0f : style.FramePadding.x), bb.Max.x - chevron - nameW);
		const float dotsX = nameX - dotsW - em * 0.35f;

		bool hovered = false, held = false;
		const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
		const int over = dots && hovered && g.IO.MousePos.x >= dotsX && g.IO.MousePos.x < dotsX + dotsW ? ImClamp(static_cast<int>((g.IO.MousePos.x - dotsX) / gap), 0, steps - 1) : -1;
		if (over >= 0)
			preview = g_stepNames[over];
		const ImGuiID popup = ImHashStr("##ComboPopup", 0, id);
		bool open = ImGui::IsPopupOpen(popup, ImGuiPopupFlags_None);
		if (pressed && !open) {
			if (over >= 0) {
				g_stepPick = over;
			} else {
				ImGui::OpenPopupEx(popup, ImGuiPopupFlags_None);
				open = true;
			}
		}

		const float lit = Glide(id, hovered || open ? 1.0f : 0.0f, 18.0f);
		ImDrawList* dl = window->DrawList;
		const float midY = ImTrunc((bb.Min.y + bb.Max.y) * 0.5f);
		if (dots) {
			for (int i = 0; i < steps; ++i) {
				const ImVec2 c(dotsX + gap * (i + 0.5f), midY);
				if (i == g_stepNow) {
					dl->AddCircleFilled(c, dotR * 1.9f, U32(Accent(0.22f)));
					dl->AddCircleFilled(c, dotR * 1.1f, U32(White()));
				} else {
					dl->AddCircle(c, dotR, U32(Mix(Accent(0.8f), White(), i == over ? 1.0f : 0.0f)), 0, 1.2f);
				}
			}
		}
		FadeLine(dl, dots ? nameX : ImMin(nameX, bb.Min.x + bb.GetWidth() * (row.on ? 0.5f : 0.0f)), bb.Max.x, bb.Max.y - 2.0f, 1.0f, U32(Accent(0.05f + lit * 0.3f)), U32(Accent(0.35f + lit * 0.6f)));
		const float s = em * 0.2f;
		const ImVec2 v[3] = { ImVec2(bb.Max.x - em * 0.55f - s * 1.4f, midY - s * 0.6f), ImVec2(bb.Max.x - em * 0.55f, midY + s * 0.8f), ImVec2(bb.Max.x - em * 0.55f + s * 1.4f, midY - s * 0.6f) };
		dl->AddPolyline(v, 3, U32(Mix(Accent(), White(), lit)), 0, ImMax(1.2f, em * 0.08f));
		ImGui::RenderNavCursor(bb, id);
		if (preview)
			ImGui::RenderTextClipped(ImVec2(nameX, bb.Min.y + style.FramePadding.y), ImVec2(bb.Max.x - chevron, bb.Max.y), preview, nullptr, nullptr);
		if (labelW > 0.0f)
			ImGui::RenderText(ImVec2(row.on ? pos.x : bb.Max.x + style.ItemInnerSpacing.x, pos.y + style.FramePadding.y), label);
		if (!open)
			return false;
		g.NextWindowData.HasFlags = keep;
		return ImGui::BeginComboPopup(popup, bb, flags);
	}

	void SectionTitle(SeparatorTextFn real, const char* label)
	{
		ImGuiContext& g = *ImGui::GetCurrentContext();
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		if (window->SkipItems)
			return;
		const float em = g.FontSize;
		const ImVec2 pos = window->DC.CursorPos;
		const float right = window->WorkRect.Max.x;
		const float w = ImGui::CalcTextSize(label, nullptr, true).x;
		if (w <= 0.0f || g.CurrentTable) {
			real(label);
			return;
		}
		const float h = ImTrunc(em * 2.1f), lead = em * 1.1f;
		const ImRect bb(pos, ImVec2(ImMax(right, pos.x + 1.0f), pos.y + h));
		ImGui::ItemSize(ImVec2(lead + w, h), (h - em) * 0.5f);
		if (!ImGui::ItemAdd(bb, 0))
			return;
		window->DC.CursorPosPrevLine.x = pos.x + lead + w;
		const float y = ImTrunc(pos.y + (h - em) * 0.62f), mid = ImTrunc(y + em * 0.54f);
		window->DrawList->AddCircle(ImVec2(pos.x + em * 0.36f, mid), em * 0.27f, U32(Accent()), 0, ImMax(1.2f, em * 0.08f));
		window->DrawList->AddText(ImVec2(pos.x + lead, y), U32(Mix(Accent(), White(), 0.45f)), label, ImGui::FindRenderedTextEnd(label));
		FadeLine(window->DrawList, pos.x + lead + w + em * 0.8f, right, mid, 1.0f, U32(Accent(0.45f)), U32(Accent(0.0f)));
	}
}
