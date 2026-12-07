// Version parsing and comparison (Utility::ParseVersion / Utility::CompareVersion), as used on
// versions reported by cluster peers and in config. Input: two version strings separated by '\n'.
// Kept apart from fuzz_utility because CompareVersion's pad loop underflows (size_t) and exhausts
// memory on most inputs, which would otherwise hide the other string helpers.
#include "fuzz_common.hpp"
#include "base/utility.hpp"
#include <exception>
#include <string>

using namespace icinga;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	fuzz::InitIcinga();
	std::string in(reinterpret_cast<const char*>(data), size);
	size_t nl = in.find('\n');
	String a = in.substr(0, nl);
	String b = nl == std::string::npos ? String() : String(in.substr(nl + 1));
	try { (void)Utility::ParseVersion(a); } catch (const std::exception&) {}
	try { (void)Utility::CompareVersion(a, b); } catch (const std::exception&) {}
	return 0;
}
