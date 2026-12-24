#pragma once

struct ShadowBudget : Feature
{
	virtual inline std::string GetName() override { return "Shadow Budget"; }
	virtual std::string GetDisplayName() override { return T("feature.shadow_budget.name", "Shadow Budget"); }
	virtual inline std::string GetShortName() override { return "ShadowBudget"; }
	virtual std::string_view GetCategory() const override { return FeatureCategories::kShadows; }
	virtual std::pair<std::string, std::vector<std::string>> GetFeatureSummary() override
	{
		return { T("feature.shadow_budget.description", "Skips sun shadow draws for objects too small to show up in the shadow map."),
			{ T("feature.shadow_budget.key_feature_1", "Tiny clutter stops casting sun shadows it could never show"),
				T("feature.shadow_budget.key_feature_2", "Far cascades drop more than near ones"),
				T("feature.shadow_budget.key_feature_3", "Optional draw budget per cascade for busy towns"),
				T("feature.shadow_budget.key_feature_4", "Characters always keep their shadows") } };
	}

	static constexpr uint32_t kMaxCascades = 4;

	struct Settings
	{
		bool Enabled = false;
		float NearMinTexels = 1.0f;
		float FarMinTexels = 3.0f;
		uint32_t DrawBudget = 0;
		float BudgetMinTexels = 16.0f;
		bool KeepCharacters = true;
	};

	Settings settings;
	std::array<std::atomic<uint32_t>, kMaxCascades> lastDrawn{};
	std::array<std::atomic<uint32_t>, kMaxCascades> lastSkipped{};
	std::array<std::atomic<float>, kMaxCascades> lastTexel{};
	bool hooked = false;

	virtual void DrawSettings() override;
	virtual void LoadSettings(json& o_json) override;
	virtual void SaveSettings(json& o_json) override;
	virtual void RestoreDefaultSettings() override;
	virtual void PostPostLoad() override;
	virtual bool HasDebugSection() const override { return true; }
	virtual void DrawDebugSection() override;
};
