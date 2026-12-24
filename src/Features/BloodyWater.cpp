// SPDX-License-Identifier: GPL-3.0-or-later
#include "BloodyWater.h"

#include <random>

#include "BloodyWater/Flow.h"
#include "I18n/I18n.h"
#include "Utils/UI.h"

#define I18N_KEY_PREFIX "feature.bloody_water."

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(BloodyWater::Settings, Enabled, Size, Strength, BleedSeconds, FadeSeconds, DriftSpeed, Color, MaxBodies, MaxClouds, MaxDistance, OldBodies, GreenBugBlood, DebugLog)

namespace
{
	const BloodyWater::Settings& cfg() { return globals::features::bloodyWater.settings; }

	struct Puff
	{
		RE::NiPointer<RE::NiAVObject> node;
		RE::BSEffectShaderMaterial* mat=nullptr;
		bool on=false, plane=false;
		RE::FormID cell=0;
		RE::NiPoint3 pos;
		float vx=0,vy=0,tx=0,ty=0;
		float t=0,life=60,r0=30,r1=150,a=0,rot=0,spin=0,deep=0,chk=0,out=-1,lift=0;
	};
	struct Body
	{
		float left=0, next=0;
		bool wet=false, green=false;
	};

	struct Pool
	{
		std::vector<Puff> pool;
		std::unordered_map<RE::FormID, Body> bodies;
		std::unordered_set<RE::FormID> died;
		std::unordered_map<std::int64_t, FlowCell> flow;
		std::vector<std::pair<float,RE::ActorHandle>> near_;
		std::mt19937 rng{ 1337 };
		float scan=0;
		int made=0;
		bool dead=false;
	};
	Pool* S=nullptr;
	std::mutex dm;
	std::unordered_set<RE::FormID> justDied;

	float rnd(float a,float b) { return std::uniform_real_distribution<float>(a,b)(S->rng); }

	bool okH(float h) { return std::isfinite(h) && std::fabs(h)<200000.f; }

	void drop(Puff& p)
	{
		if(p.node && p.node->parent)
			p.node->parent->DetachChild(p.node.get());
		p.on=false; p.out=-1;
	}
	void wipe()
	{
		if (!S) return;
		for(auto& p : S->pool) drop(p);
		S->bodies.clear(); S->died.clear(); S->flow.clear(); S->near_.clear();
		S->scan=0;
		std::scoped_lock l(dm);
		justDied.clear();
	}

	bool build(Puff& p)
	{
		struct Args { std::uint32_t lod=0,tex=3; bool a=true,b=false,c=true,post=true; };
		using demand_t=RE::BSResource::ErrorCode(*)(const char*,RE::NiPointer<RE::NiNode>&,const Args&);
		using clone_t=RE::NiObject*(*)(RE::NiObject*);
		static REL::Relocation<demand_t> demand{ REL::RelocationID(74040,75782) };
		static REL::Relocation<clone_t> clone{ REL::RelocationID(68835,70187) };

		auto path=fmt::format("diablo\\bloodywater\\cloud{}.nif", S->made++%3+1);
		RE::NiPointer<RE::NiNode> src;
		demand(path.c_str(),src,Args{});
		if(!src) { logger::error("[BloodyWater] cant load {}",path); return false; }
		auto o=clone(src.get());
		auto n=o ? o->AsNode() : nullptr;
		if(!n) { logger::error("[BloodyWater] clone failed {}",path); return false; }
		p.node.reset(n);

		RE::BSGeometry* geo=nullptr;
		for(auto& c : n->GetChildren()) if(c && c->AsGeometry()) geo=c->AsGeometry();
		auto ef=geo ? netimmerse_cast<RE::BSEffectShaderProperty*>(geo->GetGeometryRuntimeData().shaderProperty.get()) : nullptr;
		if(!ef || !ef->material) { logger::error("[BloodyWater] no effect shader on {}",path); p.node=nullptr; return false; }
		auto base=static_cast<RE::BSEffectShaderMaterial*>(ef->material);
		auto mine=static_cast<RE::BSEffectShaderMaterial*>(base->Create());
		mine->CopyMembers(base);
		ef->SetMaterial(mine,true);
		p.mat=static_cast<RE::BSEffectShaderMaterial*>(ef->material);
		if(!p.mat || p.mat==base) { logger::error("[BloodyWater] material is still shared"); p.node=nullptr; return false; }
		return true;
	}

	bool inTamriel()
	{
		auto w=RE::PlayerCharacter::GetSingleton()->GetWorldspace();
		for(int i=0; w && i<4; i++) {
			if(w->GetFormID()==0x3C) return true;
			if(!w->parentUseFlags.any(RE::TESWorldSpace::ParentUseFlag::kUseLandData)) return false;
			w=w->parentWorld;
		}
		return false;
	}
	bool flowAt(const RE::NiPoint3& v,float& x,float& y)
	{
		x=y=0;
		int cx=(int)std::floor(v.x/4096), cy=(int)std::floor(v.y/4096);
		auto k=((std::int64_t)cx<<32) | (std::uint32_t)cy;
		auto it=S->flow.find(k);
		if(it==S->flow.end()) {
			FlowCell c;
			auto path=fmt::format("Textures\\Water\\skyrim.esm\\flow.{}.{}.dds",cx,cy);
			RE::BSResourceNiBinaryStream s(path);
			if(s.good()) {
				std::vector<std::uint8_t> d(128+64*64*4);
				if(!s.read(d.data(),(std::uint32_t)d.size()) || !c.load(d)) logger::warn("[BloodyWater] odd flow file {}",path);
			}
			if(cfg().DebugLog) logger::info("[BloodyWater] flow {} {} {}",cx,cy,c.px.empty() ? "none" : "ok");
			it=S->flow.emplace(k,std::move(c)).first;
		}
		return it->second.at(v.x-cx*4096.f, v.y-cy*4096.f, x, y);
	}

	int bloodOf(RE::Actor* a)
	{
		if(a->HasKeywordString("ActorTypeDwarven") || a->HasKeywordString("ActorTypeGhost")) return 0;
		if(a->HasKeywordString("ActorTypeUndead") && !a->HasKeywordString("ActorTypeNPC")) return 0;
		auto r=a->GetRace();
		if(!r) return 1;
		if(r->bloodImpactMaterial && r->bloodImpactMaterial->materialID==RE::MATERIAL_ID::kInsect) return cfg().GreenBugBlood ? 2 : 1;
		return r->data.flags.any(RE::RACE_DATA::Flag::kDontShowBloodSpray) ? 0 : 1;
	}

	bool where(RE::Actor* a,RE::NiPoint3& mid,float& h,bool& plane)
	{
		auto d=a->Get3D(false);
		if(!d) return false;
		static const RE::BSFixedString names[]{ "NPC Spine2 [Spn2]","NPC Pelvis [Pelv]","NPC Head [Head]" };
		mid=d->worldBound.center;
		float low=mid.z - std::min(d->worldBound.radius*0.25f,40.f);
		bool got=false;
		for(auto& s : names) {
			auto b=d->GetObjectByName(s);
			if(!b) continue;
			if(!got) { mid=b->world.translate; low=mid.z-6; got=true; }
			low=std::min(low,b->world.translate.z-6);
		}
		auto c=a->GetParentCell();
		plane=false;
		bool w = c && c->GetWaterHeight(mid,h) && okH(h) && h>low && h-mid.z<700;
		if(w) return true;
		h=a->GetWaterHeight();
		plane=true;
		return okH(h) && h>low && h-mid.z<700;
	}

	void look(const RE::NiPoint3& cam)
	{
		auto pl=RE::ProcessLists::GetSingleton();
		if(!pl) return;
		S->near_.clear();
		{
			std::scoped_lock l(dm);
			for(auto id : justDied) { S->bodies.erase(id); S->died.insert(id); }
			justDied.clear();
		}

		auto go=[&](RE::BSTArray<RE::ActorHandle>& arr) {
			for(auto& hd : arr) {
				auto a=hd.get();
				if(!a || a->IsPlayerRef() || !a->Is3DLoaded() || a->IsDisabled() || !a->IsDead()) continue;
				RE::NiPoint3 mid; float h=0; bool pln=false;
				bool wet=where(a.get(),mid,h,pln);
				auto id=a->GetFormID();
				auto it=S->bodies.find(id);
				if(it==S->bodies.end()) {
					Body b;
					int k=bloodOf(a.get());
					b.green = k==2;
					bool fresh=S->died.erase(id) || !wet || cfg().OldBodies;
					b.left = k && fresh ? cfg().BleedSeconds : 0;
					it=S->bodies.emplace(id,b).first;
					if(cfg().DebugLog) logger::info("[BloodyWater] body {:08X} {} blood={} wet={} fresh={}",id,a->GetName(),k,wet,fresh);
				}
				if(cfg().DebugLog && wet!=it->second.wet) logger::info("[BloodyWater] body {:08X} {} water, {:.0f}s of blood left",id,wet?"in":"out of",it->second.left);
				it->second.wet=wet;
				float dd=mid.GetDistance(cam);
				if(wet && it->second.left>0 && dd<cfg().MaxDistance) S->near_.emplace_back(dd,hd);
			}
		};
		go(pl->highActorHandles); go(pl->middleHighActorHandles);
		go(pl->middleLowActorHandles); go(pl->lowActorHandles);
		std::sort(S->near_.begin(),S->near_.end(),[](auto& a,auto& b) { return a.first<b.first; });
		if((int)S->near_.size()>cfg().MaxBodies) S->near_.resize(cfg().MaxBodies);
	}

	void spit(RE::Actor* a,Body& b,const RE::NiPoint3& mid,float h,bool plane,float sp)
	{
		Puff* p=nullptr;
		for(auto& q : S->pool) if(!q.on) { p=&q; break; }
		if(!p) {
			if((int)S->pool.size()>=cfg().MaxClouds) return;
			S->pool.reserve(cfg().MaxClouds);
			Puff q;
			if(!build(q)) { S->dead=true; return; }
			S->pool.push_back(std::move(q));
			p=&S->pool.back();
		}
		auto d=a->Get3D(false);
		auto c=a->GetParentCell();
		auto par=d ? d->parent : nullptr;
		if(!par || !c) return;

		float k=std::clamp(d->worldBound.radius/75.f,0.4f,3.f)*cfg().Size;
		p->pos={ mid.x+rnd(-14,14)*k, mid.y+rnd(-14,14)*k, h };
		p->deep=std::max(12.f,h-mid.z);
		p->plane=plane; p->cell=c->GetFormID();
		p->t=0; p->life=cfg().FadeSeconds*rnd(0.85f,1.1f); p->out=-1;
		p->r0=45*k; p->r1=(sp>12 ? 210 : 280)*k*rnd(0.85f,1.15f);
		p->rot=rnd(0,6.28f); p->spin=rnd(-0.02f,0.02f);
		p->vx=rnd(-3,3); p->vy=rnd(-3,3); p->tx=p->vx; p->ty=p->vy;
		p->chk=0; p->lift=rnd(0,0.6f);
		p->a=0.62f*cfg().Strength*(0.55f+0.45f*b.left/cfg().BleedSeconds)*std::clamp(1.2f-(h-mid.z)/600.f,0.15f,1.f);
		auto& bc=p->mat->baseColor;
		auto& red=cfg().Color;
		bc=b.green ? RE::NiColorA{ 0.10f,0.16f,0.01f,1 } : RE::NiColorA{ red[0],red[1],red[2],1 };
		bc.alpha=0;
		p->on=true;
		par->AttachChild(p->node.get(),true);
	}

	void move(Puff& p,float dt,const RE::NiPoint3& cam,bool tam)
	{
		p.t+=dt; p.chk-=dt;
		if(p.out>=0) p.out-=dt;
		if(p.t>=p.life || (p.out<0 && p.out>-1) || !p.node->parent) { drop(p); return; }
		float r=grow(p.t,p.r0,p.r1);

		if(p.chk<=0) {
			p.chk=rnd(0.35f,0.55f);
			auto home=RE::TESForm::LookupByID<RE::TESObjectCELL>(p.cell);
			if(!home || !home->IsAttached()) { drop(p); return; }
			if(!p.plane) {
				float x=0,y=0;
				if(tam && cfg().DriftSpeed>0) flowAt(p.pos,x,y);
				p.tx=x*cfg().DriftSpeed; p.ty=y*cfg().DriftSpeed;
				auto tes=RE::TES::GetSingleton();
				auto check=[&](const RE::NiPoint3& v) {
					auto c=home->IsInteriorCell() ? home : tes->GetCell(v);
					float h=0;
					return c && c->GetWaterHeight(v,h) && okH(h) && std::fabs(h-p.pos.z)<24;
				};
				float l=std::sqrt(x*x+y*y);
				auto nose=p.pos;
				if(l>0.02f) { nose.x+=x/l*r*0.8f; nose.y+=y/l*r*0.8f; }
				if(p.out<0 && (!check(p.pos) || !check(nose))) p.out=2;
			} else p.tx=p.ty=0;
		}
		float e=1-std::exp(-dt*1.2f);
		p.vx+=(p.tx-p.vx)*e; p.vy+=(p.ty-p.vy)*e;
		p.pos.x+=p.vx*dt; p.pos.y+=p.vy*dt;
		p.rot+=p.spin*dt;

		float al=p.a*fadeAt(p.t,p.life);
		if(p.out>=0) al*=p.out/2;
		p.mat->baseColor.alpha=std::clamp(al,0.f,0.95f);

		RE::NiPoint3 at=p.pos;
		auto& m=p.node->local.rotate;
		float cs=std::cos(p.rot), sn=std::sin(p.rot);
		if(cam.z<p.pos.z) {
			at.z-=p.deep/(1+p.t*0.12f)+8;
			r*=0.75f;
			auto z=cam-at;
			float l=std::max(z.Length(),1.f); z/=l;
			RE::NiPoint3 up=std::fabs(z.z)>0.95f ? RE::NiPoint3{1,0,0} : RE::NiPoint3{0,0,1};
			auto x=up.Cross(z); x/=std::max(x.Length(),0.001f);
			auto y=z.Cross(x);
			auto ax=x*cs+y*sn, ay=y*cs-x*sn;
			m.entry[0][0]=ax.x; m.entry[1][0]=ax.y; m.entry[2][0]=ax.z;
			m.entry[0][1]=ay.x; m.entry[1][1]=ay.y; m.entry[2][1]=ay.z;
			m.entry[0][2]=z.x; m.entry[1][2]=z.y; m.entry[2][2]=z.z;
		} else {
			at.z+=1.5f+p.lift+std::min(cam.GetDistance(p.pos)*0.0015f,6.f);
			m.entry[0][0]=cs; m.entry[0][1]=-sn; m.entry[0][2]=0;
			m.entry[1][0]=sn; m.entry[1][1]=cs; m.entry[1][2]=0;
			m.entry[2][0]=0; m.entry[2][1]=0; m.entry[2][2]=1;
		}
		auto par=p.node->parent;
		p.node->local.translate=par->world.rotate.Transpose()*(at-par->world.translate)/std::max(par->world.scale,0.001f);
		p.node->local.scale=r/64.f;
		RE::NiUpdateData ud;
		p.node->Update(ud);
	}

	void frame(float dt)
	{
		auto pc=RE::PlayerCharacter::GetSingleton();
		auto cr=RE::PlayerCamera::GetSingleton();
		if(!S || S->dead) return;
		if(!cfg().Enabled) { if(S->pool.size() || S->bodies.size()) { wipe(); S->pool.clear(); } return; }
		if(!pc || !pc->GetParentCell() || !cr || !cr->cameraRoot || !(dt>0)) return;
		dt=std::min(dt,0.25f);
		auto cam=cr->cameraRoot->world.translate;
		bool tam=inTamriel();

		S->scan-=dt;
		if(S->scan<=0) { S->scan=0.4f; look(cam); }

		for(auto& [dd,hd] : S->near_) {
			auto a=hd.get();
			if(!a || !a->Is3DLoaded()) continue;
			auto it=S->bodies.find(a->GetFormID());
			if(it==S->bodies.end() || it->second.left<=0) continue;
			auto& b=it->second;
			b.left-=dt; b.next-=dt;
			if(b.next>0) continue;
			RE::NiPoint3 mid; float h=0; bool pln=false;
			if(!where(a.get(),mid,h,pln)) { b.next=0.4f; continue; }
			float x=0,y=0;
			if(tam && !pln) flowAt(mid,x,y);
			float sp=std::sqrt(x*x+y*y)*cfg().DriftSpeed;
			b.next=sp>12 ? std::clamp(80/sp,0.8f,2.2f) : 2.6f;
			spit(a.get(),b,mid,h,pln,sp);
			if(S->dead) return;
		}
		for(auto& p : S->pool) if(p.on) move(p,dt,cam,tam);
	}

	struct PlayerUpdate
	{
		static void thunk(RE::PlayerCharacter* a,float dt) { func(a,dt); frame(dt); }
		static inline REL::Relocation<decltype(thunk)> func;
	};

	struct Died : RE::BSTEventSink<RE::TESDeathEvent>
	{
		static Died* get() { static Died d; return &d; }
		RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* e,RE::BSTEventSource<RE::TESDeathEvent>*) override
		{
			if(e && e->dead && e->actorDying) {
				std::scoped_lock l(dm);
				justDied.insert(e->actorDying->GetFormID());
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};
}

void BloodyWater::DataLoaded()
{
	if (GetModuleHandleW(L"DiabloBloodyWater.dll")) {
		logger::warn("[BloodyWater] the standalone plugin is loaded, leaving the water to it");
		return;
	}
	S = new Pool;
	RE::ScriptEventSourceHolder::GetSingleton()->AddEventSink<RE::TESDeathEvent>(Died::get());
	REL::Relocation<std::uintptr_t> vt{ RE::VTABLE_PlayerCharacter[0] };
	PlayerUpdate::func = vt.write_vfunc(0xAD, PlayerUpdate::thunk);
	running = true;
	logger::info("[BloodyWater] ready");
}

void BloodyWater::GameReset()
{
	wipe();
}

void BloodyWater::DrawSettings()
{
	if (!running)
		ImGui::TextWrapped("%s", T(TKEY("standalone"), "The separate Bloody Water mod is installed, so it handles the blood. Remove it to use these settings."));

	ImGui::Checkbox(T(TKEY("enabled"), "Enable Bloody Water"), &settings.Enabled);
	Util::HoverTip(T(TKEY("enabled_tooltip"), "While this is on, bodies in water use these clouds instead of the ones from Particle Simulation. Wounds still use those."));

	ImGui::SeparatorText(T(TKEY("section_blood"), "Blood"));
	ImGui::SliderFloat(T(TKEY("strength"), "Strength"), &settings.Strength, 0.05f, 2.5f, "%.2f");
	ImGui::SliderFloat(T(TKEY("size"), "Cloud Size"), &settings.Size, 0.2f, 4.0f, "%.2f");
	ImGui::SliderFloat(T(TKEY("bleed"), "Bleeding Time"), &settings.BleedSeconds, 1.0f, 300.0f, "%.0f s");
	ImGui::SliderFloat(T(TKEY("fade"), "Fade Time"), &settings.FadeSeconds, 5.0f, 600.0f, "%.0f s");
	ImGui::SliderFloat(T(TKEY("drift"), "River Drift"), &settings.DriftSpeed, 0.0f, 400.0f, "%.0f");
	Util::HoverTip(T(TKEY("drift_tooltip"), "How fast rivers carry the blood away. 0 keeps it in place."));
	ImGui::ColorEdit3(T(TKEY("color"), "Blood Color"), settings.Color.data());
	ImGui::Checkbox(T(TKEY("bugs"), "Green Bug Blood"), &settings.GreenBugBlood);
	ImGui::Checkbox(T(TKEY("old_bodies"), "Old Bodies Bleed Too"), &settings.OldBodies);
	Util::HoverTip(T(TKEY("old_bodies_tooltip"), "Bodies that were already lying in the water when you arrive bleed as well."));

	ImGui::SeparatorText(T(TKEY("section_limits"), "Limits"));
	ImGui::SliderInt(T(TKEY("max_bodies"), "Bodies at Once"), &settings.MaxBodies, 1, 32);
	ImGui::SliderInt(T(TKEY("max_clouds"), "Clouds at Once"), &settings.MaxClouds, 8, 256);
	ImGui::SliderFloat(T(TKEY("distance"), "Distance"), &settings.MaxDistance, 500.0f, 10000.0f, "%.0f");
	ImGui::Checkbox(T(TKEY("log"), "Write to the Log"), &settings.DebugLog);
}

void BloodyWater::SaveSettings(json& o_json)
{
	o_json = settings;
}

void BloodyWater::LoadSettings(json& o_json)
{
	settings = {};
	if (o_json.is_object())
		settings = o_json.get<Settings>();
	auto& s = settings;
	const auto keep = [](float& v, float lo, float hi, float d) { v = std::isfinite(v) ? std::clamp(v, lo, hi) : d; };
	keep(s.Size, 0.2f, 4.0f, 1.0f);
	keep(s.Strength, 0.05f, 2.5f, 1.0f);
	keep(s.BleedSeconds, 1.0f, 300.0f, 20.0f);
	keep(s.FadeSeconds, 5.0f, 600.0f, 60.0f);
	keep(s.DriftSpeed, 0.0f, 400.0f, 50.0f);
	keep(s.MaxDistance, 500.0f, 10000.0f, 4500.0f);
	for (auto& c : s.Color)
		keep(c, 0.0f, 1.0f, 0.0f);
	s.MaxBodies = std::clamp(s.MaxBodies, 1, 32);
	s.MaxClouds = std::clamp(s.MaxClouds, 8, 256);
}

void BloodyWater::RestoreDefaultSettings()
{
	settings = {};
}

#undef I18N_KEY_PREFIX
