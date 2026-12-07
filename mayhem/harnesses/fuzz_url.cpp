// REST API URL parsing + request-parameter merging (query string and JSON body).
// Input: URL, then '\n', then the request body.
#include "fuzz_common.hpp"
#include "remote/url.hpp"
#include "remote/httputility.hpp"
#include <exception>
#include <string>

using namespace icinga;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	fuzz::InitIcinga();
	std::string in(reinterpret_cast<const char*>(data), size);
	size_t nl = in.find('\n');
	std::string url = in.substr(0, nl);
	std::string body = nl == std::string::npos ? std::string() : in.substr(nl + 1);
	try {
		Url::Ptr u = new Url(url);
		(void)u->Format();
		(void)u->Format(true, true);
		(void)HttpUtility::FetchRequestParameters(u, body);
	} catch (const std::exception&) {
	}
	return 0;
}
