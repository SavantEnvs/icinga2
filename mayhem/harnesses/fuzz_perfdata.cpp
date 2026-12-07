// Plugin output / performance data parsing (check results from monitored hosts).
#include "fuzz_common.hpp"
#include "base/array.hpp"
#include "base/objectlock.hpp"
#include "base/perfdatavalue.hpp"
#include "icinga/pluginutility.hpp"
#include <exception>

using namespace icinga;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	fuzz::InitIcinga();
	try {
		auto out = PluginUtility::ParseCheckOutput(String(std::string(reinterpret_cast<const char*>(data), size)));
		Array::Ptr pd = PluginUtility::SplitPerfdata(out.second);
		{
			ObjectLock olock(pd);
			for (const Value& item : pd) {
				try {
					PerfdataValue::Ptr p = PerfdataValue::Parse(item);
					(void)p->Format();
				} catch (const std::exception&) {
				}
			}
		}
		// FormatPerfdata iterates without the object lock; callers freeze first (test/icinga-perfdata.cpp),
		// else ASSERT(Frozen() || OwnsLock()) in Array::Begin fires.
		pd->Freeze();
		(void)PluginUtility::FormatPerfdata(pd, true);
		(void)PluginUtility::FormatPerfdata(pd, false);
	} catch (const std::exception&) {
	}
	return 0;
}
