#include "gui.h"
#include "Flight.h"
#include "TrainerLog.h"
#include "../ext/minhook/minhook.h"
#include "../ext/imgui/imgui.h"
#include "../ext/imgui/imgui_internal.h"
#include <cmath>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <Xinput.h>
#include <stdexcept>

bool Hook(void*, void*, int);
void setmemory_back(void*, BYTE*, unsigned int);
bool IsPlayerFlySuppressed() noexcept;

struct GameVector3
{
	float x;
	float y;
	float z;
};

typedef int(__cdecl* _IsCollisionLineClear)(GameVector3* start, GameVector3* end, unsigned int mask);
typedef float(__cdecl* _FindGroundZ)(float x, float y, float z, bool* foundGround, int includeObjects);
typedef void(__thiscall* _ForceVehicleExit)(uintptr_t player);
typedef int(__cdecl* _PlayerDismountBike)(void* scriptState);
typedef float(__cdecl* _GetGameInputValue)(int action, int controller);
typedef void(__thiscall* _SetEntityPosition)(uintptr_t entity, float x, float y, float z);
typedef void(__thiscall* _RefreshEntitySpatial)(uintptr_t entity);

static bool bikeEmergencyExitPending = false;
static bool bikeEmergencyExitDismountRequested = false;
static uintptr_t bikeEmergencyExitVehicle = 0;
static GameVector3 bikeEmergencyExitLandingPosition{};
static DWORD bikeEmergencyExitStartedAt = 0;
static uintptr_t emergencyExitHotkeyVehicle = 0;
static bool emergencyExitHotkeyArmed = false;
static bool emergencyExitHotkeyHeld = false;
static ULONGLONG vehicleCameraOrbitUpdatedAt = 0;
using GetControllerState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
static GetControllerState getControllerState{};
static HMODULE controllerLibrary{};
static bool ownsControllerLibrary = false;
static uintptr_t drivingPermissionPlayer = 0;
static bool originalDrivingPermission = false;
static bool drivingExitCooldown = false;
static ULONGLONG drivingExitReleasedAt = 0;
static uintptr_t drivingPermissionVehicle = 0;
static ULONGLONG drivingPermissionEnteredAt = 0;

void RestoreDrivingPermission()
{
    const uintptr_t player = *(uintptr_t*)(modulebase + 0x81AEA8);
    if (drivingPermissionPlayer && player == drivingPermissionPlayer)
        *(bool*)(player + 0x13BC) = originalDrivingPermission;
    drivingPermissionPlayer = drivingPermissionVehicle = 0;
    drivingPermissionEnteredAt = 0;
    drivingExitCooldown = false; drivingExitReleasedAt = 0;
}
void UpdateDrivingPermission(bool exitButtonHeld)
{
    const uintptr_t player = *(uintptr_t*)(modulebase + 0x81AEA8);
    if ((!toggle5 && !toggle16) || dllUnloading.load())
    { RestoreDrivingPermission(); return; }
    if (!player) { drivingPermissionPlayer = 0; return; }
    if (player != drivingPermissionPlayer)
    {
        drivingPermissionPlayer = player;
        originalDrivingPermission = *(bool*)(player + 0x13BC);
        drivingExitCooldown = false; drivingExitReleasedAt = 0;
    }
    if (drivingExitCooldown)
    {
        if (exitButtonHeld) drivingExitReleasedAt = 0;
        else if (!drivingExitReleasedAt) drivingExitReleasedAt = GetTickCount64();
        else if (GetTickCount64() - drivingExitReleasedAt >= 750) drivingExitCooldown = false;
    }
    const uintptr_t vehicle = *(int*)(player + 0x1310) == 0x0D ? *(uintptr_t*)(player + 0x1554) : 0;
    const bool seated = vehicle != 0;
    if (vehicle != drivingPermissionVehicle)
    {
        drivingPermissionVehicle = vehicle;
        drivingPermissionEnteredAt = GetTickCount64();
    }
    // Permission is needed to enter; keeping it set while seated can restart
    // the car interaction after emergency detachment. Retain it during entry.
    const bool entryPermission = !seated || GetTickCount64() - drivingPermissionEnteredAt < 1000 ||
        (exitButtonHeld && !emergencyExitHotkeyArmed);
    *(bool*)(player + 0x13BC) = !drivingExitCooldown && entryPermission;
}
void PrepareDrivingPermissionForExit(uintptr_t player)
{
    if (!player || (!toggle5 && !toggle16)) return;
    if (drivingPermissionPlayer != player)
    {
        drivingPermissionPlayer = player;
        originalDrivingPermission = *(bool*)(player + 0x13BC);
    }
    *(bool*)(player + 0x13BC) = false;
    drivingExitCooldown = true; drivingExitReleasedAt = 0;
}


uintptr_t ActiveInputDevice()
{
    const int index = *(const int*)(modulebase + 0x1CCECE8);
    return index >= 0 && index < 4 ? modulebase + 0x1CCECF0 + index * 0x914 : 0;
}
bool ControllerInputSelected()
{
    const uintptr_t device = ActiveInputDevice();
    return device && *(const BYTE*)device != 0;
}
static bool emergencyInputConsumed{}, emergencyInputHookInstalled{};

bool IsVehicleDescentClear(uintptr_t vehiclePhysics, const GameVector3& start, float downwardStep)
{
	if (downwardStep >= 0.0f)
		return true;

	GameVector3 offsets[5]{
		{ 0.0f, 0.0f, 0.0f },
		{ 0.30f, 0.0f, 0.0f },
		{ -0.30f, 0.0f, 0.0f },
		{ 0.0f, 0.30f, 0.0f },
		{ 0.0f, -0.30f, 0.0f }
	};

	uintptr_t* ignoredEntity = (uintptr_t*)(modulebase + 0x81AE70);
	const uintptr_t previousIgnoredEntity = *ignoredEntity;
	*ignoredEntity = vehiclePhysics;

	_IsCollisionLineClear isLineClear = (_IsCollisionLineClear)(modulebase + 0x617D0);
	bool clear = true;
	for (const GameVector3& offset : offsets)
	{
		GameVector3 rayStart{ start.x + offset.x, start.y + offset.y, start.z + offset.z };
		GameVector3 rayEnd{ rayStart.x, rayStart.y, rayStart.z + downwardStep };
		// Ground/static objects only. Forward and upward coordinate movement do
		// not use collision queries.
		if (!isLineClear(&rayStart, &rayEnd, 0x09))
		{
			clear = false;
			break;
		}
	}

	*ignoredEntity = previousIgnoredEntity;
	return clear;
}

bool GetCurrentVehicleMovementData(uintptr_t& vehiclePhysics, float*& coordinates)
{
	uintptr_t player = *(uintptr_t*)(modulebase + 0x81AEA8);
	if (!player)
		return false;

	// This matches the game's current-vehicle accessor at Bully.exe+0x46970.
	// +0x278 belongs to the bike controller path and does not resolve cars.
	if (*(int*)(player + 0x1310) != 0x0D)
		return false;

	vehiclePhysics = *(uintptr_t*)(player + 0x1554);
	if (!vehiclePhysics)
		return false;

	uintptr_t transform = *(uintptr_t*)(vehiclePhysics + 0x14);
	coordinates = transform ? (float*)(transform + 0x30) : (float*)(vehiclePhysics + 0x4);
	return true;
}

bool FindGroundBelow(float x, float y, float startZ, float& groundZ)
{
	_FindGroundZ findGroundZ = (_FindGroundZ)(modulebase + 0x636B0);

	// The game's query searches roughly 100 units below its starting height.
	// Walk downward in overlapping sections so emergency exit also works when
	// Vehicle Fly has taken the car much higher than a normal vehicle can reach.
	for (int section = 0; section < 20; ++section)
	{
		bool foundGround = false;
		const float queryZ = startZ + 5.0f - (section * 90.0f);
		const float result = findGroundZ(x, y, queryZ, &foundGround, 1);
		if (foundGround)
		{
			groundZ = result;
			return true;
		}
	}

	return false;
}

bool FindVehicleLandingPosition(uintptr_t vehiclePhysics, float* vehicleCoordinates, GameVector3& landingPosition)
{
	if (!vehiclePhysics || !vehicleCoordinates)
		return false;

	uintptr_t transform = *(uintptr_t*)(vehiclePhysics + 0x14);
	float rightX = 1.0f;
	float rightY = 0.0f;
	if (transform)
	{
		rightX = *(float*)(transform + 0x00);
		rightY = *(float*)(transform + 0x04);
		const float rightLength = std::sqrt(rightX * rightX + rightY * rightY);
		if (rightLength > 0.001f)
		{
			rightX /= rightLength;
			rightY /= rightLength;
		}
	}

	// Prefer either side of the vehicle so the player does not materialize in
	// the car after it is detached. Fall back to the vehicle center if needed.
	const GameVector3 candidates[3]{
		{ vehicleCoordinates[0] + rightX * 3.0f, vehicleCoordinates[1] + rightY * 3.0f, vehicleCoordinates[2] },
		{ vehicleCoordinates[0] - rightX * 3.0f, vehicleCoordinates[1] - rightY * 3.0f, vehicleCoordinates[2] },
		{ vehicleCoordinates[0], vehicleCoordinates[1], vehicleCoordinates[2] }
	};

	for (const GameVector3& candidate : candidates)
	{
		float groundZ = 0.0f;
		if (FindGroundBelow(candidate.x, candidate.y, candidate.z, groundZ))
		{
			landingPosition = { candidate.x, candidate.y, groundZ + 0.10f };
			return true;
		}
	}

	return false;
}

void PlacePlayerAtEmergencyExitPosition(uintptr_t player, const GameVector3& landingPosition)
{
	if (!player)
		return;

	((_SetEntityPosition)(modulebase + 0x1C4E0))(
		player, landingPosition.x, landingPosition.y, landingPosition.z);
	*(float*)(player + 0x124) = 0.0f;
	*(float*)(player + 0x128) = 0.0f;
	*(float*)(player + 0x12C) = 0.0f;

	// Match the spatial refresh sequence used by the game's own forced-exit
	// action after repositioning the player on the ground.
	((_RefreshEntitySpatial)(modulebase + 0x43AA0))(player);
	((_RefreshEntitySpatial)(modulebase + 0x65760))(player);
	((_RefreshEntitySpatial)(modulebase + 0x69470))(player);
}

void PlaceBikeOnGroundForEmergencyExit(uintptr_t vehiclePhysics, float* vehicleCoordinates, float groundZ)
{
	if (!vehiclePhysics || !vehicleCoordinates)
		return;

	// Move the bike with Jimmy still attached so the game's own dismount can
	// run from a valid grounded state and perform its normal camera cleanup.
	((_SetEntityPosition)(modulebase + 0x1C4E0))(
		vehiclePhysics, vehicleCoordinates[0], vehicleCoordinates[1], groundZ + 0.75f);
	*(float*)(vehiclePhysics + 0x124) = 0.0f;
	*(float*)(vehiclePhysics + 0x128) = 0.0f;
	*(float*)(vehiclePhysics + 0x12C) = 0.0f;
	*(float*)(vehiclePhysics + 0x130) = 0.0f;
	*(float*)(vehiclePhysics + 0x134) = 0.0f;
	*(float*)(vehiclePhysics + 0x138) = 0.0f;
	((_RefreshEntitySpatial)(modulebase + 0x43AA0))(vehiclePhysics);
	((_RefreshEntitySpatial)(modulebase + 0x65760))(vehiclePhysics);
	((_RefreshEntitySpatial)(modulebase + 0x69470))(vehiclePhysics);
}

void ResetBikeEmergencyExit()
{
	bikeEmergencyExitPending = false;
	bikeEmergencyExitDismountRequested = false;
	bikeEmergencyExitVehicle = 0;
	bikeEmergencyExitStartedAt = 0;
}

void ForcePlayerOutOfVehicle(uintptr_t player, uintptr_t vehiclePhysics, float* vehicleCoordinates)
{
	if (!player || !vehiclePhysics || !vehicleCoordinates)
		return;

	GameVector3 landingPosition{};
	if (!FindVehicleLandingPosition(vehiclePhysics, vehicleCoordinates, landingPosition))
		return;

	// Bully.exe+0x9A3F0 is the game's immediate car cleanup path. It clears
	// car occupancy and the player's current-vehicle relationship.
	((_ForceVehicleExit)(modulebase + 0x9A3F0))(player);
	PlacePlayerAtEmergencyExitPosition(player, landingPosition);
}

void UpdateEmergencyExitHotkey(bool held)
{
    // Called after native polling, before the same action can reach game interactions.
    UpdateDrivingPermission(held);
    uintptr_t vehicle{}; float* coordinates{};
    if (!GetCurrentVehicleMovementData(vehicle, coordinates))
    {
        emergencyExitHotkeyVehicle = 0;
        emergencyExitHotkeyArmed = emergencyExitHotkeyHeld = false;
        return;
    }
    if (vehicle != emergencyExitHotkeyVehicle)
    {
        emergencyExitHotkeyVehicle = vehicle;
        emergencyExitHotkeyHeld = held;
        emergencyExitHotkeyArmed = !held;
        return; // Never interpret the entering press as an exit request.
    }
    if (!held) emergencyExitHotkeyArmed = true;
    const bool pressed = held && !emergencyExitHotkeyHeld;
    emergencyExitHotkeyHeld = held;
    if ((toggle5 || toggle16) && emergencyExitHotkeyArmed && pressed && !bikeEmergencyExitPending &&
        !gui::open && !dllUnloading.load() &&
        GetForegroundWindow() == gui::window &&
        *(const BYTE*)(modulebase + 0x8FB340) == 0 &&
        *(const BYTE*)(modulebase + 0x1CC5BE4) == 0)
    {
        forceVehicleExitRequested = true;
    }
}

void __fastcall ConsumeEmergencyExitInput(uintptr_t device)
{
    DllCallbackScope scope;
    if (dllUnloading.load() || device != ActiveInputDevice()) return;
    const bool held = ((_GetGameInputValue)(modulebase + 0x338840))(9, 0) > 0.5f;
    UpdateEmergencyExitHotkey(held);
    if (forceVehicleExitRequested) emergencyInputConsumed = true;
    if (!emergencyInputConsumed) return;
    if (*(const BYTE*)device != 0)
    {
        // Action 9's mapped gamepad bit: consume held AND edges, including release.
        const unsigned mask = *(const unsigned*)(modulebase + 0x614810 + 9 * 4);
        *(WORD*)(device + 0x1E8) &= ~mask;
        *(WORD*)(device + 0x59C) &= ~mask;
        *(unsigned*)(device + 0x8AC) &= ~mask;
        *(unsigned*)(device + 0x8B0) &= ~mask;
    }
    else
    {
        using GetBindings = const int*(__thiscall*)(uintptr_t, bool);
        const int* bindings = ((GetBindings)(modulebase + 0x54CD0))(modulebase + 0x614810, false);
        const int scan = bindings[9];
        if (scan > 0 && scan < 0x100)
            *(BYTE*)(device + 0x204 + scan) = *(BYTE*)(device + 0x5B8 + scan) = 0;
    }
    // Remove action 9 from buffered button history too, so an interaction cannot replay it.
    for (int i = 0; i < 30; ++i) *(WORD*)(device + 0x8C0 + i * 2) &= ~(1u << 9);
    // Keep swallowing this press until it is physically released; entry presses pass through.
    if (!held) emergencyInputConsumed = false;
}
_declspec(naked) void EmergencyExitInputDispatchHook()
{
    __asm {
        pushfd
        pushad
        mov ecx, edi
        call ConsumeEmergencyExitInput
        popad
        popfd
        test al, al
        jz SkipDispatch
        jmp [JumpBackEmergencyInput]
    SkipDispatch:
        jmp [SkipEmergencyInputDispatch]
    }
}

void HandleEmergencyVehicleExit()
{
	if (bikeEmergencyExitPending)
	{
		uintptr_t player = *(uintptr_t*)(modulebase + 0x81AEA8);
		if (!player)
		{
			ResetBikeEmergencyExit();
		}
		else if (*(uintptr_t*)(player + 0x1554) != bikeEmergencyExitVehicle ||
			*(int*)(player + 0x1310) != 0x0D)
		{
			PlacePlayerAtEmergencyExitPosition(player, bikeEmergencyExitLandingPosition);
			ResetBikeEmergencyExit();
			vehicleCameraOrbitActive = false;
		}
		else
		{
			const DWORD elapsed = GetTickCount() - bikeEmergencyExitStartedAt;
			if (!bikeEmergencyExitDismountRequested && elapsed >= 250)
			{
				((_PlayerDismountBike)(modulebase + 0x1D18C0))(nullptr);
				bikeEmergencyExitDismountRequested = true;
			}
			else if (elapsed > 5000)
			{
				// Do not apply car-only cleanup if the native bike dismount was rejected.
				ResetBikeEmergencyExit();
			}
		}
	}

	if (!forceVehicleExitRequested)
		return;

	// Consume every click once, including clicks made while the player is not
	// currently seated in a vehicle.
	forceVehicleExitRequested = false;

	uintptr_t vehiclePhysics{};
	float* coordinates{};
	if (!GetCurrentVehicleMovementData(vehiclePhysics, coordinates))
		return;

	uintptr_t player = *(uintptr_t*)(modulebase + 0x81AEA8);
    PrepareDrivingPermissionForExit(player);
	uintptr_t bikeController = player ? *(uintptr_t*)(player + 0x278) : 0;
	if (bikeController && *(uintptr_t*)(bikeController + 0x8) == vehiclePhysics)
	{
		GameVector3 landingPosition{};
		if (!FindVehicleLandingPosition(vehiclePhysics, coordinates, landingPosition))
			return;

		float vehicleGroundZ = 0.0f;
		if (!FindGroundBelow(coordinates[0], coordinates[1], coordinates[2], vehicleGroundZ))
			return;

		// The script-native registration table maps PlayerDismountBike to
		// Bully.exe+0x1D18C0. First ground the bike with Jimmy still attached,
		// then let that bike-specific path release its rider and camera state.
		bikeEmergencyExitPending = true;
		bikeEmergencyExitDismountRequested = false;
		bikeEmergencyExitVehicle = vehiclePhysics;
		bikeEmergencyExitLandingPosition = landingPosition;
		bikeEmergencyExitStartedAt = GetTickCount();
		vehicleLandingRequested = true;
		PlaceBikeOnGroundForEmergencyExit(vehiclePhysics, coordinates, vehicleGroundZ);
		return;
	}

	ForcePlayerOutOfVehicle(player, vehiclePhysics, coordinates);
}


namespace
{
struct Input { float x{}, y{}; bool move{}, up{}, down{}; };
std::atomic<float> stickX{}, stickY{}, cameraStickX{};
std::atomic<unsigned> buttons{};
std::atomic<ULONGLONG> controllerSample{};
std::atomic<bool> cleanupRequested{};
std::atomic<bool> cleanupComplete{true};
uintptr_t movedPlayer{}, movedVehicle{}, hoveringVehicle{};
bool playerMoved{}, vehicleMoved{}, vehicleHover{};
float lastPlayerClearance{}, lastVehicleClearance{};
struct VehicleCommand { uintptr_t entity{}; float x{}, y{}, z{}; bool horizontal{}, vertical{}; };
thread_local VehicleCommand vehicleCommand;
struct PlayerRootMotionOverride { uintptr_t entity{}; float x{}, y{}, z{}; };
thread_local PlayerRootMotionOverride playerRootMotionOverride;
using IntegrateMotion = void(__thiscall*)(uintptr_t);
IntegrateMotion originalVehicleIntegrator{};

bool KeyDown(int key)
{
    return !ControllerInputSelected() && !gui::open && !dllUnloading.load() &&
        GetForegroundWindow() == gui::window && (GetAsyncKeyState(key) & 0x8000) != 0;
}
Input ReadInput()
{
    Input input;
    if (gui::open || dllUnloading.load() ||
        GetForegroundWindow() != gui::window) return input;
    if (ControllerInputSelected() && GetTickCount64() - controllerSample.load() < 250)
    {
        const unsigned held = buttons.load();
        input.move = (held & 1) != 0; input.up = (held & 2) != 0; input.down = (held & 4) != 0;
        input.x = stickX.load(); input.y = stickY.load();
    }
    input.move |= KeyDown(VK_LSHIFT);
    input.up |= KeyDown(VK_SPACE); input.down |= KeyDown(VK_CAPITAL);
    return input;
}
float SelectedSpeed(float value)
{
    if (!std::isfinite(value) || value <= 0.0f) return 0.0f;
    if (KeyDown('T')) value *= 2.0f;
    else if (KeyDown('G')) value *= 0.5f;
    return value;
}
void Direction(const Input& input, float& x, float& y, bool vehicle = false)
{
    x = y = 0.0f;
    if (!viewAngles2) return;
    float fx = -*(float*)(viewAngles2 + 0xD0), fy = -*(float*)(viewAngles2 + 0xD4);
    const float length = std::sqrt(fx * fx + fy * fy);
    if (!std::isfinite(length) || length < 0.001f) return;
    fx /= length; fy /= length;
    // Use the current camera every frame; a held A press must not latch an old basis.
    if (KeyDown(VK_LSHIFT)) { x = fx; y = fy; }
    else { x = fx * input.y + fy * input.x; y = fy * input.y - fx * input.x; }
    const float amount = std::sqrt(x * x + y * y);
    if (!KeyDown(VK_LSHIFT))
    {
        // Vehicle sticks use a softer curve while retaining full-stick and keyboard speed.
        constexpr float deadzone = 0.08f;
        if (amount <= deadzone) { x = y = 0.0f; return; }
        const float normalized = ((std::min)(amount, 1.0f) - deadzone) / (1.0f - deadzone);
        const float response = vehicle ? normalized * normalized * normalized : normalized * normalized;
        x *= response / amount; y *= response / amount;
    }
}
float* Coordinates(uintptr_t entity)
{
    const uintptr_t matrix = *(uintptr_t*)(entity + 0x14);
    return (float*)(matrix ? matrix + 0x30 : entity + 4);
}
float GroundClearance(uintptr_t entity)
{
    float* pos = Coordinates(entity);
    bool found = false;
    uintptr_t& ignored = *(uintptr_t*)(modulebase + 0x81AE70);
    const uintptr_t previous = ignored; ignored = entity;
    const float ground = ((_FindGroundZ)(modulebase + 0x636B0))(pos[0], pos[1], pos[2] + 1.0f, &found, 1);
    ignored = previous;
    return found && std::isfinite(ground) ? pos[2] - ground : 1000.0f;
}
// Sweep ahead of native integration; collision response still belongs to the game.
bool ClearPath(uintptr_t entity, float dx, float dy, float dz, bool vehicle)
{
    if (std::fabs(dx) + std::fabs(dy) + std::fabs(dz) < 0.00001f) return true;
    float* pos = Coordinates(entity);
    const float radius = vehicle ? 0.75f : 0.30f;
    const GameVector3 offsets[] = {{0,0,0.15f},{radius,0,0.5f},{-radius,0,0.5f},
        {0,radius,0.5f},{0,-radius,0.5f},{0,0,vehicle ? 1.0f : 1.5f}};
    uintptr_t& ignored = *(uintptr_t*)(modulebase + 0x81AE70);
    const uintptr_t previous = ignored; ignored = entity;
    bool clear = true;
    for (const auto& offset : offsets)
    {
        GameVector3 start{pos[0]+offset.x,pos[1]+offset.y,pos[2]+offset.z};
        GameVector3 end{start.x+dx,start.y+dy,start.z+dz};
        if (!((_IsCollisionLineClear)(modulebase + 0x617D0))(&start,&end,0x09)) { clear=false; break; }
    }
    ignored = previous;
    return clear;
}
void StopHorizontal(uintptr_t entity, bool player)
{
    *(float*)(entity + 0x124) = *(float*)(entity + 0x128) = 0.0f;
    if (player) *(float*)(entity + 0x1708) = *(float*)(entity + 0x170C) = 0.0f;
}
void CleanupOnGameThread()
{
    const uintptr_t player = *(uintptr_t*)(modulebase + 0x81AEA8);
    if (player && player == movedPlayer && playerMoved) StopHorizontal(player, true);
    if (player && playerFlyActive)
        *(float*)(player+0x12C)=*(float*)(player+0x1704)=*(float*)(player+0x1710)=0.0f;
    uintptr_t vehicle{}; float* pos{};
    if (GetCurrentVehicleMovementData(vehicle,pos) && vehicle == movedVehicle && vehicleMoved)
        StopHorizontal(vehicle,false);
    movedPlayer = movedVehicle = hoveringVehicle = 0;
    playerMoved = vehicleMoved = vehicleHover = playerFlyActive = false;
    currentPlayerVerticalVelocity = 0.0f;
    playerForwardVelocityActive = false;
    vehicleLandingRequested = false; forceVehicleExitRequested = false;
    ResetBikeEmergencyExit(); vehicleCameraOrbitActive = false;
    emergencyExitHotkeyVehicle = 0;
    emergencyExitHotkeyArmed = emergencyExitHotkeyHeld = false;
    vehicleCameraOrbitUpdatedAt = 0;
    cleanupComplete.store(true);
}
void PrepareVehicle(uintptr_t entity)
{
    vehicleCommand = {};
    uintptr_t vehicle{}; float* pos{};
    if (!GetCurrentVehicleMovementData(vehicle,pos) || vehicle != entity) return;
    vehicleCommand.entity = entity;
    if (hoveringVehicle != entity) { hoveringVehicle = entity; vehicleHover = false; }
    if (bikeEmergencyExitPending || dllUnloading.load()) { vehicleHover = false; return; }
    const Input input = ReadInput();
    const float speed = SelectedSpeed(vehicleSpeed);
    const float timestep = *(float*)(modulebase + 0x81A9A4);
    const float factor = *(float*)(entity + 0x154);
    const float scale = std::isfinite(factor) && factor > 0.00001f ? factor : 1.0f;
    float x{},y{}; Direction(input,x,y,true);
    if (toggle5 && input.move && (x*x+y*y)>0.00001f)
    {
        vehicleCommand.horizontal = true;
        if (ClearPath(entity,x*speed*timestep,y*speed*timestep,0,true))
        { vehicleCommand.x=x*speed/scale; vehicleCommand.y=y*speed/scale; }
        movedVehicle = entity; vehicleMoved = true;
        const uintptr_t matrix = *(uintptr_t*)(entity + 0x14);
        if (matrix)
        {
            const float heading = std::atan2(-x,y);
            using SetHeading = void(__thiscall*)(uintptr_t,float);
            ((SetHeading)(modulebase + 0x12C20))(matrix,heading);
        }
    }
    else if (vehicleMoved && movedVehicle == entity)
    { vehicleCommand.horizontal = true; vehicleMoved = false; }
    if (!toggle16) { vehicleHover=false; return; }
    const float clearance = GroundClearance(entity);
    lastVehicleClearance = clearance;
    if (input.up) vehicleHover = true;
    if (input.down && !input.up && clearance <= 0.85f) vehicleHover = false;
    vehicleLandingRequested = !vehicleHover;
    if (!vehicleHover) return;
    vehicleCommand.vertical = true;
    float vertical = input.up ? speed : (input.down ? -speed : 0.0f);
    if (vertical < 0.0f)
    {
        const float remaining = (std::max)(0.0f,clearance-0.75f);
        vertical = -(std::min)(speed,remaining/(std::max)(timestep,0.25f));
    }
    if (!ClearPath(entity,0,0,vertical*timestep,true)) vertical = 0.0f;
    vehicleCommand.z = vertical/scale;
    // Rotation is suppressed only while flying; grounded native driving stays intact.
    *(float*)(entity + 0x130)=*(float*)(entity + 0x134)=*(float*)(entity + 0x138)=0.0f;
}
void __fastcall IntegrateVehicle(uintptr_t entity, void*)
{
    DllCallbackScope scope;
    if (cleanupRequested.exchange(false)) CleanupOnGameThread();
    PrepareVehicle(entity);
    BYTE& flags = *(BYTE*)(entity + 0x1BC);
    const BYTE originalGravity = flags & 2;
    const bool gravityOverridden = vehicleCommand.vertical;
    if (gravityOverridden) flags &= ~2u;
    originalVehicleIntegrator(entity);
    // Restore immediately: no stale vehicle pointer or persistent gravity override on exit.
    if (gravityOverridden) flags = (flags & ~2u) | originalGravity;
    vehicleCommand = {};
}

}

void Flight::IntegratePlayerMotion(uintptr_t entity, void(__thiscall* original)(uintptr_t))
{
    const uintptr_t player = *(uintptr_t*)(modulebase + 0x81AEA8);
    const Input input = ReadInput();
    const bool wake = entity == player && !dllUnloading.load() && !IsPlayerFlySuppressed() &&
        *(int*)(player + 0x1310) != 0x0D &&
        ((toggle7 && input.move) || (playerFlyEnabled && (input.up || input.down || playerFlyActive)));
    BYTE& flags = *(BYTE*)(entity + 0x1BD);
    const BYTE idle = flags & 1;
    if (wake) flags &= ~1u;
    playerRootMotionOverride = {};
    original(entity);
    if (playerRootMotionOverride.entity == entity)
    {
        *(float*)(entity + 0x172C) = playerRootMotionOverride.x;
        *(float*)(entity + 0x1730) = playerRootMotionOverride.y;
        *(float*)(entity + 0x1734) = playerRootMotionOverride.z;
    }
    playerRootMotionOverride = {};
    if (wake) flags = (flags & ~1u) | idle;
}


void Flight::CaptureControllerInput()
{
    ImGuiIO& io = ImGui::GetIO();
    XINPUT_STATE controller{};
    const bool controllerSelected = ControllerInputSelected();
    const bool rawConnected = controllerSelected && getControllerState && getControllerState(0, &controller) == ERROR_SUCCESS;
    const bool connected = controllerSelected && (io.BackendFlags & ImGuiBackendFlags_HasGamepad) != 0;
    unsigned held = 0;
    if (connected)
    {
        if (ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown)) held |= 1; // A
        if (ImGui::IsKeyDown(ImGuiKey_GamepadFaceRight)) held |= 2; // B
        if (ImGui::IsKeyDown(ImGuiKey_GamepadDpadDown)) held |= 4;
    }
    if (rawConnected)
    {
        if (controller.Gamepad.wButtons & XINPUT_GAMEPAD_A) held |= 1;
        if (controller.Gamepad.wButtons & XINPUT_GAMEPAD_B) held |= 2;
        if (controller.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_DOWN) held |= 4;
    }
    buttons.store(held);
    stickX.store(connected ? ImGui::GetKeyData(ImGuiKey_GamepadLStickRight)->AnalogValue -
        ImGui::GetKeyData(ImGuiKey_GamepadLStickLeft)->AnalogValue : 0.0f);
    stickY.store(connected ? ImGui::GetKeyData(ImGuiKey_GamepadLStickUp)->AnalogValue -
        ImGui::GetKeyData(ImGuiKey_GamepadLStickDown)->AnalogValue : 0.0f);
    cameraStickX.store(connected ? ImGui::GetKeyData(ImGuiKey_GamepadRStickRight)->AnalogValue -
        ImGui::GetKeyData(ImGuiKey_GamepadRStickLeft)->AnalogValue : 0.0f);
    if (rawConnected)
    {
        const auto axis = [](SHORT value, int deadzone) {
            const float magnitude = std::fabs(static_cast<float>(value));
            if (magnitude <= deadzone) return 0.0f;
            const float normalized = (std::min)((magnitude - deadzone) / (32767.0f - deadzone), 1.0f);
            return std::copysign(normalized, static_cast<float>(value));
        };
        stickX.store(axis(controller.Gamepad.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE));
        stickY.store(axis(controller.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE));
        cameraStickX.store(axis(controller.Gamepad.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE));
    }
    controllerSample.store(GetTickCount64());
}
bool Flight::CanDriveCarsPreference()
{
    const uintptr_t player = *(uintptr_t*)(modulebase + 0x81AEA8);
    return player && (player == drivingPermissionPlayer ? originalDrivingPermission : *(bool*)(player + 0x13BC));
}
void Flight::SetCanDriveCarsPreference(bool enabled)
{
    const uintptr_t player = *(uintptr_t*)(modulebase + 0x81AEA8);
    if (!player) return;
    if (player == drivingPermissionPlayer) originalDrivingPermission = enabled;
    else *(bool*)(player + 0x13BC) = enabled;
}
void Flight::Deactivate()
{
    RestoreDrivingPermission();
    toggle5=toggle7=toggle16=playerFlyEnabled=false;
    cleanupComplete.store(false);
    cleanupRequested.store(true);
    buttons.store(0);
}
bool Flight::CleanupComplete()
{
    return cleanupComplete.load();
}
bool Flight::PrepareUnloadOnGameThread()
{
    // EndScene runs on the same game thread after simulation. It continues
    // during menus, where physics callbacks cannot service this request.
    // Reuse the existing restoration rather than waiting for another update.
    if (cleanupRequested.exchange(false)) CleanupOnGameThread();
    return cleanupComplete.load();
}
bool Flight::InstallNativeHooks()
{
    const wchar_t* libraries[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
    for (const auto* library : libraries)
        if ((controllerLibrary = GetModuleHandleW(library)) != nullptr) break;
    if (!controllerLibrary)
    {
        controllerLibrary = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        ownsControllerLibrary = controllerLibrary != nullptr;
    }
    if (controllerLibrary)
        getControllerState = reinterpret_cast<GetControllerState>(GetProcAddress(controllerLibrary, "XInputGetState"));
    return TRAINER_LOG_STATUS("MH_CreateHook CPhysical_IntegrateMotion",
        MH_CreateHook((void*)(modulebase+0x698B0),&IntegrateVehicle,
            reinterpret_cast<void**>(&originalVehicleIntegrator))) == MH_OK;
}
void __fastcall ApplyVehiclePhysicsVelocity(uintptr_t entity)
{
    if (vehicleCommand.entity != entity) return;
    if (vehicleCommand.horizontal)
    { *(float*)(entity+0x124)=vehicleCommand.x; *(float*)(entity+0x128)=vehicleCommand.y; }
    if (vehicleCommand.vertical) *(float*)(entity+0x12C)=vehicleCommand.z;
}
_declspec(naked) void VehicleGravityHook()
{
    __asm {
        pushad
        mov ecx,esi
        call ApplyVehiclePhysicsVelocity
        popad
        fld dword ptr[esi+0x154]
        jmp[JumpBackVehicleGravity]
    }
}
void __fastcall ApplyFlyPhysicsVelocity(uintptr_t entity)
{
    if (cleanupRequested.exchange(false)) CleanupOnGameThread();
    const uintptr_t player = *(uintptr_t*)(modulebase+0x81AEA8);
    if (!player || entity != player) return;
    playerFlyActive = false;
    if (dllUnloading.load() ||
        (*(int*)(player+0x1310)==0x0D && *(uintptr_t*)(player+0x1554)) || IsPlayerFlySuppressed()) return;
    const Input input = ReadInput();
    const float speed = SelectedSpeed(playerSpeed);
    const float timestep = *(float*)(modulebase+0x81A9A4);
    float x{},y{}; Direction(input,x,y);
    if (toggle7 && input.move && x*x+y*y>0.00001f)
    {
        if (!ClearPath(player,x*speed*timestep,y*speed*timestep,0,false)) x=y=0.0f;
        *(float*)(player+0x124)=*(float*)(player+0x1708)=x*speed;
        *(float*)(player+0x128)=*(float*)(player+0x170C)=y*speed;
        movedPlayer=player; playerMoved=true;
        // Root-motion integration otherwise replaces the requested velocity/heading.
        // Choose native velocity integration for this call, then restore the animation data.
        playerRootMotionOverride = {player, *(float*)(player + 0x172C),
            *(float*)(player + 0x1730), *(float*)(player + 0x1734)};
        *(float*)(player + 0x172C) = *(float*)(player + 0x1730) = *(float*)(player + 0x1734) = 0.0f;
        if (x*x+y*y>0.00001f)
        {
            const float heading=std::atan2(-x,y);
            *(float*)(player+0x1700)=heading; *(float*)(player+0x10)=heading;
            const uintptr_t matrix=*(uintptr_t*)(player+0x14);
            if (matrix) { using SetHeading=void(__thiscall*)(uintptr_t,float);
                ((SetHeading)(modulebase+0x12C20))(matrix,heading); }
        }
    }
    else if (playerMoved && movedPlayer==player) { StopHorizontal(player,true);playerMoved=false; }
    const float clearance=GroundClearance(player);
    lastPlayerClearance=clearance;
    playerFlyActive = playerFlyEnabled && (input.up || clearance>0.12f);
    if (playerFlyActive)
    {
        float vertical=input.up ? speed : (input.down ? -speed : 0.0f);
        if (vertical<0.0f) vertical=-(std::min)(speed,(std::max)(0.0f,clearance-0.05f)/(std::max)(timestep,0.25f));
        if (!ClearPath(player,0,0,vertical*timestep,false)) vertical=0.0f;
        currentPlayerVerticalVelocity=vertical;
        *(float*)(player+0x12C)=*(float*)(player+0x1704)=*(float*)(player+0x1710)=vertical;
    }
    else if (toggle15)
        *(float*)(player+0x12C)=*(float*)(player+0x1704)=*(float*)(player+0x1710)=0.0f;
}
typedef void(__thiscall* _VehicleCameraDirection)(uintptr_t camera);
typedef void(__thiscall* _VehicleCameraBaseDirection)(uintptr_t camera, float* direction);
void __fastcall UpdateVehicleCameraOrbit(uintptr_t camera)
{
    const bool controllerActive = ControllerInputSelected();
    // Boost only native controller follow for this call; other camera stages keep their factor.
    float& followStep = *(float*)(camera + 0x54);
    const float originalFollowStep = followStep;
    const uintptr_t settings = *(uintptr_t*)(camera + 0x108);
    if (controllerActive && (toggle5 || toggle16) && settings &&
        std::isfinite(originalFollowStep) && originalFollowStep > 0.0f)
    {
        const float followRate = *(float*)(settings + 0x50);
        if (std::isfinite(followRate) && followRate > 0.0f)
            followStep = (std::min)(originalFollowStep * 1.35f, 1.0f / followRate);
    }
	((_VehicleCameraDirection)VehicleCameraDirectionOriginal)(camera);
    followStep = originalFollowStep;

	if (!toggle5 && !toggle16)
	{
		vehicleCameraOrbitActive = false;
        vehicleCameraOrbitUpdatedAt = 0;
		return;
	}

    float* cameraDirection = (float*)(camera + 0x10);
    if (controllerActive)
    {
        // Native follow has already run. Never replace it with a persistent world heading.
        const ULONGLONG now = GetTickCount64();
        const float elapsed = vehicleCameraOrbitUpdatedAt ?
            (std::min)((now - vehicleCameraOrbitUpdatedAt) * 0.001f, 0.05f) : 0.0f;
        vehicleCameraOrbitUpdatedAt = now;
        vehicleCameraOrbitActive = false;
        if (!gui::open && GetForegroundWindow() == gui::window &&
            now - controllerSample.load() < 250)
        {
            const float input = cameraStickX.load();
            const float magnitude = (std::min)(std::fabs(input), 1.0f);
            if (magnitude > 0.15f)
            {
                const float normalized = (magnitude - 0.15f) / 0.85f;
                const float delta = -std::copysign(normalized * normalized, input) * 2.0f * elapsed;
                const float cosine = std::cos(delta), sine = std::sin(delta);
                const float x = cameraDirection[0];
                cameraDirection[0] = x * cosine - cameraDirection[1] * sine;
                cameraDirection[1] = x * sine + cameraDirection[1] * cosine;
            }
        }
        return;
    }
	if (!vehicleCameraOrbitActive)
	{
        // Keep a world heading: movement follows the camera, so a velocity-relative
        // orbit would feed the camera's turn back into itself while driving.
        vehicleCameraYaw = std::atan2(cameraDirection[1], cameraDirection[0]);
		vehicleCameraOrbitActive = true;
	}

    const ULONGLONG now = GetTickCount64();
    const float elapsed = vehicleCameraOrbitUpdatedAt ?
        (std::min)((now - vehicleCameraOrbitUpdatedAt) * 0.001f, 0.05f) : 0.0f;
    vehicleCameraOrbitUpdatedAt = now;
    float yawDelta = 0.0f;
    if (!gui::open && GetForegroundWindow() == gui::window)
    {
        const float nativeInput = ((_GetGameInputValue)GetGameInputValue)(0x12, 0);
        const float controllerInput = cameraStickX.load();
        if (GetTickCount64() - controllerSample.load() < 250 && std::fabs(controllerInput) > 0.001f)
        {
            const float magnitude = (std::min)(std::fabs(controllerInput), 1.0f);
            if (magnitude > 0.15f)
            {
                const float normalized = (magnitude - 0.15f) / 0.85f;
                // Raw XInput's horizontal axis has the opposite sign to native camera input.
                yawDelta = -std::copysign(normalized * normalized, controllerInput) * 2.0f * elapsed;

            }
        }
        else
        {
            // Bound the native axis and apply it once per elapsed interval.
            // Mouse response is linear, without the controller's deadzone/curve.
            const float mouseInput = (std::max)(-1.0f, (std::min)(nativeInput, 1.0f));
            yawDelta = mouseInput * 4.8f * elapsed;
        }
    }
    vehicleCameraYaw += yawDelta;
    if (vehicleCameraYaw > 3.14159265f)
        vehicleCameraYaw -= 6.28318531f;
    else if (vehicleCameraYaw < -3.14159265f)
        vehicleCameraYaw += 6.28318531f;

	const float cosine = std::cos(vehicleCameraYaw);
	const float sine = std::sin(vehicleCameraYaw);
    const float horizontalLength = std::sqrt(cameraDirection[0] * cameraDirection[0] +
        cameraDirection[1] * cameraDirection[1]);
    cameraDirection[0] = horizontalLength * cosine;
    cameraDirection[1] = horizontalLength * sine;
}

_declspec(naked) void VehicleCameraDirectionHook()
{
	__asm
	{
		call UpdateVehicleCameraOrbit
		jmp[JumpBackVehicleCamera]
	}
}

_declspec(naked) void TestHookCode7_0()  // View Angles
{
	__asm
	{
	newmem:
		mov[viewAngles2], esi
		cmp byte ptr [toggle7],0x1
		je view1
		cmp byte ptr[toggle15], 0x1
		je view1
		cmp byte ptr[toggle5], 0x1
		je view1
		jmp code

	view1:	
		push eax
		lea eax,[esi+0xCC]
		mov [viewAngles],eax
		pop eax

	code:
		fld dword ptr [esi+0xCC]
		jmp[JumpBack7_0]
	}
}

bool IsPlayerFlySuppressed() noexcept
{
	// ConditionIsNISorCutsceneRunning_Evaluate (+1FD420) checks these states.
	// CutsceneManager_IsRunning (+1BB380) reads the first byte directly.
	if (*reinterpret_cast<const uint8_t*>(modulebase + 0x8FB340) != 0 ||
		*reinterpret_cast<const uint8_t*>(modulebase + 0x1CC5BE4) != 0)
		return true;

	const uintptr_t player = *reinterpret_cast<const uintptr_t*>(modulebase + 0x81AEA8);
	const uintptr_t actions = player ? *reinterpret_cast<const uintptr_t*>(player + 0x2E0) : 0;
	// Use the same native lock-on request as greet/taunt, respecting input bindings.
	// No target is required: holding lock-on alone pauses fly movement.
	return actions && (*reinterpret_cast<const uint8_t*>(actions + 0x5C) & 3) != 0;
}

_declspec(naked) void FlyPhysicsVelocityHook()
{
	__asm
	{
		pushad
		mov ecx, esi
		call ApplyFlyPhysicsVelocity
		popad
		test byte ptr[esi + 0x1BD], 0x1
		jmp[JumpBack7_2]
	}
}

_declspec(naked) void FinalVerticalFlyVelocityHook()
{
	__asm
	{
		cmp byte ptr[playerFlyActive], 0x1
		jne CheckNoClipVertical
		pushad
		call IsPlayerFlySuppressed
		test al, al
		popad
		jnz CheckNoClipVertical
		push ebx
		mov ebx, [modulebase]
		cmp esi, [ebx + 0x81AEA8]
		pop ebx
		je ApplyFinalPlayerVertical
		jmp CheckNoClipVertical

	CheckNoClipVertical:
		cmp byte ptr[toggle15], 0x1
		jne OriginalFinalVerticalLoad
		push ebx
		mov ebx, [modulebase]
		cmp esi, [ebx + 0x81AEA8]
		pop ebx
		je ApplyFinalZeroVertical

	ApplyFinalPlayerVertical:
		fld dword ptr[currentPlayerVerticalVelocity]
		fst dword ptr[esi + 0x12C]
		fstp dword ptr[esi + 0x1704]
		jmp OriginalFinalVerticalLoad

	ApplyFinalZeroVertical:
		fldz
		fst dword ptr[esi + 0x12C]
		fstp dword ptr[esi + 0x1704]

	OriginalFinalVerticalLoad:
		fld dword ptr[esi + 0x1704]
		jmp[JumpBackFlyVertical]
	}
}

void Flight::InstallInlineHooks()
{
    // Native poll has completed; intercept action 9 before the shared event dispatcher.
    const uintptr_t dispatchAddress = modulebase + 0x33857F;
    JumpBackEmergencyInput = dispatchAddress + 8;
    SkipEmergencyInputDispatch = modulebase + 0x33860A;
    if (std::memcmp((void*)dispatchAddress, "\x84\xC0\x0F\x84\x83\x00\x00\x00", 8) != 0)
        throw std::runtime_error("Emergency exit input dispatcher bytes differ");
    emergencyInputHookInstalled = TRAINER_LOG_BOOL("Hook EmergencyExitInputDispatchHook",
        Hook((void*)dispatchAddress, (void*)EmergencyExitInputDispatchHook, 8));
    if (!emergencyInputHookInstalled) throw std::runtime_error("Unable to hook emergency exit input");
	//  Fly, Super Run hooks  //
	// View Angles hook
	DWORD module_address7_0 = modulebase + 0x101B6F;
	JumpBack7_0 = module_address7_0 + 6;
	TRAINER_LOG_BOOL("Hook TestHookCode7_0", Hook((void*)module_address7_0, (void*)TestHookCode7_0, 6));
	// Player Velocity hook
	/*DWORD module_address7_1 = modulebase + 0x69B34;
	JumpBack7_1 = module_address7_1 + 6;
	Hook((void*)module_address7_1, (void*)TestHookCode7_1, 6);*/
	// Override fly velocity after the entity calculates gravity/motion, then let
	// the game's original collision-aware XYZ integration run.
	DWORD module_address7_2 = modulebase + 0x7D7DF;
	JumpBack7_2 = module_address7_2 + 7;
	TRAINER_LOG_BOOL("Hook FlyPhysicsVelocityHook", Hook((void*)module_address7_2, (void*)FlyPhysicsVelocityHook, 7));
	DWORD finalVerticalVelocityAddress = modulebase + 0x7DA45;
	JumpBackFlyVertical = finalVerticalVelocityAddress + 6;
	TRAINER_LOG_BOOL("Hook FinalVerticalFlyVelocityHook", Hook((void*)finalVerticalVelocityAddress, (void*)FinalVerticalFlyVelocityHook, 6));
	// Apply prepared velocity after native gravity; integration remains native.
	DWORD vehicleGravityAddress = modulebase + 0x698E2;
	JumpBackVehicleGravity = vehicleGravityAddress + 6;
	TRAINER_LOG_BOOL("Hook VehicleGravityHook", Hook((void*)vehicleGravityAddress, (void*)VehicleGravityHook, 6));

	// Replace the vehicle camera's digital left/right selection with a
	// proportional, persistent 360-degree orbit while vehicle cheats are active.
	DWORD vehicleCameraDirectionAddress = modulebase + 0x10AEDE;
	VehicleCameraDirectionOriginal = modulebase + 0x10A790;
	VehicleCameraBaseDirection = modulebase + 0x10A400;
	GetGameInputValue = modulebase + 0x338840;
	JumpBackVehicleCamera = vehicleCameraDirectionAddress + 5;
	TRAINER_LOG_BOOL("Hook VehicleCameraDirectionHook", Hook((void*)vehicleCameraDirectionAddress, (void*)VehicleCameraDirectionHook, 5));
		
}

void Flight::RestoreInlineHooks()
{
    RestoreDrivingPermission();
    emergencyInputConsumed = false;
    if (emergencyInputHookInstalled)
        setmemory_back((void*)(modulebase + 0x33857F),
            (BYTE*)"\x84\xC0\x0F\x84\x83\x00\x00\x00", 8);
    emergencyInputHookInstalled = false;
    getControllerState = nullptr;
    if (ownsControllerLibrary && controllerLibrary) FreeLibrary(controllerLibrary);
    controllerLibrary = nullptr; ownsControllerLibrary = false;
		//  Fly, Super Run //
	// View Angles restore
	DWORD module_address7_0 = modulebase + 0x101B6F;
	setmemory_back((void*)module_address7_0, (BYTE*)"\xD9\x86\xCC\x00\x00\x00", 6);
	// Player Velocity restore
	/*DWORD module_address7_1 = modulebase + 0x69B34;
	setmemory_back((void*)module_address7_1, (BYTE*)"\xD9\x9E\x2C\x01\x00\x00", 6);*/
	// Fly physics velocity restore
	DWORD module_address7_2 = modulebase + 0x7D7DF;
	setmemory_back((void*)module_address7_2, (BYTE*)"\xF6\x86\xBD\x01\x00\x00\x01", 7);
	DWORD finalVerticalVelocityAddress = modulebase + 0x7DA45;
	setmemory_back((void*)finalVerticalVelocityAddress, (BYTE*)"\xD9\x86\x04\x17\x00\x00", 6);
	DWORD vehicleGravityAddress = modulebase + 0x698E2;
	setmemory_back((void*)vehicleGravityAddress, (BYTE*)"\xD9\x86\x54\x01\x00\x00", 6);

	// Vehicle camera direction update restore
	DWORD vehicleCameraDirectionAddress = modulebase + 0x10AEDE;
	setmemory_back((void*)vehicleCameraDirectionAddress, (BYTE*)"\xE8\xAD\xF8\xFF\xFF", 5);

}
