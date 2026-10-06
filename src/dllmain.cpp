#define WIN32_LEAN_AND_MEAN
#include "TrainerLog.h"

#include <Windows.h>
#include <thread>
#include <cstdint>

#include "gui.h"
#include "hooks.h"


//setup function
void Setup(const HMODULE instance)
{
    TrainerLog::WorkerSession logSession(instance, "DX9");
	bool gameHooksReady = false;
	try
	{
		TrainerLog::Write("Setting up existing game hooks and DX9 discovery device.");
		TrainerLog::Flush();
		gui::Setup();
		hooks::Setup();
		gameHooksReady = true;
		TrainerLog::Ready();
	}
	catch (const std::exception& error)
	{
		TrainerLog::Write("STARTUP FAILED: setup raised an exception; see preceding stage/results.");
		TrainerLog::Flush();
		MessageBeep(MB_ICONERROR);
		MessageBox(
			0,
			error.what(),
			"cheat error",
			MB_OK | MB_ICONEXCLAMATION
		);

		goto UNLOAD;
	}

	while (!hooks::unloadRequested.load(std::memory_order_acquire) &&
		!((GetAsyncKeyState(VK_MENU) & 0x8000) && (GetAsyncKeyState(VK_END) & 0x8000))) {
		TrainerLog::Heartbeat();
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
	}

UNLOAD:
	TrainerLog::Write("Shutdown requested; restoring existing trainer state.");
	TrainerLog::Flush();
	if (gameHooksReady)
	{
		// Model/clothing and D3D9 teardown must run on the game/render thread.
		// Keep protection hooks installed until that cleanup has completed.
		dllUnloading.store(true, std::memory_order_release);
		hooks::unloadRequested.store(true, std::memory_order_release);
		ULONGLONG nextUnloadStatus = GetTickCount64() + 5000;
		while (!hooks::unloadCleanupComplete.load(std::memory_order_acquire))
		{
			if (GetTickCount64() >= nextUnloadStatus)
			{
				TrainerLog::Write("Unload pending: waiting for game frame/deferred player refresh; DLL remains loaded.");
				TrainerLog::Flush();
				nextUnloadStatus = GetTickCount64() + 5000;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
	}
	else
	{
		// Startup failed before a rendering hook existed. No game renderer
		// backend has been created; release only partially initialized state.
		dllUnloading.store(true, std::memory_order_release);
		hooks::Destroy();
		gui::Destroy();
	}
	if (gameHooksReady)
		hooks::Destroy();

	TrainerLog::Close();
	FreeLibraryAndExitThread(instance, 0);
}

// entry point
BOOL APIENTRY DllMain(HMODULE hModule,
	DWORD  ul_reason_for_call,
	LPVOID lpReserved
)
{
	switch (ul_reason_for_call)
	{
	case DLL_PROCESS_ATTACH:
	{
		dll_handle = hModule;
		CloseHandle(CreateThread(nullptr, 0, (LPTHREAD_START_ROUTINE)Setup, hModule, 0, nullptr));
	}
	case DLL_THREAD_ATTACH:
	case DLL_THREAD_DETACH:
	case DLL_PROCESS_DETACH:
		break;
	}
	return TRUE;
}
