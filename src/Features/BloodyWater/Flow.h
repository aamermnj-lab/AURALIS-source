#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

struct FlowCell
{
	std::vector<std::uint8_t> px;

	bool load(const std::vector<std::uint8_t>& d)
	{
		if(d.size() < 128 + 64*64*4 || d[0]!='D' || d[1]!='D' || d[2]!='S') return false;
		auto u = [&](int o) { return d[o] | d[o+1]<<8 | d[o+2]<<16 | d[o+3]<<24; };
		if (u(12)!=64 || u(16)!=64 || u(84)!=0 || u(88)!=32)
			return false;
		px.assign(d.begin()+128, d.begin()+128+64*64*4);
		return true;
	}

	// 120,0 and 17,63 are just filler in the vanilla files, not a real current
	bool one(int c,int r,float& x,float& y) const
	{
		if(c<0 || r<0 || c>63 || r>63) return false;
		auto p = &px[(r*64+c)*4];
		int g=p[1], rr=p[2], a=p[3];
		if (a < 8 || (rr==120 && g==0) || (rr==17 && g==63)) return false;
		float vx = rr/127.5f - 1, vy=g/127.5f - 1;
		float l=std::sqrt(vx*vx+vy*vy);
		if( l<0.2f) return false;
		x = vx/l*(a/255.f);
		y = vy/l*(a/255.f);
		return true;
	}

	bool at(float lx,float ly,float& x,float& y) const
	{
		x=y=0;
		if (px.empty()) return false;
		int c=(int)(lx/64), r=63-(int)(ly/64), n=0;
		for(int i=-1;i<2;i++)
			for (int j=-1;j<2;j++) {
				float a,b;
				if(!one(c+i,r+j,a,b)) continue;
				x+=a; y+=b; n++;
			}
		if(n<3) { x=y=0; return false; }
		x/=n; y/=n;
		return true;
	}
};

inline float grow(float t, float r0, float r1) { return r0 + (r1-r0)*(1-std::exp(-t/14.f)); }

inline float fadeAt(float t, float life)
{
	if(t>=life) return 0;
	float in = t<2.f ? t/2.f : 1.f;
	in = in*in*(3-2*in);
	return in*std::pow(1-t/life, 1.4f);
}
