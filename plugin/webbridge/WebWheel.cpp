#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include "WebWheel.h"
#include "vendor/MagelightUI/MagelightUI_Mod.h"

#include <filesystem>

namespace WebWheel
{
	namespace
	{
		MAGELIGHT_API::MagelightMod g_mod;
		MAGELIGHT_API::ViewId       g_view{ 0 };
		bool                         g_failed{ false };

		std::string PagePath()
		{
			wchar_t executable[MAX_PATH]{};
			if (!GetModuleFileNameW(nullptr, executable, MAX_PATH)) {
				return {};
			}

			const auto path = std::filesystem::path(executable).parent_path() /
			                  L"Data" / L"Magelight" / L"FollowerCombatRevo" /
			                  L"views" / L"wheel" / L"index.html";
			const auto utf8 = path.u8string();
			return { reinterpret_cast<const char*>(utf8.data()), utf8.size() };
		}

		void AppendJSONString(std::string& a_json, std::string_view a_value)
		{
			a_json.push_back('"');
			for (const auto character : a_value) {
				switch (character) {
				case '"': a_json += "\\\""; break;
				case '\\': a_json += "\\\\"; break;
				case '\b': a_json += "\\b"; break;
				case '\f': a_json += "\\f"; break;
				case '\n': a_json += "\\n"; break;
				case '\r': a_json += "\\r"; break;
				case '\t': a_json += "\\t"; break;
				default:
					if (static_cast<unsigned char>(character) < 0x20) {
						a_json += std::format("\\u{:04x}", static_cast<unsigned char>(character));
					} else {
						a_json.push_back(character);
					}
				}
			}
			a_json.push_back('"');
		}

		std::string MakePayload(
			const std::vector<std::string>& a_names,
			std::size_t a_index,
			bool a_hasCurrent,
			std::string_view a_theme)
		{
			std::string json{ "{\"names\":[" };
			for (std::size_t i = 0; i < a_names.size(); ++i) {
				if (i) {
					json.push_back(',');
				}
				AppendJSONString(json, a_names[i]);
			}
			json += std::format("],\"selected\":{},\"hasCurrent\":{},\"theme\":", a_index, a_hasCurrent);
			AppendJSONString(json, a_theme);
			json.push_back('}');
			return json;
		}
	}

	void Init()
	{
		if (g_view || g_failed) {
			return;
		}

		// 1.12.1 introduced direct channel/payload delivery for InteropCall.
		if (!g_mod.acquire("FollowerCombatRevo", "Follower Combat Revo", 1, 12, 1)) {
			SKSE::log::warn("Magelight UI 1.12.1+ unavailable; using the Scaleform wheel");
			g_failed = true;
			return;
		}

		const auto page = PagePath();
		if (page.empty()) {
			SKSE::log::error("Could not resolve the Magelight wheel page path");
			g_failed = true;
			return;
		}

		MAGELIGHT_API::MagelightMod::ViewOpts options;
		options.fullscreen = true;
		options.clickThrough = true;
		options.startVisible = false;
		g_view = g_mod.createView("wheel", page.c_str(), MAGELIGHT_API::Layer::Hud, options);
		if (!g_view) {
			SKSE::log::error("Magelight refused the web wheel view");
			g_failed = true;
			return;
		}

		g_mod.onError(g_view, [](MAGELIGHT_API::ViewId, const char* a_error) {
			SKSE::log::error("Magelight wheel failed: {}", a_error ? a_error : "unknown error");
			g_failed = true;
		});
		SKSE::log::info("Magelight web wheel registered");
	}

	bool Open(
		const std::vector<std::string>& a_names,
		std::size_t a_index,
		bool a_hasCurrent,
		std::string_view a_theme)
	{
		if (a_names.empty() || g_failed || !g_view || !g_mod.v4() ||
		    !g_mod.v4()->IsViewValid(g_view)) {
			return false;
		}

		const auto payload = MakePayload(
			a_names, (std::min)(a_index, a_names.size() - 1), a_hasCurrent, a_theme);
		g_mod.v4()->InteropCall(g_view, "wheel.open", payload.c_str());
		g_mod.v4()->ShowView(g_view, true);
		return true;
	}

	void Select(std::size_t a_index)
	{
		if (g_view && !g_failed && g_mod.v4()) {
			const auto value = std::to_string(a_index);
			g_mod.v4()->InteropCall(g_view, "wheel.select", value.c_str());
		}
	}

	void Close()
	{
		if (g_view && g_mod.v4()) {
			g_mod.v4()->ShowView(g_view, false);
		}
	}
}
