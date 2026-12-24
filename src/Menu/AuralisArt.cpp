#include "Menu/AuralisArt.h"

#include "Globals.h"
#include "Utils/FileSystem.h"
#include "Utils/UI.h"

namespace Auralis
{
	namespace
	{
		struct Slot
		{
			Picture picture;
			bool tried = false;
		};

		const Picture& Load(Slot& slot, const char* file)
		{
			if (!slot.tried && globals::d3d::device) {
				slot.tried = true;
				const auto path = Util::PathHelpers::GetIconsPath() / file;
				ID3D11ShaderResourceView* srv = nullptr;
				ImVec2 size{};
				if (std::filesystem::exists(path) && Util::LoadTextureFromFile(globals::d3d::device, path.string().c_str(), &srv, size) && size.x > 0.0f && size.y > 0.0f)
					slot.picture = { reinterpret_cast<ImTextureID>(srv), size };
				else
					logger::warn("AURALIS picture {} not loaded", path.string());
			}
			return slot.picture;
		}

		Slot logo, sun, headerName, homeName, about;
	}

	const Picture& Logo() { return Load(logo, "auralis-logo.png"); }
	const Picture& Sun() { return Load(sun, "auralis-sun.png"); }
	const Picture& HeaderName() { return Load(headerName, "auralis-name-small.png"); }
	const Picture& HomeName() { return Load(homeName, "auralis-name.png"); }
	const Picture& AboutPicture() { return Load(about, "auralis-about.png"); }
}
