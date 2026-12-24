// Signing in to the public Showdown server. Only the ladder command with --public uses this.
#pragma once
#include <string>

// Asks for the password in the terminal without showing it. The environment variable
// SHOWDOWN_PASSWORD is used instead when it is set. It is never written to a file or a log.
std::string askPassword(const std::string& account);

// Trades name, password and the server's challenge for an "assertion": a signed note that
// proves to the game server who we are, without the game server ever seeing the password.
std::string getAssertion(const std::string& host, int port, const std::string& name, const std::string& password, const std::string& challenge);
