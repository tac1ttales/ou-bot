#include "account.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "connection.h"
#include "dex.h"
#include "json.h"

std::optional<bool> botFromUserPage(const std::string& json) {
    constexpr int kBotGroup = 10;                // Showdown's number for "Bot"; most people have 1
    const Json page = Json::parse(json);
    const int group = page["group"].asInt();
    if (page["userid"].asString().empty() || group == 0) return {};      // no such account, or not registered
    return group == kBotGroup;
}

std::optional<bool> askIfBot(const std::string& host, int port, const std::string& name) {
    return botFromUserPage(httpsGet(host, port, "/users/" + toId(name) + ".json"));
}

struct BotCheck::Shared {
    std::mutex mutex;
    std::condition_variable changed;
    bool done = false;
    std::optional<bool> isBot;
};

void BotCheck::start(const Ask& ask, const std::string& name) {
    if (shared_ || !ask) return;
    shared_ = std::make_shared<Shared>();
    // Not joined: when the website hangs, the battle and the program go on without it.
    std::thread([shared = shared_, ask, name] {
        std::optional<bool> isBot;
        try {
            isBot = ask(name);
        } catch (const std::exception&) {        // not knowing is fine
        }
        const std::lock_guard<std::mutex> lock(shared->mutex);
        shared->isBot = isBot;
        shared->done = true;
        shared->changed.notify_all();
    }).detach();
}

std::optional<bool> BotCheck::answer(int milliseconds) const {
    if (!shared_) return {};
    std::unique_lock<std::mutex> lock(shared_->mutex);
    shared_->changed.wait_for(lock, std::chrono::milliseconds(milliseconds), [&] { return shared_->done; });
    return shared_->isBot;
}
