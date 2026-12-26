// What the format bans today, and what only other generations have. The bot knows every Pokemon and move, whether they are allowed or not;
// this says which of them can turn up. scripts/update_rules.js writes the list once a week.
#pragma once

#include <set>
#include <string>
#include <string_view>

struct FullSet;

class Legal {
public:
    // The folder data/meta/<format>. Without a list there, everything is allowed.
    explicit Legal(const std::string& metaFolder);

    // Ids, such as "kyogre"
    bool pokemon(std::string_view id) const { return !pokemon_.contains(id); }
    bool move(std::string_view id) const { return !moves_.contains(id); }
    bool item(std::string_view id) const { return !items_.contains(id); }
    bool ability(std::string_view id) const { return !abilities_.contains(id); }
    bool set(const FullSet& set) const;      // all of it

private:
    // "less<>" lets us look something up without making a new string.
    using Ids = std::set<std::string, std::less<>>;
    Ids pokemon_, moves_, items_, abilities_;
};
