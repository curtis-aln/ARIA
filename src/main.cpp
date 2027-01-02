
#include "simulation/settings/settings.h"
#include "simulation/simulation.h"
#include "Utils/CrashLogger.h"
#include "Utils/random/random.h"
#include <exception>
#include <iostream>
#include <string_view>


extern "C"
{
	__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
	__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

#ifdef _WIN32
#define NOMINMAX
#include <Windows.h>
#endif

int main()
{
#ifdef _WIN32
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
#endif

	_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_CHECK_ALWAYS_DF);

	std::string_view startup_stage = "process setup";
	try
	{
		std::cout << "ARIA - Artificial Realistic Intelligent Agents\n";

		if (SimulationSettings::set_seed)
		{
			constexpr int seed = 0;
			Random::set_seed(seed);
			std::cout << "[startup] Random seed: " << seed << '\n';
		}

		startup_stage = "settings loading";
		std::cout << "[startup] Loading settings from " << ARIA_SETTINGS_PATH << std::endl;
		load_settings(ARIA_SETTINGS_PATH);
		std::cout << "[startup] Settings ready; simulation threads: "
			<< WorldSettings::updating_threads << '\n';

		startup_stage = "simulation construction";
		std::cout << "[startup] Creating simulation...\n" << std::flush;
		Simulation simulation;
		std::cout << "[startup] Simulation initialized.\n";

		startup_stage = "simulation run";
		simulation.run_simulation();
	}
	catch (const std::exception& error)
	{
		std::cerr << "[FATAL] Failure during " << startup_stage << ": " << error.what() << '\n';
		return 1;
	}

	return 0;
}