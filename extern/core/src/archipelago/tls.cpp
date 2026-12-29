// TLS 1.2 at most: the program may be doing TLS on another thread at the same time (online play), and Mbed TLS's PSA
// (TLS 1.3's keys) isn't safe on two threads in a build without its threading layer.
#include "tls.h"

#ifdef PCC_ARCHIPELAGO_MBEDTLS

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#include "system.h"

namespace pcc {
namespace archipelago {
namespace {

const int HANDSHAKE_MS = 10000;
const int STEP_MS = 50;

class MbedTls final : public Tls {
public:
    explicit MbedTls(const SocketOptions& options) : mOptions(options) {
        mbedtls_ssl_init(&mSsl);
        mbedtls_ssl_config_init(&mConfig);
        mbedtls_x509_crt_init(&mRoots);
        mbedtls_entropy_init(&mEntropy);
        mbedtls_ctr_drbg_init(&mRandom);
    }

    ~MbedTls() override {
        mbedtls_ssl_free(&mSsl);
        mbedtls_ssl_config_free(&mConfig);
        mbedtls_x509_crt_free(&mRoots);
        mbedtls_ctr_drbg_free(&mRandom);
        mbedtls_entropy_free(&mEntropy);
    }

    bool Start(Socket socket, const std::string& host, const std::atomic<bool>* stop, std::string* error) override {
        mSocket = socket;
        mStop = stop;
        if (!Prepare(host)) {
            *error = "a secure connection couldn't be set up";
            return false;
        }
        int result;
        int tries = 0;
        while ((result = mbedtls_ssl_handshake(&mSsl)) != 0) {
            if ((result == MBEDTLS_ERR_SSL_WANT_READ || result == MBEDTLS_ERR_SSL_WANT_WRITE) && ++tries < 2 &&
                !*mStop) {
                continue;
            }
            char why[120];
            mbedtls_strerror(result, why, sizeof(why));
            *error = result == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED
                         ? "the server's certificate wasn't recognised (is the clock right?)"
                         : "a secure connection failed: " + std::string(why);
            return false;
        }
        mIsUp = true;
        return true;
    }

    int Write(const void* data, size_t size) override {
        const int sent = mbedtls_ssl_write(&mSsl, static_cast<const unsigned char*>(data), size);
        if (sent == MBEDTLS_ERR_SSL_WANT_WRITE || sent == MBEDTLS_ERR_SSL_WANT_READ) {
            return 0;
        }
        return sent > 0 ? sent : -1;
    }

    int Read(void* data, size_t size, int ms) override {
        if (mbedtls_ssl_get_bytes_avail(&mSsl) == 0 && !WaitReadable(mSocket, ms)) {
            return 0;
        }
        const int received = mbedtls_ssl_read(&mSsl, static_cast<unsigned char*>(data), size);
        if (received == MBEDTLS_ERR_SSL_WANT_READ || received == MBEDTLS_ERR_SSL_WANT_WRITE) {
            return 0;
        }
        return received > 0 ? received : -1;
    }

    void End() override {
        if (mIsUp) {
            mbedtls_ssl_close_notify(&mSsl);
        }
    }

private:
    bool Prepare(const std::string& host) {
        static const unsigned char LABEL[] = "paper-cut-core";
        if (mOptions.startTls != nullptr) {
            mOptions.startTls();
        }
        if (mbedtls_ctr_drbg_seed(&mRandom, mbedtls_entropy_func, &mEntropy, LABEL, sizeof(LABEL) - 1) != 0 ||
            mbedtls_ssl_config_defaults(&mConfig, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                        MBEDTLS_SSL_PRESET_DEFAULT) != 0) {
            return false;
        }
        if (!mOptions.roots.empty() &&  // (PEM's size counts the zero at its end)
            mbedtls_x509_crt_parse(&mRoots, reinterpret_cast<const unsigned char*>(mOptions.roots.c_str()),
                                   mOptions.roots.size() + 1) < 0) {
            return false;
        }
        AddSystemRoots();
        mbedtls_ssl_conf_max_tls_version(&mConfig, MBEDTLS_SSL_VERSION_TLS1_2);
        mbedtls_ssl_conf_authmode(&mConfig, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&mConfig, &mRoots, nullptr);
        mbedtls_ssl_conf_rng(&mConfig, mbedtls_ctr_drbg_random, &mRandom);
        if (mbedtls_ssl_setup(&mSsl, &mConfig) != 0 || mbedtls_ssl_set_hostname(&mSsl, host.c_str()) != 0) {
            return false;
        }
        mbedtls_ssl_set_bio(&mSsl, this, OnSend, OnReceive, nullptr);
        return true;
    }

    /** The system's own root certificates too, where it keeps them as files: an Archipelago server is anyone's, its
     *  certificate from any authority, and the program may bring only the few that it needs itself. */
    void AddSystemRoots() {
#ifdef MBEDTLS_FS_IO
        for (const RootPath& root : GetRootPaths()) {
            const int result = root.isFolder ? mbedtls_x509_crt_parse_path(&mRoots, root.path)
                                             : mbedtls_x509_crt_parse_file(&mRoots, root.path);
            if (result >= 0) {  // (more than 0: some weren't certificates)
                return;
            }
        }
#endif
    }

    static int OnSend(void* context, const unsigned char* data, size_t size) {
        const int sent = pcc::Send(static_cast<MbedTls*>(context)->mSocket, data, size);
        return sent >= 0 ? sent : MBEDTLS_ERR_NET_SEND_FAILED;
    }

    static int OnReceive(void* context, unsigned char* data, size_t size) {
        MbedTls* self = static_cast<MbedTls*>(context);
        const int limit = self->mIsUp ? STEP_MS : HANDSHAKE_MS;
        bool isReady = false;
        for (int waited = 0; !isReady && waited < limit && !*self->mStop; waited += STEP_MS) {
            isReady = WaitReadable(self->mSocket, STEP_MS);
        }
        if (!isReady) {
            return MBEDTLS_ERR_SSL_WANT_READ;
        }
        const int received = pcc::Receive(self->mSocket, data, size);
        return received > 0 ? received : received == 0 ? MBEDTLS_ERR_NET_CONN_RESET : MBEDTLS_ERR_NET_RECV_FAILED;
    }

    const SocketOptions mOptions;
    Socket mSocket = NO_SOCKET;
    const std::atomic<bool>* mStop = nullptr;
    bool mIsUp = false;
    mbedtls_ssl_context mSsl;
    mbedtls_ssl_config mConfig;
    mbedtls_x509_crt mRoots;
    mbedtls_entropy_context mEntropy;
    mbedtls_ctr_drbg_context mRandom;
};

}  // namespace

std::unique_ptr<Tls> Tls::Create(const SocketOptions& options) { return std::make_unique<MbedTls>(options); }
bool Tls::IsSupported() { return true; }

}  // namespace archipelago
}  // namespace pcc

#else

namespace pcc {
namespace archipelago {

std::unique_ptr<Tls> Tls::Create(const SocketOptions&) { return nullptr; }
bool Tls::IsSupported() { return false; }

}  // namespace archipelago
}  // namespace pcc

#endif
