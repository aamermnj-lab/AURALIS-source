#pragma once

#include <imgui.h>

struct ImGuiWindow;

// Diablo edit: the AURALIS look, only imgui in here so it can be drawn outside the game too
namespace Auralis
{
	using SliderFn = bool (*)(const char*, ImGuiDataType, void*, const void*, const void*, const char*, ImGuiSliderFlags);
	using CheckboxFn = bool (*)(const char*, bool*);
	using BeginComboFn = bool (*)(const char*, const char*, ImGuiComboFlags);
	using SeparatorTextFn = void (*)(const char*);

	void BeginMenu(ImGuiWindow* window, bool reducedMotion, float speed);

	void RowGlow(ImDrawList* dl, const ImVec2& min, const ImVec2& max, float hover, float selected, float press);
	void FadeLine(ImDrawList* dl, float x0, float x1, float y, float thickness, ImU32 left, ImU32 right);

	float SpacedText(ImDrawList* dl, ImFont* font, float size, const ImVec2& pos, ImU32 color, const char* text, float tracking, bool upper = true);

	struct Picture
	{
		ImTextureID texture = 0;
		ImVec2 size{ 0.0f, 0.0f };
	};

	struct Shell
	{
		float k = 1.0f;
		ImVec2 min, max, centre;
		ImVec2 listMin, listMax;
		ImVec2 pageMin, pageMax;
		bool panel = false;
	};

	Shell MeasureShell(const ImVec2& min, const ImVec2& max, bool wide, bool panel = false);
	void Veil(ImDrawList* dl, const Shell& s);
	void SunDial(ImDrawList* dl, const Shell& s, const Picture& sun, const Picture& name, int current);
	int Orbit(const Shell& s, const char* const* names, int count, int current);
	float OrbitRowHeight();
	bool OrbitRow(const char* label, bool selected, const ImVec4& color, bool selectOnNav);

	void AboutCard(const Picture& picture, const char* title, const char* body, const char* quote, float width);

	float PillButtonWidth(const char* label, bool gold);
	bool PillButton(const char* label, bool gold, bool flash);

	bool Slider(SliderFn real, const char* label, ImGuiDataType type, void* data, const void* min, const void* max, const char* format, ImGuiSliderFlags flags);
	void Moon(ImDrawList* dl, const ImVec2& c, float r, float on, float lit);
	bool Toggle(CheckboxFn real, const char* label, bool* value);
	void OfferSteps(const char* const* names, int count, int current);
	bool FinishSteps(int* current, bool changed);
	bool BeginCombo(BeginComboFn real, const char* label, const char* preview, ImGuiComboFlags flags);
	void SectionTitle(SeparatorTextFn real, const char* label);

	void NoteSameLine();
	void NoteGutter();
	float ToggleLabelInset();
	bool LastToggleWasRow();
}
