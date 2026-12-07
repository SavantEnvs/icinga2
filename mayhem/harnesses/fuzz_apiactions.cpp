// /v1/actions/* handlers (lib/icinga/apiactions.cpp) as ActionsHandler runs them: the request body's JSON
// object becomes `params`, and ApiAction::Invoke(target, user, params) runs the action on each target.
// Input: up to 8 lines, each one action: byte 0 picks the action, byte 1 the target object (Host or
// Service from the fixture), the rest is the JSON body. Several actions per input let a remove-* act on
// what an add/schedule action created. All objects are reset after every input (fuzz_fixture.hpp).
// Not run: execute-command (spawns a process), shutdown-process/restart-process (end the process) and
// generate-ticket (no target, CA code covered by `certificate`).
#include "fuzz_fixture.hpp"
#include "base/json.hpp"
#include "remote/apiaction.hpp"
#include <exception>

using namespace icinga;

static const char* const kActions[] = {
	"process-check-result", "reschedule-check", "send-custom-notification", "delay-notification",
	"acknowledge-problem", "remove-acknowledgement", "add-comment", "remove-comment",
	"schedule-downtime", "remove-downtime",
};
static const char* const kHosts[] = {"test-01", "test-02"};

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
	fuzz::InitObjects();
	return 0;
}

static ConfigObject::Ptr PickTarget(uint8_t b)
{
	String host = kHosts[b & 1];
	if (b & 2)
		return Service::GetByNamePair(host, "svc");
	return Host::GetByName(host);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	fuzz::InitObjects();
	std::vector<String> lines = String(std::string(reinterpret_cast<const char*>(data), size)).Split("\n");
	int n = 0;
	for (const String& line : lines) {
		if (line.GetLength() < 2)
			continue;
		if (++n > 8)
			break;
		ApiAction::Ptr action = ApiAction::GetByName(kActions[uint8_t(line[0]) % (sizeof(kActions) / sizeof(kActions[0]))]);
		ConfigObject::Ptr target = PickTarget(uint8_t(line[1]));
		try {
			Value body = JsonDecode(line.SubStr(2));
			// HttpUtility::FetchRequestParameters only accepts a JSON object as the request body.
			if (!body.IsObjectType<Dictionary>())
				continue;
			Dictionary::Ptr params = body;
			(void)action->Invoke(target, nullptr, params);
		} catch (const std::exception&) {
			// ActionsHandler turns an exception into a 500 response.
		}
	}
	fuzz::ResetObjects();
	return 0;
}
