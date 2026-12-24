#pragma once

struct BloodyWater : Feature
{
	virtual inline std::string GetName() override { return "Bloody Water"; }
	virtual std::string GetDisplayName() override { return T("feature.bloody_water.name", "Bloody Water"); }
	virtual inline std::string GetShortName() override { return "BloodyWater"; }
	virtual std::string_view GetCategory() const override { return FeatureCategories::kWater; }
	virtual std::pair<std::string, std::vector<std::string>> GetFeatureSummary() override
	{
		return { T("feature.bloody_water.description", "Bodies bleed into the water they lie in, and the blood drifts with the river until it thins out."),
			{ T("feature.bloody_water.key_feature_1", "Blood clouds spread from every fresh body in water"),
				T("feature.bloody_water.key_feature_2", "Follows the river current, stays put in lakes"),
				T("feature.bloody_water.key_feature_3", "Spiders and chaurus bleed green, machines and ghosts not at all"),
				T("feature.bloody_water.key_feature_4", "Can be seen from above and from under the surface") } };
	}

	struct Settings
	{
		bool Enabled = true;
		float Size = 1.0f;
		float Strength = 1.0f;
		float BleedSeconds = 20.0f;
		float FadeSeconds = 60.0f;
		float DriftSpeed = 50.0f;
		std::array<float, 3> Color{ 0.36f, 0.008f, 0.006f };
		int MaxBodies = 8;
		int MaxClouds = 72;
		float MaxDistance = 4500.0f;
		bool OldBodies = false;
		bool GreenBugBlood = true;
		bool DebugLog = false;
	};

	Settings settings;

	virtual void DrawSettings() override;
	virtual void LoadSettings(json& o_json) override;
	virtual void SaveSettings(json& o_json) override;
	virtual void RestoreDefaultSettings() override;
	virtual void DataLoaded() override;
	virtual void GameReset() override;

	bool OwnsBodies() const { return loaded && running && settings.Enabled; }

private:
	bool running = false;
};
