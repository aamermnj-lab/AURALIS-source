#pragma once

struct ColoredFires : Feature
{
	virtual inline std::string GetName() override { return "Colored Fires"; }
	virtual std::string GetDisplayName() override { return T("feature.colored_fires.name", "Colored Fires"); }
	virtual inline std::string GetShortName() override { return "ColoredFires"; }
	virtual std::string_view GetCategory() const override { return FeatureCategories::kLighting; }
	virtual std::pair<std::string, std::vector<std::string>> GetFeatureSummary() override
	{
		return { T("feature.colored_fires.description", "Recolors flames and their light in ruins, hives and lairs."),
			{ T("feature.colored_fires.key_feature_1", "Own color per place type: Nordic ruins, Dwemer ruins, Falmer hives and more"),
				T("feature.colored_fires.key_feature_2", "Flames keep their shape and glow, only the color changes"),
				T("feature.colored_fires.key_feature_3", "Fire lights follow the flame color"),
				T("feature.colored_fires.key_feature_4", "Everything goes back to normal when you leave") } };
	}

	static constexpr int kPlaceCount = 6;
	static constexpr int kPaletteCount = 8;

	struct Place
	{
		bool Enabled = false;
		int Palette = 0;
		std::array<float, 3> LightColor{ 0.35f, 0.55f, 1.0f };
		float LightMix = 1.0f;
		float LightStrength = 1.0f;
		float FlameBrightness = 1.0f;
	};

	static std::array<Place, kPlaceCount> DefaultPlaces()
	{
		std::array<Place, kPlaceCount> p{};
		const std::array<std::array<float, 3>, kPlaceCount> light = { { { 0.35f, 0.55f, 1.0f }, { 0.3f, 0.95f, 0.9f }, { 0.45f, 1.0f, 0.4f }, { 0.7f, 0.35f, 1.0f }, { 1.0f, 0.25f, 0.2f }, { 0.9f, 0.95f, 1.0f } } };
		const std::array<int, kPlaceCount> pal = { 0, 1, 2, 3, 4, 7 };
		for (int i = 0; i < kPlaceCount; ++i) {
			p[i].Enabled = i < 4;
			p[i].Palette = pal[i];
			p[i].LightColor = light[i];
		}
		return p;
	}

	struct Settings
	{
		bool Enabled = false;
		bool InteriorsOnly = true;
		std::array<Place, kPlaceCount> Places = DefaultPlaces();
	};

	Settings settings;

	virtual void DrawSettings() override;
	virtual void LoadSettings(json& o_json) override;
	virtual void SaveSettings(json& o_json) override;
	virtual void RestoreDefaultSettings() override;
	virtual void PostPostLoad() override;
	virtual void OnBeforeInputPoll() override;
	virtual void GameReset() override { RestoreAll(); }

private:
	struct FlameEdit
	{
		RE::NiPointer<RE::BSEffectShaderProperty> property;
		bool hadPalette = false;
		RE::NiPointer<RE::NiSourceTexture> greyscale;
		RE::NiColorA baseColor;
		float baseColorScale = 1.0f;
	};

	struct LightEdit
	{
		RE::NiPointer<RE::NiLight> light;
		RE::NiColor diffuse;
	};

	int FindPlace() const;
	void ApplyPlace(int place);
	void RecolorObject(RE::NiAVObject* root, const Place& place);
	void RecolorLight(RE::NiLight* light, const Place& place);
	void RestoreAll();
	RE::NiSourceTexture* GetPalette(int index);

	std::vector<FlameEdit> flames;
	std::vector<LightEdit> lights;
	std::unordered_set<RE::NiAVObject*> seen;
	std::array<RE::NiPointer<RE::NiSourceTexture>, kPaletteCount> palettes{};
	RE::TESObjectCELL* lastCell = nullptr;
	int activePlace = -1;
	uint32_t frame = 0;
	bool dirty = true;
};
