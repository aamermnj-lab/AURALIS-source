// SPDX-License-Identifier: GPL-3.0-or-later
#include "ShadowBudget.h"

#include "Globals.h"
#include "I18n/I18n.h"
#include "Utils/DebugSection.h"
#include "Utils/UI.h"

#define I18N_KEY_PREFIX "feature.shadow_budget."

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(ShadowBudget::Settings, Enabled, NearMinTexels, FarMinTexels, DrawBudget, BudgetMinTexels, KeepCharacters)

namespace
{
	struct Cascade
	{
		bool active = false;
		bool keepSkinned = true;
		float minRadius = 0.0f;
		float budgetRadius = 0.0f;
		uint32_t budget = 0;
		uint32_t drawn = 0;
		uint32_t skipped = 0;
	};
	thread_local Cascade cur;

	bool IsSun(RE::BSShadowLight* light)
	{
		return light && *reinterpret_cast<std::uintptr_t*>(light) == RE::VTABLE_BSShadowDirectionalLight[0].address();
	}

	float MapWidth(const RE::BSShadowLight::ShadowmapDescriptor* d)
	{
		const int w = d->port.GetWidth();
		if (w > 0)
			return static_cast<float>(w);
		static RE::Setting* const res = RE::GetINISetting("iShadowMapResolution:Display");
		return res ? static_cast<float>(res->GetInteger()) : 0.0f;
	}

	struct RenderMap
	{
		static void thunk(RE::BSShadowLight* a_light, RE::BSShadowLight::ShadowmapDescriptor* a_descriptor, std::uint32_t* a_count, std::uint32_t a_flags)
		{
			auto& sb = globals::features::shadowBudget;
			if (cur.active || !sb.loaded || !sb.settings.Enabled || !a_descriptor || !IsSun(a_light))
				return func(a_light, a_descriptor, a_count, a_flags);
			auto& descs = a_light->GetRuntimeData().shadowmapDescriptors;
			const auto count = std::min<size_t>({ a_light->shadowMapCount, descs.size(), ShadowBudget::kMaxCascades });
			if (descs.empty() || a_descriptor < descs.data() || static_cast<size_t>(a_descriptor - descs.data()) >= count)
				return func(a_light, a_descriptor, a_count, a_flags);
			const auto i = static_cast<uint32_t>(a_descriptor - descs.data());
			auto* cam = a_descriptor->camera.get();
			if (!cam)
				return func(a_light, a_descriptor, a_count, a_flags);
			const auto& fr = cam->GetRuntimeData2().viewFrustum;
			const float width = MapWidth(a_descriptor);
			const float texel = width > 0.0f ? (fr.fRight - fr.fLeft) / width : 0.0f;
			sb.lastTexel[i] = texel;
			if (!fr.bOrtho || !std::isfinite(texel) || texel <= 0.0f)
				return func(a_light, a_descriptor, a_count, a_flags);

			const float t = count > 1 ? static_cast<float>(i) / static_cast<float>(count - 1) : 0.0f;
			const auto& s = sb.settings;
			cur = { true, s.KeepCharacters, 0.5f * std::lerp(s.NearMinTexels, s.FarMinTexels, t) * texel, 0.5f * s.BudgetMinTexels * texel, s.DrawBudget, 0, 0 };
			func(a_light, a_descriptor, a_count, a_flags);
			sb.lastDrawn[i] = cur.drawn;
			sb.lastSkipped[i] = cur.skipped;
			cur = {};
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct RenderPass
	{
		static void thunk(RE::BSRenderPass* a_pass, std::uint32_t a_technique, bool a_alphaTest, std::uint32_t a_renderFlags)
		{
			if (cur.active && a_pass && a_pass->geometry) {
				auto* geo = a_pass->geometry;
				const float r = geo->worldBound.radius;
				const bool skinned = geo->GetGeometryRuntimeData().skinInstance != nullptr;
				if (r > 0.0f && std::isfinite(r) && !(skinned && cur.keepSkinned)) {
					const bool overBudget = cur.budget && cur.drawn >= cur.budget;
					if (r < cur.minRadius || (overBudget && r < cur.budgetRadius)) {
						++cur.skipped;
						return;
					}
				}
				++cur.drawn;
			}
			func(a_pass, a_technique, a_alphaTest, a_renderFlags);
		}
		static inline REL::Relocation<decltype(thunk)> func;
	};
}

void ShadowBudget::PostPostLoad()
{
	if (REL::Module::IsVR())
		return;
	stl::detour_thunk<RenderMap>(REL::RelocationID(100820, 107604));
	stl::detour_thunk<RenderPass>(REL::RelocationID(100854, 107644));
	hooked = RenderMap::func.address() && RenderPass::func.address();
	logger::info("[ShadowBudget] hooks {}", hooked ? "installed" : "failed, feature does nothing");
}

void ShadowBudget::DrawSettings()
{
	ImGui::Checkbox(T(TKEY("enabled"), "Enable Shadow Budget"), &settings.Enabled);
	if (auto _tt = Util::HoverTooltipWrapper())
		ImGui::Text("%s", T(TKEY("enabled_tooltip"), "Objects smaller than a few shadow map texels make no visible sun shadow, but each one still costs a draw call. This skips them."));

	auto disabled = Util::DisableGuard(!settings.Enabled);
	ImGui::SliderFloat(T(TKEY("near_min"), "Near Cascade Min Size"), &settings.NearMinTexels, 0.0f, 8.0f, "%.1f texels", ImGuiSliderFlags_AlwaysClamp);
	if (auto _tt = Util::HoverTooltipWrapper())
		ImGui::Text("%s", T(TKEY("near_min_tooltip"), "Smallest object, in shadow map texels, that still casts a shadow in the cascade closest to you. 0 keeps everything."));
	ImGui::SliderFloat(T(TKEY("far_min"), "Far Cascade Min Size"), &settings.FarMinTexels, 0.0f, 16.0f, "%.1f texels", ImGuiSliderFlags_AlwaysClamp);
	if (auto _tt = Util::HoverTooltipWrapper())
		ImGui::Text("%s", T(TKEY("far_min_tooltip"), "Same for the farthest cascade. Cascades in between blend from the near value to this one."));
	int budget = static_cast<int>(settings.DrawBudget);
	if (ImGui::SliderInt(T(TKEY("draw_budget"), "Draw Budget per Cascade"), &budget, 0, 4000, budget == 0 ? T(TKEY("no_limit"), "No limit") : "%d", ImGuiSliderFlags_AlwaysClamp))
		settings.DrawBudget = static_cast<uint32_t>(budget);
	if (auto _tt = Util::HoverTooltipWrapper())
		ImGui::Text("%s", T(TKEY("draw_budget_tooltip"), "After this many draws in one cascade, only big objects still cast shadows there. 0 turns the budget off."));
	{
		auto noBudget = Util::DisableGuard(settings.DrawBudget == 0);
		ImGui::SliderFloat(T(TKEY("budget_min"), "Over Budget Min Size"), &settings.BudgetMinTexels, 1.0f, 64.0f, "%.0f texels", ImGuiSliderFlags_AlwaysClamp);
		if (auto _tt = Util::HoverTooltipWrapper())
			ImGui::Text("%s", T(TKEY("budget_min_tooltip"), "Once a cascade is over budget, objects smaller than this stop casting shadows in it."));
	}
	ImGui::Checkbox(T(TKEY("keep_characters"), "Keep Character Shadows"), &settings.KeepCharacters);
	if (auto _tt = Util::HoverTooltipWrapper())
		ImGui::Text("%s", T(TKEY("keep_characters_tooltip"), "People, creatures and anything else with skinned meshes always cast shadows."));
}

void ShadowBudget::DrawDebugSection()
{
	Util::DebugSection section;
	if (!section)
		return;
	ImGui::Text("%s", hooked ? T(TKEY("hooks_on"), "Hooks installed") : T(TKEY("hooks_off"), "Hooks failed, the feature does nothing"));
	for (uint32_t i = 0; i < kMaxCascades; ++i)
		ImGui::Text(T(TKEY("cascade_stats"), "Cascade %u: %u drawn, %u skipped, texel %.1f units"), i, lastDrawn[i].load(), lastSkipped[i].load(), lastTexel[i].load());
}

void ShadowBudget::LoadSettings(json& o_json)
{
	settings = {};
	try {
		if (o_json.is_object())
			settings = o_json.get<Settings>();
	} catch (const std::exception& e) {
		logger::warn("[ShadowBudget] bad settings, using defaults: {}", e.what());
		settings = {};
	}
	auto fix = [](float& v, float lo, float hi, float def) { v = std::isfinite(v) ? std::clamp(v, lo, hi) : def; };
	fix(settings.NearMinTexels, 0.0f, 8.0f, 1.0f);
	fix(settings.FarMinTexels, 0.0f, 16.0f, 3.0f);
	fix(settings.BudgetMinTexels, 1.0f, 64.0f, 16.0f);
	settings.DrawBudget = std::min<uint32_t>(settings.DrawBudget, 4000);
}

void ShadowBudget::SaveSettings(json& o_json)
{
	o_json = settings;
}

void ShadowBudget::RestoreDefaultSettings()
{
	settings = {};
}

#undef I18N_KEY_PREFIX
