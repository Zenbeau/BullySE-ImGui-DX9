#include <stdexcept>
#include <vector>
#include <thread>
#include <ctime>
#include <windows.h>
#include <cstdint>
#include <cmath>
#include <limits>

#include <fstream>   // for std::ifstream
#include <string>    // for std::string, std::getline
#include <sstream>   // for parsing menu color settings
#include <algorithm> // for std::clamp

// for loading images
//#include <D3dx9tex.h>  
//#pragma comment(lib, "D3dx9")

// for playing sounds
#include <mmsystem.h>
#pragma comment(lib, "Winmm.lib")

#include "../ext/imgui/imgui.h"
#include "../ext/imgui/imgui_impl_win32.h"
#include "../ext/imgui/imgui_impl_dx9.h"
#include "gui.h"
#include "../ext/assets/font.h"

// Function for access rights to a specific memory with specific length ... setting bytes / hook/inject
bool Hook(void* hookAddress, void* functionA, int length)
{
	if (length < 5)
		return false;

	DWORD protection;
	VirtualProtect(hookAddress, length, PAGE_EXECUTE_READWRITE, &protection);

	memset(hookAddress, 0x90, length);

	DWORD relativeAddress = ((DWORD)functionA - (DWORD)hookAddress) - 5;

	*(BYTE*)hookAddress = 0xE9; // is jmp instruction in assembly
	*(DWORD*)((DWORD)hookAddress + 1) = relativeAddress;

	DWORD temp;
	VirtualProtect(hookAddress, length, protection, &temp);
}

// Function for restoring bytes back 
void setmemory_back(void* AddressHere, BYTE* value, unsigned int Length)
{
	DWORD Protector;
	VirtualProtect((LPVOID)AddressHere, Length, PAGE_EXECUTE_READWRITE, &Protector);

	//memcpy(AddressHere, value, Length);
	memcpy(AddressHere, (BYTE*)value, Length);
	DWORD Temporary;

	VirtualProtect((LPVOID)AddressHere, Length, Protector, &Temporary);
}

namespace mem
{
	uintptr_t FindAddress(uintptr_t ptr, std::vector<unsigned int> offsets)
	{
		uintptr_t address = ptr;
		for (unsigned int i = 0; i < offsets.size(); ++i)
		{
			address = *(uintptr_t*)address;

			if (address == NULL)
			{
				break;
			}

			address += offsets[i];
		}
		return address;
	}
}

uintptr_t Get_Player_Object()  // player object only (unshared)
{
	return *(uintptr_t*)(modulebase + 0x81AEA8);
}

//_declspec(naked) void TestHookCode17_0()  // Invulnerable (melee attacks & grapple)
//{
//	__asm
//	{
//	newmem:
//		cmp byte ptr [toggle17], 0x0
//		je code
//		push eax
//		mov eax,[modulebase]
//		cmp ebx,[eax + 0x81AEA8]  //; ebx is damager
//		pop eax
//		je code   //; skip to code if the damager is player
//		ret 0x10  //; if the damager is not player, enable no collision
//		
//	code:
//		sub esp, 0x14
//		push ecx
//		mov ecx, [modulebase]
//		cmp word ptr [ecx + 0x81AE88], 0xFFFF
//		pop ecx
//		jmp [JumpBack17_0]
//	}
//}

/* LEGACY INVULNERABLE: (but npc can still grab me, Jimmy shoves them off immediately)
_declspec(naked) void TestHookCode17()  // Legacy Invulnerable (melee attacks & projectiles)
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle17], 0x0
		je code
		
		push edx
		mov edx, [modulebase]
		cmp ecx, [edx + 0x81AEA8]  //; victims -> ecx, [esp+64]. damagers -> eax, [esp+C], [esp+60], [esp+148], [esp+158]
		pop edx
		jne code   //; skip to code if the victim is not player
		ret 0x48  //; if the victim is player, enable no collision

	code:
		sub esp, 0x38
		push ebx
		push ebp
		jmp[JumpBack17]
	}
}
*/

// IMPROVED INVULNERABLE: full no-collision for strikes & grapples.
_declspec(naked) void TestHookCode17_1()  // Improved Invulnerable 1/3 (all three hooks are required)
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle17], 0x0
		je code

		push eax
		mov eax, [modulebase]
		mov eax, [eax + 0x81AEA8]
		cmp [ebp], eax
		jne restore
		cmp [esp + 0x0C], eax
		jne restore
		mov [esp + 0x0C], edi

	restore:
		pop eax

	code:
		mov ecx, edi
		fld dword ptr[esp + 0x68]
		jmp[JumpBack17_1]
	}
}

_declspec(naked) void TestHookCode17_2()  // Improved Invulnerable 2/3 (all three hooks are required)
{
	__asm
	{
	newmem:
		mov edi, [ebp]
		cmp byte ptr[toggle17], 0x0
		je code

		push eax
		mov eax, [modulebase]
		cmp edi, [eax + 0x81AEA8]
		pop eax
		jne code
		xchg edi, [esp + 0x14]

	code:
		fld dword ptr[ebp + 0x4]
		jmp[JumpBack17_2]
	}
}

_declspec(naked) void TestHookCode17_3()  // Improved Invulnerable 3/3 (all three hooks are required)
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle17], 0x0
		je code

		push eax
		mov eax, [modulebase]
		mov eax, [eax + 0x81AEA8]
		cmp [ebp], eax
		jne restore
		cmp [esp + 0x18], eax
		jne restore
		mov [esp + 0x18], edi

	restore:
		pop eax

	code:
		push -1
		lea ecx, [esi + 0x60]
		jmp[JumpBack17_3]
	}
}

_declspec(naked) void TestHookCode0()  // Player Godmode & Ally Godmode
{
	__asm
	{
	newmem:
		push edx
		cmp byte ptr [toggle0], 0x0
		je originalcode

		mov edx, [modulebase]
		cmp ecx, [edx + 0x81AEA8]  // compare to player gameObject
		jne code
		jmp Godmode2

	Godmode2:
		fld dword ptr[ecx + 0x1CBC]  // push health cap into the FPU register
		fstp dword ptr[ecx + 0x1CB8]  // pop health cap from FPU register into current health
		pop edx
		ret 4  // return on health function for Godmode

	code:
		mov edx, [modulebase]
		mov edx, [edx + 0x81AEA8]
		test edx, edx  // null check not needed here, but eh still gonna put it lol
		je originalcode
		mov edx, [edx + 0x310]
		test edx, edx
		je originalcode
		cmp ecx, [edx + 0xAC]  // giving Ally 1 Godmode
		je Godmode2
		cmp ecx, [edx + 0xB0]  // giving Ally 2 Godmode
		je Godmode2
		jmp originalcode

	originalcode:
		pop edx

		push ebx
		mov ebx, ecx
		fld dword ptr[ebx + 0x1CB8]
		jmp [JumpBack0]

	}
}

_declspec(naked) void TestHookCode1()  // Super, Ultra Damage, Damage Multiplier
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle1_1], 0x1
		je ultraDmg
		cmp byte ptr[toggle1_0], 0x1
		je superDmg
		cmp byte ptr[toggle1_2], 0x1
		je DmgMultiplier
		jmp code

	superDmg:
		push esi
		mov esi, [modulebase]
		cmp ecx, [esi + 0x81AEA8]
		je point_A
		cmp edi, [esi + 0x81AEA8]
		pop esi
		jne code
		movss xmm0, [ebx + 0x1CB8]
		subss xmm0, [DmgVal1_0]
		movss [ebx + 0x1CB8], xmm0
		jmp[JumpBack1]
	
	ultraDmg:
		push esi
		mov esi, [modulebase]
		cmp ecx, [esi + 0x81AEA8]
		je point_A
		cmp edi, [esi + 0x81AEA8]
		pop esi
		jne code
		movss xmm0, [ebx + 0x1CB8]
		subss xmm0, [DmgVal1_1]
		movss[ebx + 0x1CB8], xmm0
		jmp[JumpBack1]

	DmgMultiplier:
		push esi
		mov esi, [modulebase]
		cmp ecx, [esi + 0x81AEA8]
		je point_A
		cmp edi, [esi + 0x81AEA8]
		pop esi
		jne code
		fld dword ptr [esp + 0x1C]
		fmul dword ptr [Dmg_Multiplier]
		fsubr dword ptr [ebx + 0x1CB8]
		fstp dword ptr [ebx + 0x1CB8]
		jmp [JumpBack1]

	point_A:
		pop esi

	code:
		fst dword ptr[ebx + 0x1CB8]
		jmp[JumpBack1]
	}
}

// ORIGINAL REVERSE DAMAGE (when enabled, npc flinching isn't reversed, however they take damage when they hit me)
_declspec(naked) void TestHookCode2()
{
	__asm
	{
		cmp byte ptr[toggle2], 0x0
		je code

		push ebx
		mov ebx, [modulebase]
		cmp ecx, [ebx + 0x81AEA8]  // victim is player
		pop ebx
		jne code

		xchg ecx, [esp + 0x4]      // swap victim with attacker

		code:
		call[callback]
			jmp[JumpBack2]
	}
}

_declspec(naked) void TestHookCode3()  // Infinite Ammo
{
	__asm
	{
	newmem:
		cmp byte ptr [toggle3],0x0
		je code
		test ecx, ecx
		mov ax,[write_ammo]
		mov [esi], ax
		jmp [JumpBack3]
		
		
	code:
		test ecx,ecx
		mov [esi],ax
		jmp [JumpBack3]
	}
}

_declspec(naked) void TestHookCode4_0()  // Freeze Trouble Meter (access)
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle4], 0x0
		je code
		push ebx
		mov ebx,[trouble_meter]
		mov [ebp + 0x1D40],ebx
		pop ebx

	code:
		mov esi, [ebp + 0x1D40]
		jmp[JumpBack4_0]
	}
}

_declspec(naked) void TestHookCode4_1()  // Freeze Trouble Meter (write)
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle4], 0x0
		je code
		mov ecx, [trouble_meter]

	code:
		mov [esi + 0x1D40], ecx
		jmp[JumpBack4_1]
	}
}

//_declspec(naked) void TestHookCode5()  // Max Money
//{
//	__asm
//	{
//	newmem:
//		cmp byte ptr[toggle5], 0x0
//		je code
//		push ebx
//		mov ebx,[write_money]
//		mov[ecx + 0x1CA0],ebx
//		pop ebx
//
//	code :
//		mov edx, [ecx + 0x1CA0]
//		jmp[JumpBack5]
//	}
//}

float XPos = 0.0f;
float YPos = 0.0f;
float ZPos = 0.0f;
float XPos2 = 0.0f;
float YPos2 = 0.0f;
float ZPos2 = 0.0f;

void SaveLocation()  // Save Location for Teleport
{
	uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });
	
	if (playerObj)
	{
		// Save Current Location Coordinates
		XPos = *(float*)((uintptr_t)playerObj + 0x0);
		YPos = *(float*)((uintptr_t)playerObj + 0x4);
		ZPos = *(float*)((uintptr_t)playerObj + 0x8);
	}
}

void LoadLocation()  // Teleport to Saved Location
{
	uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });

	if (playerObj)
	{
		// Save Coordinates for Undo Teleport
		XPos2 = *(float*)((uintptr_t)playerObj + 0x0);
		YPos2 = *(float*)((uintptr_t)playerObj + 0x4);
		ZPos2 = *(float*)((uintptr_t)playerObj + 0x8);

		if (XPos != 0 && YPos != 0 && ZPos != 0)
		{
			// Load Coordinates to Teleport to Saved Location
			*(float*)((uintptr_t)playerObj + 0x0) = XPos;
			*(float*)((uintptr_t)playerObj + 0x4) = YPos;
			*(float*)((uintptr_t)playerObj + 0x8) = ZPos + 50.0f;  // teleport in sky to prevent falling through ground
		}
	}
}

void UndoLocation()
{
	uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });

	if (playerObj && XPos2 != 0 && YPos2 != 0 && ZPos2 != 0)
	{
		*(float*)((uintptr_t)playerObj + 0x0) = XPos2;
		*(float*)((uintptr_t)playerObj + 0x4) = YPos2;
		*(float*)((uintptr_t)playerObj + 0x8) = ZPos2 + 50.0f;  // teleport in sky to prevent falling through ground
	}
}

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
typedef void(__thiscall* _SetEntityPosition)(uintptr_t entity, float x, float y, float z);
typedef void(__thiscall* _RefreshEntitySpatial)(uintptr_t entity);

static bool bikeEmergencyExitPending = false;
static bool bikeEmergencyExitDismountRequested = false;
static uintptr_t bikeEmergencyExitVehicle = 0;
static GameVector3 bikeEmergencyExitLandingPosition{};
static DWORD bikeEmergencyExitStartedAt = 0;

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

void UpdateCustomFpsLimit()
{
	const std::uint64_t gameFrameCounter = *(std::uint64_t*)(modulebase + 0x7CBC50);
	const std::uint64_t counterFrequency = *(std::uint64_t*)(modulebase + 0x7CBC58);

	// EndScene is intentionally allowed to run more than once per game frame.
	// Bully's own timer counter changes only for a real game-frame update, so
	// duplicate rendering-hook calls carrying the same timestamp are ignored.
	if (gameFrameCounter != 0 && counterFrequency != 0 && gameFrameCounter != lastGameFrameCounter)
	{
		if (fpsSampleStartCounter == 0)
		{
			fpsSampleStartCounter = gameFrameCounter;
			fpsSampleFrameCount = 0;
		}
		else if (gameFrameCounter > fpsSampleStartCounter)
		{
			++fpsSampleFrameCount;
			const double elapsedSeconds =
				(double)(gameFrameCounter - fpsSampleStartCounter) / (double)counterFrequency;
			if (elapsedSeconds >= 0.5)
			{
				measuredGameFps = (float)((double)fpsSampleFrameCount / elapsedSeconds);
				fpsSampleStartCounter = gameFrameCounter;
				fpsSampleFrameCount = 0;
			}
		}

		lastGameFrameCounter = gameFrameCounter;
	}

	int* runtimeFpsLimit = (int*)(modulebase + 0x7CBC48);

	if (customFpsEnabled)
	{
		if (!originalFpsLimitCaptured)
		{
			originalRuntimeFpsLimit = *runtimeFpsLimit;
			originalFpsLimitCaptured = true;
		}

		const int requestedLimit = committedFpsLimit == 0
			? (std::numeric_limits<int>::max)()
			: committedFpsLimit;
		*runtimeFpsLimit = requestedLimit;
	}
	else if (originalFpsLimitCaptured)
	{
		*runtimeFpsLimit = originalRuntimeFpsLimit;
		originalFpsLimitCaptured = false;
	}
}

void RestoreCustomFpsLimit()
{
	if (!originalFpsLimitCaptured)
		return;

	*(int*)(modulebase + 0x7CBC48) = originalRuntimeFpsLimit;
	originalFpsLimitCaptured = false;
}

void Vehicle_Speed()
{
	if (bikeEmergencyExitPending)
		return;

	float currentSpeed = vehicleSpeed;

	if (GetAsyncKeyState('T'))  // Speed up
	{
		currentSpeed = vehicleSpeed * 2.0f;
	}
	else if (GetAsyncKeyState('G'))  // Slow down
	{
		currentSpeed = vehicleSpeed * 0.5f;
	}

	const bool settlingOnGround = vehicleLandingRequested && (GetAsyncKeyState(VK_CAPITAL) & 0x8000);
	if ((GetAsyncKeyState(VK_LSHIFT) & 0x8000) && viewAngles2 && !settlingOnGround)  // Forwards
	{
		uintptr_t vehiclePhysics{};
		float* coordinates{};
		if (GetCurrentVehicleMovementData(vehiclePhysics, coordinates))
		{
			float VectorX = *(float*)(uintptr_t)(viewAngles2 + 0xCC + 0x4);
			float VectorY = *(float*)(uintptr_t)(viewAngles2 + 0xCC + 0x8);
			coordinates[0] += currentSpeed * -VectorX;
			coordinates[1] += currentSpeed * -VectorY;
		}
	}
}

void Vehicle_Fly()
{
	if (bikeEmergencyExitPending)
	{
		// Let the grounded bike use normal gravity and collision until its native
		// dismount has finished.
		vehicleLandingRequested = true;
		return;
	}

	float currentSpeed = vehicleSpeed;
	vehicleLandingRequested = false;

	if (GetAsyncKeyState('T'))  // Speed up
	{
		currentSpeed = vehicleSpeed * 5.0f;
	}
	else if (GetAsyncKeyState('G'))  // Slow down
	{
		currentSpeed = vehicleSpeed * 0.25f;
	}

	float verticalMovement = 0.0f;
	if (GetAsyncKeyState(VK_SPACE) & 0x8000)  // Upwards
		verticalMovement = currentSpeed;
	else if (GetAsyncKeyState(VK_CAPITAL) & 0x8000)  // Downwards
		verticalMovement = -currentSpeed;

	uintptr_t vehiclePhysics{};
	float* coordinates{};
	if (!GetCurrentVehicleMovementData(vehiclePhysics, coordinates))
		return;

	if (verticalMovement != 0.0f)
	{
		if (verticalMovement > 0.0f)
		{
			coordinates[2] += verticalMovement;
		}
		else
		{
			GameVector3 start{ coordinates[0], coordinates[1], coordinates[2] };
			if (IsVehicleDescentClear(vehiclePhysics, start, verticalMovement))
			{
				coordinates[2] += verticalMovement;
			}
			else
			{
				// Once the wider downward probe reaches ground, stop forward writes and
				// let the game's normal collision response settle the bike for exit.
				vehicleLandingRequested = true;
				return;
			}
		}
	}

	// +0x12C is the shared CPhysical Z velocity used by the game's integrator.
	// The old +0x1704/+0x1710 writes are player/bike-controller-specific and are
	// not safe fields to write on the generic car object returned by +0x1554.
	*(float*)(vehiclePhysics + 0x12C) = 0.0f;

	// Angular velocity lives at +0x130/+0x134/+0x138. Suppress it only when
	// there is no ground close beneath the vehicle, preserving normal turning,
	// suspension, slopes, and collision response while driving on the ground.
	GameVector3 airborneProbe{ coordinates[0], coordinates[1], coordinates[2] };
	if (IsVehicleDescentClear(vehiclePhysics, airborneProbe, -2.0f))
	{
		*(float*)(vehiclePhysics + 0x130) = 0.0f;
		*(float*)(vehiclePhysics + 0x134) = 0.0f;
		*(float*)(vehiclePhysics + 0x138) = 0.0f;
	}
}

typedef void(__thiscall* _VehicleCameraDirection)(uintptr_t camera);
typedef void(__thiscall* _VehicleCameraBaseDirection)(uintptr_t camera, float* direction);
typedef float(__cdecl* _GetGameInputValue)(int action, int controller);

void __fastcall UpdateVehicleCameraOrbit(uintptr_t camera)
{
	((_VehicleCameraDirection)VehicleCameraDirectionOriginal)(camera);

	if (!toggle5 && !toggle16)
	{
		vehicleCameraOrbitActive = false;
		return;
	}

	float baseDirection[3]{};
	((_VehicleCameraBaseDirection)VehicleCameraBaseDirection)(camera, baseDirection);

	float* cameraDirection = (float*)(camera + 0x10);
	if (!vehicleCameraOrbitActive)
	{
		const float dot = baseDirection[0] * cameraDirection[0] + baseDirection[1] * cameraDirection[1];
		const float cross = baseDirection[0] * cameraDirection[1] - baseDirection[1] * cameraDirection[0];
		vehicleCameraYaw = std::atan2(cross, dot);
		vehicleCameraOrbitActive = true;
	}

	const float horizontalInput = ((_GetGameInputValue)GetGameInputValue)(0x12, 0);
	if (std::fabs(horizontalInput) > 0.001f)
	{
		vehicleCameraYaw += horizontalInput * 0.08f;
		if (vehicleCameraYaw > 3.14159265f)
			vehicleCameraYaw -= 6.28318531f;
		else if (vehicleCameraYaw < -3.14159265f)
			vehicleCameraYaw += 6.28318531f;
	}

	const float cosine = std::cos(vehicleCameraYaw);
	const float sine = std::sin(vehicleCameraYaw);
	cameraDirection[0] = baseDirection[0] * cosine - baseDirection[1] * sine;
	cameraDirection[1] = baseDirection[0] * sine + baseDirection[1] * cosine;
	cameraDirection[2] = baseDirection[2];
}

_declspec(naked) void VehicleCameraDirectionHook()
{
	__asm
	{
		call UpdateVehicleCameraOrbit
		jmp[JumpBackVehicleCamera]
	}
}

void Refill_Health()
{
	DWORD health_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x1CB8 });
	DWORD health_cap_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x1CBC });

	if (health_ptr && health_cap_ptr)
	{
		*(float*)health_ptr = *(float*)health_cap_ptr;
	}
}

void KO_Player()
{
	/*DWORD health_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x1CB8 });
	
	if (health_ptr)
	{
		*(float*)health_ptr = 0.00f;
	}*/

	uintptr_t playerX_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x14, 0x30 });
	uintptr_t playerY_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x14, 0x34 });
	uintptr_t playerZ_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x14, 0x38 });

	if (playerZ_ptr)
	{
		*(float*)playerX_ptr = 0.0f;
		*(float*)playerY_ptr = 0.0f;
		*(float*)playerZ_ptr = -50.0f;
	}
}

void InstantLawnMow()
{
	DWORD lawnMow_ptr = mem::FindAddress(modulebase + 0x1CC8704, { 0x27C }); // current lawn mowing progress
	DWORD lawnMowCap_ptr = mem::FindAddress(modulebase + 0x1CC8704, { 0x278 });  // lawn mowing progress max cap

	if (lawnMow_ptr && lawnMowCap_ptr)
	{
		*(DWORD*)lawnMow_ptr = (*(DWORD*)lawnMowCap_ptr) - 20;
	}
}

void ForwardTime()
{
	if (!modulebase)
		return;

	// The game's own routine normalizes minutes into hours/days and refreshes
	// time-dependent state. Directly adding to the minute byte loses minutes.
	using AddGameMinutes = void(__cdecl*)(unsigned int);
	reinterpret_cast<AddGameMinutes>(modulebase + 0x25D80)(60);
}

void ReverseTime()
{
	if (!modulebase)
		return;

	auto* hours = reinterpret_cast<BYTE*>(modulebase + 0x7CEB4B);
	auto* days = reinterpret_cast<unsigned int*>(modulebase + 0x7CEB4C);

	if (*hours > 23)
		return;

	if (*hours > 0)
	{
		--(*hours);
	}
	else
	{
		*hours = 23;
		if (*days > 0)
			--(*days);
	}

	using RefreshGameTime = void(__cdecl*)();
	reinterpret_cast<RefreshGameTime>(modulebase + 0x113030)();
}

void AddMoney250()
{
	DWORD money_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x1CA0 });

	if (money_ptr) {
		*(DWORD*)money_ptr += 25000000;
	}
}

//_declspec(naked) void TestHookCode6()  // Max Tickets
//{
//	__asm
//	{
//	newmem:
//		cmp byte ptr[toggle6], 0x0
//		je code
//		cmp ebp,0x1F
//		jne code
//		push ecx
//		push edx
//		mov ecx,[modulebase]
//		mov edx,[write_tickets]
//		lea ecx,[ecx + 0x8F0060]
//		mov [eax * 4 + ecx],edx
//		pop edx
//		pop ecx
//				
//	code:
//		push ecx
//		mov ecx, [modulebase]
//		lea ecx, [ecx + 0x8F0060]
//		mov eax, [eax * 4 + ecx]
//		pop ecx
//		jmp[JumpBack6]
//	}
//}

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

//_declspec(naked) void TestHookCode7_1()  // Player Velocity
//{
//	__asm
//	{
//	newmem:
//		cmp byte ptr [toggle7],0x0
//		je code
//		push ebx
//		mov ebx,[modulebase]
//		cmp esi,[ebx+0x81AEA8]
//		pop ebx
//		jne code
//		push eax
//		lea eax,[esi+0x124]
//		mov [pVelocity],eax
//		pop eax
//
//	code:
//		fstp dword ptr [esi+0x12C]
//		jmp[JumpBack7_1]
//	}
//}

// Fly/Super Run
void Player_Speed()
{
	float currentSpeed = playerSpeed;

	if (GetAsyncKeyState('T') & 0x8000)  // Speed up
	{
		currentSpeed = playerSpeed * 2.0f;
	}
	else if (GetAsyncKeyState('G') & 0x8000)  // Slow down
	{
		currentSpeed = playerSpeed * 0.2f;
	}

	currentPlayerVerticalVelocity = 0.0f;
	if (GetAsyncKeyState(VK_SPACE) & 0x8000)  // Upwards
	{
		currentPlayerVerticalVelocity = currentSpeed;
	}
	else if (GetAsyncKeyState(VK_CAPITAL) & 0x8000)  // Downwards
	{
		currentPlayerVerticalVelocity = -currentSpeed;
	}

	playerForwardVelocityActive = false;
	if ((GetAsyncKeyState(VK_LSHIFT) & 0x8000) && viewAngles2)  // Forwards
	{
		float VectorX = *(float*)(viewAngles2 + 0xCC + 0x4);
		float VectorY = *(float*)(viewAngles2 + 0xCC + 0x8);
		currentPlayerForwardVelocityX = currentSpeed * (VectorX * -1.0f);
		currentPlayerForwardVelocityY = currentSpeed * (VectorY * -1.0f);
		playerForwardVelocityActive = true;
	}

}

void __fastcall ApplyFlyPhysicsVelocity(uintptr_t entity)
{
	if (!entity)
		return;

	uintptr_t player = *(uintptr_t*)(modulebase + 0x81AEA8);
	if (!player)
		return;

	if (entity == player)
	{
		if (toggle7)
		{
			*(float*)(entity + 0x12C) = currentPlayerVerticalVelocity;
			*(float*)(entity + 0x1704) = currentPlayerVerticalVelocity;
			*(float*)(entity + 0x1710) = currentPlayerVerticalVelocity;

			if (playerForwardVelocityActive)
			{
				*(float*)(entity + 0x124) = currentPlayerForwardVelocityX;
				*(float*)(entity + 0x128) = currentPlayerForwardVelocityY;
				*(float*)(entity + 0x1708) = currentPlayerForwardVelocityX;
				*(float*)(entity + 0x170C) = currentPlayerForwardVelocityY;
			}
		}
		else if (toggle15)
		{
			*(float*)(entity + 0x12C) = 0.0f;
			*(float*)(entity + 0x1704) = 0.0f;
			*(float*)(entity + 0x1710) = 0.0f;
		}
	}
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
		cmp byte ptr[toggle7], 0x1
		jne CheckNoClipVertical
		push ebx
		mov ebx, [modulebase]
		cmp esi, [ebx + 0x81AEA8]
		pop ebx
		je ApplyFinalPlayerVertical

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

_declspec(naked) void VehicleGravityHook()
{
	__asm
	{
		cmp byte ptr[toggle16], 0x1
		jne OriginalVehicleGravityCode
		cmp byte ptr[vehicleLandingRequested], 0x1
		je OriginalVehicleGravityCode

		push eax
		mov eax, [modulebase]
		mov eax, [eax + 0x81AEA8]
		test eax, eax
		jz VehicleGravityMismatch
		cmp dword ptr[eax + 0x1310], 0x0D
		jne VehicleGravityMismatch
		mov eax, [eax + 0x1554]
		cmp esi, eax
		jne VehicleGravityMismatch

		// This runs immediately after the vehicle calculates gravity and before
		// its velocity is integrated into the transform.
		mov dword ptr[esi + 0x12C], 0x00000000

	VehicleGravityMismatch:
		pop eax

	OriginalVehicleGravityCode:
		fld dword ptr[esi + 0x154]
		jmp[JumpBackVehicleGravity]
	}
}

_declspec(naked) void TestHookCode7_2()  // Fly, Super Run
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle15], 0x1
		je NopToFloat
		cmp byte ptr[toggle7], 0x1
		je FreezePlayerZ
		cmp byte ptr[toggle16], 0x1
		je CheckCurrentVehicle

		//push ebx
		//lea ebx,[eax+0x0]
		//mov [pCoords1],ebx  // injection copy
		//pop ebx
		jmp code

	FreezePlayerZ:
		push ebx
		mov ebx, [modulebase]
		cmp esi, [ebx + 0x81AEA8]
		pop ebx
		je SkipZWrite
		jmp code

	CheckCurrentVehicle:
		cmp byte ptr[vehicleLandingRequested], 0x1
		je code
		push ebx
		mov ebx, [modulebase]
		mov ebx, [ebx + 0x81AEA8]
		test ebx, ebx
		jz VehicleMismatch
		cmp dword ptr[ebx + 0x1310], 0x0D
		jne VehicleMismatch
		mov ebx, [ebx + 0x1554]
		cmp esi, ebx
		jne VehicleMismatch
		pop ebx
		jmp SkipZWrite
	VehicleMismatch:
		pop ebx
		jmp code

	NopToFloat:
		push ebx
		mov ebx, [modulebase]
		cmp esi, [ebx + 0x81AEA8]
		pop ebx
		jne code
	SkipZWrite:
		fstp st(0)  // discard the calculated Z while keeping the x87 stack balanced
		pop edi
		pop esi
		jmp[JumpBack7_2]
	
			//Fly:
			//	// fstp dword ptr[eax + 0x08] // Nop to make player Float in Air
			//	pop edi
			//	pop esi
			//	jmp[JumpBack7_2]
	//	cmp[eax + 0x1C], 0xC2AA20
	//	jne code
	//	pushad
	//	push 0xA0  // VK_LSHIFT - Left Shift key (Forward hotkey)
	//	call GetAsyncKeyState
	//	shr ax, 0xF
	//	cmp al, 1
	//	popad
	//	je forward

	//	pushad
	//	push 0x20  // VK_SPACE - Spacebar key (Upward hotkey)
	//	call GetAsyncKeyState
	//	shr ax, 0xF
	//	cmp al, 1
	//	popad
	//	je upward

	//	pushad
	//	push 0x14  // VK_CAPITAL - Caps Lock key (Downward hotkey)
	//	call GetAsyncKeyState
	//	shr ax, 0xF
	//	cmp al, 1
	//	popad
	//	je downward
	//		
	//	//  fstp dword ptr [eax+0x08]  // original code | nopping Z coordinate to make player float
	//	pop edi
	//	pop esi
	//	jmp[JumpBack7_2]

	//forward:
	//	pushad
	//	push 0x20  // VK_SPACE - Spacebar key
	//	call GetAsyncKeyState
	//	shr ax, 0xF
	//	cmp al, 1
	//	popad
	//	je forward_up

	//	pushad
	//	push 0x14  // VK_CAPITAL - Caps Lock key
	//	call GetAsyncKeyState
	//	shr ax, 0xF
	//	cmp al, 1
	//	popad
	//	je forward_down

	//	pushad
	//	push 'T'  // Speed up
	//	call GetAsyncKeyState
	//	shr ax, 0xF
	//	cmp al, 1
	//	popad
	//	je forward2

	//	push ebx
	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x4]             //<-- load yaw vectorX
	//	fmul[negative_float]    //<-- multiply vectorX by -1 cuz it's inverted
	//	fmul[speed]				//<-- multiply vectorX by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x0]             //<-- load player's x coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x0]            //<-- float store and pop to player's x coordinates

	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x8]             //<-- load yaw vectorY
	//	fmul[negative_float]	 //<-- multiply vectorY by -1 cuz it's inverted
	//	fmul[speed]				 //<-- multiply vectorY by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x4]             //<-- load player's y coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x4]            //<-- float store and pop to player's y coordinates
	//	pop ebx

	//	//  fstp dword ptr [eax+0x08]  // nop out Z coordinate to freeze player in the air
	//	pop edi
	//	pop esi
	//	jmp[JumpBack7_2]
	//
	//forward_up:
	//	// the following is to fly upward while also moving forward
	//	push ebx
	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x4]             //<-- load yaw vectorX
	//	fmul[negative_float]	  //<-- multiply vectorX by -1 cuz it's inverted
	//	fmul[speed]				 //<-- multiply vectorX by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x0]             //<-- load player's x coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x0]            //<-- float store and pop to player's x coordinates

	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x8]             //<-- load yaw vectorY
	//	fmul[negative_float]	  //<-- multiply vectorY by -1 cuz it's inverted
	//	fmul[speed]				  //<-- multiply vectorY by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x4]             //<-- load player's y coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x4]            //<-- float store and pop to player's y coordinates
	//	pop ebx

	//	// the following is to fly upward while also moving forward
	//	fld dword ptr[eax + 0x8]            //<-- load player z coordinate
	//	fadd[speed]							 //<-- add speed modifier to bring player up
	//	fstp dword ptr[eax + 0x8]
	//	pop edi
	//	pop esi
	//	jmp[JumpBack7_2]

	//forward_down:
	//	// the following is to fly downward while also moving forward
	//	push ebx
	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x4]             //<-- load yaw vectorX
	//	fmul[negative_float]	  //<-- multiply vectorX by -1 cuz it's inverted
	//	fmul[speed]				 //<-- multiply vectorX by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x0]             //<-- load player's x coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x0]            //<-- float store and pop to player's x coordinates

	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x8]             //<-- load yaw vectorY
	//	fmul[negative_float]	  //<-- multiply vectorY by -1 cuz it's inverted
	//	fmul[speed]					//<-- multiply vectorY by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x4]             //<-- load player's y coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x4]            //<-- float store and pop to player's y coordinates
	//	pop ebx

	//	// the following is to fly downward while also moving forward
	//	fld dword ptr[eax + 0x8]            //<-- load player z coordinate
	//	fsub[speed]							//<-- subtract speed modifier to bring player down
	//	fstp dword ptr[eax + 0x8]
	//	pop edi
	//	pop esi
	//	jmp[JumpBack7_2]

	//upward:
	//	pushad
	//	push 'T'  // Speed up
	//	call GetAsyncKeyState
	//	shr ax, 0xF
	//	cmp al, 1
	//	popad
	//	je upward2
	//	
	//	// the following is to fly upwards only
	//	fld dword ptr[eax + 0x8]             //<-- load player z coordinate
	//	fadd[speed]							 //<-- add speed modifier to bring player up
	//	fstp dword ptr[eax + 0x8]
	//	pop edi
	//	pop esi
	//	jmp[JumpBack7_2]

	//downward:
	//	pushad
	//	push 'T'  // Speed up
	//	call GetAsyncKeyState
	//	shr ax, 0xF
	//	cmp al, 1
	//	popad
	//	je downward2
	//	
	//	// the following is to fly downwards only
	//	fld dword ptr[eax + 0x8]			 //<-- load player z coordinate
	//	fsub[speed]							 //<-- add speed modifier to bring player up
	//	fstp dword ptr[eax + 0x8]
	//	pop edi
	//	pop esi
	//	jmp[JumpBack7_2]
	//				
	//forward2:
	//	pushad
	//	push 0x20  // VK_SPACE - Spacebar key
	//	call GetAsyncKeyState
	//	shr ax, 0xF
	//	cmp al, 1
	//	popad
	//	je forward_up2

	//	pushad
	//	push 0x14  // VK_CAPITAL - Caps Lock key
	//	call GetAsyncKeyState
	//	shr ax, 0xF
	//	cmp al, 1
	//	popad
	//	je forward_down2

	//	push ebx
	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x4]             //<-- load yaw vectorX
	//	fmul[negative_float]    //<-- multiply vectorX by -1 cuz it's inverted
	//	fmul[double_speed]			//<-- multiply vectorX by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x0]             //<-- load player's x coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x0]            //<-- float store and pop to player's x coordinates

	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x8]             //<-- load yaw vectorY
	//	fmul[negative_float]	 //<-- multiply vectorY by -1 cuz it's inverted
	//	fmul[double_speed]			 //<-- multiply vectorY by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x4]             //<-- load player's y coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x4]            //<-- float store and pop to player's y coordinates
	//	pop ebx

	//	//  fstp dword ptr [eax+0x08]  // nop out Z coordinate to freeze player in the air
	//	pop edi
	//	pop esi
	//	jmp[JumpBack7_2]

	//forward_up2:
	//	// the following is to fly upward while also moving forward
	//	push ebx
	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x4]             //<-- load yaw vectorX
	//	fmul[negative_float]	  //<-- multiply vectorX by -1 cuz it's inverted
	//	fmul[double_speed]		 //<-- multiply vectorX by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x0]             //<-- load player's x coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x0]            //<-- float store and pop to player's x coordinates

	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x8]             //<-- load yaw vectorY
	//	fmul[negative_float]	  //<-- multiply vectorY by -1 cuz it's inverted
	//	fmul[double_speed]		  //<-- multiply vectorY by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x4]             //<-- load player's y coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x4]            //<-- float store and pop to player's y coordinates
	//	pop ebx

	//	// the following is to fly upward while also moving forward
	//	fld dword ptr[eax + 0x8]		   //<-- load player z coordinate
	//	fadd[double_speed]					 //<-- add speed modifier to bring player up
	//	fstp dword ptr[eax + 0x8]
	//	pop edi
	//	pop esi
	//	jmp[JumpBack7_2]

	//forward_down2:
	//	// the following is to fly downward while also moving forward
	//	push ebx
	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x4]             //<-- load yaw vectorX
	//	fmul[negative_float]	  //<-- multiply vectorX by -1 cuz it's inverted
	//	fmul[double_speed]		 //<-- multiply vectorX by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x0]             //<-- load player's x coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x0]            //<-- float store and pop to player's x coordinates

	//	mov ebx, [viewAngles]
	//	fld[ebx + 0x8]             //<-- load yaw vectorY
	//	fmul[negative_float]	  //<-- multiply vectorY by -1 cuz it's inverted
	//	fmul[double_speed]			//<-- multiply vectorY by your speed modifier
	//	fstp[store_value]         //<-- temporarily store calculated values from above
	//	fld[eax + 0x4]             //<-- load player's y coordinates
	//	fadd[store_value]         //<-- add stored calculated values
	//	fstp[eax + 0x4]            //<-- float store and pop to player's y coordinates
	//	pop ebx

	//	// the following is to fly downward while also moving forward
	//	fld dword ptr[eax + 0x8]			   //<-- load player z coordinate
	//	fsub[double_speed]						//<-- subtract speed modifier to bring player down
	//	fstp dword ptr[eax + 0x8]
	//	pop edi
	//	pop esi
	//	jmp[JumpBack7_2]

	//upward2:
	//	// the following is to fly upwards only
	//	fld dword ptr[eax + 0x8]			   //<-- load player z coordinate
	//	fadd[double_speed]						 //<-- add speed modifier to bring player up
	//	fstp dword ptr[eax + 0x8]
	//	pop edi
	//	pop esi
	//	jmp[JumpBack7_2]

	//downward2:
	//	// the following is to fly downwards only
	//	fld dword ptr[eax + 0x8]				 //<-- load player z coordinate
	//	fsub[double_speed]						 //<-- add speed modifier to bring player up
	//	fstp dword ptr[eax + 0x8]
	//	pop edi
	//	pop esi
	//	jmp[JumpBack7_2]

	code:
		fstp dword ptr [eax+0x08]
		pop edi
		pop esi
		jmp[JumpBack7_2]
	}
}

_declspec(naked) void TestHookCode15()  // No-Clip
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle15], 0x0
		je code
		
		push ebx
		mov ebx,[modulebase]
		cmp edi, [ebx + 0x81AEA8]
		pop ebx
		jne code
		//push ebx
		//lea ebx, [eax + 0x0]
		//mov[pCoords3], ebx   // injection copy
		//pop ebx

		pushad
		push 0xA0  // VK_LSHIFT - Left Shift key
		call GetAsyncKeyState
		shr ax, 0xF
		cmp al, 1
		popad
		je FlyForward

		pushad
		push 0x20  // VK_SPACE - Spacebar key
		call GetAsyncKeyState
		shr ax, 0xF
		cmp al, 1
		popad
		je FlyUpward

		pushad
		push 0x14  // VK_CAPITAL - Caps Lock key
		call GetAsyncKeyState
		shr ax, 0xF
		cmp al, 1
		popad
		je FlyDownward

		//  fld dword ptr [edx+0x08]  // original code
		fld dword ptr[ecx + 0x0C]
		jmp[JumpBack15]

	FlyForward:
		pushad
		push 0x20  // VK_SPACE - Spacebar key
		call GetAsyncKeyState
		shr ax, 0xF
		cmp al, 1
		popad
		je FlyForward_up

		pushad
		push 0x14  // VK_CAPITAL - Caps Lock key
		call GetAsyncKeyState
		shr ax, 0xF
		cmp al, 1
		popad
		je FlyForward_down

		push ebx
		mov ebx, [viewAngles]
		fld[ebx + 0x4]             //<-- load yaw vectorX
		fmul[negative_float]	  //<-- multiply vectorX by -1 cuz it's inverted
		fmul[speed2]				//<-- multiply vectorX by your speed modifier
		fstp[store_value2]         //<-- temporarily store calculated values from above
		fld[edx + 0x0]             //<-- load player's x coordinates
		fadd[store_value2]         //<-- add stored calculated values
		fstp[edx + 0x0]            //<-- float store and pop to player's x coordinates

		mov ebx, [viewAngles]
		fld[ebx + 0x8]             //<-- load yaw vectorY
		fmul[negative_float]		 //<-- multiply vectorY by -1 cuz it's inverted
		fmul[speed2]				//<-- multiply vectorY by your speed modifier
		fstp[store_value2]         //<-- temporarily store calculated values from above
		fld[edx + 0x4]             //<-- load player's y coordinates
		fadd[store_value2]         //<-- add stored calculated values
		fstp[edx + 0x4]            //<-- float store and pop to player's y coordinates
		pop ebx

		//  fld dword ptr [edx+0x08]
		fld dword ptr[ecx + 0x0C]
		jmp[JumpBack15]

	FlyForward_up:
		// the following is to fly upward while also moving forward
		push ebx
		mov ebx, [viewAngles]
		fld[ebx + 0x4]             //<-- load yaw vectorX
		fmul[negative_float]    //<-- multiply vectorX by -1 cuz it's inverted
		fmul[speed2]			 //<-- multiply vectorX by your speed modifier
		fstp[store_value2]         //<-- temporarily store calculated values from above
		fld[edx + 0x0]             //<-- load player's x coordinates
		fadd[store_value2]         //<-- add stored calculated values
		fstp[edx + 0x0]            //<-- float store and pop to player's x coordinates

		mov ebx, [viewAngles]
		fld[ebx + 0x8]             //<-- load yaw vectorY
		fmul[negative_float]    //<-- multiply vectorY by -1 cuz it's inverted
		fmul[speed2]			 //<-- multiply vectorY by your speed modifier
		fstp[store_value2]         //<-- temporarily store calculated values from above
		fld[edx + 0x4]             //<-- load player's y coordinates
		fadd[store_value2]         //<-- add stored calculated values
		fstp[edx + 0x4]            //<-- float store and pop to player's y coordinates
		pop ebx

		// the following is to fly upward while also moving forward
		fld dword ptr[edx + 0x8]            //<-- load player z coordinate
		fadd[speed2]						//<-- add speed modifier to bring player up
		fstp dword ptr[edx + 0x08]
		fld dword ptr[ecx + 0x0C]
		jmp[JumpBack15]

	FlyForward_down:
		// the following is to fly downward while also moving forward
		push ebx
		mov ebx, [viewAngles]
		fld[ebx + 0x4]             //<-- load yaw vectorX
		fmul[negative_float]    //<-- multiply vectorX by -1 cuz it's inverted
		fmul[speed2]				 //<-- multiply vectorX by your speed modifier
		fstp[store_value2]         //<-- temporarily store calculated values from above
		fld[edx + 0x0]             //<-- load player's x coordinates
		fadd[store_value2]         //<-- add stored calculated values
		fstp[edx + 0x0]            //<-- float store and pop to player's x coordinates

		mov ebx, [viewAngles]
		fld[ebx + 0x8]             //<-- load yaw vectorY
		fmul[negative_float]    //<-- multiply vectorY by -1 cuz it's inverted
		fmul[speed2]			 //<-- multiply vectorY by your speed modifier
		fstp[store_value2]         //<-- temporarily store calculated values from above
		fld[edx + 0x4]             //<-- load player's y coordinates
		fadd[store_value2]         //<-- add stored calculated values
		fstp[edx + 0x4]            //<-- float store and pop to player's y coordinates
		pop ebx

		// the following is to fly downward while also moving forward
		fld dword ptr[edx + 0x8]            //<-- load player z coordinate
		fsub[speed2]						//<-- subtract speed modifier to bring player down
		fstp dword ptr[edx + 0x08]
		fld dword ptr[ecx + 0x0C]
		jmp[JumpBack15]

	FlyUpward:
		// the following is to fly upwards only
		fld dword ptr[edx + 0x8]             //<-- load player z coordinate
		fadd[speed2]				       //<-- add speed modifier to bring player up
		fstp dword ptr[edx + 0x08]
		fld dword ptr[ecx + 0x0C]
		jmp[JumpBack15]

	FlyDownward:
		// the following is to fly downwards only
		fld dword ptr[edx + 0x8]             //<-- load player z coordinate
		fsub[speed2]					       //<-- add speed modifier to bring player up
		fstp dword ptr[edx + 0x08]
		fld dword ptr[ecx + 0x0C]
		jmp[JumpBack15]

	code:
		fld dword ptr[edx + 0x08]
		fld dword ptr[ecx + 0x0C]
		jmp[JumpBack15]
	}
}

//_declspec(naked) void TestHookCode8()  // Teleport to Saved Location
//{
//	__asm
//	{
//	newmem:
//		cmp byte ptr[toggle8], 0x0
//		je code
//		/*push ebx
//		lea ebx,[eax+0]
//		mov [pCoords2],ebx  // injection copy
//		pop ebx*/
//
//		cmp byte ptr[toggle8_0], 0x1  // Save Location flag
//		je save
//		cmp byte ptr[toggle8_1], 0x1  // Teleport to Saved Location flag
//		je load
//		cmp byte ptr[toggle8_2], 0x1  // Undo Teleport flag
//		je undo
//		jmp code
//
//	save:
//		mov byte ptr[toggle8_0], 0  // Save Location coordinates
//		push ebx
//		mov ebx,[eax+0x0]
//		mov [xpos],ebx
//		mov ebx,[eax+0x4]
//		mov [ypos],ebx
//		mov ebx,[eax+0x8]
//		mov [zpos],ebx
//		pop ebx
//		jmp code
//
//	load:
//		push ebx  // Save Undo Location Coordinates
//		mov ebx, [eax + 0x0]
//		mov[xpos2], ebx
//		mov ebx, [eax + 0x4]
//		mov[ypos2], ebx
//		mov ebx, [eax + 0x8]
//		mov[zpos2], ebx
//		pop ebx
//
//		mov byte ptr [toggle8_1],0  // Teleport to Saved Location
//		push ebx
//		mov ebx,[xpos]
//		mov [eax+0x0],ebx
//		mov ebx,[ypos]
//		mov [eax+0x4],ebx
//		mov ebx,[zpos]
//		mov [eax+0x8],ebx
//
//		fld [eax+0x8]       // teleport in sky to prevent falling through ground
//		fadd [yincrease]
//		fstp [eax+0x8]
//
//		pop ebx
//		jmp code
//
//	undo:
//		mov byte ptr[toggle8_2], 0  // Undo Teleport
//		push ebx
//		mov ebx, [xpos2]
//		mov[eax + 0x0], ebx
//		mov ebx, [ypos2]
//		mov[eax + 0x4], ebx
//		mov ebx, [zpos2]
//		mov[eax + 0x8], ebx
//
//		fld[eax + 0x8]       // teleport in sky to prevent falling through ground
//		fadd[yincrease]
//		fstp[eax + 0x8]
//
//		pop ebx
//		jmp code
//
//	code:
//		mov eax,[eax+0x08]
//		cmp dword ptr [esp+0x38],0x10
//		jmp[JumpBack8]
//	}
//}


_declspec(naked) void TestHookCode16()  // Pickup Coords (access)
{
	__asm
	{
	newmem:
		push ebx
		mov ebx, [modulebase]
		mov ebx, [ebx + 0x867F08]
		test ebx, ebx
		je nullptr_detected
		mov ebx,[ebx + 0x18]  
		test ebx, ebx
		je nullptr_detected
		cmp edi,ebx  // isRubberbands
		je pickup
		sub ebx,0x1440
		cmp edi,ebx  // isG&Gcards
		je pickup
		add ebx, 0x1440
		sub ebx, 0x9C0
		cmp edi, ebx  // isTransistor
		jne code2
		
	pickup:
		pop ebx
		push ebx
		lea ebx, [edx + 0x04]
		mov [Collectible_Coord_Base], ebx
		pop ebx
		
	code:
		fsub dword ptr [edx + 0x04]
		fstp dword ptr [eax + 0x04]
		jmp [JumpBack16]

	code2:
		pop ebx
		jmp code

	nullptr_detected:
		pop ebx
		jmp code
	}
}

//_declspec(naked) void TestHookCode16()  // Pickup Coords 2 (write) [you need to be even closer to pickup than the access instruction for it to work]
//{
//	__asm
//	{
//	newmem:
//		push ebx
//		mov ebx,[modulebase]
//		mov ebx,[ebx + 0x867F08]
//		test ebx,ebx
//		je nullptr_detected
//		mov ebx,[ebx + 0x18]
//		test ebx, ebx
//		je nullptr_detected
//		cmp ebp,ebx  // isRubberbands
//		pop ebx
//		jne code 
//		
//	pickup:
//		mov [Collectible_Coord_Base], esi 
//		
//	code:
//		fstp dword ptr [esi + 0x38]
//		pop esi
//		add esp, 0x18
//		jmp [JumpBack16]
//
//	nullptr_detected:
//		pop ebx
//		jmp code
//	}
//}

void Pickup_Collectible()
{
	uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });
	float pickupX = 0.0f;
	float pickupY = 0.0f;
	float pickupZ = 0.0f;

	if (Collectible_Coord_Base && playerObj)
	{
		// store pickup coordinates in variables
		pickupX = *(float*)((uintptr_t)Collectible_Coord_Base - 0x4);
		pickupY = *(float*)((uintptr_t)Collectible_Coord_Base + 0x0);
		pickupZ = *(float*)((uintptr_t)Collectible_Coord_Base + 0x4);
		
		// teleport to those pickup coordinates if pickups aren't pointing to default centre of map (coordinate 0)
		if (pickupX != 0 && pickupY != 0 && pickupZ != 0)
		{
			*(float*)(uintptr_t)(playerObj + 0x0) = pickupX;
			*(float*)(uintptr_t)(playerObj + 0x4) = pickupY;
			*(float*)(uintptr_t)(playerObj + 0x8) = pickupZ;
		}
	}
}

//void Pickup_Collectible2()
//{
//	uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });
//	float pickupX = 0.0f;
//	float pickupY = 0.0f;
//	float pickupZ = 0.0f;
//
//	if (Collectible_Coord_Base && playerObj)
//	{
//		// store pickup coordinates in variables
//		pickupX = *(float*)((uintptr_t)Collectible_Coord_Base + 0x30);
//		pickupY = *(float*)((uintptr_t)Collectible_Coord_Base + 0x34);
//		pickupZ = *(float*)((uintptr_t)Collectible_Coord_Base + 0x38);
//
//		// teleport to those pickup coordinates if pickups aren't pointing to default centre of map (coordinate 0)
//		if (pickupX != 0 && pickupY != 0 && pickupZ != 0)
//		{
//			*(float*)(uintptr_t)(playerObj + 0x0) = pickupX;
//			*(float*)(uintptr_t)(playerObj + 0x4) = pickupY;
//			*(float*)(uintptr_t)(playerObj + 0x8) = pickupZ;
//		}
//	}
//}

_declspec(naked) void TestHookCode10()  // Unlock All Weapons and Secret Weapons
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle10], 0x0
		je code
		ret 4
	
	code:
		mov eax,[esp + 0x04]
		push ebx
		mov ebx,[modulebase]
		cmp eax, [ebx + 0x7F4108]
		pop ebx
		jmp[JumpBack10]
	}
}

_declspec(naked) void TestHookCode11()  // Unlock All Collectibles
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle11], 0x0
		je code
		mov byte ptr[ecx + ebp * 0x2 + 0x04], 0x01

	code :
		cmp byte ptr[ecx + ebp * 0x2 + 0x04], 0x00
		jmp[JumpBack11]
	}
}

_declspec(naked) void TestHookCode12_0()  // Freeze English Class Timer
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle12_0], 0x0
		je code
		fst dword ptr[esi + 0x4C8]
		push ebx
		mov ebx,[floatVal2]
		mov[esi + 0x4C8],ebx
		pop ebx
		jmp[JumpBack12_0]
		
	code:
		fst dword ptr[esi + 0x4C8]
		jmp[JumpBack12_0]
	}
}
_declspec(naked) void TestHookCode12_1()  // Freeze Biology Class Timer
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle12_1], 0x0
		je code
		fst dword ptr[esi + 0x34]
		push ebx
		mov ebx, [floatVal2]
		mov[esi + 0x34],ebx
		pop ebx
		fstp dword ptr[esp]
		jmp[JumpBack12_1]
				
	code:
		fst dword ptr[esi + 0x34]
		fstp dword ptr[esp]
		jmp[JumpBack12_1]
	}
}
_declspec(naked) void TestHookCode12_2()  // Freeze Geography Class Timer
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle12_2], 0x0
		je code
		fstp dword ptr[esi + 0x34]
		push ebx
		mov ebx, [floatVal2]
		mov[esi + 0x34],ebx
		pop ebx
		call [callback3]
		jmp[JumpBack12_2]

	code:
		fstp dword ptr[esi + 0x34]
		call [callback3]
		jmp[JumpBack12_2]
	}
}
_declspec(naked) void TestHookCode12_3()  // Freeze Math Class Timer
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle12_3], 0x0
		je code
		fst dword ptr[esi + 0x34]
		push ebx
		mov ebx, [floatVal2]
		mov[esi + 0x34],ebx
		pop ebx
		fstp dword ptr[esp]
		jmp[JumpBack12_3]

	code:
		fst dword ptr[esi + 0x34]
		fstp dword ptr[esp]
		jmp[JumpBack12_3]
	}
}
_declspec(naked) void TestHookCode12_4()  // Music Class Ez Progress %
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle12_4], 0x0
		je code
		fst dword ptr[edi + esi + 0x8314]
		fld dword ptr[edi + esi + 0x8314]
		fadd dword ptr[floatVal1]
		fstp dword ptr[edi + esi + 0x8314]
		jmp[JumpBack12_4]

	code:
		fst dword ptr[edi + esi + 0x8314]
		jmp[JumpBack12_4]
	}
}

_declspec(naked) void TestHookCode13()  // Freeze Game Clock
{
	__asm
	{
	newmem:
		cmp byte ptr [toggle13], 0x0
		je code
		cmp dl, 0x3C  // place this here or flags will get overwritten... pushf/popf was kinda wonky
		//push ebx
		//mov ebx,[modulebase]
		//mov [ebx+0x7CEB4A],dl
		//pop ebx
		jmp[JumpBack13]

	code:
		cmp dl,0x3C  // place this here or flags will get overwritten... pushf/popf was kinda wonky
		push ebx
		mov ebx,[modulebase]
		mov [ebx + 0x7CEB4A],dl
		pop ebx
		jmp [JumpBack13]
	}
}

_declspec(naked) void TestHookCode14()  // No HUD
{
	__asm
	{
	newmem:
		cmp byte ptr[toggle14], 0x0
		je code
		//call [callback2]
		jmp[JumpBack14]

	code:
		call [callback2]
		jmp[JumpBack14]
	}
}

//_declspec(naked) void TestHookCode9()  // Free Mouse Cursor
//{
//	__asm
//	{
//	newmem:
//		cmp byte ptr [gui::open], 0x0
//		je code
//		ret 4
//		
//	code:
//		mov edi, edi
//		push ebp
//		mov ebp, esp
//		jmp [JumpBack9]
//	}
//}

//_declspec(naked) void TestHookCode9()  // Free Mouse Cursor (mouse disabled)
//{
//	__asm
//	{
//	newmem:
//		cmp byte ptr[gui::open], 0x0
//		je code
//		mov eax, 0
//
//	code:
//		cmp eax, 0x8007000C
//		jmp [JumpBack9]
//	}
//}

_declspec(naked) void TestHookCode9()  // Free Mouse Cursor (mouse/kb disabled)
{
	__asm
	{
	newmem:
		cmp byte ptr[gui::open], 0x0
		je code
		mov al, 0
		ret

	code:
		sub esp, 0x24
		push ebx
		push ebp
		jmp [JumpBack9]
	}
}

// Give Item
typedef void(__cdecl* _Give_Item)(DWORD itemID, DWORD a2, DWORD a3, DWORD a4);
_Give_Item Give_Item;

// Give Item (tested. it works however i went with the above one for now)
//typedef void(__cdecl* _Give_Item2)(DWORD itemID, DWORD amount);
//_Give_Item2 Give_Item2;

void Give_Tickets()
{
	Give_Item(495, 100, 1, 0);  // give 100 tickets
}

void Max_Tickets()
{
	//*(DWORD*)(uintptr_t)(modulebase + 0x8F00DC) = 9999;
	Give_Item(495, 9999, 1, 0); // give 1000 tickets
}

void Give_Choc_Flowers()
{
	Give_Item(475, 10, 1, 0);  // give 10 flowers
	Give_Item(478, 10, 1, 0);  // give 10 chocolates
}

// Give Pickup
//typedef void(__thiscall* _Give_Pickup)(uintptr_t itemBase, uintptr_t playerObject, DWORD a2);
//_Give_Pickup Give_Pickup;

// Give Collectible
//typedef short(__thiscall* _Give_Collectible)(uintptr_t thisObj, DWORD a2, DWORD a3);
//_Give_Collectible Give_Collectible;

// Interior Teleport
//typedef void(__thiscall* _Interior_Teleport)(uintptr_t thisObj, uintptr_t a2);
//_Interior_Teleport Interior_Teleport;

// Interior Teleport 2
//typedef void(__thiscall* _Interior_Teleport2)(uintptr_t thisObj, uintptr_t a2);
//_Interior_Teleport2 Interior_Teleport2;

// Load Area
//typedef BYTE(__thiscall* _Load_Area)(uintptr_t thisObj);
//_Load_Area Load_Area;

// Save Game
typedef bool(__thiscall* _Save_Game)(uintptr_t thisObj, uintptr_t a2);
_Save_Game Save_Game;

// Clothing Manager
//typedef void(__thiscall* _Clothing_Manager)(uintptr_t a1, uintptr_t a2);
//_Clothing_Manager Clothing_Manager;

// Give Weapon & Ammo
typedef void(__thiscall* _Give_Weapon)(
	uintptr_t thisObj, int weapon_ID, int ammo, float param4, int param5);
_Give_Weapon Give_Weapon;

void Get_All_Weapons()
{
	DWORD addr1 = mem::FindAddress(modulebase + 0x83CE14, { 0x1C4 });  // thisObj
	
	if (addr1)
	{
		DWORD addr = *(DWORD*)addr1;

		Give_Weapon(addr, 437, 1, -0.110121f, 0);  // 437 = Skateboard
		Give_Weapon(addr, 301, 5, -0.110121f, 0);  // 301 = Firecrackers
		Give_Weapon(addr, 309, 5, -0.110121f, 0);  // 309 = Stink Bombs
		Give_Weapon(addr, 312, 12, -0.110121f, 0);  // 312 = Carton of Eggs
		Give_Weapon(addr, 349, 5, -0.110121f, 0);  // 349 = Bag of Marbles
		Give_Weapon(addr, 394, 5, -0.110121f, 0);  // 394 = Itching Powder
		Give_Weapon(addr, 321, 12, -0.110121f, 0);  // 321 = Spray Paint
		Give_Weapon(addr, 320, 30, -0.110121f, 0);  // 320 = Newspapers
		Give_Weapon(addr, 307, 1, -0.110121f, 0);  // 307 = Bottle Rocket Launcher
		Give_Weapon(addr, 308, 12, -0.110121f, 0);  // 308 = Bottle Rockets (Bottle Rocket Launcher ammo)
		Give_Weapon(addr, 305, 1, -0.110121f, 0);  // 305 = Spud Gun
		Give_Weapon(addr, 316, 8, -0.110121f, 0);  // 316 = potato (Spud Gun ammo)
		Give_Weapon(addr, 325, 1, -0.110121f, 0);  // 325 = Rubber Band Ball
	}

	// parameters: thispointer, weapon ID, ammo, -0.110121f(BDE18701), 0
	/* example:
		mov ecx, [[Bully.exe + 83CE14]+ 1C4]
		push 0
		push BDE18701
		push #50  // Ammo
		push #321 // Weapon ID
		call Bully.exe + 5D030
		ret 10  // cleans the stack
	*/
}

void Give_Individual_Weapon(int selectedItem4)
{
	DWORD addr1 = mem::FindAddress(modulebase + 0x83CE14, { 0x1C4 });  // thisObj
	
	if (addr1)
	{
		DWORD addr = *(DWORD*)addr1;

		switch (selectedItem4)
		{
		case 0:
			Give_Weapon(addr, 437, 1, -0.110121f, 0);  // 437 = Skateboard
			break;
		case 1:
			Give_Weapon(addr, 303, 1, -0.110121f, 0);  // 303 = SlingShot
			break;
		case 2:
			Give_Weapon(addr, 306, 1, -0.110121f, 0);  // 306 = SuperSlingshot
			break;
		case 3:
			Give_Weapon(addr, 301, 5, -0.110121f, 0);  // 301 = Firecrackers
			break;
		case 4:
			Give_Weapon(addr, 309, 5, -0.110121f, 0);  // 309 = Stink Bombs
			break;
		case 5:
			Give_Weapon(addr, 312, 12, -0.110121f, 0);  // 312 = Carton of Eggs
			break;
		case 6:
			Give_Weapon(addr, 349, 5, -0.110121f, 0);  // 349 = Bag of Marbles
			break;
		case 7:
			Give_Weapon(addr, 394, 5, -0.110121f, 0);  // 394 = Itching Powder
			break;
		case 8:
			Give_Weapon(addr, 321, 12, -0.110121f, 0);  // 321 = Spray Paint
			break;
		case 9:
			Give_Weapon(addr, 320, 30, -0.110121f, 0);  // 320 = Newspapers
			break;
		case 10:
			Give_Weapon(addr, 307, 1, -0.110121f, 0);  // 307 = Bottle Rocket Launcher
			Give_Weapon(addr, 308, 12, -0.110121f, 0);  // 308 = Bottle Rockets (Bottle Rocket Launcher ammo)
			break;
		case 11:
			Give_Weapon(addr, 305, 1, -0.110121f, 0);  // 305 = Spud Gun
			Give_Weapon(addr, 316, 8, -0.110121f, 0);  // 316 = potato (Spud Gun ammo)
			break;
		case 12:
			Give_Weapon(addr, 325, 1, -0.110121f, 0);  // 325 = Rubber Band Ball
			break;
		case 13:
			Give_Weapon(addr, 328, 1, -0.110121f, 0);  // 328 = Camera
			break;
		case 14:
			Give_Weapon(addr, 426, 1, -0.110121f, 0);  // 426 = Digital Camera
			break;
		case 15:
			Give_Weapon(addr, 396, 1, -0.110121f, 0);  // 396 = Super Spud Gun
			Give_Weapon(addr, 316, 8, -0.110121f, 0);  // 316 = potato (Spud Gun ammo)
			break;
		case 16:
			Give_Weapon(addr, 420, 1, -0.110121f, 0);  // 420 = Flashlight
			break;
		}
	}
}

enum SWEAPONS
{
	YARDSTICK = 299,
	BASEBALL_BAT = 300,
	FRAT_PADDLE_CRICKET_BAT = 357,
	WOODEN_PLANK_TWO_BY_FOUR = 323,
	LEAD_PIPE = 418,
	WATER_PIPE_A = 342,
	WATER_PIPE_B = 402,
	WATER_PIPE_C = 401,
	BROOM = 377,
	DEVIL_FORK = 409,
	UMBRELLA = 404,
	MALLET = 332,
	SHIELD_A = 360,
	SHIELD_B = 387,
	SHIELD_C = 388,
	POM_POM = 341,
	SLEDGEHAMMER = 324,
	FIRE_EXTINGUISHER = 326,
	POISON_GUN = 395,
	PINKY_WAND = 410,
	WHIP = 411,
};

enum THROWABLES
{
	KICK_ME_SIGN = 372,
	FRISBEE = 335,
	BRICK = 311,
	TRASH_LID = 315,
	DEAD_RAT = 346,
	WATER_BALLOON = 383,
	BIG_SNOWBALL = 330,
	SNOWBALL = 313,
	APPLE = 310,
	BANANA = 358,
	BOOK_A = 405,
	BOOK_B = 413,
	BOOK_C = 414,
	BOOK_D = 415,
	BOOK_E = 416,
	BASEBALL = 302,
	BASKETBALL = 381,
	SOCCER_BALL = 329,
	FOOTBALL = 331,
	FOOTBALL_BOMB = 400,
	VOLCANO_4000_FIREWORK = 397,
	PLANT_POT = 353,
	VASE_1 = 345,
	VASE_2 = 354,
	VASE_3 = 390,
	PLATE_DISH = 338,
	PLATE_2 = 355,
	CAFETERIA_TRAY = 348,
	TOILET_PAPER_ROLL = 403,
	POO_BAG = 399
};

static int SWeaponsEnumMap[] = {
	SWEAPONS::YARDSTICK, SWEAPONS::BASEBALL_BAT, SWEAPONS::FRAT_PADDLE_CRICKET_BAT, SWEAPONS::WOODEN_PLANK_TWO_BY_FOUR,
	SWEAPONS::LEAD_PIPE, SWEAPONS::WATER_PIPE_A, SWEAPONS::WATER_PIPE_B, SWEAPONS::WATER_PIPE_C,
	SWEAPONS::BROOM, SWEAPONS::DEVIL_FORK, SWEAPONS::UMBRELLA, SWEAPONS::MALLET,
	SWEAPONS::SHIELD_A, SWEAPONS::SHIELD_B, SWEAPONS::SHIELD_C, SWEAPONS::POM_POM,
	SWEAPONS::SLEDGEHAMMER, SWEAPONS::FIRE_EXTINGUISHER, SWEAPONS::POISON_GUN, SWEAPONS::PINKY_WAND,
	SWEAPONS::WHIP
};

static int ThrowablesEnumMap[] = {
	THROWABLES::KICK_ME_SIGN, THROWABLES::FRISBEE, THROWABLES::BRICK, THROWABLES::TRASH_LID,
	THROWABLES::DEAD_RAT, THROWABLES::WATER_BALLOON, THROWABLES::BIG_SNOWBALL, THROWABLES::SNOWBALL,
	THROWABLES::APPLE, THROWABLES::BANANA, THROWABLES::BOOK_A, THROWABLES::BOOK_B,
	THROWABLES::BOOK_C, THROWABLES::BOOK_D, THROWABLES::BOOK_E, THROWABLES::BASEBALL,
	THROWABLES::BASKETBALL, THROWABLES::SOCCER_BALL, THROWABLES::FOOTBALL, THROWABLES::FOOTBALL_BOMB,
	THROWABLES::VOLCANO_4000_FIREWORK, THROWABLES::PLANT_POT, THROWABLES::VASE_1, THROWABLES::VASE_2, THROWABLES::VASE_3,
	THROWABLES::PLATE_DISH, THROWABLES::PLATE_2, THROWABLES::CAFETERIA_TRAY, THROWABLES::TOILET_PAPER_ROLL,
	THROWABLES::POO_BAG
};

// Create Special Weapon
//typedef DWORD(__cdecl* _Projectile_Create)(int modelID, float x, float y, float z, float rotx, float roty, float rotz);
//_Projectile_Create Projectile_Create;

// Load Projectile Model
typedef void(__cdecl* _Load_Projectile_Model)(int modelID, int a2);
_Load_Projectile_Model Load_Projectile_Model;

// Load All Requested Models
typedef void(__cdecl* _Load_All_Requested_Models)(char a1);
_Load_All_Requested_Models Load_All_Requested_Models;

//void Spawn_Special_Weapon(int weaponID)
//{
//	//uintptr_t playerObj = Get_Player_Object();
//	DWORD playerX_ptr = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });
//	DWORD playerY_ptr = mem::FindAddress(modulebase + 0x82AA68, { 0x34 });
//	DWORD playerZ_ptr = mem::FindAddress(modulebase + 0x82AA68, { 0x38 });
//
//	float VectorX = *(float*)(uintptr_t)(viewAngles2 + 0xCC + 0x4);
//	float VectorY = *(float*)(uintptr_t)(viewAngles2 + 0xCC + 0x8);
//
//	if (playerX_ptr && playerY_ptr && playerZ_ptr && viewAngles2)
//	{
//		float playerX = *(float*)playerX_ptr + (VectorX * -1.0f * 1.0f);
//		float playerY = *(float*)playerY_ptr + (VectorY * -1.0f * 1.0f);
//		float playerZ = *(float*)playerZ_ptr + 0.15f;
//
//		Load_Projectile_Model(weaponID, 2);
//		Load_All_Requested_Models(false);
//		Projectile_Create(weaponID, playerX, playerY, playerZ, 0.0f, 0.0f, -1.57f);
//	}
//}

// Set Current Weapon
typedef void(__thiscall* _Set_Current_SWeapon)(uintptr_t thisObj, uintptr_t a2);
_Set_Current_SWeapon Set_Current_SWeapon;

// Get Act Object
typedef uintptr_t(__thiscall* _Get_Act_Object)(uintptr_t thisObj, uintptr_t a2);
_Get_Act_Object Get_Act_Object;

// Re-Init Fighting Animations
typedef void(__thiscall* _ReInit_Animations)(uintptr_t thisObj, uintptr_t a2);
_ReInit_Animations ReInit_Animations;

void Set_Current_Weapon(int weaponID) 
{
	uintptr_t playerObj = Get_Player_Object();

	if (playerObj)
	{
		Load_Projectile_Model(weaponID, 2);
		Load_All_Requested_Models(false);

		*(uintptr_t*)(playerObj + 0x1574) = weaponID;
		*(uintptr_t*)(playerObj + 0x1578) = 0;

		char myStruct[0x28] = {};
		uintptr_t plyrActStruct = *(uintptr_t*)(playerObj + 0x2E0);
		uintptr_t ActStruct_x300 = (uintptr_t)(plyrActStruct + 0x300);
		uintptr_t ptr_ActStruct_x300 = *(uintptr_t*)(ActStruct_x300);
				
		*(bool*)((uintptr_t)myStruct + 0x20) = true;
		*(bool*)((uintptr_t)myStruct + 0x21) = true;
		*(bool*)((uintptr_t)myStruct + 0x22) = true;
		Set_Current_SWeapon((uintptr_t)myStruct, ActStruct_x300);
		uintptr_t ptr_ActStruct_x340 = *(uintptr_t*)(plyrActStruct + 0x340);

		if (ptr_ActStruct_x340 != NULL)
		{
			*(DWORD*)(ActStruct_x300 + 0x44) = 0;
			uintptr_t ActStruct_x340 = *(uintptr_t*)(ptr_ActStruct_x340);
			Get_Act_Object = (_Get_Act_Object)*(uintptr_t*)(ActStruct_x340 + 0x4C);
			uintptr_t Act_Object_Ptr = Get_Act_Object(ptr_ActStruct_x340, ActStruct_x300);
			*(bool*)(ptr_ActStruct_x300) = false;
			ReInit_Animations(ptr_ActStruct_x300, Act_Object_Ptr);
		}
	}
}

// Car Create
typedef short(__cdecl* _Car_Create)(int a1, int modelID, float x, float y, float z, float facing);  // facing in radians -3.14 to 3.14
_Car_Create Car_Create;

typedef DWORD(__cdecl* _Get_Vehicle_Handle)(int index);
_Get_Vehicle_Handle Get_Vehicle_Handle;

enum VEHICLES
{
	AQUABIKE = 283,
	BMX_2 = 274,
	RETRO = 273,
	BMX_1 = 272,
	CUSTOM_BIKE = 278,
	BIKE = 277,
	RACER = 282,
	MOUNTAIN_BIKE = 280,
	OLAD_BIKE = 281,
	BAN_BIKE = 279,
	SCOOTER = 276,
	GOKART = 289,
	MOWER = 284,
	ARCADE_1 = 298,
	ARCADE_2 = 287,
	ARCADE_3 = 285,
	BIKECOP = 275,
	POLICECAR = 295,
	TAXICAB = 286,
	CARGREEN = 293,
	DLVTRUCK = 291,
	SEVENTYWAGON = 294,
	DOMESTIC = 296,
	FOREIGN = 292,
	LIMO = 290,
	TRUCK = 297,
	DOZER = 288,
};

struct VEHICLE_I
{
	private:
		std::string name;
		VEHICLES vehmodelid;

	public:
		VEHICLE_I(const char* Name, VEHICLES modelID)
		{
			name.assign(Name);
			vehmodelid = modelID;
		}
		std::string& Get_Name() { return name; }
		VEHICLES Get_ModelID() { return vehmodelid; }
};

std::vector<VEHICLE_I> vi_list;

void Spawn_Vehicle(VEHICLES vehicle)
{
	DWORD playerX_ptr = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });
	DWORD playerY_ptr = mem::FindAddress(modulebase + 0x82AA68, { 0x34 });
	DWORD playerZ_ptr = mem::FindAddress(modulebase + 0x82AA68, { 0x38 });

	float VectorX = *(float*)(uintptr_t)(viewAngles2 + 0xCC + 0x4);
	float VectorY = *(float*)(uintptr_t)(viewAngles2 + 0xCC + 0x8);
	
	if (playerX_ptr && playerY_ptr && playerZ_ptr && viewAngles2)
	{
		float playerX = *(float*)playerX_ptr + (VectorX * -1.0f * 5.0f);
		float playerY = *(float*)playerY_ptr + (VectorY * -1.0f * 5.0f);
		float playerZ = *(float*)playerZ_ptr;

		DWORD veh = Get_Vehicle_Handle(Car_Create(0, vehicle, playerX, playerY, playerZ, -1.00f));
		if (veh)
		{
			if (MarkAsNeeded)
				*(char*)(veh + 0x290) = 2;
			else
				*(char*)(veh + 0x290) = 3;
		}
	}
}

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

typedef void(__cdecl* _Set_Ped_Active)(uintptr_t entityState, int active);
_Set_Ped_Active Set_Ped_Active;

enum PEDS 
{
	PLAYER = 0,
	ZOE = 2,
	BEATRICE,
	ALGERNON,
	FATTY,
	MELVIN,
	THAD,
	BUCKY,
	CORNELIUS,
	EARNEST,
	DONALD,
	DAMON,
	KIRBY,
	MANDY,
	DAN,
	LUIS,
	CASEY,
	BO,
	TED,
	JURI,
	PEANUT,
	HAL,
	JOHNNY,
	LEFTY,
	LOLA,
	LUCKY,
	VANCE,
	RICKY,
	NORTON,
	GORD,
	TAD,
	CHAD,
	BIF,
	JUSTIN,
	BRYCE,
	BRYCE_2,
	DARBY,
	PINKY,
	ANGIE,
	PARKER,
	JERRY,
	OTTO,
	LEON,
	DUNCAN,
	HENRY,
	GURNEY,
	OMAR,
	ZOE_2,
	MAX,
	SETH,
	EDWARD,
	KARL,
	THEO,
	MISSPEABODY,
	MRBURTON,
	MRLUNTZ,
	MRGALLOWAY,
	EDNA,
	MISSWINSTON,
	MRSMCRAE,
	MRHUNTINGDON,
	MRSCARVIN,
	MSPHILLIPS,
	MRSLAWTER,
	DRCRABBLESNITCH,
	SHELDON,
	CHRISTY,
	GLORIA,
	PEDRO,
	CONSTANTINOS,
	RAY,
	IVAN,
	TREVOR,
	EUNICE,
	RUSSELL,
	DRBAMBILLO,
	MRSULLIVAN,
	MSKOPKE,
	MSRUSHINSKI,
	MSISAACS,
	BETHANYJONES,
	OROURKE,
	OFFICERMONSON,
	ZACKOWENS,
	TRENT,
	TOBIASMASON,
	MRGRANT,
	MASCOT,
	MROH,
	CHRISTY_2,
	EDGAR,
	LUIS_2,
	MANDY_2,
	PINKY_2,
	BEATRICE_2,
	LOLA_2,
	OFFICERWILLIAMS,
	JIMMY,
	DAVIS,
	MRBRECKINDALE,
	MRDOOLIN,
	TROY,
	NATE,
	MRCARMICHAEL,
	NICKYCHARLES,
	MRWATTS,
	MISSABBY,
	MIHAILOVICH,
	KIRBY_2,
	TED_2,
	DAN_2,
	DAMON_2,
	FREELEY,
	DORSEY,
	HECTOR,
	OSBOURNE,
	CHAD_2,
	JUSTIN_2,
	PARKER_2,
	MARIATHERESA,
	BOB,
	FATTY_2,
	CHUCK,
	IAN,
	FENWICK,
	NEIL,
	MRSVENSON,
	DENNY,
	MRGALLOWAY_2,
	GARY,
	KRAKAUER,
	MRMORATTI,
	BIF_2,
	PETER,
	MRSMITH,
	RAT,
	MELODY,
	KAREN,
	GORDON,
	BRANDY,
	PITBULL,
	LANCE,
	CRYSTAL,
	MRMARTIN,
	ETHAN,
	WADE,
	TOM,
	MRRAMIREZ,
	MRHUNTINGDON_2,
	OTTO_2,
	MRWIGGINS,
	FLOYD,
	LEON_2,
	HENRY_2,
	FATTY_3,
	STAN,
	HANDY,
	GREGORY,
	PEDRO_2,
	GARY_2,
	LUCKY_2,
	DONALD_2,
	PARKER_3,
	CASEY_2,
	PETER_2,
	ANGIE_2,
	PINKY_3,
	DAMON_3,
	GORDON_2,
	IVAN_2,
	TREVOR_2,
	BIF_3,
	VANCE_2,
	THAD_2,
	PINKY_4,
	RUSSELL_2,
	TAD_2,
	BRYCE_3,
	JUSTIN_3,
	ANGIE_3,
	CHRISTY_3,
	PINKY_5,
	MRBUBA,
	MRGORDON,
	MRSLISBURN,
	FATTY_4,
	BETTY,
	LIGHTNING,
	ZEKE,
	ALFRED,
	PARIS,
	COURTNEY,
	DELILAH,
	DREW,
	CASTILLO,
	EDGAR_2,
	GURNEY_2,
	JERRY_2,
	LEON_3,
	HAL_2,
	NORTON_2,
	PEANUT_2,
	VANCE_3,
	BO_2,
	DAMON_4,
	JURI_2,
	KIRBY_3,
	ALGERNON_2,
	BUCKY_2,
	THAD_3,
	PARKER_4,
	JUSTIN_4,
	TAD_3,
	GORD_2,
	EARNEST_2,
	TED_3,
	JOHNNY_2,
	DARBY_2,
	PITBULL_2,
	PITBULL_3,
	EDNA_2,
	MCINNIS,
	JOHNSON,
	THAD_4,
	SHELDON_2,
	PEDRO_3,
	IVAN_3,
	TREVOR_3,
	MRBURTON_2,
	MANDY_3,
	BO_3,
	CASEY_3,
	PUNCHBAG,
	OFFICERMONSON_2,
	CONSTANTINOS_2,
	MCINNIS_2,
	MCINNIS_3,
	OFFICERWILLIAMS_2,
	BRYCE_4,
	BRYCE_5,
	CHAD_3,
	CHAD_4,
	BIF_4,
	JUSTIN_5,
	JUSTIN_6,
	PARKER_5,
	PARKER_6,
	TEMP,
	TEMP_2,
	TEMP_3,
	TEMP_4,
	TEMP_5,
	TEMP_6,
	TEMP_7,
	PETER_3,
	EUNICE_2,
	MELODY_2,
	PEDRO_4
};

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
			uintptr_t pedestrian = Resolve_PED_Handle(PED_Create(0, ped, playerX, playerY, playerZ, -1.00f), 2);
			if (pedestrian)
			{
				*(DWORD*)(pedestrian + 0x1338) = 0;
				Set_Ped_Active(*(uintptr_t*)(pedestrian + 0x18), 1);
				Make_PED_Ambient(pedestrian, 1, true, true);
			}
		}
	}
}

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

// Initializes an action-tree controller with a new root. Unlike assigning the
// root pointer directly, this also resets the controller's internal state.
typedef void(__thiscall* _Initialize_Act_Tree)(uintptr_t controller, uintptr_t actTreeRoot);
_Initialize_Act_Tree Initialize_Act_Tree;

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

void Swap_Model(PEDS ped)  // full model swap
{
	uintptr_t playerObj = Get_Player_Object();
	if (!playerObj)
		return;

	Full_Model_Changer(playerObj, ped, 1);

	// Keep Jimmy's action tree so swapped skins remain player-controlled. The
	// previous implementation wrote both action pointers directly and only ran
	// a partial refresh, leaving the controller's cached state inconsistent.
	// That stale state was later touched during the Alt+Tab/device-reset path.
	uintptr_t playerModelInfo = *(uintptr_t*)(modulebase + 0x867738);
	uintptr_t playerActComponent = *(uintptr_t*)(playerObj + 0x2E0);
	if (playerModelInfo && playerActComponent)
	{
		uintptr_t playerActPath = *(uintptr_t*)(playerModelInfo + 0x6C);
		if (playerActPath)
		{
			uintptr_t playerActRoot = Get_Ped_Act_Obj(playerActPath, 0);
			if (playerActRoot)
			{
				*(uintptr_t*)(playerActComponent + 0x4B4) = playerActRoot;
				Initialize_Act_Tree(playerActComponent + 0x358, playerActRoot);
			}
		}
	}

	// Jimmy is assembled from modular clothing parts. Full_Model_Changer restores
	// model 0 before those parts are ready to be composed, so calling the low-level
	// compositor here is unsafe. Request the same deferred two-tick refresh that
	// Bully uses after regaining focus (FUN_00405db0 -> DAT_00bcbc44 = 2).
	if (ped == PEDS::PLAYER)
		*(int*)(modulebase + 0x7CBC44) = 2;
}


//class Vector3
//{
//public:
//	float X, Y, Z;
//	Vector3(float x, float y, float z)
//	{
//		X = x;
//		Y = y;
//		Z = z;
//	}
//	~Vector3() {}
//};

// that was another way, but i prefer it like this as shown below

struct Vector3
{
	float X, Y, Z;
};

Vector3 transistor_Locations[] = {
	{123.228f, -8.857f, 12.693f},
	{582.239f, -472.772f, 4.458f},
	{488.945f, -111.106f, 5.050f},
	{648.624f, 83.506f, 8.569f},
};

constexpr size_t numLocations5 = sizeof(transistor_Locations) / sizeof(transistor_Locations[0]);
int currentLocationIndex5 = 0;  // initialize counter

void Teleport_Transistor(bool next)
{
	uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });

	if (next)
	{
		currentLocationIndex5++;
		if (currentLocationIndex5 >= numLocations5)
		{
			currentLocationIndex5 = 0; // Wrap around to the first location
		}
	}
	else
	{
		if (currentLocationIndex5 == 0)
		{
			currentLocationIndex5 = numLocations5 - 1; // Wrap around to the last location
		}
		else
		{
			currentLocationIndex5--;
		}
	}

	if (playerObj)
	{
		// Teleport to the current location
		*(float*)(playerObj + 0x0) = transistor_Locations[currentLocationIndex5].X;
		*(float*)(playerObj + 0x4) = transistor_Locations[currentLocationIndex5].Y;
		*(float*)(playerObj + 0x8) = transistor_Locations[currentLocationIndex5].Z;
	}
}

Vector3 rubberband_Locations[] = {
	{247.70f, -124.80f, 6.05f},
	{343.40f, -63.50f, 4.31f},
	{247.50f, -15.30f, 6.27f},
	{210.40f, -42.30f, 8.70f},
	{165.60f, -17.00f, 6.42f},
	{173.30f, 11.50f, 6.11f},
	{149.89f, 88.04f, 2.52f},
	{119.47f, -15.37f, 7.27f},
	{39.37f, 26.08f, 6.13f},
	{6.94f, 0.58f, 7.05f},
	{-28.30f, -21.80f, 2.04f},
	{48.30f, -49.20f, 5.11f},
	{56.00f, -106.09f, 7.15f},
	{101.80f, -74.50f, 7.61f},
	{148.30f, -153.30f, 7.31f},
	{45.80f, -224.80f, 2.64f},
	{-9.10f, -224.90f, 2.16f},
	{-65.90f, -325.20f, 4.21f},
	{-2.71f, -371.51f, 7.78f},
	{69.41f, -400.45f, 1.05f},
	{162.95f, -418.24f, 2.63f},
	{193.23f, -467.99f, 9.39f},
	{214.60f, -403.40f, 2.80f},
	{228.79f, -363.43f, 2.68f},
	{257.48f, -414.01f, 2.73f},
	{260.50f, -436.30f, 3.65f},
	{236.60f, -286.58f, 3.58f},
	{305.52f, -231.61f, 0.25f},
	{323.47f, -340.51f, 3.41f},
	{429.89f, -462.77f, 3.00f},
	{585.40f, -476.79f, 4.50f},
	{521.78f, -405.49f, 2.29f},
	{525.05f, -273.84f, 2.32f},
	{492.40f, -277.90f, 2.51f},
	{551.40f, -251.60f, 7.56f},
	{529.23f, -160.92f, 15.95f},
	{572.47f, -133.53f, 5.88f},
	{599.10f, -89.30f, 6.01f},
	{648.26f, -87.61f, 28.69f},
	{629.70f, -63.50f, 9.11f},
	{487.00f, -74.30f, 5.43f},
	{549.80f, -17.75f, 11.17f},
	{487.54f, 76.24f, 4.05f},
	{523.30f, 195.90f, 16.56f},
	{628.60f, 203.30f, 18.51f},
	{567.17f, 385.85f, 14.81f},
	{587.60f, 454.10f, 18.83f},
	{533.04f, 512.56f, 19.63f},
	{488.10f, 492.60f, 21.42f},
	{431.64f, 550.24f, 24.98f},
	{438.80f, 384.60f, 17.25f},
	{475.60f, 273.40f, 20.07f},
	{420.39f, 299.71f, 9.39f},
	{447.95f, 188.05f, 9.18f},
	{401.20f, 119.80f, 5.39f},
	{337.30f, 239.40f, 6.97f},
	{334.70f, 325.00f, 13.16f},
	{256.73f, 372.79f, 20.03f},
	{309.40f, 374.07f, 24.61f},
	{166.54f, 378.24f, 1.58f},
	{32.01f, 297.42f, 4.08f},
	{218.42f, 256.22f, 3.42f},
};

constexpr size_t numLocations = sizeof(rubberband_Locations) / sizeof(rubberband_Locations[0]);
int currentLocationIndex = 0;  // initialize counter

void Teleport_Rubberband(bool next)
{
	uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });

	if (next)
	{
		currentLocationIndex++;
		if (currentLocationIndex >= numLocations)
		{
			currentLocationIndex = 0; // Wrap around to the first location
		}
	}
	else
	{
		if (currentLocationIndex == 0)
		{
			currentLocationIndex = numLocations - 1; // Wrap around to the last location
		}
		else
		{
			currentLocationIndex--;
		}
	}

	if (playerObj)
	{
		// Teleport to the current location
		*(float*)(playerObj + 0x0) = rubberband_Locations[currentLocationIndex].X;
		*(float*)(playerObj + 0x4) = rubberband_Locations[currentLocationIndex].Y;
		*(float*)(playerObj + 0x8) = rubberband_Locations[currentLocationIndex].Z;
	}
}

Vector3 GnG_Locations[] = {
	{165.81f, -77.42f, 15.04f},
	{202.00f, 16.70f, 6.04f},
	{110.79f, 5.74f, 6.34f},
	{70.25f, -102.00f, 7.27f},
	{34.70f, -150.30f, 3.32f},
	{-27.00f, -248.70f, 6.00f},
	{121.90f, -440.50f, 3.32f},
	{120.60f, -401.00f, 7.92f},
	{165.36f, -346.76f, 3.22f},
	{253.90f, -339.30f, 2.99f},
	{283.13f, -371.80f, 2.95f},
	{279.80f, -469.60f, 4.25f},
	{501.00f, -438.50f, 7.02f},
	{446.20f, -438.20f, 4.17f},
	{583.00f, -388.40f, 5.65f},
	{476.30f, -217.10f, 7.36f},
	{445.90f, -247.00f, 5.22f},
	{448.50f, -205.21f, 3.57f},
	{561.10f, -161.30f, 7.66f},
	{592.00f, -122.20f, 11.51f},
	{532.59f, -115.39f, 5.72f},
	{507.94f, -58.44f, 2.64f},
	{507.80f, -24.90f, 6.68f},
	{617.80f, 160.70f, 20.15f},
	{433.60f, 480.60f, 23.55f},
	{417.20f, 315.10f, 12.51f},
	{352.10f, 206.00f, 4.94f},
	{326.30f, 100.30f, 4.72f},
	{206.00f, 172.50f, 0.75f},
	{229.90f, 302.70f, 1.63f},
	{31.24f, 188.95f, 2.58f},
	{233.30f, 443.40f, 4.82f},
	{167.62f, 459.88f, 6.93f},
};

constexpr size_t numLocations2 = sizeof(GnG_Locations) / sizeof(GnG_Locations[0]);
int currentLocationIndex2 = 0;  // initialize counter

void Teleport_GnG(bool next)
{
	uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });

	if (next)
	{
		currentLocationIndex2++;
		if (currentLocationIndex2 >= numLocations2)
		{
			currentLocationIndex2 = 0; // Wrap around to the first location
		}
	}
	else
	{
		if (currentLocationIndex2 == 0)
		{
			currentLocationIndex2 = numLocations2 - 1; // Wrap around to the last location
		}
		else
		{
			currentLocationIndex2--;
		}
	}

	if (playerObj)
	{
		// Teleport to the current location
		*(float*)(playerObj + 0x0) = GnG_Locations[currentLocationIndex2].X;
		*(float*)(playerObj + 0x4) = GnG_Locations[currentLocationIndex2].Y;
		*(float*)(playerObj + 0x8) = GnG_Locations[currentLocationIndex2].Z;
	}
}

Vector3 Gnome_Locations[] = {
	{143.46f, -131.53f, 6.82f},
	{64.58f, 225.31f, 3.18f},
	{-111.54f, -346.09f, 4.61f},
	{343.43f, -357.68f, 2.68f},
	{347.59f, -233.14f, 2.75f},
	{604.43f, -114.77f, 5.88f},
	{528.76f, 174.24f, 16.24f},
	{619.96f, 206.27f, 18.47f},
	{532.63f, 270.63f, 16.87f},
	{555.00f, 377.03f, 16.95f},
	{603.07f, 383.53f, 16.49f},
	{572.49f, 477.27f, 18.84f},
	{537.61f, 446.64f, 18.04f},
	{495.41f, 430.93f, 17.38f},
	{485.03f, 417.52f, 17.06f},
	{479.03f, 383.87f, 16.00f},
	{478.70f, 382.42f, 16.05f},
	{442.14f, 341.04f, 16.73f},
	{405.57f, 395.90f, 21.33f},
	{347.23f, 386.22f, 21.64f},
	{309.22f, 402.72f, 24.78f},
	{366.82f, 458.68f, 23.51f},
	{462.54f, 487.10f, 22.91f},
	{478.63f, 480.84f, 19.72f},
	{438.78f, 536.22f, 23.52f},
};

constexpr size_t numLocations3 = sizeof(Gnome_Locations) / sizeof(Gnome_Locations[0]);
int currentLocationIndex3 = 0;  // initialize counter

void Teleport_Gnome(bool next)
{
	uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });

	if (next)
	{
		currentLocationIndex3++;
		if (currentLocationIndex3 >= numLocations3)
		{
			currentLocationIndex3 = 0; // Wrap around to the first location
		}
	}
	else
	{
		if (currentLocationIndex3 == 0)
		{
			currentLocationIndex3 = numLocations3 - 1; // Wrap around to the last location
		}
		else
		{
			currentLocationIndex3--;
		}
	}

	if (playerObj)
	{
		// Teleport to the current location
		*(float*)(playerObj + 0x0) = Gnome_Locations[currentLocationIndex3].X;
		*(float*)(playerObj + 0x4) = Gnome_Locations[currentLocationIndex3].Y;
		*(float*)(playerObj + 0x8) = Gnome_Locations[currentLocationIndex3].Z;
	}
}

Vector3 Pump_Tomb_Locations[] = {
	{272.97f, -120.08f, 7.87f},
	{268.10f, -81.57f, 6.00f},
	{267.31f, -65.12f, 6.01f},
	{272.96f, -27.66f, 7.87f},
	{211.81f, -71.33f, 8.60f},
	{184.36f, -154.68f, 8.20f},
	{136.10f, -134.46f, 6.84f},
	{137.99f, -127.43f, 6.83f},
	{137.88f, -126.09f, 6.83f},
	{101.15f, -132.68f, 6.78f},
	{107.99f, -70.98f, 7.24f},
	{109.43f, -42.80f, 5.67f},
	{40.65f, -68.84f, 5.19f},
	{21.17f, -76.14f, 5.13f},
	{265.01f, -118.45f, 6.82f},
	{262.19f, -118.95f, 6.69f},
	{283.76f, -119.56f, 6.57f},
	{277.24f, -90.49f, 6.35f},
	{277.07f, -86.47f, 6.28f},
	{264.99f, -51.55f, 6.28f},
	{265.37f, -47.86f, 6.36f},
	{284.36f, -29.06f, 6.42f},
	{280.57f, -29.57f, 6.43f},
	{264.41f, -29.53f, 6.58f},
	{203.55f, -105.71f, 6.86f},
	{199.03f, -105.34f, 7.07f},
	{175.60f, -27.45f, 6.17f},
	{178.34f, -25.62f, 6.14f},
	{136.98f, -65.53f, 6.30f},
	{136.97f, -82.81f, 6.30f},
	{138.59f, -85.62f, 6.31f},
	{137.10f, -134.46f, 6.83f},
	{138.76f, -127.33f, 6.83f},
};

constexpr size_t numLocations4 = sizeof(Pump_Tomb_Locations) / sizeof(Pump_Tomb_Locations[0]);
int currentLocationIndex4 = 0;  // initialize counter

void Teleport_Pump_Tomb(bool next)
{
	uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });

	if (next)
	{
		currentLocationIndex4++;
		if (currentLocationIndex4 >= numLocations4)
		{
			currentLocationIndex4 = 0; // Wrap around to the first location
		}
	}
	else
	{
		if (currentLocationIndex4 == 0)
		{
			currentLocationIndex4 = numLocations4 - 1; // Wrap around to the last location
		}
		else
		{
			currentLocationIndex4--;
		}
	}

	if (playerObj)
	{
		// Teleport to the current location
		*(float*)(playerObj + 0x0) = Pump_Tomb_Locations[currentLocationIndex4].X;
		*(float*)(playerObj + 0x4) = Pump_Tomb_Locations[currentLocationIndex4].Y;
		*(float*)(playerObj + 0x8) = Pump_Tomb_Locations[currentLocationIndex4].Z;
	}
}

struct LocationData {
	Vector3 coordinates;
	BYTE interiorID;
};

// Array of locations, where each entry contains both the coordinates and the interior ID
LocationData Collectibles_Inside_Locations[] = {
	{{-523.60f, 319.90f, 31.44f}, 14},  // rubberband #71 - Boy's dorm
	{{-486.69f, 316.93f, 31.41f}, 14},  // pumpkin #15 - Boy's dorm
	{{-504.24f, 319.73f, 31.41f}, 14},  // pumpkin #16 - Boy's dorm
	{{-523.79f, 320.13f, 31.41f}, 14},  // pumpkin #17 - Boy's dorm
	{{-500.51f, 307.97f, 31.41f}, 14},  // pumpkin #18 - Boy's dorm
	{{-426.60f, 300.80f, -2.49f}, 35},  // rubberband #72 - Girl's dorm
	{{-442.70f, 307.50f, -2.46f}, 35},  // rubberband #73 - Girl's dorm
	{{-410.86f, 312.52f, 2.86f}, 35},   // G&G card #36 - Girl's dorm
	{{-636.30f, -288.80f, 5.53f}, 2},   // rubberband #63 - Bullworth Academy Floor 2
	{{-619.60f, -262.80f, -1.70f}, 2},  // rubberband #64 - Bullworth Academy Floor 1
	{{-620.90f, -314.18f, 0.00f}, 2},   // pumpkin #19 - Bullworth Academy Floor 1
	{{-631.27f, -305.66f, 0.00f}, 2},   // pumpkin #20 - Bullworth Academy Floor 1
	{{-626.95f, -298.15f, 1.68f}, 2},   // pumpkin #21 - Bullworth Academy Floor 1
	{{-589.88f, -297.12f, 0.00f}, 2},   // pumpkin #22 - Bullworth Academy Floor 1
	{{-636.15f, -287.30f, -1.71f}, 2},  // pumpkin #23 - Bullworth Academy Floor 1
	{{-623.83f, -281.04f, -1.71f}, 2},  // pumpkin #24 - Bullworth Academy Floor 1
	{{-626.83f, -268.57f, -1.71f}, 2},  // pumpkin #25 - Bullworth Academy Floor 1
	{{-639.44f, -268.75f, -1.71f}, 2},  // pumpkin #26 - Bullworth Academy Floor 1
	{{-673.15f, -311.87f, 5.50f}, 2},   // pumpkin #27 - Bullworth Academy Floor 2
	{{-752.664f, -52.452f, 9.339f}, 8},  // transistor #5 - Bullworth Academy Basement
	{{-759.60f, -76.80f, 8.74f}, 8},     // rubberband #65 - Bullworth Academy Basement
	{{-760.40f, -154.70f, 7.41f}, 8},    // rubberband #66 - Bullworth Academy Basement
	{{-771.00f, 216.20f, 95.65f}, 9},    // rubberband #69 - Library
	{{-760.27f, 188.00f, 91.15f}, 9},    // G&G card #34 - Library
	{{-656.80f, -53.20f, 55.25f}, 13},   // rubberband #70 - Gym
	{{-648.32f, -72.13f, 55.37f}, 13},   // G&G card #35 - Gym
	{{-736.80f, 386.40f, 298.09f}, 27},  // rubberband #68 - Glass Jaw Boxing Club
	{{-698.40f, 266.80f, 0.04f}, 33},    // rubberband #75 - Aquaberry Shop
	{{-477.20f, -39.40f, 9.81f}, 55},    // rubberband #74 - Carnival Freak Show
	{{-787.40f, 53.20f, 7.52f}, 50},     // G&G card #38 - Carnival Souvenir Shop
	{{-673.53f, 386.71f, 2.64f}, 56},    // G&G card #39 - Final Cut Changing Room
	{{-664.29f, 251.16f, 15.46f}, 57},   // G&G card #40 - Townie's Hideout
	{{-733.793f, 36.914f, -2.332f}, 30}, // transistor #6 - Dragon's Wing Comics
	{{-737.00f, 37.20f, -2.29f}, 30},    // rubberband #67 - Dragon's Wing Comics
	{{-739.90f, 32.10f, -1.63f}, 30},    // G&G card #37 - Dragon's Wing Comics
	{{271.19f, -111.27f, 6.22f}, 0},    // go back outside
};

void teleport_Inside(int selectedItem3)
{
	uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });
	uintptr_t interiorID = mem::FindAddress(modulebase + 0x7D1008, {});

	if (playerObj && interiorID)
	{
		// Write the interior ID for the selected location
		*(BYTE*)(interiorID) = Collectibles_Inside_Locations[selectedItem3].interiorID;

		// Teleport to the selected location
		*(float*)(playerObj + 0x0) = Collectibles_Inside_Locations[selectedItem3].coordinates.X;
		*(float*)(playerObj + 0x4) = Collectibles_Inside_Locations[selectedItem3].coordinates.Y;
		*(float*)(playerObj + 0x8) = Collectibles_Inside_Locations[selectedItem3].coordinates.Z;
	}
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
	HWND window,
	UINT message,
	WPARAM wideParam,
	LPARAM longParam
);

// window process
LRESULT CALLBACK WindowProcess(
	HWND window,
	UINT message,
	WPARAM wideParam,
	LPARAM longParam
);

bool gui::SetupWindowClass(const char* windowClassName) noexcept
{
	// populate window class
	windowClass.cbSize = sizeof(WNDCLASSEX);
	windowClass.style = CS_HREDRAW | CS_VREDRAW;
	windowClass.lpfnWndProc = DefWindowProc;
	windowClass.cbClsExtra = 0;
	windowClass.cbWndExtra = 0;
	windowClass.hInstance = GetModuleHandle(NULL);
	windowClass.hIcon = NULL;
	windowClass.hCursor = NULL;
	windowClass.hbrBackground = NULL;
	windowClass.lpszMenuName = NULL;
	windowClass.lpszClassName = windowClassName;
	windowClass.hIconSm = NULL;

	// register
	if (!RegisterClassEx(&windowClass))
		return false;

	return true;
}

void gui::DestroyWindowClass() noexcept
{
	UnregisterClass(
		windowClass.lpszClassName,
		windowClass.hInstance
	);
}

bool gui::SetupWindow(const char* windowName) noexcept
{
	// create temp window
	window = CreateWindow(
		windowClass.lpszClassName,
		windowName,
		WS_OVERLAPPEDWINDOW,
		0,
		0,
		100,
		100,
		0,
		0,
		windowClass.hInstance,
		0
	);

	if (!window)
		return false;

	return true;
}

void gui::DestroyWindow() noexcept
{
	if (window)
		DestroyWindow(window);
}

bool gui::SetupDirectX() noexcept
{
	const auto handle = GetModuleHandle("d3d9.dll");

	if (!handle)
		return false;

	using CreateFn = LPDIRECT3D9(__stdcall*)(UINT);

	const auto create = reinterpret_cast<CreateFn>(GetProcAddress(
		handle,
		"Direct3DCreate9"
	));

	if (!create)
		return false;

	d3d9 = create(D3D_SDK_VERSION);

	if (!d3d9)
		return false;

	D3DPRESENT_PARAMETERS params = { };
	params.BackBufferWidth = 0;
	params.BackBufferHeight = 0;
	params.BackBufferFormat = D3DFMT_UNKNOWN;
	params.BackBufferCount = 0;
	params.MultiSampleType = D3DMULTISAMPLE_NONE;
	params.MultiSampleQuality = NULL;
	params.SwapEffect = D3DSWAPEFFECT_DISCARD;
	params.hDeviceWindow = Get_Game_HWND();
	params.Windowed = 1;
	params.EnableAutoDepthStencil = 0;
	params.AutoDepthStencilFormat = D3DFMT_UNKNOWN;
	params.Flags = NULL;
	params.FullScreen_RefreshRateInHz = 0;
	params.PresentationInterval = 0;

	if (d3d9->CreateDevice(
		D3DADAPTER_DEFAULT,
		D3DDEVTYPE_NULLREF,
		Get_Game_HWND(),
		D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_DISABLE_DRIVER_MANAGEMENT,
		&params,
		&device
	) < 0) return false;

	return true;
}

void gui::DestroyDirectX() noexcept
{
	if (device)
	{
		device->Release();
		device = NULL;
	}

	if (d3d9)
	{
		d3d9->Release();
		d3d9 = NULL;
	}
}

void gui::Setup()
{
	// *********** Cheats related... Hooks ************ //
	GetModuleHandle(NULL);
	modulebase = (int)GetModuleHandle(NULL);

	// Invulnerable hook (melee attacks & grapple)  //; this one doesn't have victim object (cmp) anywhere, only damager
	//DWORD module_address17_0 = modulebase + 0x1F9E50;
	//JumpBack17_0 = module_address17_0 + 12; // Address + length
	//Hook((void*)module_address17_0, (void*)TestHookCode17_0, 12);

	/* LEGACY INVULNERABLE HOOK: paired with the commented TestHookCode17 above.
	DWORD module_address17 = modulebase + 0x7B960;
	JumpBack17 = module_address17 + 5;
	Hook((void*)module_address17, (void*)TestHookCode17, 5);
	*/

	// Improved Invulnerable hook (full no-collision).
	DWORD module_address17_1 = modulebase + 0x1FA630;
	JumpBack17_1 = module_address17_1 + 6;
	Hook((void*)module_address17_1, (void*)TestHookCode17_1, 6);
	DWORD module_address17_2 = modulebase + 0x1FA397;
	JumpBack17_2 = module_address17_2 + 6;
	Hook((void*)module_address17_2, (void*)TestHookCode17_2, 6);
	DWORD module_address17_3 = modulebase + 0x1FA643;
	JumpBack17_3 = module_address17_3 + 5;
	Hook((void*)module_address17_3, (void*)TestHookCode17_3, 5);

	// Godmode hook
	DWORD module_address0 = modulebase + 0x783F0;
	JumpBack0 = module_address0 + 9; // Address + length
	Hook((void*)module_address0, (void*)TestHookCode0, 9);
	
	// Super and Ultra Damage hooks
	DWORD module_address1 = modulebase + 0x78405;
	JumpBack1 = module_address1 + 6; 
	Hook((void*)module_address1, (void*)TestHookCode1, 6);

	// Reverse Damage hook
	callback = modulebase + 0x7B940;
	DWORD module_address2 = modulebase + 0x20FEE0;
	JumpBack2 = module_address2 + 5;
	Hook((void*)module_address2, (void*)TestHookCode2, 5);

	// Infinite Ammo hook
	DWORD module_address3 = modulebase + 0x5CA38;
	JumpBack3 = module_address3 + 5; 
	Hook((void*)module_address3, (void*)TestHookCode3, 5);

	//  Freeze Trouble Meter hooks  //
	// Trouble Meter (access) hook
	DWORD module_address4_0 = modulebase + 0x4F49B;
	JumpBack4_0 = module_address4_0 + 6; 
	Hook((void*)module_address4_0, (void*)TestHookCode4_0, 6);
	// Trouble Meter (write) hook
	DWORD module_address4_1 = modulebase + 0x77593;
	JumpBack4_1 = module_address4_1 + 6; 
	Hook((void*)module_address4_1, (void*)TestHookCode4_1, 6);
	
	// Max Money hook
	/*DWORD module_address5 = modulebase + 0x2953EF;
	JumpBack5 = module_address5 + 6; 
	Hook((void*)module_address5, (void*)TestHookCode5, 6);*/

	// Max Tickets hook
	//DWORD module_address6 = modulebase + 0x141E27;
	//JumpBack6 = module_address6 + 7;
	//Hook((void*)module_address6, (void*)TestHookCode6, 7);

	//  Fly, Super Run hooks  //
	// View Angles hook
	DWORD module_address7_0 = modulebase + 0x101B6F;
	JumpBack7_0 = module_address7_0 + 6;
	Hook((void*)module_address7_0, (void*)TestHookCode7_0, 6);
	// Player Velocity hook
	/*DWORD module_address7_1 = modulebase + 0x69B34;
	JumpBack7_1 = module_address7_1 + 6;
	Hook((void*)module_address7_1, (void*)TestHookCode7_1, 6);*/
	// Override fly velocity after the entity calculates gravity/motion, then let
	// the game's original collision-aware XYZ integration run.
	DWORD module_address7_2 = modulebase + 0x7D7DF;
	JumpBack7_2 = module_address7_2 + 7;
	Hook((void*)module_address7_2, (void*)FlyPhysicsVelocityHook, 7);
	DWORD finalVerticalVelocityAddress = modulebase + 0x7DA45;
	JumpBackFlyVertical = finalVerticalVelocityAddress + 6;
	Hook((void*)finalVerticalVelocityAddress, (void*)FinalVerticalFlyVelocityHook, 6);
	// Neutralize gravity in the vehicle's own physics integrator. Forward/up/down
	// movement is coordinate-based and applied after a collision-line test.
	DWORD vehicleGravityAddress = modulebase + 0x698E2;
	JumpBackVehicleGravity = vehicleGravityAddress + 6;
	Hook((void*)vehicleGravityAddress, (void*)VehicleGravityHook, 6);

	// Replace the vehicle camera's digital left/right selection with a
	// proportional, persistent 360-degree orbit while vehicle cheats are active.
	DWORD vehicleCameraDirectionAddress = modulebase + 0x10AEDE;
	VehicleCameraDirectionOriginal = modulebase + 0x10A790;
	VehicleCameraBaseDirection = modulebase + 0x10A400;
	GetGameInputValue = modulebase + 0x338840;
	JumpBackVehicleCamera = vehicleCameraDirectionAddress + 5;
	Hook((void*)vehicleCameraDirectionAddress, (void*)VehicleCameraDirectionHook, 5);
		
	// No-Clip hook
	DWORD module_address15 = modulebase + 0x2D6FB8;
	JumpBack15 = module_address15 + 6;
	Hook((void*)module_address15, (void*)TestHookCode15, 6);

	// Teleport to Saved Location
	/*DWORD module_address8 = modulebase + 0x49166;
	JumpBack8 = module_address8 + 8;
	Hook((void*)module_address8, (void*)TestHookCode8, 8);*/

	// Pickup Coords (access)
	DWORD module_address16 = modulebase + 0x14B85;
	JumpBack16 = module_address16 + 6;
	Hook((void*)module_address16, (void*)TestHookCode16, 6);

	// Pickup Coords 2 (write)
	/*DWORD module_address16 = modulebase + 0x12E36;
	JumpBack16 = module_address16 + 7;
	Hook((void*)module_address16, (void*)TestHookCode16, 7);*/

	// Unlock All Weapons and Secret Weapons hook
	DWORD module_address10 = modulebase + 0x5CF40;
	JumpBack10 = module_address10 + 10;
	Hook((void*)module_address10, (void*)TestHookCode10, 10);

	// Unlock All Collectibles hook
	DWORD module_address11 = modulebase + 0x26467;
	JumpBack11 = module_address11 + 5;
	Hook((void*)module_address11, (void*)TestHookCode11, 5);

		//  Classroom Cheats hooks  //
	// Freeze English Class Timer hook
	DWORD module_address12_0 = modulebase + 0x2ED069;
	JumpBack12_0 = module_address12_0 + 6;
	Hook((void*)module_address12_0, (void*)TestHookCode12_0, 6);

	// Freeze Biology Class Timer hook
	DWORD module_address12_1 = modulebase + 0x2E43A4;
	JumpBack12_1 = module_address12_1 + 6;
	Hook((void*)module_address12_1, (void*)TestHookCode12_1, 6);

	// Freeze Geography Class Timer hook
	callback3 = modulebase + 0x2F4150;
	DWORD module_address12_2 = modulebase + 0x2F6EA0;
	JumpBack12_2 = module_address12_2 + 8;
	Hook((void*)module_address12_2, (void*)TestHookCode12_2, 8);

	// Freeze Math Class Timer hook
	DWORD module_address12_3 = modulebase + 0x2F8DE4;
	JumpBack12_3 = module_address12_3 + 6;
	Hook((void*)module_address12_3, (void*)TestHookCode12_3, 6);

	// Music Class Ez Progress % hook
	DWORD module_address12_4 = modulebase + 0x2FAE50;
	JumpBack12_4 = module_address12_4 + 7;
	Hook((void*)module_address12_4, (void*)TestHookCode12_4, 7);

	// Freeze Game Clock hook
	DWORD module_address13 = modulebase + 0x26135;
	JumpBack13 = module_address13 + 6;
	Hook((void*)module_address13, (void*)TestHookCode13, 6);

	// No HUD hook
	callback2 = modulebase + 0x114EF0;
	DWORD module_address14 = modulebase + 0x3B01C;
	JumpBack14 = module_address14 + 5;
	Hook((void*)module_address14, (void*)TestHookCode14, 5);

	// Free Mouse Cursor hook
	/*uintptr_t functionBaseAddress = reinterpret_cast<uintptr_t>(functionAddress);
	uintptr_t module_address9 = functionBaseAddress + 0x88A0;
	JumpBack9 = module_address9 + 5;
	Hook((void*)module_address9, (void*)TestHookCode9, 5);*/

	// Free Mouse Cursor hook (mouse disabled)
	/*DWORD module_address9 = modulebase + 0x10D0A5;
	JumpBack9 = module_address9 + 5;
	Hook((void*)module_address9, (void*)TestHookCode9, 5);*/

	// Free Mouse Cursor hook (mouse/kb disabled)
	DWORD module_address9 = modulebase + 0x10CD30;
	JumpBack9 = module_address9 + 5;
	Hook((void*)module_address9, (void*)TestHookCode9, 5);

	// Give Weapon & Ammo call
	Give_Weapon = (_Give_Weapon)(modulebase + 0x5D030);
	
	// Car Create function call
	Car_Create = (_Car_Create)(modulebase + 0x1D7870);
	Get_Vehicle_Handle = (_Get_Vehicle_Handle)(modulebase + 0x4A580);
	
	vi_list.push_back(VEHICLE_I("Aquaberry Cruiser", AQUABIKE));
	vi_list.push_back(VEHICLE_I("BMX I", BMX_2));
	vi_list.push_back(VEHICLE_I("BMX II", RETRO));
	vi_list.push_back(VEHICLE_I("BMX III", BMX_1));
	vi_list.push_back(VEHICLE_I("BMX IV", CUSTOM_BIKE));
	vi_list.push_back(VEHICLE_I("BMX V", BIKE));
	vi_list.push_back(VEHICLE_I("Racer", RACER));
	vi_list.push_back(VEHICLE_I("Mountain Bike", MOUNTAIN_BIKE));
	vi_list.push_back(VEHICLE_I("Girls'/Delivery Bike", OLAD_BIKE));
	vi_list.push_back(VEHICLE_I("'70s Bike", BAN_BIKE));
	vi_list.push_back(VEHICLE_I("Scooter", SCOOTER));
	vi_list.push_back(VEHICLE_I("Go-kart", GOKART));
	vi_list.push_back(VEHICLE_I("Mower", MOWER));
	vi_list.push_back(VEHICLE_I("Arcade 1", ARCADE_1));
	vi_list.push_back(VEHICLE_I("Arcade 2", ARCADE_2));
	vi_list.push_back(VEHICLE_I("Arcade 3", ARCADE_3));
	vi_list.push_back(VEHICLE_I("Cop Bike", BIKECOP));
	vi_list.push_back(VEHICLE_I("Police Car", POLICECAR));
	vi_list.push_back(VEHICLE_I("Taxi Cab", TAXICAB));
	vi_list.push_back(VEHICLE_I("Green Car", CARGREEN));
	vi_list.push_back(VEHICLE_I("Delivery Truck", DLVTRUCK));
	vi_list.push_back(VEHICLE_I("70 Wagon", SEVENTYWAGON));
	vi_list.push_back(VEHICLE_I("Domestic", DOMESTIC));
	vi_list.push_back(VEHICLE_I("Foreign", FOREIGN));
	vi_list.push_back(VEHICLE_I("Limo", LIMO));
	vi_list.push_back(VEHICLE_I("Truck", TRUCK));
	vi_list.push_back(VEHICLE_I("Dozer", DOZER));

	PED_Create = (_PED_Create)(modulebase + 0x1D04C0);
	Resolve_PED_Handle = (_Resolve_PED_Handle)(modulebase + 0x1C7380);
	Delete_Ped = (_Delete_Ped)(modulebase + 0x6E110);
	Make_PED_Ambient = (_Make_PED_Ambient)(modulebase + 0x7B7E0);
	Set_Ped_Active = (_Set_Ped_Active)(modulebase + 0x1F2B00);
	
	Full_Model_Changer = (_Full_Model_Changer)(modulebase + 0x78A20);
	Model_Changer = (_Model_Changer)(modulebase + 0x68660);
	Get_Model_Streaming_Info = (_Get_Model_Streaming_Info)(modulebase + 0x12DD30);
	Request_Model = (_Request_Model)(modulebase + 0x132020);
	Model_Load3 = (_Model_Load3)(modulebase + 0x1DB940);
	Destroy_Model = (_Destroy_Model)(modulebase + 0x1D9450);
	Model_Load5 = (_Model_Load5)(modulebase + 0x3C4F0);
	Load_All_Requested_Models = (_Load_All_Requested_Models)(modulebase + 0x133EE0);
	Get_Ped_Act_Obj = (_Get_Ped_Act_Obj)(modulebase + 0x1F5B10);
	Initialize_Act_Tree = (_Initialize_Act_Tree)(modulebase + 0x1F3830);

	Load_Projectile_Model = (_Load_Projectile_Model)(modulebase + 0xD9790);
	//Projectile_Create = (_Projectile_Create)(modulebase + 0xD4AF0);
	Set_Current_SWeapon = (_Set_Current_SWeapon)(modulebase + 0x25FC30);
	Get_Act_Object = (_Get_Act_Object)(modulebase + 0);
	ReInit_Animations = (_ReInit_Animations)(modulebase + 0x1F45F0);

	Give_Item = (_Give_Item)(modulebase + 0x141C30);
	//Give_Item2 = (_Give_Item2)(modulebase + 0x141D60);  // tested. this works too, however i went with the above one for now
	
	//Give_Pickup = (_Give_Pickup)(modulebase + 0x44C10);
	//Give_Collectible = (_Give_Collectible)(modulebase + 0x28A10);

	//Interior_Teleport = (_Interior_Teleport)(modulebase + 0x158A0);
	//Interior_Teleport2 = (_Interior_Teleport2)(modulebase + 0x54240);
	//Load_Area = (_Load_Area)(modulebase + 0x1DBC40);
	Save_Game = (_Save_Game)(modulebase + 0x20AB40);

	//Clothing_Manager = (_Clothing_Manager)(modulebase + 0x1BA760);  // doesn't work. check the other ones

	// ************ ImGui related ************ //

	if (!SetupWindowClass("CheatClass001"))
		throw std::runtime_error("Failed to create window class.");

	if (!SetupWindow("Cheat Window"))
		throw std::runtime_error("Failed to create window");

	if (!SetupDirectX())
		throw std::runtime_error("Failed to create device.");

	DestroyWindow();
	DestroyWindowClass();
}

class FontManager {
public:
	FontManager() noexcept;
	void LoadFont(ImGuiIO& io) noexcept;
	void UpdateFont(ImGuiIO& io) noexcept;
	void FontCombo() noexcept;
	void ColorControls() noexcept;
	void SaveConfiguration() const { SaveSettings(); }
	float GetCurrentFontSize() const noexcept;
	const ImVec4& GetAccentColor() const noexcept { return accent_color; }
	const ImVec4& GetTextColor() const noexcept { return text_color; }
	const ImVec4& GetDarkNeutralColor() const noexcept { return dark_neutral_color; }
	const ImVec4& GetHoverNeutralColor() const noexcept { return hover_neutral_color; }
	const ImVec4& GetWindowBackgroundColor() const noexcept { return window_background_color; }
	float GetMenuTransparency() const noexcept { return menu_transparency; }

private:
	int selected_index{};
	bool font_needs_update{ false };
	ImVec4 accent_color{ 222.0f / 255.0f, 0.0f, 0.0f, 1.0f };
	ImVec4 text_color{ 1.0f, 1.0f, 1.0f, 1.0f };
	ImVec4 dark_neutral_color{ 60.0f / 255.0f, 60.0f / 255.0f, 60.0f / 255.0f, 1.0f };
	ImVec4 hover_neutral_color{ 90.0f / 255.0f, 90.0f / 255.0f, 90.0f / 255.0f, 1.0f };
	ImVec4 window_background_color{ 0.0f, 0.0f, 0.0f, 1.0f };
	float menu_transparency{ 45.0f / 255.0f };

	ImVec4 saved_accent_color{ accent_color };
	ImVec4 saved_text_color{ text_color };
	ImVec4 saved_dark_neutral_color{ dark_neutral_color };
	ImVec4 saved_hover_neutral_color{ hover_neutral_color };
	ImVec4 saved_window_background_color{ window_background_color };
	float saved_menu_transparency{ menu_transparency };
	bool has_saved_color_scheme{ false };

	float GetFontSizeFromIndex(int index) const noexcept;
	void SaveSettings() const;
	void LoadSettings() noexcept;
	static bool ParseColor(const std::string& value, ImVec4& color) noexcept;
};

static FontManager fontManager;

FontManager::FontManager() noexcept {
	selected_index = 2;
	LoadSettings();
}

float FontManager::GetFontSizeFromIndex(int index) const noexcept {
	switch (index)
	{
	case 0: return 15.0f;
	case 1: return 25.0f;
	case 2: return 35.0f;
	case 3: return 45.0f;
	case 4: return 55.0f;
	default: return 35.0f;
	}
}

float FontManager::GetCurrentFontSize() const noexcept {
	return GetFontSizeFromIndex(selected_index);
}

void FontManager::SaveSettings() const {
	std::ofstream file("imgui_config.txt");
	if (!file)
		return;

	file << "FontIndex=" << selected_index << "\n";
	file << "AccentColor=" << accent_color.x << ',' << accent_color.y << ',' << accent_color.z << "\n";
	file << "TextColor=" << text_color.x << ',' << text_color.y << ',' << text_color.z << "\n";
	file << "DarkNeutralColor=" << dark_neutral_color.x << ',' << dark_neutral_color.y << ',' << dark_neutral_color.z << "\n";
	file << "HoverNeutralColor=" << hover_neutral_color.x << ',' << hover_neutral_color.y << ',' << hover_neutral_color.z << "\n";
	file << "WindowBackgroundColor=" << window_background_color.x << ',' << window_background_color.y << ',' << window_background_color.z << "\n";
	file << "MenuTransparency=" << menu_transparency << "\n";
	file << "HasSavedColorScheme=" << (has_saved_color_scheme ? 1 : 0) << "\n";
	file << "SavedAccentColor=" << saved_accent_color.x << ',' << saved_accent_color.y << ',' << saved_accent_color.z << "\n";
	file << "SavedTextColor=" << saved_text_color.x << ',' << saved_text_color.y << ',' << saved_text_color.z << "\n";
	file << "SavedDarkNeutralColor=" << saved_dark_neutral_color.x << ',' << saved_dark_neutral_color.y << ',' << saved_dark_neutral_color.z << "\n";
	file << "SavedHoverNeutralColor=" << saved_hover_neutral_color.x << ',' << saved_hover_neutral_color.y << ',' << saved_hover_neutral_color.z << "\n";
	file << "SavedWindowBackgroundColor=" << saved_window_background_color.x << ',' << saved_window_background_color.y << ',' << saved_window_background_color.z << "\n";
	file << "SavedMenuTransparency=" << saved_menu_transparency << "\n";
}

bool FontManager::ParseColor(const std::string& value, ImVec4& color) noexcept {
	std::istringstream stream(value);
	float red = 0.0f;
	float green = 0.0f;
	float blue = 0.0f;
	char comma1 = 0;
	char comma2 = 0;
	if (!(stream >> red >> comma1 >> green >> comma2 >> blue) || comma1 != ',' || comma2 != ',')
		return false;

	color.x = std::clamp(red, 0.0f, 1.0f);
	color.y = std::clamp(green, 0.0f, 1.0f);
	color.z = std::clamp(blue, 0.0f, 1.0f);
	color.w = 1.0f;
	return true;
}

void FontManager::LoadSettings() noexcept {
	std::ifstream file("imgui_config.txt");
	std::string line;

	while (std::getline(file, line)) {
		const size_t separator = line.find('=');
		if (separator == std::string::npos)
			continue;

		const std::string key = line.substr(0, separator);
		const std::string value = line.substr(separator + 1);
		if (key == "FontIndex") {
			try {
				selected_index = std::clamp(std::stoi(value), 0, 4);
			}
			catch (...) {}
		}
		else if (key == "AccentColor") ParseColor(value, accent_color);
		else if (key == "TextColor") ParseColor(value, text_color);
		else if (key == "DarkNeutralColor") ParseColor(value, dark_neutral_color);
		else if (key == "HoverNeutralColor") ParseColor(value, hover_neutral_color);
		else if (key == "WindowBackgroundColor") ParseColor(value, window_background_color);
		else if (key == "MenuTransparency") {
			try { menu_transparency = std::clamp(std::stof(value), 0.0f, 0.90f); }
			catch (...) {}
		}
		else if (key == "HasSavedColorScheme") has_saved_color_scheme = value == "1";
		else if (key == "SavedAccentColor") ParseColor(value, saved_accent_color);
		else if (key == "SavedTextColor") ParseColor(value, saved_text_color);
		else if (key == "SavedDarkNeutralColor") ParseColor(value, saved_dark_neutral_color);
		else if (key == "SavedHoverNeutralColor") ParseColor(value, saved_hover_neutral_color);
		else if (key == "SavedWindowBackgroundColor") ParseColor(value, saved_window_background_color);
		else if (key == "SavedMenuTransparency") {
			try { saved_menu_transparency = std::clamp(std::stof(value), 0.0f, 0.90f); }
			catch (...) {}
		}
	}

	// Older config files did not contain a separate saved color scheme. Treat
	// their current colors as the initial saved scheme for backward compatibility.
	if (!has_saved_color_scheme)
	{
		saved_accent_color = accent_color;
		saved_text_color = text_color;
		saved_dark_neutral_color = dark_neutral_color;
		saved_hover_neutral_color = hover_neutral_color;
		saved_window_background_color = window_background_color;
		saved_menu_transparency = menu_transparency;
		has_saved_color_scheme = true;
	}
}

void FontManager::LoadFont(ImGuiIO& io) noexcept {
	float initial_font_size = GetFontSizeFromIndex(selected_index);

	ImFontConfig font_cfg;
	font_cfg.FontDataOwnedByAtlas = false;

	if (!io.Fonts->AddFontFromMemoryTTF(
			nameFont,
			nameFontSize,
			initial_font_size,
			&font_cfg)) {
		io.Fonts->AddFontDefault();  // fallback to default font if chosen memory font fails
	}
}

void FontManager::UpdateFont(ImGuiIO& io) noexcept {
	if (!font_needs_update) return;

	ImGui_ImplDX9_InvalidateDeviceObjects();
	io.Fonts->Clear();

	float size = GetFontSizeFromIndex(selected_index);

	ImFontConfig font_cfg;
	font_cfg.FontDataOwnedByAtlas = false;

	if (!io.Fonts->AddFontFromMemoryTTF(
			nameFont,
			nameFontSize,
			size,
			&font_cfg)) {
		io.Fonts->AddFontDefault();  // fallback
	}

	ImGui_ImplDX9_CreateDeviceObjects();
	font_needs_update = false;
}

void FontManager::FontCombo() noexcept {
	static const char* items[] = { "x1", "x2", "x3", "x4", "x5" };

	float current_font_size = GetFontSizeFromIndex(selected_index);
	float scale = current_font_size / 35.0f;

	ImGui::SetNextItemWidth(200.0f * scale);

	if (ImGui::Combo("Select a font size", &selected_index, items, IM_ARRAYSIZE(items))) {
		SaveSettings();
		font_needs_update = true;

		PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
	}
}

void FontManager::ColorControls() noexcept {
	if (!ImGui::TreeNode("Menu Colors"))
		return;

	const float scale = GetCurrentFontSize() / 35.0f;
	const ImGuiColorEditFlags colorFlags =
		ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_NoInputs;
	bool saveSettings = false;

	ImGui::ColorEdit3("Accent", &accent_color.x, colorFlags);
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();
	ImGui::ColorEdit3("Text", &text_color.x, colorFlags);
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();
	ImGui::ColorEdit3("Dark Controls", &dark_neutral_color.x, colorFlags);
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();
	ImGui::ColorEdit3("Hover Controls", &hover_neutral_color.x, colorFlags);
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();
	ImGui::ColorEdit3("Window Background", &window_background_color.x, colorFlags);
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();
	int transparencyPercent = static_cast<int>((menu_transparency * 100.0f) + 0.5f);
	ImGui::SetNextItemWidth(400.0f * scale);
	if (ImGui::SliderInt("Menu Transparency", &transparencyPercent, 0, 90, "%d%%"))
		menu_transparency = transparencyPercent / 100.0f;
	saveSettings |= ImGui::IsItemDeactivatedAfterEdit();

	const float buttonSpacing = ImGui::GetStyle().ItemSpacing.x;
	const float buttonWidth = 250.0f * scale;
	if (ImGui::Button("Save Color Scheme", ImVec2(buttonWidth, 0.0f)))
	{
		saved_accent_color = accent_color;
		saved_text_color = text_color;
		saved_dark_neutral_color = dark_neutral_color;
		saved_hover_neutral_color = hover_neutral_color;
		saved_window_background_color = window_background_color;
		saved_menu_transparency = menu_transparency;
		has_saved_color_scheme = true;
		saveSettings = true;
		PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
	}
	ImGui::SameLine();
	if (ImGui::Button("Load Color Scheme", ImVec2(buttonWidth, 0.0f)))
	{
		accent_color = saved_accent_color;
		text_color = saved_text_color;
		dark_neutral_color = saved_dark_neutral_color;
		hover_neutral_color = saved_hover_neutral_color;
		window_background_color = saved_window_background_color;
		menu_transparency = saved_menu_transparency;
		saveSettings = true;
		PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
	}

	if (ImGui::Button("Restore Original Color Scheme", ImVec2((buttonWidth * 2.0f) + buttonSpacing, 0.0f)))
	{
		accent_color = { 222.0f / 255.0f, 0.0f, 0.0f, 1.0f };
		text_color = { 1.0f, 1.0f, 1.0f, 1.0f };
		dark_neutral_color = { 60.0f / 255.0f, 60.0f / 255.0f, 60.0f / 255.0f, 1.0f };
		hover_neutral_color = { 90.0f / 255.0f, 90.0f / 255.0f, 90.0f / 255.0f, 1.0f };
		window_background_color = { 0.0f, 0.0f, 0.0f, 1.0f };
		menu_transparency = 45.0f / 255.0f;
		saveSettings = true;
		PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
	}

	if (saveSettings)
		SaveSettings();

	ImGui::TreePop();
}

void gui::SetupMenu(LPDIRECT3DDEVICE9 device) noexcept
{
	auto params = D3DDEVICE_CREATION_PARAMETERS{ };
	device->GetCreationParameters(&params);

	window = params.hFocusWindow;

	originalWindowProcess = reinterpret_cast<WNDPROC>(
		SetWindowLongPtr(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(WindowProcess))
		);
	windowProcessInstalled = (originalWindowProcess != nullptr);

	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO(); (void)io;
		
	/*int my_image_width = 0;
	int my_image_height = 0;
	PDIRECT3DTEXTURE9 my_texture = NULL;
	bool Result = LoadTextureFromFile("C:\\Users\\Zenbeau\\Documents\\H4X\\Dev\\MyProjects\\Cazz_ImGui\\Bully_InternalMenu\\ext\\Logo_medium.png", &my_texture, &my_image_width, &my_image_height);
	IM_ASSERT(Result);*/
	
	// set style
	ImGui::StyleColorsDark();
	ImGui::GetIO().IniFilename = "imgui.ini";

	// font selection and size handled here
	fontManager.LoadFont(io);

	ImGui_ImplWin32_Init(window);
	ImGui_ImplDX9_Init(device);

	ImGui_ImplDX9_CreateDeviceObjects();
		
	setup = true;
}

void gui::RestoreWindowProcess() noexcept
{
	if (!windowProcessInstalled || !window || !originalWindowProcess)
		return;

	SetWindowLongPtr(
		window,
		GWLP_WNDPROC,
		reinterpret_cast<LONG_PTR>(originalWindowProcess)
	);
	windowProcessInstalled = false;

	// Synchronize with the window thread after replacing the callback so a
	// previously dispatched WindowProcess call cannot outlive this DLL.
	DWORD_PTR messageResult = 0;
	SendMessageTimeout(
		window,
		WM_NULL,
		0,
		0,
		SMTO_ABORTIFHUNG | SMTO_BLOCK,
		1000,
		&messageResult
	);
}

static bool cursorClipActive = false;

void gui::ReleaseCursorClip() noexcept
{
	if (!cursorClipActive)
		return;

	ClipCursor(nullptr);
	cursorClipActive = false;
}

void gui::UpdateCursorClip() noexcept
{
	if (!window || !IsWindow(window) || IsIconic(window) || GetForegroundWindow() != window)
	{
		ReleaseCursorClip();
		return;
	}

	RECT clientRect{};
	if (!GetClientRect(window, &clientRect))
	{
		ReleaseCursorClip();
		return;
	}

	POINT topLeft{ clientRect.left, clientRect.top };
	POINT bottomRight{ clientRect.right, clientRect.bottom };
	if (!ClientToScreen(window, &topLeft) || !ClientToScreen(window, &bottomRight))
	{
		ReleaseCursorClip();
		return;
	}

	RECT screenClientRect{ topLeft.x, topLeft.y, bottomRight.x, bottomRight.y };
	if (screenClientRect.right <= screenClientRect.left ||
		screenClientRect.bottom <= screenClientRect.top)
	{
		ReleaseCursorClip();
		return;
	}

	cursorClipActive = ClipCursor(&screenClientRect) != FALSE;
}

void gui::CenterCursorInGameWindow() noexcept
{
	if (!window || !IsWindow(window) || IsIconic(window))
		return;

	RECT clientRect{};
	if (!GetClientRect(window, &clientRect))
		return;

	POINT center{
		clientRect.left + ((clientRect.right - clientRect.left) / 2),
		clientRect.top + ((clientRect.bottom - clientRect.top) / 2)
	};
	if (ClientToScreen(window, &center))
		SetCursorPos(center.x, center.y);
}

void gui::Destroy() noexcept
{
	// ******* Cheats related... Restore bytes back when uninjecting cheat ******** //
	ReleaseCursorClip();
	RestoreCustomFpsLimit();
	fontManager.SaveConfiguration();
	
	// Invulnerable (melee attacks & grapple)  //; this one doesn't have victim object (cmp) anywhere, only damager
	/*DWORD module_address17_0 = modulebase + 0x1F9E50;
	setmemory_back((void*)module_address17_0, (BYTE*)"\x83\xEC\x14\x66\x81\x3D\x88\xAE\xC1\x00\xFF\xFF", 12);*/

	/* LEGACY INVULNERABLE RESTORE: paired with the commented legacy hook above.
	DWORD module_address17 = modulebase + 0x7B960;
	setmemory_back((void*)module_address17, (BYTE*)"\x83\xEC\x38\x53\x55", 5);
	*/

	// Improved Invulnerable restore
	DWORD module_address17_1 = modulebase + 0x1FA630;
	setmemory_back((void*)module_address17_1, (BYTE*)"\x8B\xCF\xD9\x44\x24\x68", 6);
	DWORD module_address17_2 = modulebase + 0x1FA397;
	setmemory_back((void*)module_address17_2, (BYTE*)"\x8B\x7D\x00\xD9\x45\x04", 6);
	DWORD module_address17_3 = modulebase + 0x1FA643;
	setmemory_back((void*)module_address17_3, (BYTE*)"\x6A\xFF\x8D\x4E\x60", 5);

	// Godmode restore
	DWORD module_address0 = modulebase + 0x783F0;
	setmemory_back((void*)module_address0, (BYTE*)"\x53\x8B\xD9\xD9\x83\xB8\x1C\x00\x00", 9);

	// Super and Ultra Damage restore
	DWORD module_address1 = modulebase + 0x78405;
	setmemory_back((void*)module_address1, (BYTE*)"\xD9\x93\xB8\x1C\x00\x00", 6);

	// Reverse Damage restore
	DWORD module_address2 = modulebase + 0x20FEE0;
	setmemory_back((void*)module_address2, (BYTE*)"\xE8\x5B\xBA\xE6\xFF", 5);

	// Infinite Ammo restore
	DWORD module_address3 = modulebase + 0x5CA38;
	setmemory_back((void*)module_address3, (BYTE*)"\x85\xC9\x66\x89\x06", 5);

		//  Freeze Trouble Meter //
	// Trouble Meter restore (access)
	DWORD module_address4_0 = modulebase + 0x4F49B;
	setmemory_back((void*)module_address4_0, (BYTE*)"\x8B\xB5\x40\x1D\x00\x00", 6);
	// Trouble Meter restore (write)
	DWORD module_address4_1 = modulebase + 0x77593;
	setmemory_back((void*)module_address4_1, (BYTE*)"\x89\x8E\x40\x1D\x00\x00", 6);

	// Max Money restore
	//DWORD module_address5 = modulebase + 0x2953EF;
	//setmemory_back((void*)module_address5, (BYTE*)"\x8B\x91\xA0\x1C\x00\x00", 6);

	// Max Tickets restore
	//DWORD module_address6 = modulebase + 0x141E27;
	//setmemory_back((void*)module_address6, (BYTE*)"\x8B\x04\x85\x60\x00\xCF\x00", 7);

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

	// No-Clip restore
	DWORD module_address15 = modulebase + 0x2D6FB8;
	setmemory_back((void*)module_address15, (BYTE*)"\xD9\x42\x08\xD9\x41\x0C", 6);

	// Teleport to Saved Location restore
	/*DWORD module_address8 = modulebase + 0x49166;
	setmemory_back((void*)module_address8, (BYTE*)"\x8B\x40\x08\x83\x7C\x24\x38\x10", 8);*/
	
	// Pickup Coords restore (access)
	DWORD module_address16 = modulebase + 0x14B85;
	setmemory_back((void*)module_address16, (BYTE*)"\xD8\x62\x04\xD9\x58\x04", 6);
	
	// Pickup Coords 2 restore (write)
	/*DWORD module_address16 = modulebase + 0x12E36;
	setmemory_back((void*)module_address16, (BYTE*)"\xD9\x5E\x38\x5E\x83\xC4\x18", 7);*/

	// Unlock All Weapons and Secret Weapons restore
	DWORD module_address10 = modulebase + 0x5CF40;
	setmemory_back((void*)module_address10, (BYTE*)"\x8B\x44\x24\x04\x3B\x05\x08\x41\xBF\x00", 10);
	
	// Unlock All Collectibles restore
	DWORD module_address11 = modulebase + 0x26467;
	setmemory_back((void*)module_address11, (BYTE*)"\x80\x7C\x69\x04\x00", 5);

		//  Classroom Cheats  //
	// Freeze English Class Timer restore
	DWORD module_address12_0 = modulebase + 0x2ED069;
	setmemory_back((void*)module_address12_0, (BYTE*)"\xD9\x96\xC8\x04\x00\x00", 6);
	// Freeze Biology Class Timer restore
	DWORD module_address12_1 = modulebase + 0x2E43A4;
	setmemory_back((void*)module_address12_1, (BYTE*)"\xD9\x56\x34\xD9\x1C\x24", 6);
	// Freeze Geography Class Timer restore
	DWORD module_address12_2 = modulebase + 0x2F6EA0;
	setmemory_back((void*)module_address12_2, (BYTE*)"\xD9\x5E\x34\xE8\xA8\xD2\xFF\xFF", 8);
	// Freeze Math Class Timer restore
	DWORD module_address12_3 = modulebase + 0x2F8DE4;
	setmemory_back((void*)module_address12_3, (BYTE*)"\xD9\x56\x34\xD9\x1C\x24", 6);
	// Music Class Ez Progress % restore
	DWORD module_address12_4 = modulebase + 0x2FAE50;
	setmemory_back((void*)module_address12_4, (BYTE*)"\xD9\x94\x37\x14\x83\x00\x00", 7);

	// Freeze Game Clock restore
	DWORD module_address13 = modulebase + 0x26135;
	setmemory_back((void*)module_address13, (BYTE*)"\x88\x15\x4A\xEB\xBC\x00", 6);

	// No HUD restore
	DWORD module_address14 = modulebase + 0x3B01C;
	setmemory_back((void*)module_address14, (BYTE*)"\xE8\xCF\x9E\x0D\x00", 5);
	
	// Free Mouse Cursor  restore (DINPUT8)
	/*uintptr_t functionBaseAddress = reinterpret_cast<uintptr_t>(functionAddress);
	uintptr_t module_address9 = functionBaseAddress + 0x88A0;
	setmemory_back((void*)module_address9, (BYTE*)"\x8B\xFF\x55\x8B\xEC", 5);*/

	// Free Mouse Cursor  restore (mouse disabled)
	/*DWORD module_address9 = modulebase + 0x10D0A5;
	setmemory_back((void*)module_address9, (BYTE*)"\x3D\x0C\x00\x07\x80", 5);*/

	// Free Mouse Cursor  restore (mouse/kb disabled)
	DWORD module_address9 = modulebase + 0x10CD30;
	setmemory_back((void*)module_address9, (BYTE*)"\x83\xEC\x24\x53\x55", 5);

	// ************************************************************************************ //
	
	// ImGui related
	ImGui_ImplDX9_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();

	// Normally restored before hook teardown; this is an idempotent fallback.
	RestoreWindowProcess();
	originalWindowProcess = nullptr;
	setup = false;

	DestroyDirectX();
}

HWND Get_Game_HWND()
{
	HWND hwnd_ret = *(HWND*)((uintptr_t)modulebase + 0x7D77FC);
	if (hwnd_ret)
	{
		return hwnd_ret;
	}
	return NULL;
}

//void InputHandler()
//{
//	for (int i = 0; i < 5; i++) {
//		ImGui::GetIO().MouseDown[i] = false;
//	}
//
//	int Button = -1;
//	if (GetAsyncKeyState(VK_LBUTTON)) {
//		Button = 0;
//	}
//
//	if (Button != -1) {
//		ImGui::GetIO().MouseDown[Button] = true;
//	}
//}

void align_text(const char* text, float width_avail, float padding = 0)
{
	ImVec2 size = ImGui::CalcTextSize(text);
	ImGui::SameLine(((width_avail / 1.1f) - (size.x / 1.1f)) + padding);
	ImGui::Text(text);
}

static void HelpMarker(const char* desc)
{
	ImGui::TextDisabled("(?)");
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
	{
		ImGui::BeginTooltip();
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
		ImGui::TextUnformatted(desc);
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}
}

static ImVec4 ScaledMenuColor(const ImVec4& color, float brightness, float alpha)
{
	return ImVec4(
		std::clamp(color.x * brightness, 0.0f, 1.0f),
		std::clamp(color.y * brightness, 0.0f, 1.0f),
		std::clamp(color.z * brightness, 0.0f, 1.0f),
		alpha);
}

void PlayToggleSound(bool toggle)
{
	if (toggle)
		PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
	else
		PlaySoundA(MAKEINTRESOURCEA(101), dll_handle, SND_RESOURCE | SND_ASYNC);
}


// Simple helper function to load an image into a DX9 texture with common settings
//bool LoadTextureFromFile(
//const char* filename, PDIRECT3DTEXTURE9* out_texture, int* out_width, int* out_height)
//{
//	// Load texture from disk
//	PDIRECT3DTEXTURE9 texture;
//	HRESULT hr = D3DXCreateTextureFromFileA(gui::device, filename, &texture);
//	if (hr != S_OK)
//		return false;
//
//	// Retrieve description of the texture surface so we can access its size
//	D3DSURFACE_DESC my_image_desc;
//	texture->GetLevelDesc(0, &my_image_desc);
//	*out_texture = texture;
//	*out_width = (int)my_image_desc.Width;
//	*out_height = (int)my_image_desc.Height;
//	return true;
//}

void gui::Render() noexcept
{	
	ImGuiIO& io = ImGui::GetIO();
	fontManager.UpdateFont(io);

	ImGui_ImplDX9_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();

	//ImGui::GetIO().WantCaptureMouse = open;
	ImGui::GetIO().MouseDrawCursor = open;
	if (open == true)
	{
		//InputHandler();

		const ImVec4 accentColor = fontManager.GetAccentColor();
		const ImVec4 textColor = fontManager.GetTextColor();
		const ImVec4 darkNeutralColor = fontManager.GetDarkNeutralColor();
		const ImVec4 hoverNeutralColor = fontManager.GetHoverNeutralColor();
		const ImVec4 windowBackgroundColor = fontManager.GetWindowBackgroundColor();
		const float menuTransparency = fontManager.GetMenuTransparency();

		ImGui::PushStyleColor(ImGuiCol_Text, accentColor);
		ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ScaledMenuColor(textColor, 1.0f, 180.0f / 255.0f));
		ImGui::PushStyleColor(ImGuiCol_WindowBg, ScaledMenuColor(windowBackgroundColor, 1.0f, 1.0f - menuTransparency));
		ImGui::PushStyleColor(ImGuiCol_ResizeGrip, ScaledMenuColor(accentColor, 0.60f, 180.0f / 255.0f));
		ImGui::PushStyleColor(ImGuiCol_ResizeGripActive, ScaledMenuColor(darkNeutralColor, 1.0f, 180.0f / 255.0f));
		ImGui::PushStyleColor(ImGuiCol_ResizeGripHovered, ScaledMenuColor(hoverNeutralColor, 1.0f, 180.0f / 255.0f));
		ImGuiStyle* style = &ImGui::GetStyle();
		style->WindowTitleAlign = ImVec2(0.5, 0.5);
		ImGui::SetWindowSize(ImVec2(800, 950));  // sets default window size (width, height)

		if (ImGui::Begin("Bully: Scholarship Edition (ImGui Trainer)", NULL, ImGuiWindowFlags_NoCollapse))
		{
			ImGui::PopStyleColor(6);
			ImGui::PushStyleColor(ImGuiCol_Text, textColor);
			ImGui::PushStyleColor(ImGuiCol_CheckMark, accentColor);
			ImGui::PushStyleColor(ImGuiCol_FrameBg, ScaledMenuColor(darkNeutralColor, 1.33f, 170.0f / 255.0f));
			ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ScaledMenuColor(darkNeutralColor, 0.67f, 1.0f));
			ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ScaledMenuColor(hoverNeutralColor, 1.11f, 1.0f));
			ImGui::PushStyleColor(ImGuiCol_SliderGrab, ScaledMenuColor(accentColor, 0.60f, 220.0f / 255.0f));
			ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ScaledMenuColor(accentColor, 0.60f, 1.0f));
			ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, ScaledMenuColor(accentColor, 0.60f, 1.0f));
			ImGui::PushStyleColor(ImGuiCol_Tab, ScaledMenuColor(darkNeutralColor, 1.17f, 200.0f / 255.0f));
			ImGui::PushStyleColor(ImGuiCol_TabActive, ScaledMenuColor(accentColor, 0.90f, 180.0f / 255.0f));
			ImGui::PushStyleColor(ImGuiCol_TabHovered, ScaledMenuColor(accentColor, 0.60f, 130.0f / 255.0f));
			ImGui::PushStyleColor(ImGuiCol_Button, ScaledMenuColor(darkNeutralColor, 1.0f, 200.0f / 255.0f));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, ScaledMenuColor(accentColor, 0.90f, 180.0f / 255.0f));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hoverNeutralColor);
			ImGui::PushStyleColor(ImGuiCol_Header, ScaledMenuColor(darkNeutralColor, 0.77f, 200.0f / 255.0f));
			ImGui::PushStyleColor(ImGuiCol_HeaderActive, ScaledMenuColor(accentColor, 0.90f, 180.0f / 255.0f));
			ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ScaledMenuColor(accentColor, 0.60f, 130.0f / 255.0f));
		
			float defaultHeight = ImGui::GetFrameHeight();
			float scale = fontManager.GetCurrentFontSize() / 35.0f;

			if (ImGui::BeginTabBar("MyTabBar"))
			{
				if (ImGui::BeginTabItem("Main"))
				{
					if (ImGui::Checkbox("Invulnerable", &toggle17))
					{
						PlayToggleSound(toggle17);
					}

					if (ImGui::Checkbox("Godmode", &toggle0))
					{
						PlayToggleSound(toggle0);
					}
					ImGui::SameLine();
					HelpMarker("Godmode for allies will not always work properly (on missions like 'Defend Bucky', 'The Candidate' and probably more) due to this game being a bad port, it has some bugs. Some of these bugs were fixed by SilentPatch, but there are still some bugs left unfixed at this point.");
					align_text("Numpad 0", ImGui::GetContentRegionAvail().x);

					uintptr_t health_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x1CB8 });
					if (health_ptr)
					{
						float health_value = *reinterpret_cast<float*>(health_ptr);
						
						ImGui::Text("0x%X", (unsigned int)(health_ptr));
						ImGui::SameLine();
						ImGui::SetNextItemWidth(80.0f * scale);
						if (ImGui::InputFloat("Health", &health_value, 0.0f, 0.0f, "%.0f", ImGuiInputTextFlags_EnterReturnsTrue))
						{
							*reinterpret_cast<float*>(health_ptr) = health_value;

							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}
					}

					if (ImGui::Button("Refill Player Health"))
					{
						Refill_Health();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					align_text("Alt + Numpad 8", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Knockout Player"))
					{
						KO_Player();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("If you ever get stuck or kinda broke the game (which can happen when teleporting inside to the collectibles), try KO'ing yourself, it should respawn you back up. Turn off No-Clip or Player Fly so you can fall freely into the abyss.");

					if (ImGui::Checkbox("Super Damage", &toggle1_0))
					{
						PlayToggleSound(toggle1_0);
					}
					align_text("Numpad 1", ImGui::GetContentRegionAvail().x);

					if (ImGui::Checkbox("Ultra Damage", &toggle1_1))
					{
						PlayToggleSound(toggle1_1);
					}
					align_text("Numpad 2", ImGui::GetContentRegionAvail().x);

					if (ImGui::Checkbox("Damage Multiplier", &toggle1_2))
					{
						PlayToggleSound(toggle1_2);
					}
					ImGui::SameLine();
					HelpMarker("Ctrl+Left click on the slider to input value manually. You can go out of the provided range, and you can even select a very negative number and hit allies to increase their HP, essentially giving them Godmode depending on how much reverse damage you do to them.");
					if (toggle1_2)
					{
						ImGui::SameLine();
						ImGui::SetNextItemWidth(600.0f * scale);
						ImGui::SliderFloat("##DmgMultiplier", &Dmg_Multiplier, 1.0f, 100.0f, "%.0f");
					}

					if (ImGui::Checkbox("Reverse Damage", &toggle2))
					{
						PlayToggleSound(toggle2);
					}
					align_text("Numpad 3", ImGui::GetContentRegionAvail().x);

					if (ImGui::Checkbox("Infinite Ammo", &toggle3))
					{
						PlayToggleSound(toggle3);
					}
					align_text("Numpad 4", ImGui::GetContentRegionAvail().x);

					if (ImGui::Checkbox("Freeze Trouble Meter", &toggle4))
					{
						PlayToggleSound(toggle4);
					}
					align_text("Numpad 5", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Easy Lawn Mowing"))
					{
						InstantLawnMow();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					align_text("Alt + Numpad 7", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Save Game anywhere"))
					{
						uintptr_t ecx_ptr = mem::FindAddress(modulebase + 0x01CC892C, { 0x118 });
						uintptr_t eax_ptr = mem::FindAddress(modulebase + 0x0080F634, { 0x0, 0x300 });
						
						if (ecx_ptr && eax_ptr)
						{
							Save_Game(ecx_ptr, eax_ptr);
						}
					}
					ImGui::SameLine();
					HelpMarker("Haven't tested this much, but it should allow you to save the game anywhere, even outside on the Main Map. I don't recommend saving the game during missions, but you might get away with it honestly. Depends on how the game handles it.");
					
					ImGui::EndTabItem();
				}

				if (ImGui::BeginTabItem("Weapon/Item"))
				{
					if (ImGui::TreeNode("Money"))
					{
						uintptr_t money_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x1CA0 });
						if (money_ptr)
						{
							int money_value = *reinterpret_cast<int*>(money_ptr);

							ImGui::Text("0x%X", (unsigned int)(money_ptr));
							ImGui::SameLine();
							ImGui::SetNextItemWidth(300.0f * scale);
							if (ImGui::InputInt("Money", &money_value, 0.0f, 0.0f, ImGuiInputTextFlags_EnterReturnsTrue))
							{
								*reinterpret_cast<int*>(money_ptr) = money_value;

								PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
							}
						}
						
						if (ImGui::Button("Add $50,000"))
						{
							DWORD money_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x1CA0 });

							if (money_ptr) {
								*(DWORD*)money_ptr += 5000000;
							}

							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}
						if (ImGui::Button("Add $250,000"))
						{
							AddMoney250();

							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}
						align_text("Alt + Numpad 0", ImGui::GetContentRegionAvail().x);

						if (ImGui::Button("Subtract $50,000"))
						{
							int money_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x1CA0 });

							if (money_ptr) {
								*(int*)money_ptr -= 5000000;
							}

							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}
						if (ImGui::Button("Subtract $250,000"))
						{
							int money_ptr = mem::FindAddress(modulebase + 0x81AEA8, { 0x1CA0 });

							if (money_ptr) {
								*(int*)money_ptr -= 25000000;
							}

							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}
						ImGui::TreePop();
					}

					if (ImGui::TreeNode("Give Item"))
					{
						if (ImGui::Button("Give 100 Tickets"))
						{
							Give_Tickets();  // give 100 tickets

							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}
						align_text("Numpad 7", ImGui::GetContentRegionAvail().x);

						if (ImGui::Button("Max Tickets"))
						{
							Max_Tickets();

							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}
						ImGui::SameLine();
						HelpMarker("Go to pause menu, into inventory to check that you've received the tickets.");

						if (ImGui::Button("Give Chocolates & Flowers"))
						{
							Give_Choc_Flowers();

							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}

						ImGui::TreePop();
					}

					ImGui::NewLine();

					if (ImGui::Button("Give Most Weapons"))
					{
						Get_All_Weapons(); // Get Weapons

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					//ImGui::SameLine();
					//HelpMarker("Will only give you weapons you have unlocked so far in the story. To get all weapons earlier in the game, use 'Unlock All Weapons and Secret Weapons'.");
					align_text("Alt + Numpad 1", ImGui::GetContentRegionAvail().x);

					ImGui::NewLine();

					static const char* items4[] = { "Skateboard", "Slingshot", "Super Slingshot",
						"Firecrackers", "Stink Bombs", "Carton of Eggs", "Bag of Marbles",
						"Itching Powder", "Spray Paint", "Newspapers", "Bottle Rocket Launcher",
						"Spudgun", "Rubber Band Ball", "Camera", "Digital Camera", "Super Spudgun",
						"Flashlight"
					};
					
					static int selectedItem4 = 0;
					ImGui::Text("Weapons");
					ImGui::SetNextItemWidth(550.0f * scale);
					ImGui::Combo("Select an option", &selectedItem4, items4, IM_ARRAYSIZE(items4));

					if (ImGui::Button("Give Individual Weapon"))
					{
						Give_Individual_Weapon(selectedItem4); // Get Weapons

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}

					ImGui::NewLine();

					ImGui::PushID("MyCombo3");
					const char* items6[] = {
						"Yardstick", "Baseball Bat", "Frat Paddle/Cricket Bat", "Wooden Plank/Two-by-Four", 
						"Lead Pipe", "Water Pipe A", "Water Pipe B", "Water Pipe C", "Broom", 
						"Devil Fork", "Umbrella", "Mallet", "Shield A", "Shield B", "Shield C", 
						"Pom-Pom", "Sledgehammer", "Fire Extinguisher", "Poison Gun", "Pinky Wand", 
						"Whip"
					};

					static int selectedItem6 = 0; // Index of the selected item
					ImGui::Text("Special Weapons");
					static ImGuiTextFilter filter3;
					ImGui::SetNextItemWidth(450.0f * scale);

					if (ImGui::BeginCombo("Select an option", items6[selectedItem6]))
					{
						ImGui::SetNextItemWidth(350.0f * scale);

						ImGui::InputText("Search SWeapons", filter3.InputBuf, IM_ARRAYSIZE(filter3.InputBuf));
						filter3.Build();
						for (int n = 0; n < IM_ARRAYSIZE(items6); n++)
						{
							if (filter3.PassFilter(items6[n]) || filter3.InputBuf[0] == '\0')
							{
								bool is_selected = (selectedItem6 == n);
								if (ImGui::Selectable(items6[n], is_selected))
									selectedItem6 = n;
								if (is_selected)
									ImGui::SetItemDefaultFocus();
							}
						}
						ImGui::EndCombo();
					}
					ImGui::PopID();

					if (ImGui::Button("Create Special Weapon"))
					{
						int weaponID = SWeaponsEnumMap[selectedItem6];
						Set_Current_Weapon(weaponID);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}

					ImGui::NewLine();

					ImGui::PushID("MyCombo4");
					const char* items7[] = {
						"Kick Me! sign", "Frisbee", "Brick", "Trash Lid", "Dead Rat", "Water Balloon",
						"Big Snowball", "Snowball", "Apple", "Banana", "Book A", "Book B",
						"Book C", "Book D", "Book E", "Baseball", "Basketball", "Soccer Ball",
						"Football", "Football (Bomb)", "Volcano 4000 Firework", "Plant Pot", "Vase 1", "Vase 2", "Vase 3",
						"Plate (Dish)", "Plate 2", "Cafeteria Tray", "Toilet Paper Roll", "Poo Bag"
					};

					static int selectedItem7 = 0; // Index of the selected item
					ImGui::Text("Throwable Weapons");
					static ImGuiTextFilter filter4;
					ImGui::SetNextItemWidth(450.0f * scale);

					if (ImGui::BeginCombo("Select an option", items7[selectedItem7]))
					{
						ImGui::SetNextItemWidth(350.0f * scale);

						ImGui::InputText("Search Throwables", filter4.InputBuf, IM_ARRAYSIZE(filter4.InputBuf));
						filter4.Build();
						for (int n = 0; n < IM_ARRAYSIZE(items7); n++)
						{
							if (filter4.PassFilter(items7[n]) || filter4.InputBuf[0] == '\0')
							{
								bool is_selected = (selectedItem7 == n);
								if (ImGui::Selectable(items7[n], is_selected))
									selectedItem7 = n;
								if (is_selected)
									ImGui::SetItemDefaultFocus();
							}
						}
						ImGui::EndCombo();
					}
					ImGui::PopID();

					if (ImGui::Button("Create Throwable Weapon"))
					{
						int weaponID = ThrowablesEnumMap[selectedItem7];
						Set_Current_Weapon(weaponID);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}

					//ImGui::NewLine();

					//if (ImGui::Button("clothing manager test //"))
					//{
					//	uintptr_t ClothingObj = mem::FindAddress(modulebase + 0x645A30, { });
					//	//uintptr_t ClothingObj2 = mem::FindAddress(modulebase + 0x8EFC9C, { });

					//	Clothing_Manager(0x17090AD0, 0x1707F5F4);

					//	PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					//}

					/*if (ImGui::Button("Give Collectible"))
					{
						Give_Collectible(0xBCEB50, 0x4F, 1);  // 0x4F -> rubberband inside boy's dorm

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}*/

					//if (ImGui::Button("Give Pickup"))
					//{
					//	uintptr_t playerObj = Get_Player_Object();
					//	Give_Pickup(0xC0A190, playerObj, 1);  // spudgun...can give collectible items as well
					//	
					//	PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					//}

					ImGui::NewLine();

					if (ImGui::Checkbox("Unlock All Weapons and Secret Weapons", &toggle10))
					{
						PlayToggleSound(toggle10);
					}
					align_text("Alt + Numpad 2", ImGui::GetContentRegionAvail().x);

					ImGui::EndTabItem();
				}

				if (ImGui::BeginTabItem("Movement/Speed"))
				{
					if (ImGui::TreeNode("Coordinates"))
					{
						uintptr_t playerObj = mem::FindAddress(modulebase + 0x82AA68, { 0x30 });
						if (playerObj)
						{
							float* playerX_ptr = reinterpret_cast<float*>(playerObj + 0x0);
							float* playerY_ptr = reinterpret_cast<float*>(playerObj + 0x4);
							float* playerZ_ptr = reinterpret_cast<float*>(playerObj + 0x8);
							
							ImGui::SetNextItemWidth(150.0f * scale);

							if (ImGui::InputFloat("Player X", playerX_ptr, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue))
							{
								PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
							}
							
							ImGui::SetNextItemWidth(150.0f * scale);

							if (ImGui::InputFloat("Player Y", playerY_ptr, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue))
							{
								PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
							}
							
							ImGui::SetNextItemWidth(150.0f * scale);

							if (ImGui::InputFloat("Player Z", playerZ_ptr, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue))
							{
								PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
							}
						}

						ImGui::TreePop();
					}
					ImGui::NewLine();

					static const char* items1[] = { "Aquaberry Cruiser", "BMX I", "BMX II", "BMX III", 
						"BMX IV", "BMX V", "Racer", "Mountain Bike", "Girls'/Delivery Bike", "'70s Bike",
						"Scooter", "Go-kart", "Mower", "Arcade 1", "Arcade 2", "Arcade 3", "Bike Cop",
						"Police Car", "Taxi Cab", "Car Green", "DLV Truck", "70 Wagon", "Domestic", 
						"Foreign", "Limo", "Truck", "Dozer" };
					static int selectedItem1 = 0; // Index of the selected item

					ImGui::SetNextItemWidth(450.0f * scale);

					if (ImGui::BeginCombo("Select an option", vi_list.at(selectedItem1).Get_Name().c_str()))
					{
						bool is_selected = false;

						for (size_t i = 0; i < vi_list.size(); ++i)
						{
							is_selected = false;

							if (i == (int)selectedItem1)
								is_selected = true;

							const char* vehname = vi_list.at(i).Get_Name().c_str();
							if (_stricmp(vehname, "N/A"))
							{
								if (ImGui::Selectable(vehname, is_selected))
								{
									selectedItem1 = i;
								}
							}

							if (is_selected)
								ImGui::SetItemDefaultFocus();
						}

						ImGui::EndCombo();
					}

					if (ImGui::Button("Spawn Vehicle"))
					{
						for (size_t i = 0; i < vi_list.size(); ++i)
						{
							const char* vehname = vi_list.at(i).Get_Name().c_str();
							if (!_stricmp(vehname, vi_list.at(selectedItem1).Get_Name().c_str()))
							{
								Spawn_Vehicle(vi_list.at(i).Get_ModelID());
								break;
							}
						}

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}

					if (ImGui::Checkbox("Created vehicles don't despawn", &MarkAsNeeded))
					{
						PlayToggleSound(MarkAsNeeded);
					}
					ImGui::SameLine();
					HelpMarker("Check this box BEFORE creating the desired vehicle if you don't want it despawning, otherwise they will always despawn when you go too far from it.");
					
					ImGui::NewLine();

					if (ImGui::Checkbox("Vehicle Speed", &toggle5))
					{
						PlayToggleSound(toggle5);
					}
					ImGui::SameLine();
					HelpMarker("Controls: \nForward - Shift\nUpward - Spacebar\nDownward - Caps Lock\nSpeed up - T\nSlow down - G\n\nRecommend using this with 'Vehicle Fly' to float in air.");
					align_text("Numpad 6", ImGui::GetContentRegionAvail().x);

					if (toggle5)
					{
						ImGui::Text("Vehicle Speed Modifier");
						ImGui::SameLine();
						ImGui::SetNextItemWidth(400.0f * scale);
						ImGui::SliderFloat("##VehicleSpeedSlider", &vehicleSpeed, 0.05f, 3.0f, "%.2f");
					}

					if (ImGui::Checkbox("Vehicle Fly", &toggle16))
					{
						PlayToggleSound(toggle16);
					}
					ImGui::SameLine();
					HelpMarker("Will allow your vehicle to float in air. Recommend using this with 'Vehicle Speed'");

					if (ImGui::Button("Emergency Exit Vehicle"))
					{
						forceVehicleExitRequested = true;

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}

					if (ImGui::Checkbox("Player Fly/Super Run", &toggle7))
					{
						PlayToggleSound(toggle7);
					}
					ImGui::SameLine();
					HelpMarker("Controls: \nForward - Shift\nUpward - Spacebar\nDownward - Caps Lock\nSpeed up - T\nSlow down - G");
					align_text("Numpad 8", ImGui::GetContentRegionAvail().x);

					if (toggle7)
					{
						ImGui::Text("Player Speed Modifier");
						ImGui::SameLine();
						ImGui::SetNextItemWidth(400.0f * scale);
						ImGui::SliderFloat("##PlayerSpeedSlider", &playerSpeed, 0.05f, 3.0f, "%.2f");

					}

					if (ImGui::Checkbox("Player No-Clip", &toggle15))
					{
						PlayToggleSound(toggle15);
					}
					ImGui::SameLine();
					HelpMarker("Controls: \nForward - Shift\nUpward - Spacebar\nDownward - Caps Lock");
					align_text("Numpad 9", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Save Location"))
					{
						SaveLocation();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					align_text("Ctrl + F1", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Teleport to Saved Location"))
					{
						LoadLocation();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					align_text("Ctrl + F2", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Undo Teleport"))
					{
						UndoLocation();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					align_text("Ctrl + F3", ImGui::GetContentRegionAvail().x);

					ImGui::NewLine();

					if (ImGui::Button("Teleport to Collectible (by proximity)"))
					{
						Pickup_Collectible();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("works for Transistors, Rubberbands, and G&G Cards. does not work for Gnomes, Pumpkins, and Tombstones. For this teleport cheat to work, you have to be near the collectible item in order to pick it up because the game hasn't loaded the items that are really far from you.");
					align_text("Alt + Numpad 9", ImGui::GetContentRegionAvail().x);

					ImGui::NewLine();

					if (ImGui::Button("Previous Transistor"))
					{
						Teleport_Transistor(false);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					ImGui::Text("---");
					ImGui::SameLine();
					if (ImGui::Button("Next Transistor"))
					{
						Teleport_Transistor(true);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("Previous Transistor: T + Subtract key\nNext Transistor: T + Add key\n\nThis is for all the Transistors that can be found outside. I recommend you to turn on Player Fly or No-Clip as you do these to avoid falling through the ground because when you teleport too far, the area hasn't loaded yet. Note: the game tends to crash while doing this and entering/exiting buildings afterward or while loading game. I'm not sure of the cause of the crash, could be a game bug. I would say just save regularly so you don't lose progress.");
					align_text("T + Minus ... T + Plus", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Previous Rubberband"))
					{
						Teleport_Rubberband(false);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					ImGui::Text("---");
					ImGui::SameLine();
					if (ImGui::Button("Next Rubberband"))
					{
						Teleport_Rubberband(true);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("Previous Rubberband: Left Alt + Subtract key\nNext Rubberband: Left Alt + Add key\n\nThis is for all the Rubberbands that can be found outside. I recommend you to turn on Player Fly or No-Clip as you do these to avoid falling through the ground because when you teleport too far, the area hasn't loaded yet. Note: the game tends to crash while doing this and entering/exiting buildings afterward or while loading game. I'm not sure of the cause of the crash, could be a game bug. I would say just save regularly so you don't lose progress.");
					align_text("Left Alt + Minus ... Left Alt + Plus", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Previous G&G card"))
					{
						Teleport_GnG(false);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					ImGui::Text("---");
					ImGui::SameLine();
					if (ImGui::Button("Next G&G card"))
					{
						Teleport_GnG(true);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("Previous G&G card: Right Alt + Subtract key\nNext G&G card: Right Alt + Add key\n\nThis is for all the G&G cards that can be found outside. I recommend you to turn on Player Fly or No-Clip as you do these to avoid falling through the ground because when you teleport too far, the area hasn't loaded yet. Note: the game tends to crash while doing this and entering/exiting buildings afterward or while loading game. I'm not sure of the cause of the crash, could be a game bug. I would say just save regularly so you don't lose progress.");
					align_text("Right Alt + Minus ... Right Alt + Plus", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Previous Gnome"))
					{
						Teleport_Gnome(false);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					ImGui::Text("---");
					ImGui::SameLine();
					if (ImGui::Button("Next Gnome"))
					{
						Teleport_Gnome(true);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("Previous Gnome: Left Ctrl + Subtract key\nNext Gnome: Left Ctrl + Add key\n\nI recommend you to turn on Player Fly or No-Clip as you do these to avoid falling through the ground because when you teleport too far, the area hasn't loaded yet.");
					align_text("Left Ctrl + Minus ... Left Ctrl + Plus", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Previous Pumpkin/Tombstone"))
					{
						Teleport_Pump_Tomb(false);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					ImGui::Text("---");
					ImGui::SameLine();
					if (ImGui::Button("Next Pumpkin/Tombstone"))
					{
						Teleport_Pump_Tomb(true);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("Previous Pumpkin/Tombstone: Right Ctrl + Subtract key\nNext Pumpkin/Tombstone: Right Ctrl + Add key\n\nThis only works for their Halloween locations (outside ones). If you miss this event, you'll have to go to the school basement for Pumpkins. For Tombstones, you can break them again in the 'Smash It Up' mission with Zoe in chapter 5 where you have to break stuff. I recommend you to turn on Player Fly or No-Clip as you do these to avoid falling through the ground because when you teleport too far, the area hasn't loaded yet.");
					align_text("Right Ctrl + Minus ... Right Ctrl + Plus", ImGui::GetContentRegionAvail().x);

					ImGui::NewLine();

					ImGui::PushID("MyCombo1");

					static const char* items3[] = {
						"rubberband #71 - boy's dorm",
						"pumpkin #15 - boy's dorm",
						"pumpkin #16 - boy's dorm",
						"pumpkin #17 - boy's dorm",
						"pumpkin #18 - boy's dorm",
						"rubberband #72 - girl's dorm",
						"rubberband #73 - girl's dorm",
						"G&G card #36 - girl's dorm",
						"rubberband #63 - bullworth academy floor 2",
						"rubberband #64 - bullworth academy floor 1",
						"pumpkin #19 - bullworth academy floor 1",
						"pumpkin #20 - bullworth academy floor 1",
						"pumpkin #21 - bullworth academy floor 1",
						"pumpkin #22 - bullworth academy floor 1",
						"pumpkin #23 - bullworth academy floor 1",
						"pumpkin #24 - bullworth academy floor 1",
						"pumpkin #25 - bullworth academy floor 1",
						"pumpkin #26 - bullworth academy floor 1",
						"pumpkin #27 - bullworth academy floor 2",
						"transistor #5 - bullworth academy basement",
						"rubberband #65 - bullworth academy basement",
						"rubberband #66 - bullworth academy basement",
						"rubberband #69 - library",
						"G&G card #34 - library",
						"rubberband #70 - gym",
						"G&G card #35 - gym",
						"rubberband #68 - glass jaw boxing club",
						"rubberband #75 - aquaberry shop",
						"rubberband #74 - carnival freak show",
						"G&G card #38 - carnival souvenir shop",
						"G&G card #39 - final cut changing room",
						"G&G card #40 - townie's hideout",
						"transistor #6 - dragon's wing comics",
						"rubberband #67 - dragon's wing comics",
						"G&G card #37 - dragon's wing comics",
						"go back outside"
					};
					static int selectedItem3 = 0; // Index of the selected item

					ImGui::Text("Collectibles inside  ");
					ImGui::SameLine();
					
					ImGui::SetNextItemWidth(550.0f * scale);
					ImGui::Combo("Select an option", &selectedItem3, items3, IM_ARRAYSIZE(items3));
					ImGui::PopID();

					if (ImGui::Button("Teleport to interior area"))
					{
						teleport_Inside(selectedItem3);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("You will become unable to interact with doors to go outside after teleporting inside like this. The last item in the dropdown menu is 'go back outside'. Use that to teleport back outside to make things go back to normal again. if your game is still bugged, you can try changing your x,y,z coordinates to 0,0,0 and then fall down into the abyss. Keep falling down till you get knocked out. That should make you respawn back outside.");

					ImGui::NewLine();

					if (ImGui::Checkbox("Unlock All Collectibles", &toggle11))
					{
						PlayToggleSound(toggle11);
					}
					ImGui::SameLine();
					HelpMarker("Will unlock all collectibles in the pause menu, but won't trigger collectible completion flag i.e. you likely won't get reward. I recommend teleporting to each one to properly collect them. I don't recommend using this until you have at least beat the game. If you get all collectibles early and then as you may know, on some missions you're supposed to collect transistors for example, you won't be able to collect that transistor because you already unlocked them all with this cheat. You might get stuck on the mission, so use at your own risk.");
					align_text("Alt + Numpad 3", ImGui::GetContentRegionAvail().x);

					//ImGui::NewLine();
					
					ImGui::EndTabItem();
				}

				if (ImGui::BeginTabItem("Ped"))
				{
					const char* items2[] = { "Zoe", "Beatrice", "Algernon", "Fatty", "Melvin",
						"Thad", "Bucky", "Cornelius", "Earnest", "Donald", "Damon", "Kirby", "Mandy",
						"Dan", "Luis", "Casey", "Bo", "Ted", "Juri", "Peanut", "Hal", "Johnny",
						"Lefty", "Lola", "Lucky", "Vance", "Ricky", "Norton", "Gord", "Tad",
						"Chad", "Bif", "Justin", "Bryce", "Bryce 2", "Darby", "Pinky", "Angie",
						"Parker", "Jerry", "Otto", "Leon", "Duncan", "Henry", "Gurney",
						"Omar", "Zoe 2", "Max", "Seth", "Edward", "Karl", "Theo", "Ms. Peabody",
						"Mr. Burton", "Mr. Luntz", "Mr. Galloway", "Edna", "Ms. Winston", "Mrs. Mcrae",
						"Mr. Huntingdon", "Mrs. Carvin", "Ms. Phillips", "Mr. Slawter", "Dr. Crabblesnitch",
						"Sheldon", "Christy", "Gloria", "Pedro", "Constantinos", "Ray",
						"Ivan", "Trevor", "Eunice", "Russell", "Dr. Bambillo",
						"Mr. Sullivan", "Ms. Kopke", "Ms. Rushinski", "Ms. Isaacs", "Bethany Jones",
						"Orourke", "Officer Monson", "Zack Owens", "Trent", "Tobias Mason",
						"Mr. Grant", "Mascot", "Mr. Oh", "Christy 2", "Edgar",
						"Luis 2", "Mandy 2", "Pinky 2", "Beatrice 2",
						"Lola 2", "Officer Williams", "Jimmy Wrestling", "Davis", "Mr. Breckindale",
						"Mr. Doolin", "Troy", "Nate", "Mr. Carmichael", "Nicky Charles",
						"Mr. Watts", "Ms. Abby", "Mihailovich", "Kirby 2", "Ted 2",
						"Dan 2", "Damon 2", "Freeley", "Dorsey", "Hector",
						"Osbourne", "Chad 2", "Justin 2", "Parker 2", "Mariatheresa",
						"Bob", "Fatty 2", "Chuck", "Ian", "Fenwick",
						"Neil", "Mr. Svenson", "Denny", "Mr. Galloway 2", "Gary",
						"Krakauer", "Mr. Moratti", "Bif 2", "Peter", "Mr. Smith",
						"Rat", "Melody", "Karen", "Gordon", "Brandy",
						"Pitbull", "Lance", "Crystal", "Mr. Martin", "Ethan",
						"Wade", "Tom", "Mr. Ramirez", "Mr. Huntingdon 2", "Otto 2",
						"Mr. Wiggins", "Floyd", "Leon 2", "Henry 2", "Fatty 3",
						"Stan", "Handy", "Gregory", "Pedro 2", "Gary 2",
						"Lucky 2", "Donald 2", "Parker 3", "Casey 2", "Peter 2",
						"Angie 2", "Pinky 3", "Damon 3", "Gordon 2", "Ivan 2",
						"Trevor 2", "Bif 3", "Vance 2", "Thad 2", "Pinky 4",
						"Russell 2", "Tad 2", "Bryce 3", "Justin 3", "Angie 3",
						"Christy 3", "Pinky 5", "Mr. Buba", "Mr. Gordon", "Mrs. Lisburn",
						"Fatty 4", "Betty", "Lightning", "Zeke", "Alfred",
						"Paris", "Courtney", "Delilah", "Drew", "Castillo",
						"Edgar 2", "Gurney 2", "Jerry 2", "Leon 3", "Hal 2",
						"Norton 2", "Peanut 2", "Vance 3", "Bo 2", "Damon 4",
						"Juri 2", "Kirby 3", "Algernon 2", "Bucky 2", "Thad 3",
						"Parker 4", "Justin 4", "Tad 3", "Gord 2", "Earnest 2",
						"Ted 3", "Johnny 2", "Darby 2", "Pitbull 2", "Pitbull 3", "Edna 2",
						"Mcinnis", "Johnson", "Thad 4", "Sheldon 2", "Pedro 3",
						"Ivan 3", "Trevor 3", "Mr. Burton 2", "Mandy 3", "Bo 3",
						"Casey 3", "Punchbag", "Officer Monson 2", "Constantinos 2", "Mcinnis 2",
						"Mcinnis 3", "Officer Williams 2", "Bryce 4", "Bryce 5", "Chad 3",
						"Chad 4", "Bif 4", "Justin 5", "Justin 6", "Parker 5",
						"Parker 6", "Geography Teacher", "Music Teacher", "Elf F", "Elf M",
						"Hobo Santa", "Santa", "Santa NB", "Peter 3", "Eunice 2", "Melody 2",
						"Pedro 4" 
					};

					static int selectedItem2 = 0; // Index of the selected item

					static ImGuiTextFilter filter;

					ImGui::SetNextItemWidth(450.0f * scale);

					if (ImGui::BeginCombo("Select an option", items2[selectedItem2]))
					{
						//ImGui::SameLine();
						ImGui::SetNextItemWidth(350.0f * scale);

						ImGui::InputText("Search Ped", filter.InputBuf, IM_ARRAYSIZE(filter.InputBuf));
						filter.Build();
						for (int n = 0; n < IM_ARRAYSIZE(items2); n++)
						{
							if (filter.PassFilter(items2[n]) || filter.InputBuf[0] == '\0')
							{
								bool is_selected = (selectedItem2 == n);
								if (ImGui::Selectable(items2[n], is_selected))
									selectedItem2 = n;
								if (is_selected)
									ImGui::SetItemDefaultFocus();
							}
						}
						ImGui::EndCombo();
					}

					if (ImGui::Button("Create Ped"))
					{
						Spawn_PED((PEDS)(selectedItem2 + 2));

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					if (ImGui::Button("Delete All Peds"))
					{
						Destroy_All_Peds();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::NewLine();
					
					ImGui::PushID("MyCombo2");

					const char* items5[] = { "Jimmy", "Zoe", "Beatrice", "Algernon", "Fatty", "Melvin",
						"Thad", "Bucky", "Cornelius", "Earnest", "Donald", "Damon", "Kirby", "Mandy",
						"Dan", "Luis", "Casey", "Bo", "Ted", "Juri", "Peanut", "Hal", "Johnny",
						"Lefty", "Lola", "Lucky", "Vance", "Ricky", "Norton", "Gord", "Tad",
						"Chad", "Bif", "Justin", "Bryce", "Bryce 2", "Darby", "Pinky", "Angie",
						"Parker", "Jerry", "Otto", "Leon", "Duncan", "Henry", "Gurney",
						"Omar", "Zoe 2", "Max", "Seth", "Edward", "Karl", "Theo", "Ms. Peabody",
						"Mr. Burton", "Mr. Luntz", "Mr. Galloway", "Edna", "Ms. Winston", "Mrs. Mcrae",
						"Mr. Huntingdon", "Mrs. Carvin", "Ms. Phillips", "Mr. Slawter", "Dr. Crabblesnitch",
						"Sheldon", "Christy", "Gloria", "Pedro", "Constantinos", "Ray",
						"Ivan", "Trevor", "Eunice", "Russell", "Dr. Bambillo",
						"Mr. Sullivan", "Ms. Kopke", "Ms. Rushinski", "Ms. Isaacs", "Bethany Jones",
						"Orourke", "Officer Monson", "Zack Owens", "Trent", "Tobias Mason",
						"Mr. Grant", "Mascot", "Mr. Oh", "Christy 2", "Edgar",
						"Luis 2", "Mandy 2", "Pinky 2", "Beatrice 2",
						"Lola 2", "Officer Williams", "Jimmy Wrestling", "Davis", "Mr. Breckindale",
						"Mr. Doolin", "Troy", "Nate", "Mr. Carmichael", "Nicky Charles",
						"Mr. Watts", "Ms. Abby", "Mihailovich", "Kirby 2", "Ted 2",
						"Dan 2", "Damon 2", "Freeley", "Dorsey", "Hector",
						"Osbourne", "Chad 2", "Justin 2", "Parker 2", "Mariatheresa",
						"Bob", "Fatty 2", "Chuck", "Ian", "Fenwick",
						"Neil", "Mr. Svenson", "Denny", "Mr. Galloway 2", "Gary",
						"Krakauer", "Mr. Moratti", "Bif 2", "Peter", "Mr. Smith",
						"Rat", "Melody", "Karen", "Gordon", "Brandy",
						"Pitbull", "Lance", "Crystal", "Mr. Martin", "Ethan",
						"Wade", "Tom", "Mr. Ramirez", "Mr. Huntingdon 2", "Otto 2",
						"Mr. Wiggins", "Floyd", "Leon 2", "Henry 2", "Fatty 3",
						"Stan", "Handy", "Gregory", "Pedro 2", "Gary 2",
						"Lucky 2", "Donald 2", "Parker 3", "Casey 2", "Peter 2",
						"Angie 2", "Pinky 3", "Damon 3", "Gordon 2", "Ivan 2",
						"Trevor 2", "Bif 3", "Vance 2", "Thad 2", "Pinky 4",
						"Russell 2", "Tad 2", "Bryce 3", "Justin 3", "Angie 3",
						"Christy 3", "Pinky 5", "Mr. Buba", "Mr. Gordon", "Mrs. Lisburn",
						"Fatty 4", "Betty", "Lightning", "Zeke", "Alfred",
						"Paris", "Courtney", "Delilah", "Drew", "Castillo",
						"Edgar 2", "Gurney 2", "Jerry 2", "Leon 3", "Hal 2",
						"Norton 2", "Peanut 2", "Vance 3", "Bo 2", "Damon 4",
						"Juri 2", "Kirby 3", "Algernon 2", "Bucky 2", "Thad 3",
						"Parker 4", "Justin 4", "Tad 3", "Gord 2", "Earnest 2",
						"Ted 3", "Johnny 2", "Darby 2", "Pitbull 2", "Pitbull 3", "Edna 2",
						"Mcinnis", "Johnson", "Thad 4", "Sheldon 2", "Pedro 3",
						"Ivan 3", "Trevor 3", "Mr. Burton 2", "Mandy 3", "Bo 3",
						"Casey 3", "Punchbag", "Officer Monson 2", "Constantinos 2", "Mcinnis 2",
						"Mcinnis 3", "Officer Williams 2", "Bryce 4", "Bryce 5", "Chad 3",
						"Chad 4", "Bif 4", "Justin 5", "Justin 6", "Parker 5",
						"Parker 6", "Geography Teacher", "Music Teacher", "Elf F", "Elf M",
						"Hobo Santa", "Santa", "Santa NB", "Peter 3", "Eunice 2", "Melody 2",
						"Pedro 4" 
					};

					static int selectedItem5 = 0; // Index of the selected item

					static ImGuiTextFilter filter2;

					ImGui::SetNextItemWidth(450.0f * scale);

					if (ImGui::BeginCombo("Select an option", items5[selectedItem5]))
					{
						ImGui::SetNextItemWidth(350.0f * scale);

						ImGui::InputText("Search Model", filter2.InputBuf, IM_ARRAYSIZE(filter2.InputBuf));
						filter2.Build();
						for (int n = 0; n < IM_ARRAYSIZE(items5); n++)
						{
							if (filter2.PassFilter(items5[n]) || filter2.InputBuf[0] == '\0')
							{
								bool is_selected = (selectedItem5 == n);
								if (ImGui::Selectable(items5[n], is_selected))
									selectedItem5 = n;
								if (is_selected)
									ImGui::SetItemDefaultFocus();
							}
						}
						ImGui::EndCombo();
					}
					ImGui::PopID();

					if (ImGui::Button("Swap Model"))
					{
						Swap_Model((PEDS)PedEnumMap[selectedItem5 + 0]);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					//ImGui::SameLine();
					//HelpMarker("At first, using Swap Model followed by Alt+Tabbing was known to crash the game, but I think I have fixed this issue");

					if (ImGui::TreeNode("Set Ped Flags (Player)"))
					{
						uintptr_t playerObj = Get_Player_Object();

						if (playerObj)
						{
							uintptr_t flagAddr2 = playerObj + 0x1314 + 2 * 4;
							PedFlag2 = *(bool*)flagAddr2;
							if (ImGui::Checkbox("IsCrouching", &PedFlag2))
							{
								*(bool*)flagAddr2 = PedFlag2;

								PlayToggleSound(PedFlag2);
							}

							uintptr_t flagAddr9 = playerObj + 0x1314 + 9 * 4;
							PedFlag9 = *(bool*)flagAddr9;
							if (ImGui::Checkbox("FadeOut", &PedFlag9))
							{
								*(bool*)flagAddr9 = PedFlag9;

								PlayToggleSound(PedFlag9);
							}

							uintptr_t flagAddr24 = playerObj + 0x1314 + 24 * 4;
							PedFlag24 = *(bool*)flagAddr24;
							if (ImGui::Checkbox("UnlimitedAmmo", &PedFlag24))
							{
								*(bool*)flagAddr24 = PedFlag24;

								PlayToggleSound(PedFlag24);
							}

							uintptr_t flagAddr30 = playerObj + 0x1314 + 30 * 4;
							PedFlag30 = *(bool*)flagAddr30;
							if (ImGui::Checkbox("Undamageable", &PedFlag30))
							{
								*(bool*)flagAddr30 = PedFlag30;

								PlayToggleSound(PedFlag30);
							}
							
							uintptr_t flagAddr42 = playerObj + 0x1314 + 42 * 4;
							PedFlag42 = *(bool*)flagAddr42;
							if (ImGui::Checkbox("CanDriveCars", &PedFlag42))
							{
								*(bool*)flagAddr42 = PedFlag42;

								PlayToggleSound(PedFlag42);
							}

							uintptr_t flagAddr58 = playerObj + 0x1314 + 58 * 4;
							PedFlag58 = *(bool*)flagAddr58;
							if (ImGui::Checkbox("Immortal", &PedFlag58))
							{
								*(bool*)flagAddr58 = PedFlag58;

								PlayToggleSound(PedFlag58);
							}
						}
						
						ImGui::TreePop();
					}
					ImGui::SameLine();
					HelpMarker("These flags will revert back to their original value after you get busted and stuff. You can turn on the 'Immortal' flag which will make it so you can't get busted or get knocked out. If a box is still checked despite the flag effect no longer working, try deactivating then activating it again.");
					
					ImGui::EndTabItem();
				}

				if (ImGui::BeginTabItem("Misc"))
				{
					if (ImGui::Checkbox("Classroom Cheats", &toggle12))
					{
						PlayToggleSound(toggle12);
					}
					align_text("Alt + Numpad 4", ImGui::GetContentRegionAvail().x);
					{
						if (toggle12)
						{
							ImGui::Text("	");
							ImGui::SameLine();
							if (ImGui::Checkbox("Freeze English Class Timer", &toggle12_0))
							{
								PlayToggleSound(toggle12_0);
							}
							align_text("F1", ImGui::GetContentRegionAvail().x);

							ImGui::Text("	");
							ImGui::SameLine();
							if (ImGui::Checkbox("Freeze Biology Class Timer", &toggle12_1))
							{
								PlayToggleSound(toggle12_1);
							}
							align_text("F2", ImGui::GetContentRegionAvail().x);

							ImGui::Text("	");
							ImGui::SameLine();
							if (ImGui::Checkbox("Freeze Geography Class Timer", &toggle12_2))
							{
								PlayToggleSound(toggle12_2);
							}
							align_text("F3", ImGui::GetContentRegionAvail().x);

							ImGui::Text("	");
							ImGui::SameLine();
							if (ImGui::Checkbox("Freeze Math Class Timer", &toggle12_3))
							{
								PlayToggleSound(toggle12_3);
							}
							align_text("F4", ImGui::GetContentRegionAvail().x);

							ImGui::Text("	");
							ImGui::SameLine();
							if (ImGui::Checkbox("Music Class Ez Progress %", &toggle12_4))
							{
								PlayToggleSound(toggle12_4);
							}
							align_text("F5", ImGui::GetContentRegionAvail().x);
						}
					}

					if (ImGui::Checkbox("Freeze Game Clock", &toggle13))
					{
						PlayToggleSound(toggle13);
					}
					align_text("Alt + Numpad 5", ImGui::GetContentRegionAvail().x);

					const float timeRowStartX = ImGui::GetCursorPosX();
					const float timeButtonColumn = timeRowStartX
						+ ImGui::CalcTextSize("Fast Forward Time  ").x
						+ ImGui::GetStyle().ItemSpacing.x;
					ImGui::Text("Reverse Time  ");
					ImGui::SameLine(timeButtonColumn);
					if (ImGui::Button("    -    "))
					{
						ReverseTime();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					align_text("F6", ImGui::GetContentRegionAvail().x);

					ImGui::Text("Fast Forward Time  ");
					ImGui::SameLine(timeButtonColumn);
					if (ImGui::Button("    +    "))
					{
						ForwardTime();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					align_text("F7", ImGui::GetContentRegionAvail().x);

					if (ImGui::Checkbox("No HUD", &toggle14))
					{
						PlayToggleSound(toggle14);
					}
					align_text("Alt + Numpad 6", ImGui::GetContentRegionAvail().x);

					ImGui::NewLine();

					if (ImGui::Checkbox("Custom FPS Limit", &customFpsEnabled))
					{
						PlayToggleSound(customFpsEnabled);
					}
					ImGui::SameLine();
					HelpMarker("Enter a whole-number FPS limit, then press Enter to apply it. A value of 0 unlocks the frame rate.\n\nSome missions and cutscenes can malfunction above 30 or 60 FPS, so temporarily return to 30 if one behaves incorrectly.");
					if (customFpsEnabled)
					{
						ImGui::SetNextItemWidth(180.0f * scale);
						if (ImGui::InputInt("FPS Limit", &fpsLimitInput, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue))
						{
							committedFpsLimit = fpsLimitInput <= 0 ? 0 : std::clamp(fpsLimitInput, 10, 1000);
							fpsLimitInput = committedFpsLimit;
							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}

						if (measuredGameFps > 0.0f)
							ImGui::Text("Current Game FPS: %.1f", measuredGameFps);
						else
							ImGui::Text("Current Game FPS: measuring...");
					}

					ImGui::NewLine();

					fontManager.FontCombo();  // font size combo
					fontManager.ColorControls();

					ImGui::EndTabItem();
				}

				//if (ImGui::BeginTabItem("Credits"))
				//{
				//	ImGui::Text("- Made by Zenbeau\n- Special thanks to seifmagdi for his continuous support.");
				//	//ImGui::Image((void*)pTexture, ImVec2(300.0f, 200.0f));

				//	ImGui::EndTabItem();
				//}
				ImGui::EndTabBar();
			}
			
			ImGui::PopStyleColor(17);
			ImGui::End();
		}
	}

	ImGui::EndFrame();
	ImGui::Render();
	ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
}

LRESULT CALLBACK WindowProcess(
	HWND window,
	UINT message,
	WPARAM wideParam,
	LPARAM longParam
) 
{
	DllCallbackScope callbackScope;
	if (dllUnloading.load(std::memory_order_acquire))
	{
		return CallWindowProc(
			gui::originalWindowProcess,
			window,
			message,
			wideParam,
			longParam
		);
	}

	if (message == WM_KILLFOCUS ||
		(message == WM_ACTIVATEAPP && wideParam == FALSE) ||
		(message == WM_SIZE && wideParam == SIZE_MINIMIZED))
	{
		gui::ReleaseCursorClip();
	}

	// toggle menu
	if (GetAsyncKeyState(VK_HOME) & 1)
	{
		gui::open = !gui::open;
		if (gui::open)
			gui::CenterCursorInGameWindow();
	}

	// pass messages to imgui
	if (gui::open && ImGui_ImplWin32_WndProcHandler(
		window,
		message,
		wideParam,
		longParam
	)) return 1L;

	/*static bool altKeyPressed = false;
	static bool F4Pressed = false;
	static bool F5Pressed = false;
	static bool F6Pressed = false;
	
	if (gui::open)
	{
		switch (message)
		{
		case WM_KEYDOWN:
		{
			if (wideParam == VK_MENU)
			{
				altKeyPressed = true;
			}
			else if (altKeyPressed)
			{
				if (wideParam == VK_F4)
				{
					SaveLocation();

					PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				}
				else if (wideParam == VK_F5)
				{
					LoadLocation();

					PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				}
				else if (wideParam == VK_F6)
				{
					UndoLocation();

					PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				}
			}
		}
		break;

		case WM_KEYUP:
		{
			if (wideParam == VK_MENU)
			{
				altKeyPressed = false;
			}
			else if (wideParam == VK_F4)
			{
				F4Pressed = false;
			}
			else if (wideParam == VK_F5)
			{
				F5Pressed = false;
			}
			else if (wideParam == VK_F6)
			{
				F6Pressed = false;
			}
			break;
		}
		}
	}*/
	
	return CallWindowProc(
		gui::originalWindowProcess,
		window,
		message,
		wideParam,
		longParam
	);
}
