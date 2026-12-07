// JsonDecode (SAX decoder over nlohmann, depth limit) + JsonEncode round trip.
#include "fuzz_common.hpp"
#include "base/json.hpp"
#include <exception>

using namespace icinga;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	fuzz::InitIcinga();
	try {
		Value v = JsonDecode(String(std::string(reinterpret_cast<const char*>(data), size)));
		String a = JsonEncode(v);
		String b = JsonEncode(v, true);
		(void)JsonDecode(a);
		(void)b;
	} catch (const std::exception&) {
	}
	return 0;
}
