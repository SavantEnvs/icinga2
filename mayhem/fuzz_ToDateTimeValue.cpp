// Ported from the legacy mayhemheroes target `todatetimevalue`. Convert::ToDateTimeValue alone is an
// identity function, so the converted timestamp is also formatted with Utility::FormatDateTime
// (strftime-style format string from the input), the DSL DateTime.format() path.
#include <stdint.h>
#include <stdio.h>
#include <climits>
#include <exception>
#include <string>

#include <fuzzer/FuzzedDataProvider.h>
#include "base/convert.hpp"
#include "base/utility.hpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    FuzzedDataProvider provider(data, size);
    double x = provider.ConsumeFloatingPoint<double>();
    double ts = icinga::Convert::ToDateTimeValue(x);
    std::string fmt = provider.ConsumeRemainingBytesAsString();
    try {
        (void)icinga::Utility::FormatDateTime(fmt.c_str(), ts);
    } catch (const std::exception&) {
    }
    return 0;
}
