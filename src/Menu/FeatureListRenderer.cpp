#include "FeatureListRenderer.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <format>
#include <imgui.h>
#include <imgui_internal.h>
#include <ranges>
#include <unordered_map>
#include <unordered_set>

#include "CSEditor/Browser/BrowserWidgets.h"
#include "CSEditor/EditorWindow.h"
#include "CSEditor/SceneManager/FeatureOverwritesPanel.h"
#include "CSEditor/SceneManager/SceneSettingsManager.h"
#include "CSEditor/SceneManager/SceneWidgetInterceptor.h"
#include "Feature.h"
#include "FeatureConstraints.h"
#include "FeatureIssues.h"
#include "Features/CSEditor.h"
#include "Fonts.h"
#include "Globals.h"
#include "I18n/I18n.h"
#include "IconsTabler.h"
#include "Menu.h"
#include "Menu/AdvancedSettingsRenderer.h"
#include "Menu/AuralisArt.h"
#include "Menu/MenuHeaderRenderer.h"
#include "Menu/Icons/helpers/IconFonts.h"
#include "Menu/MenuIcons.h"
#include "Menu/PresetsPageRenderer.h"
#include "Menu/ProfilingRenderer.h"
#include "Menu/SettingReveal.h"
#include "Menu/ThemeManager.h"
#include "State.h"
#include "Util.h"
#include "Utils/SettingsCatalog.h"
#include "Utils/UI.h"
#include "Utils/UIAnim.h"
#include "Utils/VectorIcons.h"

namespace
{
	enum Orbit
	{
		kAuralis,
		kLight,
		kShadow,
		kSky,
		kWater,
		kLand,
		kSurface,
		kPeople,
		kImage,
		kOrbitCount
	};

	constexpr std::pair<std::string_view, int> kPlaces[] = {
		{ "LinearLighting", kLight }, { "Skylighting", kLight }, { "LightLimitFix", kLight }, { "LightBleedFix", kLight }, { "ImageBasedLighting", kLight }, { "InteriorSun", kLight },
		{ "VolumetricLighting", kLight }, { "RadianceCascades", kLight }, { "RadianceReflections", kLight }, { "ColoredFires", kLight },
		{ "ShadowBudget", kShadow }, { "ScreenSpaceShadows", kShadow }, { "VolumetricShadows", kShadow }, { "TerrainShadows", kShadow }, { "CloudShadows", kShadow }, { "CapsuleShadows", kShadow },
		{ "PhysicalSky", kSky }, { "ViewAtmosphere", kSky }, { "SkySync", kSky }, { "ProceduralNightSky", kSky }, { "ExponentialHeightFog", kSky }, { "ProceduralLightning", kSky },
		{ "Rainbows", kSky }, { "HeatHaze", kSky }, { "Wind", kSky },
		{ "BloodyWater", kWater }, { "WaterCustomization", kWater }, { "WaterEffects", kWater }, { "UnifiedWater", kWater }, { "WetnessEffects", kWater }, { "RainRefraction", kWater }, { "HorizonFix", kWater },
		{ "GrassLighting", kLand }, { "GrassCollision", kLand }, { "GrassOptimizations", kLand }, { "TreeWind", kLand }, { "TerrainBlending", kLand }, { "TerrainVariation", kLand }, { "TerrainHelper", kLand },
		{ "SnowCover", kLand }, { "SnowDeformation", kLand }, { "LODBlending", kLand }, { "LandscapeSeams", kLand }, { "ParticleSim", kLand },
		{ "TruePBR", kSurface }, { "ExtendedMaterials", kSurface }, { "DetailMaps", kSurface }, { "DynamicCubemaps", kSurface }, { "ExtendedTranslucency", kSurface }, { "VanillaFresnel", kSurface },
		{ "Skin", kPeople }, { "SubsurfaceScattering", kPeople }, { "HairSpecular", kPeople }, { "HairBacklighting", kPeople }, { "EyeShading", kPeople }, { "FurShells", kPeople },
		{ "PostProcessing", kImage }, { "CameraFX", kImage }, { "Upscaling", kImage }, { "HDRDisplay", kImage }, { "NightEye", kImage }, { "Effects11", kImage }, { "ReverseZ", kImage }, { "HiZOcclusion", kImage }
	};

	std::pair<int, int> FindPlace(Feature* feat)
	{
		const auto name = feat->GetShortName();
		for (int i = 0; i < static_cast<int>(std::size(kPlaces)); ++i) {
			if (kPlaces[i].first == name)
				return { kPlaces[i].second, i };
		}
		const auto category = feat->GetCategory();
		const int last = static_cast<int>(std::size(kPlaces));
		if (category == FeatureCategories::kLighting)
			return { kLight, last };
		if (category == FeatureCategories::kShadows)
			return { kShadow, last };
		if (category == FeatureCategories::kSkyAndWeather)
			return { kSky, last };
		if (category == FeatureCategories::kWater)
			return { kWater, last };
		if (category == FeatureCategories::kLandscapeAndTextures || category == FeatureCategories::kGrassAndFoliage)
			return { kLand, last };
		if (category == FeatureCategories::kMaterials)
			return { kSurface, last };
		if (category == FeatureCategories::kCharacters)
			return { kPeople, last };
		return { kImage, last };
	}

	std::pair<int, int> PlaceOf(Feature* feat)
	{
		static std::unordered_map<Feature*, std::pair<int, int>> places;
		const auto it = places.find(feat);
		return it != places.end() ? it->second : places.emplace(feat, FindPlace(feat)).first->second;
	}

	std::array<const char*, kOrbitCount> OrbitNames()
	{
		return { "Auralis", T("menu.orbit.light", "Light"), T("menu.orbit.shadow", "Shadow"), T("menu.orbit.sky", "Sky"), T("menu.orbit.water", "Water"),
			T("menu.orbit.land", "Land"), T("menu.orbit.surface", "Surface"), T("menu.orbit.people", "People"), T("menu.orbit.image", "Image") };
	}

	int g_orbit = kAuralis;
	std::string g_orbitKey;

	// Diablo edit: AURALIS home page, names come from the git history
	constexpr const char* kThanksNames[] = {
		"doodlum", "Alan Tse", "Skrubby Skrub In A Shrub", "InTheBottle", "Jiaye", "Pentalimbed", "davo0411", "Kuzey Gök", "Anthony", "Dlizzio", "Bruce",
		"FlayaN", "Tim Butler", "Ilya Perapechka", "soda", "TheRiverwoodModder", "ThePagi", "Dawntic", "Hakan Saplakoglu", "Josef Rudberg", "Kojak747",
		"Matt Van Horn", "Panthuncia", "Midona", "FIocker", "sertifex", "ArnoldDP", "Giovanni Correia", "Illustar0", "ParticleTroned", "Ungeziefi",
		"Yupeng Zhang", "zxcvbn", "BigBullmoose", "HvC", "Jean Luciano", "Rei", "Roy J. Wignarajah", "Yuof", "cavy8", "Alistraza", "JanuarySnow",
		"RuanLixing", "Sebastian Hänisch", "1001Bits", "AceAmir", "Almoped", "Asciimov", "C J Silverio", "Christoph Wilk", "CiMaWi", "Colin",
		"Daniel Nylander", "Daniil", "Das", "edgy-the-hedgy", "ffarrell17", "Igor Alan Albuquerque de Sousa", "ItzIvy05", "Jack Wharton", "Jake Maxwell",
		"Joshua Skinner", "jturnley", "kkw1010-dev", "kuplion", "langfod", "LukeFrankio", "mnkl", "mrslanddrops", "ObsidianGeologist", "onymic", "qudix",
		"RavenKZP", "Shaun Ren", "Steven Di Rocco", "streetdapper", "Thamer Aldawood", "Thorwin Vogt", "Vanni Giachin", "Victor", "vrnord", "Weak1ings",
		"Wilco Schoneveld", "YtzyFvra", "ZentropyLabs.ai"
	};

	void DrawCenteredWrapped(ImDrawList* dl, ImFont* font, float size, float centerX, float& y, float wrapWidth, const char* text, ImU32 color)
	{
		const char* end = text + strlen(text);
		const char* line = text;
		while (line < end) {
			const char* lineEnd = font->CalcWordWrapPosition(size, line, end, wrapWidth);
			if (lineEnd == line)
				lineEnd = line + 1;
			const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, line, lineEnd).x;
			if (dl)
				dl->AddText(font, size, ImVec2(std::floor(centerX - w * 0.5f), std::floor(y)), color, line, lineEnd);
			y += size * 1.35f;
			line = lineEnd;
			while (line < end && *line == ' ')
				++line;
		}
	}

	void DrawThanksNames(ImDrawList* dl, ImFont* font, float size, float centerX, float& y, float wrapWidth, ImU32 color, ImU32 dotColor)
	{
		const float gap = size * 1.3f;
		const size_t count = std::size(kThanksNames);
		const auto width = [&](size_t i) { return font->CalcTextSizeA(size, FLT_MAX, 0.0f, kThanksNames[i]).x; };
		for (size_t first = 0; first < count;) {
			size_t last = first;
			float total = width(first);
			while (last + 1 < count && total + gap + width(last + 1) <= wrapWidth)
				total += gap + width(++last);
			float x = centerX - total * 0.5f;
			for (size_t i = first; i <= last; ++i) {
				if (dl)
					dl->AddText(font, size, ImVec2(std::floor(x), std::floor(y)), color, kThanksNames[i]);
				x += width(i);
				if (dl && i < last)
					dl->AddCircleFilled(ImVec2(x + gap * 0.5f, y + size * 0.55f), size * 0.08f, dotColor);
				x += gap;
			}
			y += size * 1.5f;
			first = last + 1;
		}
	}

	void RenderAuralisHome()
	{
		const char* intro = T("menu.home.auralis_intro",
			"My own build of Community Shaders. I went through every CS fork out there, kept only the good stuff, "
			"and put it together with my own settings and post processing edits.");
		const char* thanksTitle = T("menu.home.auralis_thanks_title", "Thank you");
		const char* more = T("menu.home.auralis_thanks_more", "And everyone who sent translations, bug reports and ideas.");

		const ImVec2 avail = ImGui::GetContentRegionAvail();
		const ImVec2 origin = ImGui::GetCursorScreenPos();
		auto* list = ImGui::GetWindowDrawList();
		const float base = ImGui::GetFontSize();
		ImFont* font = ImGui::GetFont();
		const auto& art = Auralis::HomeName();

		const float wrap = std::min(avail.x * 0.86f, base * 42.0f);
		const float centerX = origin.x + avail.x * 0.5f;
		const float nameWidth = std::min({ avail.x * 0.62f, base * 25.0f, art.size.x > 0.0f ? avail.y * 0.27f * art.size.x / art.size.y : base * 25.0f });
		const float nameHeight = art.texture ? nameWidth * art.size.y / art.size.x : base * 4.2f;
		const ImU32 white = ImGui::GetColorU32(ImGuiCol_Text);
		const ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
		const ImU32 line = ImGui::GetColorU32(Util::Colors::GetAccent());
		const ImU32 fade = ImGui::GetColorU32(ImVec4(0, 0, 0, 0));

		// Runs twice, first without a draw list to get the height for centering
		const auto layout = [&](ImDrawList* dl, float y) {
			if (dl && art.texture)
				dl->AddImage(art.texture, ImVec2(centerX - nameWidth * 0.5f, y), ImVec2(centerX + nameWidth * 0.5f, y + nameHeight), ImVec2(0, 0), ImVec2(1, 1), white);
			else if (dl)
				Auralis::SpacedText(dl, font, nameHeight, ImVec2(centerX - Auralis::SpacedText(nullptr, font, nameHeight, origin, 0, "AURALIS", base) * 0.5f, y), white, "AURALIS", base);
			y += nameHeight + base * 0.9f;
			DrawCenteredWrapped(dl, font, base, centerX, y, wrap, intro, white);
			y += base * 0.6f;

			const float track = base * 0.2f;
			const float w = Auralis::SpacedText(nullptr, font, base * 1.1f, origin, 0, thanksTitle, track);
			if (dl) {
				Auralis::SpacedText(dl, font, base * 1.1f, ImVec2(std::floor(centerX - w * 0.5f), std::floor(y)), white, thanksTitle, track);
				const float lineY = std::floor(y + base * 0.55f);
				Auralis::FadeLine(dl, centerX - wrap * 0.5f, centerX - w * 0.5f - base, lineY, 1.0f, fade, line);
				Auralis::FadeLine(dl, centerX + w * 0.5f + base, centerX + wrap * 0.5f, lineY, 1.0f, line, fade);
			}
			y += base * 1.7f;
			DrawThanksNames(dl, font, base * 0.8f, centerX, y, std::min(avail.x * 0.96f, base * 54.0f), dim, line);
			y += base * 0.2f;
			DrawCenteredWrapped(dl, font, base * 0.9f, centerX, y, wrap, more, white);
			return y;
		};

		const float total = layout(nullptr, 0.0f);
		layout(list, origin.y + std::max(0.0f, (avail.y - total) * 0.45f));
		ImGui::Dummy(ImVec2(avail.x, total));
	}
	/**
	 * @brief Clears a feature's edits through the menu's undo hook, so it shows what defaults and Baseline packs set.
	 * The scene layer's cached apply document takes the restored values too, or the next scene apply would replay the old ones.
	 */
	void RestoreFeatureDefaults(const FeatureListRenderer::Hooks& hooks, Feature* feat)
	{
		const auto restore = [feat] {
			if (feat->UsesMainSettings())
				globals::state->RestoreFeatureLayers(feat);
			else
				feat->RestoreDefaultSettings();
			globals::sceneSettingsManager->CaptureExternalFeatureChanges(feat, true);
		};
		if (hooks.runFeatureCommand)
			hooks.runFeatureCommand(feat, restore);
		else
			restore();
		globals::menu->MarkFeatureEdited(feat);
	}

	const FeatureListRenderer::Hooks* g_activeHooks = nullptr;

	/** @brief The feature list's sort modes as menu items. */
	void DrawSortModeItems()
	{
		using enum Menu::FeatureSortMode;
		auto& sort = globals::menu->GetSettings().FeatureListSort;
		if (ImGui::MenuItem(T("menu.features.sort_by_category", "By Category"), nullptr, sort == Category))
			sort = Category;
		if (ImGui::MenuItem(T("menu.features.sort_alphabetically", "Alphabetical"), nullptr, sort == Alphabetical))
			sort = Alphabetical;
	}

	/// Set when a shortcut moved the selection, so the list scrolls the newly selected row into view.
	bool g_scrollToSelection = false;

	/**
	 * @brief Moves the selection to the nearest feature entry in a direction, skipping
	 * built-in pages and pinned copies. Nothing changes when there is no feature that way.
	 * @param direction -1 for the previous feature, +1 for the next.
	 * @return True when the selection moved.
	 */
	bool StepFeatureSelection(const std::vector<FeatureListRenderer::MenuFuncInfo>& menuList, size_t& selectedMenu, int direction)
	{
		const auto count = static_cast<std::ptrdiff_t>(menuList.size());
		auto index = selectedMenu < menuList.size() ? static_cast<std::ptrdiff_t>(selectedMenu) : (direction > 0 ? -1 : count);
		for (index += direction; index >= 0 && index < count; index += direction) {
			if (std::holds_alternative<Feature*>(menuList[static_cast<size_t>(index)])) {
				selectedMenu = static_cast<size_t>(index);
				return true;
			}
		}
		return false;
	}

	/** @brief Badge label of a pre-release stage; null for release features. */
	const char* GetStageBadgeLabel(Feature::ReleaseStage stage)
	{
		switch (stage) {
		case Feature::ReleaseStage::Alpha:
			return T("menu.features.badge_alpha", "Alpha");
		case Feature::ReleaseStage::Beta:
			return T("menu.features.badge_beta", "Beta");
		default:
			return nullptr;
		}
	}

	struct TitleMetrics
	{
		float width = 0.0f;
		float height = 0.0f;
	};

	TitleMetrics DrawPageTitle(const std::string& title, const std::string& version, Feature::ReleaseStage stage = Feature::ReleaseStage::Release)
	{
		const ImVec4 textColor = globals::menu->GetTheme().Palette.Text;
		const float titleScale = globals::menu->GetFeatureTitleScale();

		// Size and draw text in a font role at the title scale
		const auto scaledSize = [titleScale](Menu::FontRole role, const char* text) {
			MenuFonts::FontRoleGuard guard(role);
			const ImVec2 size = ImGui::CalcTextSize(text);
			return ImVec2(size.x * titleScale, size.y * titleScale);
		};
		const auto drawScaled = [titleScale](Menu::FontRole role, const ImVec4& color, const char* text) {
			MenuFonts::FontRoleGuard guard(role);
			ImGui::SetWindowFontScale(titleScale);
			ImGui::TextColored(color, "%s", text);
			ImGui::SetWindowFontScale(1.0f);
		};

		const ImVec2 startPos = ImGui::GetCursorScreenPos();
		const float itemSpacingX = ImGui::GetStyle().ItemSpacing.x;
		ImVec2 titleSize = scaledSize(Menu::FontRole::Title, title.c_str());
		{
			MenuFonts::FontRoleGuard guard(Menu::FontRole::Title);
			const float size = ImGui::GetFontSize() * titleScale;
			ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), size, startPos, ImGui::GetColorU32(ImGuiCol_Text), title.c_str());
			ImGui::Dummy(titleSize);
		}

		float annotationX = startPos.x + titleSize.x + itemSpacingX;
		float rightEdge = startPos.x + titleSize.x;

		const bool hasStageBadge = stage != Feature::ReleaseStage::Release;
		if (hasStageBadge) {
			// Centred on the version's line
			const float lineHeight = scaledSize(Menu::FontRole::Body, title.c_str()).y;
			ImGui::SetCursorScreenPos(ImVec2(annotationX, startPos.y + titleSize.y - lineHeight));
			ImGui::SetWindowFontScale(titleScale);
			FeatureListRenderer::DrawStageBadge(stage, lineHeight);
			ImGui::SetWindowFontScale(1.0f);
			rightEdge = annotationX + ImGui::GetItemRectSize().x;
			annotationX = rightEdge + itemSpacingX;
		}

		if (!version.empty()) {
			std::string formattedVersion = "v" + version;
			std::ranges::replace(formattedVersion, '-', '.');
			const ImVec2 versionSize = scaledSize(Menu::FontRole::Body, formattedVersion.c_str());
			ImGui::SetCursorScreenPos(ImVec2(annotationX, startPos.y + titleSize.y - versionSize.y));
			drawScaled(Menu::FontRole::Body, Util::Anim::ScaleAlpha(textColor, ThemeManager::Constants::VERSION_TEXT_OPACITY), formattedVersion.c_str());
			rightEdge = annotationX + versionSize.x;
		}

		if (hasStageBadge || !version.empty())
			ImGui::SetCursorScreenPos(ImVec2(startPos.x, startPos.y + titleSize.y + ImGui::GetStyle().ItemSpacing.y * 0.25f));

		return { rightEdge - startPos.x, titleSize.y };
	}

	void DrawPageDescription(const std::string& description)
	{
		if (description.empty())
			return;
		MenuFonts::FontRoleGuard subtextGuard(Menu::FontRole::Subtext);
		ImGui::PushStyleColor(ImGuiCol_Text, Util::Anim::ScaleAlpha(globals::menu->GetTheme().Palette.Text, ThemeManager::Constants::FEATURE_DESCRIPTION_OPACITY));
		ImGui::TextWrapped("%s", description.c_str());
		ImGui::PopStyleColor();
	}

	// ---------------------------------------------------------------------------
	// Persistent state for the reactive constraint warning popup.
	// DrawMenuVisitor is reconstructed every frame (it's a temporary passed to
	// std::visit), so member state is lost immediately.  These file-scope
	// variables survive across frames so the popup can actually render.
	// ---------------------------------------------------------------------------

	// Set of constraint keys we have already "seen" (and therefore warned about
	// or suppressed).  Keyed as "featureShortName|settingPath".
	std::unordered_set<std::string> g_knownConstraintKeys;
	bool g_knownConstraintKeysInitialised = false;

	// Pending popup state: non-empty when we have new constraints to show.
	bool g_reactiveWarningShow = false;
	std::vector<std::pair<FeatureConstraints::SettingId, FeatureConstraints::ConstraintResult>> g_reactiveWarningConstraints;

	// "Don't show again" checkbox state inside the modal (reset each time popup opens).
	bool g_dontShowAgainCheckbox = false;

	// ---------------------------------------------------------------------------
	// Selection is tracked by a stable key rather than by list index: the menu list
	// is rebuilt every frame, so collapsing a category above the selection removes
	// entries and shifts every later index, silently moving the right pane to a
	// different feature. The index is re-derived from this key each frame.
	// ---------------------------------------------------------------------------
	std::string g_selectedEntryKey;

	std::string FeatureEntryKey(const std::string& shortName)
	{
		return "F:" + shortName;
	}

	std::string BuiltInEntryKey(std::string_view pageId)
	{
		return "B:" + std::string(pageId);
	}

	/** @brief Stable identity for a menu entry. */
	std::string EntryKey(const FeatureListRenderer::MenuFuncInfo& entry)
	{
		if (const auto* menu = std::get_if<FeatureListRenderer::BuiltInMenu>(&entry))
			return BuiltInEntryKey(menu->id);
		if (const auto* feat = std::get_if<Feature*>(&entry))
			return FeatureEntryKey((*feat)->GetShortName());
		if (const auto* pinned = std::get_if<FeatureListRenderer::PinnedFeature>(&entry))
			return FeatureEntryKey(pinned->feature->GetShortName());
		return {};
	}

	struct SearchHit
	{
		bool nameMatch = false;
		std::string settingLabel;
		int extraSettings = 0;
	};

	struct SettingLabel
	{
		Feature* feature = nullptr;
		std::string text;
		std::string lowered;
	};

	constexpr std::pair<std::string_view, std::string_view> kTranslationPrefixAliases[] = {
		{ "expheightfog", "ExponentialHeightFog" },
		{ "ibl", "ImageBasedLighting" },
		{ "perfoverlay", "PerformanceOverlay" },
		{ "sss", "SubsurfaceScattering" },
	};

	std::string ToLowerAscii(std::string_view text)
	{
		std::string result(text);
		std::ranges::transform(result, result.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return result;
	}

	std::string NormalizePrefix(std::string_view text)
	{
		std::string result;
		result.reserve(text.size());
		for (const unsigned char c : text) {
			if (c != '_')
				result += static_cast<char>(std::tolower(c));
		}
		return result;
	}

	bool IsSearchableLabel(std::string_view key, std::string_view text)
	{
		if (text.empty() || text.size() > ThemeManager::Constants::MAX_SEARCHABLE_LABEL_LENGTH || text.find_first_of("\n%{") != std::string_view::npos)
			return false;
		const std::string_view leaf = key.substr(key.rfind('.') + 1);
		constexpr std::string_view kProseLeaves[] = { "tooltip", "_tip", "desc", "description", "_help", "_info", "_note", "warning", "summary" };
		return leaf != "tip" && std::ranges::none_of(kProseLeaves, [&](std::string_view suffix) { return leaf.ends_with(suffix); });
	}

	const std::vector<SettingLabel>& GetSettingLabelIndex(const std::string& locale)
	{
		static std::vector<SettingLabel> index;
		static std::string indexedLocale;
		static bool built = false;
		if (built && locale == indexedLocale)
			return index;
		built = true;
		indexedLocale = locale;
		index.clear();

		std::unordered_map<std::string, Feature*> featuresByPrefix;
		for (Feature* feat : Feature::GetFeatureList())
			featuresByPrefix.emplace(NormalizePrefix(feat->GetShortName()), feat);
		for (const auto& [alias, shortName] : kTranslationPrefixAliases) {
			for (Feature* feat : Feature::GetFeatureList()) {
				if (feat->GetShortName() == shortName)
					featuresByPrefix.emplace(std::string(alias), feat);
			}
		}

		constexpr std::string_view kFeaturePrefix = "feature.";
		std::unordered_set<std::string> seen;
		for (auto& [key, text] : I18n::GetSingleton()->CollectStrings(kFeaturePrefix)) {
			const std::string_view rest = std::string_view(key).substr(kFeaturePrefix.size());
			const size_t dot = rest.find('.');
			if (dot == std::string_view::npos || !IsSearchableLabel(key, text))
				continue;
			const auto it = featuresByPrefix.find(NormalizePrefix(rest.substr(0, dot)));
			if (it == featuresByPrefix.end())
				continue;
			std::string lowered = ToLowerAscii(text);
			if (!seen.insert(it->second->GetShortName() + '|' + lowered).second)
				continue;
			index.push_back({ it->second, std::move(text), std::move(lowered) });
		}

		std::ranges::sort(index, [](const SettingLabel& a, const SettingLabel& b) {
			return a.text.size() != b.text.size() ? a.text.size() < b.text.size() : a.text < b.text;
		});
		return index;
	}

	const std::unordered_map<Feature*, SearchHit>& GetSearchHits(const std::string& query)
	{
		static std::unordered_map<Feature*, SearchHit> hits;
		static std::string cachedQuery;
		static std::string cachedLocale;

		const std::string locale = I18n::GetSingleton()->GetCurrentLocale();
		if (query == cachedQuery && locale == cachedLocale)
			return hits;
		cachedQuery = query;
		cachedLocale = locale;
		hits.clear();
		if (query.empty())
			return hits;

		const std::string needle = ToLowerAscii(query);
		for (Feature* feat : Feature::GetFeatureList()) {
			if (Util::FeatureMatchesSearch(feat, query) ||
				ToLowerAscii(feat->GetDisplayName()).find(needle) != std::string::npos ||
				ToLowerAscii(Feature::TranslateCategory(feat->GetCategory())).find(needle) != std::string::npos)
				hits[feat].nameMatch = true;
		}

		if (needle.size() >= ThemeManager::Constants::MIN_SETTING_SEARCH_LENGTH) {
			for (const auto& label : GetSettingLabelIndex(locale)) {
				if (label.lowered.find(needle) == std::string::npos)
					continue;
				auto& hit = hits[label.feature];
				if (hit.settingLabel.empty())
					hit.settingLabel = label.text;
				else
					++hit.extraSettings;
			}
		}
		return hits;
	}

	bool WasItemEditedThisFrame()
	{
		return ImGui::GetCurrentContext()->ActiveIdHasBeenEditedThisFrame;
	}

	/**
	 * @brief Queues the warning popup for constraints that appeared since the last call; the first call only seeds.
	 * Diffing every frame also catches changes made outside DrawSettings (e.g. Upscaling's render-loop resolutionScale).
	 */
	void DetectReactiveConstraints()
	{
		if (g_reactiveWarningShow)  // don't overwrite a pending popup
			return;

		auto currentConstraints = FeatureConstraints::GetAllActiveConstraints();

		if (!g_knownConstraintKeysInitialised) {
			// First time: seed known set, no popup
			for (const auto& [settingId, result] : currentConstraints) {
				g_knownConstraintKeys.insert(settingId.featureShortName + "|" + settingId.settingPath);
			}
			g_knownConstraintKeysInitialised = true;
			return;
		}

		// Diff: find keys present now but not previously known
		std::vector<std::pair<FeatureConstraints::SettingId, FeatureConstraints::ConstraintResult>> newConstraints;
		std::unordered_set<std::string> currentKeys;
		for (const auto& [settingId, result] : currentConstraints) {
			std::string key = settingId.featureShortName + "|" + settingId.settingPath;
			currentKeys.insert(key);
			if (g_knownConstraintKeys.find(key) == g_knownConstraintKeys.end()) {
				newConstraints.emplace_back(settingId, result);
			}
		}
		// Update known set to current (removes keys for constraints that went away)
		g_knownConstraintKeys = std::move(currentKeys);

		if (!newConstraints.empty() && !globals::menu->GetSettings().SkipConstraintWarning) {
			logger::info("Reactive constraint detection: {} new constraints", newConstraints.size());
			for (const auto& [settingId, result] : newConstraints) {
				logger::info("  - {}.{} forced to {} by {}", settingId.featureShortName, settingId.settingPath, FeatureConstraints::FormatConstraintValue(result.forcedValue), result.sources.empty() ? "?" : result.sources[0].featureName);
			}
			g_reactiveWarningShow = true;
			g_reactiveWarningConstraints = std::move(newConstraints);
			g_dontShowAgainCheckbox = false;
		}
	}
}

std::string FeatureListRenderer::TranslateCategory(std::string_view category)
{
	return Feature::TranslateCategory(category);
}

float FeatureListRenderer::MeasureStageBadge(Feature::ReleaseStage stage)
{
	const char* label = GetStageBadgeLabel(stage);
	if (!label)
		return 0.0f;
	MenuFonts::FontRoleGuard badgeFont(Menu::FontRole::Subtext);
	return Util::MeasureBadgeWidth(label);
}

void FeatureListRenderer::DrawStageBadge(Feature::ReleaseStage stage, float rowHeight)
{
	const char* label = GetStageBadgeLabel(stage);
	if (!label)
		return;
	const auto& statusPalette = globals::menu->GetTheme().StatusPalette;
	MenuFonts::FontRoleGuard badgeFont(Menu::FontRole::Subtext);
	Util::Badge(label, stage == Feature::ReleaseStage::Alpha ? statusPalette.Error : statusPalette.Warning, { .rowHeight = rowHeight });
}

std::uint32_t FeatureListRenderer::GetFilterBits(Feature* feat)
{
	auto* sceneManager = globals::sceneSettingsManager;
	const auto shortName = feat->GetShortName();
	std::uint32_t bits = 0;
	if (feat->loaded && globals::menu->IsFeaturePinned(shortName))
		bits |= FeatureListFilter::kFavorites;
	if (globals::state->HasUserEdits(feat))
		bits |= FeatureListFilter::kModified;
	if (sceneManager && sceneManager->HasAnySceneEntriesForFeature(shortName))
		bits |= FeatureListFilter::kScene;
	if (feat->GetReleaseStage() != Feature::ReleaseStage::Release)
		bits |= FeatureListFilter::kPreRelease;
	if (!feat->loaded)
		bits |= FeatureListFilter::kUnloaded;
	return bits;
}

bool FeatureListRenderer::PassesFilter(std::uint32_t bits, std::uint32_t filter)
{
	constexpr std::uint32_t kAttributes = FeatureListFilter::kKnown & ~FeatureListFilter::kUnloaded;
	const std::uint32_t required = filter & kAttributes;
	return (bits & required) == required;
}

void FeatureListRenderer::DrawFilterDot(const ImVec2& buttonMin, const ImVec2& buttonMax)
{
	if ((globals::menu->GetSettings().FeatureListFilter & FeatureListFilter::kKnown) == 0)
		return;
	const float radius = ImGui::GetFrameHeight() * ThemeManager::Constants::STATUS_DOT_RATIO;
	Util::DrawIconCircle(ImVec2(buttonMax.x - radius * 1.5f, buttonMin.y + radius * 1.5f), radius, ImGui::GetColorU32(Util::Colors::GetAccent()), true);
}

void FeatureListRenderer::RenderSortPopup(const char* popupId)
{
	if (!ImGui::BeginPopup(popupId))
		return;

	ImGui::SeparatorText(T("menu.settings.feature_list_order", "Feature List Order"));
	DrawSortModeItems();

	ImGui::SeparatorText(T("menu.features.filter_section", "Filter"));
	auto& filter = globals::menu->GetSettings().FeatureListFilter;
	struct Item
	{
		std::uint32_t bit;
		const char* label;
		const char* tooltip;
	};
	const Item items[] = {
		{ FeatureListFilter::kFavorites, T("menu.features.filter_label_favorites", "Pinned"), T("menu.features.filter_favorites", "Pinned features") },
		{ FeatureListFilter::kModified, T("menu.features.filter_label_modified", "Modified"), T("menu.features.filter_modified", "Modified: settings differ from defaults and your Baseline presets") },
		{ FeatureListFilter::kScene, T("menu.features.filter_label_scene", "Scene"), T("menu.features.filter_scene", "Scene: has Scene Manager settings") },
		{ FeatureListFilter::kPreRelease, T("menu.features.filter_label_pre_release", "Pre-release"), T("menu.features.filter_pre_release", "Pre-release: alpha and beta features") },
		{ FeatureListFilter::kUnloaded, T("menu.features.filter_label_unloaded", "Unloaded"), T("menu.features.filter_unloaded", "Unloaded: missing, failed, or disabled at boot. Only these are listed while it is on") },
	};
	// Filters combine, so toggling one leaves the popup open
	ImGui::PushItemFlag(ImGuiItemFlags_AutoClosePopups, false);
	for (const auto& item : items) {
		if (ImGui::MenuItem(item.label, nullptr, (filter & item.bit) != 0))
			filter ^= item.bit;
		Util::AddTooltip(item.tooltip);
	}
	ImGui::PopItemFlag();

	ImGui::Separator();
	if (ImGui::MenuItem(T("menu.features.clear_filter_chips", "Clear filters"), nullptr, false, (filter & FeatureListFilter::kKnown) != 0))
		filter = 0;
	ImGui::EndPopup();
}

void FeatureListRenderer::ToggleFavorite(Feature* feat)
{
	const auto featureName = feat->GetShortName();
	globals::menu->SetFeaturePinned(featureName, !globals::menu->IsFeaturePinned(featureName));
}

void FeatureListRenderer::DrawFeatureBody(Feature* feat)
{
	assert(feat && feat->loaded);

	const ImVec2 cursorPosBefore = ImGui::GetCursorPos();
	{
		// Sketches live only while their feature is on screen; the next Update drops any other.
		globals::sceneSettingsManager->RetainSketches(feat->GetShortName());
		SceneWidgetInterceptor::Scope baselineScope({ .feature = feat, .baseline = true });
		// ImGui raises this flag for any value edit; set only inside the call, it means this feature changed.
		// Buttons that rewrite settings (a reset, a preset) raise no flag, so a finished click is checked instead.
		const bool editedBefore = WasItemEditedThisFrame();
		SettingReveal::BeginFeatureBody(feat);
		feat->DrawSettings();
		if (feat->HasDebugSection())
			feat->DrawDebugSection();
		SettingReveal::EndFeatureBody();
		if (feat->UsesMainSettings()) {
			auto* state = globals::state;
			const bool edited = !editedBefore && WasItemEditedThisFrame();
			const bool interactionEnded = Util::InteractionEndedThisFrame();
			if (interactionEnded) {
				// Those buttons also bypass the interceptor, so the scene layer's cached apply document must
				// take their values before anything replays it.
				globals::sceneSettingsManager->CaptureExternalFeatureChanges(feat, true);
			}
			// Diffed only once an edit settles (a release, or a middle-click reset that never activates), so an edit back to the saved value clears it.
			if (interactionEnded || (edited && !ImGui::GetCurrentContext()->ActiveId))
				state->CheckFeatureSettingsChanged(feat);
			else if (edited)
				state->MarkSettingsChanged(feat);
		}
	}
	const ImVec2 cursorPosAfter = ImGui::GetCursorPos();

	DetectReactiveConstraints();

	constexpr float cursorEpsilon = 0.1f;
	const bool cursorMoved = std::abs(cursorPosAfter.x - cursorPosBefore.x) > cursorEpsilon ||
	                         std::abs(cursorPosAfter.y - cursorPosBefore.y) > cursorEpsilon;
	if (!cursorMoved)
		BrowserUI::EmptyState(T("menu.features.no_settings_available", "There are no settings available for this feature."));
}

void FeatureListRenderer::RenderFeatureList(
	size_t& selectedMenu,
	std::string& featureSearch,
	bool& focusSearch,
	std::string& pendingFeatureSelection,
	const std::function<void()>& drawGeneralSettings,
	const std::function<void()>& drawAdvancedSettings,
	Hooks& hooks)
{
	g_activeHooks = &hooks;
	if (!pendingFeatureSelection.empty())
		featureSearch.clear();

	const auto menuList = BuildMenuList(drawGeneralSettings, drawAdvancedSettings);
	ResolveSelectionFromKey(menuList, selectedMenu);
	HandlePendingFeatureSelection(pendingFeatureSelection, menuList, selectedMenu);

	if (hooks.featureStep != 0) {
		g_scrollToSelection = StepFeatureSelection(menuList, selectedMenu, hooks.featureStep > 0 ? 1 : -1);
		if (g_scrollToSelection)
			g_selectedEntryKey = EntryKey(menuList[selectedMenu]);
		hooks.featureStep = 0;
	}

	const bool page = selectedMenu < menuList.size() && std::holds_alternative<BuiltInMenu>(menuList[selectedMenu]);
	const auto shell = MenuHeaderRenderer::RenderFrame(page, g_orbit);
	RenderNavigation(shell, menuList, selectedMenu, featureSearch, focusSearch, hooks);

	ImGui::SetCursorScreenPos(shell.pageMin);
	if (ImGui::BeginChild("##Page", ImVec2(shell.pageMax.x - shell.pageMin.x, shell.pageMax.y - shell.pageMin.y), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
		Util::DrawRecacheBanner();
		RenderRightColumn(menuList, selectedMenu, pendingFeatureSelection, hooks);
	}
	ImGui::EndChild();
	g_scrollToSelection = false;
	g_activeHooks = nullptr;
}

std::vector<FeatureListRenderer::MenuFuncInfo> FeatureListRenderer::BuildMenuList(
	const std::function<void()>& drawGeneralSettings,
	const std::function<void()>& drawAdvancedSettings)
{
	auto menuList = std::vector<MenuFuncInfo>{
		BuiltInMenu{ MenuPageIds::kHome, T("menu.features.home", "Home"), []() { RenderAuralisHome(); } },
		BuiltInMenu{ MenuPageIds::kPresets, T("menu.features.presets", "Presets"), []() { PresetsPageRenderer::Render(); } },
		BuiltInMenu{ MenuPageIds::kGeneral, T("menu.features.general", "General"), drawGeneralSettings, T("menu.features.general_description", "Shader compilation, keybindings, language and the look of this menu.") },
		BuiltInMenu{ MenuPageIds::kAdvanced, T("menu.features.advanced", "Advanced"), drawAdvancedSettings, T("menu.features.advanced_description", "Developer tools, logging, profiling and utility features.") },
		BuiltInMenu{ MenuPageIds::kCSEditor, T("menu.features.cs_editor", "Auralis Editor"), []() {} }
	};
	if (FeatureIssues::HasFeatureIssues())
		menuList.push_back(BuiltInMenu{ MenuPageIds::kIssues, T("menu.features.feature_issues", "Feature Issues"), []() { FeatureIssues::DrawFeatureIssuesUI(); } });

	std::vector<Feature*> features;
	for (Feature* feat : Feature::GetFeatureList()) {
		if (!feat->IsInMenu() || feat->GetCategory() == FeatureCategories::kUtility)
			continue;
		if (!feat->loaded && (feat->IsHiddenUnreleased() || (FeatureIssues::IsObsoleteFeature(feat->GetShortName()) && !globals::state->IsDeveloperMode())))
			continue;
		features.push_back(feat);
	}
	const bool alphabetical = globals::menu->GetSettings().FeatureListSort == Menu::FeatureSortMode::Alphabetical;
	const auto rank = [alphabetical](Feature* feat) {
		const auto [orbit, place] = PlaceOf(feat);
		return std::tuple(orbit, !feat->loaded, !feat->HasSettings(), alphabetical ? 0 : place, feat->GetDisplayName());
	};
	std::ranges::sort(features, [&](Feature* a, Feature* b) { return rank(a) < rank(b); });
	std::ranges::copy(features, std::back_inserter(menuList));

	for (const auto& shortName : globals::menu->GetPinnedFeatures()) {
		const auto it = std::ranges::find_if(features, [&shortName](Feature* feat) { return feat->loaded && feat->GetShortName() == shortName; });
		if (it != features.end())
			menuList.push_back(PinnedFeature{ *it });
	}
	return menuList;
}

void FeatureListRenderer::ResolveSelectionFromKey(
	const std::vector<MenuFuncInfo>& menuList,
	size_t& selectedMenu)
{
	// Seed the key from whatever index the caller starts with (first frame, or a restored layout).
	if (g_selectedEntryKey.empty()) {
		if (selectedMenu < menuList.size())
			g_selectedEntryKey = EntryKey(menuList[selectedMenu]);
		return;
	}

	for (size_t i = 0; i < menuList.size(); ++i) {
		if (EntryKey(menuList[i]) == g_selectedEntryKey) {
			selectedMenu = i;
			return;
		}
	}

	// The selected entry is gone (the issues page empties itself), so the page falls back to Home
	const std::string homeKey = BuiltInEntryKey(MenuPageIds::kHome);
	for (size_t i = 0; i < menuList.size(); ++i) {
		if (EntryKey(menuList[i]) == homeKey) {
			selectedMenu = i;
			return;
		}
	}

	if (selectedMenu >= menuList.size())
		selectedMenu = menuList.empty() ? 0 : menuList.size() - 1;
}

void FeatureListRenderer::HandlePendingFeatureSelection(
	std::string& pendingFeatureSelection,
	const std::vector<MenuFuncInfo>& menuList,
	size_t& selectedMenu)
{
	if (pendingFeatureSelection.empty())
		return;

	if (pendingFeatureSelection == MenuPageIds::kSettings)
		pendingFeatureSelection = std::string(MenuPageIds::kGeneral);
	else if (pendingFeatureSelection == MenuPageIds::kProfiling)
		pendingFeatureSelection = std::string(MenuPageIds::kAdvanced);

	for (size_t i = 0; i < menuList.size(); ++i) {
		if (std::holds_alternative<Feature*>(menuList[i])) {
			Feature* feature = std::get<Feature*>(menuList[i]);
			if (feature->GetShortName() == pendingFeatureSelection) {
				selectedMenu = i;
				g_selectedEntryKey = FeatureEntryKey(pendingFeatureSelection);
				logger::info("Navigated to {} feature menu", pendingFeatureSelection);
				pendingFeatureSelection.clear();
				return;
			}
		}
	}

	// Built-in pages are addressed by their canonical ID, or by their display name for callers that pass a label.
	for (size_t i = 0; i < menuList.size(); ++i) {
		if (const auto* page = std::get_if<BuiltInMenu>(&menuList[i]); page && page->id != MenuPageIds::kCSEditor && (page->id == pendingFeatureSelection || page->name == pendingFeatureSelection)) {
			selectedMenu = i;
			g_selectedEntryKey = EntryKey(menuList[i]);
			logger::info("Navigated to {} page", pendingFeatureSelection);
			pendingFeatureSelection.clear();
			return;
		}
	}

	// Utility features are not list entries; they live as sub-tabs of the Advanced page.
	if (IsUtilityFeature(pendingFeatureSelection)) {
		for (size_t i = 0; i < menuList.size(); ++i) {
			if (std::holds_alternative<BuiltInMenu>(menuList[i]) && std::get<BuiltInMenu>(menuList[i]).id == MenuPageIds::kAdvanced) {
				selectedMenu = i;
				g_selectedEntryKey = EntryKey(menuList[i]);
				AdvancedSettingsRenderer::RequestUtilityTab(pendingFeatureSelection);
				logger::info("Navigated to {} utility tab under Advanced", pendingFeatureSelection);
				break;
			}
		}
	}

	pendingFeatureSelection.clear();  // Clear after processing
}

bool FeatureListRenderer::IsUtilityFeature(const std::string& shortName)
{
	const auto& featureList = Feature::GetFeatureList();
	return std::ranges::any_of(featureList, [&shortName](Feature* feat) {
		return feat->GetShortName() == shortName && feat->GetCategory() == FeatureCategories::kUtility;
	});
}

std::vector<Feature*> FeatureListRenderer::GetUtilityFeatures()
{
	std::vector<Feature*> utilityFeatures;
	for (Feature* feat : Feature::GetFeatureList()) {
		if (!feat->IsInMenu() || feat->GetCategory() != FeatureCategories::kUtility)
			continue;
		if (feat->IsHiddenUnreleased())
			continue;
		if (!feat->loaded && FeatureIssues::IsObsoleteFeature(feat->GetShortName()) && !globals::state->IsDeveloperMode())
			continue;
		utilityFeatures.push_back(feat);
	}

	std::ranges::sort(utilityFeatures, [](Feature* a, Feature* b) {
		return a->GetDisplayName() < b->GetDisplayName();
	});
	return utilityFeatures;
}

void FeatureListRenderer::RenderFeaturePage(Feature* feat)
{
	// The Advanced page owns no pending-selection state, so navigation requests raised from a
	// utility page are routed back through the Menu, which re-enters HandlePendingFeatureSelection.
	static std::string pendingSelection;
	static const Hooks noHooks;
	DrawMenuVisitor visitor{ pendingSelection, g_activeHooks ? *g_activeHooks : noHooks };
	visitor(feat);
	if (!pendingSelection.empty()) {
		globals::menu->SelectFeatureMenu(pendingSelection);
		pendingSelection.clear();
	}
}

void FeatureListRenderer::RenderNavigation(
	const Auralis::Shell& shell,
	const std::vector<MenuFuncInfo>& menuList,
	size_t& selectedMenu,
	std::string& featureSearch,
	bool& focusSearch,
	const Hooks& hooks)
{
	if (g_orbitKey != g_selectedEntryKey) {
		g_orbitKey = g_selectedEntryKey;
		Feature* const* feat = selectedMenu < menuList.size() ? std::get_if<Feature*>(&menuList[selectedMenu]) : nullptr;
		g_orbit = feat ? PlaceOf(*feat).first : kAuralis;
	}
	const auto select = [&](size_t index, bool follow) {
		selectedMenu = index;
		g_selectedEntryKey = EntryKey(menuList[index]);
		if (!follow)
			g_orbitKey = g_selectedEntryKey;
	};

	const auto names = OrbitNames();
	const bool searching = !featureSearch.empty();
	if (const int picked = Auralis::Orbit(shell, names.data(), kOrbitCount, searching ? -1 : g_orbit); picked >= 0) {
		featureSearch.clear();
		if (picked != g_orbit || searching) {
			g_orbit = picked;
			for (size_t i = 0; i < menuList.size(); ++i) {
				Feature* const* feat = std::get_if<Feature*>(&menuList[i]);
				if (picked == kAuralis ? EntryKey(menuList[i]) == BuiltInEntryKey(MenuPageIds::kHome) : feat && PlaceOf(*feat).first == picked) {
					select(i, false);
					break;
				}
			}
		}
	}

	const float width = shell.listMax.x - shell.listMin.x;
	ImGui::SetCursorScreenPos(shell.listMin);
	ImGui::BeginChild("##FeatureSearch", ImVec2(width, ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoScrollbar);
	const bool submitted = Util::DrawFeatureSearchBar(featureSearch, 0.0f, focusSearch);
	ImGui::EndChild();
	focusSearch = false;

	std::vector<size_t> shown;
	std::vector<Feature*> tools;
	if (featureSearch.empty()) {
		for (size_t i = 0; i < menuList.size(); ++i) {
			Feature* const* feat = std::get_if<Feature*>(&menuList[i]);
			if (feat ? PlaceOf(*feat).first == g_orbit : g_orbit == kAuralis)
				shown.push_back(i);
		}
	} else {
		const auto& hits = GetSearchHits(featureSearch);
		for (size_t i = 0; i < menuList.size(); ++i) {
			Feature* const* feat = std::get_if<Feature*>(&menuList[i]);
			if (feat && hits.contains(*feat))
				shown.push_back(i);
		}
		tools = GetUtilityFeatures();
		std::erase_if(tools, [&hits](Feature* feat) { return !hits.contains(feat); });
	}
	if (submitted && !featureSearch.empty()) {
		if (!shown.empty())
			select(shown.front(), true);
		else if (!tools.empty())
			globals::menu->SelectFeatureMenu(tools.front()->GetShortName());
	}

	globals::state->PrimeUserEdits();
	const float top = shell.listMin.y + ImGui::GetFrameHeightWithSpacing() + ImGui::GetFontSize();
	ImGui::SetCursorScreenPos(ImVec2(shell.listMin.x, top));
	if (ImGui::BeginChild("##FeatureNavList", ImVec2(width, shell.listMax.y - top), ImGuiChildFlags_NavFlattened)) {
		MenuFonts::FontRoleGuard fontGuard(Menu::FontRole::Subheading);
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.0f));
		const ImGuiID heightId = ImGui::GetID(g_orbit);
		const float room = ImGui::GetContentRegionAvail().y;
		const float rows = ImGui::GetStateStorage()->GetFloat(heightId, Auralis::OrbitRowHeight() * static_cast<float>(shown.size() + tools.size()));
		if (!searching && rows < room)
			ImGui::SetCursorPosY(ImTrunc((room - rows) * 0.5f));
		const float from = ImGui::GetCursorPosY();

		ListRows list{ hooks };
		bool pins = false;
		for (const size_t i : shown) {
			const auto& entry = menuList[i];
			const std::string key = EntryKey(entry);
			bool picked = false;
			if (const auto* menu = std::get_if<BuiltInMenu>(&entry)) {
				picked = list.PageRow(*menu, key == g_selectedEntryKey);
			} else if (const auto* pinned = std::get_if<PinnedFeature>(&entry)) {
				if (!std::exchange(pins, true)) {
					ImGui::Dummy(ImVec2(0.0f, ImGui::GetFontSize() * 0.6f));
					Util::TextUnformattedDisabled(T("menu.features.pinned", "Pinned"));
				}
				picked = list.FeatureRow(pinned->feature, key == g_selectedEntryKey, true);
			} else {
				picked = list.FeatureRow(std::get<Feature*>(entry), key == g_selectedEntryKey, false);
			}
			if (picked)
				select(i, searching);
		}
		for (Feature* feat : tools) {
			if (list.FeatureRow(feat, false, false))
				globals::menu->SelectFeatureMenu(feat->GetShortName());
		}
		if (!featureSearch.empty() && shown.empty() && tools.empty()) {
			ImGui::PushTextWrapPos(0.0f);
			const auto noResults = I18n::GetSingleton()->Format("menu.features.no_search_results", { { "search", featureSearch } }, "Nothing matches \"{search}\".");
			Util::TextUnformattedDisabled(noResults.c_str());
			ImGui::PopTextWrapPos();
		}
		ImGui::GetStateStorage()->SetFloat(heightId, ImGui::GetCursorPosY() - from);
		ImGui::PopStyleVar();
	}
	ImGui::EndChild();
}

void FeatureListRenderer::RenderRightColumn(
	const std::vector<MenuFuncInfo>& menuList,
	size_t selectedMenu,
	std::string& pendingFeatureSelection,
	const Hooks& hooks)
{
	if (selectedMenu < menuList.size()) {
		// A newly opened page fades in; the key is the page itself, so the rebuilt list does not restart it
		Util::Anim::PageFade fade(ImGui::GetID(EntryKey(menuList[selectedMenu]).c_str()));
		std::visit(DrawMenuVisitor{ pendingFeatureSelection, hooks }, menuList[selectedMenu]);
	} else {
		BrowserUI::EmptyState(T("menu.features.select_item_left", "Please select an item on the left."));
	}
}

bool FeatureListRenderer::ListRows::PageRow(const BuiltInMenu& menu, bool selected)
{
	const std::string label = std::format("{}###{}", menu.name, menu.id);
	if (menu.id != MenuPageIds::kCSEditor) {
		const bool issues = menu.id == MenuPageIds::kIssues;
		return Auralis::OrbitRow(label.c_str(), selected, issues ? globals::menu->GetSettings().Theme.StatusPalette.Error : ImGui::GetStyleColorVec4(ImGuiCol_Text), true);
	}

	// Launcher row, the open page stays where it is
	const bool canOpen = EditorWindow::CanBeOpen();
	if (Auralis::OrbitRow(label.c_str(), false, ImGui::GetStyleColorVec4(canOpen ? ImGuiCol_Text : ImGuiCol_TextDisabled), false)) {
		if (canOpen)
			CSEditor::OpenEditorWindow();
		else
			EditorWindow::GetSingleton()->WarnOpeningBlocked();
	}
	Util::HoverTip(canOpen ? T("menu.features.cs_editor_tooltip", "Opens the Auralis Editor window") : T("menu.features.cs_editor_needs_save", "Load a save to open the Auralis Editor"));
	return false;
}

bool FeatureListRenderer::ListRows::FeatureRow(Feature* feat, bool selected, bool inPinnedSection)
{
	const auto featureName = feat->GetShortName();
	bool isDisabled = globals::state->IsFeatureDisabled(featureName);
	bool isLoaded = feat->loaded;
	bool hasFailedMessage = !feat->failedLoadedMessage.empty();
	auto& themeSettings = globals::menu->GetSettings().Theme;

	ImVec4 textColor;

	// Determine the text color based on the state
	if (isDisabled) {
		textColor = themeSettings.StatusPalette.Disable;
	} else if (isLoaded) {
		textColor = ImGui::GetStyleColorVec4(ImGuiCol_Text);
	} else if (hasFailedMessage) {
		textColor = feat->version.empty() ? themeSettings.StatusPalette.Disable : themeSettings.StatusPalette.Error;
	} else {
		// Installed but not loaded means the feature is only pending a restart (green),
		// otherwise it is simply missing (grey).
		textColor = feat->installed ? themeSettings.StatusPalette.RestartNeeded : themeSettings.StatusPalette.Disable;
	}

	if (isLoaded && !isDisabled && !feat->HasSettings())
		textColor = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);

	ImGui::PushID(inPinnedSection ? "Pinned" : "Listed");
	ImGui::PushID(featureName.c_str());

	const bool isUtility = feat->GetCategory() == FeatureCategories::kUtility;
	const bool picked = Auralis::OrbitRow(std::format("{}###Row", feat->GetDisplayName()).c_str(), selected, textColor, !isUtility);
	const ImVec2 rowMin = ImGui::GetItemRectMin();
	const float rowHeight = ImGui::GetItemRectSize().y;
	const float em = ImGui::GetFontSize();
	if (isLoaded && !isDisabled && !selected && globals::state->HasUserEdits(feat))
		ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(rowMin.x + em * 0.7f, rowMin.y + rowHeight * 0.5f), em * 0.13f, ImGui::GetColorU32(Util::Colors::GetSuccess()));
	if (g_scrollToSelection && selected && !ImGui::IsItemVisible())
		ImGui::SetScrollHereY();
	RenderRowContextMenu(feat);

	// The stage badge sits right after the name, regardless of loaded state
	if (const auto stage = feat->GetReleaseStage(); stage != Feature::ReleaseStage::Release) {
		ImGui::SameLine();
		DrawStageBadge(stage, rowHeight);
	}

	// A feature only authored for other scenes still gets a hollow dot, so its settings stay discoverable.
	if (auto* sceneManager = globals::sceneSettingsManager; sceneManager->HasAnySceneEntriesForFeature(featureName)) {
		const bool applying = sceneManager->IsFeatureOverridingBase(featureName);
		ImGui::SameLine();
		Util::DrawInlineIndicatorDot(ImGui::GetColorU32(Util::Colors::GetInfo()), applying);
		if (auto _tt = Util::HoverTooltipWrapper())
			ImGui::TextUnformatted(applying ?
									   T("menu.features.scene_indicator_overriding",
										   "Scene Manager is overriding settings here. Blue settings show its values.") :
									   T("menu.features.scene_indicator_configured",
										   "Has Scene Manager settings for other times, weathers or locations."));

		if (sceneManager->HasSketches(featureName)) {
			ImGui::SameLine();
			Util::DrawInlineIndicatorDot(ImGui::GetColorU32(Util::Colors::GetSuccess()), true);
			if (auto _tt = Util::HoverTooltipWrapper())
				ImGui::TextUnformatted(T("menu.features.scene_indicator_sketched",
					"Has settings sketched over the Scene Manager's values. They revert once you leave this feature."));
		}
	}

	const auto& search = globals::menu->featureSearch;
	if (!inPinnedSection && !search.empty()) {
		const auto& hits = GetSearchHits(search);
		if (const auto it = hits.find(feat); it != hits.end() && !it->second.nameMatch && !it->second.settingLabel.empty()) {
			MenuFonts::FontRoleGuard subtextGuard(Menu::FontRole::Subtext);
			const std::string hint = it->second.extraSettings > 0 ? std::format("{} (+{})", it->second.settingLabel, it->second.extraSettings) : it->second.settingLabel;
			const float indent = em * (1.1f + ThemeManager::Constants::FEATURE_LIST_HINT_INDENT_EM);
			ImGui::Indent(indent);
			Util::TextUnformattedDisabled(hint.c_str());
			ImGui::Unindent(indent);
		}
	}

	ImGui::PopID();
	ImGui::PopID();
	return picked;
}

void FeatureListRenderer::ListRows::RenderRowContextMenu(Feature* feat) const
{
	if (!ImGui::BeginPopupContextItem("##FeatureRowMenu"))
		return;

	{
		// Scoped so the font pops before EndPopup closes the popup
		MenuFonts::FontRoleGuard menuFont(Menu::FontRole::Body);
		auto* state = globals::state;
		const auto featureName = feat->GetShortName();
		const bool isLoaded = feat->loaded;
		const bool isDisabled = state->IsFeatureDisabled(featureName);

		const bool canPin = isLoaded && feat->GetCategory() != FeatureCategories::kUtility;
		if (ImGui::MenuItem(globals::menu->IsFeaturePinned(featureName) ? T("menu.features.unpin", "Unpin") : T("menu.features.pin", "Pin to Top"), nullptr, false, canPin))
			ToggleFavorite(feat);
		if (!canPin)
			Util::AddTooltip(T("menu.features.pin_needs_loaded", "Only loaded features can be pinned"), Util::kTooltipWhenDisabled);

		const bool canRestore = isLoaded && !isDisabled && feat->HasSettings();
		if (ImGui::MenuItem(T("menu.features.restore_defaults", "Restore Defaults"), nullptr, false, canRestore && (!feat->UsesMainSettings() || state->HasUserEdits(feat))))
			RestoreFeatureDefaults(hooks, feat);
		Util::AddTooltip(canRestore ? T("menu.features.restore_defaults_tooltip", "Restore defaults: clears your edits to this feature, back to what defaults and your Baseline presets set.\nRevert undoes this until you save.") :
		                              T("menu.features.restore_unavailable", "Only loaded features with settings can be restored"),
			Util::kTooltipWhenDisabled);

		if (ImGui::MenuItem(T("menu.features.load_at_boot", "Load at Boot"), nullptr, !isDisabled)) {
			const bool disabled = feat->ToggleAtBootSetting();
			globals::menu->MarkFeatureEdited(feat);
			logger::info("{}: {} at boot.", featureName, disabled ? "Disabled" : "Enabled");
		}
		Util::AddTooltip(T("menu.features.load_at_boot_tooltip", "Whether the game loads this feature at startup. Takes effect after a restart."));

		ImGui::Separator();
		if (ImGui::MenuItem(T("menu.features.copy_name", "Copy Name")))
			ImGui::SetClipboardText(feat->GetDisplayName().c_str());
	}
	ImGui::EndPopup();
}

void FeatureListRenderer::DrawMenuVisitor::operator()(const BuiltInMenu& menu)
{
	const bool editedBefore = WasItemEditedThisFrame();
	const float em = ImGui::GetFontSize();
	const ImVec2 room = ImGui::GetContentRegionAvail();
	const ImVec2 topRight(ImGui::GetCursorScreenPos().x + room.x, ImGui::GetCursorScreenPos().y);
	const float cardWidth = em * 18.0f;
	const bool showCard = menu.id == MenuPageIds::kGeneral && room.x > cardWidth + em * 30.0f && room.y > em * 24.0f;
	if (showCard) {
		ImGui::SetCursorScreenPos(ImVec2(topRight.x - cardWidth, topRight.y + em * 0.5f));
		Auralis::AboutCard(Auralis::AboutPicture(), T("menu.about.title", "About Auralis"),
			T("menu.about.body", "A next generation Skyrim Community Shader Fork, delivering stunning visuals, enhanced lighting and atmosphere, while staying true to the vanilla feel."),
			T("menu.about.quote", "Experience Skyrim like never before."), cardWidth);
		ImGui::SetCursorScreenPos(ImVec2(topRight.x - room.x, topRight.y));
	}
	if (ImGui::BeginChild("##FeatureConfigFrame", { showCard ? room.x - cardWidth - em : 0.0f, 0 }, ImGuiChildFlags_AlwaysUseWindowPadding)) {
		if (!menu.description.empty()) {
			DrawPageTitle(menu.name, "");
			DrawPageDescription(menu.description);
			ImGui::Separator();
		}
		menu.func();
	}
	ImGui::EndChild();
	if (!editedBefore && WasItemEditedThisFrame() && !globals::menu->AreSettingEditsIgnored())
		globals::menu->MarkUnsavedChanges();
}

void FeatureListRenderer::DrawMenuVisitor::operator()(const PinnedFeature& pinned)
{
	(*this)(pinned.feature);
}

void FeatureListRenderer::DrawMenuVisitor::operator()(Feature* feat)
{
	const auto featureName = feat->GetShortName();
	bool isDisabled = globals::state->IsFeatureDisabled(featureName);
	bool isLoaded = feat->loaded;
	bool hasFailedMessage = !feat->failedLoadedMessage.empty();

	if (hooks.onFeatureShown)
		hooks.onFeatureShown(feat);

	globals::menu->BeginFeatureEditTracking(feat);
	const bool editedBefore = WasItemEditedThisFrame();
	featureChanged = false;

	if (ImGui::BeginChild("##FeatureConfigFrame", { 0, 0 }, ImGuiChildFlags_AlwaysUseWindowPadding)) {
		// Render feature header with integrated action buttons
		RenderFeatureHeader(feat, isDisabled, isLoaded);

		// Render feature settings content
		RenderFeatureSettings(feat, isDisabled, isLoaded, hasFailedMessage);
	}
	ImGui::EndChild();

	globals::menu->EndFeatureEditTracking(feat, featureChanged || (!editedBefore && WasItemEditedThisFrame()));
	globals::menu->IgnoreSettingEditsThisFrame();
	// Render reactive constraint warning outside the child window so it can appear as a top-level popup
	DrawConstraintWarningDialog(pendingFeatureSelection);
}

void FeatureListRenderer::DrawMenuVisitor::DrawFeatureContent(Feature* feat)
{
	const bool isDisabled = globals::state->IsFeatureDisabled(feat->GetShortName());
	const bool isLoaded = feat->loaded;
	const bool hasFailedMessage = !feat->failedLoadedMessage.empty();

	if (hooks.onFeatureShown)
		hooks.onFeatureShown(feat);

	RenderFeatureHeader(feat, isDisabled, isLoaded);
	RenderFeatureSettings(feat, isDisabled, isLoaded, hasFailedMessage);
}

void FeatureListRenderer::DrawEmbeddedFeaturePage(Feature* feat)
{
	static const Hooks noHooks{};
	std::string pendingFeatureSelection;
	DrawMenuVisitor{ pendingFeatureSelection, g_activeHooks ? *g_activeHooks : noHooks }.DrawFeatureContent(feat);
	DrawConstraintWarningDialog(pendingFeatureSelection);
	if (!pendingFeatureSelection.empty())
		globals::menu->SelectFeatureMenu(pendingFeatureSelection);
}

void FeatureListRenderer::RunFeatureCommand(Feature* feat, const std::function<void()>& command)
{
	if (g_activeHooks && g_activeHooks->runFeatureCommand)
		g_activeHooks->runFeatureCommand(feat, command);
	else
		command();
}

namespace
{
	/** @brief Table of a feature's edited settings with their current and base values, for the Modified chip's tooltip. */
	void RenderUserEditsList(Feature* feat)
	{
		const auto edits = globals::state->GetUserEdits(feat);
		const auto* base = globals::state->GetFeatureBase(feat->GetName());
		const auto rows = Util::Settings::GetExportSettings(feat->GetShortName(), edits);
		if (rows.empty() || !ImGui::BeginTable("##UserEdits", 3, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg))
			return;
		ImGui::TableSetupColumn(T("menu.features.modified_list_setting", "Setting"));
		ImGui::TableSetupColumn(T("menu.features.modified_list_value", "Value"));
		ImGui::TableSetupColumn(T("menu.features.modified_list_default", "Default"));
		ImGui::TableHeadersRow();
		for (const auto& row : rows) {
			const nlohmann::json::json_pointer pointer(row.path);
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(row.label.c_str());
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(Util::Settings::FormatValue(edits.at(pointer)).c_str());
			ImGui::TableNextColumn();
			if (base && base->contains(pointer))
				ImGui::TextDisabled("%s", Util::Settings::FormatValue(base->at(pointer)).c_str());
		}
		ImGui::EndTable();
	}
}

void FeatureListRenderer::DrawMenuVisitor::RunFeatureCommand(Feature* feat, const std::function<void()>& command) const
{
	if (hooks.runFeatureCommand)
		hooks.runFeatureCommand(feat, command);
	else
		command();
}

void FeatureListRenderer::DrawMenuVisitor::RenderDisabledAtBootNotice(Feature* feat)
{
	BrowserUI::EmptyState(T("menu.features.settings_hidden_disabled", "Feature settings are hidden because this feature is disabled at boot."),
		T("menu.features.enable_at_boot_hint", "Load it at boot to use it the next time the game starts."));
	ImGui::Spacing();
	const char* label = T("menu.features.enable_at_boot", "Enable at Boot");
	const float width = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (ImGui::GetContentRegionAvail().x - width) * 0.5f));
	if (Util::Button(label)) {
		const bool disabled = feat->ToggleAtBootSetting();
		globals::menu->MarkFeatureEdited(feat);
		logger::info("{}: {} at boot.", feat->GetShortName(), disabled ? "Disabled" : "Enabled");
	}
}

void FeatureListRenderer::DrawMenuVisitor::RenderFeatureHeader(Feature* feat, bool isDisabled, bool isLoaded)
{
	auto& themeSettings = globals::menu->GetSettings().Theme;
	const auto featureName = feat->GetShortName();
	const auto& style = ImGui::GetStyle();

	const float buttonPadding = ThemeManager::Constants::BUTTON_PADDING;
	const float frameHeight = ImGui::GetFrameHeight();

	const char* baselinesButtonText = T("menu.features.use_baselines", "Use Baselines");
	const char* restoreButtonText = T("menu.features.restore_defaults", "Restore Defaults");
	const char* bootLabel = T("menu.features.load_at_boot", "Load at Boot");
	const float bootToggleWidth = frameHeight * 1.6f;
	const float baselinesButtonWidth = ImGui::CalcTextSize(baselinesButtonText).x + buttonPadding;
	const float restoreButtonWidth = ImGui::CalcTextSize(restoreButtonText).x + ImGui::GetFontSize() + style.ItemInnerSpacing.x + buttonPadding;

	const bool canExport = !isDisabled && isLoaded && FeatureOverwritesPanel::HasExportableSettings(feat);
	const bool canRestoreDefaults = !isDisabled && isLoaded && feat->HasSettings();
	// Offered while the user's edits hide values one of their Baseline packs sets.
	const bool canUseBaselines = canRestoreDefaults && feat->UsesMainSettings() && globals::state->HasEditsUnderBaselines(feat);
	const bool canPin = isLoaded && feat->IsInMenu() && feat->GetCategory() != FeatureCategories::kUtility;

	float actionsWidth = ImGui::CalcTextSize(bootLabel).x + style.ItemInnerSpacing.x + bootToggleWidth;
	if (canPin)
		actionsWidth += frameHeight + style.ItemSpacing.x;
	if (canExport)
		actionsWidth += frameHeight + style.ItemSpacing.x;
	if (canUseBaselines)
		actionsWidth += baselinesButtonWidth + style.ItemSpacing.x;
	if (canRestoreDefaults)
		actionsWidth += restoreButtonWidth + style.ItemSpacing.x;

	auto drawActions = [&]() {
		bool first = true;
		auto nextItem = [&first](float width) {
			if (!first) {
				ImGui::SameLine();
				if (ImGui::GetContentRegionAvail().x < width)
					ImGui::NewLine();
			}
			first = false;
		};

		if (canPin) {
			nextItem(frameHeight);
			const bool pinned = globals::menu->IsFeaturePinned(featureName);
			const ImU32 starColor = ImGui::GetColorU32(pinned ? ImGuiCol_CheckMark : ImGuiCol_TextDisabled);
			if (Util::Icons::IconButton("##PinFeature", pinned ? Util::Icons::Kind::StarFilled : Util::Icons::Kind::Star, starColor))
				globals::menu->SetFeaturePinned(featureName, !pinned);
			if (auto _tt = Util::HoverTooltipWrapper()) {
				ImGui::Text("%s", pinned ? T("menu.features.unpin_tooltip", "Remove from the Pinned section.") :
				                           T("menu.features.pin_tooltip", "Pin to the top of the feature list."));
			}
		}

		if (canExport) {
			nextItem(frameHeight);
			FeatureOverwritesPanel::DrawExportButton(feat, "##ExportOverwrite");
		}

		if (canUseBaselines) {
			nextItem(baselinesButtonWidth);
			if (Util::Button(baselinesButtonText, { baselinesButtonWidth, 0 })) {
				RunFeatureCommand(feat, [feat] { globals::state->ClearFeatureEditsUnderBaselines(feat); });
				featureChanged = true;
			}
			if (auto _tt = Util::HoverTooltipWrapper()) {
				ImGui::Text("%s", T("menu.features.use_baselines_tooltip",
									  "Use Baseline preset values: your changes override settings your Baseline presets set. "
									  "Click to drop those changes and use the presets' values. Your other changes stay."));
			}
		}

		if (canRestoreDefaults) {
			nextItem(restoreButtonWidth);
			if (Util::Icons::Button(restoreButtonText, Util::Icons::Kind::Reload, { restoreButtonWidth, 0 })) {
				RestoreFeatureDefaults(hooks, feat);
				featureChanged = true;
			}
			if (auto _tt = Util::HoverTooltipWrapper()) {
				ImGui::Text("%s", T("menu.features.restore_defaults_tooltip", "Restore defaults: clears your edits to this feature, back to what defaults and your Baseline presets set.\nRevert undoes this until you save."));
			}
		}

		// Enable/Disable at boot toggle
		nextItem(ImGui::CalcTextSize(bootLabel).x + style.ItemInnerSpacing.x + bootToggleWidth);
		bool bootEnabled = !isDisabled;
		auto bootTooltip = [isDisabled]() {
			if (auto _tt = Util::HoverTooltipWrapper()) {
				ImGui::Text(
					T("menu.features.boot_toggle_tooltip",
						"Toggle feature loading at boot.\n"
						"Current state: %s\n"
						"Restart required for changes to take effect.\n"
						"Disabling removes performance impact."),
					!isDisabled ? T("menu.features.enabled", "Enabled") : T("menu.features.disabled", "Disabled"));
			}
		};

		const ImVec2 labelPos = ImGui::GetCursorScreenPos();
		const ImVec2 labelSize = ImGui::CalcTextSize(bootLabel);
		bool toggled = ImGui::InvisibleButton("##BootLabel", ImVec2(labelSize.x, frameHeight));
		ImGui::GetWindowDrawList()->AddText(ImVec2(labelPos.x, labelPos.y + (frameHeight - labelSize.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), bootLabel);
		bootTooltip();

		ImGui::SameLine(0.0f, style.ItemInnerSpacing.x);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + frameHeight * 0.1f);
		{
			const bool failed = !feat->failedLoadedMessage.empty();
			if (failed)
				ImGui::PushStyleColor(ImGuiCol_Text, themeSettings.StatusPalette.Error);
			toggled = Util::FeatureToggle("##BootToggle", &bootEnabled) || toggled;
			if (failed)
				ImGui::PopStyleColor();
		}
		bootTooltip();

		if (toggled) {
			bool newState = feat->ToggleAtBootSetting();
			featureChanged = true;
			logger::info("{}: {} at boot.", featureName, newState ? "Disabled" : "Enabled");
		}
	};

	const float availableWidth = ImGui::GetContentRegionAvail().x;
	const ImVec2 titleStartPos = ImGui::GetCursorScreenPos();

	auto [description, keyFeatures] = feat->GetFeatureSummary();
	(void)keyFeatures;  // Not used for subtitle display

	const auto title = DrawPageTitle(feat->GetDisplayName(), isLoaded ? feat->version : "", feat->GetReleaseStage());
	const ImVec2 cursorAfterTitle = ImGui::GetCursorScreenPos();

	// Quiet marker while the feature differs from its defaults; clicking restores them
	float titleWidth = title.width;
	if (canRestoreDefaults && feat->UsesMainSettings() && globals::state->HasUserEdits(feat)) {
		const char* modifiedLabel = T("menu.features.modified_chip", "Modified");
		const ImVec4 secondary = Util::Colors::GetSecondary();
		float chipWidth = 0.0f;
		bool restore = false;
		{
			MenuFonts::FontRoleGuard subtext(Menu::FontRole::Subtext);
			chipWidth = BrowserUI::MeasureChip(modifiedLabel, true);
			ImGui::SetCursorScreenPos(ImVec2(titleStartPos.x + title.width + style.ItemSpacing.x, titleStartPos.y + title.height - frameHeight));
			ImGui::PushStyleColor(ImGuiCol_Text, secondary);
			restore = BrowserUI::Chip("##FeatureModified", modifiedLabel, Icons::TI(ICON_TI_PENCIL), &secondary);
			ImGui::PopStyleColor();
		}
		if (auto _tt = Util::HoverTooltipWrapper()) {
			ImGui::TextUnformatted(T("menu.features.modified_chip_tooltip", "Differs from the defaults and your Baseline presets. Click to restore defaults."));
			if (ImGui::GetIO().KeyShift)
				RenderUserEditsList(feat);
			else
				ImGui::TextDisabled("%s", T("menu.features.modified_chip_shift_hint", "Hold Shift to list the edited settings."));
		}
		if (restore) {
			RestoreFeatureDefaults(hooks, feat);
			featureChanged = true;
		}
		titleWidth += style.ItemSpacing.x + chipWidth;
		ImGui::SetCursorScreenPos(cursorAfterTitle);
	}

	if (!isDisabled && isLoaded) {
		const bool inlineWithoutChip = titleWidth + style.ItemSpacing.x * 2.0f + actionsWidth <= availableWidth;
		const float chipRightLimit = titleStartPos.x + availableWidth - (inlineWithoutChip ? actionsWidth + style.ItemSpacing.x * 2.0f : 0.0f);
		ImGui::SetCursorScreenPos(ImVec2(titleStartPos.x + titleWidth + style.ItemSpacing.x, titleStartPos.y + title.height - frameHeight));
		if (ProfilingRenderer::RenderFeatureCostChip(featureName, chipRightLimit))
			titleWidth = std::max(titleWidth, ImGui::GetItemRectMax().x - titleStartPos.x);
		ImGui::SetCursorScreenPos(cursorAfterTitle);
	}

	const bool actionsInline = titleWidth + style.ItemSpacing.x * 2.0f + actionsWidth <= availableWidth;
	if (actionsInline) {
		ImGui::SetCursorScreenPos(ImVec2(titleStartPos.x + availableWidth - actionsWidth, titleStartPos.y + (title.height - frameHeight) * 0.5f));
		drawActions();
		ImGui::SetCursorScreenPos(cursorAfterTitle);
	}

	DrawPageDescription(description);

	if (!actionsInline) {
		ImGui::Spacing();
		drawActions();
	}

	// Drawn after all header items so the modal cannot clobber their hover state.
	if (canExport)
		FeatureOverwritesPanel::DrawExport();

	ImGui::Separator();
}

void FeatureListRenderer::DrawMenuVisitor::RenderFeatureSettings(Feature* feat, bool isDisabled, bool isLoaded, bool hasFailedMessage)
{
	auto& themeSettings = globals::menu->GetSettings().Theme;

	if (isDisabled) {
		RenderDisabledAtBootNotice(feat);
	} else {
		if (isLoaded) {
			DrawFeatureBody(feat);
		} else {
			if (FeatureIssues::IsObsoleteFeature(feat->GetShortName())) {
				feat->DrawUnloadedUI();
			} else if (feat->installed) {
				ImGui::Text("%s", T("menu.features.available_after_restart", "This feature will be available after restart."));
			} else {
				feat->DrawUnloadedUI();
				if (!feat->GetFeatureModLink().empty()) {
					ImGui::Spacing();
					auto featureModLink = feat->GetFeatureModLink();
					const auto downloadText = std::vformat(
						T("menu.features.download_link", "Click here to download this feature ({})"), std::make_format_args(featureModLink));
					if (Util::Selectable(downloadText.c_str()))
						ShellExecuteA(nullptr, "open", featureModLink.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
					Util::HoverTip(T("menu.features.download_tooltip", "Download the feature from the mod page."));
				}
			}
		}
	}

	if (hasFailedMessage && feat->DrawFailLoadMessage() && !FeatureIssues::IsObsoleteFeature(feat->GetShortName())) {
		ImGui::Spacing();
		Util::SeparatorTextWithFont(T("menu.features.error_header", "Error"), Menu::FontRole::Subheading);
		ImGui::TextColored(themeSettings.StatusPalette.Error, "%s", feat->failedLoadedMessage.c_str());
	}
}

void FeatureListRenderer::DrawConstraintWarningDialog(std::string& pendingFeatureSelection)
{
	if (!g_reactiveWarningShow)
		return;

	constexpr const char* popupId = "###SettingChangeWarning";
	const std::string popupTitle = fmt::format("{}{}", T("menu.features.setting_change_warning_title", "Setting Change Warning"), popupId);

	// Idempotent while the popup is open, so it is safe to call every frame while the flag is set
	ImGui::OpenPopup(popupId);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));

	if (Util::BeginPopupModalWithRoundedClose(popupTitle.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::TextWrapped("%s", T("menu.features.settings_adjusted_warning", "Some of your settings have been automatically adjusted due to feature incompatibilities."));
		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();

		std::string navigationTarget;  // Set on a link click so the table and popup still end cleanly.

		// Table columns: Impacted Feature | Setting | Constrained By | Forced To
		if (ImGui::BeginTable("##ReactiveConstraintTable", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
			ImGui::TableSetupColumn(T("menu.features.col_impacted_feature", "Impacted Feature"), ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupColumn(T("menu.features.col_setting", "Setting"), ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupColumn(T("menu.features.col_constrained_by", "Constrained By"), ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupColumn(T("menu.features.col_forced_to", "Forced To"), ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableHeadersRow();

			size_t rowIndex = 0;
			for (const auto& [settingId, result] : g_reactiveWarningConstraints) {
				ImGui::TableNextRow();

				// Impacted feature: click to navigate to it
				ImGui::TableSetColumnIndex(0);
				auto* target = Feature::FindFeatureByShortName(settingId.featureShortName);
				const std::string targetDisplayName = target ? target->GetDisplayName() : settingId.featureShortName;
				if (Util::Selectable(fmt::format("{}##imp{}", targetDisplayName, rowIndex).c_str())) {
					navigationTarget = settingId.featureShortName;
					break;
				}
				if (auto _tt = Util::HoverTooltipWrapper())
					ImGui::Text(T("menu.features.click_to_navigate", "Click to navigate to %s"), targetDisplayName.c_str());

				ImGui::TableSetColumnIndex(1);
				ImGui::Text("%s", settingId.settingPath.c_str());

				// Constraining features: click the first to navigate to it
				ImGui::TableSetColumnIndex(2);
				if (!result.sources.empty()) {
					if (Util::Selectable(fmt::format("{}##src{}", result.sources[0].featureName, rowIndex).c_str())) {
						navigationTarget = result.sources[0].featureShortName;
						break;
					}
					if (auto _tt = Util::HoverTooltipWrapper()) {
						ImGui::Text(T("menu.features.click_to_navigate", "Click to navigate to %s"), result.sources[0].featureName.c_str());
						if (result.sources.size() > 1) {
							ImGui::Separator();
							for (size_t i = 1; i < result.sources.size(); ++i)
								ImGui::Text(T("menu.features.also_feature", "Also: %s"), result.sources[i].featureName.c_str());
						}
						ImGui::Separator();
						ImGui::Text("%s", result.sources[0].reason.c_str());
					}
				}

				ImGui::TableSetColumnIndex(3);
				ImGui::Text("%s", FeatureConstraints::FormatConstraintValue(result.forcedValue).c_str());

				rowIndex++;
			}

			ImGui::EndTable();
		}

		const bool escapePressed = !ImGui::GetIO().WantTextInput && ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
		if (escapePressed)
			Util::NotifyEscapeHandledByPopup();
		if (!navigationTarget.empty() || escapePressed) {
			if (!navigationTarget.empty())
				pendingFeatureSelection = navigationTarget;
			g_reactiveWarningShow = false;
			g_reactiveWarningConstraints.clear();
			ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
			return;
		}

		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();

		ImGui::TextWrapped(
			"%s",
			T("menu.features.constraints_explanation",
				"These settings are disabled in their respective feature menus while the constraints are active. "
				"Adjust the constraining features to remove them."));

		ImGui::Spacing();

		ImGui::Checkbox(T("menu.features.dont_show_warning", "Don't show this warning again"), &g_dontShowAgainCheckbox);

		ImGui::Spacing();

		constexpr float buttonWidth = ThemeManager::Constants::POPUP_BUTTON_WIDTH;
		const float offset = (ImGui::GetWindowWidth() - buttonWidth) * 0.5f;
		if (offset > 0)
			ImGui::SetCursorPosX(offset);

		if (Util::Button(T("menu.features.ok_button", "OK"), ImVec2(buttonWidth, 0))) {
			if (g_dontShowAgainCheckbox)
				globals::menu->GetSettings().SkipConstraintWarning = true;
			g_reactiveWarningShow = false;
			g_reactiveWarningConstraints.clear();
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	} else {
		// Closed from outside (e.g. a click away): drop the pending warning
		g_reactiveWarningShow = false;
		g_reactiveWarningConstraints.clear();
	}
}
