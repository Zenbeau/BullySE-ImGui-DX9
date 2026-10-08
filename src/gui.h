#pragma once
#include <d3d9.h>
#include <cstdint>
#include <atomic>
#include <vector>

		// ----------- Globals ----------- //
inline HINSTANCE dll_handle;
inline int modulebase{};
inline std::atomic_bool dllUnloading{ false };
inline std::atomic_uint32_t activeDllCallbacks{ 0 };

class DllCallbackScope final
{
public:
	DllCallbackScope() noexcept
	{
		activeDllCallbacks.fetch_add(1, std::memory_order_acq_rel);
	}

	~DllCallbackScope() noexcept
	{
		activeDllCallbacks.fetch_sub(1, std::memory_order_acq_rel);
	}

	DllCallbackScope(const DllCallbackScope&) = delete;
	DllCallbackScope& operator=(const DllCallbackScope&) = delete;
};

// boolean checks to avoid 0x8000 hotkeys from spamming
inline bool insertLast = false;
inline bool num0Last = false, num1Last = false, num2Last = false, num3Last = false, num4Last = false;
inline bool num5Last = false, num6Last = false, num7Last = false, num8Last = false, num9Last = false;
inline bool altNum0Last = false, altNum1Last = false, altNum2Last = false, altNum3Last = false, altNum4Last = false;
inline bool altNum5Last = false, altNum6Last = false, altNum7Last = false, altNum8Last = false, altNum9Last = false;
inline bool f1Last = false, f2Last = false, f3Last = false, f4Last = false, f5Last = false, f6Last = false, f7Last = false;
inline bool ctrlF1Last = false, ctrlF2Last = false, ctrlF3Last = false;
inline bool tMinusLast = false, tPlusLast = false;
inline bool lAltMinusLast = false, lAltPlusLast = false;
inline bool rAltMinusLast = false, rAltPlusLast = false;
inline bool lCtrlMinusLast = false, lCtrlPlusLast = false;
inline bool rCtrlMinusLast = false, rCtrlPlusLast = false;

// Invulnerable
	inline bool toggle17 = false;  // Improved Invulnerable (full no collision)
	//inline int JumpBack17_0{};
	//inline int JumpBack17{};  // Legacy Invulnerable (punch/kick no collision, but npc can still grab)
	inline int JumpBack17_1{};  // Improved Invulnerable (full no collision for strikes & grapples)
	inline int JumpBack17_2{};
	inline int JumpBack17_3{};

// Godmode
	inline int JumpBack0{};
	inline bool toggle0 = false;  // Godmode
// Super, Ultra Damage, Damage Multiplier
	inline int JumpBack1{};
	inline float DmgVal1_0{ 200 };
	inline float DmgVal1_1{ 2000 };
	inline float Dmg_Multiplier{ 1 };
	inline bool toggle1_0 = false;  // Super Damage
	inline bool toggle1_1 = false;  // Ultra Damage
	inline bool toggle1_2 = false;  // Damage Multiplier
// Reverse Damage
	inline int JumpBack2{};
	inline int callback{};
	inline bool toggle2 = false;  // Reverse Damage
// Infinite Ammo
	inline int JumpBack3{};
	inline WORD write_ammo{ 30 };
	//int conditional_jmpA{ modulebase + 0x5CAC6 };
	inline bool toggle3 = false;  // Infinite Ammo
// Freeze Trouble Meter
	inline int JumpBack4_0{};  // access
	inline int JumpBack4_1{};  // write
	inline int trouble_meter{ 0 };
	inline bool toggle4 = false;  // Freeze Trouble Meter
// Max Money
	//int JumpBack5{};
	//int write_money{ 99999999 };
// Max Tickets
	inline int JumpBack6{};
	//int write_tickets{ 9999 };
	//inline bool toggle6 = false;  // Max Tickets

inline bool MarkAsNeeded = false;  // vehicle despawn flag
inline bool toggle5 = false;  // Vehicle Speed
inline bool toggle16 = false;  // Vehicle Fly
inline bool vehicleLandingRequested = false;
inline bool forceVehicleExitRequested = false;
inline int JumpBackVehicleGravity{};
inline int JumpBackVehicleCamera{};
inline uintptr_t VehicleCameraDirectionOriginal{};
inline uintptr_t VehicleCameraBaseDirection{};
inline uintptr_t GetGameInputValue{};
	inline float vehicleCameraYaw{};
	inline bool vehicleCameraOrbitActive{};
	inline float vehicleSpeed{ 0.3f };

// Custom FPS limiter. fpsLimitInput is intentionally separate from the
// committed value so editing the input cannot affect the game before Enter.
inline bool customFpsEnabled = false;
inline int fpsLimitInput = 60;
inline int committedFpsLimit = 60;
inline int originalRuntimeFpsLimit = 0;
inline bool originalFpsLimitCaptured = false;
inline std::uint64_t lastGameFrameCounter = 0;
inline std::uint64_t fpsSampleStartCounter = 0;
inline int fpsSampleFrameCount = 0;
inline float measuredGameFps = 0.0f;

// Fly, Super Run
	inline int JumpBack7_0{}; // View Angles
	//inline int JumpBack7_1{}; // Player Velocity
	inline int JumpBack7_2{}; // Fly/Super Run
	inline int JumpBackFlyVertical{};
	inline float viewAngles{}; // still being used in no-clip so don't remove
	inline uintptr_t viewAngles2{};
	//inline float pCoords1{};
	inline float playerSpeed{ 0.3f };
	inline float currentPlayerVerticalVelocity{};
	inline float currentPlayerForwardVelocityX{};
	inline float currentPlayerForwardVelocityY{};
	inline bool playerForwardVelocityActive{};
	inline float negative_float{ -1.0f }; // still being used in no-clip so don't remove
	//inline int store_value{};
	inline bool toggle7 = false;  // Fly, Super Run
// No-Clip
	inline int JumpBack15{};
	inline float speed2{ 0.05f };
	inline int store_value2{};
	inline bool toggle15 = false;  // No-Clip
// Teleport to Saved Location
	inline int JumpBack8{};

// Pickup Coords
	inline int JumpBack16{};
	inline uintptr_t Collectible_Coord_Base{};

//inline bool toggle9 = false;  // Give Weapons & Ammo

// Unlock All Weapons and Secret Weapons
	inline int JumpBack10{};
	inline bool toggle10 = false;  // Unlock All Weapons and Secret Weapons
// Unlock All Collectibles
	inline int JumpBack11{};
	inline bool toggle11 = false;  // Unlock All Collectibles
// Classroom Cheats
	inline int JumpBack12_0{};
	inline int JumpBack12_1{};
	inline int JumpBack12_2{};
	inline int callback3{};
	inline int JumpBack12_3{};
	inline int JumpBack12_4{};
	inline float floatVal1{ 25 };
	inline float floatVal2{ 180 };
	inline bool toggle12 = false;  // Classroom Cheats checkbox
	inline bool toggle12_0 = false;  // Freeze English Class Timer
	inline bool toggle12_1 = false;  // Freeze Biology Class Timer
	inline bool toggle12_2 = false;  // Freeze Geography Class Timer
	inline bool toggle12_3 = false;  // Freeze Math Class Timer
	inline bool toggle12_4 = false;  // Music Class Ez Progress %
// Freeze Game Clock
	inline int JumpBack13{};
	inline uintptr_t clock_Base{};
	inline bool toggle13 = false;  // Freeze Game Clock
// No HUD
	inline int JumpBack14{};
	inline int callback2{};
	inline bool toggle14 = false;  // No HUD
// Free Mouse Cursor
	inline int JumpBack9{};
	//int conditional_jmpB{ modulebase + 0x1CCECF0 };

// Ped Flags
inline bool PedFlag2 = false;  // IsCrouching
inline bool PedFlag9 = false;  // FadeOut
inline bool PedFlag24 = false;  // UnlimitedAmmo
inline bool PedFlag30 = false;  // Undamageable
inline bool PedFlag42 = false;  // CanDriveCars
inline bool PedFlag58 = false;  // Immortal

void Get_All_Weapons();
void Give_Individual_Weapon(int selectedItem4);
void SaveLocation();
void LoadLocation();
void UndoLocation();
void Player_Speed();
void Vehicle_Speed();
void Vehicle_Fly();
void HandleEmergencyVehicleExit();
void UpdateCustomFpsLimit();
void RestoreCustomFpsLimit();
void Refill_Health();
void AddMoney250();
void Give_Tickets();
void Max_Tickets();
void InstantLawnMow();
void Pickup_Collectible();
void Teleport_Transistor(bool next);
void Teleport_Rubberband(bool next);
void Teleport_GnG(bool next);
void Teleport_Gnome(bool next);
void Teleport_Pump_Tomb(bool next);
void teleport_Inside(int selectedItem3);
void ForwardTime();
void ReverseTime();

HWND Get_Game_HWND();
uintptr_t Get_Player_Object();
namespace mem
{
	uintptr_t FindAddress(uintptr_t ptr, std::vector<unsigned int> offsets);
}
using LoadAllRequestedModelsFn = void(__cdecl*)(char);
extern LoadAllRequestedModelsFn Load_All_Requested_Models;
void PlayToggleSound(bool toggle);
//void LoadAndDisplayTexture(IDirect3DDevice9* pDevice);

namespace gui
{
	// show menu?
	inline bool open = false;
	// Keep the toggle chord captured until both stick buttons are released.
	inline bool controllerToggleHeld = false;

	// is menu setup?
	inline bool setup = false;

	//winapi related
	inline HWND window = nullptr;
	inline WNDCLASSEX windowClass = { };
	inline WNDPROC originalWindowProcess = nullptr;
	inline bool windowProcessInstalled = false;

	// dx stuff
	inline LPDIRECT3DDEVICE9 device = nullptr;
	inline LPDIRECT3D9 d3d9 = nullptr;

	bool SetupWindowClass(const char* windowClassName) noexcept;
	void DestroyWindowClass() noexcept;

	bool SetupWindow(const char* windowName) noexcept;
	void DestroyWindow() noexcept;

	bool SetupDirectX() noexcept;
	void DestroyDirectX() noexcept;

	// setup device
	void Setup();

	void SetupMenu(LPDIRECT3DDEVICE9 device) noexcept;
	void RestoreWindowProcess() noexcept;
	bool PrepareUnloadOnGameThread() noexcept;
	void Destroy() noexcept;
	void UpdateCursorClip() noexcept;
	void ReleaseCursorClip() noexcept;
	void CenterCursorInGameWindow() noexcept;

	void Render() noexcept;
}
