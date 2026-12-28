// Signs in to a real Dogfield server and watches a document, over the client's own threads. scripts/test.sh starts the server.
#include <chrono>
#include <cstdio>
#include <functional>
#include <thread>
#include "net/http_client.hpp"
#include "net/net_manager.hpp"

using namespace gf;

static bool waitFor(NetManager& net, const char* what, const std::function<bool(const NetEvent&)>& isIt) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < end) {
        NetEvent event;
        while (net.pollEvent(event)) {
            if (!event.error.empty()) printf("  %s: %s\n", what, event.error.c_str());
            if (isIt(event)) {
                printf("ok %s\n", what);
                return true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    printf("FAILED %s\n", what);
    return false;
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    HttpClient::initGlobal();
    bool isGood = true;
    {
        AppConfig config;
        config.serverProfile = "dogfield";
        config.dogfieldUrl = argv[1];
        AccountStore accounts;
        NetManager net(config, accounts);
        net.init();
        net.signInAsync();
        isGood &= waitFor(net, "sign in", [](const NetEvent& e) { return e.type == NetEventType::SignInResult && e.ok; }) && net.isSignedIn();
        const uint32_t tag = net.readDocAsync("status/user_count");
        isGood &= waitFor(net, "read a document", [tag](const NetEvent& e) { return e.type == NetEventType::DocResult && e.tag == tag && e.ok; });
        net.loadMods();
        isGood &= waitFor(net, "list of mods", [](const NetEvent& e) { return e.type == NetEventType::ModList && e.ok && e.mods; });
        net.startWatch(0, "status/user_count");
        isGood &= waitFor(net, "watch", [](const NetEvent& e) { return e.type == NetEventType::WatchSnapshot && e.watchSlot == 0; });
        net.restartWatches();
        isGood &= waitFor(net, "watch again after a restart", [](const NetEvent& e) { return e.type == NetEventType::WatchSnapshot; });
        net.callFunctionAsync("no-such-function", nlohmann::json::object(), 77);
        isGood &= waitFor(net, "a refused call is reported", [](const NetEvent& e) { return e.type == NetEventType::FunctionResult && e.tag == 77 && !e.ok; });
        net.deleteAccountAsync();
        isGood &= waitFor(net, "delete the account", [](const NetEvent& e) { return e.type == NetEventType::DeleteAccountResult && e.ok; }) && !net.isSignedIn();
        net.shutdown();
    }
    HttpClient::cleanupGlobal();
    puts(isGood ? "THE NETWORK WORKS!" : "THE NETWORK FAILED");
    return isGood ? 0 : 1;
}
