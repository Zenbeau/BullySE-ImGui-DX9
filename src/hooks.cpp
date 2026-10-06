#include "TrainerLog.h"
#include "hooks.h"
#include "gui.h"

#include <stdexcept>
#include <intrin.h>
#include <dinput.h>
#include <cstring>

#include "../ext/minhook/minhook.h"

#include "../ext/imgui/imgui.h"
#include "../ext/imgui/imgui_impl_win32.h"
#include "../ext/imgui/imgui_impl_dx9.h"

namespace
{
	constexpr uint32_t InvalidSpeechEvent = 0xffffffff;
	constexpr uint32_t SpeechEventCount = 0x1ed;

	bool IsSwappedPlayerSpeaker(uintptr_t speaker) noexcept
	{
		const uint16_t model = hooks::jimmySpeechAppearanceModel.load(std::memory_order_acquire);
		return !dllUnloading.load(std::memory_order_acquire) && model && speaker &&
			speaker == *(uintptr_t*)(modulebase + 0x81AEA8) &&
			*reinterpret_cast<uint16_t*>(speaker + 0x10E) == model;
	}

	uint32_t FindSpeechEvent(const char* name) noexcept
	{
		if (!name)
			return InvalidSpeechEvent;
		const char* const* names = reinterpret_cast<const char* const*>(modulebase + 0x6E74E8);
		for (uint32_t id = 0; id < SpeechEventCount; ++id)
			if (names[id] && std::strcmp(names[id], name) == 0)
				return id;
		return InvalidSpeechEvent;
	}

	bool ModelHasSpeechEvent(uint32_t eventId, uint16_t model) noexcept
	{
		using HasSpeechEventFn = uint8_t(__thiscall*)(uintptr_t, uint32_t, uint32_t);
		return reinterpret_cast<HasSpeechEventFn>(modulebase + 0x19F3E0)(
			modulebase + 0x8F4E10, eventId, model) != 0;
	}

	class ScopedPlayerSpeechModel final
	{
	public:
		explicit ScopedPlayerSpeechModel(uintptr_t speaker) noexcept
		{
			if (!IsSwappedPlayerSpeaker(speaker))
				return;

			short* speakerModel = reinterpret_cast<short*>(speaker + 0x10E);
			modelId = speakerModel;
			visibleModel = *modelId;
			*modelId = 0;
		}

		~ScopedPlayerSpeechModel() noexcept
		{
			if (modelId)
				*modelId = visibleModel;
		}

		ScopedPlayerSpeechModel(const ScopedPlayerSpeechModel&) = delete;
		ScopedPlayerSpeechModel& operator=(const ScopedPlayerSpeechModel&) = delete;

	private:
		short* modelId = nullptr;
		short visibleModel = 0;
	};

	template <typename Invoke>
	uint32_t* RoutePlayerSpeech(void* manager, uintptr_t speaker,
		uint32_t originalEvent, Invoke&& invoke) noexcept
	{
		if (!IsSwappedPlayerSpeaker(speaker))
			return invoke(originalEvent);

		if (hooks::useSwappedModelSpeech.load(std::memory_order_acquire) &&
			originalEvent < SpeechEventCount)
		{
			const char* const* names = reinterpret_cast<const char* const*>(modulebase + 0x6E74E8);
			const char* name = names[originalEvent];
			const char* generalEvent = nullptr;
			if (name && std::strncmp(name, "PLAYER_TAUNT", 12) == 0)
				generalEvent = "TAUNT";
			else if (name && std::strncmp(name, "PLAYER_GREET", 12) == 0)
				generalEvent = "GREET";
			else if (name && std::strncmp(name, "PLAYER_APOLOGY", 14) == 0)
				generalEvent = "TAUNT_RESPONSE_PLEAD";

			const uint32_t exactEvent = name && std::strncmp(name, "PLAYER_", 7) == 0
				? FindSpeechEvent(name + 7) : InvalidSpeechEvent;
			const uint32_t broadEvent = FindSpeechEvent(generalEvent);
			const uint16_t model = hooks::jimmySpeechAppearanceModel.load(std::memory_order_acquire);
			const uint32_t candidates[] = { exactEvent, broadEvent };
			for (uint32_t candidate : candidates)
			{
				if (candidate == InvalidSpeechEvent || !ModelHasSpeechEvent(candidate, model))
					continue;

				int* speechResult = reinterpret_cast<int*>(reinterpret_cast<uintptr_t>(manager) + 0xA88);
				*speechResult = -2;
				uint32_t* result = invoke(candidate);
				if (*speechResult == 0)
					return result;
			}
		}

		ScopedPlayerSpeechModel speechModel(speaker);
		return invoke(originalEvent);
	}
}

void hooks::Setup()
{
	if (TRAINER_LOG_STATUS("MH_Initialize", MH_Initialize()))
		throw std::runtime_error("Unable to initialize minhook");

	if (TRAINER_LOG_STATUS("MH_CreateHook EndScene", MH_CreateHook(
		VirtualFunction(gui::device, 42),
		&EndScene,
		reinterpret_cast<void**>(&EndSceneOriginal)
	))) throw std::runtime_error("Unable to hook EndScene()");
	
	if (TRAINER_LOG_STATUS("MH_CreateHook Reset", MH_CreateHook(
		VirtualFunction(gui::device, 16),
		&Reset,
		reinterpret_cast<void**>(&ResetOriginal)
	))) throw std::runtime_error("Unable to hook Reset()");

	if (TRAINER_LOG_STATUS("MH_CreateHook PlayerClothingRebuild", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x2CCB20),
		&PlayerClothingRebuild,
		reinterpret_cast<void**>(&PlayerClothingRebuildOriginal)
	))) throw std::runtime_error("Unable to hook player clothing rebuild");

	if (TRAINER_LOG_STATUS("MH_CreateHook BuildSpeechEvent", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x1A4AD0),
		&BuildSpeechEvent,
		reinterpret_cast<void**>(&BuildSpeechEventOriginal)
	))) throw std::runtime_error("Unable to hook speech event builder");

	if (TRAINER_LOG_STATUS("MH_CreateHook BuildAmbientSpeechEvent", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x1A4920),
		&BuildAmbientSpeechEvent,
		reinterpret_cast<void**>(&BuildAmbientSpeechEventOriginal)
	))) throw std::runtime_error("Unable to hook ambient speech event builder");

	if (TRAINER_LOG_STATUS("MH_CreateHook BuildSpatialSpeechEvent", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x1A4E70),
		&BuildSpatialSpeechEvent,
		reinterpret_cast<void**>(&BuildSpatialSpeechEventOriginal)
	))) throw std::runtime_error("Unable to hook spatial speech event builder");

	if (TRAINER_LOG_STATUS("MH_CreateHook EvaluateActionBranch", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x1F55F0),
		&EvaluateActionBranch,
		reinterpret_cast<void**>(&EvaluateActionBranchOriginal)
	))) throw std::runtime_error("Unable to hook native player combat input");

	if (TRAINER_LOG_STATUS("MH_CreateHook PlayActionTracks", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x1F3F80),
		&PlayActionTracks,
		reinterpret_cast<void**>(&PlayActionTracksOriginal)
	))) throw std::runtime_error("Unable to hook Russell sprint tasks");

	if (TRAINER_LOG_STATUS("MH_EnableHook", MH_EnableHook(MH_ALL_HOOKS)))
		throw std::runtime_error("Unable to enable hooks");

	gui::DestroyDirectX();
}
void hooks::Destroy() noexcept
{
	dllUnloading.store(true, std::memory_order_release);
	nativeMaleStrikeNode.store(0, std::memory_order_release);
	nativeMaleStrikeModel.store(0, std::memory_order_release);
	russellOffenseNode.store(0, std::memory_order_release);
	russellRushNode.store(0, std::memory_order_release);
	russellGrappleMovesNode.store(0, std::memory_order_release);
	russellRushStartNode.store(0, std::memory_order_release);
	russellSprintNode.store(0, std::memory_order_release);
	russellSprintSourceNode.store(0, std::memory_order_release);
	russellOffenseModel.store(0, std::memory_order_release);
	gui::RestoreWindowProcess();

	TRAINER_LOG_STATUS("MH_DisableHook", MH_DisableHook(MH_ALL_HOOKS));

	// MinHook stops new detour entries but does not wait for callbacks that were
	// already executing. Do not unmap their code until every callback returns.
	while (activeDllCallbacks.load(std::memory_order_acquire) != 0)
		Sleep(1);

	// This bundled MinHook only accepts a specific target in MH_RemoveHook.
	// MH_Uninitialize releases all disabled hooks after callbacks have drained.
	TRAINER_LOG_STATUS("MH_Uninitialize", MH_Uninitialize());
}

uintptr_t __fastcall hooks::EvaluateActionBranch(void* node, void*, uintptr_t controller) noexcept
{
	DllCallbackScope callbackScope;
	const uintptr_t guardedNode = nativeMaleStrikeNode.load(std::memory_order_acquire);
	const uintptr_t bossNode = russellOffenseNode.load(std::memory_order_acquire);
	const uintptr_t rushNode = russellRushNode.load(std::memory_order_acquire);
	const uintptr_t grappleNode = russellGrappleMovesNode.load(std::memory_order_acquire);
	const uintptr_t evaluatedNode = reinterpret_cast<uintptr_t>(node);
	const bool maleStrike = guardedNode && guardedNode == evaluatedNode;
	const bool russellOffense = bossNode && bossNode == evaluatedNode;
	const bool russellRush = rushNode && rushNode == evaluatedNode;
	const bool russellGrapple = grappleNode && grappleNode == evaluatedNode;
	const bool russellAction = russellOffense || russellRush || russellGrapple;
	if (!dllUnloading.load(std::memory_order_acquire) &&
		(maleStrike || russellAction) && controller)
	{
		const uintptr_t ped = *reinterpret_cast<uintptr_t*>(controller + 0x8);
		const uint16_t model = russellAction ?
			russellOffenseModel.load(std::memory_order_acquire) :
			nativeMaleStrikeModel.load(std::memory_order_acquire);
		if (ped && ped == *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) &&
			*reinterpret_cast<uint16_t*>(ped + 0x10E) == model)
		{
			const uintptr_t actionComponent = *reinterpret_cast<uintptr_t*>(ped + 0x2E0);
			if (russellRush)
			{
				using GetCombatTargetFn = uintptr_t(__thiscall*)(uintptr_t);
				const uintptr_t target = reinterpret_cast<GetCombatTargetFn>(
					modulebase + 0x97100)(ped);
				// Paired grapple tracks require a ped (entity type 3).
				if (!target || target == ped ||
					(*reinterpret_cast<uint8_t*>(target + 0x108) & 7) != 3)
					return 0;
			}
			// CV_Male_A lacks the attack-key condition used by the working NPC
			// strike trees. These requests come from PlayerAI, respecting game bindings.
			if (actionComponent)
			{
				const uint8_t strike = *reinterpret_cast<uint8_t*>(actionComponent + 0x2C);
				const uint8_t secondaryStrike = *reinterpret_cast<uint8_t*>(actionComponent + 0x38);
				const uint8_t grab = *reinterpret_cast<uint8_t*>(actionComponent + 0x44);
				if (russellGrapple)
				{
					// The native chooser tests BostonCrab at 75%, then Powerbomb.
					// Supply its player choice while preserving all paired-move tasks.
					*reinterpret_cast<float*>(controller + 0x24) =
						((strike | secondaryStrike) & 3) ? 0.0f : 1.0f;
				}
				else if (russellOffense)
				{
					if (grab & 1)
					{
						// Boss headbutt can consume an untargeted grab. Require the
						// game's lock-on input, then enter its native paired rush.
						if (!(*reinterpret_cast<uint8_t*>(actionComponent + 0x5C) & 3))
							return 0;
						using GetCombatTargetFn = uintptr_t(__thiscall*)(uintptr_t);
						const uintptr_t target = reinterpret_cast<GetCombatTargetFn>(
							modulebase + 0x97100)(ped);
						if (!target || target == ped ||
							(*reinterpret_cast<uint8_t*>(target + 0x108) & 7) != 3)
							return 0;
						return russellRushStartNode.load(std::memory_order_acquire);
					}
					// These are game combat inputs, respecting the user's bindings.
					if (!((grab | secondaryStrike) & 1) &&
						(*reinterpret_cast<float*>(actionComponent + 0x1C) >= 1.05f || !(strike & 1)))
						return 0;
				}
				else if (maleStrike && !(strike & 1))
					return 0;
			}
		}
	}
	return EvaluateActionBranchOriginal(node, controller);
}

void __fastcall hooks::PlayActionTracks(void* actionController, void*, uintptr_t node) noexcept
{
	DllCallbackScope callbackScope;
	const uintptr_t sprintNode = russellSprintNode.load(std::memory_order_acquire);
	const uintptr_t sourceNode = russellSprintSourceNode.load(std::memory_order_acquire);
	if (!dllUnloading.load(std::memory_order_acquire) && sprintNode &&
		node == sprintNode && sourceNode && actionController)
	{
		const uintptr_t context = *reinterpret_cast<uintptr_t*>(
			reinterpret_cast<uintptr_t>(actionController) + 0x18);
		const uintptr_t ped = context ? *reinterpret_cast<uintptr_t*>(context + 8) : 0;
		if (ped && ped == *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) &&
			*reinterpret_cast<uint16_t*>(ped + 0x10E) ==
				russellOffenseModel.load(std::memory_order_acquire))
		{
			auto& count = *reinterpret_cast<uint32_t*>(node + 0x10);
			auto& tracks = *reinterpret_cast<uintptr_t*>(node + 0x14);
			const uint32_t sourceCount = *reinterpret_cast<uint32_t*>(sourceNode + 0x10);
			const auto sourceTracks = *reinterpret_cast<const uintptr_t**>(sourceNode + 0x14);
			if (count == 5 && sourceCount == 10 && tracks && sourceTracks)
			{
				// Keep the boss node's identity and parent paths. The game expands
				// these descriptors into owned tasks during this call; it does not
				// retain the temporary pointer array. Keep its speed-restoration task.
				uintptr_t playerSprintTracks[11];
				std::memcpy(playerSprintTracks, sourceTracks, 10 * sizeof(uintptr_t));
				playerSprintTracks[10] = reinterpret_cast<const uintptr_t*>(tracks)[4];
				const uint32_t oldCount = count;
				const uintptr_t oldTracks = tracks;
				count = 11;
				tracks = reinterpret_cast<uintptr_t>(playerSprintTracks);
				PlayActionTracksOriginal(actionController, node);
				tracks = oldTracks;
				count = oldCount;
				return;
			}
		}
	}
	PlayActionTracksOriginal(actionController, node);
}

long __stdcall hooks::EndScene(IDirect3DDevice9* device) noexcept
{
	DllCallbackScope callbackScope;
    TrainerLog::Callback();
	if (dllUnloading.load(std::memory_order_acquire))
	{
		if (unloadRequested.load(std::memory_order_acquire) &&
			!unloadCleanupComplete.load(std::memory_order_acquire) &&
			gui::PrepareUnloadOnGameThread())
		{
			TrainerLog::Write("Unload: game-thread cleanup beginning; thread=%lu.", GetCurrentThreadId());
			gui::Destroy();
			TrainerLog::Write("Unload: game-thread cleanup complete.");
			TrainerLog::Flush();
			unloadCleanupComplete.store(true, std::memory_order_release);
		}
		return TRAINER_LOG_STATUS("Original EndScene", EndSceneOriginal(device, device));
	}

	IDirect3DSurface9* currentRT = nullptr;
	IDirect3DSurface9* backBuffer = nullptr;

	// Get the currently bound render target (slot 0 = main color buffer)
	device->GetRenderTarget(0, &currentRT);

	// Get the real backbuffer
	device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer);

	bool isBackBuffer = (currentRT == backBuffer);

	// Release refs (Get* adds a ref)
	if (currentRT) currentRT->Release();
	if (backBuffer) backBuffer->Release();

	// Keep backend input state current even while the menu is hidden.
	if (gui::setup && isBackBuffer)
		gui::Render();
	
	static const auto returnAddress = _ReturnAddress();
	const auto result = TRAINER_LOG_STATUS("Original EndScene", EndSceneOriginal(device, device));

	// stop endscene from getting called twice (Cazz's code)
	/*if (_ReturnAddress() != returnAddress)
		return result;*/

	if (!gui::setup)
		gui::SetupMenu(device);
		
	// Toggle GUI
	if (GetAsyncKeyState(VK_INSERT) & 0x8000) {
		if (!insertLast) {
			gui::open = !gui::open;
			TrainerLog::Menu(gui::open);
			if (gui::open)
				gui::CenterCursorInGameWindow();
			insertLast = true;
		}
	}
	else {
		insertLast = false;
	}

	gui::UpdateCursorClip();
	
	if (gui::open)
	{
		DWORD mouseDevicePtr = *(DWORD*)(modulebase + 0x1CCECF8);
		DWORD keyboardDevicePtr = *(DWORD*)(modulebase + 0x1CCECF4);

		// Unacquire the mouse
		if (mouseDevicePtr)
		{
			IDirectInputDevice8W* mouseDevice = (IDirectInputDevice8W*)((DWORD)mouseDevicePtr);
			mouseDevice->Unacquire();
		}

		// Unacquire the keyboard
		if (keyboardDevicePtr)
		{
			IDirectInputDevice8W* keyboardDevice = (IDirectInputDevice8W*)((DWORD)keyboardDevicePtr);
			keyboardDevice->Unacquire();
		}

	}

	// Hotkeys - while Alt key not held down //
	if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
	{
		if (GetAsyncKeyState(VK_NUMPAD0) & 0x8000) {
			if (!num0Last) {
				toggle0 = !toggle0;  // Godmode
				PlayToggleSound(toggle0);
				num0Last = true;
			}
		}
		else {
			num0Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD1) & 0x8000) {
			if (!num1Last) {
				toggle1_0 = !toggle1_0;  // Super Damage
				PlayToggleSound(toggle1_0);
				num1Last = true;
			}
		}
		else {
			num1Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD2) & 0x8000) {
			if (!num2Last) {
				toggle1_1 = !toggle1_1;  // Ultra Damage
				PlayToggleSound(toggle1_1);
				num2Last = true;
			}
		}
		else {
			num2Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD3) & 0x8000) {
			if (!num3Last) {
				toggle2 = !toggle2;  // Reverse Damage
				PlayToggleSound(toggle2);
				num3Last = true;
			}
		}
		else {
			num3Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD4) & 0x8000) {
			if (!num4Last) {
				toggle3 = !toggle3;  // Infinite Ammo
				PlayToggleSound(toggle3);
				num4Last = true;
			}
		}
		else {
			num4Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD5) & 0x8000) {
			if (!num5Last) {
				toggle4 = !toggle4;  // Freeze Trouble Meter
				PlayToggleSound(toggle4);
				num5Last = true;
			}
		}
		else {
			num5Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD6) & 0x8000) {
			if (!num6Last) {
				toggle5 = !toggle5;  // Vehicle Speed
				PlayToggleSound(toggle5);
				num6Last = true;
			}
		}
		else {
			num6Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD7) & 0x8000) {
			if (!num7Last) {
				Give_Tickets();
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				num7Last = true;
			}
		}
		else {
			num7Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD8) & 0x8000) {
			if (!num8Last) {
				toggle7 = !toggle7;  // Fly/Super Run
				PlayToggleSound(toggle7);
				num8Last = true;
			}
		}
		else {
			num8Last = false;
		}

		if (toggle7)
		{
			Player_Speed();
		}

		if (GetAsyncKeyState(VK_NUMPAD9) & 0x8000) {
			if (!num9Last) {
				toggle15 = !toggle15;  // No-Clip
				PlayToggleSound(toggle15);
				num9Last = true;
			}
		}
		else {
			num9Last = false;
		}

		if (!(GetAsyncKeyState(VK_CONTROL) & 0x8000))
		{
			// F1-F7 keys
			if (GetAsyncKeyState(VK_F1) & 0x8000) {
				if (!f1Last) {
					toggle12_0 = !toggle12_0;  // Freeze English Class Timer
					PlayToggleSound(toggle12_0);
					f1Last = true;
				}
			}
			else {
				f1Last = false;
			}

			if (GetAsyncKeyState(VK_F2) & 0x8000) {
				if (!f2Last) {
					toggle12_1 = !toggle12_1;  // Freeze Biology Class Timer
					PlayToggleSound(toggle12_1);
					f2Last = true;
				}
			}
			else {
				f2Last = false;
			}

			if (GetAsyncKeyState(VK_F3) & 0x8000) {
				if (!f3Last) {
					toggle12_2 = !toggle12_2;  // Freeze Geography Class Timer
					PlayToggleSound(toggle12_2);
					f3Last = true;
				}
			}
			else {
				f3Last = false;
			}

			if (GetAsyncKeyState(VK_F4) & 0x8000) {
				if (!f4Last) {
					toggle12_3 = !toggle12_3;  // Freeze Math Class Timer
					PlayToggleSound(toggle12_3);
					f4Last = true;
				}
			}
			else {
				f4Last = false;
			}

			if (GetAsyncKeyState(VK_F5) & 0x8000) {
				if (!f5Last) {
					toggle12_4 = !toggle12_4;  // Music Class Ez Progress %
					PlayToggleSound(toggle12_4);
					f5Last = true;
				}
			}
			else {
				f5Last = false;
			}

			if (GetAsyncKeyState(VK_F6) & 0x8000) {
				if (!f6Last) {
					ReverseTime();
					PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					f6Last = true;
				}
			}
			else {
				f6Last = false;
			}

			if (GetAsyncKeyState(VK_F7) & 0x8000) {
				if (!f7Last) {
					ForwardTime();
					PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					f7Last = true;
				}
			}
			else {
				f7Last = false;
			}
		}  // End CTRL key not held
	}  // End ALT key not held

	// Hotkeys when ALT key is held
	if (GetAsyncKeyState(VK_MENU) & 0x8000)
	{
		if (GetAsyncKeyState(VK_NUMPAD0) & 0x8000) {
			if (!altNum0Last) {
				AddMoney250();  // Add $250,000 money
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				altNum0Last = true;
			}
		}
		else {
			altNum0Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD1) & 0x8000) {
			if (!altNum1Last) {
				Get_All_Weapons(); // Give Weapons & Ammo
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				altNum1Last = true;
			}
		}
		else {
			altNum1Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD2) & 0x8000) {
			if (!altNum2Last) {
				toggle10 = !toggle10;  // Unlock All Weapons and Secret Weapons
				PlayToggleSound(toggle10);
				altNum2Last = true;
			}
		}
		else {
			altNum2Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD3) & 0x8000) {
			if (!altNum3Last) {
				toggle11 = !toggle11;  // Unlock All Collectibles
				PlayToggleSound(toggle11);
				altNum3Last = true;
			}
		}
		else {
			altNum3Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD4) & 0x8000) {
			if (!altNum4Last) {
				toggle12 = !toggle12;  // Classroom Cheats checkbox
				PlayToggleSound(toggle12);
				altNum4Last = true;
			}
		}
		else {
			altNum4Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD5) & 0x8000) {
			if (!altNum5Last) {
				toggle13 = !toggle13;  // Freeze Game Clock
				PlayToggleSound(toggle13);
				altNum5Last = true;
			}
		}
		else {
			altNum5Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD6) & 0x8000) {
			if (!altNum6Last) {
				toggle14 = !toggle14;  // No HUD
				PlayToggleSound(toggle14);
				altNum6Last = true;
			}
		}
		else {
			altNum6Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD7) & 0x8000) {
			if (!altNum7Last) {
				InstantLawnMow(); // Easy Lawn Mowing progress
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				altNum7Last = true;
			}
		}
		else {
			altNum7Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD8) & 0x8000) {
			if (!altNum8Last) {
				Refill_Health();
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				altNum8Last = true;
			}
		}
		else {
			altNum8Last = false;
		}

		if (GetAsyncKeyState(VK_NUMPAD9) & 0x8000) {
			if (!altNum9Last) {
				Pickup_Collectible();  // Teleport to Collectible (by proximity)
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				altNum9Last = true;
			}
		}
		else {
			altNum9Last = false;
		}
	}  // End ALT key held
	
	// When CTRL key is held
	if (GetAsyncKeyState(VK_CONTROL) & 0x8000)
	{
		// Save Location
		if (GetAsyncKeyState(VK_F1) & 0x8000)
		{
			if (!ctrlF1Last) {
				SaveLocation();  // Save Location
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				ctrlF1Last = true;
			}
		}
		else {
			ctrlF1Last = false;
		}

		// Teleport to Saved Location
		if (GetAsyncKeyState(VK_F2) & 0x8000)
		{
			if (!ctrlF2Last) {
				LoadLocation();  // Teleport to Saved Location
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				ctrlF2Last = true;
			}
		}
		else {
			ctrlF2Last = false;
		}

		// Undo Teleport
		if (GetAsyncKeyState(VK_F3) & 0x8000)
		{
			if (!ctrlF3Last) {
				UndoLocation();  // Undo Teleport
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				ctrlF3Last = true;
			}
		}
		else {
			ctrlF3Last = false;
		}
	}  // End CTRL key held

	// Teleport keys with various modifier combos (T, Left Alt, Right Alt, Left Ctrl, Right Ctrl)
	// T + Subtract/Add
	if (GetAsyncKeyState('T') & 0x8000)
	{
		// Teleport Transistor - Decrement
		if (GetAsyncKeyState(VK_SUBTRACT) & 0x8000)
		{
			if (!tMinusLast) {
				Teleport_Transistor(false);
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				tMinusLast = true;
			}
		}
		else {
			tMinusLast = false;
		}

		// Teleport Transistor - Increment
		if (GetAsyncKeyState(VK_ADD) & 0x8000)
		{
			if (!tPlusLast) {
				Teleport_Transistor(true);
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				tPlusLast = true;
			}
		}
		else {
			tPlusLast = false;
		}
	}

	// Left Alt + Subtract/Add
	if (GetAsyncKeyState(VK_LMENU) & 0x8000)
	{
		if (GetAsyncKeyState(VK_SUBTRACT) & 0x8000)
		{
			if (!lAltMinusLast) {
				Teleport_Rubberband(false);
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				lAltMinusLast = true;
			}
		}
		else {
			lAltMinusLast = false;
		}

		if (GetAsyncKeyState(VK_ADD) & 0x8000)
		{
			if (!lAltPlusLast) {
				Teleport_Rubberband(true);
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				lAltPlusLast = true;
			}
		}
		else {
			lAltPlusLast = false;
		}
	}

	// Right Alt + Subtract/Add
	if (GetAsyncKeyState(VK_RMENU) & 0x8000)
	{
		if (GetAsyncKeyState(VK_SUBTRACT) & 0x8000)
		{
			if (!rAltMinusLast) {
				Teleport_GnG(false);
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				rAltMinusLast = true;
			}
		}
		else {
			rAltMinusLast = false;
		}

		if (GetAsyncKeyState(VK_ADD) & 0x8000)
		{
			if (!rAltPlusLast) {
				Teleport_GnG(true);
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				rAltPlusLast = true;
			}
		}
		else {
			rAltPlusLast = false;
		}
	}

	// Left Ctrl + Subtract/Add
	if (GetAsyncKeyState(VK_LCONTROL) & 0x8000)
	{
		if (GetAsyncKeyState(VK_SUBTRACT) & 0x8000)
		{
			if (!lCtrlMinusLast) {
				Teleport_Gnome(false);
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				lCtrlMinusLast = true;
			}
		}
		else {
			lCtrlMinusLast = false;
		}

		if (GetAsyncKeyState(VK_ADD) & 0x8000)
		{
			if (!lCtrlPlusLast) {
				Teleport_Gnome(true);
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				lCtrlPlusLast = true;
			}
		}
		else {
			lCtrlPlusLast = false;
		}
	}

	// Right Ctrl + Subtract/Add
	if (GetAsyncKeyState(VK_RCONTROL) & 0x8000)
	{
		if (GetAsyncKeyState(VK_SUBTRACT) & 0x8000)
		{
			if (!rCtrlMinusLast) {
				Teleport_Pump_Tomb(false);
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				rCtrlMinusLast = true;
			}
		}
		else {
			rCtrlMinusLast = false;
		}

		if (GetAsyncKeyState(VK_ADD) & 0x8000)
		{
			if (!rCtrlPlusLast) {
				Teleport_Pump_Tomb(true);
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				rCtrlPlusLast = true;
			}
		}
		else {
			rCtrlPlusLast = false;
		}
	}
	
	HandleEmergencyVehicleExit();
	UpdateCustomFpsLimit();

	if (toggle5) {
		Vehicle_Speed();  // gives vehicle speed
	}

	if (toggle16) {
		Vehicle_Fly();  // makes vehicle float
	}
	
	return result;
}
HRESULT __stdcall hooks::Reset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* params) noexcept
{
	DllCallbackScope callbackScope;
	// A pending unload can span a focus/device reset. Release default-pool
	// resources on this device thread even while waiting for Jimmy's rebuild.
	if (gui::setup)
		ImGui_ImplDX9_InvalidateDeviceObjects();

	const auto result = TRAINER_LOG_STATUS("ResetOriginal", ResetOriginal(device, device, params));

	// A lost D3D9 device can reject Reset several times while the game changes
	// focus. Recreating ImGui resources against that lost device leaves another
	// invalid resource state for the next frame/reset attempt.
	if (gui::setup && SUCCEEDED(result) && !dllUnloading.load(std::memory_order_acquire))
		TRAINER_LOG_BOOL("ImGui_ImplDX9_CreateDeviceObjects", ImGui_ImplDX9_CreateDeviceObjects());

	return result;
}

void __fastcall hooks::PlayerClothingRebuild(
	void* clothingSystem,
	void*,
	uintptr_t player) noexcept
{
	DllCallbackScope callbackScope;

	// Bully's clothing compositor assumes Jimmy's modular skeleton. Passing a
	// full NPC model (Zoe, Beatrice, etc.) makes its torso traversal interpret
	// the 0xFF bone sentinel as a pointer and crash at Bully.exe+2D0FA7.
	const uintptr_t mainPlayer = *(uintptr_t*)(modulebase + 0x81AEA8);
	if (player && player == mainPlayer)
	{
		// Read the authoritative model ID from the game instead of relying on
		// DLL-local state. This remains correct after the menu is uninjected and
		// reinjected while the swapped model stays active.
		const short modelId = *(short*)(player + 0x10E);
		if (modelId != 0) // 0 is Jimmy's modular player model
			return;
	}

	PlayerClothingRebuildOriginal(clothingSystem, player);
	if (player && player == unloadRestorePlayer.load(std::memory_order_acquire) &&
		*reinterpret_cast<uint16_t*>(player + 0x10E) == 0)
	{
		unloadClothingRebuilt.store(true, std::memory_order_release);
		TrainerLog::Write("Unload: Jimmy clothing rebuild returned successfully.");
	}
}

uint32_t* __fastcall hooks::BuildSpeechEvent(
	void* manager, void*, uint32_t* eventData, uint32_t eventId,
	uint32_t commentId, uintptr_t speaker, uintptr_t callback,
	uint32_t flags1, uint32_t flags2, uint32_t flags3,
	uint32_t flags4, uint32_t flags5) noexcept
{
	DllCallbackScope callbackScope;
	return RoutePlayerSpeech(manager, speaker, eventId, [&](uint32_t speechEvent) noexcept {
		return BuildSpeechEventOriginal(manager, eventData, speechEvent,
			commentId, speaker, callback, flags1, flags2, flags3, flags4, flags5);
	});
}

uint32_t* __fastcall hooks::BuildAmbientSpeechEvent(
	void* manager, void*, uint32_t* eventData, uintptr_t speaker,
	uintptr_t target, uint32_t eventContext, uint32_t eventId,
	uint32_t flags1, uint32_t flags2, uint32_t flags3,
	uint32_t flags4, uint32_t flags5, uint32_t* position) noexcept
{
	DllCallbackScope callbackScope;
	return RoutePlayerSpeech(manager, speaker, eventId, [&](uint32_t speechEvent) noexcept {
		return BuildAmbientSpeechEventOriginal(manager, eventData, speaker, target,
			eventContext, speechEvent, flags1, flags2, flags3, flags4, flags5, position);
	});
}

uint32_t* __fastcall hooks::BuildSpatialSpeechEvent(
	void* manager, void*, uint32_t* eventData, uintptr_t speaker,
	uint32_t eventId, int32_t commentId, uint32_t flags1, uint32_t flags2,
	uint32_t flags3, uint32_t flags4, uint32_t flags5,
	uint32_t flags6, uint32_t* position) noexcept
{
	DllCallbackScope callbackScope;
	return RoutePlayerSpeech(manager, speaker, eventId, [&](uint32_t speechEvent) noexcept {
		return BuildSpatialSpeechEventOriginal(manager, eventData, speaker,
			speechEvent, commentId, flags1, flags2, flags3, flags4, flags5, flags6,
			position);
	});
}
