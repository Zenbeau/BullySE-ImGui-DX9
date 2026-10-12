#include "TrainerRenderGate.h"
#include "TrainerMenuInput.h"
#include "TrainerLog.h"
#include "hooks.h"
#include "gui.h"

#include <stdexcept>
#include <intrin.h>
#include <dinput.h>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include "ModelSwap.h"

#include "../ext/minhook/minhook.h"

#include "../ext/imgui/imgui.h"
#include "../ext/imgui/imgui_impl_win32.h"
#include "../ext/imgui/imgui_impl_dx9.h"

void hooks::Setup()
{
	if (TRAINER_LOG_STATUS("MH_Initialize", MH_Initialize()))
		throw std::runtime_error("Unable to initialize minhook");

	if (TRAINER_LOG_STATUS("MH_CreateHook EndScene", MH_CreateHook(
		VirtualFunction(gui::device, 42),
		TrainerRenderGate::Create(VirtualFunction(gui::device, 42), reinterpret_cast<void*>(&EndScene), 1),
		reinterpret_cast<void**>(&EndSceneOriginal)
	))) throw std::runtime_error("Unable to hook EndScene()");
	
	if (TRAINER_LOG_STATUS("MH_CreateHook Reset", MH_CreateHook(
		VirtualFunction(gui::device, 16),
		TrainerRenderGate::Create(VirtualFunction(gui::device, 16), reinterpret_cast<void*>(&Reset), 2),
		reinterpret_cast<void**>(&ResetOriginal)
	))) throw std::runtime_error("Unable to hook Reset()");

	ModelSwap::InstallHooks();
	if (!Flight::InstallNativeHooks()) throw std::runtime_error("Unable to hook flight physics");

	if (TRAINER_LOG_STATUS("MH_EnableHook", MH_EnableHook(MH_ALL_HOOKS)))
		throw std::runtime_error("Unable to enable hooks");

	gui::DestroyDirectX();
}
void hooks::Destroy() noexcept
{
	dllUnloading.store(true, std::memory_order_release);
	ModelSwap::ClearHookState();
	gui::RestoreWindowProcess();

	TRAINER_LOG_STATUS("MH_DisableHook", MH_DisableHook(MH_ALL_HOOKS));

	TrainerRenderGate::RetireAll();
	TrainerRenderGate::WaitForCalls();

	// MinHook stops new detour entries but does not wait for callbacks that were
	// already executing. Do not unmap their code until every callback returns.
	while (activeDllCallbacks.load(std::memory_order_acquire) != 0)
		Sleep(1);

	// This bundled MinHook only accepts a specific target in MH_RemoveHook.
	// MH_Uninitialize releases all disabled hooks after callbacks have drained.
	TRAINER_LOG_STATUS("MH_Uninitialize", MH_Uninitialize());
}

static bool TrainerHotkeyDown(int key)
{
    return !disableAllHotkeys.load() && (GetAsyncKeyState(key) & 0x8000) != 0;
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
	{
		// This shortcut bypasses TrainerHotkeyDown so it can re-enable hotkeys.
		static bool disableHotkeysChordLast = false;
		const bool disableHotkeysChordDown =
			(GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0 &&
			(GetAsyncKeyState(VK_MENU) & 0x8000) != 0 &&
			(GetAsyncKeyState(VK_HOME) & 0x8000) != 0;
		if (disableHotkeysChordDown && !disableHotkeysChordLast)
		{
			const bool disabled = !disableAllHotkeys.load();
			disableAllHotkeys.store(disabled);
			PlayToggleSound(disabled);
		}
		disableHotkeysChordLast = disableHotkeysChordDown;

		ModelSwap::Update();
		gui::Render();
	}
	
	static const auto returnAddress = TrainerRenderGate::Caller(_AddressOfReturnAddress(), 1);
	const auto result = TRAINER_LOG_STATUS("Original EndScene", EndSceneOriginal(device, device));

	// stop endscene from getting called twice (Cazz's code)
	/*if (TrainerRenderGate::Caller(_AddressOfReturnAddress(), 1) != returnAddress)
		return result;*/

	if (!gui::setup)
		gui::SetupMenu(device);
    if (!TrainerMenuInput::Ready()) return result;
		
	// Toggle GUI
	if (TrainerMenuInput::Pressed())
	{
		gui::open = !gui::open;
		TrainerLog::Menu(gui::open);
		if (gui::open) gui::CenterCursorInGameWindow();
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
	if (!(TrainerHotkeyDown(VK_MENU)))
	{
		if (TrainerHotkeyDown(VK_NUMPAD0)) {
			if (!num0Last) {
				toggle0 = !toggle0;  // Godmode
				PlayToggleSound(toggle0);
				num0Last = true;
			}
		}
		else {
			num0Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD1)) {
			if (!num1Last) {
				toggle1_0 = !toggle1_0;  // Super Damage
				PlayToggleSound(toggle1_0);
				num1Last = true;
			}
		}
		else {
			num1Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD2)) {
			if (!num2Last) {
				toggle1_1 = !toggle1_1;  // Ultra Damage
				PlayToggleSound(toggle1_1);
				num2Last = true;
			}
		}
		else {
			num2Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD3)) {
			if (!num3Last) {
				toggle2 = !toggle2;  // Reverse Damage
				PlayToggleSound(toggle2);
				num3Last = true;
			}
		}
		else {
			num3Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD4)) {
			if (!num4Last) {
				toggle3 = !toggle3;  // Infinite Ammo
				PlayToggleSound(toggle3);
				num4Last = true;
			}
		}
		else {
			num4Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD5)) {
			if (!num5Last) {
				toggle4 = !toggle4;  // Freeze Trouble Meter
				PlayToggleSound(toggle4);
				num5Last = true;
			}
		}
		else {
			num5Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD6)) {
			if (!num6Last) {
				toggle5 = !toggle5;  // Vehicle Speed
				PlayToggleSound(toggle5);
				num6Last = true;
			}
		}
		else {
			num6Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD7)) {
			if (!num7Last) {
				Give_Tickets();
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				num7Last = true;
			}
		}
		else {
			num7Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD8)) {
			if (!num8Last) {
				toggle7 = !toggle7;  // Player Speed
				PlayToggleSound(toggle7);
				num8Last = true;
			}
		}
		else {
			num8Last = false;
		}


		if (TrainerHotkeyDown(VK_NUMPAD9)) {
			if (!num9Last) {
				toggle15 = !toggle15;  // No-Clip
				PlayToggleSound(toggle15);
				num9Last = true;
			}
		}
		else {
			num9Last = false;
		}

		if (!(TrainerHotkeyDown(VK_CONTROL)))
		{
			// F1-F7 keys
			if (TrainerHotkeyDown(VK_F1)) {
				if (!f1Last) {
                    if (toggle12) {
					toggle12_0 = !toggle12_0;  // Freeze English Class Timer
					PlayToggleSound(toggle12_0);
                    }
					f1Last = true;
				}
			}
			else {
				f1Last = false;
			}

			if (TrainerHotkeyDown(VK_F2)) {
				if (!f2Last) {
                    if (toggle12) {
					toggle12_1 = !toggle12_1;  // Freeze Biology Class Timer
					PlayToggleSound(toggle12_1);
                    }
					f2Last = true;
				}
			}
			else {
				f2Last = false;
			}

			if (TrainerHotkeyDown(VK_F3)) {
				if (!f3Last) {
                    if (toggle12) {
					toggle12_2 = !toggle12_2;  // Freeze Geography Class Timer
					PlayToggleSound(toggle12_2);
                    }
					f3Last = true;
				}
			}
			else {
				f3Last = false;
			}

			if (TrainerHotkeyDown(VK_F4)) {
				if (!f4Last) {
                    if (toggle12) {
					toggle12_3 = !toggle12_3;  // Freeze Math Class Timer
					PlayToggleSound(toggle12_3);
                    }
					f4Last = true;
				}
			}
			else {
				f4Last = false;
			}

			if (TrainerHotkeyDown(VK_F5)) {
				if (!f5Last) {
                    if (toggle12) {
					toggle12_4 = !toggle12_4;  // Music Class Ez Progress %
					PlayToggleSound(toggle12_4);
                    }
					f5Last = true;
				}
			}
			else {
				f5Last = false;
			}

			if (TrainerHotkeyDown(VK_F6)) {
				if (!f6Last) {
					ReverseTime();
					PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					f6Last = true;
				}
			}
			else {
				f6Last = false;
			}

			if (TrainerHotkeyDown(VK_F7)) {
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
	if (TrainerHotkeyDown(VK_MENU))
	{
		if (TrainerHotkeyDown(VK_NUMPAD0)) {
			if (!altNum0Last) {
				AddMoney250();  // Add $250,000 money
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				altNum0Last = true;
			}
		}
		else {
			altNum0Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD1)) {
			if (!altNum1Last) {
				Get_All_Weapons(); // Give Weapons & Ammo
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				altNum1Last = true;
			}
		}
		else {
			altNum1Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD2)) {
			if (!altNum2Last) {
				toggle10 = !toggle10;  // Unlock All Weapons and Secret Weapons
				PlayToggleSound(toggle10);
				altNum2Last = true;
			}
		}
		else {
			altNum2Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD3)) {
			if (!altNum3Last) {
				toggle11 = !toggle11;  // Unlock All Collectibles
				PlayToggleSound(toggle11);
				altNum3Last = true;
			}
		}
		else {
			altNum3Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD4)) {
			if (!altNum4Last) {
				toggle12 = !toggle12;  // Classroom Cheats checkbox
				PlayToggleSound(toggle12);
				altNum4Last = true;
			}
		}
		else {
			altNum4Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD5)) {
			if (!altNum5Last) {
				toggle13 = !toggle13;  // Freeze Game Clock
				PlayToggleSound(toggle13);
				altNum5Last = true;
			}
		}
		else {
			altNum5Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD6)) {
			if (!altNum6Last) {
				toggle14 = !toggle14;  // No HUD
				PlayToggleSound(toggle14);
				altNum6Last = true;
			}
		}
		else {
			altNum6Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD7)) {
			if (!altNum7Last) {
				InstantLawnMow(); // Easy Lawn Mowing progress
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				altNum7Last = true;
			}
		}
		else {
			altNum7Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD8)) {
			if (!altNum8Last) {
				Refill_Health();
				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				altNum8Last = true;
			}
		}
		else {
			altNum8Last = false;
		}

		if (TrainerHotkeyDown(VK_NUMPAD9)) {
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
	if (TrainerHotkeyDown(VK_CONTROL))
	{
		// Save Location
		if (TrainerHotkeyDown(VK_F1))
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
		if (TrainerHotkeyDown(VK_F2))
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
		if (TrainerHotkeyDown(VK_F3))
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
	if (TrainerHotkeyDown('T'))
	{
		// Teleport Transistor - Decrement
		if (TrainerHotkeyDown(VK_SUBTRACT))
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
		if (TrainerHotkeyDown(VK_ADD))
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
	if (TrainerHotkeyDown(VK_LMENU))
	{
		if (TrainerHotkeyDown(VK_SUBTRACT))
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

		if (TrainerHotkeyDown(VK_ADD))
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
	if (TrainerHotkeyDown(VK_RMENU))
	{
		if (TrainerHotkeyDown(VK_SUBTRACT))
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

		if (TrainerHotkeyDown(VK_ADD))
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
	if (TrainerHotkeyDown(VK_LCONTROL))
	{
		if (TrainerHotkeyDown(VK_SUBTRACT))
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

		if (TrainerHotkeyDown(VK_ADD))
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
	if (TrainerHotkeyDown(VK_RCONTROL))
	{
		if (TrainerHotkeyDown(VK_SUBTRACT))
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

		if (TrainerHotkeyDown(VK_ADD))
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

