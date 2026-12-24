#include "MenuHeaderRenderer.h"

#include <imgui.h>
#include <imgui_internal.h>

#include "AuralisArt.h"
#include "AuralisSkin.h"
#include "Fonts.h"
#include "Globals.h"
#include "I18n/I18n.h"
#include "Menu.h"
#include "Plugin.h"
#include "ShaderCache.h"
#include "State.h"
#include "ThemeManager.h"
#include "Util.h"
#include "Utils/UI.h"
#include "Utils/VectorIcons.h"

namespace
{
	constexpr float kUnsavedDotRatio = 0.22f;
	constexpr float kCommandGroupGapRatio = 3.0f;

	// Diablo edit: no window frame, the sun and the orbit carry the menu
	Auralis::Shell g_shell;

	bool WindowButton(const char* id, Util::Icons::Kind kind, float& right, float y, const char* tip)
	{
		right -= ImGui::GetFrameHeight();
		ImGui::SetCursorScreenPos(ImVec2(right, y));
		ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32_BLACK_TRANS);
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32_BLACK_TRANS);
		const bool pressed = Util::Icons::IconButton(id, kind);
		ImGui::PopStyleColor(2);
		if (auto _tt = Util::HoverTooltipWrapper())
			ImGui::Text("%s", tip);
		right -= ImGui::GetStyle().ItemInnerSpacing.x;
		return pressed;
	}
}

Auralis::Shell MenuHeaderRenderer::RenderFrame(bool wide, int group)
{
	auto* menu = globals::menu;
	ImGuiWindow* window = ImGui::GetCurrentWindow();
	Auralis::BeginMenu(window, menu->GetSettings().ReduceUIAnimations, menu->GetSettings().AnimationSpeed);

	g_shell = Auralis::MeasureShell(window->Pos, ImVec2(window->Pos.x + window->Size.x, window->Pos.y + window->Size.y), wide, !menu->IsFullScreen());
	const auto& s = g_shell;
	auto* dl = ImGui::GetWindowDrawList();
	Auralis::Veil(dl, s);
	Auralis::SunDial(dl, s, Auralis::Sun(), Auralis::HeaderName(), group);

	{
		MenuFonts::FontRoleGuard versionFont(Menu::FontRole::Subtext);
		ImGui::SetCursorScreenPos(ImVec2(s.min.x + 46.0f * s.k, s.max.y - 46.0f * s.k));
		const auto version = std::format("v{}", Util::GetFormattedVersion(Plugin::VERSION));
		Util::TextUnformattedDisabled(version.c_str());
		if (auto _tt = Util::HoverTooltipWrapper())
			ImGui::Text("%s", Util::GetBuildLabel().c_str());
	}

	float x = s.panel ? s.max.x - 18.0f * s.k : s.pageMax.x;
	const float y = s.min.y + (s.panel ? 14.0f : 22.0f) * s.k;
	if (WindowButton("##CloseMenu", Util::Icons::Kind::Close, x, y, T("menu.close_tooltip", "Close the menu (Esc).")))
		menu->Close();
	if (s.panel) {
		if (WindowButton("##FullMenu", Util::Icons::Kind::Maximize, x, y, T("menu.full_screen_tooltip", "Fill the screen.")))
			menu->SetFullScreen(true);
	} else if (WindowButton("##WindowMenu", Util::Icons::Kind::Restore, x, y, T("menu.window_tooltip", "Back to a window you can move and resize.")))
		menu->SetFullScreen(false);
	if (WindowButton("##MinimizeMenu", Util::Icons::Kind::Minimize, x, y, T("menu.minimize_tooltip", "Shrink the menu to a small bar.")))
		menu->SetMinimized(true);
	return g_shell;
}

void MenuHeaderRenderer::RenderMinimized()
{
	auto* menu = globals::menu;
	ImGuiWindow* window = ImGui::GetCurrentWindow();
	const float em = ImGui::GetFontSize();
	const ImVec2 min = window->Pos, max(min.x + window->Size.x, min.y + window->Size.y);
	auto* dl = window->DrawList;
	dl->AddRectFilled(min, max, ImGui::GetColorU32(IM_COL32(3, 5, 7, 244)), em * 0.5f);
	dl->AddRect(ImVec2(min.x + 0.5f, min.y + 0.5f), ImVec2(max.x - 0.5f, max.y - 0.5f), ImGui::GetColorU32(ImGuiCol_Border), em * 0.5f, 0, 1.0f);

	const auto& name = Auralis::HeaderName();
	if (name.texture && name.size.y > 0.0f) {
		const float h = em * 1.7f;
		const ImVec2 p(min.x + em * 0.8f, (min.y + max.y - h) * 0.5f);
		dl->AddImage(name.texture, p, ImVec2(p.x + h * name.size.x / name.size.y, p.y + h), ImVec2(0, 0), ImVec2(1, 1), ImGui::GetColorU32(IM_COL32_WHITE));
	}

	float x = max.x - em * 0.5f;
	const float y = (min.y + max.y - ImGui::GetFrameHeight()) * 0.5f;
	if (WindowButton("##CloseMenu", Util::Icons::Kind::Close, x, y, T("menu.close_tooltip", "Close the menu (Esc).")))
		menu->Close();
	const bool twice = ImGui::IsWindowHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
	if (WindowButton("##RestoreMenu", Util::Icons::Kind::Maximize, x, y, T("menu.restore_tooltip", "Open the menu again.")) || twice)
		menu->SetMinimized(false);
}

void MenuHeaderRenderer::RenderStatusBar()
{
	auto* menu = globals::menu;
	auto shaderCache = globals::shaderCache;
	if (!menu || !shaderCache)
		return;

	const auto& style = ImGui::GetStyle();
	const auto& s = g_shell;
	const float em = ImGui::GetFontSize();
	const float left = s.pageMin.x;
	const float right = s.pageMax.x;
	const float buttonY = ImTrunc(s.pageMax.y + 14.0f * s.k);
	const float middle = ImTrunc(s.max.y - 32.0f * s.k);
	auto* i18n = I18n::GetSingleton();

	const bool dirty = menu->HasUnsavedChanges();
	const char* saveLabel = T("menu.save_settings", "Save Settings");
	const char* revertLabel = T("menu.revert_settings", "Revert");
	const char* clearCacheLabel = T("menu.clear_shader_cache", "Clear Shader Cache");
	const float saveX = right - Auralis::PillButtonWidth(saveLabel, true) - em * 0.4f;

	ImGui::SetCursorScreenPos(ImVec2(left, buttonY));
	if (Auralis::PillButton(clearCacheLabel, false, false))
		Util::RequestClearShaderCacheConfirmation();
	if (auto _tt = Util::HoverTooltipWrapper()) {
		ImGui::Text("%s", T("menu.clear_shader_cache_tooltip",
							  "Clears the shader cache and disk cache (if enabled). "
							  "The Shader Cache is the collection of compiled shaders which replace the vanilla shaders at runtime. "
							  "The Disk Cache is a collection of compiled shaders on disk. "
							  "Clearing will mean that shaders are recompiled only when the game re-encounters them."));
	}

	ImGui::SetCursorScreenPos(ImVec2(left + Auralis::PillButtonWidth(clearCacheLabel, false) + em * 0.8f, buttonY));
	if (Auralis::PillButton(revertLabel, false, false))
		Util::RequestRestoreSavedSettingsConfirmation();
	if (auto _tt = Util::HoverTooltipWrapper())
		ImGui::Text("%s", T("menu.revert_settings_tooltip", "Discard unsaved changes and reload your saved settings."));

	ImGui::SetCursorScreenPos(ImVec2(saveX, buttonY));
	if (Auralis::PillButton(saveLabel, true, Util::IsButtonFlashing(saveLabel, 200))) {
		Util::NotifyButtonFlash(saveLabel);
		menu->SaveSettings();
	}
	if (auto _tt = Util::HoverTooltipWrapper())
		ImGui::Text("%s", T("menu.save_settings_tooltip", "Save all settings so they are kept after the game restarts.\nShortcut: Ctrl+S"));

	MenuFonts::FontRoleGuard fontGuard(Menu::FontRole::Subtext);
	float rightEdge = right;
	const float textY = ImTrunc(middle - ImGui::GetFrameHeight() * 0.5f);
	const float rowStartX = left + em * 0.5f;
	if (dirty) {
		const char* unsavedLabel = T("menu.unsaved_changes", "Unsaved changes");
		const float dot = ImGui::GetFontSize() * kUnsavedDotRatio;
		const float width = dot * 2.0f + style.ItemInnerSpacing.x * 2.0f + ImGui::CalcTextSize(unsavedLabel).x;
		const bool words = rightEdge - width > rowStartX;
		rightEdge -= words ? width : dot * 2.0f;
		ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(rightEdge + dot, middle), dot, ImGui::GetColorU32(Util::Colors::GetWarning()));
		if (words) {
			ImGui::SetCursorScreenPos(ImVec2(rightEdge + dot * 2.0f + style.ItemInnerSpacing.x * 2.0f, textY));
			ImGui::AlignTextToFramePadding();
			Util::Text::Warning("%s", unsavedLabel);
			if (auto _tt = Util::HoverTooltipWrapper()) {
				ImGui::Text("%s", T("menu.unsaved_changes_tooltip",
									  "Your changes are already active, but they are lost when the game closes.\n"
									  "Save Settings keeps them. Revert returns to your saved settings."));
			}
		}
		rightEdge -= em;
	}
	if (!menu->GetTheme().ShowFooter || rightEdge - rowStartX < em * 4.0f)
		return;

	float leftEnd = rowStartX;
	ImGui::PushClipRect(ImVec2(rowStartX, s.pageMax.y), ImVec2(rightEdge, s.max.y), true);
	const struct ClipScope
	{
		~ClipScope() { ImGui::PopClipRect(); }
	} clipScope;
	ImGui::SetCursorScreenPos(ImVec2(rowStartX, textY));
	ImGui::Dummy(ImVec2(0.0f, ImGui::GetFrameHeight()));
	ImGui::SameLine(0.0f, 0.0f);
	ImGui::AlignTextToFramePadding();
	if (!shaderCache->IsEnabled()) {
		const auto text = i18n->Format("menu.status.effects_off", { { "key", Util::Input::KeyIdToString(menu->GetSettings().EffectToggleKey) } },
			"Effects are turned off. Press {key} to turn them back on.");
		Util::Text::Warning("%s", text.c_str());
		leftEnd = ImGui::GetItemRectMax().x;
	} else if (shaderCache->IsCompiling()) {
		const auto text = i18n->Format("menu.status.compiling",
			{ { "done", std::to_string(shaderCache->GetCompletedTasks()) }, { "total", std::to_string(shaderCache->GetTotalTasks()) } },
			"Compiling shaders {done}/{total}");
		Util::Text::Info("%s", text.c_str());
		leftEnd = ImGui::GetItemRectMax().x;
	} else if (const auto completed = shaderCache->GetCompletedTasks(); completed > 0) {
		const auto text = i18n->Format("menu.status.shaders_ready", { { "count", std::to_string(completed) } }, "{count} shaders ready");
		Util::TextUnformattedDisabled(text.c_str());
		leftEnd = ImGui::GetItemRectMax().x;
	}

	if (const auto failed = shaderCache->GetFailedTasks(); failed > 0) {
		ImGui::SameLine(0.0f, style.ItemSpacing.x * kCommandGroupGapRatio);
		const auto text = i18n->Format("menu.status.shaders_failed", { { "count", std::to_string(failed) } }, "{count} failed");
		Util::Text::Error("%s", text.c_str());
		ImGui::SameLine();
		if (Util::Button(shaderCache->IsHideErrors() ? T("menu.status.show_error", "Show Error") : T("menu.status.hide_error", "Hide Error")))
			shaderCache->ToggleErrorMessages();
		if (auto _tt = Util::HoverTooltipWrapper()) {
			ImGui::Text("%s", T("menu.toggle_error_message_tooltip",
								  "Hide or show the shader failure message. "
								  "Your installation is broken and will likely see errors in game. "
								  "Please double check you have updated all features and that your load order is correct. "
								  "See the log for details."));
		}
		leftEnd = ImGui::GetItemRectMax().x;
	}

	struct Hint
	{
		const char* key;
		const char* action;
	};
	const Hint hints[] = {
		{ "Ctrl+S", T("menu.status.hint_save", "Save") },
		{ "Ctrl+F", T("menu.status.hint_search", "Search") },
		{ "Esc", T("menu.status.hint_close", "Close") },
	};
	const float hintGap = style.ItemSpacing.x * kCommandGroupGapRatio;
	float hintsWidth = 0.0f;
	for (const auto& hint : hints)
		hintsWidth += ImGui::CalcTextSize(hint.key).x + style.ItemInnerSpacing.x + ImGui::CalcTextSize(hint.action).x + hintGap;
	hintsWidth -= hintGap;

	const float hintsX = rightEdge - hintsWidth;
	if (hintsX < leftEnd + hintGap)
		return;

	ImGui::SameLine();
	ImGui::SetCursorScreenPos(ImVec2(hintsX, textY));
	ImGui::AlignTextToFramePadding();
	for (size_t i = 0; i < std::size(hints); ++i) {
		if (i > 0)
			ImGui::SameLine(0.0f, hintGap);
		ImGui::TextUnformatted(hints[i].key);
		ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
		Util::TextUnformattedDisabled(hints[i].action);
	}
}
