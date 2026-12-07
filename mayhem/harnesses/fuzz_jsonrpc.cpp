// Cluster JSON-RPC message decoding + safe-mode Deserialize (typed object reconstruction).
#include "fuzz_common.hpp"
#include "base/serializer.hpp"
#include "base/dictionary.hpp"
#include "remote/jsonrpc.hpp"
#include <exception>

using namespace icinga;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	fuzz::InitIcinga();
	try {
		Dictionary::Ptr msg = JsonRpc::DecodeMessage(String(std::string(reinterpret_cast<const char*>(data), size)));
		if (!msg)
			return 0;
		Value params = msg->Get("params");
		Value d = Deserialize(params, true);
		(void)Serialize(d, FAState | FAConfig);
		(void)Deserialize(params, true, FAConfig);
	} catch (const std::exception&) {
	}
	return 0;
}
