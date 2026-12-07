// LivestatusQuery: the Livestatus query language (GET <table> + Columns/Filter/Stats/And/Or/Negate/
// Sort/Limit/OutputFormat/Separators headers ...), as LivestatusListener::ClientHandler runs it on the
// lines a client sent: LivestatusQuery(lines, compat_log_path).Execute(producer, stream). Queries the
// fixture's objects; the output goes to a StdioStream. A COMMAND query runs ExternalCommandProcessor, so it is
// held to the same command allow-list as `extcmd`, and all objects are reset after every input.
#include "fuzz_fixture.hpp"
#include "base/stdiostream.hpp"
#include <sstream>
#include "base/wait-group.hpp"
#include "livestatus/livestatusquery.hpp"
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
	// LivestatusListener::ClientHandler reads lines until an empty one and passes them without the "\n".
	std::vector<String> lines = String(std::string(reinterpret_cast<const char*>(data), size)).Split("\n");
	while (!lines.empty() && lines.back().IsEmpty())
		lines.pop_back();
	if (lines.empty())
		return 0;
	// The verb and command as LivestatusQuery's constructor parses them from the first line.
	size_t sp = lines[0].FindFirstOf(" ");
	if (sp != String::NPos && lines[0].SubStr(0, sp) == "COMMAND") {
		String name;
		try {
			name = fuzz::ExternalCommandName(lines[0].SubStr(sp + 1));
		} catch (const std::exception&) {
			// ExternalCommandProcessor::Execute throws at the same point, before any lookup.
		}
		if (!name.IsEmpty() && !fuzz::AllowedExternalCommand(name))
			return -1;
	}
	try {
		LivestatusQuery::Ptr query = new LivestatusQuery(lines, "");
		// test/livestatus.cpp's stream. Not a FIFO: FIFO::Write(nullptr-buffer, 0) on an empty FIFO
		// trips UBSan (fifo.cpp:83), and the listener writes to a socket stream, never a FIFO.
		std::stringstream ss;
		StdioStream::Ptr out = new StdioStream(&ss, false);
		(void)query->Execute(new StoppableWaitGroup(), out);
	} catch (const std::exception&) {
		// ClientHandler logs the exception and closes the connection.
	}
	fuzz::ResetObjects();
	return 0;
}
