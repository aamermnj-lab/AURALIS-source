// SPDX-License-Identifier: GPL-3.0-or-later
#include "ColoredFires.h"

#include "Hooks.h"
#include "I18n/I18n.h"
#include "Utils/UI.h"

#define I18N_KEY_PREFIX "feature.colored_fires."

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ColoredFires::Place, Enabled, Palette, LightColor, LightMix, LightStrength, FlameBrightness)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ColoredFires::Settings, Enabled, InteriorsOnly, Places)

namespace
{
	constexpr std::array<const char*, ColoredFires::kPlaceCount> kPlaceKeywords = {
		"LocTypeDraugrCrypt", "LocTypeDwarvenAutomatons", "LocTypeFalmerHive", "LocTypeVampireLair", "LocTypeWarlockLair", "LocTypeDungeon"
	};
	constexpr std::array<const char*, ColoredFires::kPaletteCount> kPaletteFiles = {
		"blue", "teal", "green", "purple", "red", "pink", "gold", "white"
	};

	bool IsWarm(const RE::NiColor& c)
	{
		return c.red > 0.2f && c.red >= c.green && c.green >= c.blue * 0.9f && c.red > c.blue * 1.4f;
	}

	bool IsFlameTexture(const RE::BSEffectShaderMaterial* mat)
	{
		std::string path = mat->sourceTexturePath.c_str() ? mat->sourceTexturePath.c_str() : "";
		std::ranges::transform(path, path.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
		for (const char* word : { "fire", "flame", "ember", "torch", "candle", "brazier" })
			if (path.find(word) != std::string::npos)
				return true;
		return false;
	}

	void SetEffectMaterial(RE::BSEffectShaderProperty* prop, bool palette, RE::NiSourceTexture* greyscale, const RE::NiColorA& color, float scale)
	{
		auto* base = static_cast<RE::BSEffectShaderMaterial*>(prop->material);
		auto* copy = static_cast<RE::BSEffectShaderMaterial*>(base->Create());
		copy->CopyMembers(base);
		copy->greyscaleTexture = RE::NiPointer(greyscale);
		copy->baseColor = color;
		copy->baseColorScale = scale;
		prop->SetMaterial(copy, true);
		prop->SetFlags(RE::BSShaderProperty::EShaderPropertyFlag8::kGrayscaleToPaletteColor, palette);
		prop->DoClearRenderPasses();
	}
}

RE::NiSourceTexture* ColoredFires::GetPalette(int index)
{
	index = std::clamp(index, 0, kPaletteCount - 1);
	if (!palettes[index]) {
		RE::NiPointer<RE::NiTexture> tex;
		auto path = std::format("textures\\diablo\\coloredfires\\{}.dds", kPaletteFiles[index]);
		RE::BSShaderManager::GetTexture(path.c_str(), true, tex, false);
		if (tex && tex->GetRTTI() == globals::rtti::NiSourceTextureRTTI.get())
			palettes[index] = RE::NiPointer(static_cast<RE::NiSourceTexture*>(tex.get()));
		else
			logger::warn("[ColoredFires] missing palette {}", path);
	}
	return palettes[index].get();
}

int ColoredFires::FindPlace() const
{
	auto* player = RE::PlayerCharacter::GetSingleton();
	auto* cell = player ? player->GetParentCell() : nullptr;
	if (!cell || (settings.InteriorsOnly && !cell->IsInteriorCell()))
		return -1;
	for (auto* loc = player->GetCurrentLocation(); loc; loc = loc->parentLoc) {
		for (int i = 0; i < kPlaceCount; ++i)
			if (settings.Places[i].Enabled && loc->HasKeywordString(kPlaceKeywords[i]))
				return i;
	}
	return -1;
}

void ColoredFires::RecolorLight(RE::NiLight* light, const Place& place)
{
	if (!light)
		return;
	auto& data = light->GetLightRuntimeData();
	if (!IsWarm(data.diffuse) || std::ranges::any_of(lights, [&](const LightEdit& e) { return e.light.get() == light; }))
		return;
	lights.push_back({ RE::NiPointer(light), data.diffuse });
	const float lum = data.diffuse.red * 0.2126f + data.diffuse.green * 0.7152f + data.diffuse.blue * 0.0722f;
	const float tlum = std::max(place.LightColor[0] * 0.2126f + place.LightColor[1] * 0.7152f + place.LightColor[2] * 0.0722f, 1e-3f);
	const float k = lum / tlum * place.LightStrength;
	auto mix = [&](float from, float to) { return std::lerp(from, to * k, std::clamp(place.LightMix, 0.0f, 1.0f)); };
	data.diffuse = { mix(data.diffuse.red, place.LightColor[0]), mix(data.diffuse.green, place.LightColor[1]), mix(data.diffuse.blue, place.LightColor[2]) };
}

void ColoredFires::RecolorObject(RE::NiAVObject* root, const Place& place)
{
	auto* palette = GetPalette(place.Palette);
	RE::BSVisit::TraverseScenegraphGeometries(root, [&](RE::BSGeometry* geo) {
		auto* prop = netimmerse_cast<RE::BSEffectShaderProperty*>(geo->GetGeometryRuntimeData().shaderProperty.get());
		auto* mat = prop ? static_cast<RE::BSEffectShaderMaterial*>(prop->material) : nullptr;
		if (!palette || !mat || !IsFlameTexture(mat))
			return RE::BSVisit::BSVisitControl::kContinue;
		if (std::ranges::any_of(flames, [&](const FlameEdit& e) { return e.property.get() == prop; }))
			return RE::BSVisit::BSVisitControl::kContinue;
		flames.push_back({ RE::NiPointer(prop), prop->flags.any(RE::BSShaderProperty::EShaderPropertyFlag::kGrayscaleToPaletteColor), mat->greyscaleTexture, mat->baseColor, mat->baseColorScale });
		SetEffectMaterial(prop, true, palette, { 1.0f, 1.0f, 1.0f, mat->baseColor.alpha }, mat->baseColorScale * place.FlameBrightness);
		return RE::BSVisit::BSVisitControl::kContinue;
	});
	RE::BSVisit::TraverseScenegraphLights(root, [&](RE::NiPointLight* light) {
		RecolorLight(light, place);
		return RE::BSVisit::BSVisitControl::kContinue;
	});
}

void ColoredFires::ApplyPlace(int index)
{
	auto* cell = RE::PlayerCharacter::GetSingleton()->GetParentCell();
	if (!cell)
		return;
	const auto& place = settings.Places[index];
	const size_t flamesBefore = flames.size(), lightsBefore = lights.size();
	cell->ForEachReference([&](RE::TESObjectREFR* ref) {
		if (!ref)
			return RE::BSContainer::ForEachResult::kContinue;
		if (auto* extra = ref->extraList.GetByType<RE::ExtraLight>(); extra && extra->lightData)
			RecolorLight(extra->lightData->light.get(), place);
		auto* root = ref->Get3D();
		if (root && seen.insert(root).second)
			RecolorObject(root, place);
		return RE::BSContainer::ForEachResult::kContinue;
	});
	if (flames.size() != flamesBefore || lights.size() != lightsBefore)
		logger::info("[ColoredFires] place {} : {} flames, {} lights recolored", index, flames.size(), lights.size());
}

void ColoredFires::RestoreAll()
{
	for (auto& e : flames)
		if (e.property && e.property->material)
			SetEffectMaterial(e.property.get(), e.hadPalette, e.greyscale.get(), e.baseColor, e.baseColorScale);
	for (auto& e : lights)
		if (e.light)
			e.light->GetLightRuntimeData().diffuse = e.diffuse;
	flames.clear();
	lights.clear();
	seen.clear();
	activePlace = -1;
	lastCell = nullptr;
}

void ColoredFires::PostPostLoad()
{
	if (!Hooks::InstallBeforeInputPoll())
		logger::warn("[ColoredFires] input poll hook failed, fires stay vanilla");
}

void ColoredFires::OnBeforeInputPoll()
{
	if (++frame % 30 != 0 && !dirty)
		return;
	auto* player = RE::PlayerCharacter::GetSingleton();
	auto* cell = player ? player->GetParentCell() : nullptr;
	const int place = settings.Enabled ? FindPlace() : -1;
	if (dirty || cell != lastCell || place != activePlace) {
		RestoreAll();
		dirty = false;
		lastCell = cell;
		activePlace = place;
	}
	if (place >= 0)
		ApplyPlace(place);
}

void ColoredFires::DrawSettings()
{
	bool changed = ImGui::Checkbox(T(TKEY("enabled"), "Enable Colored Fires"), &settings.Enabled);
	changed |= ImGui::Checkbox(T(TKEY("interiors_only"), "Interiors Only"), &settings.InteriorsOnly);

	const std::array<const char*, kPlaceCount> names = {
		T(TKEY("place_nordic"), "Nordic Ruins"), T(TKEY("place_dwemer"), "Dwemer Ruins"), T(TKEY("place_falmer"), "Falmer Hives"),
		T(TKEY("place_vampire"), "Vampire Lairs"), T(TKEY("place_warlock"), "Necromancer Lairs"), T(TKEY("place_dungeon"), "Other Dungeons")
	};
	const std::array<const char*, kPaletteCount> colors = {
		T(TKEY("color_blue"), "Blue"), T(TKEY("color_teal"), "Teal"), T(TKEY("color_green"), "Green"), T(TKEY("color_purple"), "Purple"),
		T(TKEY("color_red"), "Red"), T(TKEY("color_pink"), "Pink"), T(TKEY("color_gold"), "Gold"), T(TKEY("color_white"), "Ghost White")
	};

	for (int i = 0; i < kPlaceCount; ++i) {
		auto& p = settings.Places[i];
		ImGui::PushID(i);
		if (ImGui::CollapsingHeader(names[i])) {
			changed |= ImGui::Checkbox(T(TKEY("place_enabled"), "Enabled"), &p.Enabled);
			changed |= ImGui::Combo(T(TKEY("flame_color"), "Flame Color"), &p.Palette, colors.data(), kPaletteCount);
			changed |= ImGui::SliderFloat(T(TKEY("flame_brightness"), "Flame Brightness"), &p.FlameBrightness, 0.2f, 3.0f, "%.2f");
			changed |= ImGui::ColorEdit3(T(TKEY("light_color"), "Light Color"), p.LightColor.data());
			changed |= ImGui::SliderFloat(T(TKEY("light_mix"), "Light Color Blend"), &p.LightMix, 0.0f, 1.0f, "%.2f");
			changed |= ImGui::SliderFloat(T(TKEY("light_strength"), "Light Strength"), &p.LightStrength, 0.2f, 3.0f, "%.2f");
		}
		ImGui::PopID();
	}
	if (changed)
		dirty = true;
}

void ColoredFires::SaveSettings(json& o_json)
{
	o_json = settings;
}

void ColoredFires::LoadSettings(json& o_json)
{
	settings = {};
	if (o_json.is_object())
		settings = o_json.get<Settings>();
	for (auto& p : settings.Places) {
		p.Palette = std::clamp(p.Palette, 0, kPaletteCount - 1);
		p.LightMix = std::clamp(p.LightMix, 0.0f, 1.0f);
		p.LightStrength = std::clamp(p.LightStrength, 0.0f, 5.0f);
		p.FlameBrightness = std::clamp(p.FlameBrightness, 0.0f, 5.0f);
	}
	dirty = true;
}

void ColoredFires::RestoreDefaultSettings()
{
	settings = {};
	dirty = true;
}

#undef I18N_KEY_PREFIX
