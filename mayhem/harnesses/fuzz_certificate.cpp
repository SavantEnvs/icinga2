// PEM certificate parsing + accessors, as for the cert in a pki::RequestCertificate message.
#include "fuzz_common.hpp"
#include "base/tlsutility.hpp"
#include <exception>

using namespace icinga;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	fuzz::InitIcinga();
	static bool ssl = (InitializeOpenSSL(), true);
	(void)ssl;
	try {
		std::shared_ptr<X509> c = StringToCertificate(String(std::string(reinterpret_cast<const char*>(data), size)));
		if (!c)
			return 0;
		try { (void)GetCertificateCN(c); } catch (const std::exception&) {}
		try { (void)GetSubjectAltNames(c); } catch (const std::exception&) {}
		try { (void)GetSignatureAlgorithm(c); } catch (const std::exception&) {}
		try { (void)IsCa(c); } catch (const std::exception&) {}
		try { (void)CertificateToString(c); } catch (const std::exception&) {}
	} catch (const std::exception&) {
	}
	return 0;
}
