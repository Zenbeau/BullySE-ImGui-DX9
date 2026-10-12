#pragma once
#include <Windows.h>
#include <cstdint>

inline bool toggle5 = false;  // Vehicle Speed
inline bool toggle16 = false;  // Vehicle Fly
inline bool vehicleLandingRequested = false;
inline bool forceVehicleExitRequested = false;
inline int JumpBackVehicleGravity{};
inline int JumpBackVehicleCamera{};
inline uintptr_t VehicleCameraDirectionOriginal{};
inline uintptr_t VehicleCameraBaseDirection{};
inline uintptr_t GetGameInputValue{};
inline uintptr_t JumpBackEmergencyInput{}, SkipEmergencyInputDispatch{};
	inline float vehicleCameraYaw{};
	inline bool vehicleCameraOrbitActive{};
	inline float vehicleSpeed{ 0.40f };

// Fly, Super Run
	inline int JumpBack7_0{}; // View Angles
	//inline int JumpBack7_1{}; // Player Velocity
	inline int JumpBack7_2{}; // Fly/Super Run
	inline int JumpBackFlyVertical{};
	inline float viewAngles{}; // still being used in no-clip so don't remove
	inline uintptr_t viewAngles2{};
	//inline float pCoords1{};
	inline float playerSpeed{ 0.30f };
	inline float currentPlayerVerticalVelocity{};
	inline float currentPlayerForwardVelocityX{};
	inline float currentPlayerForwardVelocityY{};
	inline bool playerForwardVelocityActive{};
	inline float negative_float{ -1.0f }; // still being used in no-clip so don't remove
	//inline int store_value{};
	inline bool toggle7 = false;  // Player Speed
inline bool playerFlyEnabled = false;
inline bool playerFlyActive = false;

namespace Flight
{
    void InstallInlineHooks();
    void RestoreInlineHooks();
    bool InstallNativeHooks();
    void CaptureControllerInput();
    void IntegratePlayerMotion(uintptr_t entity, void(__thiscall* original)(uintptr_t));
    bool CanDriveCarsPreference();
    void SetCanDriveCarsPreference(bool enabled);
    void Deactivate();
    bool CleanupComplete();
    bool PrepareUnloadOnGameThread();
}
void HandleEmergencyVehicleExit();
