#pragma once
#include "gui.h"
#include "ModelSwap.h"

namespace hooks
{
	void Setup();
	void Destroy() noexcept;
	inline std::atomic_bool unloadRequested{ false };
	inline std::atomic_bool unloadCleanupComplete{ false };
	inline std::atomic_uintptr_t unloadRestorePlayer{ 0 };
	inline std::atomic_bool unloadClothingRebuilt{ false };
	constexpr void* VirtualFunction(void* thisptr, size_t index) noexcept
	{
		return (*static_cast<void***>(thisptr))[index];
	}

	using EndSceneFn = long(__thiscall*)(void*, IDirect3DDevice9*) noexcept;
	inline EndSceneFn EndSceneOriginal = nullptr;
	long __stdcall EndScene(IDirect3DDevice9* device) noexcept;

	using ResetFn = HRESULT(__thiscall*)(void*, IDirect3DDevice9*, D3DPRESENT_PARAMETERS*) noexcept;
	inline ResetFn ResetOriginal = nullptr;
	HRESULT __stdcall Reset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* params) noexcept;

}
