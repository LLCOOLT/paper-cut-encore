// Our own socket's wss://, against a server with a certificate made here. Without Mbed TLS
// (PCC_MBEDTLS_DIR in src/archipelago/module.cmake) there is nothing to test.
#include "server.h"

#ifdef PCC_ARCHIPELAGO_MBEDTLS

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecp.h>
#include <mbedtls/entropy.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

#include <memory>

#include "pcc/archipelago.h"

using namespace pcc::archipelago;

namespace {

std::atomic<int> sStarts{0};

/** A key and its own certificate, for "localhost" or another name. */
struct Identity {
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context random;
    mbedtls_pk_context key;
    mbedtls_x509_crt certificate;
    std::string pem;

    explicit Identity(const std::string& name) {
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&random);
        mbedtls_pk_init(&key);
        mbedtls_x509_crt_init(&certificate);
        CHECK(mbedtls_ctr_drbg_seed(&random, mbedtls_entropy_func, &entropy, nullptr, 0) == 0);
        CHECK(mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) == 0);
        CHECK(mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), mbedtls_ctr_drbg_random, &random) == 0);
        mbedtls_x509write_cert writer;
        mbedtls_x509write_crt_init(&writer);
        unsigned char serial[] = {1};
        const std::string subject = "CN=" + name;
        mbedtls_x509write_crt_set_version(&writer, MBEDTLS_X509_CRT_VERSION_3);
        mbedtls_x509write_crt_set_md_alg(&writer, MBEDTLS_MD_SHA256);
        mbedtls_x509write_crt_set_subject_key(&writer, &key);
        mbedtls_x509write_crt_set_issuer_key(&writer, &key);
        CHECK(mbedtls_x509write_crt_set_serial_raw(&writer, serial, sizeof(serial)) == 0);
        CHECK(mbedtls_x509write_crt_set_subject_name(&writer, subject.c_str()) == 0);
        CHECK(mbedtls_x509write_crt_set_issuer_name(&writer, subject.c_str()) == 0);
        CHECK(mbedtls_x509write_crt_set_validity(&writer, "20200101000000", "20491231235959") == 0);
        CHECK(mbedtls_x509write_crt_set_basic_constraints(&writer, 1, -1) == 0);
        unsigned char buffer[4096];
        CHECK(mbedtls_x509write_crt_pem(&writer, buffer, sizeof(buffer), mbedtls_ctr_drbg_random, &random) == 0);
        pem = reinterpret_cast<const char*>(buffer);
        CHECK(mbedtls_x509_crt_parse(&certificate, buffer, pem.size() + 1) == 0);
        mbedtls_x509write_crt_free(&writer);
    }
    ~Identity() {
        mbedtls_x509_crt_free(&certificate);
        mbedtls_pk_free(&key);
        mbedtls_ctr_drbg_free(&random);
        mbedtls_entropy_free(&entropy);
    }
};

/** Runs `script` behind TLS; `isExpected`: whether the client takes the certificate. */
Server::Script Secure(Identity* identity, bool isExpected, Server::Script script) {
    return [=](Peer& peer) {
        const Peer plain = peer;
        mbedtls_ssl_context ssl;
        mbedtls_ssl_config config;
        mbedtls_ssl_init(&ssl);
        mbedtls_ssl_config_init(&config);
        CHECK(mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM,
                                          MBEDTLS_SSL_PRESET_DEFAULT) == 0);
        mbedtls_ssl_conf_max_tls_version(&config, MBEDTLS_SSL_VERSION_TLS1_2);
        mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &identity->random);
        CHECK(mbedtls_ssl_conf_own_cert(&config, &identity->certificate, &identity->key) == 0);
        CHECK(mbedtls_ssl_setup(&ssl, &config) == 0);
        mbedtls_ssl_set_bio(
            &ssl, const_cast<Peer*>(&plain),
            [](void* context, const unsigned char* data, size_t size) {
                const std::string text(reinterpret_cast<const char*>(data), size);
                return static_cast<Peer*>(context)->write(text) ? int(size) : MBEDTLS_ERR_NET_SEND_FAILED;
            },
            [](void* context, unsigned char* data, size_t size) {
                const int received = static_cast<Peer*>(context)->read(reinterpret_cast<char*>(data), size);
                return received > 0 ? received : MBEDTLS_ERR_NET_CONN_RESET;
            },
            nullptr);
        const bool isUp = mbedtls_ssl_handshake(&ssl) == 0;
        CHECK(!isExpected || isUp);
        if (isUp) {
            peer.write = [&ssl](const std::string& data) {
                for (size_t at = 0; at < data.size();) {
                    const int sent = mbedtls_ssl_write(&ssl, reinterpret_cast<const unsigned char*>(data.data()) + at,
                                                       data.size() - at);
                    if (sent <= 0) {
                        return false;
                    }
                    at += size_t(sent);
                }
                return true;
            };
            peer.read = [&ssl](char* data, size_t size) {
                return mbedtls_ssl_read(&ssl, reinterpret_cast<unsigned char*>(data), size);
            };
            script(peer);
        }
        peer = plain;
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&config);
    };
}

SocketOptions MakeOptions(const Identity& trusted) {
    SocketOptions options;
    options.isOwn = true;
    options.roots = trusted.pem;
    options.startTls = [] { sStarts++; };
    return options;
}

std::string MakeUrl(const Server& server) {
    const std::string address = server.GetAddress();
    return "wss://localhost" + address.substr(address.find(':'));
}

void TestTalk() {
    Identity identity("localhost");
    const std::string big(200000, 'x');
    Server server({Secure(&identity, true, [&](Peer& peer) {
        CHECK(peer.Accept(1, Peer::MakeFrame(1, "hello")));
        CHECK(peer.ReadText() == big);
        CHECK(peer.SendText(big));
        CHECK(peer.SendText(std::string(300, 'y'), 1));
        peer.Write(Peer::MakeFrame(1, big).substr(0, 1000));  // cut
    })});
    std::string error, got;
    const std::unique_ptr<WebSocket> socket = WebSocket::Create(MakeOptions(identity));
    CHECK(WebSocket::IsSecureSupported(MakeOptions(identity)));
    CHECK(socket->Connect(MakeUrl(server), &error));
    CHECK(sStarts == 1);
    CHECK(socket->Receive(&got) && got == "hello");
    CHECK(socket->Send(big));
    CHECK(socket->Receive(&got) && got == big);
    CHECK(socket->Receive(&got) && got == std::string(300, 'y'));
    CHECK(!socket->Receive(&got));
}

/** A certificate nobody vouches for, and one for another name. */
void TestStrangers() {
    Identity identity("localhost"), stranger("localhost"), other("example.org");
    for (Identity* shown : {&stranger, &other}) {
        Server server({Secure(shown, false, [](Peer&) { CHECK(false); })});
        std::string error;
        const Identity& trusted = shown == &other ? other : identity;
        CHECK(!WebSocket::Create(MakeOptions(trusted))->Connect(MakeUrl(server), &error));
        CHECK(error == "the server's certificate wasn't recognised (is the clock right?)");
    }
}

/** A plain server that waits for a request that never comes: stopped at once. */
void TestSilent() {
    Identity identity("localhost");
    Server server({[](Peer& peer) { peer.ReadRequest(); }});
    const std::unique_ptr<WebSocket> socket = WebSocket::Create(MakeOptions(identity));
    std::thread stopper([&] {
        Sleep(300);
        socket->Interrupt();
    });
    std::string error;
    const auto begun = std::chrono::steady_clock::now();
    CHECK(!socket->Connect(MakeUrl(server), &error));
    CHECK(std::chrono::steady_clock::now() - begun < std::chrono::seconds(5));
    stopper.join();
}

/** The client, typed without wss://: the plain try fails and the secure one gets the slot in. */
void TestClient() {
    Identity identity("localhost");
    Server server({[](Peer& peer) { peer.ReadRequest(); }, Secure(&identity, true, [](Peer& peer) {
                       CHECK(peer.Accept());
                       CHECK(peer.SendText(R"([{"cmd":"Connected","slot":1}])"));
                       peer.WaitEnd();
                   })});
    Settings settings;
    settings.server = MakeUrl(server).substr(6);
    settings.socket = MakeOptions(identity);
    Client client{Callbacks()};
    client.Start(settings);
    for (int i = 0; i < 2000 && client.GetStatus() == STATUS_CONNECTING; i++) {
        client.Poll();
        Sleep(5);
    }
    CHECK(client.GetStatus() == STATUS_CONNECTED);
}

}  // namespace

int main() {
    CHECK(pcc::StartSockets());
    TestTalk();
    TestStrangers();
    TestSilent();
    TestClient();
    return Finish();
}

#else

int main() {
    printf("built without Mbed TLS\n");
    return Finish();
}

#endif
