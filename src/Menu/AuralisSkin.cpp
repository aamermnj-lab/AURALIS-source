#include "Menu/AuralisSkin.h"

#include <imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>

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

		void Ring(ImDrawList* dl, const ImVec2& c, float r, float lit)
		{
			for (int i = 3; i > 0 && lit > 0.0f; --i)
				dl->AddCircleFilled(c, r + r * 0.24f * i, U32(Accent(0.11f * lit)));
			dl->AddCircleFilled(c, r, U32(White()));
			const ImVec4 off = ImGui::GetStyleColorVec4(ImGuiCol_PopupBg);
			dl->AddCircleFilled(c, r * 0.68f, U32(Mix(ImVec4(off.x, off.y, off.z, 1.0f), Accent(), 0.25f + lit * 0.75f)));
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
			const float full = ImTrunc(ImMin(cursor.x + ImGui::GetContentRegionAvail().x - left, em * 46.0f));
			if (full < em * 22.0f)
				return row;
			row.width = left + full - cursor.x;
			row.controlX = ImTrunc(left + full - (control > 0.0f ? control : full * 0.60f));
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

	float ToggleLabelInset() { return g_lastToggleRow ? 0.0f : ImTrunc(ImGui::GetFrameHeight() * 1.75f) + ImGui::GetStyle().ItemInnerSpacing.x; }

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

	void VerticalRule(ImDrawList* dl, float x, float y0, float y1)
	{
		const ImU32 mid = U32(Accent(0.55f)), out = U32(Accent(0.0f));
		const float m = (y0 + y1) * 0.5f;
		dl->AddRectFilledMultiColor(ImVec2(x, y0), ImVec2(x + 1.0f, m), out, out, mid, mid);
		dl->AddRectFilledMultiColor(ImVec2(x, m), ImVec2(x + 1.0f, y1), mid, mid, out, out);
	}

	void Backdrop(ImDrawList* dl, const ImVec2& min, const ImVec2& max, float headerBottom, float footerTop)
	{
		const float w = max.x - min.x, h = max.y - min.y;
		const ImU32 none = U32(Accent(0.0f));
		dl->PushClipRect(min, max, true);

		const auto at = [&](float x, float y) { return ImVec2(min.x + w * x, min.y + h * y); };
		GradQuad(dl, at(0.84f, 0.0f), at(0.905f, 0.0f), at(0.715f, 0.205f), at(0.65f, 0.205f), U32(Accent(0.20f)), U32(Accent(0.13f)), none, none);
		GradQuad(dl, at(0.905f, 0.0f), at(1.0f, 0.0f), at(1.0f, 0.12f), at(0.80f, 0.205f), U32(Accent(0.07f)), U32(Accent(0.10f)), U32(Accent(0.02f)), none);
		GradQuad(dl, at(1.0f, 0.0f), at(1.0f, 0.30f), at(0.90f, 0.205f), at(0.96f, 0.05f), U32(Accent(0.10f)), none, none, U32(Accent(0.05f)));
		GradQuad(dl, at(0.46f, 0.872f), at(0.60f, 0.872f), at(0.53f, 1.0f), at(0.39f, 1.0f), none, none, U32(Accent(0.12f)), U32(Accent(0.26f)));
		GradQuad(dl, at(0.10f, 0.872f), at(0.46f, 0.872f), at(0.39f, 1.0f), at(0.02f, 1.0f), none, none, U32(Accent(0.10f)), U32(Accent(0.02f)));

		const ImU32 hard = U32(Accent(0.55f)), soft = U32(Accent(0.22f));
		if (headerBottom > min.y)
			FadeLine(dl, min.x, max.x, headerBottom, 1.0f, hard, soft);
		if (footerTop < max.y)
			FadeLine(dl, min.x, max.x, footerTop, 1.0f, hard, soft);
		dl->PopClipRect();
	}

	void SidebarPanel(ImDrawList* dl, const ImVec2& min, const ImVec2& max)
	{
		const float w = max.x - min.x, h = max.y - min.y;
		const ImU32 none = U32(Accent(0.0f));
		dl->AddRectFilledMultiColor(min, max, U32(Accent(0.07f)), U32(Accent(0.02f)), U32(Accent(0.08f)), U32(Accent(0.15f)));
		GradQuad(dl, ImVec2(min.x, max.y - h * 0.16f), ImVec2(min.x + w * 0.10f, max.y - h * 0.10f), ImVec2(min.x + w * 0.16f, max.y), ImVec2(min.x, max.y),
			none, none, U32(Accent(0.04f)), U32(Accent(0.42f)));
		GradQuad(dl, ImVec2(max.x, min.y + h * 0.60f), ImVec2(max.x, max.y), ImVec2(min.x + w * 0.16f, max.y), ImVec2(min.x + w * 0.16f, max.y),
			none, U32(Accent(0.09f)), U32(Accent(0.05f)), U32(Accent(0.05f)));
		dl->AddRectFilledMultiColor(ImVec2(max.x - 1.0f, min.y), max, U32(Accent(0.45f)), U32(Accent(0.45f)), U32(Accent(0.18f)), U32(Accent(0.18f)));
		dl->AddRectFilledMultiColor(min, ImVec2(min.x + 1.0f, max.y), U32(Accent(0.35f)), U32(Accent(0.35f)), U32(Accent(0.75f)), U32(Accent(0.75f)));
	}

	void RowGlow(ImDrawList* dl, const ImVec2& min, const ImVec2& max, float hover, float selected, float press)
	{
		const float s = ImClamp(selected * 0.26f + hover * 0.10f + press * 0.10f, 0.0f, 0.5f);
		if (s <= 0.0f)
			return;
		dl->AddRectFilledMultiColor(min, max, U32(Accent(s)), U32(Accent(s * 0.22f)), U32(Accent(s * 0.22f)), U32(Accent(s)));
		if (selected <= 0.0f)
			return;
		const float h = max.y - min.y;
		const float bar = ImMax(2.0f, ImTrunc(h * 0.08f));
		const ImU32 glow = U32(Accent(0.55f * selected)), none = U32(Accent(0.0f));
		dl->AddRectFilledMultiColor(ImVec2(min.x + bar, min.y), ImVec2(min.x + bar + h * 0.55f, max.y), glow, none, none, glow);
		dl->AddRectFilled(min, ImVec2(min.x + bar, max.y), U32(White(selected)));
	}

	float Brand(ImDrawList* dl, const ImVec2& pos, float height, float maxWidth, const Picture& logo, const Picture& name, const char* tagline)
	{
		const ImU32 white = U32(White());
		const float em = ImGui::GetFontSize();
		float x = pos.x;
		if (logo.texture && logo.size.y > 0.0f) {
			const float lw = height * logo.size.x / logo.size.y;
			dl->AddImage(logo.texture, ImVec2(x, pos.y), ImVec2(x + lw, pos.y + height), ImVec2(0, 0), ImVec2(1, 1), white);
			x += lw + height * 0.20f;
			VerticalRule(dl, ImTrunc(x), pos.y + height * 0.08f, pos.y + height * 0.92f);
			x += height * 0.30f;
		}
		const float nh = height * 0.64f, ny = pos.y + height * 0.16f;
		if (name.texture && name.size.y > 0.0f) {
			const float nw = nh * name.size.x / name.size.y;
			dl->AddImage(name.texture, ImVec2(x, ny), ImVec2(x + nw, ny + nh), ImVec2(0, 0), ImVec2(1, 1), white);
			x += nw;
		} else {
			x += SpacedText(dl, ImGui::GetFont(), nh * 0.6f, ImVec2(x, ny + nh * 0.2f), white, "AURALIS", em * 0.1f);
		}
		const float track = em * 0.24f;
		const float tw = SpacedText(nullptr, ImGui::GetFont(), em, pos, 0, tagline, track);
		const float gap = height * 0.14f;
		if (x + gap * 2.0f + tw <= pos.x + maxWidth) {
			x += gap;
			VerticalRule(dl, ImTrunc(x), ny + nh * 0.22f, ny + nh * 0.78f);
			x += gap;
			SpacedText(dl, ImGui::GetFont(), em, ImVec2(ImTrunc(x), ImTrunc(ny + (nh - em) * 0.5f)), white, tagline, track);
			x += tw;
		}
		return x - pos.x;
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

	float SlantButtonWidth(const char* label)
	{
		const float em = ImGui::GetFontSize();
		return ImTrunc(ImGui::CalcTextSize(label, nullptr, true).x + em * 4.6f);
	}

	bool SlantButton(const char* label, const IconFn& icon, bool gold, bool flash, float width)
	{
		ImGuiWindow* window = ImGui::GetCurrentWindow();
		if (window->SkipItems)
			return false;
		const float em = ImGui::GetFontSize();
		const float h = ImTrunc(em * 2.0f);
		const bool iconOnly = width > 0.0f && width < SlantButtonWidth(label);
		const ImVec2 pos = window->DC.CursorPos;
		const ImRect bb(pos, ImVec2(pos.x + (width > 0.0f ? width : SlantButtonWidth(label)), pos.y + h));
		const ImGuiID id = window->GetID(label);
		ImGui::ItemSize(bb.GetSize(), (h - em) * 0.5f);
		if (!ImGui::ItemAdd(bb, id))
			return false;
		bool hovered = false, held = false;
		const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
		if (hovered)
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

		const float lit = ImMax(Glide(id, hovered ? 1.0f : 0.0f, 18.0f), flash ? 1.0f : 0.0f);
		const float lean = h * 0.42f;
		const ImVec2 p[4] = { ImVec2(bb.Min.x + lean, bb.Min.y + 0.5f), ImVec2(bb.Max.x, bb.Min.y + 0.5f), ImVec2(bb.Max.x - lean, bb.Max.y - 0.5f), ImVec2(bb.Min.x, bb.Max.y - 0.5f) };
		const ImVec4 tone = gold ? kGold : Accent();
		ImDrawList* dl = window->DrawList;
		const ImVec4 base(0.02f, 0.025f, 0.035f, 0.92f);
		const ImVec4 hot = Mix(base, ImVec4(tone.x * 0.45f, tone.y * 0.45f, tone.z * 0.45f, 0.95f), (gold ? 0.42f : 0.18f) + lit * 0.35f + (held ? 0.2f : 0.0f));
		GradQuad(dl, p[0], p[1], p[2], p[3], U32(base), U32(base), U32(hot), U32(hot));
		if (gold || lit > 0.0f)
			for (int i = 3; i > 0; --i)
				dl->AddPolyline(p, 4, U32(ImVec4(tone.x, tone.y, tone.z, (gold ? 0.12f : 0.0f) + lit * 0.07f)), ImDrawFlags_Closed, 1.5f + i * 2.5f);
		dl->AddPolyline(p, 4, U32(ImVec4(tone.x, tone.y, tone.z, gold ? 1.0f : 0.55f + lit * 0.45f)), ImDrawFlags_Closed, gold ? 2.0f : 1.2f);
		ImGui::RenderNavCursor(bb, id);

		const char* end = ImGui::FindRenderedTextEnd(label);
		const float tw = ImGui::CalcTextSize(label, end).x;
		const ImU32 ink = U32(gold ? kGold : White());
		const float content = em * 1.1f + (iconOnly ? 0.0f : em * 0.6f + tw);
		float x = ImTrunc(bb.Min.x + (bb.GetWidth() - content) * 0.5f);
		if (icon)
			icon(dl, ImVec2(x, ImTrunc(bb.Min.y + (h - em * 1.1f) * 0.5f)), em * 1.1f, ink);
		if (!iconOnly)
			dl->AddText(ImVec2(x + em * 1.7f, ImTrunc(bb.Min.y + (h - ImGui::GetTextLineHeight()) * 0.5f)), ink, label, end);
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
		const Row row = PlanRow(window, id, label, 0.0f);
		const float w = ImGui::CalcItemWidth();
		const ImU32 marker = (g.NextItemData.HasFlags & ImGuiNextItemDataFlags_HasColorMarker) ? g.NextItemData.ColorMarker : 0;
		const ImVec2 pos = window->DC.CursorPos;
		const float h = ImGui::GetFrameHeight();
		const ImVec2 labelSize = ImGui::CalcTextSize(label, nullptr, true);

		ImRect frame(pos, ImVec2(pos.x + w, pos.y + h));
		ImRect total(frame.Min, ImVec2(frame.Max.x + (labelSize.x > 0.0f ? style.ItemInnerSpacing.x + labelSize.x : 0.0f), frame.Max.y));
		if (row.on) {
			frame = ImRect(ImVec2(row.controlX, pos.y), ImVec2(pos.x + row.width, pos.y + h));
			total = ImRect(pos, frame.Max);
		}
		const bool canType = !(flags & ImGuiSliderFlags_NoInput);
		ImGui::ItemSize(total, style.FramePadding.y);
		if (row.on)
			RememberRow(window, id);
		if (!ImGui::ItemAdd(total, id, &frame, canType ? ImGuiItemFlags_Inputable : 0))
			return false;
		if (!format)
			format = ImGui::DataTypeGetInfo(type)->PrintFmt;

		char text[64];
		const char* textEnd = text + ImGui::DataTypeFormatString(text, IM_COUNTOF(text), type, data, format);
		const float valueW = ImGui::CalcTextSize(text, textEnd).x;
		const bool tiny = !row.on && frame.GetWidth() < valueW + em * 4.5f;
		ImRect track = frame;
		if (!tiny)
			track.Max.x = frame.Max.x - ImTrunc(ImMax(valueW + em * 0.7f, row.on ? em * 5.5f : em * 3.2f));
		if (!tiny && track.GetWidth() < em * 2.0f)
			track = frame;

		const bool hovered = ImGui::ItemHoverable(frame, id, g.LastItemData.ItemFlags);
		bool typing = canType && ImGui::TempInputIsActive(id);
		if (!typing) {
			const bool clicked = hovered && ImGui::IsMouseClicked(0, ImGuiInputFlags_None, id);
			const bool activate = clicked || g.NavActivateId == id;
			if (activate && clicked)
				ImGui::SetKeyOwner(ImGuiKey_MouseLeft, id);
			const bool onValue = clicked && !tiny && g.IO.MousePos.x > track.Max.x + em * 0.5f;
			if (activate && canType && ((clicked && g.IO.KeyCtrl) || onValue || (g.NavActivateId == id && (g.NavActivateFlags & ImGuiActivateFlags_PreferInput))))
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
			ImGui::RenderText(ImVec2(pos.x, textY), label);
		if (typing) {
			const bool clamp = (flags & ImGuiSliderFlags_ClampOnInput) != 0;
			if (row.on)
				ImGui::PushClipRect(frame.Min, frame.Max, true);
			const bool changed = ImGui::TempInputScalar(frame, id, label, type, data, format, clamp ? min : nullptr, clamp ? max : nullptr);
			if (row.on)
				ImGui::PopClipRect();
			return changed;
		}

		const float knob = ImTrunc(h * 0.27f);
		ImRect grab;
		ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, knob * 2.0f);
		const bool changed = ImGui::SliderBehavior(track, id, type, data, min, max, format, flags, &grab);
		ImGui::PopStyleVar();
		if (changed) {
			ImGui::MarkItemEdited(id);
			textEnd = text + ImGui::DataTypeFormatString(text, IM_COUNTOF(text), type, data, format);
		}

		const bool active = g.ActiveId == id;
		const float span = ImMax(1.0f, track.GetWidth());
		const float target = grab.Max.x > grab.Min.x ? ((grab.Min.x + grab.Max.x) * 0.5f - track.Min.x) / span : 0.0f;
		const float knobX = track.Min.x + span * ImSaturate(Glide(id, target, active ? 50.0f : 22.0f));
		const float lit = Glide(id + 1, hovered || active ? 1.0f : 0.0f, 18.0f);

		const float midY = ImTrunc((frame.Min.y + frame.Max.y) * 0.5f);
		const float half = ImMax(3.0f, ImTrunc(h * (tiny ? 0.36f : 0.19f)));
		const ImVec2 t0(track.Min.x, midY - half), t1(track.Max.x, midY + half);
		const float round = ImMin(half, 4.0f);
		dl->AddRectFilled(t0, t1, ImGui::GetColorU32(ImGuiCol_FrameBg), round);
		const ImVec4 a = Accent();
		dl->AddRectFilled(t0, ImVec2(ImMin(t0.x + round * 2.0f, knobX), t1.y), U32(ImVec4(a.x * 0.26f, a.y * 0.26f, a.z * 0.28f, 1.0f)), round, ImDrawFlags_RoundCornersLeft);
		if (knobX > t0.x + round) {
			const ImU32 dark = U32(ImVec4(a.x * 0.26f, a.y * 0.26f, a.z * 0.28f, 1.0f)), bright = U32(Mix(a, ImVec4(1, 1, 1, 1), lit * 0.2f));
			dl->AddRectFilledMultiColor(ImVec2(t0.x + round, t0.y), ImVec2(knobX, t1.y), dark, bright, bright, dark);
		}
		dl->AddRect(t0, t1, U32(Accent(0.22f + lit * 0.3f)), round);
		if (marker)
			dl->AddRectFilled(t0, ImVec2(t0.x + ImMax(2.0f, round * 0.8f), t1.y), ImGui::GetColorU32(marker), round, ImDrawFlags_RoundCornersLeft);
		if (!tiny)
			Ring(dl, ImVec2(knobX, midY), knob, active ? 1.0f : lit * 0.6f);
		ImGui::RenderNavCursor(frame, id);

		const float shownW = ImGui::CalcTextSize(text, textEnd).x;
		if (tiny)
			ImGui::RenderTextClipped(frame.Min, frame.Max, text, textEnd, nullptr, ImVec2(0.5f, 0.5f));
		else
			ImGui::RenderTextClipped(ImVec2(ImMax(track.Max.x, frame.Max.x - shownW), frame.Min.y), frame.Max, text, textEnd, nullptr, ImVec2(1.0f, 0.5f));
		if (!row.on && labelSize.x > 0.0f)
			ImGui::RenderText(ImVec2(frame.Max.x + style.ItemInnerSpacing.x, textY), label);
		return changed;
	}

	void Pill(ImDrawList* dl, const ImVec2& p0, const ImVec2& p1, float on, float lit, bool words)
	{
		const float ph = p1.y - p0.y, pillW = p1.x - p0.x;
		dl->AddRectFilled(p0, p1, U32(Mix(ImVec4(0.03f, 0.035f, 0.045f, 0.95f), Accent(0.95f), 0.06f + on * 0.16f + lit * 0.05f)), ph * 0.5f);
		dl->AddRect(p0, p1, U32(Accent(0.30f + on * 0.35f + lit * 0.25f)), ph * 0.5f, 0, 1.2f);
		const float r = ph * 0.40f;
		const float kx = p0.x + ph * 0.5f + (pillW - ph) * on;
		const ImVec2 kc(kx, (p0.y + p1.y) * 0.5f);
		const ImVec4 rest = Mix(ImVec4(0.28f, 0.30f, 0.33f, 1.0f), ImVec4(0.5f, 0.53f, 0.57f, 1.0f), lit);
		if (on < 1.0f)
			dl->AddCircleFilled(kc, r, U32(ImVec4(rest.x, rest.y, rest.z, 1.0f - on)));
		if (on > 0.0f) {
			for (int i = 3; i > 0; --i)
				dl->AddCircleFilled(kc, r + r * 0.22f * i, U32(Accent(0.13f * on)));
			dl->AddCircleFilled(kc, r, U32(White(on)));
			dl->AddCircleFilled(kc, r * 0.70f, U32(Accent(on)));
		}
		if (words) {
			const char* word = on > 0.5f ? "ON" : "OFF";
			const float size = ImGui::GetFontSize() * 0.88f;
			const ImVec2 ws = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, word);
			const float room0 = on > 0.5f ? p0.x + ph * 0.3f : p0.x + ph, room1 = on > 0.5f ? p1.x - ph : p1.x - ph * 0.3f;
			dl->AddText(ImGui::GetFont(), size, ImVec2(ImTrunc((room0 + room1 - ws.x) * 0.5f), ImTrunc((p0.y + p1.y - ws.y) * 0.5f)), on > 0.5f ? U32(White()) : ImGui::GetColorU32(ImGuiCol_TextDisabled), word);
		}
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
		const float h = ImGui::GetFrameHeight();
		const float wide = ImTrunc(g.FontSize * 4.4f);
		const Row row = PlanRow(window, id, label, wide);
		const float pillW = row.on ? wide : ImTrunc(h * 1.75f);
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
		const float ph = ImTrunc(h * (row.on ? 0.92f : 0.74f));
		const ImVec2 p0(row.on ? row.controlX : pos.x, ImTrunc(pos.y + (h - ph) * 0.5f));
		const ImVec2 p1(p0.x + pillW, p0.y + ph);
		Pill(window->DrawList, p0, p1, on, lit, row.on);
		ImGui::RenderNavCursor(total, id);
		ImGui::RenderText(ImVec2(row.on ? pos.x : p1.x + style.ItemInnerSpacing.x, pos.y + style.FramePadding.y), label);
		return pressed;
	}

	bool BeginCombo(BeginComboFn real, const char* label, const char* preview, ImGuiComboFlags flags)
	{
		ImGuiContext& g = *ImGui::GetCurrentContext();
		ImGuiWindow* window = ImGui::GetCurrentWindow();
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

		bool hovered = false, held = false;
		const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
		const ImGuiID popup = ImHashStr("##ComboPopup", 0, id);
		bool open = ImGui::IsPopupOpen(popup, ImGuiPopupFlags_None);
		if (pressed && !open) {
			ImGui::OpenPopupEx(popup, ImGuiPopupFlags_None);
			open = true;
		}

		const float lit = Glide(id, hovered || open ? 1.0f : 0.0f, 18.0f);
		ImDrawList* dl = window->DrawList;
		dl->AddRectFilledMultiColor(bb.Min, bb.Max, U32(Accent(0.02f + lit * 0.03f)), U32(Accent(0.10f + lit * 0.12f)), U32(Accent(0.10f + lit * 0.12f)), U32(Accent(0.02f + lit * 0.03f)));
		FadeLine(dl, bb.Min.x, bb.Max.x, bb.Max.y - 1.0f, 1.0f, U32(Accent(0.08f + lit * 0.2f)), U32(Accent(0.45f + lit * 0.5f)));
		const float s = h * 0.15f;
		const ImVec2 c(bb.Max.x - h * 0.5f, (bb.Min.y + bb.Max.y) * 0.5f);
		dl->AddTriangleFilled(ImVec2(c.x - s * 1.3f, c.y - s * 0.7f), ImVec2(c.x + s * 1.3f, c.y - s * 0.7f), ImVec2(c.x, c.y + s * 0.9f), U32(Mix(Accent(), White(), lit)));
		ImGui::RenderNavCursor(bb, id);
		if (preview) {
			const ImVec2 t0(bb.Min.x + style.FramePadding.x, bb.Min.y + style.FramePadding.y), t1(bb.Max.x - h, bb.Max.y);
			const bool fits = ImGui::CalcTextSize(preview, nullptr, true).x <= t1.x - t0.x;
			ImGui::RenderTextClipped(t0, t1, preview, nullptr, nullptr, ImVec2(fits ? 1.0f : 0.0f, 0.0f));
		}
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
		const float size = em * 1.06f;
		const ImVec2 pos = window->DC.CursorPos;
		const float right = window->WorkRect.Max.x;
		float track = em * 0.15f;
		float w = SpacedText(nullptr, g.Font, size, pos, 0, label, track);
		if (w <= 0.0f || g.CurrentTable) {
			real(label);
			return;
		}
		if (pos.x + w > right)
			w = SpacedText(nullptr, g.Font, size, pos, 0, label, track = 0.0f);
		const float h = ImTrunc(size * 1.9f);
		const ImRect bb(pos, ImVec2(ImMax(right, pos.x + 1.0f), pos.y + h));
		ImGui::ItemSize(ImVec2(w, h), (h - size) * 0.5f);
		if (!ImGui::ItemAdd(bb, 0))
			return;
		window->DC.CursorPosPrevLine.x = pos.x + w;
		const float y = ImTrunc(pos.y + (h - size) * 0.62f);
		SpacedText(window->DrawList, g.Font, size, ImVec2(pos.x, y), U32(White()), label, track);
		FadeLine(window->DrawList, pos.x + w + em * 0.9f, right, ImTrunc(y + size * 0.52f), 1.0f, U32(Accent(0.75f)), U32(Accent(0.0f)));
	}
}
