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
	try
	{
		TrainerLog::Write("Setting up existing game hooks and DX9 discovery device.");
		TrainerLog::Flush();
		gui::Setup();
		hooks::Setup();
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

	while (!((GetAsyncKeyState(VK_MENU) & 0x8000) && (GetAsyncKeyState(VK_END) & 0x8000))) {
		TrainerLog::Heartbeat();
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
	}

UNLOAD:
	TrainerLog::Write("Shutdown requested; restoring existing trainer state.");
	TrainerLog::Flush();
	hooks::Destroy();
	gui::Destroy();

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