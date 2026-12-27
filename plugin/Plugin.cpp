#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "webbridge/WebWheel.h"
#include <REX/W32/KERNEL32.h>

#include <spdlog/sinks/basic_file_sink.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cwctype>
#include <numbers>
#include <optional>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <filesystem>

namespace
{
	using namespace std::chrono_literals;

	constexpr RE::FormID kCurrentFollowerFaction = 0x0005C84E;
	constexpr auto       kDefaultWheelKey = RE::BSKeyboardDevice::Keys::kG;
	constexpr float      kHiddenDepth = 10000.0F;
	constexpr float      kRestoreRadius = 150.0F;
	// Followers farther away than this are not travelling with the player.
	constexpr float      kFollowerRange = 6000.0F;
	constexpr auto       kWatchInterval = 1s;
	constexpr int        kCalmTicksToFinish = 4;
	constexpr auto       kSneakCheckInterval = 500ms;
	// The pointer starts in the wheel's center and must leave the dead zone to select.
	// Limiting its travel keeps direction changes quick after a long mouse movement.
	constexpr float      kPointerDeadZone = 20.0F;
	constexpr float      kPointerRange = 80.0F;
	constexpr float      kStickDeadZone = 0.5F;
	constexpr std::uint32_t kSerializationID = 'FCRV';
	constexpr std::uint32_t kStateRecord = 'STAT';
	constexpr std::uint32_t kStateVersion = 1;
	constexpr std::uint32_t kPreferredRecord = 'PREF';
	constexpr std::uint32_t kPreferredVersion = 1;
	constexpr std::uint32_t kMaxSerializedFollowers = 128;
	std::uint32_t g_wheelKey = kDefaultWheelKey;
	std::optional<std::uint32_t> g_wheelGamepadButton;
	std::string g_wheelTheme{ "skyrim" };
	bool g_hideWhileSneaking{ false };

	std::optional<std::uint32_t> ParseHotkey(std::wstring a_value)
	{
		a_value.erase(a_value.begin(), std::find_if(a_value.begin(), a_value.end(), [](wchar_t a_ch) {
			return !std::iswspace(a_ch);
		}));
		a_value.erase(std::find_if(a_value.rbegin(), a_value.rend(), [](wchar_t a_ch) {
			return !std::iswspace(a_ch);
		}).base(), a_value.end());
		std::ranges::transform(a_value, a_value.begin(), [](wchar_t a_ch) { return std::towupper(a_ch); });
		if (a_value.empty()) {
			return std::nullopt;
		}

		wchar_t* end = nullptr;
		const auto numeric = std::wcstoul(a_value.c_str(), std::addressof(end), 0);
		if (end != a_value.c_str() && *end == L'\0' && numeric > 0 && numeric <= 255) {
			return static_cast<std::uint32_t>(numeric);
		}

		static const std::unordered_map<std::wstring, std::uint32_t> namedKeys{
			{ L"1", 0x02 }, { L"2", 0x03 }, { L"3", 0x04 }, { L"4", 0x05 },
			{ L"5", 0x06 }, { L"6", 0x07 }, { L"7", 0x08 }, { L"8", 0x09 },
			{ L"9", 0x0A }, { L"0", 0x0B },
			{ L"ESCAPE", 0x01 }, { L"BACKSPACE", 0x0E }, { L"TAB", 0x0F },
			{ L"Q", 0x10 }, { L"W", 0x11 }, { L"E", 0x12 }, { L"R", 0x13 },
			{ L"T", 0x14 }, { L"Y", 0x15 }, { L"U", 0x16 }, { L"I", 0x17 },
			{ L"O", 0x18 }, { L"P", 0x19 },
			{ L"ENTER", 0x1C }, { L"LEFTCONTROL", 0x1D }, { L"LEFTCTRL", 0x1D },
			{ L"A", 0x1E }, { L"S", 0x1F }, { L"D", 0x20 }, { L"F", 0x21 },
			{ L"G", 0x22 }, { L"H", 0x23 }, { L"J", 0x24 }, { L"K", 0x25 }, { L"L", 0x26 },
			{ L"LEFTSHIFT", 0x2A }, { L"RIGHTSHIFT", 0x36 }, { L"LEFTALT", 0x38 },
			{ L"Z", 0x2C }, { L"X", 0x2D }, { L"C", 0x2E }, { L"V", 0x2F },
			{ L"B", 0x30 }, { L"N", 0x31 }, { L"M", 0x32 },
			{ L"SPACE", 0x39 }, { L"SPACEBAR", 0x39 }, { L"CAPSLOCK", 0x3A },
			{ L"F1", 0x3B }, { L"F2", 0x3C }, { L"F3", 0x3D }, { L"F4", 0x3E },
			{ L"F5", 0x3F }, { L"F6", 0x40 }, { L"F7", 0x41 }, { L"F8", 0x42 },
			{ L"F9", 0x43 }, { L"F10", 0x44 }, { L"F11", 0x57 }, { L"F12", 0x58 },
			{ L"RIGHTCONTROL", 0x9D }, { L"RIGHTCTRL", 0x9D }, { L"RIGHTALT", 0xB8 },
			{ L"HOME", 0xC7 }, { L"UP", 0xC8 }, { L"PAGEUP", 0xC9 }, { L"LEFT", 0xCB },
			{ L"RIGHT", 0xCD }, { L"END", 0xCF }, { L"DOWN", 0xD0 },
			{ L"PAGEDOWN", 0xD1 }, { L"INSERT", 0xD2 }, { L"DELETE", 0xD3 }
		};
		if (const auto it = namedKeys.find(a_value); it != namedKeys.end()) {
			return it->second;
		}

		return std::nullopt;
	}

	std::optional<std::uint32_t> ParseGamepadButton(std::wstring a_value)
	{
		std::erase_if(a_value, [](wchar_t a_ch) { return std::iswspace(a_ch) != 0; });
		std::ranges::transform(a_value, a_value.begin(), [](wchar_t a_ch) { return std::towupper(a_ch); });

		using Key = RE::BSWin32GamepadDevice::Key;
		static const std::unordered_map<std::wstring, std::uint32_t> buttons{
			{ L"UP", Key::kUp }, { L"DOWN", Key::kDown }, { L"LEFT", Key::kLeft }, { L"RIGHT", Key::kRight },
			{ L"BACK", Key::kBack }, { L"L3", Key::kLeftThumb }, { L"R3", Key::kRightThumb },
			{ L"LB", Key::kLeftShoulder }, { L"RB", Key::kRightShoulder },
			{ L"LT", Key::kLeftTrigger }, { L"RT", Key::kRightTrigger },
			{ L"A", Key::kA }, { L"B", Key::kB }, { L"X", Key::kX }, { L"Y", Key::kY }
		};
		const auto it = buttons.find(a_value);
		return it != buttons.end() ? std::optional{ it->second } : std::nullopt;
	}

	void LoadConfig()
	{
		wchar_t executable[REX::W32::MAX_PATH]{};
		if (!REX::W32::GetModuleFileNameW(nullptr, executable, REX::W32::MAX_PATH)) {
			return;
		}
		const auto path = std::filesystem::path(executable).parent_path() /
		                  L"Data" / L"SKSE" / L"Plugins" / L"FollowerCombatRevo.ini";
		wchar_t value[64]{};
		REX::W32::GetPrivateProfileStringW(
			L"Input", L"Hotkey", L"G", value, static_cast<std::uint32_t>(std::size(value)), path.c_str());
		if (const auto key = ParseHotkey(value)) {
			g_wheelKey = *key;
			SKSE::log::info("Wheel hotkey loaded with DirectInput code {}", g_wheelKey);
		} else {
			g_wheelKey = kDefaultWheelKey;
			SKSE::log::warn("Invalid wheel hotkey in FollowerCombatRevo.ini; using G");
		}

		REX::W32::GetPrivateProfileStringW(
			L"Input", L"GamepadHotkey", L"None", value, static_cast<std::uint32_t>(std::size(value)), path.c_str());
		g_wheelGamepadButton = ParseGamepadButton(value);
		if (g_wheelGamepadButton) {
			SKSE::log::info("Wheel gamepad button loaded with code {}", *g_wheelGamepadButton);
		}

		REX::W32::GetPrivateProfileStringW(
			L"Followers", L"HideWhileSneaking", L"0", value, static_cast<std::uint32_t>(std::size(value)), path.c_str());
		g_hideWhileSneaking = std::wcstol(value, nullptr, 10) != 0;
		SKSE::log::info("Hide followers while sneaking: {}", g_hideWhileSneaking);

		REX::W32::GetPrivateProfileStringW(
			L"Wheel", L"Theme", L"skyrim", value, static_cast<std::uint32_t>(std::size(value)), path.c_str());
		std::wstring theme{ value };
		theme.erase(theme.begin(), std::find_if(theme.begin(), theme.end(), [](wchar_t a_ch) {
			return !std::iswspace(a_ch);
		}));
		theme.erase(std::find_if(theme.rbegin(), theme.rend(), [](wchar_t a_ch) {
			return !std::iswspace(a_ch);
		}).base(), theme.end());
		std::ranges::transform(theme, theme.begin(), [](wchar_t a_ch) { return std::towlower(a_ch); });
		if (theme == L"skyrim" || theme == L"uiextensions" || theme == L"oathvein") {
			g_wheelTheme = theme == L"uiextensions" ? "uiextensions" :
			                   theme == L"oathvein" ? "oathvein" : "skyrim";
			SKSE::log::info("Wheel theme loaded: {}", g_wheelTheme);
		} else {
			g_wheelTheme = "skyrim";
			SKSE::log::warn("Invalid wheel theme in FollowerCombatRevo.ini; using skyrim");
		}
	}

	struct FollowerState
	{
		RE::ActorHandle handle;
		bool            suspended{ false };
		bool            aiEnabled{ true };
		bool            collisionEnabled{ true };
		float           alpha{ 1.0F };
	};

	struct SerializedFollowerState
	{
		RE::FormID formID{ 0 };
		float      alpha{ 1.0F };
		bool       aiEnabled{ true };
		bool       collisionEnabled{ true };
		std::uint8_t padding[2]{};
	};

	void RemoveWheelUI()
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui) {
			return;
		}

		const auto hud = ui->GetMenu<RE::HUDMenu>();
		if (!hud) {
			return;
		}

		RE::GFxValue root;
		if (!hud->uiMovie || !hud->uiMovie->GetVariable(&root, "_root") || !root.IsDisplayObject()) return;
		RE::GFxValue wheel;
		if (root.GetMember("FollowerCombatRevoWheel", std::addressof(wheel))) {
			wheel.Invoke("removeMovieClip");
			root.DeleteMember("FollowerCombatRevoWheel");
		}
	}

	void SetWheelSelectionUI(std::size_t a_count, std::size_t a_selected)
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui) {
			return;
		}

		const auto hud = ui->GetMenu<RE::HUDMenu>();
		if (!hud) {
			return;
		}

		RE::GFxValue wheel;
		if (!hud->uiMovie || !hud->uiMovie->GetVariable(&wheel, "_root.FollowerCombatRevoWheel") || !wheel.IsDisplayObject()) {
			return;
		}

		RE::GFxValue highlight;
		if (a_count && wheel.GetMember("highlight", &highlight) && highlight.IsDisplayObject()) {
			RE::GFxValue::DisplayInfo info;
			info.SetRotation(360.0 * a_selected / a_count);
			highlight.SetDisplayInfo(info);
		}
	}

	// The center shows the current follower, not the highlighted one; it stays empty if
	// there is none (a_hasCurrent is false and a_selected is only the starting sector).
	void DrawWheelUI(const std::vector<std::string>& names, std::size_t a_selected, bool a_hasCurrent)
	{
		const auto a_count = names.size();
		RemoveWheelUI();
		if (a_count == 0) {
			return;
		}

		auto* ui = RE::UI::GetSingleton();
		if (!ui) {
			return;
		}
		const auto hud = ui->GetMenu<RE::HUDMenu>();
		if (!hud) {
			return;
		}

		RE::GFxValue root;
		if (!hud->uiMovie || !hud->uiMovie->GetVariable(&root, "_root") || !root.IsDisplayObject()) return;
		const auto frame = hud->uiMovie->GetVisibleFrameRect();
		const double side = std::min(frame.right - frame.left, frame.bottom - frame.top);
		if (!(side > 0)) return;
		RE::GFxValue wheel;
		if (!root.CreateEmptyMovieClip(std::addressof(wheel), "FollowerCombatRevoWheel")) {
			return;
		}

		RE::GFxValue::DisplayInfo wheelInfo;
		wheelInfo.SetPosition((frame.left + frame.right) * 0.5, (frame.top + frame.bottom) * 0.5);
		const auto scale = side * 0.11 / 108.0 * 100.0;
		wheelInfo.SetScale(scale, scale);
		wheel.SetDisplayInfo(wheelInfo);

		constexpr double innerRadius = 68.0;
		constexpr double outerRadius = 108.0;
		constexpr std::size_t arcSteps = 48;
		const auto slots = a_count;
		const auto sector = (2.0 * std::numbers::pi) / static_cast<double>(slots);

		const double gap = slots == 1 ? 0.0 : std::min(0.012, sector * 0.05);
		for (std::size_t i = 0; i <= slots; ++i) {
			const bool selectedLayer = i == slots;
			RE::GFxValue segmentClip;
			const auto name = selectedLayer ? "highlight" : std::format("segment{}", i);
			if (!wheel.CreateEmptyMovieClip(std::addressof(segmentClip), name.c_str(), static_cast<std::int32_t>(i + 1))) {
				continue;
			}

			const std::array<RE::GFxValue, 2> fillArgs{
				RE::GFxValue(selectedLayer ? 0xB4C6CD : 0x182027), RE::GFxValue(selectedLayer ? 65 : 75) };
			if (slots > 1) {
				segmentClip.Invoke("lineStyle", std::array<RE::GFxValue, 3>{ 1, 0xCDD6DD, 78 });
			}
			segmentClip.Invoke("beginFill", fillArgs);

			// Sector 0 starts at the top, as in SelectDirection and the web wheel.
			const auto center = slots == 1 ? 0.0 : sector / 2;
			const auto mid = -std::numbers::pi / 2.0 + (selectedLayer ? 0 : i) * sector + center;
			const auto start = mid - sector / 2 + gap;
			const auto end = mid + sector / 2 - gap;
			auto invokePoint = [&segmentClip](const char* a_method, double a_x, double a_y) {
				const std::array<RE::GFxValue, 2> args{ RE::GFxValue(a_x), RE::GFxValue(a_y) };
				segmentClip.Invoke(a_method, args);
			};

			invokePoint("moveTo", std::cos(start) * innerRadius, std::sin(start) * innerRadius);
			invokePoint("lineTo", std::cos(start) * outerRadius, std::sin(start) * outerRadius);
			for (std::size_t step = 1; step <= arcSteps; ++step) {
				const auto angle = start + (end - start) * static_cast<double>(step) / static_cast<double>(arcSteps);
				invokePoint("lineTo", std::cos(angle) * outerRadius, std::sin(angle) * outerRadius);
			}
			invokePoint("lineTo", std::cos(end) * innerRadius, std::sin(end) * innerRadius);
			for (std::size_t step = arcSteps; step > 0; --step) {
				const auto angle = start + (end - start) * static_cast<double>(step - 1) / static_cast<double>(arcSteps);
				invokePoint("lineTo", std::cos(angle) * innerRadius, std::sin(angle) * innerRadius);
			}
			segmentClip.Invoke("endFill");
			if (i < a_count) {
				// Small cyan party markers remain above the selection layer.
				RE::GFxValue marker;
				if (wheel.CreateEmptyMovieClip(&marker, std::format("marker{}", i).c_str(), static_cast<int>(slots + 2 + i))) {
					marker.SetMember("_x", 88 * std::cos(mid));
					marker.SetMember("_y", 88 * std::sin(mid));
					marker.Invoke("beginFill", std::array<RE::GFxValue, 2>{ 0x29BCE2, 100 });
					marker.Invoke("moveTo", std::array<RE::GFxValue, 2>{ 0, -6 });
					for (const auto& p : std::array<std::array<int, 2>, 4>{{ {4,0}, {0,6}, {-4,0}, {0,-6} }})
						marker.Invoke("lineTo", std::array<RE::GFxValue, 2>{ p[0], p[1] });
					marker.Invoke("endFill");
				}
			}
		}
		wheel.Invoke("createTextField", std::array<RE::GFxValue, 6>{ "caption", static_cast<int>(2*slots+3), 0, -10, 120, 24 });
		RE::GFxValue caption;
		if (wheel.GetMember("caption", &caption) && caption.IsDisplayObject()) {
			RE::GFxValue format;
			hud->uiMovie->CreateObject(&format, "TextFormat");
			if (format.IsObject()) {
				format.SetMember("font", "$EverywhereFont");
				format.SetMember("size", 16);
				caption.SetMember("embedFonts", true);
				caption.Invoke("setNewTextFormat", std::array<RE::GFxValue, 1>{ format });
			}
			caption.SetMember("autoSize", "left");
			caption.SetMember("textColor", 0xFFFFFF);
			caption.SetMember("selectable", false);
			caption.SetText(a_hasCurrent ? names[a_selected].c_str() : "");
			caption.SetMember("_xscale", 100.0);
			caption.SetMember("_yscale", 100.0);
			RE::GFxValue width;
			if (caption.GetMember("_width", &width) && width.IsNumber()) {
				const double fit = std::min(1.0, 120.0 / std::max(1.0, width.GetNumber()));
				caption.SetMember("_xscale", fit * 100);
				caption.SetMember("_yscale", fit * 100);
				caption.SetMember("_x", -width.GetNumber() * fit / 2);
			}
		}

		SetWheelSelectionUI(a_count, a_selected);
	}

	bool webWheelOpen = false;

	void QueueWheelDraw(const std::vector<RE::ActorHandle>& handles, std::size_t a_selected, bool a_hasCurrent)
	{
		if (auto* tasks = SKSE::GetTaskInterface()) {
			std::vector<std::string> names;
			for (const auto& handle : handles) {
				const auto actor = handle.get();
				const char* name = actor ? actor->GetDisplayFullName() : nullptr;
				names.emplace_back(name && *name ? name : "Follower");
			}
			webWheelOpen = WebWheel::Open(names, a_selected, a_hasCurrent, g_wheelTheme);
			if (!webWheelOpen) {
				tasks->AddUITask([names = std::move(names), a_selected, a_hasCurrent]() { DrawWheelUI(names, a_selected, a_hasCurrent); });
			}
		}
	}

	void QueueWheelSelection(std::size_t a_count, std::size_t a_selected)
	{
		if (webWheelOpen) {
			WebWheel::Select(a_selected);
			return;
		}
		if (auto* tasks = SKSE::GetTaskInterface()) {
			tasks->AddUITask([a_count, a_selected]() { SetWheelSelectionUI(a_count, a_selected); });
		}
	}

	void QueueWheelRemoval()
	{
		if (webWheelOpen) {
			WebWheel::Close();
			webWheelOpen = false;
			return;
		}
		if (auto* tasks = SKSE::GetTaskInterface()) {
			tasks->AddUITask([]() { RemoveWheelUI(); });
		}
	}

	class Controller final :
		public RE::BSTEventSink<RE::TESCombatEvent>,
		public RE::BSTEventSink<RE::InputEvent*>
	{
	public:
		static Controller& GetSingleton()
		{
			static Controller instance;
			return instance;
		}

		void RegisterGameEvents()
		{
			if (auto* source = RE::ScriptEventSourceHolder::GetSingleton()) {
				source->AddEventSink<RE::TESCombatEvent>(this);
			}

			_currentFollowerFaction = RE::TESForm::LookupByID<RE::TESFaction>(kCurrentFollowerFaction);
			SKSE::log::info("Combat event sink registered");
		}

		void RegisterInput()
		{
			LoadConfig();
			if (auto* input = RE::BSInputDeviceManager::GetSingleton()) {
				input->AddEventSink(this);
				SKSE::log::info("Input sink registered; wheel key code is {}", g_wheelKey);
			}
		}

		void Reset()
		{
			++_generation;
			RestoreAll(false);
			_followers.clear();
			_wheelHandles.clear();
			_preferredHandle.reset();
			_activeHandle.reset();
			_combatMode = false;
			CloseWheel();
			UnlockControls();
		}

		void Save(const SKSE::SerializationInterface* a_serialization) const
		{
			if (!a_serialization) {
				return;
			}
			if (const auto preferred = _preferredHandle.get()) {
				const auto formID = preferred->GetFormID();
				if (!a_serialization->WriteRecord(kPreferredRecord, kPreferredVersion, formID)) {
					SKSE::log::error("Could not serialize preferred follower {:08X}", formID);
				}
			}
			if (!a_serialization->OpenRecord(kStateRecord, kStateVersion)) {
				return;
			}

			std::vector<SerializedFollowerState> states;
			for (const auto& follower : _followers) {
				if (const auto actor = follower.handle.get(); actor && follower.suspended) {
					states.push_back({
						.formID = actor->GetFormID(),
						.alpha = follower.alpha,
						.aiEnabled = follower.aiEnabled,
						.collisionEnabled = follower.collisionEnabled });
				}
			}

			const auto count = static_cast<std::uint32_t>(states.size());
			if (!a_serialization->WriteRecordData(count)) {
				return;
			}
			for (const auto& state : states) {
				if (!a_serialization->WriteRecordData(state)) {
					SKSE::log::error("Could not serialize suspended follower {:08X}", state.formID);
					return;
				}
			}
		}

		void Load(const SKSE::SerializationInterface* a_serialization)
		{
			_pendingRestore.clear();
			_pendingPreferred = 0;
			if (!a_serialization) {
				return;
			}

			std::uint32_t type = 0;
			std::uint32_t version = 0;
			std::uint32_t length = 0;
			while (a_serialization->GetNextRecordInfo(type, version, length)) {
				if (type == kPreferredRecord && version == kPreferredVersion) {
					RE::FormID formID = 0;
					if (!a_serialization->ReadRecordData(formID) ||
					    !a_serialization->ResolveFormID(formID, _pendingPreferred)) {
						_pendingPreferred = 0;
					}
					continue;
				}
				if (type != kStateRecord || version != kStateVersion) {
					continue;
				}

				std::uint32_t count = 0;
				if (!a_serialization->ReadRecordData(count) || count > kMaxSerializedFollowers) {
					SKSE::log::error("Invalid suspended follower record");
					return;
				}

				for (std::uint32_t i = 0; i < count; ++i) {
					SerializedFollowerState state;
					if (!a_serialization->ReadRecordData(state)) {
						SKSE::log::error("Truncated suspended follower record");
						return;
					}
					if (a_serialization->ResolveFormID(state.formID, state.formID)) {
						_pendingRestore.push_back(state);
					}
				}
			}
		}

		void RestoreLoadedGame()
		{
			if (const auto formID = std::exchange(_pendingPreferred, 0)) {
				if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(formID)) {
					_preferredHandle = actor->GetHandle();
				}
			}
			if (_pendingRestore.empty()) {
				return;
			}

			std::vector<FollowerState> recovered;
			for (const auto& saved : _pendingRestore) {
				if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(saved.formID)) {
					recovered.push_back({
						.handle = actor->GetHandle(),
						.suspended = true,
						.aiEnabled = saved.aiEnabled,
						.collisionEnabled = saved.collisionEnabled,
						.alpha = saved.alpha });
				} else {
					SKSE::log::warn("Could not find suspended follower {:08X} after load", saved.formID);
				}
			}

			for (std::size_t i = 0; i < recovered.size(); ++i) {
				Restore(recovered[i], i, recovered.size());
			}
			_pendingRestore.clear();
			if (!recovered.empty()) {
				RE::DebugNotification("Hidden followers recovered after loading");
			}
		}

		RE::BSEventNotifyControl ProcessEvent(
			const RE::TESCombatEvent* a_event,
			RE::BSTEventSource<RE::TESCombatEvent>*) override
		{
			if (!a_event || !a_event->actor) {
				return RE::BSEventNotifyControl::kContinue;
			}

			auto* actor = a_event->actor->As<RE::Actor>();
			if (!actor) {
				return RE::BSEventNotifyControl::kContinue;
			}

			// The target matters too: an enemy often engages before the party reacts.
			const auto* target = a_event->targetActor ? a_event->targetActor->As<RE::Actor>() : nullptr;
			if (a_event->newState == RE::ACTOR_COMBAT_STATE::kCombat && (IsInParty(actor) || IsInParty(target))) {
				// Hiding actors stops their combat, which raises more of these events, so
				// leave the event dispatch first. The watcher detects the end of combat.
				if (auto* tasks = SKSE::GetTaskInterface()) {
					tasks->AddTask([generation = _generation.load()]() {
						GetSingleton().BeginCombat(generation);
					});
				}
			}

			return RE::BSEventNotifyControl::kContinue;
		}

		RE::BSEventNotifyControl ProcessEvent(
			RE::InputEvent* const* a_events,
			RE::BSTEventSource<RE::InputEvent*>*) override
		{
			if (!a_events) {
				return RE::BSEventNotifyControl::kContinue;
			}

			if (auto* ui = RE::UI::GetSingleton(); ui && ui->GameIsPaused()) {
				CloseWheel();
				UnlockControls();
				return RE::BSEventNotifyControl::kContinue;
			}
			CheckSneaking();

			for (auto* event = *a_events; event; event = event->next) {
				const auto* button = event->AsButtonEvent();
				if (button && IsWheelButton(*button)) {
					if (button->IsDown()) {
						OpenWheel();
					} else if (button->IsUp()) {
						CommitWheel();
						// Stay locked after a cancel until the key is released, so that
						// the click that cancelled does not reach the game.
						UnlockControls();
					}
					continue;
				}

				if (!_wheelOpen) {
					continue;
				}
				if (button && button->GetDevice() == RE::INPUT_DEVICE::kMouse &&
				    button->GetIDCode() == RE::BSWin32MouseDevice::Key::kRightButton && button->IsDown()) {
					CloseWheel();
				} else if (const auto* mouse = event->AsMouseMoveEvent()) {
					MovePointer(mouse->mouseInputX, mouse->mouseInputY);
				} else if (const auto* stick = event->AsThumbstickEvent(); stick && stick->IsRight()) {
					if (std::hypot(stick->xValue, stick->yValue) >= kStickDeadZone) {
						SelectDirection(stick->xValue, stick->yValue);
					}
				}
			}

			return RE::BSEventNotifyControl::kContinue;
		}

	private:
		Controller() = default;

		[[nodiscard]] static bool IsWheelButton(const RE::ButtonEvent& a_button)
		{
			switch (a_button.GetDevice()) {
			case RE::INPUT_DEVICE::kKeyboard:
				return a_button.GetIDCode() == g_wheelKey;
			case RE::INPUT_DEVICE::kGamepad:
				return g_wheelGamepadButton && a_button.GetIDCode() == *g_wheelGamepadButton;
			default:
				return false;
			}
		}

		// Stops the camera and attacks from reacting while choosing. These flags are
		// not part of the save, unlike the ones behind Papyrus' DisablePlayerControls.
		void LockControls()
		{
			auto* controls = RE::PlayerControls::GetSingleton();
			if (!controls) {
				return;
			}
			const std::array<const void*, 2> wanted{ controls->lookHandler, controls->attackBlockHandler };
			for (auto* handler : controls->handlers) {
				if (handler && std::ranges::find(wanted, static_cast<const void*>(handler)) != wanted.end() &&
				    handler->IsInputEventHandlingEnabled()) {
					handler->SetInputEventHandlingEnabled(false);
					_lockedHandlers.push_back(handler);
				}
			}
			controls->data.lookInputVec = {};
		}

		void UnlockControls()
		{
			for (auto* handler : _lockedHandlers) {
				handler->SetInputEventHandlingEnabled(true);
			}
			_lockedHandlers.clear();
		}

		[[nodiscard]] bool IsFollower(const RE::Actor* a_actor) const
		{
			if (!a_actor || a_actor == RE::PlayerCharacter::GetSingleton() || a_actor->IsDead()) {
				return false;
			}

			return a_actor->IsPlayerTeammate() ||
			       (_currentFollowerFaction && a_actor->IsInFaction(_currentFollowerFaction));
		}

		[[nodiscard]] bool IsInParty(const RE::Actor* a_actor) const
		{
			return a_actor && (a_actor == RE::PlayerCharacter::GetSingleton() || IsWithPlayer(a_actor));
		}

		// Excludes followers told to wait or left elsewhere, mounts and summons.
		[[nodiscard]] bool IsWithPlayer(const RE::Actor* a_actor) const
		{
			const auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || !IsFollower(a_actor) || !a_actor->Is3DLoaded() ||
			    a_actor->IsAMount() || a_actor->IsSummoned() || a_actor->IsCommandedActor()) {
				return false;
			}

			auto* values = const_cast<RE::Actor*>(a_actor)->AsActorValueOwner();
			if (values->GetActorValue(RE::ActorValue::kWaitingForPlayer) > 0.0F) {
				return false;
			}

			const auto* worldspace = player->GetWorldspace();
			const bool  sameSpace = worldspace ? a_actor->GetWorldspace() == worldspace :
			                                     a_actor->GetParentCell() == player->GetParentCell();
			return sameSpace &&
			       player->GetPosition().GetSquaredDistance(a_actor->GetPosition()) <= kFollowerRange * kFollowerRange;
		}

		[[nodiscard]] std::vector<RE::ActorHandle> FindFollowers() const
		{
			std::vector<RE::ActorHandle> result;
			if (auto* lists = RE::ProcessLists::GetSingleton()) {
				lists->ForAllActors([this, &result](RE::Actor* a_actor) {
					if (IsWithPlayer(a_actor)) {
						const auto handle = a_actor->GetHandle();
						if (std::ranges::find(result, handle) == result.end()) {
							result.push_back(handle);
						}
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			return result;
		}

		void BeginCombat(std::uint64_t a_generation)
		{
			if (a_generation != _generation) {
				return;
			}
			if (_combatMode) {
				// Already hidden, maybe only by sneaking: now combat keeps them hidden.
				_calmTicks = 0;
				return;
			}
			HideInactive("In combat: ", 0);
		}

		[[nodiscard]] static bool IsHidingBySneaking()
		{
			const auto* player = RE::PlayerCharacter::GetSingleton();
			return g_hideWhileSneaking && player && player->IsSneaking();
		}

		// There is no sneak event, so this runs on player input, which is what toggles it.
		void CheckSneaking()
		{
			// Followers pending recovery after a load must get their state back first.
			if (_combatMode || !_pendingRestore.empty() || !IsHidingBySneaking()) {
				return;
			}
			const auto now = std::chrono::steady_clock::now();
			if (now < _nextSneakCheck) {
				return;
			}
			_nextSneakCheck = now + kSneakCheckInterval;
			if (auto* tasks = SKSE::GetTaskInterface()) {
				tasks->AddTask([generation = _generation.load()]() {
					auto& self = GetSingleton();
					if (!self._combatMode && generation == self._generation && IsHidingBySneaking()) {
						// Without combat there is no calm period: standing up brings them back.
						self.HideInactive("Sneaking: ", kCalmTicksToFinish);
					}
				});
			}
		}

		// Starts combat mode, which sneaking also uses.
		void HideInactive(std::string_view a_prefix, int a_calmTicks)
		{
			const auto handles = FindFollowers();
			if (handles.size() < 2) {
				return;
			}

			_followers.clear();
			_followers.reserve(handles.size());
			for (const auto& handle : handles) {
				_followers.push_back({ .handle = handle });
			}

			_activeHandle = SelectInitialFollower(handles);
			_combatMode = true;
			_calmTicks = a_calmTicks;
			_reported.clear();
			const auto generation = ++_generation;

			for (auto& state : _followers) {
				if (state.handle != _activeHandle) {
					Suspend(state);
				}
			}

			NotifyActive(a_prefix);
			SKSE::log::info("Combat mode started with {} followers ({})", _followers.size(), a_calmTicks ? "sneaking" : "combat");
			for (const auto& state : _followers) {
				if (const auto actor = state.handle.get()) {
					SKSE::log::info("  {}: {}", state.suspended ? "hidden" : "active", Describe(*actor));
				}
			}
			StartWatcher(generation);
		}

		[[nodiscard]] RE::ActorHandle SelectInitialFollower(
			const std::vector<RE::ActorHandle>& a_handles) const
		{
			if (_preferredHandle && std::ranges::find(a_handles, _preferredHandle) != a_handles.end()) {
				return _preferredHandle;
			}

			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return a_handles.front();
			}

			const auto playerPosition = player->GetPosition();
			auto       best = a_handles.front();
			float      bestDistance = std::numeric_limits<float>::max();
			for (const auto& handle : a_handles) {
				if (const auto actor = handle.get()) {
					const auto distance = playerPosition.GetSquaredDistance(actor->GetPosition());
					if (distance < bestDistance) {
						best = handle;
						bestDistance = distance;
					}
				}
			}
			return best;
		}

		void Suspend(FollowerState& a_state)
		{
			const auto actor = a_state.handle.get();
			auto*      player = RE::PlayerCharacter::GetSingleton();
			if (!actor || !player || a_state.suspended) {
				return;
			}

			a_state.aiEnabled = actor->IsAIEnabled();
			a_state.collisionEnabled = actor->HasCollision();
			a_state.alpha = actor->GetAlpha();

			if (auto* lists = RE::ProcessLists::GetSingleton()) {
				lists->StopCombatAndAlarmOnActor(actor.get(), false);
			} else {
				actor->StopCombat();
			}
			actor->MoveTo(player);
			Hide(*actor, *player);
			a_state.suspended = true;
		}

		static void Hide(RE::Actor& a_actor, const RE::PlayerCharacter& a_player)
		{
			a_actor.EnableAI(false);
			a_actor.SetCollision(false);
			a_actor.SetAlpha(0.0F);

			auto hiddenPosition = a_player.GetPosition();
			hiddenPosition.z -= kHiddenDepth;
			a_actor.SetPosition(hiddenPosition, true);
		}

		// The game or another mod can bring a hidden follower back: a door, a follower
		// framework's catch-up teleport, a script... The saved original state is kept.
		void HideReturnedFollowers()
		{
			const auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return;
			}
			for (const auto& state : _followers) {
				const auto actor = state.handle.get();
				if (!state.suspended || !actor || !actor->Is3DLoaded()) {
					continue;
				}
				constexpr float nearby = kHiddenDepth / 2;
				const auto distance = player->GetPosition().GetDistance(actor->GetPosition());
				const auto alpha = actor->GetAlpha();
				const bool ai = actor->IsAIEnabled();
				if (distance >= nearby && alpha <= 0.0F && !ai) {
					continue;
				}
				if (_reported.insert(actor->GetFormID()).second) {
					SKSE::log::warn("Hidden follower came back, hiding again: {} (distance {:.0f}, alpha {:.2f}, AI {})",
						Describe(*actor), distance, alpha, ai);
				}
				if (ai && actor->IsInCombat()) {
					actor->StopCombat();
				}
				Hide(*actor, *player);
			}
		}

		[[nodiscard]] static std::string Describe(const RE::Actor& a_actor)
		{
			const auto* name = const_cast<RE::Actor&>(a_actor).GetDisplayFullName();
			return std::format("{} [{:08X}]", name ? name : "", a_actor.GetFormID());
		}

		// Logs, once per combat, nearby allies that are left alone, to diagnose followers
		// that stay visible.
		void ReportUnmanagedAllies()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* lists = RE::ProcessLists::GetSingleton();
			if (!player || !lists) {
				return;
			}
			lists->ForAllActors([this, player](RE::Actor* a_actor) {
				if (!a_actor || a_actor == player || a_actor->IsDead() || !a_actor->Is3DLoaded() ||
				    std::ranges::find(_followers, a_actor->GetHandle(), &FollowerState::handle) != _followers.end()) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				const auto distance = player->GetPosition().GetDistance(a_actor->GetPosition());
				const bool follower = IsFollower(a_actor);
				if (distance > kFollowerRange ||
				    (!follower && (!a_actor->IsInCombat() || a_actor->IsHostileToActor(player)))) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				if (_reported.insert(a_actor->GetFormID()).second) {
					SKSE::log::info("Nearby ally not managed: {} (distance {:.0f}, follower {}, waiting {}, mount {}, summoned {}, commanded {})",
						Describe(*a_actor), distance, follower,
						a_actor->AsActorValueOwner()->GetActorValue(RE::ActorValue::kWaitingForPlayer),
						a_actor->IsAMount(), a_actor->IsSummoned(), a_actor->IsCommandedActor());
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}

		// Returns how far along the segment the first obstacle is, from 0 to 1.
		[[nodiscard]] static std::optional<float> CastRay(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			auto* tes = RE::TES::GetSingleton();
			if (!tes) {
				return std::nullopt;
			}
			const auto      scale = RE::bhkWorld::GetWorldScale();
			RE::bhkPickData pick;
			pick.rayInput.from = RE::hkVector4(a_from * scale);
			pick.rayInput.to = RE::hkVector4(a_to * scale);
			pick.rayInput.filterInfo = static_cast<std::uint32_t>(RE::COL_LAYER::kLOS);
			tes->Pick(pick);
			return pick.rayOutput.HasHit() ? std::optional{ pick.rayOutput.hitFraction } : std::nullopt;
		}

		// Spreads followers around the player, starting behind, and only where nothing
		// is in the way and there is ground at a similar height.
		[[nodiscard]] static RE::NiPoint3 FindRestorePosition(
			const RE::PlayerCharacter& a_player, std::size_t a_index, std::size_t a_count)
		{
			constexpr float       pi = std::numbers::pi_v<float>;
			constexpr float       rayHeight = 70.0F;
			constexpr float       maxDrop = 100.0F;
			constexpr float       bodyRadius = 30.0F;
			constexpr std::size_t directions = 8;

			const auto origin = a_player.GetPosition();
			const auto heading = a_player.GetAngleZ();
			const auto behind = std::atan2(-std::cos(heading), -std::sin(heading));
			const auto preferred = behind + (2.0F * pi * static_cast<float>(a_index)) /
			                                    static_cast<float>(std::max<std::size_t>(a_count, 1));
			const auto eye = origin + RE::NiPoint3{ 0.0F, 0.0F, rayHeight };

			for (const auto radius : { kRestoreRadius, kRestoreRadius * 0.6F }) {
				for (std::size_t i = 0; i < directions; ++i) {
					// 0, +1, -1, +2, -2... steps away from the preferred direction.
					const auto step = static_cast<float>((i + 1) / 2) * (i % 2 ? 1.0F : -1.0F);
					const auto angle = preferred + step * 2.0F * pi / static_cast<float>(directions);
					const RE::NiPoint3 direction{ std::cos(angle), std::sin(angle), 0.0F };
					if (CastRay(eye, eye + direction * (radius + bodyRadius))) {
						continue;
					}
					const auto top = eye + direction * radius;
					const auto bottom = top - RE::NiPoint3{ 0.0F, 0.0F, rayHeight + maxDrop };
					if (const auto ground = CastRay(top, bottom)) {
						return top + (bottom - top) * *ground;
					}
				}
			}

			// The player's own spot is known to be reachable; the small offset lets the
			// game push overlapping actors apart.
			constexpr float fallbackRadius = 20.0F;
			return origin + RE::NiPoint3{ std::cos(preferred), std::sin(preferred), 0.0F } * fallbackRadius;
		}

		void Restore(FollowerState& a_state, std::size_t a_index, std::size_t a_count)
		{
			const auto actor = a_state.handle.get();
			auto*      player = RE::PlayerCharacter::GetSingleton();
			if (!actor || !player || !a_state.suspended) {
				return;
			}

			actor->MoveTo(player);
			actor->SetPosition(FindRestorePosition(*player, a_index, a_count), true);
			actor->SetAlpha(a_state.alpha);
			actor->SetCollision(a_state.collisionEnabled);
			actor->EnableAI(a_state.aiEnabled);
			if (a_state.aiEnabled) {
				actor->EvaluatePackage(true, false);
			}
			a_state.suspended = false;
		}

		void RestoreAll(bool a_notify)
		{
			for (std::size_t i = 0; i < _followers.size(); ++i) {
				Restore(_followers[i], i, _followers.size());
			}

			if (a_notify && !_followers.empty()) {
				RE::DebugNotification("All followers are back");
			}
		}

		[[nodiscard]] bool AnyoneStillInCombat() const
		{
			if (const auto* player = RE::PlayerCharacter::GetSingleton(); player && player->IsInCombat()) {
				return true;
			}

			if (const auto active = _activeHandle.get(); active && active->IsInCombat()) {
				return true;
			}
			return false;
		}

		// Combat events can arrive before IsInCombat() settles, so the end of combat
		// is polled instead of relying on a final event.
		void StartWatcher(std::uint64_t a_generation)
		{
			_tickPending = false;
			std::thread([this, a_generation]() {
				while (true) {
					std::this_thread::sleep_for(kWatchInterval);
					if (a_generation != _generation) {
						return;
					}
					auto* tasks = SKSE::GetTaskInterface();
					if (tasks && !_tickPending.exchange(true)) {
						tasks->AddTask([this, a_generation]() {
							_tickPending = false;
							Tick(a_generation);
						});
					}
				}
			}).detach();
		}

		void Tick(std::uint64_t a_generation)
		{
			if (!_combatMode || a_generation != _generation) {
				return;
			}
			if (auto* ui = RE::UI::GetSingleton(); ui && ui->GameIsPaused()) {
				return;
			}

			RemoveLostFollowers();
			AddNewFollowers();
			if (_followers.empty()) {
				FinishCombat();
				return;
			}
			if (!_activeHandle) {
				PromoteFollower();
			}
			HideReturnedFollowers();
			ReportUnmanagedAllies();

			_calmTicks = AnyoneStillInCombat() ? 0 : std::min(_calmTicks + 1, kCalmTicksToFinish);
			if (_calmTicks >= kCalmTicksToFinish && !IsHidingBySneaking()) {
				FinishCombat();
			}
		}

		// Drops followers that died, were dismissed or no longer exist.
		void RemoveLostFollowers()
		{
			std::erase_if(_followers, [this](FollowerState& a_state) {
				const auto actor = a_state.handle.get();
				if (actor && IsFollower(actor.get())) {
					return false;
				}
				// Never leave a body or a dismissed follower hidden.
				Restore(a_state, 0, 1);
				if (a_state.handle == _activeHandle) {
					_activeHandle.reset();
				}
				return true;
			});
		}

		void AddNewFollowers()
		{
			for (const auto& handle : FindFollowers()) {
				if (std::ranges::find(_followers, handle, &FollowerState::handle) != _followers.end()) {
					continue;
				}
				auto& state = _followers.emplace_back(FollowerState{ .handle = handle });
				if (_activeHandle) {
					Suspend(state);
				}
				SKSE::log::info("Follower joined during combat");
			}
		}

		void PromoteFollower()
		{
			auto next = std::ranges::find(_followers, _preferredHandle, &FollowerState::handle);
			if (next == _followers.end()) {
				next = _followers.begin();
			}
			SwitchActiveFollower(next->handle);
		}

		void FinishCombat()
		{
			++_generation;
			RestoreAll(true);
			_followers.clear();
			_activeHandle.reset();
			_combatMode = false;
			SKSE::log::info("Combat mode finished");
		}

		void OpenWheel()
		{
			_wheelHandles.clear();
			if (_combatMode) {
				for (const auto& state : _followers) {
					if (const auto actor = state.handle.get(); actor && !actor->IsDead()) {
						_wheelHandles.push_back(state.handle);
					}
				}
			} else {
				_wheelHandles = FindFollowers();
			}

			if (_wheelHandles.empty()) {
				return;
			}

			const auto selected = _combatMode ? _activeHandle : _preferredHandle;
			const auto it = std::ranges::find(_wheelHandles, selected);
			_wheelIndex = it == _wheelHandles.end() ? 0 :
				static_cast<std::size_t>(std::distance(_wheelHandles.begin(), it));
			_wheelX = 0.0F;
			_wheelY = 0.0F;
			_wheelOpen = true;
			LockControls();
			QueueWheelDraw(_wheelHandles, _wheelIndex, it != _wheelHandles.end());
			if (!webWheelOpen) NotifyWheelSelection();
		}

		void MovePointer(std::int32_t a_deltaX, std::int32_t a_deltaY)
		{
			_wheelX += static_cast<float>(a_deltaX);
			_wheelY += static_cast<float>(a_deltaY);
			const auto length = std::hypot(_wheelX, _wheelY);
			if (length > kPointerRange) {
				_wheelX *= kPointerRange / length;
				_wheelY *= kPointerRange / length;
			}
			if (length >= kPointerDeadZone) {
				SelectDirection(_wheelX, -_wheelY);
			}
		}

		// a_y points up.
		void SelectDirection(float a_x, float a_y)
		{
			if (_wheelHandles.size() < 2) {
				return;
			}

			auto angle = std::atan2(a_x, a_y);
			if (angle < 0.0F) {
				angle += 2.0F * std::numbers::pi_v<float>;
			}
			const auto sector = (2.0F * std::numbers::pi_v<float>) /
			                    static_cast<float>(_wheelHandles.size());
			const auto next = static_cast<std::size_t>(std::floor(angle / sector)) %
			                  _wheelHandles.size();
			if (next != _wheelIndex) {
				_wheelIndex = next;
				if (!webWheelOpen) NotifyWheelSelection();
				QueueWheelSelection(_wheelHandles.size(), _wheelIndex);
			}
		}

		void CloseWheel()
		{
			if (_wheelOpen) {
				_wheelOpen = false;
				QueueWheelRemoval();
			}
		}

		void CommitWheel()
		{
			if (!_wheelOpen) {
				return;
			}
			CloseWheel();
			if (_wheelIndex >= _wheelHandles.size()) {
				return;
			}

			const auto selected = _wheelHandles[_wheelIndex];
			_preferredHandle = selected;
			if (_combatMode && selected != _activeHandle) {
				SwitchActiveFollower(selected);
			} else {
				NotifyHandle(selected, "Selected: ");
			}
		}

		void SwitchActiveFollower(const RE::ActorHandle& a_selected)
		{
			auto oldIt = std::ranges::find_if(_followers, [this](const FollowerState& a_state) {
				return a_state.handle == _activeHandle;
			});
			auto newIt = std::ranges::find_if(_followers, [&a_selected](const FollowerState& a_state) {
				return a_state.handle == a_selected;
			});
			const auto newActor = a_selected.get();
			if (newIt == _followers.end() || !newActor || newActor->IsDead()) {
				return;
			}

			// A dead active follower stays where it fell.
			if (oldIt != _followers.end() && IsFollower(oldIt->handle.get().get())) {
				Suspend(*oldIt);
			}
			Restore(*newIt, 0, 1);
			_activeHandle = a_selected;
			newActor->EvaluatePackage(true, true);
			NotifyActive("Active: ");
			SKSE::log::info("Active follower changed");
		}

		void NotifyWheelSelection() const
		{
			if (_wheelIndex >= _wheelHandles.size()) {
				return;
			}
			const auto actor = _wheelHandles[_wheelIndex].get();
			const auto name = actor && actor->GetDisplayFullName() ? actor->GetDisplayFullName() : "Follower";
			const auto text = std::format("Wheel [{}/{}]: {}", _wheelIndex + 1, _wheelHandles.size(), name);
			RE::DebugNotification(text.c_str());
		}

		void NotifyActive(std::string_view a_prefix) const
		{
			NotifyHandle(_activeHandle, a_prefix);
		}

		static void NotifyHandle(const RE::ActorHandle& a_handle, std::string_view a_prefix)
		{
			if (const auto actor = a_handle.get()) {
				const auto name = actor->GetDisplayFullName() ? actor->GetDisplayFullName() : "Follower";
				const auto text = std::format("{}{}", a_prefix, name);
				RE::DebugNotification(text.c_str());
			}
		}

		RE::TESFaction*            _currentFollowerFaction{ nullptr };
		std::vector<FollowerState> _followers;
		RE::ActorHandle            _activeHandle;
		RE::ActorHandle            _preferredHandle;
		std::unordered_set<RE::FormID> _reported;
		bool                       _combatMode{ false };

		std::vector<RE::ActorHandle> _wheelHandles;
		std::size_t                  _wheelIndex{ 0 };
		float                        _wheelX{ 0.0F };
		float                        _wheelY{ 0.0F };
		bool                         _wheelOpen{ false };
		std::vector<RE::PlayerInputHandler*> _lockedHandlers;

		std::atomic<std::uint64_t> _generation{ 0 };
		std::atomic_bool           _tickPending{ false };
		int                        _calmTicks{ 0 };
		std::chrono::steady_clock::time_point _nextSneakCheck{};
		std::vector<SerializedFollowerState> _pendingRestore;
		RE::FormID                           _pendingPreferred{ 0 };
	};

	void InitializeLogging()
	{
		auto directory = SKSE::log::log_directory();
		if (!directory) {
			return;
		}

		auto path = *directory / "FollowerCombatRevo.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto logger = std::make_shared<spdlog::logger>("global log", std::move(sink));
		spdlog::set_default_logger(std::move(logger));
		spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
		spdlog::set_level(spdlog::level::info);
		spdlog::flush_on(spdlog::level::info);
	}

	void OnSKSEMessage(SKSE::MessagingInterface::Message* a_message)
	{
		if (!a_message) {
			return;
		}

		switch (a_message->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			WebWheel::Init();
			Controller::GetSingleton().RegisterGameEvents();
			break;
		case SKSE::MessagingInterface::kInputLoaded:
			Controller::GetSingleton().RegisterInput();
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			Controller::GetSingleton().Reset();
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			Controller::GetSingleton().RestoreLoadedGame();
			break;
		default:
			break;
		}
	}

	void SaveCallback(SKSE::SerializationInterface* a_serialization)
	{
		Controller::GetSingleton().Save(a_serialization);
	}

	void LoadCallback(SKSE::SerializationInterface* a_serialization)
	{
		Controller::GetSingleton().Load(a_serialization);
	}

	void RevertCallback(SKSE::SerializationInterface*)
	{
		Controller::GetSingleton().Reset();
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	InitializeLogging();
	SKSE::Init(a_skse);

	const auto* messaging = SKSE::GetMessagingInterface();
	if (!messaging || !messaging->RegisterListener(OnSKSEMessage)) {
		SKSE::log::critical("Could not register SKSE message listener");
		return false;
	}

	const auto* serialization = SKSE::GetSerializationInterface();
	if (!serialization) {
		SKSE::log::critical("Could not obtain SKSE serialization interface");
		return false;
	}
	serialization->SetUniqueID(kSerializationID);
	serialization->SetSaveCallback(SaveCallback);
	serialization->SetLoadCallback(LoadCallback);
	serialization->SetRevertCallback(RevertCallback);

	SKSE::log::info("Follower Combat Revo loaded for Skyrim 1.6.1170");
	return true;
}
