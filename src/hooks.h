#pragma once
#include "gui.h"

namespace hooks
{
	void Setup();
	void Destroy() noexcept;
	inline std::atomic_bool unloadRequested{ false };
	inline std::atomic_bool unloadCleanupComplete{ false };
	inline std::atomic_uintptr_t unloadRestorePlayer{ 0 };
	inline std::atomic_bool unloadClothingRebuilt{ false };
	inline std::atomic_uint16_t jimmySpeechAppearanceModel{ 0 };
	inline std::atomic_bool useSwappedModelSpeech{ false };
	inline std::atomic_uintptr_t nativeMaleStrikeNode{ 0 };
	inline std::atomic_uint16_t nativeMaleStrikeModel{ 0 };
	inline std::atomic_uintptr_t russellOffenseNode{ 0 };
	inline std::atomic_uintptr_t russellRushNode{ 0 };
	inline std::atomic_uintptr_t russellGrappleMovesNode{ 0 };
	inline std::atomic_uintptr_t russellRushStartNode{ 0 };
	inline std::atomic_uintptr_t russellSprintNode{ 0 };
	inline std::atomic_uintptr_t russellSprintSourceNode{ 0 };
	inline std::atomic_uint16_t russellOffenseModel{ 0 };

	using EvaluateActionBranchFn = uintptr_t(__thiscall*)(void*, uintptr_t);
	inline EvaluateActionBranchFn EvaluateActionBranchOriginal = nullptr;
	uintptr_t __fastcall EvaluateActionBranch(void* node, void*, uintptr_t controller) noexcept;

	using PlayActionTracksFn = void(__thiscall*)(void*, uintptr_t);
	inline PlayActionTracksFn PlayActionTracksOriginal = nullptr;
	void __fastcall PlayActionTracks(void* controller, void*, uintptr_t node) noexcept;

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

	using PlayerClothingRebuildFn = void(__thiscall*)(void*, uintptr_t) noexcept;
	inline PlayerClothingRebuildFn PlayerClothingRebuildOriginal = nullptr;
	void __fastcall PlayerClothingRebuild(void* clothingSystem, void*, uintptr_t player) noexcept;

	using BuildSpeechEventFn = uint32_t*(__thiscall*)(void*, uint32_t*, uint32_t,
		uint32_t, uintptr_t, uintptr_t, uint32_t, uint32_t, uint32_t, uint32_t,
		uint32_t) noexcept;
	inline BuildSpeechEventFn BuildSpeechEventOriginal = nullptr;
	uint32_t* __fastcall BuildSpeechEvent(void* manager, void*, uint32_t* eventData,
		uint32_t eventId, uint32_t commentId, uintptr_t speaker, uintptr_t callback,
		uint32_t flags1, uint32_t flags2, uint32_t flags3, uint32_t flags4,
		uint32_t flags5) noexcept;

	using BuildAmbientSpeechEventFn = uint32_t*(__thiscall*)(void*, uint32_t*,
		uintptr_t, uintptr_t, uint32_t, uint32_t, uint32_t, uint32_t,
		uint32_t, uint32_t, uint32_t, uint32_t*) noexcept;
	inline BuildAmbientSpeechEventFn BuildAmbientSpeechEventOriginal = nullptr;
	uint32_t* __fastcall BuildAmbientSpeechEvent(void* manager, void*,
		uint32_t* eventData, uintptr_t speaker, uintptr_t target,
		uint32_t eventContext, uint32_t eventId, uint32_t flags1, uint32_t flags2,
		uint32_t flags3, uint32_t flags4, uint32_t flags5,
		uint32_t* position) noexcept;

	using BuildSpatialSpeechEventFn = uint32_t*(__thiscall*)(void*, uint32_t*,
		uintptr_t, uint32_t, int32_t, uint32_t, uint32_t, uint32_t,
		uint32_t, uint32_t, uint32_t, uint32_t*) noexcept;
	inline BuildSpatialSpeechEventFn BuildSpatialSpeechEventOriginal = nullptr;
	uint32_t* __fastcall BuildSpatialSpeechEvent(void* manager, void*,
		uint32_t* eventData, uintptr_t speaker, uint32_t eventId,
		int32_t commentId, uint32_t flags1, uint32_t flags2, uint32_t flags3,
		uint32_t flags4, uint32_t flags5, uint32_t flags6,
		uint32_t* position) noexcept;
}
