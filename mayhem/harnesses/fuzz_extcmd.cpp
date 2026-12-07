// ExternalCommandProcessor::Execute(producer, line): the Nagios/Icinga external command language read
// from the command pipe (compat ExternalCommandListener) and from Livestatus COMMAND. Input: one
// "[<timestamp>] <COMMAND>;<arg>;..." line per input line, up to 8, on the fixture's Hosts, Services,
// groups, users and commands. Commands are allow-listed on the name Execute dispatches on
// (fuzz_fixture.hpp); all objects are reset after every input.
#include "fuzz_fixture.hpp"
#include "base/wait-group.hpp"
#include "icinga/externalcommandprocessor.hpp"
#include <exception>

using namespace icinga;

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
	fuzz::InitObjects();
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	fuzz::InitObjects();
	std::vector<String> lines = String(std::string(reinterpret_cast<const char*>(data), size)).Split("\n");
	StoppableWaitGroup::Ptr producer = new StoppableWaitGroup();
	int n = 0;
	for (const String& line : lines) {
		if (line.IsEmpty())
			continue;
		if (++n > 8)
			break;
		try {
			String name = fuzz::ExternalCommandName(line);
			if (!name.IsEmpty() && !fuzz::AllowedExternalCommand(name))
				continue;
			ExternalCommandProcessor::Execute(producer, line);
		} catch (const std::exception&) {
			// ExternalCommandListener logs the exception and reads the next line.
		}
	}
	fuzz::ResetObjects();
	return 0;
}
