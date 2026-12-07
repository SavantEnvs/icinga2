// Shared init for the icinga2 libFuzzer harnesses (mirrors test/icingaapplication-fixture.cpp).
#pragma once
#include "base/application.hpp"
#include "base/logger.hpp"
#include "icinga/icingaapplication.hpp"
#include <cstddef>
#include <cstdint>

namespace fuzz {
inline void InitIcinga()
{
	static bool done = false;
	if (done)
		return;
	done = true;
	icinga::Application::InitializeBase();
	icinga::IcingaApplication::Ptr app = new icinga::IcingaApplication();
	using namespace icinga;
	static_pointer_cast<ConfigObject>(app)->OnConfigLoaded();
	// Keep stderr readable: only critical log lines (process-global, set once and never changed).
	icinga::Logger::SetConsoleLogSeverity(icinga::LogCritical);
}
}
