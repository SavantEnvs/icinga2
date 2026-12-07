// Netstring framing (length-prefixed messages) read from a stream.
#include "fuzz_common.hpp"
#include "base/fifo.hpp"
#include "base/netstring.hpp"
#include "base/stream.hpp"
#include <exception>

using namespace icinga;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	// A peer never delivers an empty chunk: socket reads return >0 bytes or end the stream. An empty
	// FIFO also has no buffer yet (m_Buffer == nullptr), which FIFO::Read hands to memcpy.
	if (size == 0)
		return 0;
	fuzz::InitIcinga();
	try {
		FIFO::Ptr f = new FIFO();
		f->Write(data, size);
		f->Close();
		StreamReadContext ctx;
		String msg;
		for (int i = 0; i < 4096; i++) {
			StreamReadStatus st = NetString::ReadStringFromStream(f, &msg, ctx, false, 64 * 1024);
			if (st != StatusNewItem)
				break;
		}
	} catch (const std::exception&) {
	}
	return 0;
}
