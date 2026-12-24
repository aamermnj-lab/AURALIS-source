#pragma once

#include <functional>
#include <imgui.h>

struct ImGuiWindow;

// Diablo edit: the AURALIS look, only imgui in here so it can be drawn outside the game too
namespace Auralis
{
	using SliderFn = bool (*)(const char*, ImGuiDataType, void*, const void*, const void*, const char*, ImGuiSliderFlags);
	using CheckboxFn = bool (*)(const char*, bool*);
	using BeginComboFn = bool (*)(const char*, const char*, ImGuiComboFlags);
	using SeparatorTextFn = void (*)(const char*);
	using IconFn = std::function<void(ImDrawList*, ImVec2, float, ImU32)>;

	void BeginMenu(ImGuiWindow* window, bool reducedMotion, float speed);

	void Backdrop(ImDrawList* dl, const ImVec2& min, const ImVec2& max, float headerBottom, float footerTop);
	void SidebarPanel(ImDrawList* dl, const ImVec2& min, const ImVec2& max);
	void RowGlow(ImDrawList* dl, const ImVec2& min, const ImVec2& max, float hover, float selected, float press);
	void FadeLine(ImDrawList* dl, float x0, float x1, float y, float thickness, ImU32 left, ImU32 right);
	void VerticalRule(ImDrawList* dl, float x, float y0, float y1);

	float SpacedText(ImDrawList* dl, ImFont* font, float size, const ImVec2& pos, ImU32 color, const char* text, float tracking, bool upper = true);

	struct Picture
	{
		ImTextureID texture = 0;
		ImVec2 size{ 0.0f, 0.0f };
	};

	float Brand(ImDrawList* dl, const ImVec2& pos, float height, float maxWidth, const Picture& logo, const Picture& name, const char* tagline);
	void AboutCard(const Picture& picture, const char* title, const char* body, const char* quote, float width);

	float SlantButtonWidth(const char* label);
	bool SlantButton(const char* label, const IconFn& icon, bool gold, bool flash, float width = 0.0f);

	bool Slider(SliderFn real, const char* label, ImGuiDataType type, void* data, const void* min, const void* max, const char* format, ImGuiSliderFlags flags);
	void Pill(ImDrawList* dl, const ImVec2& p0, const ImVec2& p1, float on, float lit, bool words);
	bool Toggle(CheckboxFn real, const char* label, bool* value);
	bool BeginCombo(BeginComboFn real, const char* label, const char* preview, ImGuiComboFlags flags);
	void SectionTitle(SeparatorTextFn real, const char* label);

	void NoteSameLine();
	void NoteGutter();
	float ToggleLabelInset();
	bool LastToggleWasRow();
}
