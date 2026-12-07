// Icinga DSL: ConfigCompiler (flex/bison) + Expression::Evaluate in a sandboxed frame.
// The same compiler/evaluator handles API filters and /v1/console scripts.
#include "fuzz_common.hpp"
#include "base/scriptframe.hpp"
#include "config/configcompiler.hpp"
#include "config/expression.hpp"
#include <exception>

using namespace icinga;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	fuzz::InitIcinga();
	try {
		std::unique_ptr<Expression> expr = ConfigCompiler::CompileText("<fuzz>", String(std::string(reinterpret_cast<const char*>(data), size)));
		if (!expr)
			return 0;
		// Sandboxed: object/apply/import/include/library are rejected and only side-effect-free
		// functions are callable, so an input cannot change process-global state.
		ScriptFrame frame(true);
		frame.Sandboxed = true;
		Value v = expr->Evaluate(frame);
		(void)v.GetType();
	} catch (const std::exception&) {
	}
	return 0;
}
