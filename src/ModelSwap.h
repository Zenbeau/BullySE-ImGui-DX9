#pragma once
#include "gui.h"
#include "CreatePed.h"

namespace ModelSwap
{
	void Initialize();
	void InstallHooks();
	void ClearHookState() noexcept;
	void ReleaseResources() noexcept;
	void Update() noexcept;
	bool PrepareUnloadOnGameThread() noexcept;
}

void Swap_Model(PEDS ped, bool keepJimmyTraits);
void MaintainSwappedModelControls();

// Native callbacks/state remain in hooks for compatibility with existing callers.
namespace hooks
{
	using IntegratePedMotionFn = void(__thiscall*)(uintptr_t);
	inline IntegratePedMotionFn IntegratePedMotionOriginal = nullptr;
	void __fastcall IntegratePedMotion(uintptr_t ped, void*) noexcept;
	using InitializeHeldWeaponFn = uint32_t(__thiscall*)(uintptr_t, uintptr_t);
	inline InitializeHeldWeaponFn InitializeHeldWeaponOriginal = nullptr;
	uint32_t __fastcall InitializeHeldWeapon(uintptr_t task, void*, uintptr_t controller) noexcept;
	using SelectSocialInteractionFn = uint32_t(__thiscall*)(uintptr_t);
	inline SelectSocialInteractionFn SelectSocialInteractionOriginal = nullptr;
	uint32_t __fastcall SelectSocialInteraction(uintptr_t social, void*) noexcept;
	using UpdateSocialInteractionFn = uint8_t(__thiscall*)(uintptr_t);
	inline UpdateSocialInteractionFn UpdateSocialInteractionOriginal = nullptr;
	uint8_t __fastcall UpdateSocialInteraction(uintptr_t social, void*) noexcept;
	using DrawSocialAvailabilityFn = void(__thiscall*)(uintptr_t);
	inline DrawSocialAvailabilityFn DrawSocialGreetOriginal = nullptr;
	inline DrawSocialAvailabilityFn DrawSocialKissOriginal = nullptr;
	inline DrawSocialAvailabilityFn DrawSocialFlirtOriginal = nullptr;
	void __fastcall DrawSocialGreet(uintptr_t widget, void*) noexcept;
	void __fastcall DrawSocialKiss(uintptr_t widget, void*) noexcept;
	void __fastcall DrawSocialFlirt(uintptr_t widget, void*) noexcept;
	using IsCombatTargetEligibleFn = uint32_t(__thiscall*)(uintptr_t, uintptr_t, uint32_t, uint8_t, uint8_t);
	inline IsCombatTargetEligibleFn IsCombatTargetEligibleOriginal = nullptr;
	uint32_t __fastcall IsCombatTargetEligible(uintptr_t ped, void*, uintptr_t target,
		uint32_t mode, uint8_t checkDistance, uint8_t checkDead) noexcept;
	using AddPunishmentFn = void(__thiscall*)(uintptr_t, int);
	inline AddPunishmentFn AddPunishmentOriginal = nullptr;
	void __fastcall AddPunishment(uintptr_t ped, void*, int points) noexcept;
	using UpdateSchoolViolationsFn = void(__thiscall*)(uintptr_t);
	inline UpdateSchoolViolationsFn UpdateSchoolViolationsOriginal = nullptr;
	void __fastcall UpdateSchoolViolations(uintptr_t manager, void*) noexcept;
	inline std::atomic_uint16_t jimmySpeechAppearanceModel{ 0 };
	inline std::atomic_bool useSwappedModelSpeech{ false };
	// Full model swaps use their own speech bank and never borrow Jimmy's voice.
	inline std::atomic_uint16_t nativeSpeechModel{ 0 };
	inline std::atomic_uintptr_t nativeSocialRootNode{ 0 };
	inline std::atomic_uintptr_t playerSocialActionsNode{ 0 };
	void ConfigureNativePedControls(uint16_t model, const char* actionPath);
	using EvaluateActionNodeFn = uintptr_t(__thiscall*)(void*, uintptr_t);
	inline EvaluateActionNodeFn EvaluateActionNodeOriginal = nullptr;
	uintptr_t __fastcall EvaluateActionNode(void* node, void*, uintptr_t context) noexcept;
	using CheckCombatKeyFn = uint8_t(__thiscall*)(const uint32_t*, uintptr_t);
	inline CheckCombatKeyFn CheckCombatKeyOriginal = nullptr;
	uint8_t __fastcall CheckCombatKey(const uint32_t* condition, void*, uintptr_t context) noexcept;
	using GrappleTurnDriverFn = uint32_t(__thiscall*)(uintptr_t, float);
	inline GrappleTurnDriverFn GrappleTurnDriverOriginal = nullptr;
	uint32_t __fastcall GrappleTurnDriver(uintptr_t task, void*, float timestep) noexcept;
	using StrugglePromptStartFn = uint32_t(__thiscall*)(uintptr_t);
	inline StrugglePromptStartFn StrugglePromptStartOriginal = nullptr;
	uint32_t __fastcall StrugglePromptStart(uintptr_t task, void*) noexcept;
	inline std::atomic_uintptr_t nativeMaleStrikeNode{ 0 };
	inline std::atomic_uint16_t nativeMaleStrikeModel{ 0 };
	inline std::atomic_uintptr_t russellOffenseNode{ 0 };
	inline std::atomic_uintptr_t russellRushNode{ 0 };
	inline std::atomic_uintptr_t russellGrappleMovesNode{ 0 };
	inline std::atomic_uintptr_t russellRushStartNode{ 0 };
	inline std::atomic_uintptr_t russellSprintNode{ 0 };
	inline std::atomic_uintptr_t russellSprintSourceNode{ 0 };
	inline std::atomic_uintptr_t russellWalkNode{ 0 };
	inline std::atomic_uintptr_t russellWalkSourceNode{ 0 };
	inline std::atomic_uintptr_t russellRunNode{ 0 };
	inline std::atomic_uintptr_t russellRunSourceNode{ 0 };
	inline std::atomic_uintptr_t russellIdleNode{ 0 };
	inline std::atomic_uintptr_t russellIdleSourceNode{ 0 };
	inline std::atomic_uint16_t russellOffenseModel{ 0 };
	constexpr size_t RussellStrikeNodeCount = 6;
	// Short and medium range: light, hammer swing, double axe handle.
	inline std::atomic_uintptr_t russellStrikeBranches[RussellStrikeNodeCount]{};
	inline std::atomic_uintptr_t russellStrikeMoves[RussellStrikeNodeCount]{};
	inline std::atomic_uintptr_t russellPendingStrike{ 0 };

	using EvaluateActionBranchFn = uintptr_t(__thiscall*)(void*, uintptr_t);
	inline EvaluateActionBranchFn EvaluateActionBranchOriginal = nullptr;
	uintptr_t __fastcall EvaluateActionBranch(void* node, void*, uintptr_t controller) noexcept;

	using PlayActionTracksFn = void(__thiscall*)(void*, uintptr_t);
	inline PlayActionTracksFn PlayActionTracksOriginal = nullptr;
	void __fastcall PlayActionTracks(void* controller, void*, uintptr_t node) noexcept;

	using PlayerClothingRebuildFn = void(__thiscall*)(void*, uintptr_t) noexcept;
	inline PlayerClothingRebuildFn PlayerClothingRebuildOriginal = nullptr;
	void __fastcall PlayerClothingRebuild(void* clothingSystem, void*, uintptr_t player) noexcept;
	inline PlayerClothingRebuildFn PlayerClothingComposeOriginal = nullptr;
	void __fastcall PlayerClothingCompose(void* clothingSystem, void*, uintptr_t player) noexcept;
	void QueueJimmyClothingRecompose(uintptr_t player) noexcept;
	using CreateModelInstanceFn = void(__thiscall*)(uintptr_t, uint32_t, uint32_t);
	inline CreateModelInstanceFn CreateModelInstanceOriginal = nullptr;
	void __fastcall CreateModelInstance(uintptr_t entity, void*, uint32_t flags, uint32_t options);
	using UpdateStaminaFn = void(__thiscall*)(uintptr_t) noexcept;
	inline UpdateStaminaFn UpdateStaminaOriginal = nullptr;
	void __fastcall UpdateStamina(uintptr_t ped, void*) noexcept;
	using AdjustStaminaFn = void(__thiscall*)(uintptr_t, float) noexcept;
	inline AdjustStaminaFn AdjustStaminaOriginal = nullptr;
	void __fastcall AdjustStamina(uintptr_t ped, void*, float delta) noexcept;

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
