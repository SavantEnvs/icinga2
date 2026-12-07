// $macro$ expansion (MacroProcessor) with dictionary resolvers, as in test/icinga-macros.cpp.
#include "fuzz_common.hpp"
#include "base/array.hpp"
#include "base/dictionary.hpp"
#include "icinga/macroprocessor.hpp"
#include <exception>

using namespace icinga;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	fuzz::InitIcinga();
	String s(std::string(reinterpret_cast<const char*>(data), size));
	// Resolvers are rebuilt per input, so nothing carries over between inputs.
	Dictionary::Ptr macrosA = new Dictionary();
	macrosA->Set("testA", 7);
	macrosA->Set("testB", "hello");
	Dictionary::Ptr macrosB = new Dictionary();
	macrosB->Set("testA", 3);
	macrosB->Set("testC", "world");
	Array::Ptr testD = new Array();
	testD->Add(3);
	testD->Add("test");
	macrosB->Set("testD", testD);
	MacroProcessor::ResolverList resolvers;
	resolvers.emplace_back("macrosA", macrosA);
	resolvers.emplace_back("macrosB", macrosB);
	try {
		String missing;
		(void)MacroProcessor::ResolveMacros(s, resolvers, nullptr, &missing);
		(void)MacroProcessor::ValidateMacroString(s);
	} catch (const std::exception&) {
	}
	return 0;
}
