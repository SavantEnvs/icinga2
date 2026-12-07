// Legacy time period day-definition and time-range parser.
// Input: day definition, then '\n', then time ranges.
#include "fuzz_common.hpp"
#include "icinga/legacytimeperiod.hpp"
#include <ctime>
#include <exception>
#include <string>

using namespace icinga;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	fuzz::InitIcinga();
	std::string in(reinterpret_cast<const char*>(data), size);
	size_t nl = in.find('\n');
	std::string daydef = in.substr(0, nl);
	std::string ranges = nl == std::string::npos ? std::string("00:00-24:00") : in.substr(nl + 1);
	// Fixed reference time (2024-03-15 12:00:00, a Friday) so results depend only on the input.
	tm ref{};
	ref.tm_year = 124; ref.tm_mon = 2; ref.tm_mday = 15; ref.tm_hour = 12; ref.tm_wday = 5; ref.tm_yday = 74;
	ref.tm_isdst = -1;
	try {
		tm r = ref;
		(void)LegacyTimePeriod::IsInDayDefinition(daydef, &r);
	} catch (const std::exception&) {
	}
	try {
		tm r = ref;
		(void)LegacyTimePeriod::FindNextSegment(daydef, ranges, &r);
	} catch (const std::exception&) {
	}
	return 0;
}
