// String helpers that see untrusted data: glob Match, CidrMatch, (un)escaping, UTF-8 validation,
// Base64 (HTTP Basic auth); version parsing/comparison lives in fuzz_compareversion. Input: two strings separated by '\n'.
#include "fuzz_common.hpp"
#include "base/base64.hpp"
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
	try { (void)Utility::Match(a, b); } catch (const std::exception&) {}
	try { (void)Utility::CidrMatch(a, b); } catch (const std::exception&) {}
	try { (void)Utility::UnescapeString(a); } catch (const std::exception&) {}
	try { (void)Utility::EscapeString(a, "%\n\t", false); } catch (const std::exception&) {}
	try { (void)Utility::ValidateUTF8(in); } catch (const std::exception&) {}
	try { (void)Utility::EscapeShellArg(a); } catch (const std::exception&) {}
	try {
		String d = Base64::Decode(in);
		(void)Base64::Encode(d);
	} catch (const std::exception&) {}
	return 0;
}
