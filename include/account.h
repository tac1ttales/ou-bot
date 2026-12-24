// Is an account a registered bot? Showdown's public user page says so. The battle itself
// doesn't: the star next to both names there only means "player".
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>

// Reads the user page (https://pokemonshowdown.com/users/NAME.json). Empty when it doesn't tell.
std::optional<bool> botFromUserPage(const std::string& json);

// Asks Showdown's website about one account. Throws when it can't be reached.
std::optional<bool> askIfBot(const std::string& host, int port, const std::string& name);

// Asks in the background, so that a slow website never costs time in a battle.
class BotCheck {
public:
    using Ask = std::function<std::optional<bool>(const std::string& name)>;
    void start(const Ask& ask, const std::string& name);      // does nothing the second time
    std::optional<bool> answer(int milliseconds) const;       // waits at most this long; empty = unknown

private:
    struct Shared;
    std::shared_ptr<Shared> shared_;
};
