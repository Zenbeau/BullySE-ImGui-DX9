#include "ModelSwap.h"
#include "hooks.h"
#include "TrainerLog.h"
#include "NativePedProfiles.h"
#include "NativePedExtras.h"
#include "../ext/minhook/minhook.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

// Model Changer (Swap Model)
typedef void(__thiscall* _Full_Model_Changer)(uintptr_t CPed, int modelID, int a3);
_Full_Model_Changer Full_Model_Changer;

typedef void(__thiscall* _Model_Changer)(uintptr_t CPed, int modelID, int a3);
_Model_Changer Model_Changer;

typedef uintptr_t(__cdecl* _Get_Model_Streaming_Info)(int modelID);
_Get_Model_Streaming_Info Get_Model_Streaming_Info;

typedef void(__cdecl* _Request_Model)(int modelID, int a1);
_Request_Model Request_Model;

typedef uintptr_t(__thiscall* _Model_Load3)(uintptr_t thisObj, int modelID);
_Model_Load3 Model_Load3;

typedef void(__thiscall* _Destroy_Model)(uintptr_t thisObj);
_Destroy_Model Destroy_Model;

typedef void(__cdecl* _Model_Load5)(uintptr_t a1, uintptr_t a2, char a3);
_Model_Load5 Model_Load5;

typedef DWORD(__cdecl* _Get_Ped_Act_Obj)(uintptr_t a1, int a2);
_Get_Ped_Act_Obj Get_Ped_Act_Obj;

using SetPedTreeFn = void(__thiscall*)(uintptr_t, const char*, const char*);
SetPedTreeFn Set_Ped_Action_Tree;
SetPedTreeFn Set_Ped_AI_Tree;

namespace
{
	struct RussellAnimationReference
	{
		uintptr_t owner = 0;
		int localId = 0;
	};
	RussellAnimationReference russellAnimations[3];
	uintptr_t russellTreeOwner = 0;
	RussellAnimationReference authorityAnimations[2];
	RussellAnimationReference greaserStrikerAnimations[2];
	RussellAnimationReference townieStrikerAnimations[3];

	void ReleaseAuthorityAnimations(bool keepLoaded = false) noexcept
	{
		using ReleaseGroupFn = uint32_t(__stdcall*)(uintptr_t, int, int);
		const auto releaseGroup = reinterpret_cast<ReleaseGroupFn>(modulebase + 0x2BD030);
		for (auto& group : authorityAnimations)
		{
			if (group.owner)
				releaseGroup(group.owner, group.localId, keepLoaded ? 1 : 0);
			group = {};
		}
	}

	bool LoadAuthorityAnimations(bool femaleTeacher = false)
	{
		using FindGroupFn = int(__cdecl*)(const char*);
		using GetGroupOwnerFn = uintptr_t(__cdecl*)(int, int*);
		using RetainGroupFn = uint32_t(__stdcall*)(uintptr_t, int);
		const auto findGroup = reinterpret_cast<FindGroupFn>(modulebase + 0x12DAD0);
		const auto getOwner = reinterpret_cast<GetGroupOwnerFn>(modulebase + 0x12DB50);
		const auto retainGroup = reinterpret_cast<RetainGroupFn>(modulebase + 0x2BD010);
		// Authority's fallback idle belongs to CV_Male; its counter strike
		// belongs to F_Adult despite the CV_MALE clip prefix.
		const char* names[] = { femaleTeacher ? "Authority" : "CV_Male",
			femaleTeacher ? "TE_Female" : "F_Adult" };
		int ids[2];
		for (int i = 0; i < 2; ++i)
		{
			ids[i] = findGroup(names[i]);
			if (ids[i] < 0)
				return false;
			Request_Model(ids[i], 4);
		}
		Load_All_Requested_Models(false);
		for (int i = 0; i < 2; ++i)
		{
			RussellAnimationReference group;
			group.owner = getOwner(ids[i], &group.localId);
			const uintptr_t info = Get_Model_Streaming_Info(ids[i]);
			if (!group.owner || !info || *reinterpret_cast<uint8_t*>(info + 4) != 1 ||
				retainGroup(group.owner, group.localId) != 0)
			{
				ReleaseAuthorityAnimations();
				return false;
			}
			authorityAnimations[i] = group;
		}
		return true;
	}

	void ReleaseGreaserStrikerAnimations(bool keepLoaded = false) noexcept
	{
		using ReleaseGroupFn = uint32_t(__stdcall*)(uintptr_t, int, int);
		const auto releaseGroup = reinterpret_cast<ReleaseGroupFn>(modulebase + 0x2BD030);
		for (auto& group : greaserStrikerAnimations)
		{
			if (group.owner)
				releaseGroup(group.owner, group.localId, keepLoaded ? 1 : 0);
			group = {};
		}
	}

	bool LoadGreaserStrikerAnimations()
	{
		using FindGroupFn = int(__cdecl*)(const char*);
		using GetGroupOwnerFn = uintptr_t(__cdecl*)(int, int*);
		using RetainGroupFn = uint32_t(__stdcall*)(uintptr_t, int);
		const auto findGroup = reinterpret_cast<FindGroupFn>(modulebase + 0x12DAD0);
		const auto getOwner = reinterpret_cast<GetGroupOwnerFn>(modulebase + 0x12DB50);
		const auto retainGroup = reinterpret_cast<RetainGroupFn>(modulebase + 0x2BD010);
		// Regular Johnny uses G_Striker_A but his model loads G_Johnny.
		// Retain the native tree's strike/grab and idle/strafe dependencies.
		const char* names[] = { "G_Striker", "F_Greas" };
		int ids[2];
		for (int i = 0; i < 2; ++i)
		{
			ids[i] = findGroup(names[i]);
			if (ids[i] < 0)
				return false;
			Request_Model(ids[i], 4);
		}
		Load_All_Requested_Models(false);
		for (int i = 0; i < 2; ++i)
		{
			RussellAnimationReference group;
			group.owner = getOwner(ids[i], &group.localId);
			const uintptr_t info = Get_Model_Streaming_Info(ids[i]);
			if (!group.owner || !info || *reinterpret_cast<uint8_t*>(info + 4) != 1 ||
				retainGroup(group.owner, group.localId) != 0)
			{
				ReleaseGreaserStrikerAnimations();
				return false;
			}
			greaserStrikerAnimations[i] = group;
		}
		return true;
	}

	void ReleaseTownieStrikerAnimations(bool keepLoaded = false) noexcept
	{
		using ReleaseGroupFn = uint32_t(__stdcall*)(uintptr_t, int, int);
		const auto releaseGroup = reinterpret_cast<ReleaseGroupFn>(modulebase + 0x2BD030);
		for (auto& group : townieStrikerAnimations)
		{
			if (group.owner)
				releaseGroup(group.owner, group.localId, keepLoaded ? 1 : 0);
			group = {};
		}
	}

	bool LoadTownieStrikerAnimations()
	{
		using FindGroupFn = int(__cdecl*)(const char*);
		using GetGroupOwnerFn = uintptr_t(__cdecl*)(int, int*);
		using RetainGroupFn = uint32_t(__stdcall*)(uintptr_t, int);
		const auto findGroup = reinterpret_cast<FindGroupFn>(modulebase + 0x12DAD0);
		const auto getOwner = reinterpret_cast<GetGroupOwnerFn>(modulebase + 0x12DB50);
		const auto retainGroup = reinterpret_cast<RetainGroupFn>(modulebase + 0x2BD010);
		// Edgar uses DO_Striker_A while his appearance loads DO_Edgar.
		// The PUNCH_1/2/3 clips belong to DO_StrikeCombo; HEAVY_PUNCH_1
		// belongs to DO_Striker despite their shared DO_STRIKER_A prefix.
		const char* names[] = { "DO_Striker", "F_Douts", "DO_StrikeCombo" };
		constexpr int groupCount = sizeof(names) / sizeof(names[0]);
		int ids[groupCount];
		for (int i = 0; i < groupCount; ++i)
		{
			ids[i] = findGroup(names[i]);
			if (ids[i] < 0)
				return false;
			Request_Model(ids[i], 4);
		}
		Load_All_Requested_Models(false);
		for (int i = 0; i < groupCount; ++i)
		{
			RussellAnimationReference group;
			group.owner = getOwner(ids[i], &group.localId);
			const uintptr_t info = Get_Model_Streaming_Info(ids[i]);
			if (!group.owner || !info || *reinterpret_cast<uint8_t*>(info + 4) != 1 ||
				retainGroup(group.owner, group.localId) != 0)
			{
				ReleaseTownieStrikerAnimations();
				return false;
			}
			townieStrikerAnimations[i] = group;
		}
		return true;
	}

	void ReleaseRussellAnimations(bool keepLoaded = false) noexcept
	{
		using ReleaseGroupFn = uint32_t(__stdcall*)(uintptr_t, int, int);
		const auto releaseGroup = reinterpret_cast<ReleaseGroupFn>(modulebase + 0x2BD030);
		for (auto& group : russellAnimations)
		{
			if (group.owner)
				releaseGroup(group.owner, group.localId, keepLoaded ? 1 : 0);
			group = {};
		}
	}

	bool LoadRussellAnimations()
	{
		using FindGroupFn = int(__cdecl*)(const char*);
		using GetGroupOwnerFn = uintptr_t(__cdecl*)(int, int*);
		using RetainGroupFn = uint32_t(__stdcall*)(uintptr_t, int);
		const auto findGroup = reinterpret_cast<FindGroupFn>(modulebase + 0x12DAD0);
		const auto getOwner = reinterpret_cast<GetGroupOwnerFn>(modulebase + 0x12DB50);
		const auto retainGroup = reinterpret_cast<RetainGroupFn>(modulebase + 0x2BD010);
		// Russell's native HB_ANTIC/HB_RUN_CYC clips belong to J_Striker's
		// resource group despite their RUSSELL clip-name prefix. Keep that
		// dependency resident; loading only Russell leaves charge clips absent.
		const char* names[] = { "Russell", "Russell_Pbomb", "J_Striker" };
		constexpr int groupCount = sizeof(names) / sizeof(names[0]);
		int ids[groupCount];
		for (int i = 0; i < groupCount; ++i)
		{
			ids[i] = findGroup(names[i]);
			if (ids[i] < 0)
				return false;
			Request_Model(ids[i], 4);
		}
		Load_All_Requested_Models(false);
		for (int i = 0; i < groupCount; ++i)
		{
			RussellAnimationReference group;
			group.owner = getOwner(ids[i], &group.localId);
			const uintptr_t streamingInfo = Get_Model_Streaming_Info(ids[i]);
			if (!group.owner || !streamingInfo ||
				*reinterpret_cast<uint8_t*>(streamingInfo + 4) != 1 ||
				retainGroup(group.owner, group.localId) != 0)
			{
				ReleaseRussellAnimations();
				return false;
			}
			russellAnimations[i] = group;
		}
		return true;
	}
}

//void Swap_Model(PEDS ped)  // skin only (weird bug with this when riding bicycles)
//{
//	if (*(bool*)((uintptr_t)Get_Model_Streaming_Info(ped) + 0x4) != true)  // Bully.exe+12DD30
//	{
//		Request_Model(ped, 22);  // Bully.exe+132020
//		Destroy_Model(Model_Load3((modulebase + 0x902850), ped));  // Bully.exe+0x1D9450, Bully.exe+1DB940
//		//Model_Load5((modulebase + 0x528AD4), (modulebase + 0x50250C), false);  // Bully.exe+3C4F0
//		Load_All_Requested_Models(false);  // Bully.exe+133EE0
//	}
//
//	uintptr_t playerObj = Get_Player_Object();
//
//	if (playerObj) {
//		Model_Changer(playerObj, ped, 1);  // Bully.exe+68660
//		//*(WORD*)((uintptr_t)playerObj + 0x10E) = 0;
//	}
//}

static uintptr_t nativeControlPlayer = 0;
static uintptr_t nativePlayerAINode = 0;
static uintptr_t nativeActionRootNode = 0;
static uintptr_t retainedControlPlayer = 0;
static uintptr_t retainedPlayerAINode = 0;
static uintptr_t retainedActionRootNode = 0;
using RefreshSkeletonLimbBindingsFn = void(__thiscall*)(uintptr_t);
static RefreshSkeletonLimbBindingsFn RefreshSkeletonLimbBindings = nullptr;
static std::atomic_uintptr_t ratRetainedDefaultNode{ 0 };
using ClearHeldWeaponFn = void(__thiscall*)(uintptr_t);
using SelectWeaponWheelItemFn = void(__thiscall*)(uintptr_t, int);
static ClearHeldWeaponFn ClearHeldWeapon = nullptr;
static SelectWeaponWheelItemFn SelectWeaponWheelItem = nullptr;

static void ClearPlayerHeldWeapon(uintptr_t player) noexcept
{
	// Use the game's normal detach/release path; inventory and ammo stay intact.
	const uintptr_t weapon = *reinterpret_cast<uintptr_t*>(player + 0x1D0);
	const uintptr_t actions = *reinterpret_cast<uintptr_t*>(player + 0x2E0);
	const uintptr_t wheel = *reinterpret_cast<uintptr_t*>(modulebase + 0x8674F0);
	const bool held = weapon && *reinterpret_cast<int16_t*>(weapon + 0x10E) > 0;
	const bool requested = actions && *reinterpret_cast<int32_t*>(actions + 0x18) > 0;
	const bool desired = *reinterpret_cast<int32_t*>(player + 0x1574) > 0;
	const bool selected = wheel && *reinterpret_cast<int32_t*>(wheel + 0xC0) > 0;
	if (!held && !requested && !desired && !selected)
		return;
	if (held)
		ClearHeldWeapon(weapon);
	if (actions)
		*reinterpret_cast<int32_t*>(actions + 0x18) = -1;
	*reinterpret_cast<int32_t*>(player + 0x1574) = -1;
	*reinterpret_cast<int32_t*>(player + 0x1578) = 0;
	if (selected)
		SelectWeaponWheelItem(wheel, -1);
}

static bool KeepRatPlayerUnarmed(uintptr_t player) noexcept
{
	if (dllUnloading.load(std::memory_order_acquire) || !player ||
		player != *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) ||
		*reinterpret_cast<uint16_t*>(player + 0x10E) != 136)
		return false;
	ClearPlayerHeldWeapon(player);
	return true;
}

static void ClearSwappedModelControls(uintptr_t playerObj, bool keepLoaded = false)
{
	// SetModelAndTraits preserves explicit tree paths at actions +4C0/+500.
	// Remove our retained Player override before forgetting its owner, so the
	// next full model swap rebuilds from that model's native action definition.
	const bool clearOwnedActionTree = playerObj &&
		(retainedControlPlayer == playerObj || russellTreeOwner == playerObj);
	retainedControlPlayer = 0;
	retainedPlayerAINode = 0;
	retainedActionRootNode = 0;
	ratRetainedDefaultNode.store(0, std::memory_order_release);
	hooks::ConfigureNativePedControls(0, nullptr);
	hooks::jimmySpeechAppearanceModel.store(0, std::memory_order_release);
	hooks::useSwappedModelSpeech.store(false, std::memory_order_release);
	hooks::nativeSpeechModel.store(0, std::memory_order_release);
	hooks::nativeSocialRootNode.store(0, std::memory_order_release);
	hooks::playerSocialActionsNode.store(0, std::memory_order_release);
	hooks::nativeMaleStrikeNode.store(0, std::memory_order_release);
	hooks::nativeMaleStrikeModel.store(0, std::memory_order_release);
	hooks::russellOffenseNode.store(0, std::memory_order_release);
	hooks::russellRushNode.store(0, std::memory_order_release);
	hooks::russellGrappleMovesNode.store(0, std::memory_order_release);
	hooks::russellRushStartNode.store(0, std::memory_order_release);
	hooks::russellSprintNode.store(0, std::memory_order_release);
	hooks::russellSprintSourceNode.store(0, std::memory_order_release);
	hooks::russellWalkNode.store(0, std::memory_order_release);
	hooks::russellWalkSourceNode.store(0, std::memory_order_release);
	hooks::russellRunNode.store(0, std::memory_order_release);
	hooks::russellRunSourceNode.store(0, std::memory_order_release);
	hooks::russellIdleNode.store(0, std::memory_order_release);
	hooks::russellIdleSourceNode.store(0, std::memory_order_release);
	hooks::russellOffenseModel.store(0, std::memory_order_release);
	hooks::russellPendingStrike.store(0, std::memory_order_release);
	for (size_t i = 0; i < hooks::RussellStrikeNodeCount; ++i)
	{
		hooks::russellStrikeBranches[i].store(0, std::memory_order_release);
		hooks::russellStrikeMoves[i].store(0, std::memory_order_release);
	}
	if (clearOwnedActionTree)
	{
		Set_Ped_Action_Tree(playerObj, nullptr, nullptr);
		TrainerLog::Write("Swap controls: cleared trainer-owned action-tree override for player=%p.",
			reinterpret_cast<void*>(playerObj));
	}
	russellTreeOwner = 0;
	ReleaseRussellAnimations(keepLoaded);
	ReleaseAuthorityAnimations(keepLoaded);
	ReleaseGreaserStrikerAnimations(keepLoaded);
	ReleaseTownieStrikerAnimations(keepLoaded);
	nativeControlPlayer = 0;
	nativePlayerAINode = 0;
	nativeActionRootNode = 0;
}

// Shared by Swap Model and recovery. This configures controls and caches only;
// it never changes geometry, stats, health or the selected model.
static void ConfigureSwappedModelControls(uintptr_t playerObj, PEDS ped)
{
	Set_Ped_AI_Tree(playerObj, "/Global/PlayerAI", "Act/PlayerAI.act");
	if ((ped == PEDS::RUSSELL || ped == PEDS::RUSSELL_2))
	{
		if (LoadRussellAnimations())
		{
			Set_Ped_Action_Tree(playerObj, "/Global/BOSS_Russell", "Act/Anim/BOSS_Russell.act");
			russellTreeOwner = playerObj;
			const uintptr_t offenseNode = Get_Ped_Act_Obj(
				reinterpret_cast<uintptr_t>("/Global/BOSS_Russell/Offense"), 0);
			const char* rushPath = "/Global/BOSS_Russell/Offense/Special/Invincible/BarserkGrapple";
			const uintptr_t rushNode = Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(rushPath), 0);
			const uintptr_t grappleNode = Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(
				"/Global/BOSS_Russell/Offense/Special/Invincible/BarserkGrapple/"
				"BarserkGrapple_Antic/BarserkGrapple_RunCyc/BarserkGrappleMoves"), 0);
			const uintptr_t rushStartNode = Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(
				"/Global/BOSS_Russell/Offense/Special/Invincible/BarserkGrapple/BarserkGrapple_Antic"), 0);
			const uintptr_t sprintNode = Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(
				"/Global/BOSS_Russell/Default_KEY/ExecuteNodes/Free/SprintBasic/SprintBasic"), 0);
			const uintptr_t sprintSourceNode = Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(
				"/Global/B_Striker_A/Default_KEY/ExecuteNodes/Free/SprintBasic/SprintBasic"), 0);
			const char* strikePaths[] = {
				"/Global/BOSS_Russell/Offense/Short/Strikes/LightAttacks",
				"/Global/BOSS_Russell/Offense/Short/Strikes/HeavyAttacks",
				"/Global/BOSS_Russell/Offense/Short/Strikes/Unblockable",
				"/Global/BOSS_Russell/Offense/Medium/Strikes/LightAttacks",
				"/Global/BOSS_Russell/Offense/Medium/Strikes/HeavyAttacks",
				"/Global/BOSS_Russell/Offense/Medium/Strikes/Unblockable"
			};
			const char* strikeMovePaths[] = {
				"/Global/BOSS_Russell/Offense/Short/Strikes/LightAttacks/OverHand",
				"/Global/BOSS_Russell/Offense/Short/Strikes/HeavyAttacks/HammerStrike_L",
				"/Global/BOSS_Russell/Offense/Short/Strikes/Unblockable/DoubleAxeHandle",
				"/Global/BOSS_Russell/Offense/Medium/Strikes/LightAttacks/OverHand",
				"/Global/BOSS_Russell/Offense/Medium/Strikes/HeavyAttacks/HammerStrike_L",
				"/Global/BOSS_Russell/Offense/Medium/Strikes/Unblockable/DoubleAxeHandle"
			};
			for (size_t i = 0; i < hooks::RussellStrikeNodeCount; ++i)
			{
				hooks::russellStrikeBranches[i].store(Get_Ped_Act_Obj(
					reinterpret_cast<uintptr_t>(strikePaths[i]), 0), std::memory_order_release);
				hooks::russellStrikeMoves[i].store(Get_Ped_Act_Obj(
					reinterpret_cast<uintptr_t>(strikeMovePaths[i]), 0), std::memory_order_release);
			}
			hooks::russellOffenseModel.store(static_cast<uint16_t>(ped), std::memory_order_release);
			hooks::russellRushNode.store(rushNode, std::memory_order_release);
			hooks::russellGrappleMovesNode.store(grappleNode, std::memory_order_release);
			hooks::russellRushStartNode.store(rushStartNode, std::memory_order_release);
			hooks::russellSprintNode.store(sprintNode, std::memory_order_release);
			hooks::russellSprintSourceNode.store(sprintSourceNode, std::memory_order_release);
			hooks::russellWalkNode.store(Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(
				"/Global/BOSS_Russell/Default_KEY/ExecuteNodes/Free/WalkBasic/WalkBasic"), 0), std::memory_order_release);
			hooks::russellWalkSourceNode.store(Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(
				"/Global/B_Striker_A/Default_KEY/ExecuteNodes/Free/WalkBasic/WalkBasic"), 0), std::memory_order_release);
			hooks::russellRunNode.store(Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(
				"/Global/BOSS_Russell/Default_KEY/ExecuteNodes/Free/RunBasic/RunBasic"), 0), std::memory_order_release);
			hooks::russellRunSourceNode.store(Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(
				"/Global/B_Striker_A/Default_KEY/ExecuteNodes/Free/RunBasic"), 0), std::memory_order_release);
			hooks::russellIdleNode.store(Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(
				"/Global/BOSS_Russell/Default_KEY/IDLE"), 0), std::memory_order_release);
			hooks::russellIdleSourceNode.store(Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(
				"/Global/B_Striker_A/Default_KEY/IDLE"), 0), std::memory_order_release);
			hooks::russellOffenseNode.store(offenseNode, std::memory_order_release);
		}
		else
			TrainerLog::Write("Russell animation loading failed; keeping the regular combat tree.");
	}

	if (ped != PEDS::PLAYER)
	{
		const uintptr_t modelInfo = *(uintptr_t*)(modulebase + 0x867738 + static_cast<int>(ped) * 4);
		const char* actionPath = modelInfo ? *(const char**)(modelInfo + 0x64) : nullptr;
		if (actionPath && std::strcmp(actionPath, "/Global/CV_Male_A") == 0)
		{
			const uintptr_t strikeNode = Get_Ped_Act_Obj(
				reinterpret_cast<uintptr_t>("/Global/CV_Male_A/Offense/Short/LightAttacks"), 0);
			hooks::nativeMaleStrikeModel.store(static_cast<uint16_t>(ped), std::memory_order_release);
			hooks::nativeMaleStrikeNode.store(strikeNode, std::memory_order_release);
		}
	}

	if (ped != PEDS::PLAYER)
	{
		const uint16_t model = *reinterpret_cast<uint16_t*>(playerObj + 0x10E);
		const uintptr_t modelInfo = *reinterpret_cast<uintptr_t*>(
			modulebase + 0x867738 + model * sizeof(uintptr_t));
		const char* actionPath = russellTreeOwner == playerObj
			? "/Global/BOSS_Russell" : modelInfo ? *reinterpret_cast<const char**>(modelInfo + 0x64) : nullptr;
		const bool femaleTeacher = actionPath && std::strcmp(actionPath, "/Global/TE_Female_A") == 0;
		if (actionPath && (std::strcmp(actionPath, "/Global/Authority") == 0 || femaleTeacher) && !authorityAnimations[0].owner)
			TrainerLog::Write("Authority animation dependencies: female-teacher=%u loaded=%u.",
				femaleTeacher, LoadAuthorityAnimations(femaleTeacher) ? 1u : 0u);
		if (actionPath && (std::strcmp(actionPath, "/Global/G_Striker_A") == 0 ||
			std::strcmp(actionPath, "/Global/G_Johnny") == 0) && !greaserStrikerAnimations[0].owner)
			TrainerLog::Write("Greaser striker animation dependencies: loaded=%u.",
				LoadGreaserStrikerAnimations() ? 1u : 0u);
		if (actionPath && std::strcmp(actionPath, "/Global/DO_Striker_A") == 0 && !townieStrikerAnimations[0].owner)
			TrainerLog::Write("Townie striker animation dependencies: loaded=%u.",
				LoadTownieStrikerAnimations() ? 1u : 0u);
		hooks::ConfigureNativePedControls(model, actionPath);
		using HasSpeechEventFn = uint8_t(__thiscall*)(uintptr_t, uint32_t, uint32_t);
		const auto hasSpeech = reinterpret_cast<HasSpeechEventFn>(modulebase + 0x19F3E0);
		// Animals and other models without human social speech keep their own tree.
		if (hasSpeech(modulebase + 0x8F4E10, 0x91, model) || // GREET
			hasSpeech(modulebase + 0x8F4E10, 0x1B9, model))   // TAUNT
		{
			if (actionPath)
			{
				hooks::playerSocialActionsNode.store(Get_Ped_Act_Obj(
					reinterpret_cast<uintptr_t>("/Global/Player/Social_Actions"), 0), std::memory_order_release);
				hooks::nativeSocialRootNode.store(Get_Ped_Act_Obj(
					reinterpret_cast<uintptr_t>(actionPath), 0), std::memory_order_release);
			}
		}
		hooks::nativeSpeechModel.store(
			model, std::memory_order_release);
	}
	nativeControlPlayer = playerObj;
	nativePlayerAINode = Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>("/Global/PlayerAI"), 0);
	const uintptr_t actions = *reinterpret_cast<uintptr_t*>(playerObj + 0x2E0);
	nativeActionRootNode = actions ? *reinterpret_cast<uintptr_t*>(actions + 0x4B0) : 0;
}

static void ConfigureRetainedModelControls(uintptr_t player, uint16_t model)
{
	// Explicit overrides prevent model-based controller rebuilding from replacing
	// Jimmy's action tree with this appearance model's NPC tree after a bust/load.
	Set_Ped_Action_Tree(player, "/Global/Player", "Act/Player.act");
	Set_Ped_AI_Tree(player, "/Global/PlayerAI", "Act/PlayerAI.act");
	retainedControlPlayer = player;
	const uintptr_t actions = *reinterpret_cast<uintptr_t*>(player + 0x2E0);
	retainedActionRootNode = actions ? *reinterpret_cast<uintptr_t*>(actions + 0x4B0) : 0;
	retainedPlayerAINode = actions ? *reinterpret_cast<uintptr_t*>(actions + 0x4B4) : 0;
	if (model == 136)
		ratRetainedDefaultNode.store(Get_Ped_Act_Obj(reinterpret_cast<uintptr_t>(
			"/Global/Player/Default_KEY"), 0), std::memory_order_release);
}

static void RefreshRetainedModelSkeleton(uintptr_t player, uint16_t model)
{
	// Rat has no human hand/leg bindings; preserve its separate locomotion path.
	if (model != 136 && *reinterpret_cast<uintptr_t*>(player + 0x114) &&
		*reinterpret_cast<uintptr_t*>(player + 0x18))
		RefreshSkeletonLimbBindings(player);
}

void MaintainSwappedModelControls()
{
	const uint16_t retainedModel = hooks::jimmySpeechAppearanceModel.load(std::memory_order_acquire);
	if (retainedModel && !dllUnloading.load(std::memory_order_acquire) &&
		*reinterpret_cast<uint8_t*>(modulebase + 0x81AF00) == 0)
	{
		const uintptr_t player = Get_Player_Object();
		const uintptr_t actions = player ? *reinterpret_cast<uintptr_t*>(player + 0x2E0) : 0;
		if (actions && *reinterpret_cast<uint16_t*>(player + 0x10E) == retainedModel)
		{
			// Active mission/cutscene overrides must finish before repairing fallback trees.
			const bool actionFallback = *reinterpret_cast<char*>(actions + 0x4C0) == '\0' &&
				*reinterpret_cast<char*>(actions + 0x500) == '\0';
			const bool aiFallback = *reinterpret_cast<char*>(actions + 0x540) == '\0' &&
				*reinterpret_cast<char*>(actions + 0x580) == '\0';
			const bool actionReset = actionFallback && retainedActionRootNode &&
				*reinterpret_cast<uintptr_t*>(actions + 0x4B0) != retainedActionRootNode;
			const bool aiReset = aiFallback && retainedPlayerAINode &&
				*reinterpret_cast<uintptr_t*>(actions + 0x4B4) != retainedPlayerAINode;
			const bool replacedPlayer = player != retainedControlPlayer;
			if ((replacedPlayer || actionReset || aiReset) &&
				(actionFallback || std::strcmp(reinterpret_cast<const char*>(actions + 0x4C0), "/Global/Player") == 0) &&
				(aiFallback || std::strcmp(reinterpret_cast<const char*>(actions + 0x540), "/Global/PlayerAI") == 0))
			{
				TrainerLog::Write("Retained model recovery: model=%u; restoring input=%u action=%u player=%u.",
					retainedModel, aiReset, actionReset, replacedPlayer);
				RefreshRetainedModelSkeleton(player, retainedModel);
				ConfigureRetainedModelControls(player, retainedModel);
			}
		}
	}
	const uint16_t model = hooks::nativeSpeechModel.load(std::memory_order_acquire);
	if (dllUnloading.load(std::memory_order_acquire) || !model ||
		*reinterpret_cast<uint8_t*>(modulebase + 0x81AF00) != 0)
		return;
	const uintptr_t player = Get_Player_Object();
	if (!player || *reinterpret_cast<uint16_t*>(player + 0x10E) != model)
		return;
	const uintptr_t actions = *reinterpret_cast<uintptr_t*>(player + 0x2E0);
	if (!actions)
		return;
	// Native tree cleanup clears the override strings and installs /Global/AI.
	// Leave active scripted overrides alone; restore only the default fallback.
	const bool aiReset = nativePlayerAINode &&
		*reinterpret_cast<uintptr_t*>(actions + 0x4B4) != nativePlayerAINode &&
		*reinterpret_cast<char*>(actions + 0x540) == '\0' &&
		*reinterpret_cast<char*>(actions + 0x580) == '\0';
	const bool actionReset = nativeActionRootNode &&
		*reinterpret_cast<uintptr_t*>(actions + 0x4B0) != nativeActionRootNode &&
		*reinterpret_cast<char*>(actions + 0x4C0) == '\0' &&
		*reinterpret_cast<char*>(actions + 0x500) == '\0';
	if (player == nativeControlPlayer && !aiReset && !actionReset)
		return;
	TrainerLog::Write("Native model recovery: model=%u; restoring input=%u action=%u.",
		model, aiReset ? 1u : 0u, actionReset ? 1u : 0u);
	// EndScene runs this outside tree evaluation, after the recovery state ends.
	// Re-resolve nodes because loading can release and reload action-tree files.
	ClearSwappedModelControls(player, true);
	ConfigureSwappedModelControls(player, static_cast<PEDS>(model));
}

void Swap_Model(PEDS ped, bool keepJimmyTraits)
{
	uintptr_t playerObj = Get_Player_Object();
	if (!playerObj)
		return;
	// Release attachments while the old, compatible skeleton is still present.
	if (ped == static_cast<PEDS>(136))
		ClearPlayerHeldWeapon(playerObj);
	ClearSwappedModelControls(playerObj);

	if (keepJimmyTraits && ped != PEDS::PLAYER)
	{
		// Reset any traits inherited from an earlier full swap, including the
		// player's action and speech state, before changing only the appearance.
		Full_Model_Changer(playerObj, PEDS::PLAYER, 1);
		uintptr_t streamingInfo = Get_Model_Streaming_Info(ped);
		if (streamingInfo && *(char*)(streamingInfo + 0x4) != 1)
		{
			Request_Model(ped, 0x14);
			Load_All_Requested_Models(false);
		}
		Model_Changer(playerObj, ped, 1);
	}
	else
	{
		Full_Model_Changer(playerObj, ped, 1);
	}
	KeepRatPlayerUnarmed(playerObj);

	if (keepJimmyTraits)
	{
		if (ped != PEDS::PLAYER)
			RefreshRetainedModelSkeleton(playerObj, static_cast<uint16_t>(ped));
		ConfigureRetainedModelControls(playerObj, static_cast<uint16_t>(ped));
	}
	else
		ConfigureSwappedModelControls(playerObj, ped);

	// Jimmy is assembled from modular clothing parts. Full_Model_Changer restores
	// model 0 before those parts are ready to be composed, so calling the low-level
	// compositor here is unsafe. Request the same deferred two-tick refresh that
	// Bully uses after regaining focus (FUN_00405db0 -> DAT_00bcbc44 = 2).
	if (ped == PEDS::PLAYER)
	{
		hooks::QueueJimmyClothingRecompose(playerObj);
		*(int*)(modulebase + 0x7CBC44) = 2;
	}

	if (keepJimmyTraits && ped != PEDS::PLAYER)
	{
		hooks::jimmySpeechAppearanceModel.store(
			*reinterpret_cast<uint16_t*>(playerObj + 0x10E), std::memory_order_release);
		hooks::useSwappedModelSpeech.store(true, std::memory_order_release);
	}

}


namespace
{
	struct NativePedControls
	{
		struct Candidate { uintptr_t node; unsigned key; unsigned secondaryKey = 0; };
		struct PairedLayout { uintptr_t gate; Candidate jump{}, jumpModifier{}, grabModifier{}; };
		uint16_t model = 0;
		bool specialOnly = false;
		bool authority = false;
		bool femaleTeacher = false;
		uintptr_t authorityCounter = 0, authorityIdles = 0, prefectIdle = 0;
		uintptr_t root = 0, offense = 0, sharedGrapples = 0, sharedAttempt = 0;
		uintptr_t sharedOpportunities = 0, sharedSuccess = 0, adultRestraint = 0;
		uintptr_t allGrapples = 0, runningGate = 0, unarmedGate = 0, sharedRunning = 0;
		uintptr_t groundGate = 0, groundRange = 0;
		uintptr_t runningAttackBank = 0;
		Candidate heldRunning{};
		uintptr_t authorityRunningGrab = 0;
		Candidate pairedJump{}, pairedJumpModifier{}, pairedGrabModifier{};
		std::vector<PairedLayout> pairedVariants;
		std::vector<uintptr_t> standingGivers;
		std::vector<uintptr_t> authorityRestraintGivers;
		std::vector<Candidate> running, targetedRunning, ground, extraHeavy, alternateHeavy;
		std::vector<uintptr_t> light, heavy, strikes, grappleBanks, normalGrabs, specialGrabs, alternateGrabs, unkeyedGrabs;
	};
	std::atomic<std::shared_ptr<const NativePedControls>> nativePedControls;
	std::atomic<uint32_t> nativeControlGeneration{ 0 };
	std::atomic<uint16_t> nativeRestraintModel{ 0 };
	std::atomic<uintptr_t> pendingJimmyClothingPlayer{ 0 };
	enum class NativeStrike : uint8_t { None, Waiting, Light, Heavy };
	std::atomic<NativeStrike> nativePendingStrike{ NativeStrike::None };
	struct NativeRunningRequest
	{
		uintptr_t ped, actions, node;
		uint32_t generation;
		ULONGLONG until;
		unsigned key = 2;
		bool unlock = false;
	};
	std::atomic<std::shared_ptr<const NativeRunningRequest>> nativeRunningRequest;
	thread_local bool selectingNativeMove = false;

	bool ContainsNativeNode(const std::vector<uintptr_t>& nodes, uintptr_t node) noexcept
	{
		return std::find(nodes.begin(), nodes.end(), node) != nodes.end();
	}

	bool InNativeBranch(uintptr_t node, uintptr_t branch) noexcept
	{
		if (!branch)
			return false;
		// ActionTreeNode_GetParent (Bully.exe+1F4E40) reads this parent field.
		for (size_t depth = 0; node && depth < 128; ++depth)
		{
			if (node == branch)
				return true;
			node = *reinterpret_cast<uintptr_t*>(node + 4);
		}
		return false;
	}

	bool InNativeGrapple(uintptr_t node, const NativePedControls& controls) noexcept
	{
		if (InNativeBranch(node, controls.heldRunning.node) ||
			InNativeBranch(node, controls.allGrapples) || InNativeBranch(node, controls.sharedGrapples) ||
			InNativeBranch(node, controls.sharedRunning))
			return true;
		for (const auto& candidates : { &controls.running, &controls.targetedRunning })
			for (const auto& candidate : *candidates)
				if (InNativeBranch(node, candidate.node))
					return true;
		for (uintptr_t bank : controls.grappleBanks)
			if (InNativeBranch(node, bank))
				return true;
		return false;
	}

	uintptr_t NativePlayerActions(const NativePedControls& controls, uintptr_t context) noexcept
	{
		if (dllUnloading.load(std::memory_order_acquire) || !context)
			return 0;
		const uintptr_t ped = *reinterpret_cast<uintptr_t*>(context + 8);
		if (!ped || ped != *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) ||
			*reinterpret_cast<uint16_t*>(ped + 0x10E) != controls.model)
			return 0;
		return *reinterpret_cast<uintptr_t*>(ped + 0x2E0);
	}

	NativeStrike ReadNativeStrike(uintptr_t actions) noexcept
	{
		auto& flags = *reinterpret_cast<uint8_t*>(actions + 0x38);
		NativeStrike intent = nativePendingStrike.load(std::memory_order_acquire);
		if (flags & 1)
		{
			intent = NativeStrike::Waiting;
			flags &= ~uint8_t{ 1 };
		}
		if (intent == NativeStrike::Waiting)
		{
			if (!(flags & 2))
				intent = NativeStrike::Light;
			else if (*reinterpret_cast<float*>(actions + 0x3C) >= 0.20f)
				intent = NativeStrike::Heavy;
		}
		nativePendingStrike.store(intent, std::memory_order_release);
		return intent;
	}

	class ScopedNativeRequests final
	{
	public:
		ScopedNativeRequests(uintptr_t actions, uint8_t light, uint8_t heavy, uint8_t grab) noexcept
			: requests(reinterpret_cast<uint8_t*>(actions + 0x2C))
		{
			std::memcpy(saved, requests, sizeof(saved));
			std::memset(requests, 0, sizeof(saved));
			const uint8_t flags[] = { light, heavy, grab };
			for (size_t i = 0; i < 3; ++i)
				requests[i * 0xC] = flags[i];
		}
		~ScopedNativeRequests() noexcept { std::memcpy(requests, saved, sizeof(saved)); }
	private:
		uint8_t* requests;
		uint8_t saved[0x24];
	};

	class ScopedNativeSelection final
	{
	public:
		ScopedNativeSelection() noexcept : previous(selectingNativeMove) { selectingNativeMove = true; }
		~ScopedNativeSelection() noexcept { selectingNativeMove = previous; }
	private:
		bool previous;
	};

	uintptr_t EvaluateNativeNode(uintptr_t node, uintptr_t context) noexcept
	{
		if (!node)
			return 0;
		using EvaluateFn = uintptr_t(__thiscall*)(uintptr_t, uintptr_t);
		const uintptr_t table = *reinterpret_cast<uintptr_t*>(node);
		return reinterpret_cast<EvaluateFn>(*reinterpret_cast<uintptr_t*>(table + 0x4C))(node, context);
	}

	uintptr_t EvaluateNativeCandidates(const std::vector<uintptr_t>& nodes, uintptr_t context) noexcept
	{
		for (uintptr_t node : nodes)
			if (const uintptr_t move = EvaluateNativeNode(node, context))
				return move;
		return 0;
	}

	// The native branch evaluator obtains this same list through vtable +0x50
	// before calling ActionTree_EvaluateConditions (Bully.exe+1FBB10).
	bool NativeConditionsPass(uintptr_t node, uintptr_t context) noexcept
	{
		if (!node)
			return false;
		using GetConditionsFn = uintptr_t(__thiscall*)(uintptr_t);
		using ConditionsFn = uint8_t(__thiscall*)(uintptr_t, uintptr_t);
		const uintptr_t table = *reinterpret_cast<uintptr_t*>(node);
		const uintptr_t conditions = reinterpret_cast<GetConditionsFn>(
			*reinterpret_cast<uintptr_t*>(table + 0x50))(node);
		auto& conditionNode = *reinterpret_cast<uintptr_t*>(context + 0x34);
		const uintptr_t previous = conditionNode;
		conditionNode = node;
		const bool pass = reinterpret_cast<ConditionsFn>(modulebase + 0x1FBB10)(conditions, context) != 0;
		conditionNode = previous;
		return pass;
	}

	class ScopedNativeGesture final
	{
	public:
		ScopedNativeGesture(uintptr_t actions, unsigned key, bool unlock = false, unsigned secondaryKey = 0) noexcept
			: records(reinterpret_cast<uint8_t*>(actions + 0x2C))
		{
			std::memcpy(saved, records, sizeof(saved));
			// Clear both duration histories; release alternatives can otherwise
			// accept a different request despite its down flags being cleared.
			std::memset(records, 0, 4 * 0xC);
			if (key >= 1 && key <= 4)
				records[(key - 1) * 0xC] = 3;
			if (secondaryKey >= 1 && secondaryKey <= 4)
				records[(secondaryKey - 1) * 0xC] = 3;
			if (unlock)
				std::memset(records + 4 * 0xC, 0, 0xC);
		}
		~ScopedNativeGesture() noexcept { std::memcpy(records, saved, sizeof(saved)); }
	private:
		uint8_t* records;
		uint8_t saved[5 * 0xC];
	};

	uintptr_t EvaluateNativeGesture(const NativePedControls::Candidate& candidate,
		uintptr_t actions, uintptr_t context, bool unlock = false) noexcept
	{
		ScopedNativeSelection selection;
		ScopedNativeGesture gesture(actions, candidate.key, unlock, candidate.secondaryKey);
		return EvaluateNativeNode(candidate.node, context);
	}

	uintptr_t EvaluateNativeGestures(const std::vector<NativePedControls::Candidate>& candidates,
		uintptr_t actions, uintptr_t context, bool unlock = false) noexcept
	{
		for (const auto& candidate : candidates)
			if (const uintptr_t move = EvaluateNativeGesture(candidate, actions, context, unlock))
				return move;
		return 0;
	}

	bool TryNativePedSpecial(uintptr_t node, uintptr_t context, uintptr_t& move) noexcept
	{
		if (selectingNativeMove)
			return false;
		const auto controls = nativePedControls.load(std::memory_order_acquire);
		if (!controls)
			return false;
		const uintptr_t actions = NativePlayerActions(*controls, context);
		if (!actions || context != actions + 0x300)
			return false;
		struct GestureInput
		{
			uintptr_t owner = 0;
			uint32_t generation = 0;
			bool strike = false, jump = false, grab = false;
			NativePedControls::Candidate pending{};
			unsigned pendingRequest = 0;
			ULONGLONG pendingUntil = 0, runningUntil = 0;
			bool pairedRejected = false, runningRejected = false;
			bool johnnyWaiting = false;
			ULONGLONG johnnySince = 0;
			unsigned runningKey = 2;
		};
		static thread_local GestureInput input;
		const uint32_t generation = nativeControlGeneration.load(std::memory_order_acquire);
		if (input.owner != actions || input.generation != generation)
			input = { actions, generation };
		const bool strike = (*reinterpret_cast<uint8_t*>(actions + 0x38) & 3) != 0;
		const bool jump = (*reinterpret_cast<uint8_t*>(actions + 0x50) & 3) != 0;
		const bool grab = (*reinterpret_cast<uint8_t*>(actions + 0x44) & 3) != 0;
		const bool strikePress = strike && !input.strike;
		const bool jumpPress = jump && !input.jump;
		const bool grabPress = grab && !input.grab;
		input.strike = strike;
		input.jump = jump;
		input.grab = grab;
		const bool modifier = (*reinterpret_cast<uint8_t*>(actions + 0x2C) & 3) != 0;
		const uintptr_t current = *reinterpret_cast<uintptr_t*>(actions + 0x268);
		const ULONGLONG now = GetTickCount64();
		const bool standingPair = std::any_of(controls->standingGivers.begin(), controls->standingGivers.end(),
			[current](uintptr_t giver) { return InNativeBranch(current, giver); });
		if (!standingPair)
			input.pending = {};
		else
		{
			input.runningUntil = 0;
			input.johnnyWaiting = false;
			auto primary = controls->pairedJump;
			auto alternate = controls->pairedJumpModifier;
			auto grabSpecial = controls->pairedGrabModifier;
			if (jumpPress || (grabPress && modifier))
			{
				ScopedNativeSelection selection;
				for (const auto& variant : controls->pairedVariants)
					if (NativeConditionsPass(variant.gate, context))
					{
						primary = variant.jump;
						alternate = variant.jumpModifier;
						grabSpecial = variant.grabModifier;
						break;
					}
			}
			if (jumpPress)
			{
				input.pending = modifier && alternate.node ? alternate : primary;
				input.pendingRequest = 4;
				input.pendingUntil = now + 600;
				input.pairedRejected = false;
			}
			else if (grabPress && modifier)
			{
				input.pending = grabSpecial;
				input.pendingRequest = 3;
				input.pendingUntil = now + 600;
				input.pairedRejected = false;
			}
			if (input.pending.node && now > input.pendingUntil)
				input.pending = {};
			if (input.pending.node)
				// Retain the press ourselves; Jimmy's takedown must not consume it
				// while the next native grapple opportunity is still pending.
				*reinterpret_cast<uint8_t*>(actions + 0x2C + (input.pendingRequest - 1) * 0xC) &= ~uint8_t{ 1 };
			// Dispatch only at the game's paired opportunity, after collision has
			// established the victim. Mount/pin tasks never enter this route.
			if (node == controls->sharedOpportunities && input.pending.node)
			{
				const auto candidate = input.pending;
				move = EvaluateNativeGesture(candidate, actions, context);
				if (move)
				{
					input.pending = {};
					*reinterpret_cast<uint8_t*>(actions + 0x2C + (input.pendingRequest - 1) * 0xC) &= ~uint8_t{ 1 };
					TrainerLog::Write("Native paired special: model=%u move=%p.", controls->model, reinterpret_cast<void*>(move));
					return true;
				}
				// A temporarily rejected opportunity can be retried within the
				// short buffer even after jump/grab has already been released.
				if (!input.pairedRejected)
				{
					TrainerLog::Write("Native paired special: selection rejected; buffered retry; model=%u.", controls->model);
					input.pairedRejected = true;
				}
				return true;
			}
			return false;
		}
		// A held press must not restart a charge or interrupt a paired task.
		if (InNativeGrapple(current, *controls))
		{
			input.runningUntil = 0;
			input.johnnyWaiting = false;
			move = 0;
			return node == controls->offense;
		}
		// Johnny's tap and held running attacks share one strike press. Wait
		// for release or the existing 0.20s charge threshold, so a hold cannot
		// start the generic running punch before his special dash.
		if (controls->heldRunning.node)
		{
			if (strikePress && modifier && !InNativeBranch(current, controls->offense))
			{
				ScopedNativeSelection selection;
				if (NativeConditionsPass(controls->runningGate, context) && NativeConditionsPass(controls->unarmedGate, context))
				{
					input.johnnyWaiting = true;
					input.johnnySince = now;
					input.runningUntil = 0;
				}
			}
			if (input.johnnyWaiting)
			{
				nativePendingStrike.store(NativeStrike::None, std::memory_order_release);
				*reinterpret_cast<uint8_t*>(actions + 0x38) &= ~uint8_t{ 1 };
				ScopedNativeSelection selection;
				if (!modifier || InNativeBranch(current, controls->offense) ||
					!NativeConditionsPass(controls->runningGate, context) || !NativeConditionsPass(controls->unarmedGate, context))
				{
					input.johnnyWaiting = false;
					return false;
				}
				const bool charged = now - input.johnnySince >= 200;
				if (strike && !charged)
				{
					move = 0;
					return InNativeBranch(node, controls->offense) || InNativeBranch(node, controls->sharedRunning);
				}
				input.johnnyWaiting = false;
				const auto candidate = charged ? controls->heldRunning : NativePedControls::Candidate{ controls->runningAttackBank, 2 };
				const uintptr_t selected = EvaluateNativeGesture(candidate, actions, context, charged);
				if (selected)
				{
					nativeRunningRequest.store(std::make_shared<NativeRunningRequest>(NativeRunningRequest{
						*reinterpret_cast<uintptr_t*>(context + 8), actions, selected, generation, now + 400, candidate.key, charged }), std::memory_order_release);
					TrainerLog::Write("Johnny running request: model=%u held=%u node=%p.", controls->model, charged,
						reinterpret_cast<void*>(selected));
				}
				move = 0;
				return InNativeBranch(node, controls->offense) || InNativeBranch(node, controls->sharedRunning);
			}
		}
		if (strikePress && modifier)
		{
			input.runningUntil = now + 400;
			input.runningRejected = false;
			input.runningKey = 2;
		}
		if (grabPress && modifier && controls->authorityRunningGrab)
		{
			input.runningUntil = now + 400;
			input.runningRejected = false;
			input.runningKey = 3;
		}
		const bool runningHeld = input.runningKey == 3 ? grab : strike;
		if (!runningHeld || !modifier || now > input.runningUntil || InNativeBranch(current, controls->offense))
			input.runningUntil = 0;
		if (!input.runningUntil || (!controls->sharedRunning &&
			controls->running.empty() && controls->targetedRunning.empty()))
			return false;
		{
			ScopedNativeSelection selection;
			const bool movement = NativeConditionsPass(controls->runningGate, context);
			const bool unarmed = NativeConditionsPass(controls->unarmedGate, context);
			if (!movement || !unarmed)
			{
				if (!input.runningRejected)
				{
					TrainerLog::Write("Native running strike: conditions rejected; model=%u movement=%u unarmed=%u.", controls->model, movement, unarmed);
					input.runningRejected = true;
				}
				return false;
			}
		}
		// Explicit player inputs keep the native strike and takedown separate.
		if (input.runningKey == 3)
			move = EvaluateNativeGesture({ controls->authorityRunningGrab, 3 }, actions, context);
		else
			move = EvaluateNativeGestures(controls->running, actions, context, controls->specialOnly);
		if (!move && !controls->targetedRunning.empty())
		{
			using GetTargetFn = uintptr_t(__thiscall*)(uintptr_t);
			const uintptr_t ped = *reinterpret_cast<uintptr_t*>(context + 8);
			const uintptr_t target = reinterpret_cast<GetTargetFn>(modulebase + 0x97100)(ped);
			if (target && target != ped && (*reinterpret_cast<uint8_t*>(target + 0x108) & 7) == 3)
				move = EvaluateNativeGestures(controls->targetedRunning, actions, context);
		}
		if (!move && controls->sharedRunning && !controls->runningAttackBank)
		{
			ScopedNativeSelection selection;
			move = EvaluateNativeNode(controls->sharedRunning, context);
		}
		if (!move)
		{
			if (!input.runningRejected)
			{
				TrainerLog::Write("Native running strike: selection rejected; model=%u.", controls->model);
				input.runningRejected = true;
			}
			return false;
		}
		input.runningUntil = 0;
		*reinterpret_cast<uint8_t*>(actions + (input.runningKey == 3 ? 0x44 : 0x38)) &= ~uint8_t{ 1 };
		nativePendingStrike.store(NativeStrike::None, std::memory_order_release);
		hooks::russellPendingStrike.store(0, std::memory_order_release);
		TrainerLog::Write("Native running strike: model=%u move=%p.", controls->model, reinterpret_cast<void*>(move));
		if (controls->runningAttackBank || controls->specialOnly)
		{
			// A result from a nested locomotion/opportunity evaluation need not
			// become the primary controller's next action. Submit it separately
			// through the native ped request helper on the game's frame thread.
			// Russell needs this handoff too, but retains his own selected boss
			// charge rather than entering the shared Striker attack chooser.
			nativeRunningRequest.store(std::make_shared<NativeRunningRequest>(NativeRunningRequest{
				*reinterpret_cast<uintptr_t*>(context + 8), actions, move, generation, now + 400, input.runningKey }), std::memory_order_release);
			TrainerLog::Write("Native running request queued: model=%u node=%p.", controls->model,
				reinterpret_cast<void*>(move));
			move = 0;
			return false; // The ongoing locomotion evaluation keeps its own result.
		}
		return true;
	}

	void ProcessNativeRunningRequest() noexcept
	{
		const auto request = nativeRunningRequest.exchange({}, std::memory_order_acq_rel);
		if (!request)
			return;
		const auto controls = nativePedControls.load(std::memory_order_acquire);
		if (!controls || (!controls->runningAttackBank && !controls->specialOnly) || dllUnloading.load(std::memory_order_acquire) ||
			request->generation != nativeControlGeneration.load(std::memory_order_acquire) ||
			GetTickCount64() > request->until || *reinterpret_cast<uint8_t*>(modulebase + 0x81AF00) ||
			NativePlayerActions(*controls, request->actions + 0x300) != request->actions ||
			*reinterpret_cast<uintptr_t*>(request->actions + 0x308) != request->ped)
			return;
		const uintptr_t current = *reinterpret_cast<uintptr_t*>(request->actions + 0x268);
		if (!(*reinterpret_cast<uint8_t*>(request->actions + 0x2C) & 3) ||
			InNativeGrapple(current, *controls) || InNativeBranch(current, controls->offense))
			return;
		ScopedNativeSelection selection;
		if (!NativeConditionsPass(controls->unarmedGate, request->actions + 0x300))
			return;
		if (!NativeConditionsPass(controls->runningGate, request->actions + 0x300))
		{
			std::shared_ptr<const NativeRunningRequest> empty;
			nativeRunningRequest.compare_exchange_strong(empty, request, std::memory_order_release);
			return;
		}
		// CPed_PlayEvaluatedActionNode delegates to the action component helper,
		// which evaluates with the primary context and uses ActionController_Play
		// to handle immediate or busy/deferred playback and native track lifetime.
		// The helper re-evaluates the leaf, so retain the buffered strike gesture
		// across that evaluation even if the physical strike key was released.
		ScopedNativeGesture gesture(request->actions, controls->specialOnly ? 3 : request->key, controls->specialOnly || request->unlock);
		using PlayActionFn = void(__thiscall*)(uintptr_t, uintptr_t);
		reinterpret_cast<PlayActionFn>(modulebase + 0x74100)(request->ped, request->node);
		TrainerLog::Write("Native running request submitted: model=%u node=%p current=%p queued=%p.",
			controls->model, reinterpret_cast<void*>(request->node),
			reinterpret_cast<void*>(*reinterpret_cast<uintptr_t*>(request->actions + 0x268)),
			reinterpret_cast<void*>(*reinterpret_cast<uintptr_t*>(request->actions + 0x26C)));
	}

	bool TryNativePedCombat(uintptr_t node, uintptr_t context, uintptr_t& move) noexcept
	{
		if (selectingNativeMove)
			return false;
		const auto controls = nativePedControls.load(std::memory_order_acquire);
		if (!controls || controls->specialOnly)
			return false;
		const uintptr_t actions = NativePlayerActions(*controls, context);
		if (!actions || context != actions + 0x300)
			return false;
		// This opportunity is evaluated only after the native collision has
		// established the paired target. Never start the restraint's Give/RCV
		// animations directly from an unpaired grab input.
		if (node == controls->sharedOpportunities && controls->adultRestraint &&
			nativeRestraintModel.load(std::memory_order_acquire) == controls->model &&
			InNativeBranch(*reinterpret_cast<uintptr_t*>(actions + 0x268), controls->sharedSuccess))
		{
			ScopedNativeSelection selection;
			move = EvaluateNativeNode(controls->adultRestraint, context);
			if (move)
			{
				nativeRestraintModel.store(0, std::memory_order_release);
				TrainerLog::Write("Native grapple: model=%u selected paired adult restraint node=%p.",
					controls->model, reinterpret_cast<void*>(move));
				return true;
			}
			return false;
		}
		const bool root = node == controls->root;
		const bool offense = controls->offense && node == controls->offense;
		const bool strikeBank = ContainsNativeNode(controls->light, node) || ContainsNativeNode(controls->heavy, node);
		if (!actions || (!root && !offense && !strikeBank))
			return false;
		move = 0;
		if (InNativeGrapple(*reinterpret_cast<uintptr_t*>(actions + 0x268), *controls))
			return offense; // Paired tasks keep their native grapple and strike routing.
		const uint8_t grab = *reinterpret_cast<uint8_t*>(actions + 0x44);
		if ((root || offense) && (grab & 1))
		{
			nativeRestraintModel.store(0, std::memory_order_release);
			nativePendingStrike.store(NativeStrike::None, std::memory_order_release);
			using GetTargetFn = uintptr_t(__thiscall*)(uintptr_t);
			const uintptr_t ped = *reinterpret_cast<uintptr_t*>(context + 8);
			const uintptr_t target = reinterpret_cast<GetTargetFn>(modulebase + 0x97100)(ped);
			if (!target || target == ped || (*reinterpret_cast<uint8_t*>(target + 0x108) & 7) != 3 ||
				!(*reinterpret_cast<uint8_t*>(actions + 0x5C) & 3))
				return true;
			const bool modifier = (*reinterpret_cast<uint8_t*>(actions + 0x2C) & 3) != 0;
			const bool normal = (controls->authority ? !modifier : modifier) && !controls->normalGrabs.empty();
			{
				ScopedNativeSelection selection;
				if (modifier && !controls->alternateGrabs.empty())
				{
					// J_Striker_A's tackle tests NPC request 2, rather than 3.
					ScopedNativeRequests requests(actions, 0, 3, 0);
					move = EvaluateNativeCandidates(controls->alternateGrabs, context);
				}
				ScopedNativeRequests requests(actions, normal ? 3 : 0, 0, normal ? 0 : 3);
				if (!move)
					move = EvaluateNativeCandidates(normal ? controls->normalGrabs : controls->specialGrabs, context);
				if (!move)
					move = EvaluateNativeCandidates(controls->unkeyedGrabs, context);
				if (!move)
					move = EvaluateNativeNode(controls->sharedAttempt, context);
			}
			if (move)
			{
				if ((controls->femaleTeacher || (controls->authority ? !modifier : modifier)) && controls->adultRestraint)
					nativeRestraintModel.store(controls->model, std::memory_order_release);
				*reinterpret_cast<uint8_t*>(actions + 0x44) &= ~uint8_t{ 1 };
				TrainerLog::Write("Native grapple: model=%u modifier=%u opener=%p.",
					controls->model, modifier, reinterpret_cast<void*>(move));
			}
			return true;
		}
		const NativeStrike intent = ReadNativeStrike(actions);
		if (intent != NativeStrike::Light && intent != NativeStrike::Heavy)
			return offense || strikeBank;
		const bool heavy = intent == NativeStrike::Heavy ?
			(!controls->heavy.empty() || !controls->extraHeavy.empty() || !controls->alternateHeavy.empty()) : controls->light.empty();
		if (controls->authority && controls->authorityCounter)
		{
			// This leaf's sole condition is the NPC's random counter opportunity.
			// An explicit player strike selects its full native tracks directly.
			move = controls->authorityCounter;
			nativePendingStrike.store(NativeStrike::None, std::memory_order_release);
			return true;
		}
		{
			ScopedNativeSelection selection;
			if (!controls->ground.empty() && NativeConditionsPass(controls->groundGate, context) &&
				NativeConditionsPass(controls->groundRange, context))
				move = EvaluateNativeGestures(controls->ground, actions, context);
		}
		if (!move && intent == NativeStrike::Heavy)
		{
			if ((*reinterpret_cast<uint8_t*>(actions + 0x2C) & 3) != 0)
				move = EvaluateNativeGestures(controls->alternateHeavy, actions, context);
			if (!move)
				move = EvaluateNativeGestures(controls->extraHeavy, actions, context);
		}
		{
			ScopedNativeRequests requests(actions, heavy ? 0 : 3, heavy ? 3 : 0, 0);
			ScopedNativeSelection selection;
			if (!move)
				move = EvaluateNativeCandidates(heavy ? controls->heavy : controls->light, context);
		}
		nativePendingStrike.store(NativeStrike::None, std::memory_order_release);
		return true;
	}

	uintptr_t playerKissEntryNodes[3]{};
	uintptr_t playerRomanticGiftEntryNodes[6]{};
	uintptr_t playerSharedGiftEntryNodes[3]{};
	uintptr_t playerFlirtEntryNode = 0;
	uintptr_t playerNormalGreetNode = 0;
	uintptr_t femaleStudentReversalNodes[2]{};
	uintptr_t teacherGrabBreakNode = 0;

	bool NativeFemaleTeacherContext(uintptr_t context) noexcept
	{
		if (!context || dllUnloading.load(std::memory_order_acquire))
			return false;
		const uintptr_t ped = *reinterpret_cast<uintptr_t*>(context + 8);
		if (!ped || ped != *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8))
			return false;
		const uintptr_t actions = *reinterpret_cast<uintptr_t*>(ped + 0x2E0);
		if (!actions || context != actions + 0x300)
			return false;
		const uint16_t model = *reinterpret_cast<uint16_t*>(ped + 0x10E);
		if (!model)
			return false;
		const uintptr_t info = reinterpret_cast<const uintptr_t*>(modulebase + 0x867738)[model];
		const char* path = info ? *reinterpret_cast<const char**>(info + 0x64) : nullptr;
		// Appearance, not combat configuration, covers both checkbox modes.
		return path && std::strcmp(path, "/Global/TE_Female_A") == 0;
	}

	bool NativePlayerIsAuthority(uintptr_t ped) noexcept
	{
		if (!ped || dllUnloading.load(std::memory_order_acquire) ||
			ped != *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8))
			return false;
		const uint16_t model = *reinterpret_cast<uint16_t*>(ped + 0x10E);
		const uintptr_t info = model ? reinterpret_cast<const uintptr_t*>(modulebase + 0x867738)[model] : 0;
		if (!info)
			return false;
		const int type = *reinterpret_cast<const int*>(info + 0x4C);
		return type == 0 || type == 7 || type == 8;
	}

	class ScopedAuthorityPerception final
	{
		int* playerType = nullptr;
		int savedType = 13;
	public:
		explicit ScopedAuthorityPerception(uintptr_t observer) noexcept
		{
			const uintptr_t player = *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8);
			if (!observer || observer == player || !NativePlayerIsAuthority(player))
				return;
			const int observerType = *reinterpret_cast<const int*>(observer + 0x1310);
			if (observerType != 0 && observerType != 7 && observerType != 8)
				return;
			const uint16_t model = *reinterpret_cast<const uint16_t*>(player + 0x10E);
			const uintptr_t info = reinterpret_cast<const uintptr_t*>(modulebase + 0x867738)[model];
			playerType = reinterpret_cast<int*>(player + 0x1310);
			savedType = *playerType;
			*playerType = *reinterpret_cast<const int*>(info + 0x4C);
		}
		~ScopedAuthorityPerception() noexcept { if (playerType) *playerType = savedType; }
	};

	bool NativeAdultIntimacyContext(uintptr_t context) noexcept
	{
		if (!context || dllUnloading.load(std::memory_order_acquire))
			return false;
		const uint16_t model = hooks::nativeSpeechModel.load(std::memory_order_acquire);
		const uintptr_t ped = *reinterpret_cast<uintptr_t*>(context + 8);
		// This is the applied native-controls mode, not the menu checkbox's pending value.
		if (!model || !ped || ped != *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) ||
			*reinterpret_cast<uint16_t*>(ped + 0x10E) != model)
			return false;
		const uintptr_t actions = *reinterpret_cast<uintptr_t*>(ped + 0x2E0);
		if (!actions || context != actions + 0x300)
			return false;
		const uintptr_t info = reinterpret_cast<const uintptr_t*>(modulebase + 0x867738)[model];
		if (!info)
			return false;
		const int type = *reinterpret_cast<const int*>(info + 0x4C);
		if (type == 8) // All teachers, including alternate models.
			return true;
		const char* path = *reinterpret_cast<const char**>(info + 0x64);
		// Civilian/shopkeeper categories also contain dogs: exclude animal trees.
		return (type == 9 || type == 10) && !*reinterpret_cast<const uint8_t*>(info + 0x50) &&
			path && std::strncmp(path, "/Global/AN_", 11) != 0;
	}

	bool HideNativeAdultRomanticHud() noexcept
	{
		const uintptr_t player = *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8);
		const uintptr_t actions = player ? *reinterpret_cast<uintptr_t*>(player + 0x2E0) : 0;
		return actions && NativeAdultIntimacyContext(actions + 0x300);
	}

	bool BlockNonNativeAdultIntimacy(uintptr_t node, uintptr_t context) noexcept
	{
		// Block only entry, never interrupt an already active pair or consume gifts.
		if (!node || !NativeAdultIntimacyContext(context))
			return false;
		if (node == playerFlirtEntryNode ||
			std::find(std::begin(playerKissEntryNodes), std::end(playerKissEntryNodes), node) != std::end(playerKissEntryNodes) ||
			std::find(std::begin(playerRomanticGiftEntryNodes), std::end(playerRomanticGiftEntryNodes), node) != std::end(playerRomanticGiftEntryNodes))
			return true;
		if (std::find(std::begin(playerSharedGiftEntryNodes), std::end(playerSharedGiftEntryNodes), node) == std::end(playerSharedGiftEntryNodes))
			return false;
		// SharedGive also handles non-romantic gifts. Restrict it only for girl targets;
		// money/bribe branches and other social interactions retain their normal routing.
		using GetTargetFn = uintptr_t(__thiscall*)(uintptr_t);
		const uintptr_t target = reinterpret_cast<GetTargetFn>(modulebase + 0x97100)(
			*reinterpret_cast<uintptr_t*>(context + 8));
		if (!target || (*reinterpret_cast<const uint8_t*>(target + 0x108) & 7) != 3)
			return false;
		const uint16_t targetModel = *reinterpret_cast<const uint16_t*>(target + 0x10E);
		const uintptr_t targetInfo = reinterpret_cast<const uintptr_t*>(modulebase + 0x867738)[targetModel];
		return targetInfo && *reinterpret_cast<const uint8_t*>(targetInfo + 0x50) != 0;
	}

	bool TryNativeTeacherGrabDefense(uintptr_t node, uintptr_t context, uintptr_t& move) noexcept
	{
		if (!node || !teacherGrabBreakNode ||
			std::find(std::begin(femaleStudentReversalNodes), std::end(femaleStudentReversalNodes), node) == std::end(femaleStudentReversalNodes) ||
			!NativeFemaleTeacherContext(context))
			return false;
		// Native reversal opportunities have already established victim role
		// and eligibility. Replace their student-only choice with the complete
		// authority break: native paired tracks release both participants.
		ScopedNativeSelection selection;
		move = EvaluateNativeNode(teacherGrabBreakNode, context);
		return move != 0;
	}

	bool HideAuthorityStrugglePrompt() noexcept
	{
		const auto controls = nativePedControls.load(std::memory_order_acquire);
		if (!controls || (!controls->authority && !controls->femaleTeacher) || dllUnloading.load(std::memory_order_acquire))
			return false;
		const uintptr_t ped = *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8);
		if (!ped || *reinterpret_cast<uint16_t*>(ped + 0x10E) != controls->model)
			return false;
		const uintptr_t actions = *reinterpret_cast<uintptr_t*>(ped + 0x2E0);
		const uintptr_t current = actions ? *reinterpret_cast<uintptr_t*>(actions + 0x268) : 0;
		return std::any_of(controls->authorityRestraintGivers.begin(), controls->authorityRestraintGivers.end(),
			[current](uintptr_t giver) { return InNativeBranch(current, giver); });
	}

	uintptr_t SelectNativeAdultGreeting(uintptr_t context, bool greet, uintptr_t social) noexcept
	{
		if (!greet || !playerNormalGreetNode || !NativeAdultIntimacyContext(context))
			return social;
		using GetTargetFn = uintptr_t(__thiscall*)(uintptr_t);
		const uintptr_t target = reinterpret_cast<GetTargetFn>(modulebase + 0x97100)(
			*reinterpret_cast<const uintptr_t*>(context + 8));
		if (!target || (*reinterpret_cast<const uint8_t*>(target + 0x108) & 7) != 3)
			return social;
		const uint16_t model = *reinterpret_cast<const uint16_t*>(target + 0x10E);
		const uintptr_t info = reinterpret_cast<const uintptr_t*>(modulebase + 0x867738)[model];
		return info && *reinterpret_cast<const uint8_t*>(info + 0x50) ? playerNormalGreetNode : social;
	}

	bool TryNativePedSocial(uintptr_t context, uintptr_t& move) noexcept
	{
		if (selectingNativeMove || dllUnloading.load(std::memory_order_acquire) || !context)
			return false;
		const uint16_t model = hooks::nativeSpeechModel.load(std::memory_order_acquire);
		const uintptr_t social = hooks::playerSocialActionsNode.load(std::memory_order_acquire);
		const uintptr_t ped = *reinterpret_cast<uintptr_t*>(context + 8);
		if (!model || !social || !ped || ped != *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) ||
			*reinterpret_cast<uint16_t*>(ped + 0x10E) != model)
			return false;
		const uintptr_t actions = *reinterpret_cast<uintptr_t*>(ped + 0x2E0);
		// The primary animation controller owns context +0x300. Never return a
		// social animation to PlayerAI or the facial controller's evaluation.
		if (!actions || context != actions + 0x300)
			return false;
		const uintptr_t current = *reinterpret_cast<uintptr_t*>(actions + 0x268);
		const auto controls = nativePedControls.load(std::memory_order_acquire);
		const bool eligible = (*reinterpret_cast<uint8_t*>(actions + 0x5C) & 3) &&
			!((*reinterpret_cast<uint8_t*>(actions + 0x38) |
			   *reinterpret_cast<uint8_t*>(actions + 0x44)) & 3) &&
			!(InNativeBranch(current, social) ||
			InNativeBranch(current, hooks::russellRushNode.load(std::memory_order_acquire)) ||
			(controls && InNativeGrapple(current, *controls)));
		struct SocialInput
		{
			uintptr_t owner = 0;
			uint32_t generation = 0;
			bool positiveDown = false, negativeDown = false;
		};
		static thread_local SocialInput input;
		const uint32_t generation = nativeControlGeneration.load(std::memory_order_acquire);
		if (input.owner != actions || input.generation != generation)
			input = { actions, generation };
		const bool positiveDown = (*reinterpret_cast<uint8_t*>(actions + 0x2C) & 3) != 0;
		const bool negativeDown = (*reinterpret_cast<uint8_t*>(actions + 0x50) & 3) != 0;
		// Greet once on press, including presses that become a long hold.
		// Track the edge without consuming sprint's flags: the held request
		// remains available to locomotion and special grapples afterward.
		const bool greet = eligible && positiveDown && !input.positiveDown;
		const bool taunt = eligible && negativeDown && !input.negativeDown;
		input.positiveDown = positiveDown;
		input.negativeDown = negativeDown;
		if (!greet && !taunt)
			return false;
		// Default/idle opportunities can resume below the model's root. Dispatch
		// here rather than waiting for the root to be evaluated again. The guard
		// also prevents recursive dispatch through the social bank's children.
		const uintptr_t previousConditionNode = *reinterpret_cast<uintptr_t*>(context + 0x34);
		ScopedNativeSelection selection;
		// Present one native social press without changing PlayerAI's requests.
		uint8_t positive[0xC], negative[0xC];
		std::memcpy(positive, reinterpret_cast<void*>(actions + 0x2C), sizeof(positive));
		std::memcpy(negative, reinterpret_cast<void*>(actions + 0x50), sizeof(negative));
		*reinterpret_cast<uint8_t*>(actions + 0x2C) = greet ? 3 : 0;
		*reinterpret_cast<float*>(actions + 0x30) = 0.0f;
		*reinterpret_cast<float*>(actions + 0x34) = 0.0f;
		*reinterpret_cast<uint8_t*>(actions + 0x50) = taunt ? 3 : 0;
		*reinterpret_cast<float*>(actions + 0x54) = 0.0f;
		// CheckCombatKey's release alternative tests +4 + +8 and +8 > 0,
		// independently of the down flags. Clear both histories for this press:
		// stale negative history otherwise selects NegativeReaction before greet.
		*reinterpret_cast<float*>(actions + 0x58) = 0.0f;
		// The kiss/gift HUD slot does not satisfy normal greet's parent visibility
		// condition. Select its native greeting bank directly for these adult peds:
		// its wave tracks and Greet_Speech still use the existing voice recycler.
		const uintptr_t selectedSocial = SelectNativeAdultGreeting(context, greet, social);
		move = hooks::EvaluateActionBranchOriginal(reinterpret_cast<void*>(selectedSocial), context);
		if (greet && selectedSocial != social)
			TrainerLog::Write("Native adult greet press: model=%u bank=%p move=%p.", model,
				reinterpret_cast<void*>(selectedSocial), reinterpret_cast<void*>(move));
		std::memcpy(reinterpret_cast<void*>(actions + 0x2C), positive, sizeof(positive));
		std::memcpy(reinterpret_cast<void*>(actions + 0x50), negative, sizeof(negative));
		if (!move)
			*reinterpret_cast<uintptr_t*>(context + 0x34) = previousConditionNode;
		return move != 0;
	}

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

	class ScopedSocialSpeechRecycling final
	{
	public:
		ScopedSocialSpeechRecycling(uint32_t eventId, bool enabled) noexcept
		{
			if (!enabled || eventId >= SpeechEventCount)
				return;
			const uintptr_t bank = *reinterpret_cast<uintptr_t*>(
				modulebase + 0x8F4E10 + 0x4D0 + eventId * sizeof(uint32_t));
			if (!bank)
				return;
			flags = reinterpret_cast<uint32_t*>(bank + 4);
			wasEnabled = (*flags & RecycleHistory) != 0;
			// Native +19F620 recycles the current event/voice through +19F060
			// only after its eligible unplayed samples have been exhausted.
			*flags |= RecycleHistory;
		}

		~ScopedSocialSpeechRecycling() noexcept
		{
			// This word also contains the last voice and last sample index.
			// Restore only our bit, preserving the native selector's updates.
			if (flags && !wasEnabled)
				*flags &= ~RecycleHistory;
		}

		ScopedSocialSpeechRecycling(const ScopedSocialSpeechRecycling&) = delete;
		ScopedSocialSpeechRecycling& operator=(const ScopedSocialSpeechRecycling&) = delete;

	private:
		static constexpr uint32_t RecycleHistory = 0x400;
		uint32_t* flags = nullptr;
		bool wasEnabled = false;
	};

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
		uint32_t* eventData, uint32_t originalEvent, Invoke&& invoke) noexcept
	{
		// Created NPCs retain their original event/model selection. Recycle only
		// their exhausted event/voice history through the existing native selector.
		ScopedSocialSpeechRecycling createdVoice(originalEvent,
			!dllUnloading.load(std::memory_order_acquire) && CreatePed::IsCreatedPedSpeaker(speaker));
		const uint16_t nativeModel = hooks::nativeSpeechModel.load(std::memory_order_acquire);
		if (!dllUnloading.load(std::memory_order_acquire) && nativeModel && speaker &&
			speaker == *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) &&
			*reinterpret_cast<uint16_t*>(speaker + 0x10E) == nativeModel)
		{
			const char* const* names = reinterpret_cast<const char* const*>(modulebase + 0x6E74E8);
			const char* name = originalEvent < SpeechEventCount ? names[originalEvent] : nullptr;
			const bool plainAdultGreet = name && std::strncmp(name, "PLAYER_FLIRT", 12) == 0 &&
				HideNativeAdultRomanticHud();
			const char* generalEvent = nullptr;
			if (name && std::strncmp(name, "PLAYER_TAUNT", 12) == 0)
				generalEvent = "TAUNT";
			else if (name && std::strncmp(name, "PLAYER_GREET", 12) == 0)
				generalEvent = "GREET";
			else if (name && std::strncmp(name, "PLAYER_APOLOGY", 14) == 0)
				generalEvent = "TAUNT_RESPONSE_PLEAD";
			else if (name && std::strncmp(name, "PLAYER_FLIRT", 12) == 0)
				generalEvent = plainAdultGreet ? "GREET" : "MAKE_OUT_READY";

			const uint32_t candidates[] = {
				!plainAdultGreet && name && std::strncmp(name, "PLAYER_", 7) == 0
					? FindSpeechEvent(name + 7) : InvalidSpeechEvent,
				FindSpeechEvent(generalEvent), plainAdultGreet ? InvalidSpeechEvent : originalEvent
			};
			int* speechResult = reinterpret_cast<int*>(reinterpret_cast<uintptr_t>(manager) + 0xA88);
			for (uint32_t candidate : candidates)
			{
				if (candidate >= SpeechEventCount || !ModelHasSpeechEvent(candidate, nativeModel))
					continue;
				*speechResult = -2;
				ScopedSocialSpeechRecycling recycling(candidate,
					generalEvent && (std::strcmp(generalEvent, "GREET") == 0 ||
						std::strcmp(generalEvent, "TAUNT") == 0));
				uint32_t* result = invoke(candidate);
				if (plainAdultGreet)
					TrainerLog::Write("Native adult greet speech: model=%u event=%u result=%d.",
						nativeModel, candidate, *speechResult);
				if (*speechResult == 0)
					return result;
			}
			// Match the native unavailable-event result without changing the model ID.
			// In particular, unsupported flirting must not speak in Jimmy's voice.
			if (eventData)
			{
				std::memset(eventData, 0, 0x30);
				eventData[0x2C / sizeof(uint32_t)] = InvalidSpeechEvent;
			}
			*speechResult = -17;
			return eventData;
		}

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
				ScopedSocialSpeechRecycling recycling(candidate,
					generalEvent && (std::strcmp(generalEvent, "GREET") == 0 ||
						std::strcmp(generalEvent, "TAUNT") == 0));
				uint32_t* result = invoke(candidate);
				if (*speechResult == 0)
					return result;
			}
		}

		ScopedPlayerSpeechModel speechModel(speaker);
		return invoke(originalEvent);
	}
}

void hooks::ConfigureNativePedControls(uint16_t model, const char* actionPath)
{
	nativeRunningRequest.store({}, std::memory_order_release);
	nativeControlGeneration.fetch_add(1, std::memory_order_acq_rel);
	nativeRestraintModel.store(0, std::memory_order_release);
	nativePedControls.store({}, std::memory_order_release);
	nativePendingStrike.store(NativeStrike::None, std::memory_order_release);
	if (!model || !actionPath || std::strcmp(actionPath, "/Global/Player") == 0)
		return;
	using FindNodeFn = uintptr_t(__cdecl*)(const char*, int);
	const auto findNode = reinterpret_cast<FindNodeFn>(modulebase + 0x1F5B10);
	auto controls = std::make_shared<NativePedControls>();
	controls->model = model;
	controls->specialOnly = std::strcmp(actionPath, "/Global/BOSS_Russell") == 0;
	controls->authority = std::strcmp(actionPath, "/Global/Authority") == 0;
	controls->femaleTeacher = std::strcmp(actionPath, "/Global/TE_Female_A") == 0;
	if (controls->authority)
	{
		controls->authorityCounter = findNode("/Global/Authority/Defense/Counter/Counter", 0);
		const uintptr_t info = *reinterpret_cast<uintptr_t*>(modulebase + 0x867738 + model * sizeof(uintptr_t));
		const char* stats = info ? *reinterpret_cast<const char**>(info + 0x54) : nullptr;
		if (stats && std::strncmp(stats, "STAT_PF_", 8) == 0)
		{
			controls->authorityIdles = findNode("/Global/Authority/Default_KEY/IDLE/Idles", 0);
			controls->prefectIdle = findNode("/Global/Authority/Default_KEY/IDLE/Idles/Prefect", 0);
		}
	}
	controls->root = findNode(actionPath, 0);
	controls->offense = findNode((std::string(actionPath) + "/Offense").c_str(), 0);
	const bool directRunningStrike = std::strcmp(actionPath, "/Global/B_Striker_A") == 0 ||
		std::strcmp(actionPath, "/Global/J_Striker_A") == 0 ||
		std::strcmp(actionPath, "/Global/G_Striker_A") == 0 ||
		std::strcmp(actionPath, "/Global/DO_Striker_A") == 0 ||
		std::strcmp(actionPath, "/Global/G_Johnny") == 0;
	if (model == static_cast<uint16_t>(PEDS::JOHNNY) || model == static_cast<uint16_t>(PEDS::JOHNNY_2))
	{
		// Load the supplementary bank without replacing regular Johnny's tree.
		if (!findNode("/Global/G_Johnny", 0))
		{
			using LoadTreeFn = uintptr_t(__cdecl*)(const char*, const char*);
			reinterpret_cast<LoadTreeFn>(modulebase + 0x84280)("Act/Anim/G_Johnny.act", "/Global/G_Johnny");
		}
		controls->heldRunning = { findNode("/Global/G_Johnny/Offense/Special/SpecialActions/Grapples/Dash", 0), 3 };
		TrainerLog::Write("Johnny held running bank: model=%u available=%u.", model, controls->heldRunning.node != 0);
	}
	if (controls->specialOnly)
		if (const uintptr_t rush = findNode("/Global/BOSS_Russell/Offense/Special/Invincible/BarserkGrapple", 0))
			controls->grappleBanks.push_back(rush);
	// Human paired-grapple tasks share this high-level dispatcher. Animal trees
	// keep their own bite/attack nodes and never enter human grapple animations.
	if (std::strncmp(actionPath, "/Global/AN_", 11) != 0)
	{
		controls->allGrapples = findNode("/Global/Actions/Grapples", 0);
		controls->sharedGrapples = findNode("/Global/Actions/Grapples/Front/Grapples", 0);
		controls->sharedAttempt = findNode("/Global/Actions/Grapples/Front/Grapples/GrappleAttempt", 0);
		controls->sharedOpportunities = findNode("/Global/Actions/Grapples/Front/Grapples/GrappleOpps", 0);
		controls->sharedSuccess = findNode("/Global/Actions/Grapples/Front/Grapples/GrappleAttempt/GrappleSuccess", 0);
		const std::string grapplePath = "/Global/Actions/Grapples/Front/Grapples/";
		const char* giverPaths[] = {
			"GrappleAttempt/GrappleSuccess/GIVE",
			"Hold_Idle/GrappleLoco/NPC/GIVE", "Hold_Idle/GrappleLoco/PushFwd/GIVE",
			"Hold_Idle/GrappleLoco/GrappleRotate/CCWTurn/Turn/GIVE",
			"Hold_Idle/GrappleLoco/GrappleRotate/CCWTurn/Turn/Turn_End/GIVE",
			"Hold_Idle/GrappleLoco/GrappleRotate/CWTurn/Turn/GIVE",
			"Hold_Idle/GrappleLoco/GrappleRotate/CWTurn/Turn/Turn_End/GIVE",
			"Hold_Idle/GrappleLoco/GrappleRotate/FWDS/GIVE",
			"GrappleMoves/GrappleStrikes/Punch_Hold_Idle/GIVE"
		};
		for (const char* path : giverPaths)
			if (const uintptr_t giver = findNode((grapplePath + path).c_str(), 0))
				controls->standingGivers.push_back(giver);
		controls->runningGate = findNode("/Global/Player/Attacks/Strikes/RunningAttacks", 0);
		// Lock-on lowers actual velocity to a regular run, so Jimmy's
		// physical-speed gate only passes briefly during that transition. Keep
		// sprint+strike requirements in TryNativePedSpecial, but use this family's
		// native directional-movement condition (MotionIntentionSpeed > 0.10).
		// This affects running strikes only; ordinary tap/hold routing is intact.
		if (directRunningStrike || controls->authority)
		{
			const uintptr_t movement = findNode((std::string(actionPath) + "/Default_KEY/Locomotion/Free/Walk").c_str(), 0);
			if (movement)
				controls->runningGate = movement;
			TrainerLog::Write("Native running gate: model=%u directional=%p available=%u.", model,
				reinterpret_cast<void*>(controls->runningGate), movement != 0);
		}
		// Russell's boss locomotion has its own sprint threshold. Jimmy's
		// running-attack velocity condition rejects his relaxed locomotion.
		if (controls->specialOnly)
			controls->runningGate = findNode((std::string(actionPath) + "/Default_KEY/Locomotion/Free/Sprint").c_str(), 0);
		controls->unarmedGate = findNode("/Global/Actions/Offense/RunningAttacks/RunningAttacksDirect/Unarmed", 0);
		controls->groundGate = findNode("/Global/Player/Attacks/GroundAttacks/GroundAttacks", 0);
		controls->groundRange = findNode("/Global/Player/Attacks/GroundAttacks/GroundAttacks/Strikes", 0);
		if (findNode((std::string(actionPath) + "/Offense/RunningAttacks").c_str(), 0))
			controls->sharedRunning = findNode("/Global/Actions/Offense/RunningAttacks/RunningAttacksDirect", 0);
		if (directRunningStrike && controls->sharedRunning)
		{
			// The Striker/Strikes node only schedules an Opportunity into this
			// chooser. Evaluate that same native destination now, returning its
			// attack leaf rather than a placeholder dependent on a later task.
			// Keep the native PedType/weapon choice and every animation's tracks.
			controls->runningAttackBank = findNode(
				"/Global/Actions/Offense/RunningAttacks/RunningAttacksDirect/Unarmed/Attacks/HeavyAttacks", 0);
			if (controls->runningAttackBank)
				controls->running.push_back({ controls->runningAttackBank, 2 });
			TrainerLog::Write("Native running chooser: model=%u bank=%p.", model,
				reinterpret_cast<void*>(controls->runningAttackBank));
		}
		if (controls->authority && controls->sharedRunning)
		{
			const std::string running = "/Global/Actions/Offense/RunningAttacks/RunningAttacksDirect/Unarmed/";
			controls->runningAttackBank = findNode((running + "Attacks/HeavyAttacks").c_str(), 0);
			controls->authorityRunningGrab = findNode((running + "Attacks/AuthorityTemp").c_str(), 0);
			if (controls->authorityRunningGrab)
				controls->grappleBanks.push_back(controls->authorityRunningGrab);
			if (controls->runningAttackBank)
				controls->running.push_back({ controls->runningAttackBank, 2 });
			TrainerLog::Write("Native Authority running inputs: model=%u strikes=%p grapple=%p.", model,
				reinterpret_cast<void*>(controls->runningAttackBank), reinterpret_cast<void*>(controls->authorityRunningGrab));
		}
		const uintptr_t info = reinterpret_cast<const uintptr_t*>(modulebase + 0x867738)[model];
		if (std::strncmp(actionPath, "/Global/CV_", 11) == 0 && info &&
			!*reinterpret_cast<uint8_t*>(info + 0x50))
			controls->adultRestraint = findNode("/Global/Actions/Grapples/Front/Grapples/GrappleOpps/Adult_Male/Adult_Takedown", 0);
		if (controls->authority || controls->femaleTeacher)
			// Enter only after GrappleSuccess has established the paired target.
			// Female teachers use this restraint for either native grab input.
			// Plain grab is Authority's standing restraint; sprint grab retains
			// its existing TonfaImpale route. Civilian takedowns remain separate.
			controls->adultRestraint = findNode("/Global/Actions/Grapples/Front/Grapples/GrappleOpps/Authority/Punishment_Hold", 0);
		if (controls->authority || controls->femaleTeacher)
		{
			// Escape phases reverse GIVE/RCV labels; these are captor tracks.
			const char* captors[] = { "GIVE", "Hold_Cycle/GIVE", "Hold_Cycle/BUSTED/GIVE",
				"Hold_Cycle/EscapeParametric/RCV",
				"Hold_Cycle/EscapeParametric/Adult_Hold_escape/GIVE/Escape1/RCV",
				"Hold_Cycle/EscapeParametric/Adult_Hold_escape/GIVE/Escape2/RCV",
				"Hold_Cycle/EscapeParametric/Adult_Hold_escape/GIVE/Escape3/RCV" };
			for (const char* suffix : captors)
				if (const uintptr_t captor = findNode((std::string(
					"/Global/Actions/Grapples/Front/Grapples/GrappleMoves/Punishment_Hold/") + suffix).c_str(), 0))
					controls->authorityRestraintGivers.push_back(captor);
		}
	}
	for (const auto& entry : NativePedExtras::Entries)
	{
		if (std::strcmp(entry.tree, actionPath) != 0)
			continue;
		const uintptr_t node = findNode(entry.path, 0);
		if (!node)
		{
			TrainerLog::Write("Native special unavailable: model=%u path=%s.", model, entry.path);
			continue;
		}
		const NativePedControls::Candidate candidate{ node, entry.key, entry.secondaryKey };
		if (entry.modelGate)
		{
			const uintptr_t gate = findNode(entry.modelGate, 0);
			if (!gate)
				continue;
			auto variant = std::find_if(controls->pairedVariants.begin(), controls->pairedVariants.end(),
				[gate](const auto& layout) { return layout.gate == gate; });
			if (variant == controls->pairedVariants.end())
			{
				controls->pairedVariants.push_back({ gate });
				variant = controls->pairedVariants.end() - 1;
			}
			switch (entry.kind)
			{
			case NativePedExtras::Kind::PairedJump: variant->jump = candidate; break;
			case NativePedExtras::Kind::PairedJumpModifier: variant->jumpModifier = candidate; break;
			case NativePedExtras::Kind::PairedGrabModifier: variant->grabModifier = candidate; break;
			default: break;
			}
			continue;
		}
		switch (entry.kind)
		{
		case NativePedExtras::Kind::Running: controls->running.push_back(candidate); break;
		case NativePedExtras::Kind::TargetedRunning: controls->targetedRunning.push_back(candidate); break;
		case NativePedExtras::Kind::Ground: controls->ground.push_back(candidate); break;
		case NativePedExtras::Kind::Heavy: controls->extraHeavy.push_back(candidate); break;
		case NativePedExtras::Kind::AlternateHeavy: controls->alternateHeavy.push_back(candidate); break;
		case NativePedExtras::Kind::PairedJump: controls->pairedJump = candidate; break;
		case NativePedExtras::Kind::PairedJumpModifier: controls->pairedJumpModifier = candidate; break;
		case NativePedExtras::Kind::PairedGrabModifier: controls->pairedGrabModifier = candidate; break;
		}
	}
	for (const auto& entry : NativePedCatalog::Entries)
	{
		if (std::strcmp(entry.tree, actionPath) != 0)
			continue;
		const uintptr_t node = findNode((std::string(actionPath) + entry.suffix).c_str(), 0);
		if (!node)
			continue;
		// Running-only attacks and alternate heavy banks use the supplemental
		// gesture route. They must not consume an ordinary standing strike.
		const auto isSupplemental = [node](const auto& candidates) {
			return std::any_of(candidates.begin(), candidates.end(), [node](const auto& candidate) { return candidate.node == node; });
		};
		if (controls->specialOnly || isSupplemental(controls->running) || isSupplemental(controls->ground) ||
			isSupplemental(controls->alternateHeavy) || isSupplemental(controls->extraHeavy))
			continue;
		if (entry.kind == NativePedCatalog::Kind::Heavy && std::strcmp(actionPath, "/Global/J_Melee_A") == 0 &&
			std::strcmp(entry.suffix, "/Offense/Medium/Strikes/Unblockable") == 0)
			continue;
		std::vector<uintptr_t>* destination = nullptr;
		switch (entry.kind)
		{
		case NativePedCatalog::Kind::Light: destination = &controls->light; break;
		case NativePedCatalog::Kind::Heavy: destination = &controls->heavy; break;
		case NativePedCatalog::Kind::Strike: destination = &controls->strikes; break;
		case NativePedCatalog::Kind::GrappleBank: destination = &controls->grappleBanks; break;
		case NativePedCatalog::Kind::NormalGrab: destination = &controls->normalGrabs; break;
		case NativePedCatalog::Kind::SpecialGrab: destination = &controls->specialGrabs; break;
		case NativePedCatalog::Kind::AlternateGrab: destination = &controls->alternateGrabs; break;
		case NativePedCatalog::Kind::UnkeyedGrab: destination = &controls->unkeyedGrabs; break;
		}
		if (destination && !ContainsNativeNode(*destination, node))
			destination->push_back(node);
	}
	TrainerLog::Write("Native specials: model=%u running=%u targeted-running=%u ground=%u heavy=%u alternate-heavy=%u paired-jump=%u paired-alt=%u paired-grab=%u.",
		model, static_cast<unsigned>(controls->running.size()), static_cast<unsigned>(controls->targetedRunning.size()),
		static_cast<unsigned>(controls->ground.size()), static_cast<unsigned>(controls->extraHeavy.size()),
		static_cast<unsigned>(controls->alternateHeavy.size()), controls->pairedJump.node != 0,
		controls->pairedJumpModifier.node != 0, controls->pairedGrabModifier.node != 0);
	TrainerLog::Write("Native ped controls: model=%u tree=%s light=%u heavy=%u strike-nodes=%u normal-grabs=%u special-grabs=%u alternate-grabs=%u unkeyed-grabs=%u adult-restraint=%u.",
		model, actionPath, static_cast<unsigned>(controls->light.size()), static_cast<unsigned>(controls->heavy.size()),
		static_cast<unsigned>(controls->strikes.size()), static_cast<unsigned>(controls->normalGrabs.size()),
		static_cast<unsigned>(controls->specialGrabs.size()), static_cast<unsigned>(controls->alternateGrabs.size()),
		static_cast<unsigned>(controls->unkeyedGrabs.size()), controls->adultRestraint != 0);
	nativePedControls.store(controls, std::memory_order_release);
}

void ModelSwap::Initialize()
{
	Full_Model_Changer = (_Full_Model_Changer)(modulebase + 0x78A20);
	Model_Changer = (_Model_Changer)(modulebase + 0x68660);
	Get_Model_Streaming_Info = (_Get_Model_Streaming_Info)(modulebase + 0x12DD30);
	Request_Model = (_Request_Model)(modulebase + 0x132020);
	Model_Load3 = (_Model_Load3)(modulebase + 0x1DB940);
	Destroy_Model = (_Destroy_Model)(modulebase + 0x1D9450);
	Model_Load5 = (_Model_Load5)(modulebase + 0x3C4F0);
	Get_Ped_Act_Obj = (_Get_Ped_Act_Obj)(modulebase + 0x1F5B10);
	Set_Ped_Action_Tree = reinterpret_cast<SetPedTreeFn>(modulebase + 0x740D0);
	Set_Ped_AI_Tree = reinterpret_cast<SetPedTreeFn>(modulebase + 0x740C0);
	ClearHeldWeapon = reinterpret_cast<ClearHeldWeaponFn>(modulebase + 0xD9410);
	SelectWeaponWheelItem = reinterpret_cast<SelectWeaponWheelItemFn>(modulebase + 0x15C840);
	RefreshSkeletonLimbBindings = reinterpret_cast<RefreshSkeletonLimbBindingsFn>(modulebase + 0x72FB0);

}

void ModelSwap::InstallHooks()
{
	using namespace hooks;
	if (TRAINER_LOG_STATUS("MH_CreateHook CreateModelInstance", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x662F0), &CreateModelInstance,
		reinterpret_cast<void**>(&CreateModelInstanceOriginal)
	))) throw std::runtime_error("Unable to refresh retained-model skeleton bindings");
	if (TRAINER_LOG_STATUS("MH_CreateHook IntegratePedMotion", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x7D660), &IntegratePedMotion,
		reinterpret_cast<void**>(&IntegratePedMotionOriginal)
	))) throw std::runtime_error("Unable to adapt Rat player locomotion");
	if (TRAINER_LOG_STATUS("MH_CreateHook InitializeHeldWeapon", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x25FC30), &InitializeHeldWeapon,
		reinterpret_cast<void**>(&InitializeHeldWeaponOriginal)
	))) throw std::runtime_error("Unable to prevent unsupported Rat weapon setup");
	using FindNodeFn = uintptr_t(__cdecl*)(const char*, int);
	const auto findNode = reinterpret_cast<FindNodeFn>(modulebase + 0x1F5B10);
	const char* kissEntries[] = { "/Global/Player/Social_Actions/MakeOut",
		"/Global/Player/Social_Actions/MakeOut/MakeOut",
		"/Global/Player/Social_Actions/MakeOut/MakeOut/GrappleAttempt" };
	for (size_t i = 0; i < 3; ++i)
		playerKissEntryNodes[i] = findNode(kissEntries[i], 0);
	const char* romanticGiftEntries[] = {
		"/Global/Player/Social_Actions/GIVE/Flower",
		"/Global/Player/Social_Actions/GIVE/Flower/GiveExecute",
		"/Global/Player/Social_Actions/GIVE/Chocolates",
		"/Global/Player/Social_Actions/GIVE/Chocolates/GiveExecute",
		"/Global/Player/Gifts/GiveFlowers/Give_Attempt/GiveInitiate",
		"/Global/Player/Gifts/GiveChocolates/GiveChocolateBox/Give_Attempt" };
	for (size_t i = 0; i < std::size(romanticGiftEntries); ++i)
		playerRomanticGiftEntryNodes[i] = findNode(romanticGiftEntries[i], 0);
	const char* sharedGiftEntries[] = {
		"/Global/Player/Social_Actions/GIVE/UseOverride",
		"/Global/Player/Social_Actions/GIVE/SharedGive",
		"/Global/Player/Social_Actions/GIVE/SharedGive/Give_Attempt" };
	for (size_t i = 0; i < std::size(sharedGiftEntries); ++i)
		playerSharedGiftEntryNodes[i] = findNode(sharedGiftEntries[i], 0);
	playerFlirtEntryNode = findNode("/Global/Player/Social_Actions/PositiveReaction/Flirt", 0);
	playerNormalGreetNode = findNode("/Global/Player/Social_Actions/PositiveReaction/Greet/Greet", 0);
	TrainerLog::Write("Native adult normal greeting: greet=%p flirt=%p.",
		reinterpret_cast<void*>(playerNormalGreetNode), reinterpret_cast<void*>(playerFlirtEntryNode));
	TrainerLog::Write("Native adult intimacy entries: kiss=%u/3 romantic-gift=%u/6 shared-gift=%u/3.",
		static_cast<unsigned>(std::count_if(std::begin(playerKissEntryNodes), std::end(playerKissEntryNodes), [](uintptr_t n) { return n != 0; })),
		static_cast<unsigned>(std::count_if(std::begin(playerRomanticGiftEntryNodes), std::end(playerRomanticGiftEntryNodes), [](uintptr_t n) { return n != 0; })),
		static_cast<unsigned>(std::count_if(std::begin(playerSharedGiftEntryNodes), std::end(playerSharedGiftEntryNodes), [](uintptr_t n) { return n != 0; })));
	femaleStudentReversalNodes[0] = findNode("/Global/Actions/Grapples/GrappleReversals/StandingReversals/GirlNutKick", 0);
	femaleStudentReversalNodes[1] = findNode("/Global/Actions/Grapples/GrappleReversals/StandingReversals/GirlNutKick/GIVE", 0);
	teacherGrabBreakNode = findNode("/Global/Actions/Grapples/GrappleReversals/StandingReversals/GrappleBreak/Break_GIVE", 0);


	if (TRAINER_LOG_STATUS("MH_CreateHook PlayerClothingRebuild", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x2CCB20),
		&PlayerClothingRebuild,
		reinterpret_cast<void**>(&PlayerClothingRebuildOriginal)
	))) throw std::runtime_error("Unable to hook player clothing rebuild");

	if (TRAINER_LOG_STATUS("MH_CreateHook PlayerClothingCompose", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x2CC7C0),
		&PlayerClothingCompose,
		reinterpret_cast<void**>(&PlayerClothingComposeOriginal)
	))) throw std::runtime_error("Unable to protect the shared NPC clothing model");

	if (TRAINER_LOG_STATUS("MH_CreateHook UpdateStamina", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x7CF30),
		&UpdateStamina,
		reinterpret_cast<void**>(&UpdateStaminaOriginal)
	))) throw std::runtime_error("Unable to hook ped stamina update");

	if (TRAINER_LOG_STATUS("MH_CreateHook AdjustStamina", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x7D030),
		&AdjustStamina,
		reinterpret_cast<void**>(&AdjustStaminaOriginal)
	))) throw std::runtime_error("Unable to hook ped stamina adjustment");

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
	if (TRAINER_LOG_STATUS("MH_CreateHook EvaluateActionNode", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x1F5660), &EvaluateActionNode,
		reinterpret_cast<void**>(&EvaluateActionNodeOriginal)
	))) throw std::runtime_error("Unable to hook native strike follow-ups");
	if (TRAINER_LOG_STATUS("MH_CreateHook CheckCombatKey", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x1FD6D0), &CheckCombatKey,
		reinterpret_cast<void**>(&CheckCombatKeyOriginal)
	))) throw std::runtime_error("Unable to adapt native grapple strike inputs");

	if (TRAINER_LOG_STATUS("MH_CreateHook PlayActionTracks", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x1F3F80),
		&PlayActionTracks,
		reinterpret_cast<void**>(&PlayActionTracksOriginal)
	))) throw std::runtime_error("Unable to hook Russell sprint tasks");
	if (TRAINER_LOG_STATUS("MH_CreateHook GrappleTurnDriver", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x20C400), &GrappleTurnDriver,
		reinterpret_cast<void**>(&GrappleTurnDriverOriginal)
	))) throw std::runtime_error("Unable to adapt swapped-player grapple turns");
	if (TRAINER_LOG_STATUS("MH_CreateHook StrugglePromptStart", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x20F680), &StrugglePromptStart,
		reinterpret_cast<void**>(&StrugglePromptStartOriginal)
	))) throw std::runtime_error("Unable to scope Authority struggle prompts");
	if (TRAINER_LOG_STATUS("MH_CreateHook UpdateSchoolViolations", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x4FFB0), &UpdateSchoolViolations,
		reinterpret_cast<void**>(&UpdateSchoolViolationsOriginal)
	))) throw std::runtime_error("Unable to apply native non-student school rules");
	if (TRAINER_LOG_STATUS("MH_CreateHook SelectSocialInteraction", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x92AE0), &SelectSocialInteraction,
		reinterpret_cast<void**>(&SelectSocialInteractionOriginal)
	))) throw std::runtime_error("Unable to hook native social selection");
	if (TRAINER_LOG_STATUS("MH_CreateHook UpdateSocialInteraction", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x95590), &UpdateSocialInteraction,
		reinterpret_cast<void**>(&UpdateSocialInteractionOriginal)
	))) throw std::runtime_error("Unable to hook native social event update");
	if (TRAINER_LOG_STATUS("MH_CreateHook DrawSocialGreet", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x1566C0), &DrawSocialGreet,
		reinterpret_cast<void**>(&DrawSocialGreetOriginal)
	))) throw std::runtime_error("Unable to scope native adult greet icons");
	if (TRAINER_LOG_STATUS("MH_CreateHook DrawSocialKiss", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x155780), &DrawSocialKiss,
		reinterpret_cast<void**>(&DrawSocialKissOriginal)
	))) throw std::runtime_error("Unable to scope native adult kiss icons");
	if (TRAINER_LOG_STATUS("MH_CreateHook DrawSocialFlirt", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x155500), &DrawSocialFlirt,
		reinterpret_cast<void**>(&DrawSocialFlirtOriginal)
	))) throw std::runtime_error("Unable to scope native adult heart icons");
	if (TRAINER_LOG_STATUS("MH_CreateHook IsCombatTargetEligible", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x971D0), &IsCombatTargetEligible,
		reinterpret_cast<void**>(&IsCombatTargetEligibleOriginal)
	))) throw std::runtime_error("Unable to hook native target eligibility");
	if (TRAINER_LOG_STATUS("MH_CreateHook AddPunishment", MH_CreateHook(
		reinterpret_cast<void*>(modulebase + 0x775D0), &AddPunishment,
		reinterpret_cast<void**>(&AddPunishmentOriginal)
	))) throw std::runtime_error("Unable to preserve the native authority crime exemption");

}

void ModelSwap::ClearHookState() noexcept
{
	using namespace hooks;
	ConfigureNativePedControls(0, nullptr);
	nativeSpeechModel.store(0, std::memory_order_release);
	nativeSocialRootNode.store(0, std::memory_order_release);
	playerSocialActionsNode.store(0, std::memory_order_release);
	nativeMaleStrikeNode.store(0, std::memory_order_release);
	nativeMaleStrikeModel.store(0, std::memory_order_release);
	russellOffenseNode.store(0, std::memory_order_release);
	russellRushNode.store(0, std::memory_order_release);
	russellGrappleMovesNode.store(0, std::memory_order_release);
	russellRushStartNode.store(0, std::memory_order_release);
	russellSprintNode.store(0, std::memory_order_release);
	russellSprintSourceNode.store(0, std::memory_order_release);
	russellWalkNode.store(0, std::memory_order_release);
	russellWalkSourceNode.store(0, std::memory_order_release);
	russellRunNode.store(0, std::memory_order_release);
	russellRunSourceNode.store(0, std::memory_order_release);
	russellIdleNode.store(0, std::memory_order_release);
	russellIdleSourceNode.store(0, std::memory_order_release);
	russellOffenseModel.store(0, std::memory_order_release);
	russellPendingStrike.store(0, std::memory_order_release);
	for (size_t i = 0; i < RussellStrikeNodeCount; ++i)
	{
		russellStrikeBranches[i].store(0, std::memory_order_release);
		russellStrikeMoves[i].store(0, std::memory_order_release);
	}
}

void ModelSwap::ReleaseResources() noexcept
{
	// The boss tree relies on our player input and sprint hooks. Clear our
	// override before leaving the swapped character running without the trainer.
	if (russellTreeOwner && russellTreeOwner == Get_Player_Object())
		Set_Ped_Action_Tree(russellTreeOwner, nullptr, nullptr);
	russellTreeOwner = 0;
	// Balance our extra animation references without unloading groups that the
	// currently swapped character may still be using after the trainer unloads.
	ReleaseRussellAnimations(true);
}

void ModelSwap::Update() noexcept
{
	KeepRatPlayerUnarmed(*reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8));
	MaintainSwappedModelControls();
	ProcessNativeRunningRequest();
}

bool ModelSwap::PrepareUnloadOnGameThread() noexcept
{
	const uintptr_t player = Get_Player_Object();
	const uintptr_t restoring = hooks::unloadRestorePlayer.load(std::memory_order_acquire);
	if (player && *reinterpret_cast<uint16_t*>(player + 0x10E) != 0)
	{
		// The compositor guard cannot leave with an NPC still installed. Use
		// the same full swap/deferred refresh as the menu, on the game thread.
		TrainerLog::Write("Unload: restoring Jimmy before removing clothing guard; previous model=%u.",
			static_cast<unsigned>(*reinterpret_cast<uint16_t*>(player + 0x10E)));
		hooks::unloadClothingRebuilt.store(false, std::memory_order_release);
		hooks::unloadRestorePlayer.store(player, std::memory_order_release);
		Swap_Model(PEDS::PLAYER, false);
		return false;
	}
	if (player && !restoring && *reinterpret_cast<int*>(modulebase + 0x7CBC44) != 0)
	{
		// A menu swap back to Jimmy can already have queued this refresh.
		hooks::unloadClothingRebuilt.store(false, std::memory_order_release);
		hooks::unloadRestorePlayer.store(player, std::memory_order_release);
		TrainerLog::Write("Unload: waiting for the already queued Jimmy clothing refresh.");
		return false;
	}
	if (restoring && restoring == player)
	{
		// Observe the game's completed callback, not merely two rendering calls:
		// loading, lost focus, and paused scenes can postpone the native refresh.
		if (*reinterpret_cast<int*>(modulebase + 0x7CBC44) != 0 ||
			!hooks::unloadClothingRebuilt.load(std::memory_order_acquire))
			return false;
		TrainerLog::Write("Unload: deferred player refresh finished; model=0.");
	}
	hooks::unloadRestorePlayer.store(0, std::memory_order_release);
	return true;
}

uintptr_t __fastcall hooks::EvaluateActionBranch(void* node, void*, uintptr_t controller) noexcept
{
	DllCallbackScope callbackScope;
	ScopedAuthorityPerception perception(controller ? *reinterpret_cast<uintptr_t*>(controller + 8) : 0);
	if (BlockNonNativeAdultIntimacy(reinterpret_cast<uintptr_t>(node), controller))
		return 0;
	uintptr_t nativeMove = 0;
	if (TryNativeTeacherGrabDefense(reinterpret_cast<uintptr_t>(node), controller, nativeMove))
		return nativeMove;
	if (TryNativePedSpecial(reinterpret_cast<uintptr_t>(node), controller, nativeMove))
		return nativeMove;
	if (TryNativePedSocial(controller, nativeMove))
		return nativeMove;
	if (TryNativePedCombat(reinterpret_cast<uintptr_t>(node), controller, nativeMove))
		return nativeMove;
	const auto idleControls = nativePedControls.load(std::memory_order_acquire);
	if (idleControls && idleControls->prefectIdle &&
		reinterpret_cast<uintptr_t>(node) == idleControls->authorityIdles &&
		NativePlayerActions(*idleControls, controller))
		return idleControls->prefectIdle;
	const uintptr_t guardedNode = nativeMaleStrikeNode.load(std::memory_order_acquire);
	const uintptr_t bossNode = russellOffenseNode.load(std::memory_order_acquire);
	const uintptr_t rushNode = russellRushNode.load(std::memory_order_acquire);
	const uintptr_t grappleNode = russellGrappleMovesNode.load(std::memory_order_acquire);
	const uintptr_t evaluatedNode = reinterpret_cast<uintptr_t>(node);
	const bool maleStrike = guardedNode && guardedNode == evaluatedNode;
	const bool russellOffense = bossNode && bossNode == evaluatedNode;
	const bool russellRush = rushNode && rushNode == evaluatedNode;
	const bool russellGrapple = grappleNode && grappleNode == evaluatedNode;
	size_t strikeBranch = RussellStrikeNodeCount;
	for (size_t i = 0; i < RussellStrikeNodeCount; ++i)
	{
		const uintptr_t branch = russellStrikeBranches[i].load(std::memory_order_acquire);
		if (branch && branch == evaluatedNode)
		{
			strikeBranch = i;
			break;
		}
	}
	const bool russellStrike = strikeBranch != RussellStrikeNodeCount;
	const bool russellAction = russellOffense || russellRush || russellGrapple || russellStrike;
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
				else if (russellOffense || russellStrike)
				{
					if (russellOffense && (grab & 1))
					{
						russellPendingStrike.store(0, std::memory_order_release);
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
					// Jimmy chooses his first jab/heavy attack after a charge wind-up.
					// Buffer the game strike request before starting Russell's attack,
					// so holding does not throw a light punch before the heavy one.
					if (secondaryStrike & 1)
					{
						const uintptr_t currentMove = *reinterpret_cast<uintptr_t*>(actionComponent + 0x268);
						size_t nextMove = strikeBranch < RussellStrikeNodeCount ? (strikeBranch / 3) * 3 : 0;
						for (size_t range = 0; range < 2; ++range)
						{
							const size_t first = range * 3;
							if (currentMove == russellStrikeMoves[first].load(std::memory_order_acquire))
								nextMove = first + 1;
							else if (currentMove == russellStrikeMoves[first + 1].load(std::memory_order_acquire))
								nextMove = first + 2;
						}
						russellPendingStrike.store(russellStrikeMoves[nextMove].load(std::memory_order_acquire),
							std::memory_order_release);
						// Consume the fresh press once. Keep held state for the charge
						// decision and for Russell's existing grapple modifier.
						*reinterpret_cast<uint8_t*>(actionComponent + 0x38) &= ~uint8_t{ 1 };
					}
					uintptr_t pendingMove = russellPendingStrike.load(std::memory_order_acquire);
					if (!pendingMove)
						return 0;
					if (*reinterpret_cast<uint8_t*>(actionComponent + 0x38) & 2)
					{
						// +0x3C is the native request's current-state elapsed time.
						if (*reinterpret_cast<float*>(actionComponent + 0x3C) < 0.20f)
							return 0;
						size_t range = 0;
						for (size_t i = 3; i < RussellStrikeNodeCount; ++i)
							if (pendingMove == russellStrikeMoves[i].load(std::memory_order_acquire))
								range = 1;
						pendingMove = russellStrikeMoves[range * 3 + 2].load(std::memory_order_acquire);
					}
					// The native controller still constructs and owns Russell's tasks.
					russellPendingStrike.store(0, std::memory_order_release);
					return pendingMove;
				}
				else if (maleStrike && !(strike & 1))
					return 0;
			}
		}
	}
	return EvaluateActionBranchOriginal(node, controller);
}

uint32_t __fastcall hooks::StrugglePromptStart(uintptr_t task, void*) noexcept
{
	DllCallbackScope callbackScope;
	const uint32_t result = StrugglePromptStartOriginal(task);
	if (HideAuthorityStrugglePrompt())
	{
		const uintptr_t hud = *reinterpret_cast<uintptr_t*>(modulebase + 0x8674E4);
		if (hud)
		{
			using SetVisibleFn = void(__thiscall*)(uintptr_t, int);
			const uintptr_t table = *reinterpret_cast<uintptr_t*>(hud);
			reinterpret_cast<SetVisibleFn>(*reinterpret_cast<uintptr_t*>(table + 0x14))(hud, 0);
		}
	}
	return result;
}

uint32_t __fastcall hooks::GrappleTurnDriver(uintptr_t task, void*, float timestep) noexcept
{
	DllCallbackScope callbackScope;
	const uintptr_t context = task ? *reinterpret_cast<uintptr_t*>(task + 0x34) : 0;
	const uintptr_t ped = context ? *reinterpret_cast<uintptr_t*>(context + 8) : 0;
	uintptr_t phase = 0;
	float before = 0.0f, advance = 0.0f;
	if (!dllUnloading.load(std::memory_order_acquire) && ped &&
		ped == *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) &&
		*reinterpret_cast<uint16_t*>(ped + 0x10E) != 0 &&
		std::isfinite(timestep) && timestep > 0.0f && timestep <= 0.25f)
	{
		const uintptr_t actions = *reinterpret_cast<uintptr_t*>(ped + 0x2E0);
		const uintptr_t current = actions ? *reinterpret_cast<uintptr_t*>(actions + 0x268) : 0;
		const uintptr_t turn = current ? *reinterpret_cast<uintptr_t*>(current + 4) : 0;
		const uintptr_t direction = turn ? *reinterpret_cast<uintptr_t*>(turn + 4) : 0;
		const uintptr_t rotate = direction ? *reinterpret_cast<uintptr_t*>(direction + 4) : 0;
		// Only the player's GIVE under GrappleRotate/{C,CC}WTurn/Turn.
		// Receiver tracks, Turn_End, pinning and special grapples keep native behavior.
		if (actions && context == actions + 0x300 && current && turn && direction && rotate &&
			*reinterpret_cast<uint32_t*>(current + 8) == 0x0996CFD5 &&
			*reinterpret_cast<uint32_t*>(turn + 8) == 0x0B57E31D &&
			(*reinterpret_cast<uint32_t*>(direction + 8) == 0x562097BD ||
			 *reinterpret_cast<uint32_t*>(direction + 8) == 0x20DF6188) &&
			*reinterpret_cast<uint32_t*>(rotate + 8) == 0x1B181A62 &&
			*reinterpret_cast<float*>(actions + 0x1C) > 0.10f &&
			NativeConditionsPass(direction, context))
		{
			phase = *reinterpret_cast<uintptr_t*>(context + 0x38);
			const float span = *reinterpret_cast<float*>(task + 0x2C) -
				*reinterpret_cast<float*>(task + 0x28);
			const float rate = *reinterpret_cast<float*>(task + 0x30);
			if (phase && std::isfinite(span) && span > 0.0f && std::isfinite(rate) && rate > 0.0f)
			{
				before = *reinterpret_cast<float*>(phase);
				// Same native rate: descriptor speed * attribute 20 / 100.
				advance = timestep * rate * static_cast<float>(*reinterpret_cast<int*>(ped + 0x1950)) /
					(100.0f * span);
			}
		}
	}
	const uint32_t result = GrappleTurnDriverOriginal(task, timestep);
	if ((result & 0xFF) && phase && std::isfinite(before) && before >= 0.0f && before < 1.0f &&
		std::isfinite(advance) && advance > 0.0f)
	{
		auto& after = *reinterpret_cast<float*>(phase);
		// The swapped-player trace showed oscillation at the midpoint. Advance only
		// when that feedback stalls; native paired tasks consume this shared
		// phase later in the same update and still own synchronization/exits.
		if (std::isfinite(after) && after >= 0.0f && after < before + advance * 0.25f)
			after = (std::min)(1.0f, before + advance);
	}
	return result;
}

uintptr_t __fastcall hooks::EvaluateActionNode(void* node, void*, uintptr_t context) noexcept
{
	DllCallbackScope callbackScope;
	ScopedAuthorityPerception perception(context ? *reinterpret_cast<uintptr_t*>(context + 8) : 0);
	if (BlockNonNativeAdultIntimacy(reinterpret_cast<uintptr_t>(node), context))
		return 0;
	uintptr_t specialMove = 0;
	if (TryNativeTeacherGrabDefense(reinterpret_cast<uintptr_t>(node), context, specialMove))
		return specialMove;
	if (TryNativePedSpecial(reinterpret_cast<uintptr_t>(node), context, specialMove))
		return specialMove;
	const auto controls = nativePedControls.load(std::memory_order_acquire);
	if (!selectingNativeMove && controls && ContainsNativeNode(controls->strikes, reinterpret_cast<uintptr_t>(node)))
	{
		const uintptr_t actions = NativePlayerActions(*controls, context);
		if (actions && !controls->specialOnly && context == actions + 0x300 &&
			!InNativeGrapple(*reinterpret_cast<uintptr_t*>(actions + 0x268), *controls))
		{
			const NativeStrike intent = ReadNativeStrike(actions);
			if (intent != NativeStrike::Light && intent != NativeStrike::Heavy)
				return 0;
			// Mascot's windmill heavy follow-up uniquely tests NPC request 1.
			const bool mascotHeavy = std::any_of(controls->extraHeavy.begin(), controls->extraHeavy.end(),
				[node](const auto& candidate) { return candidate.key == 1 && InNativeBranch(reinterpret_cast<uintptr_t>(node), candidate.node); });
			ScopedNativeRequests requests(actions, intent == NativeStrike::Light || mascotHeavy ? 3 : 0,
				intent == NativeStrike::Heavy && !mascotHeavy ? 3 : 0, 0);
			ScopedNativeSelection selection;
			const uintptr_t move = EvaluateActionNodeOriginal(node, context);
			if (move)
				nativePendingStrike.store(NativeStrike::None, std::memory_order_release);
			return move;
		}
	}
	return EvaluateActionNodeOriginal(node, context);
}

uint8_t __fastcall hooks::CheckCombatKey(const uint32_t* condition, void*, uintptr_t context) noexcept
{
	DllCallbackScope callbackScope;
	const auto controls = nativePedControls.load(std::memory_order_acquire);
	if (!selectingNativeMove && controls && condition && context && condition[1] == 1)
	{
		const uintptr_t actions = NativePlayerActions(*controls, context);
		const uintptr_t node = *reinterpret_cast<uintptr_t*>(context + 0x34);
		if (actions && InNativeBranch(node, controls->sharedGrapples))
		{
			// NPC grapple-strike conditions use request 1; PlayerAI's strike is 2.
			// Preserve the original state/timing comparison and all target checks.
			uint32_t mapped[6];
			std::memcpy(mapped, condition, sizeof(mapped));
			mapped[1] = 2;
			return CheckCombatKeyOriginal(mapped, context);
		}
	}
	return CheckCombatKeyOriginal(condition, context);
}

void __fastcall hooks::PlayActionTracks(void* actionController, void*, uintptr_t node) noexcept
{
	DllCallbackScope callbackScope;
	const auto controls = nativePedControls.load(std::memory_order_acquire);
	if (!dllUnloading.load(std::memory_order_acquire) && actionController && controls &&
		controls->runningAttackBank && InNativeBranch(node, controls->runningAttackBank))
	{
		const uintptr_t context = *reinterpret_cast<uintptr_t*>(reinterpret_cast<uintptr_t>(actionController) + 0x18);
		if (NativePlayerActions(*controls, context))
		TrainerLog::Write("Native running playback: model=%u node=%p hash=%08X.", controls->model,
				reinterpret_cast<void*>(node), *reinterpret_cast<uint32_t*>(node + 8));
	}
	const uintptr_t walkNode = russellWalkNode.load(std::memory_order_acquire);
	const uintptr_t runNode = russellRunNode.load(std::memory_order_acquire);
	const uintptr_t idleNode = russellIdleNode.load(std::memory_order_acquire);
	const bool relaxedIdle = node && node == idleNode;
	const uintptr_t relaxedSource = relaxedIdle ? russellIdleSourceNode.load(std::memory_order_acquire) :
		(node && node == walkNode ?
		russellWalkSourceNode.load(std::memory_order_acquire) :
		(node && node == runNode ? russellRunSourceNode.load(std::memory_order_acquire) : 0));
	if (!dllUnloading.load(std::memory_order_acquire) && relaxedSource && actionController)
	{
		const uintptr_t context = *reinterpret_cast<uintptr_t*>(
			reinterpret_cast<uintptr_t>(actionController) + 0x18);
		const uintptr_t ped = context ? *reinterpret_cast<uintptr_t*>(context + 8) : 0;
		if (ped && ped == *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) &&
			*reinterpret_cast<uint16_t*>(ped + 0x10E) == russellOffenseModel.load(std::memory_order_acquire))
		{
			const uintptr_t actionComponent = *reinterpret_cast<uintptr_t*>(ped + 0x2E0);
			auto& tracks = *reinterpret_cast<uintptr_t*>(node + 0x14);
			const uint32_t count = *reinterpret_cast<uint32_t*>(node + 0x10);
			const uint32_t sourceCount = *reinterpret_cast<uint32_t*>(relaxedSource + 0x10);
			const auto sourceTracks = *reinterpret_cast<const uintptr_t**>(relaxedSource + 0x14);
			if (relaxedIdle && actionComponent && !(*reinterpret_cast<uint8_t*>(actionComponent + 0x5C) & 3) &&
				count == 1 && sourceCount == 1 && tracks && sourceTracks)
			{
				const uintptr_t oldPointer = tracks;
				tracks = reinterpret_cast<uintptr_t>(sourceTracks);
				PlayActionTracksOriginal(actionController, node);
				tracks = oldPointer;
				return;
			}
			if (actionComponent && !(*reinterpret_cast<uint8_t*>(actionComponent + 0x5C) & 3) &&
				count == 4 && sourceCount >= 3 && tracks && sourceTracks)
			{
				// The boss free walk/run uses combat strafing. Keep its movement,
				// target and node identity; replace only animation and footsteps.
				const auto oldTracks = reinterpret_cast<const uintptr_t*>(tracks);
				uintptr_t relaxedTracks[4] = { oldTracks[0], oldTracks[1], sourceTracks[1], sourceTracks[2] };
				const uintptr_t oldPointer = tracks;
				tracks = reinterpret_cast<uintptr_t>(relaxedTracks);
				PlayActionTracksOriginal(actionController, node);
				tracks = oldPointer;
				return;
			}
		}
	}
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

uint32_t __fastcall hooks::SelectSocialInteraction(uintptr_t social, void*) noexcept
{
	DllCallbackScope callbackScope;
	ScopedAuthorityPerception perception(social ? *reinterpret_cast<uintptr_t*>(social + 4) : 0);
	return SelectSocialInteractionOriginal(social);
}

uint8_t __fastcall hooks::UpdateSocialInteraction(uintptr_t social, void*) noexcept
{
	DllCallbackScope callbackScope;
	ScopedAuthorityPerception perception(social ? *reinterpret_cast<uintptr_t*>(social + 4) : 0);
	return UpdateSocialInteractionOriginal(social);
}

void __fastcall hooks::DrawSocialGreet(uintptr_t widget, void*) noexcept
{
	DllCallbackScope callbackScope;
	if (!HideNativeAdultRomanticHud())
	{
		DrawSocialGreetOriginal(widget);
		return;
	}
	// Render the normal greeting variant, even if this slot was selected for
	// an errand/romance. Restore the widget and texture immediately afterward.
	auto& alternate = *reinterpret_cast<uint8_t*>(widget + 0x40);
	const uint8_t savedAlternate = alternate;
	alternate = 0;
	auto& flirt = *reinterpret_cast<uintptr_t*>(modulebase + 0x866EF0);
	const uintptr_t savedFlirt = flirt;
	const uintptr_t wave = *reinterpret_cast<uintptr_t*>(modulebase + 0x866E8C);
	if (wave)
		flirt = wave;
	DrawSocialGreetOriginal(widget);
	flirt = savedFlirt;
	alternate = savedAlternate;
}

void __fastcall hooks::DrawSocialKiss(uintptr_t widget, void*) noexcept
{
	DllCallbackScope callbackScope;
	if (HideNativeAdultRomanticHud())
	{
		// Preserve this widget's layout and availability. Calling the greet
		// renderer on a kiss widget interprets unrelated data as the errands flag.
		auto& kiss = *reinterpret_cast<uintptr_t*>(modulebase + 0x866EF8);
		const uintptr_t saved = kiss;
		const uintptr_t wave = *reinterpret_cast<uintptr_t*>(modulebase + 0x866E8C);
		if (wave) kiss = wave;
		DrawSocialKissOriginal(widget);
		kiss = saved;
		return;
	}
	DrawSocialKissOriginal(widget);
}

void __fastcall hooks::DrawSocialFlirt(uintptr_t widget, void*) noexcept
{
	DllCallbackScope callbackScope;
	if (!HideNativeAdultRomanticHud())
	{
		DrawSocialFlirtOriginal(widget);
		return;
	}
	auto& heart = *reinterpret_cast<uintptr_t*>(modulebase + 0x866EF4);
	const uintptr_t saved = heart;
	const uintptr_t wave = *reinterpret_cast<uintptr_t*>(modulebase + 0x866E8C);
	if (wave) heart = wave;
	DrawSocialFlirtOriginal(widget);
	heart = saved;
}

uint32_t __fastcall hooks::IsCombatTargetEligible(uintptr_t ped, void*, uintptr_t target,
	uint32_t mode, uint8_t checkDistance, uint8_t checkDead) noexcept
{
	DllCallbackScope callbackScope;
	ScopedAuthorityPerception perception(ped);
	return IsCombatTargetEligibleOriginal(ped, target, mode, checkDistance, checkDead);
}

void __fastcall hooks::AddPunishment(uintptr_t ped, void*, int points) noexcept
{
	DllCallbackScope callbackScope;
	// CrimeManager_ApplyCrimeEvent normally exempts native categories 0/7/8.
	// Player-directed dialogue tasks bypass that manager and add points
	// directly, so cover that native entry too without blocking NPC crime.
	if (!NativePlayerIsAuthority(ped))
		AddPunishmentOriginal(ped, points);
}

void __fastcall hooks::UpdateSchoolViolations(uintptr_t manager, void*) noexcept
{
	DllCallbackScope callbackScope;
	const uintptr_t player = *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8);
	if (dllUnloading.load(std::memory_order_acquire) || !player)
	{
		UpdateSchoolViolationsOriginal(manager);
		return;
	}
	const uint16_t model = *reinterpret_cast<uint16_t*>(player + 0x10E);
	const uintptr_t info = model ? reinterpret_cast<const uintptr_t*>(modulebase + 0x867738)[model] : 0;
	const int nativeType = info ? *reinterpret_cast<const int*>(info + 0x4C) : 13;
	// The native update exempts types 0/7/8 and restricts school violations
	// to student types 1..6, 11, 13. Read the appearance's native category,
	// independently of the retained-controls checkbox. Animals and students
	// keep the original player path.
	if (nativeType != 0 && nativeType != 7 && nativeType != 8 && nativeType != 9 && nativeType != 10)
	{
		UpdateSchoolViolationsOriginal(manager);
		return;
	}
	auto& type = *reinterpret_cast<int*>(player + 0x1310);
	const int playerType = type;
	// Clear stale school flags: the native authority early return does not
	// clear violations left over from Jimmy. Preserve unrelated crime points.
	for (size_t offset : { 0x14AC, 0x14B0, 0x14B4, 0x154C })
		*reinterpret_cast<int*>(player + offset) = 0;
	if (NativePlayerIsAuthority(player) && *reinterpret_cast<int*>(player + 0x1D40) > 0)
	{
		using ClearPunishmentFn = void(__thiscall*)(uintptr_t);
		reinterpret_cast<ClearPunishmentFn>(modulebase + 0x9A840)(player);
	}
	// Only this synchronous school-rule update sees the native category.
	// Restore the controlled-player type before gameplay/input resumes.
	type = nativeType;
	UpdateSchoolViolationsOriginal(manager);
	type = playerType;
}

void __fastcall hooks::CreateModelInstance(uintptr_t entity, void*, uint32_t flags, uint32_t options)
{
	DllCallbackScope callbackScope;
	CreateModelInstanceOriginal(entity, flags, options);
	const uint16_t model = jimmySpeechAppearanceModel.load(std::memory_order_acquire);
	if (!dllUnloading.load(std::memory_order_acquire) && model && entity &&
		entity == *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) &&
		*reinterpret_cast<uint16_t*>(entity + 0x10E) == model)
	{
		// Appearance-only swaps recreate the clump without CPed_SetModelAndTraits'
		// limb rebinding. Never keep pointers into the previous clump: recycled
		// allocations can turn Jimmy's old hand pointers into the new model's legs.
		RefreshRetainedModelSkeleton(entity, model);
		TrainerLog::Write("Retained model recovery: refreshed recreated skeleton for model=%u.", model);
	}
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
		{
			QueueJimmyClothingRecompose(player);
			return;
		}
	}

	// NPC swaps postpone clothing composition, but clothing theft still changes
	// the selected parts. A refresh alone operates on the old assembled model.
	// Replay the full native composition only at this resource-ready callback,
	// after Jimmy's geometry has been restored; then run the normal refresh.
	if (player && player == mainPlayer &&
		pendingJimmyClothingPlayer.load(std::memory_order_acquire) == player &&
		clothingSystem && *reinterpret_cast<uintptr_t*>(clothingSystem))
	{
		TrainerLog::Write("Clothing recovery: composing pending outfit on Jimmy before refresh.");
		pendingJimmyClothingPlayer.store(0, std::memory_order_release);
		PlayerClothingComposeOriginal(clothingSystem, player);
	}
	PlayerClothingRebuildOriginal(clothingSystem, player);
	if (player && player == unloadRestorePlayer.load(std::memory_order_acquire) &&
		*reinterpret_cast<uint16_t*>(player + 0x10E) == 0)
	{
		unloadClothingRebuilt.store(true, std::memory_order_release);
		TrainerLog::Write("Unload: Jimmy clothing rebuild returned successfully.");
	}
}

void __fastcall hooks::PlayerClothingCompose(
	void* clothingSystem, void*, uintptr_t player) noexcept
{
	DllCallbackScope callbackScope;
	// This alternate compositor replaces the shared model-info clump. Sleeping
	// and clothing changes must not install Jimmy's parts into an NPC model.
	if (player && player == *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) &&
		*reinterpret_cast<uint16_t*>(player + 0x10E) != 0)
	{
		QueueJimmyClothingRecompose(player);
		return;
	}
	PlayerClothingComposeOriginal(clothingSystem, player);
	if (player && player == *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) &&
		clothingSystem && *reinterpret_cast<uintptr_t*>(clothingSystem))
		pendingJimmyClothingPlayer.store(0, std::memory_order_release);
	if (player && player == unloadRestorePlayer.load(std::memory_order_acquire) &&
		*reinterpret_cast<uint16_t*>(player + 0x10E) == 0)
		hooks::unloadClothingRebuilt.store(true, std::memory_order_release);
}

void hooks::QueueJimmyClothingRecompose(uintptr_t player) noexcept
{
	const uintptr_t previous = pendingJimmyClothingPlayer.exchange(player, std::memory_order_acq_rel);
	if (player && previous != player)
		TrainerLog::Write("Clothing recovery: postponed modular outfit update for player=%p.",
			reinterpret_cast<void*>(player));
}

namespace
{
	void ApplyRatLocomotionRootMotion(uintptr_t ped) noexcept
	{
		if (dllUnloading.load(std::memory_order_acquire) || !ped ||
			ped != *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8) ||
			*reinterpret_cast<uint16_t*>(ped + 0x10E) != 136)
			return;
		const uintptr_t actions = *reinterpret_cast<uintptr_t*>(ped + 0x2E0);
		if (!actions || *reinterpret_cast<float*>(actions + 0x1C) <= 0.10f)
			return;
		const bool retainedRat = hooks::jimmySpeechAppearanceModel.load(std::memory_order_acquire) == 136;
		if (retainedRat)
		{
			// Jimmy spawns locomotion separately, leaving primary context +18 null.
			// Require his default branch and grounded flag; jump/attack/script nodes
			// must keep their own motion. The cache is refreshed on each Rat swap.
			if (!(*reinterpret_cast<uint8_t*>(ped + 0x1BC) & 2) ||
				!InNativeBranch(*reinterpret_cast<uintptr_t*>(actions + 0x268),
					ratRetainedDefaultNode.load(std::memory_order_acquire)))
				return;
		}
		else
		{
			const uintptr_t animation = *reinterpret_cast<uintptr_t*>(actions + 0x318);
			if (!animation || *reinterpret_cast<uintptr_t*>(animation) != modulebase + 0x54D2F8)
				return;
			const uintptr_t clip = *reinterpret_cast<uintptr_t*>(animation + 0x18);
			if (!clip || *reinterpret_cast<uint32_t*>(clip + 0x14) != 0x11DDC625)
				return;
		}
		const float rootX = *reinterpret_cast<float*>(ped + 0x1720);
		const float rootY = *reinterpret_cast<float*>(ped + 0x1724);
		if (!std::isfinite(rootX) || !std::isfinite(rootY) ||
			std::fabs(rootX) > 0.000001f || std::fabs(rootY) > 0.000001f)
			return;
		const uintptr_t locomotion = *reinterpret_cast<uintptr_t*>(actions + 0x314);
		if (!locomotion)
			return;
		const float speed = *reinterpret_cast<float*>(locomotion + 0x1C);
		const float x = *reinterpret_cast<float*>(locomotion + 0x24);
		const float y = *reinterpret_cast<float*>(locomotion + 0x28);
		const float length = std::hypot(x, y);
		if (!std::isfinite(speed) || speed <= 0.0f || !std::isfinite(length) || length < 0.001f)
			return;
		const float dt = *reinterpret_cast<float*>(modulebase + 0x81A9A4);
		const float secondsPerStep = *reinterpret_cast<float*>(modulebase + 0x614A54);
		const float heading = *reinterpret_cast<float*>(ped + 0x1700);
		if (!std::isfinite(dt) || dt <= 0.0f || !std::isfinite(secondsPerStep) ||
			secondsPerStep <= 0.0f || !std::isfinite(heading) ||
			*reinterpret_cast<int*>(ped + 0x1334) == 0)
			return;
		// CPed_RefreshPreviousMotionVelocity (004733B0) overwrites velocity from
		// this local-space root delta using heading +1700 and the frame timestep.
		// Supply the missing delta here so the original integrator consumes it in
		// both its translation and turn branches. Leave Z and animation rate alone.
		// CTimer_Update (0045B960) normalizes dt by A14A54 (0.02 seconds).
		// Locomotion speed is in world units/second, not units/normalized step.
		const float seconds = dt * secondsPerStep;
		const float dx = speed * (x / length) * seconds;
		const float dy = speed * (y / length) * seconds;
		const float cosine = std::cos(heading);
		const float sine = std::sin(heading);
		*reinterpret_cast<float*>(ped + 0x1720) = cosine * dx + sine * dy;
		*reinterpret_cast<float*>(ped + 0x1724) = cosine * dy - sine * dx;
	}

	void RefillSwappedPlayerStamina(uintptr_t ped) noexcept
	{
		if (dllUnloading.load(std::memory_order_acquire) || !ped ||
			ped != *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8))
			return;
		const int16_t model = *reinterpret_cast<int16_t*>(ped + 0x10E);
		if (model <= 0)
			return;
		// Use the native maximum, with Jimmy's capacity as a floor for models
		// whose NPC stamina is zero/too small for PlayerAI's sprint conditions.
		// Do not change the shared stat definition or any other ped's resource.
		const auto models = reinterpret_cast<const uintptr_t*>(modulebase + 0x867738);
		float maximum = 0.0f;
		for (const int id : { 0, static_cast<int>(model) })
		{
			const uintptr_t info = models[id];
			const uintptr_t stats = info ? *reinterpret_cast<uintptr_t*>(info + 0x54) : 0;
			if (stats)
				maximum = (std::max)(maximum, static_cast<float>(*reinterpret_cast<int*>(stats + 0x5C)));
		}
		if (maximum > 0.0f)
			*reinterpret_cast<float*>(ped + 0x18D0) = maximum;
	}
}

void __fastcall hooks::IntegratePedMotion(uintptr_t ped, void*) noexcept
{
	DllCallbackScope callbackScope;
	ApplyRatLocomotionRootMotion(ped);
	Flight::IntegratePlayerMotion(ped, IntegratePedMotionOriginal);
}

uint32_t __fastcall hooks::InitializeHeldWeapon(uintptr_t task, void*, uintptr_t controller) noexcept
{
	DllCallbackScope callbackScope;
	if (KeepRatPlayerUnarmed(controller ? *reinterpret_cast<uintptr_t*>(controller + 8) : 0))
	{
		// Preserve the task's normal context bookkeeping and successful completion,
		// but do not create or attach a human weapon to Rat's skeleton.
		*reinterpret_cast<uintptr_t*>(task + 0x24) = controller;
		return 1;
	}
	return InitializeHeldWeaponOriginal(task, controller);
}

void __fastcall hooks::UpdateStamina(uintptr_t ped, void*) noexcept
{
	DllCallbackScope callbackScope;
	UpdateStaminaOriginal(ped);
	RefillSwappedPlayerStamina(ped);
}

void __fastcall hooks::AdjustStamina(uintptr_t ped, void*, float delta) noexcept
{
	DllCallbackScope callbackScope;
	AdjustStaminaOriginal(ped, delta);
	RefillSwappedPlayerStamina(ped);
}

uint32_t* __fastcall hooks::BuildSpeechEvent(
	void* manager, void*, uint32_t* eventData, uint32_t eventId,
	uint32_t commentId, uintptr_t speaker, uintptr_t callback,
	uint32_t flags1, uint32_t flags2, uint32_t flags3,
	uint32_t flags4, uint32_t flags5) noexcept
{
	DllCallbackScope callbackScope;
	return RoutePlayerSpeech(manager, speaker, eventData, eventId, [&](uint32_t speechEvent) noexcept {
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
	return RoutePlayerSpeech(manager, speaker, eventData, eventId, [&](uint32_t speechEvent) noexcept {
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
	return RoutePlayerSpeech(manager, speaker, eventData, eventId, [&](uint32_t speechEvent) noexcept {
		return BuildSpatialSpeechEventOriginal(manager, eventData, speaker,
			speechEvent, commentId, flags1, flags2, flags3, flags4, flags5, flags6,
			position);
	});
}
