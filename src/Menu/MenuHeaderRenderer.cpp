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

	// Diablo edit: mockup header and footer, sizes in font heights
	constexpr float kHeaderEm = 8.2f;
	constexpr float kHeaderMaxShare = 0.21f;
	constexpr float kFooterEm = 4.4f;
	float g_footerTop = 0.0f;

	Auralis::IconFn IconOf(Util::Icons::Kind kind)
	{
		return [kind](ImDrawList* dl, ImVec2 pos, float size, ImU32 color) { Util::Icons::Draw(dl, kind, pos, size, color); };
	}

	void RenderWindowControls(Menu* menu)
	{
		const bool sidePanel = menu->IsSidePanelLayout();
		if (Util::Icons::IconButton("##MenuLayout", sidePanel ? Util::Icons::Kind::Centered : Util::Icons::Kind::SidePanel))
			menu->SetSidePanelLayout(!sidePanel);
		if (auto _tt = Util::HoverTooltipWrapper()) {
			ImGui::Text("%s", sidePanel ? T("menu.layout_centered_tooltip", "Center the menu on screen.") :
			                              T("menu.layout_side_panel_tooltip", "Dock the menu to the edge of the screen so the game stays visible while you adjust settings."));
		}

		ImGui::SameLine();
		if (Util::Icons::IconButton("##CloseMenu", Util::Icons::Kind::Close))
			menu->Close();
		if (auto _tt = Util::HoverTooltipWrapper())
			ImGui::Text("%s", T("menu.close_tooltip", "Close the menu (Esc)."));
	}
}

void MenuHeaderRenderer::RenderHeader(bool isDocked)
{
	auto* menu = globals::menu;
	if (!menu) {
		logger::error("MenuHeaderRenderer::RenderHeader: globals::menu is null, cannot render header");
		return;
	}

	ImGuiWindow* window = ImGui::GetCurrentWindow();
	Auralis::BeginMenu(window, menu->GetSettings().ReduceUIAnimations, menu->GetSettings().AnimationSpeed);

	const auto& style = ImGui::GetStyle();
	const float em = ImGui::GetFontSize();
	const ImVec2 rowOrigin = ImGui::GetCursorScreenPos();
	const float right = rowOrigin.x + ImGui::GetContentRegionAvail().x;
	const ImVec2 winMin = window->Pos;
	const ImVec2 winMax(winMin.x + window->Size.x, winMin.y + window->Size.y);
	g_footerTop = ImTrunc(rowOrigin.y + ImGui::GetContentRegionAvail().y - GetStatusBarHeight());
	auto* dl = ImGui::GetWindowDrawList();

	// Docked, the tab names the window and has its own close button
	if (isDocked) {
		Auralis::Backdrop(dl, ImVec2(winMin.x, rowOrigin.y - style.WindowPadding.y), winMax, winMin.y, g_footerTop);
		return;
	}

	const float frame = ImGui::GetFrameHeight();
	const float controls = frame * 2.0f + style.ItemSpacing.x;
	const float brandWidth = right - rowOrigin.x - controls - em * 2.0f;
	float height = ImMin(em * kHeaderEm, window->Size.y * kHeaderMaxShare);
	height = ImTrunc(ImMax(ImMin(height, brandWidth * 0.36f + em), frame * 2.0f + em));
	const float bottom = ImTrunc(winMin.y + height);

	Auralis::Backdrop(dl, winMin, winMax, bottom, g_footerTop);
	const float pad = ImTrunc(height * 0.08f);
	Auralis::Brand(dl, ImVec2(rowOrigin.x + em * 0.8f, winMin.y + pad), height - pad * 2.0f, brandWidth, Auralis::Logo(), Auralis::HeaderName(),
		T("menu.header.tagline", "Skyrim Community Shader Fork"));

	ImGui::SetCursorScreenPos(ImVec2(right - controls, rowOrigin.y));
	ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32_BLACK_TRANS);
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32_BLACK_TRANS);
	RenderWindowControls(menu);
	ImGui::PopStyleColor(2);

	const auto version = Util::GetFormattedVersion(Plugin::VERSION);
	const auto versionText = std::format("v{}", version);
	ImGui::SetCursorScreenPos(ImVec2(right - ImGui::CalcTextSize(versionText.c_str()).x - style.FramePadding.x, rowOrigin.y + frame + style.ItemSpacing.y * 0.5f));
	Util::TextUnformattedDisabled(versionText.c_str());
	if (auto _tt = Util::HoverTooltipWrapper())
		ImGui::Text("%s", Util::GetBuildLabel().c_str());

	ImGui::SetCursorScreenPos(ImVec2(rowOrigin.x, bottom + 1.0f));
	ImGui::Dummy(ImVec2(0.0f, 0.0f));
	ImGui::SetCursorScreenPos(ImVec2(rowOrigin.x, bottom + 1.0f));
}

float MenuHeaderRenderer::GetStatusBarHeight()
{
	return ImTrunc(ImGui::GetFontSize() * kFooterEm) - ImGui::GetStyle().WindowPadding.y;
}

void MenuHeaderRenderer::RenderStatusBar()
{
	auto* menu = globals::menu;
	auto shaderCache = globals::shaderCache;
	if (!menu || !shaderCache)
		return;

	const auto& style = ImGui::GetStyle();
	ImGuiWindow* window = ImGui::GetCurrentWindow();
	const float em = ImGui::GetFontSize();
	const float left = ImGui::GetCursorScreenPos().x;
	const float right = left + ImGui::GetContentRegionAvail().x;
	const float middle = ImTrunc((g_footerTop + window->Pos.y + window->Size.y) * 0.5f);
	const float buttonY = ImTrunc(middle - em);
	auto* i18n = I18n::GetSingleton();

	const bool dirty = menu->HasUnsavedChanges();
	const char* saveLabel = T("menu.save_settings", "Save Settings");
	const char* revertLabel = T("menu.revert_settings", "Revert");
	const char* clearCacheLabel = T("menu.clear_shader_cache", "Clear Shader Cache");
	const float overlap = em * 0.35f;
	const float square = em * 3.2f;
	float saveWidth = Auralis::SlantButtonWidth(saveLabel);
	float revertWidth = Auralis::SlantButtonWidth(revertLabel);
	float clearWidth = Auralis::SlantButtonWidth(clearCacheLabel);
	if (saveWidth + revertWidth + clearWidth > right - left)
		clearWidth = square;
	if (saveWidth + revertWidth + clearWidth > right - left)
		revertWidth = square;

	ImGui::SetCursorScreenPos(ImVec2(left, buttonY));
	if (Auralis::SlantButton(clearCacheLabel, IconOf(Util::Icons::Kind::Refresh), false, false, clearWidth))
		Util::RequestClearShaderCacheConfirmation();
	if (auto _tt = Util::HoverTooltipWrapper()) {
		ImGui::Text("%s", T("menu.clear_shader_cache_tooltip",
							  "Clears the shader cache and disk cache (if enabled). "
							  "The Shader Cache is the collection of compiled shaders which replace the vanilla shaders at runtime. "
							  "The Disk Cache is a collection of compiled shaders on disk. "
							  "Clearing will mean that shaders are recompiled only when the game re-encounters them."));
	}

	const float saveX = right - saveWidth;
	const float revertX = saveX - revertWidth + overlap;
	ImGui::SetCursorScreenPos(ImVec2(revertX, buttonY));
	if (Auralis::SlantButton(revertLabel, IconOf(Util::Icons::Kind::Reload), false, false, revertWidth))
		Util::RequestRestoreSavedSettingsConfirmation();
	if (auto _tt = Util::HoverTooltipWrapper())
		ImGui::Text("%s", T("menu.revert_settings_tooltip", "Discard unsaved changes and reload your saved settings."));

	ImGui::SetCursorScreenPos(ImVec2(saveX, buttonY));
	if (Auralis::SlantButton(saveLabel, IconOf(Util::Icons::Kind::Save), true, Util::IsButtonFlashing(saveLabel, 200))) {
		Util::NotifyButtonFlash(saveLabel);
		menu->SaveSettings();
	}
	if (auto _tt = Util::HoverTooltipWrapper())
		ImGui::Text("%s", T("menu.save_settings_tooltip", "Save all settings so they are kept after the game restarts.\nShortcut: Ctrl+S"));

	MenuFonts::FontRoleGuard fontGuard(Menu::FontRole::Subtext);
	float rightEdge = revertX - em;
	const float textY = ImTrunc(middle - ImGui::GetFrameHeight() * 0.5f);
	const float rowStartX = left + clearWidth + em;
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
	ImGui::PushClipRect(ImVec2(rowStartX, g_footerTop), ImVec2(rightEdge, window->Pos.y + window->Size.y), true);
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
