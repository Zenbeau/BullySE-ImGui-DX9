#include "CreatePed.h"
#include "gui.h"
#include "TrainerLog.h"
#include <cstring>
#include <mutex>
#include <vector>

namespace
{
// PED Create
typedef int(__cdecl* _PED_Create)(int a1, int modelID, float x, float y, float z, float facing);  // facing in radians -3.14 to 3.14
_PED_Create PED_Create;

typedef uintptr_t(__cdecl* _Resolve_PED_Handle)(int pedHandle, int expectedType);
_Resolve_PED_Handle Resolve_PED_Handle;

typedef void(__thiscall* _Delete_Ped)(uintptr_t ped_handle, bool a2);
_Delete_Ped Delete_Ped;

// Converts a script-created ped (type 2) into a population-owned ambient ped
// (type 1), including controller replacement and population bookkeeping.
typedef void(__thiscall* _Make_PED_Ambient)(uintptr_t pedestrian, int pedType, bool releaseModelResource, bool refreshPopulationHandle);
_Make_PED_Ambient Make_PED_Ambient;

// CPed_SetPopulationMode (Bully.exe+771F0) mistakes any matching model
// for the player and rejects the ambient transition. Keep the NPC's native
// identity intact; present Jimmy only for the synchronous wrapper call.
class ScopedAmbientPlayerModel
{
	uint16_t* playerModel = nullptr;
	uint16_t savedModel = 0;
public:
	explicit ScopedAmbientPlayerModel(uintptr_t pedestrian) noexcept
	{
		const uintptr_t player = *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8);
		if (!pedestrian || !player || pedestrian == player)
			return;
		auto& model = *reinterpret_cast<uint16_t*>(player + 0x10E);
		if (model && model == *reinterpret_cast<uint16_t*>(pedestrian + 0x10E))
		{
			playerModel = &model;
			savedModel = model;
			model = 0;
		}
	}
	~ScopedAmbientPlayerModel() noexcept
	{
		if (playerModel)
			*playerModel = savedModel;
	}
	ScopedAmbientPlayerModel(const ScopedAmbientPlayerModel&) = delete;
	ScopedAmbientPlayerModel& operator=(const ScopedAmbientPlayerModel&) = delete;
};

void ActivateCreatedPedAmbient(uintptr_t pedestrian)
{
	if (!pedestrian || pedestrian == *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8))
		return;
	{
		ScopedAmbientPlayerModel playerIdentity(pedestrian);
		Make_PED_Ambient(pedestrian, 1, true, true);
	}
	TrainerLog::Write("Create Ped: ambient activation; model=%u mode=%u.",
		*reinterpret_cast<uint16_t*>(pedestrian + 0x10E),
		*reinterpret_cast<uint8_t*>(pedestrian + 0x1570));
}

typedef void(__cdecl* _Set_Ped_Active)(uintptr_t entityState, int active);
_Set_Ped_Active Set_Ped_Active;


// Native instance identifiers distinguish a new ped reusing an old pool slot.
struct CreatedPedSpeechIdentity
{
	uintptr_t ped;
	uint32_t instance;
	uint16_t model;
};
std::mutex createdSpeechMutex;
std::vector<CreatedPedSpeechIdentity> createdSpeechPeds;

void RegisterCreatedPedSpeech(uintptr_t ped)
{
	const CreatedPedSpeechIdentity identity{ ped,
		*reinterpret_cast<uint32_t*>(ped + 0x1D2C),
		*reinterpret_cast<uint16_t*>(ped + 0x10E) };
	std::lock_guard<std::mutex> lock(createdSpeechMutex);
	for (auto& registered : createdSpeechPeds)
		if (registered.ped == ped)
		{
			registered = identity;
			return;
		}
	createdSpeechPeds.push_back(identity);
}

// These references belong to created NPCs, independently of player swaps.
struct SpawnAnimationReference
{
	const char* name;
	uintptr_t owner = 0;
	int localId = 0;
};
SpawnAnimationReference spawnAnimations[] = {
	{ "G_Striker" }, { "F_Greas" },
	{ "DO_Striker" }, { "DO_StrikeCombo" }, { "F_Douts" },
	{ "B_Striker" }, { "NPC_Mascot" }, { "Russell" }, { "J_Striker" }
};

bool EnsureSpawnAnimations(PEDS model)
{
	const uintptr_t info = *reinterpret_cast<uintptr_t*>(modulebase + 0x867738 + static_cast<int>(model) * 4);
	const char* tree = info ? *reinterpret_cast<const char**>(info + 0x64) : nullptr;
	const bool greaser = tree && (std::strcmp(tree, "/Global/G_Striker_A") == 0 ||
		std::strcmp(tree, "/Global/G_Johnny") == 0);
	const bool townie = tree && std::strcmp(tree, "/Global/DO_Striker_A") == 0;
	const bool bully = tree && std::strcmp(tree, "/Global/B_Striker_A") == 0;
	const bool mascot = tree && std::strcmp(tree, "/Global/J_Mascot") == 0;
	if (!greaser && !townie && !bully && !mascot)
		return true;
	using FindGroupFn = int(__cdecl*)(const char*);
	using OwnerFn = uintptr_t(__cdecl*)(int, int*);
	using StreamingInfoFn = uintptr_t(__cdecl*)(int);
	using RequestFn = void(__cdecl*)(int, int);
	using RetainFn = uint32_t(__stdcall*)(uintptr_t, int);
	using ReleaseFn = uint32_t(__stdcall*)(uintptr_t, int, int);
	const auto findGroup = reinterpret_cast<FindGroupFn>(modulebase + 0x12DAD0);
	const auto getOwner = reinterpret_cast<OwnerFn>(modulebase + 0x12DB50);
	const auto streamingInfo = reinterpret_cast<StreamingInfoFn>(modulebase + 0x12DD30);
	const auto request = reinterpret_cast<RequestFn>(modulebase + 0x132020);
	const auto retain = reinterpret_cast<RetainFn>(modulebase + 0x2BD010);
	const auto release = reinterpret_cast<ReleaseFn>(modulebase + 0x2BD030);
	constexpr int groupCount = sizeof(spawnAnimations) / sizeof(spawnAnimations[0]);
	// Mascot's basic strikes use B_Striker, its own headbutt uses NPC_Mascot,
	// and the shared charge/reaction clips belong to Russell and J_Striker.
	const bool required[groupCount] = { greaser, greaser, townie, townie, townie,
		bully || mascot, mascot, mascot, mascot };
	int ids[groupCount] = {};
	bool acquired[groupCount] = {};
	for (int i = 0; i < groupCount; ++i)
	{
		if (!required[i])
			continue;
		ids[i] = findGroup(spawnAnimations[i].name);
		if (ids[i] < 0)
			return false;
		request(ids[i], 4);
	}
	Load_All_Requested_Models(false);
	for (int i = 0; i < groupCount; ++i)
	{
		if (!required[i])
			continue;
		auto& group = spawnAnimations[i];
		const uintptr_t state = streamingInfo(ids[i]);
		int localId = 0;
		const uintptr_t owner = getOwner(ids[i], &localId);
		if (!state || *reinterpret_cast<uint8_t*>(state + 4) != 1 || !owner ||
			(!group.owner && retain(owner, localId) != 0))
		{
			for (int j = 0; j < i; ++j)
				if (acquired[j])
				{
					release(spawnAnimations[j].owner, spawnAnimations[j].localId, 0);
					spawnAnimations[j].owner = 0;
				}
			return false;
		}
		if (!group.owner)
		{
			group.owner = owner;
			group.localId = localId;
			acquired[i] = true;
		}
	}
	return true;
}

}

void CreatePed::Initialize()
{
	PED_Create = (_PED_Create)(modulebase + 0x1D04C0);
	Resolve_PED_Handle = (_Resolve_PED_Handle)(modulebase + 0x1C7380);
	Delete_Ped = (_Delete_Ped)(modulebase + 0x6E110);
	Make_PED_Ambient = (_Make_PED_Ambient)(modulebase + 0x7B7E0);
	Set_Ped_Active = (_Set_Ped_Active)(modulebase + 0x1F2B00);
	
}

bool CreatePed::IsCreatedPedSpeaker(uintptr_t speaker) noexcept
{
	if (!speaker || speaker == *reinterpret_cast<uintptr_t*>(modulebase + 0x81AEA8))
		return false;
	std::lock_guard<std::mutex> lock(createdSpeechMutex);
	for (const auto& registered : createdSpeechPeds)
		if (registered.ped == speaker)
			return registered.instance == *reinterpret_cast<uint32_t*>(speaker + 0x1D2C) &&
				registered.model == *reinterpret_cast<uint16_t*>(speaker + 0x10E);
	return false;
}

void CreatePed::ReleaseResources() noexcept
{
	{
		std::lock_guard<std::mutex> lock(createdSpeechMutex);
		createdSpeechPeds.clear();
	}
	using ReleaseFn = uint32_t(__stdcall*)(uintptr_t, int, int);
	const auto release = reinterpret_cast<ReleaseFn>(modulebase + 0x2BD030);
	for (auto& group : spawnAnimations)
	{
		// NPCs can outlive the trainer; drop our reference without evicting clips.
		if (group.owner)
			release(group.owner, group.localId, 1);
		group.owner = 0;
	}
}

void Destroy_All_Peds()
{
	DWORD pedpool = *(DWORD*)(modulebase + 0x80F5F0);
	DWORD pedp_start = *(DWORD*)(pedpool);
	DWORD pedexists = *(DWORD*)(pedpool + 0x4);
	int poolsize = *(int*)(pedpool + 0x8);
	int csize = *(int*)(pedpool + 0xC);
	for (int i = 0; i < poolsize - 1; ++i)
	{
		DWORD ped = (pedp_start + i * csize);
		if (!(*(BYTE*)(pedexists + i) &= 0x80) && ped != *(DWORD*)(modulebase + 0x81AEA8))
		{
			Delete_Ped(ped, true);
		}
	}
}

bool Can_Spawn_Ped()
{
	int counter = 1;
	DWORD pedpool = *(DWORD*)(modulebase + 0x80F5F0);
	DWORD pedexists = *(DWORD*)(pedpool + 0x4);
	int poolsize = *(int*)(pedpool + 0x8);

	for (int i = 0; i < poolsize; ++i)
	{
		if ((*(BYTE*)(pedexists + i) & 0x80) == 0) {
			counter++;
		}
	}

	// If all slots are occupied, return false
	if (counter >= poolsize)
		return false;

	return true;
}


void Spawn_PED(PEDS ped)
{
	// Jimmy's regular player model is selectable for swapping, but cannot be spawned.
	if (ped == PEDS::PLAYER)
		return;

	DWORD playerX_ptr = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });
	DWORD playerY_ptr = mem::FindAddress(modulebase + 0x82AA68, { 0x34 });
	DWORD playerZ_ptr = mem::FindAddress(modulebase + 0x82AA68, { 0x38 });
	
	float VectorX = *(float*)(uintptr_t)(viewAngles2 + 0xCC + 0x4);
	float VectorY = *(float*)(uintptr_t)(viewAngles2 + 0xCC + 0x8);

	if (playerX_ptr && playerY_ptr && playerZ_ptr && viewAngles2)
	{
		float playerX = *(float*)playerX_ptr + (VectorX * -1.0f * 2.0f);
		float playerY = *(float*)playerY_ptr + (VectorY * -1.0f * 2.0f);
		float playerZ = *(float*)playerZ_ptr;
		
		if (Can_Spawn_Ped())
		{
			if (!EnsureSpawnAnimations(ped))
			{
				TrainerLog::Write("Create Ped: combat animation dependencies failed; model=%u.", static_cast<unsigned>(ped));
				return;
			}
			TrainerLog::Write("Create Ped: combat animation dependencies ready; model=%u.", static_cast<unsigned>(ped));
			uintptr_t pedestrian = Resolve_PED_Handle(PED_Create(0, ped, playerX, playerY, playerZ, -1.00f), 2);
			if (pedestrian)
			{
				*(DWORD*)(pedestrian + 0x1338) = 0;
				Set_Ped_Active(*(uintptr_t*)(pedestrian + 0x18), 1);
				ActivateCreatedPedAmbient(pedestrian);
				RegisterCreatedPedSpeech(pedestrian);
			}
		}
	}
}


#include "../ext/imgui/imgui.h"
#include <vector>
#include <limits>
#include <algorithm>

namespace
{
enum SpawnPedCategory
{
	SpawnAllPeds,
	SpawnStudents,
	SpawnBullies,
	SpawnPreppies,
	SpawnGreasers,
	SpawnNerds,
	SpawnJocks,
	SpawnTownies,
	SpawnPrefects,
	SpawnTeachers,
	SpawnCops,
	SpawnShopkeepers,
	SpawnTownsfolk,
	SpawnMiscellaneous,
};

struct SpawnPedChoice
{
	int model;
	const char* name;
	int category;
};

struct PedPickerState
{
	int category = SpawnAllPeds;
	std::vector<int> selections;
	std::vector<ImGuiTextFilter> filters;

	explicit PedPickerState(int categoryCount)
		: selections(categoryCount, -1), filters(categoryCount) {}
};

static int DrawPedPicker(const char* pickerId, PedPickerState& state,
	const SpawnPedChoice* choices, int choiceCount,
	const char* const* categories, int categoryCount, const char* searchLabel, float scale)
{
	int& category = state.category;

	ImGui::PushID(pickerId);
	ImGui::SetNextItemWidth(450.0f * scale);
	if (ImGui::BeginCombo("Ped Category", categories[category]))
	{
		if (ImGui::IsWindowAppearing())
			ImGui::SetScrollY(0.0f);
		for (int i = 0; i < categoryCount; ++i)
			if (ImGui::Selectable(categories[i], category == i))
				category = i;
		ImGui::EndCombo();
	}

	int categoryEntryCount = 0;
	for (int i = 0; i < choiceCount; ++i)
		if (category == SpawnAllPeds || choices[i].category == category)
			++categoryEntryCount;
	ImGui::SameLine(0.0f, ImGui::CalcTextSize("    ").x);
	ImGui::TextDisabled("Entries: %d", categoryEntryCount);

	int& selected = state.selections[category];
	if (selected < 0)
	{
		for (int i = 0; i < choiceCount; ++i)
		{
			if (category == SpawnAllPeds || choices[i].category == category)
			{
				selected = i;
				break;
			}
		}
	}

	ImGuiTextFilter& filter = state.filters[category];
	const float listHeight = ImGui::GetTextLineHeightWithSpacing() * 6.0f;
	const ImGuiStyle& style = ImGui::GetStyle();
	const float popupHeight = listHeight + ImGui::GetFrameHeightWithSpacing()
		+ style.ItemSpacing.y * 2.0f + 1.0f + style.WindowPadding.y * 2.0f;
	ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, popupHeight),
		ImVec2((std::numeric_limits<float>::max)(), popupHeight));
	ImGui::SetNextItemWidth(450.0f * scale);
	if (ImGui::BeginCombo("Select an option", selected >= 0 ? choices[selected].name : ""))
	{
		const bool justOpened = ImGui::IsWindowAppearing();
		if (justOpened)
		{
			ImGui::SetScrollY(0.0f);
			// A controller can navigate directly into the list without activating text editing.
			if (!ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown))
				ImGui::SetKeyboardFocusHere();
		}
		ImGui::SetNextItemWidth(350.0f * scale);
		const bool searchChanged = ImGui::InputText(searchLabel, filter.InputBuf, IM_ARRAYSIZE(filter.InputBuf));
		if (justOpened)
			ImGui::SetItemDefaultFocus();
		if (searchChanged)
			filter.Build();
		ImGui::Separator();

		// Keep the search outside the scrolling list so it is always visible.
		ImGui::PushID(category);
		if (ImGui::BeginChild("PedList", ImVec2(0.0f, listHeight)))
		{
			if (justOpened || searchChanged)
				ImGui::SetScrollY(0.0f);
			bool anyMatches = false;
			for (int i = 0; i < choiceCount; ++i)
			{
				if ((category != SpawnAllPeds && choices[i].category != category)
					|| !filter.PassFilter(choices[i].name))
					continue;
				anyMatches = true;
				ImGui::PushID(i);
				if (ImGui::Selectable(choices[i].name, selected == i))
				{
					selected = i;
					ImGui::CloseCurrentPopup();
				}
				ImGui::PopID();
			}
			if (!anyMatches)
				ImGui::TextDisabled("No matching peds");
		}
		ImGui::EndChild();
		ImGui::PopID();
		ImGui::EndCombo();
	}
	ImGui::PopID();
	return selected >= 0 ? choices[selected].model : 0;
}

static const char* const SpawnPedCategories[] = {
	"All Peds", "Students", "Bullies", "Preppies", "Greasers", "Nerds", "Jocks", "Townies", "Prefects", "Teachers", "Cops", "Shopkeepers", "Townsfolk", "Miscellaneous"
};

static const SpawnPedChoice SpawnPedChoices[] = {
	{ PEDS::ZOE, "Zoe", SpawnStudents },
	{ PEDS::ANGIE, "Angie", SpawnStudents },
	{ PEDS::SHELDON, "Sheldon", SpawnStudents },
	{ PEDS::CHRISTY, "Christy", SpawnStudents },
	{ PEDS::GLORIA, "Gloria", SpawnStudents },
	{ PEDS::PEDRO, "Pedro", SpawnStudents },
	{ PEDS::CONSTANTINOS, "Constantinos", SpawnStudents },
	{ PEDS::RAY, "Ray", SpawnStudents },
	{ PEDS::IVAN, "Ivan", SpawnStudents },
	{ PEDS::TREVOR, "Trevor", SpawnStudents },
	{ PEDS::EUNICE, "Eunice", SpawnStudents },
	{ PEDS::CHRISTY_2, "Christy 2", SpawnStudents },
	{ PEDS::JIMMY, "Jimmy Wrestling", SpawnStudents },
	{ PEDS::GARY, "Gary", SpawnStudents },
	{ PEDS::PETER, "Peter", SpawnStudents },
	{ PEDS::MELODY, "Melody", SpawnStudents },
	{ PEDS::KAREN, "Karen", SpawnStudents },
	{ PEDS::GORDON, "Gordon", SpawnStudents },
	{ PEDS::LANCE, "Lance", SpawnStudents },
	{ PEDS::PEDRO_2, "Pedro 2", SpawnStudents },
	{ PEDS::GARY_2, "Gary 2", SpawnStudents },
	{ PEDS::PETER_2, "Peter 2", SpawnStudents },
	{ PEDS::ANGIE_2, "Angie 2", SpawnStudents },
	{ PEDS::GORDON_2, "Gordon 2", SpawnStudents },
	{ PEDS::TREVOR_2, "Trevor 2", SpawnStudents },
	{ PEDS::VANCE_2, "Vance 2", SpawnStudents },
	{ PEDS::ANGIE_3, "Angie 3", SpawnStudents },
	{ PEDS::CHRISTY_3, "Christy 3", SpawnStudents },
	{ PEDS::LIGHTNING, "Lightning", SpawnStudents },
	{ PEDS::ZEKE, "Zeke", SpawnStudents },
	{ PEDS::SHELDON_2, "Sheldon 2", SpawnStudents },
	{ PEDS::PEDRO_3, "Pedro 3", SpawnStudents },
	{ PEDS::IVAN_3, "Ivan 3", SpawnStudents },
	{ PEDS::TREVOR_3, "Trevor 3", SpawnStudents },
	{ PEDS::CONSTANTINOS_2, "Constantinos 2", SpawnStudents },
	{ PEDS::TEMP_3, "Elf F", SpawnStudents },
	{ PEDS::TEMP_4, "Elf M", SpawnStudents },
	{ PEDS::PETER_3, "Peter 3", SpawnStudents },
	{ PEDS::EUNICE_2, "Eunice 2", SpawnStudents },
	{ PEDS::MELODY_2, "Melody 2", SpawnStudents },
	{ PEDS::PEDRO_4, "Pedro 4", SpawnStudents },
	{ PEDS::RUSSELL, "Russell", SpawnBullies },
	{ PEDS::TRENT, "Trent", SpawnBullies },
	{ PEDS::DAVIS, "Davis", SpawnBullies },
	{ PEDS::TROY, "Troy", SpawnBullies },
	{ PEDS::BOB, "Bob", SpawnBullies },
	{ PEDS::ETHAN, "Ethan", SpawnBullies },
	{ PEDS::WADE, "Wade", SpawnBullies },
	{ PEDS::TOM, "Tom", SpawnBullies },
	{ PEDS::IVAN_2, "Ivan 2", SpawnBullies },
	{ PEDS::RUSSELL_2, "Russell 2", SpawnBullies },
	{ PEDS::GORD, "Gord", SpawnPreppies },
	{ PEDS::TAD, "Tad", SpawnPreppies },
	{ PEDS::CHAD, "Chad", SpawnPreppies },
	{ PEDS::BIF, "Bif", SpawnPreppies },
	{ PEDS::JUSTIN, "Justin", SpawnPreppies },
	{ PEDS::BRYCE, "Bryce", SpawnPreppies },
	{ PEDS::BRYCE_2, "Bryce 2", SpawnPreppies },
	{ PEDS::DARBY, "Darby", SpawnPreppies },
	{ PEDS::PINKY, "Pinky", SpawnPreppies },
	{ PEDS::PARKER, "Parker", SpawnPreppies },
	{ PEDS::PINKY_2, "Pinky 2", SpawnPreppies },
	{ PEDS::CHAD_2, "Chad 2", SpawnPreppies },
	{ PEDS::JUSTIN_2, "Justin 2", SpawnPreppies },
	{ PEDS::PARKER_2, "Parker 2", SpawnPreppies },
	{ PEDS::BIF_2, "Bif 2", SpawnPreppies },
	{ PEDS::PARKER_3, "Parker 3", SpawnPreppies },
	{ PEDS::PINKY_3, "Pinky 3", SpawnPreppies },
	{ PEDS::BIF_3, "Bif 3", SpawnPreppies },
	{ PEDS::PINKY_4, "Pinky 4", SpawnPreppies },
	{ PEDS::TAD_2, "Tad 2", SpawnPreppies },
	{ PEDS::BRYCE_3, "Bryce 3", SpawnPreppies },
	{ PEDS::JUSTIN_3, "Justin 3", SpawnPreppies },
	{ PEDS::PINKY_5, "Pinky 5", SpawnPreppies },
	{ PEDS::PARKER_4, "Parker 4", SpawnPreppies },
	{ PEDS::JUSTIN_4, "Justin 4", SpawnPreppies },
	{ PEDS::TAD_3, "Tad 3", SpawnPreppies },
	{ PEDS::GORD_2, "Gord 2", SpawnPreppies },
	{ PEDS::DARBY_2, "Darby 2", SpawnPreppies },
	{ PEDS::BRYCE_4, "Bryce 4", SpawnPreppies },
	{ PEDS::BRYCE_5, "Bryce 5", SpawnPreppies },
	{ PEDS::CHAD_3, "Chad 3", SpawnPreppies },
	{ PEDS::CHAD_4, "Chad 4", SpawnPreppies },
	{ PEDS::BIF_4, "Bif 4", SpawnPreppies },
	{ PEDS::JUSTIN_5, "Justin 5", SpawnPreppies },
	{ PEDS::JUSTIN_6, "Justin 6", SpawnPreppies },
	{ PEDS::PARKER_5, "Parker 5", SpawnPreppies },
	{ PEDS::PARKER_6, "Parker 6", SpawnPreppies },
	{ PEDS::PEANUT, "Peanut", SpawnGreasers },
	{ PEDS::HAL, "Hal", SpawnGreasers },
	{ PEDS::JOHNNY, "Johnny", SpawnGreasers },
	{ PEDS::LEFTY, "Lefty", SpawnGreasers },
	{ PEDS::LOLA, "Lola", SpawnGreasers },
	{ PEDS::LUCKY, "Lucky", SpawnGreasers },
	{ PEDS::VANCE, "Vance", SpawnGreasers },
	{ PEDS::RICKY, "Ricky", SpawnGreasers },
	{ PEDS::NORTON, "Norton", SpawnGreasers },
	{ PEDS::LOLA_2, "Lola 2", SpawnGreasers },
	{ PEDS::LUCKY_2, "Lucky 2", SpawnGreasers },
	{ PEDS::HAL_2, "Hal 2", SpawnGreasers },
	{ PEDS::NORTON_2, "Norton 2", SpawnGreasers },
	{ PEDS::PEANUT_2, "Peanut 2", SpawnGreasers },
	{ PEDS::VANCE_3, "Vance 3", SpawnGreasers },
	{ PEDS::JOHNNY_2, "Johnny 2", SpawnGreasers },
	{ PEDS::BEATRICE, "Beatrice", SpawnNerds },
	{ PEDS::ALGERNON, "Algernon", SpawnNerds },
	{ PEDS::FATTY, "Fatty", SpawnNerds },
	{ PEDS::MELVIN, "Melvin", SpawnNerds },
	{ PEDS::THAD, "Thad", SpawnNerds },
	{ PEDS::BUCKY, "Bucky", SpawnNerds },
	{ PEDS::CORNELIUS, "Cornelius", SpawnNerds },
	{ PEDS::EARNEST, "Earnest", SpawnNerds },
	{ PEDS::DONALD, "Donald", SpawnNerds },
	{ PEDS::BEATRICE_2, "Beatrice 2", SpawnNerds },
	{ PEDS::FATTY_2, "Fatty 2", SpawnNerds },
	{ PEDS::FATTY_3, "Fatty 3", SpawnNerds },
	{ PEDS::DONALD_2, "Donald 2", SpawnNerds },
	{ PEDS::THAD_2, "Thad 2", SpawnNerds },
	{ PEDS::FATTY_4, "Fatty 4", SpawnNerds },
	{ PEDS::ALGERNON_2, "Algernon 2", SpawnNerds },
	{ PEDS::BUCKY_2, "Bucky 2", SpawnNerds },
	{ PEDS::THAD_3, "Thad 3", SpawnNerds },
	{ PEDS::EARNEST_2, "Earnest 2", SpawnNerds },
	{ PEDS::THAD_4, "Thad 4", SpawnNerds },
	{ PEDS::DAMON, "Damon", SpawnJocks },
	{ PEDS::KIRBY, "Kirby", SpawnJocks },
	{ PEDS::MANDY, "Mandy", SpawnJocks },
	{ PEDS::DAN, "Dan", SpawnJocks },
	{ PEDS::LUIS, "Luis", SpawnJocks },
	{ PEDS::CASEY, "Casey", SpawnJocks },
	{ PEDS::BO, "Bo", SpawnJocks },
	{ PEDS::TED, "Ted", SpawnJocks },
	{ PEDS::JURI, "Juri", SpawnJocks },
	{ PEDS::MASCOT, "Mascot", SpawnJocks },
	{ PEDS::LUIS_2, "Luis 2", SpawnJocks },
	{ PEDS::MANDY_2, "Mandy 2", SpawnJocks },
	{ PEDS::KIRBY_2, "Kirby 2", SpawnJocks },
	{ PEDS::TED_2, "Ted 2", SpawnJocks },
	{ PEDS::DAN_2, "Dan 2", SpawnJocks },
	{ PEDS::DAMON_2, "Damon 2", SpawnJocks },
	{ PEDS::CASEY_2, "Casey 2", SpawnJocks },
	{ PEDS::DAMON_3, "Damon 3", SpawnJocks },
	{ PEDS::BO_2, "Bo 2", SpawnJocks },
	{ PEDS::DAMON_4, "Damon 4", SpawnJocks },
	{ PEDS::JURI_2, "Juri 2", SpawnJocks },
	{ PEDS::KIRBY_3, "Kirby 3", SpawnJocks },
	{ PEDS::TED_3, "Ted 3", SpawnJocks },
	{ PEDS::MANDY_3, "Mandy 3", SpawnJocks },
	{ PEDS::BO_3, "Bo 3", SpawnJocks },
	{ PEDS::CASEY_3, "Casey 3", SpawnJocks },
	{ PEDS::JERRY, "Jerry", SpawnTownies },
	{ PEDS::OTTO, "Otto", SpawnTownies },
	{ PEDS::LEON, "Leon", SpawnTownies },
	{ PEDS::DUNCAN, "Duncan", SpawnTownies },
	{ PEDS::HENRY, "Henry", SpawnTownies },
	{ PEDS::GURNEY, "Gurney", SpawnTownies },
	{ PEDS::OMAR, "Omar", SpawnTownies },
	{ PEDS::ZOE_2, "Zoe 2", SpawnTownies },
	{ PEDS::EDGAR, "Edgar", SpawnTownies },
	{ PEDS::OTTO_2, "Otto 2", SpawnTownies },
	{ PEDS::LEON_2, "Leon 2", SpawnTownies },
	{ PEDS::HENRY_2, "Henry 2", SpawnTownies },
	{ PEDS::EDGAR_2, "Edgar 2", SpawnTownies },
	{ PEDS::GURNEY_2, "Gurney 2", SpawnTownies },
	{ PEDS::JERRY_2, "Jerry 2", SpawnTownies },
	{ PEDS::LEON_3, "Leon 3", SpawnTownies },
	{ PEDS::MAX, "Max", SpawnPrefects },
	{ PEDS::SETH, "Seth", SpawnPrefects },
	{ PEDS::EDWARD, "Edward", SpawnPrefects },
	{ PEDS::KARL, "Karl", SpawnPrefects },
	{ PEDS::THEO, "Theo", SpawnPrefects },
	{ PEDS::GREGORY, "Gregory", SpawnPrefects },
	{ PEDS::MISSPEABODY, "Ms. Peabody", SpawnTeachers },
	{ PEDS::MRBURTON, "Mr. Burton", SpawnTeachers },
	{ PEDS::MRGALLOWAY, "Mr. Galloway", SpawnTeachers },
	{ PEDS::EDNA, "Edna", SpawnTeachers },
	{ PEDS::MISSWINSTON, "Ms. Winston", SpawnTeachers },
	{ PEDS::MRSMCRAE, "Mrs. Mcrae", SpawnTeachers },
	{ PEDS::MRHUNTINGDON, "Mr. Huntingdon", SpawnTeachers },
	{ PEDS::MRSCARVIN, "Mrs. Carvin", SpawnTeachers },
	{ PEDS::MSPHILLIPS, "Ms. Phillips", SpawnTeachers },
	{ PEDS::MRSLAWTER, "Mr. Slawter", SpawnTeachers },
	{ PEDS::DRCRABBLESNITCH, "Dr. Crabblesnitch", SpawnTeachers },
	{ PEDS::MRWATTS, "Mr. Watts", SpawnTeachers },
	{ PEDS::NEIL, "Neil", SpawnTeachers },
	{ PEDS::MRGALLOWAY_2, "Mr. Galloway 2", SpawnTeachers },
	{ PEDS::MRWIGGINS, "Mr. Wiggins", SpawnTeachers },
	{ PEDS::EDNA_2, "Edna 2", SpawnTeachers },
	{ PEDS::MRBURTON_2, "Mr. Burton 2", SpawnTeachers },
	{ PEDS::TEMP, "Geography Teacher", SpawnTeachers },
	{ PEDS::TEMP_2, "Music Teacher", SpawnTeachers },
	{ PEDS::OFFICERMONSON, "Officer Monson", SpawnCops },
	{ PEDS::OFFICERWILLIAMS, "Officer Williams", SpawnCops },
	{ PEDS::OFFICERMONSON_2, "Officer Monson 2", SpawnCops },
	{ PEDS::OFFICERWILLIAMS_2, "Officer Williams 2", SpawnCops },
	{ PEDS::MRGRANT, "Mr. Grant", SpawnShopkeepers },
	{ PEDS::MISSABBY, "Ms. Abby", SpawnShopkeepers },
	{ PEDS::MIHAILOVICH, "Mihailovich", SpawnShopkeepers },
	{ PEDS::OSBOURNE, "Osbourne", SpawnShopkeepers },
	{ PEDS::CHUCK, "Chuck", SpawnShopkeepers },
	{ PEDS::IAN, "Ian", SpawnShopkeepers },
	{ PEDS::DENNY, "Denny", SpawnShopkeepers },
	{ PEDS::KRAKAUER, "Krakauer", SpawnShopkeepers },
	{ PEDS::MRMORATTI, "Mr. Moratti", SpawnShopkeepers },
	{ PEDS::HANDY, "Handy", SpawnShopkeepers },
	{ PEDS::BETTY, "Betty", SpawnShopkeepers },
	{ PEDS::MRLUNTZ, "Mr. Luntz", SpawnTownsfolk },
	{ PEDS::DRBAMBILLO, "Dr. Bambillo", SpawnTownsfolk },
	{ PEDS::MRSULLIVAN, "Mr. Sullivan", SpawnTownsfolk },
	{ PEDS::MSKOPKE, "Ms. Kopke", SpawnTownsfolk },
	{ PEDS::MSRUSHINSKI, "Ms. Rushinski", SpawnTownsfolk },
	{ PEDS::MSISAACS, "Ms. Isaacs", SpawnTownsfolk },
	{ PEDS::BETHANYJONES, "Bethany Jones", SpawnTownsfolk },
	{ PEDS::OROURKE, "Orourke", SpawnTownsfolk },
	{ PEDS::ZACKOWENS, "Zack Owens", SpawnTownsfolk },
	{ PEDS::TOBIASMASON, "Tobias Mason", SpawnTownsfolk },
	{ PEDS::MROH, "Mr. Oh", SpawnTownsfolk },
	{ PEDS::MRBRECKINDALE, "Mr. Breckindale", SpawnTownsfolk },
	{ PEDS::MRDOOLIN, "Mr. Doolin", SpawnTownsfolk },
	{ PEDS::NATE, "Nate", SpawnTownsfolk },
	{ PEDS::MRCARMICHAEL, "Mr. Carmichael", SpawnTownsfolk },
	{ PEDS::NICKYCHARLES, "Nicky Charles", SpawnTownsfolk },
	{ PEDS::FREELEY, "Freeley", SpawnTownsfolk },
	{ PEDS::DORSEY, "Dorsey", SpawnTownsfolk },
	{ PEDS::HECTOR, "Hector", SpawnTownsfolk },
	{ PEDS::MARIATHERESA, "Mariatheresa", SpawnTownsfolk },
	{ PEDS::FENWICK, "Fenwick", SpawnTownsfolk },
	{ PEDS::MRSVENSON, "Mr. Svenson", SpawnTownsfolk },
	{ PEDS::MRSMITH, "Mr. Smith", SpawnTownsfolk },
	{ PEDS::BRANDY, "Brandy", SpawnTownsfolk },
	{ PEDS::CRYSTAL, "Crystal", SpawnTownsfolk },
	{ PEDS::MRMARTIN, "Mr. Martin", SpawnTownsfolk },
	{ PEDS::MRRAMIREZ, "Mr. Ramirez", SpawnTownsfolk },
	{ PEDS::MRHUNTINGDON_2, "Mr. Huntingdon 2", SpawnTownsfolk },
	{ PEDS::FLOYD, "Floyd", SpawnTownsfolk },
	{ PEDS::STAN, "Stan", SpawnTownsfolk },
	{ PEDS::MRBUBA, "Mr. Buba", SpawnTownsfolk },
	{ PEDS::MRGORDON, "Mr. Gordon", SpawnTownsfolk },
	{ PEDS::MRSLISBURN, "Mrs. Lisburn", SpawnTownsfolk },
	{ PEDS::ALFRED, "Alfred", SpawnTownsfolk },
	{ PEDS::PARIS, "Paris", SpawnTownsfolk },
	{ PEDS::COURTNEY, "Courtney", SpawnTownsfolk },
	{ PEDS::DELILAH, "Delilah", SpawnTownsfolk },
	{ PEDS::DREW, "Drew", SpawnTownsfolk },
	{ PEDS::CASTILLO, "Castillo", SpawnTownsfolk },
	{ PEDS::MCINNIS, "Mcinnis", SpawnTownsfolk },
	{ PEDS::JOHNSON, "Johnson", SpawnTownsfolk },
	{ PEDS::MCINNIS_2, "Mcinnis 2", SpawnTownsfolk },
	{ PEDS::MCINNIS_3, "Mcinnis 3", SpawnTownsfolk },
	{ PEDS::TEMP_5, "Hobo Santa", SpawnTownsfolk },
	{ PEDS::TEMP_6, "Santa", SpawnTownsfolk },
	{ PEDS::TEMP_7, "Santa NB", SpawnTownsfolk },
	{ PEDS::RAT, "Rat", SpawnMiscellaneous },
	{ PEDS::PITBULL, "Pitbull", SpawnMiscellaneous },
	{ PEDS::PITBULL_2, "Pitbull 2", SpawnMiscellaneous },
	{ PEDS::PITBULL_3, "Pitbull 3", SpawnMiscellaneous },
	{ PEDS::PUNCHBAG, "Punchbag", SpawnMiscellaneous },
};

// The shared picker contains every model, including regular Jimmy for model swapping.
// Prepend him so he is first in both All Peds and Students.
static const std::vector<SpawnPedChoice> ModelPedChoices = []
{
	std::vector<SpawnPedChoice> choices = { { PEDS::PLAYER, "Jimmy", SpawnStudents } };
	choices.insert(choices.end(), std::begin(SpawnPedChoices), std::end(SpawnPedChoices));
	return choices;
}();

static int PedEnumMap[] = {
	PEDS::PLAYER, PEDS::ZOE, PEDS::BEATRICE, PEDS::ALGERNON,
	PEDS::FATTY, PEDS::MELVIN, PEDS::THAD, PEDS::BUCKY,
	PEDS::CORNELIUS, PEDS::EARNEST, PEDS::DONALD, PEDS::DAMON,
	PEDS::KIRBY, PEDS::MANDY, PEDS::DAN, PEDS::LUIS,
	PEDS::CASEY, PEDS::BO, PEDS::TED, PEDS::JURI,
	PEDS::PEANUT, PEDS::HAL, PEDS::JOHNNY, PEDS::LEFTY,
	PEDS::LOLA, PEDS::LUCKY, PEDS::VANCE, PEDS::RICKY,
	PEDS::NORTON, PEDS::GORD, PEDS::TAD, PEDS::CHAD,
	PEDS::BIF, PEDS::JUSTIN, PEDS::BRYCE, PEDS::BRYCE_2,
	PEDS::DARBY, PEDS::PINKY, PEDS::ANGIE, PEDS::PARKER,
	PEDS::JERRY, PEDS::OTTO, PEDS::LEON, PEDS::DUNCAN,
	PEDS::HENRY, PEDS::GURNEY, PEDS::OMAR, PEDS::ZOE_2,
	PEDS::MAX, PEDS::SETH, PEDS::EDWARD, PEDS::KARL,
	PEDS::THEO, PEDS::MISSPEABODY, PEDS::MRBURTON, PEDS::MRLUNTZ,
	PEDS::MRGALLOWAY, PEDS::EDNA, PEDS::MISSWINSTON, PEDS::MRSMCRAE,
	PEDS::MRHUNTINGDON, PEDS::MRSCARVIN, PEDS::MSPHILLIPS, PEDS::MRSLAWTER,
	PEDS::DRCRABBLESNITCH, PEDS::SHELDON, PEDS::CHRISTY, PEDS::GLORIA,
	PEDS::PEDRO, PEDS::CONSTANTINOS, PEDS::RAY, PEDS::IVAN,
	PEDS::TREVOR, PEDS::EUNICE, PEDS::RUSSELL, PEDS::DRBAMBILLO,
	PEDS::MRSULLIVAN, PEDS::MSKOPKE, PEDS::MSRUSHINSKI, PEDS::MSISAACS,
	PEDS::BETHANYJONES, PEDS::OROURKE, PEDS::OFFICERMONSON, PEDS::ZACKOWENS,
	PEDS::TRENT, PEDS::TOBIASMASON, PEDS::MRGRANT, PEDS::MASCOT,
	PEDS::MROH, PEDS::CHRISTY_2, PEDS::EDGAR, PEDS::LUIS_2,
	PEDS::MANDY_2, PEDS::PINKY_2, PEDS::BEATRICE_2, PEDS::LOLA_2,
	PEDS::OFFICERWILLIAMS, PEDS::JIMMY, PEDS::DAVIS, PEDS::MRBRECKINDALE,
	PEDS::MRDOOLIN, PEDS::TROY, PEDS::NATE, PEDS::MRCARMICHAEL,
	PEDS::NICKYCHARLES, PEDS::MRWATTS, PEDS::MISSABBY, PEDS::MIHAILOVICH,
	PEDS::KIRBY_2, PEDS::TED_2, PEDS::DAN_2, PEDS::DAMON_2,
	PEDS::FREELEY, PEDS::DORSEY, PEDS::HECTOR, PEDS::OSBOURNE,
	PEDS::CHAD_2, PEDS::JUSTIN_2, PEDS::PARKER_2, PEDS::MARIATHERESA,
	PEDS::BOB, PEDS::FATTY_2, PEDS::CHUCK, PEDS::IAN,
	PEDS::FENWICK, PEDS::NEIL, PEDS::MRSVENSON, PEDS::DENNY,
	PEDS::MRGALLOWAY_2, PEDS::GARY, PEDS::KRAKAUER, PEDS::MRMORATTI,
	PEDS::BIF_2, PEDS::PETER, PEDS::MRSMITH, PEDS::RAT,
	PEDS::MELODY, PEDS::KAREN, PEDS::GORDON, PEDS::BRANDY,
	PEDS::PITBULL, PEDS::LANCE, PEDS::CRYSTAL, PEDS::MRMARTIN,
	PEDS::ETHAN, PEDS::WADE, PEDS::TOM, PEDS::MRRAMIREZ,
	PEDS::MRHUNTINGDON_2, PEDS::OTTO_2, PEDS::MRWIGGINS, PEDS::FLOYD,
	PEDS::LEON_2, PEDS::HENRY_2, PEDS::FATTY_3, PEDS::STAN,
	PEDS::HANDY, PEDS::GREGORY, PEDS::PEDRO_2, PEDS::GARY_2,
	PEDS::LUCKY_2, PEDS::DONALD_2, PEDS::PARKER_3, PEDS::CASEY_2,
	PEDS::PETER_2, PEDS::ANGIE_2, PEDS::PINKY_3, PEDS::DAMON_3,
	PEDS::GORDON_2, PEDS::IVAN_2, PEDS::TREVOR_2, PEDS::BIF_3,
	PEDS::VANCE_2, PEDS::THAD_2, PEDS::PINKY_4, PEDS::RUSSELL_2,
	PEDS::TAD_2, PEDS::BRYCE_3, PEDS::JUSTIN_3, PEDS::ANGIE_3,
	PEDS::CHRISTY_3, PEDS::PINKY_5, PEDS::MRBUBA, PEDS::MRGORDON,
	PEDS::MRSLISBURN, PEDS::FATTY_4, PEDS::BETTY, PEDS::LIGHTNING,
	PEDS::ZEKE, PEDS::ALFRED, PEDS::PARIS, PEDS::COURTNEY,
	PEDS::DELILAH, PEDS::DREW, PEDS::CASTILLO, PEDS::EDGAR_2,
	PEDS::GURNEY_2, PEDS::JERRY_2, PEDS::LEON_3, PEDS::HAL_2,
	PEDS::NORTON_2, PEDS::PEANUT_2, PEDS::VANCE_3, PEDS::BO_2,
	PEDS::DAMON_4, PEDS::JURI_2, PEDS::KIRBY_3, PEDS::ALGERNON_2,
	PEDS::BUCKY_2, PEDS::THAD_3, PEDS::PARKER_4, PEDS::JUSTIN_4,
	PEDS::TAD_3, PEDS::GORD_2, PEDS::EARNEST_2, PEDS::TED_3,
	PEDS::JOHNNY_2, PEDS::DARBY_2, PEDS::PITBULL_2, PEDS::PITBULL_3,
	PEDS::EDNA_2, PEDS::MCINNIS, PEDS::JOHNSON, PEDS::THAD_4,
	PEDS::SHELDON_2, PEDS::PEDRO_3, PEDS::IVAN_3, PEDS::TREVOR_3,
	PEDS::MRBURTON_2, PEDS::MANDY_3, PEDS::BO_3, PEDS::CASEY_3,
	PEDS::PUNCHBAG, PEDS::OFFICERMONSON_2, PEDS::CONSTANTINOS_2, PEDS::MCINNIS_2,
	PEDS::MCINNIS_3, PEDS::OFFICERWILLIAMS_2, PEDS::BRYCE_4, PEDS::BRYCE_5,
	PEDS::CHAD_3, PEDS::CHAD_4, PEDS::BIF_4, PEDS::JUSTIN_5,
	PEDS::JUSTIN_6, PEDS::PARKER_5, PEDS::PARKER_6, PEDS::TEMP,
	PEDS::TEMP_2, PEDS::TEMP_3, PEDS::TEMP_4, PEDS::TEMP_5,
	PEDS::TEMP_6, PEDS::TEMP_7, PEDS::PETER_3, PEDS::EUNICE_2,
	PEDS::MELODY_2, PEDS::PEDRO_4,
};


}

PEDS DrawPedSelection(float scale)
{
	static PedPickerState state(IM_ARRAYSIZE(SpawnPedCategories));
	return static_cast<PEDS>(DrawPedPicker("SharedPedPicker", state, ModelPedChoices.data(),
		static_cast<int>(ModelPedChoices.size()), SpawnPedCategories,
		IM_ARRAYSIZE(SpawnPedCategories), "Search Ped", scale));
}
