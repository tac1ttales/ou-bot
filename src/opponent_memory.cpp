#include "opponent_memory.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>

// ---------------------------------------------------------------- how teams change
//
// We compared 894 tournament teams with each other. How often a Pokemon had the same item,
// Tera type and moves in two teams depends on how many of the six Pokemon they share:
//
//     shared   item   Tera   moves
//        6      91%    80%    89%
//        5      67%    51%    74%
//        4      57%    45%    66%
//
// But the usual guess is also right sometimes (item 44%, Tera 34%, moves 61%). So a set is
// carried over only as often as it takes to get those numbers: (91 - 44) / (100 - 44) = 84%.

static BattleView::Recall::Keep keepFor(int shared, bool samePlayer) {
    // People change their own teams less. We have too few such pairs to measure it, so these
    // numbers are a guess.
    if (samePlayer) return shared >= 6 ? BattleView::Recall::Keep{0.95, 0.90, 0.92} : shared == 5 ? BattleView::Recall::Keep{0.65, 0.55, 0.60}
                         : shared == 4 ? BattleView::Recall::Keep{0.40, 0.35, 0.35} : BattleView::Recall::Keep{0.20, 0.20, 0.20};
    return shared >= 6 ? BattleView::Recall::Keep{0.84, 0.70, 0.72} : shared == 5 ? BattleView::Recall::Keep{0.41, 0.26, 0.33} : BattleView::Recall::Keep{0.23, 0.17, 0.13};
}
constexpr int kSimilar = 4;            // fewer shared Pokemon than this say too little about a stranger
constexpr double kRocksMove = 0.4;     // when the Stealth Rock user was replaced, a teammate took over in 12 of 30 pairs

// ---------------------------------------------------------------- loading

std::string OpponentMemory::baseOf(const std::string& species) const {
    const int index = dex_.speciesIndex(species);
    return index >= 0 ? dex_.species(index).base : species;
}

int OpponentMemory::load(const std::string& folder) {
    int count = 0;
    struct Saved { std::string date, opponent, log; int side; };
    std::vector<Saved> saved;
    std::error_code ignored;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder, ignored)) {
        if (entry.path().filename() != "games.jsonl") continue;
        std::ifstream in(entry.path());
        for (std::string line; std::getline(in, line);) {
            Json j;
            // The last line can be cut off if the computer stopped while saving.
            try { j = Json::parse(line); } catch (const std::exception&) { continue; }
            if (j["format"].asString() != dex_.rules().format) continue;
            Game game;
            game.date = j["date"].asString();
            game.ourTeam = j["team"].asString();
            std::vector<std::string> tricks;       // items that our team can give away: "Gholdengo||choicescarf|goodasgold|trick,..."
            for (const std::string& ours : splitString(game.ourTeam, ']'))
                if (const auto part = splitString(ours, '|'); part.size() > 4 && (part[4].find("trick,") != std::string::npos || part[4].ends_with("trick") || part[4].find("switcheroo") != std::string::npos)) tricks.push_back(toId(part[2]));
            for (const Json& mon : j["opponent_seen"].items()) {
                Evidence e;
                e.species = mon["species"].asString();
                for (const Json& move : mon["moves"].items()) e.moves.push_back(move.asString());
                e.item = mon["item"].asString();
                // Older records have the item that it held last. That can be ours, after a Trick.
                if (!mon["first_item"].asBool() && std::find(tricks.begin(), tricks.end(), e.item) != tricks.end()) e.item.clear();
                e.ability = mon["ability"].asString();
                if (!mon["tera"].asString().empty()) e.tera = typeFromName(mon["tera"].asString());
                game.team.push_back(e);
            }
            std::stringstream log;     // the log lies next to it and shows how they played
            log << std::ifstream(entry.path().parent_path() / (j["battle"].asString() + ".log")).rdbuf();
            game.play = readPlay(log.str(), j["side"].asString() == "p1" ? 1 : 0);
            for (size_t i = 0; i < SkillEstimate::kModels; i++) game.skill[i] = j["opponent_skill"]["evidence"][i].asNumber();
            for (size_t k = 0; k < kKinds; k++) {
                game.habits.did[k] = j["opponent_skill"]["did"][k].asNumber();
                game.habits.expected[k] = j["opponent_skill"]["expected"][k].asNumber();
            }
            game.choices = j["opponent_skill"]["choices"].asInt();
            if (const Json& first = j["decisions"][0]; first["turn"].asInt() == 0)
                for (const Json& idea : first["ideas"].items())
                    if (idea[0].asString() == first["chosen"].asString()) game.remember(idea[0].asString(), idea[2].asNumber(), j["result"].asNumber());
            // From another version of the bot, the numbers may mean something else.
            const Json& traits = j["opponent_traits"];
            if (traits["more"].size() == game.traits.more.size()) {
                for (size_t i = 0; i < game.traits.more.size(); i++) game.traits.more[i] = static_cast<float>(traits["more"][i].asNumber());
                game.traits.choices = traits["choices"].asNumber();
                for (size_t k = 0; k < game.traits.care.size(); k++) game.traits.care[k] = traits["care"][k].asNumber();
            }
            if (regulars_ && !game.play.actions.empty()) saved.push_back({game.date, j["opponent"].asString(), log.str(), j["side"].asString() == "p1" ? 1 : 0});
            add(j["opponent"].asString(), std::move(game));
            count++;
        }
    }
    std::stable_sort(saved.begin(), saved.end(), [](const Saved& a, const Saved& b) { return a.date < b.date; });
    for (Saved& s : saved) regulars_->add(s.opponent, s.side, std::move(s.log));
    for (auto& [name, games] : players_)
        std::stable_sort(games.begin(), games.end(), [](const Game& a, const Game& b) { return a.date < b.date; });
    return count;
}

int OpponentMemory::loadPublished(const std::string& folder) {
    auto addTeams = [&](const Json& teams) {
        for (const Json& j : teams.items()) {
            Team team{j["date"].asString(), j["player"].asString(), {}};
            for (const Json& mon : j["pokemon"].items()) {
                // Teams read from replays have guesses in them, listed under "guessed".
                std::set<std::string> guessed;
                for (const Json& g : mon["guessed"].items()) guessed.insert(g.asString());
                Evidence e;
                e.species = mon["species"].asString();
                for (const Json& slot : mon["moves"].items())
                    if (slot.size() == 1 && !guessed.count(slot[0].asString())) e.moves.push_back(slot[0].asString());
                if (!guessed.count("item") && mon["items"].size() == 1) e.item = mon["items"][0].asString();
                if (!guessed.count("ability") && mon["abilities"].size() == 1) e.ability = mon["abilities"][0].asString();
                if (!guessed.count("tera") && mon["tera"].size() == 1) e.tera = typeFromName(mon["tera"][0].asString());
                team.team.push_back(e);
            }
            published_.push_back(std::move(team));
        }
    };
    if (std::filesystem::exists(folder + "/teams.json")) addTeams(Json::parseFile(folder + "/teams.json"));
    for (const char* file : {"/tournament.json", "/recent.json"})
        if (std::filesystem::exists(folder + file)) addTeams(Json::parseFile(folder + file)["teams"]);
    return static_cast<int>(published_.size());
}

void OpponentMemory::add(const std::string& opponent, Game game, int side, const std::string& log) {
    if (regulars_ && !log.empty()) regulars_->add(opponent, side, log);
    std::lock_guard<std::mutex> lock(mutex_);
    players_[toId(opponent)].push_back(std::move(game));
}

std::vector<OpponentMemory::Game> OpponentMemory::games(const std::string& opponent) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = players_.find(toId(opponent));
    return it == players_.end() ? std::vector<Game>() : it->second;
}

void OpponentMemory::Game::remember(const std::string& choice, double winChance, double won) {
    const std::string start = "lead with ";
    if (choice.rfind(start, 0) != 0) return;
    ourLead = toId(choice.substr(start.size()));
    foreseen = winChance;
    result = won;
}

// ---------------------------------------------------------------- remembering

// How much better or worse than promised each of our leads did in these games. One game says almost
// nothing, because luck decides so much, so the average is pulled toward 0 as if there were kCalm more
// games that went as promised. Three wins and eight losses where the search promised 60% make -12%.
std::map<std::string, double> OpponentMemory::leadResults(const std::vector<const Game*>& same) const {
    constexpr double kCalm = 20;
    // The search is a bit too modest or too proud everywhere. That is no reason to prefer a lead.
    double usual = 0;
    int known = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [name, games] : players_)
            for (const Game& game : games) if (game.foreseen >= 0) { usual += game.result - game.foreseen; known++; }
    }
    usual /= known + kCalm;
    std::map<std::string, double> sum;
    std::map<std::string, int> count;
    for (const Game* game : same) {
        if (game->foreseen < 0) continue;
        sum[baseOf(game->ourLead)] += game->result - game->foreseen - usual;
        count[baseOf(game->ourLead)]++;
    }
    for (auto& [lead, total] : sum) total /= count[lead] + kCalm;
    return sum;
}

BattleView::Recall OpponentMemory::recall(const std::string& opponent, const std::vector<std::string>& species, const std::vector<std::string>& ours) const {
    using Set = BattleView::Recall::Set;
    BattleView::Recall out;
    std::set<std::string> brought;
    for (const std::string& s : species) brought.insert(baseOf(s));
    if (brought.empty()) return out;
    if (regulars_) out.personal = regulars_->of(opponent);

    auto sharedWith = [&](const std::vector<Evidence>& team) {
        int n = 0;
        for (const Evidence& e : team) n += static_cast<int>(brought.count(baseOf(e.species)));
        return n;
    };
    auto useful = [&](const Evidence& e) { return brought.count(baseOf(e.species)) && !(e.moves.empty() && e.item.empty() && e.tera == Type::None); };
    // When the Pokemon that set Stealth Rock was replaced and no other known set has it,
    // somebody else on the team may have taken over.
    auto checkRocks = [&](const std::vector<Evidence>& team) {
        bool gone = false;
        for (const Evidence& e : team) {
            if (std::find(e.moves.begin(), e.moves.end(), "stealthrock") == e.moves.end()) continue;
            if (brought.count(baseOf(e.species))) return;
            gone = true;
        }
        if (gone) out.rocksMoved = kRocksMove;
    };

    std::set<std::string> ourTeam;
    for (const std::string& s : ours) ourTeam.insert(baseOf(s));
    auto sameTeam = [&](const Game& game) {
        if (ourTeam.empty()) return true;
        int n = 0;
        for (const std::string& mon : splitString(game.ourTeam, ']')) {
            const auto part = splitString(mon, '|');
            n += static_cast<int>(ourTeam.count(baseOf(toId(part.size() > 1 && !part[1].empty() ? part[1] : part[0]))));
        }
        return n >= 5;
    };
    std::vector<const Game*> same;     // the same teams on both sides, or almost

    // This player's own games, newest first: when two disagree, the newer one is right.
    const std::vector<Game> played = games(opponent);
    out.games = static_cast<int>(played.size());
    for (auto game = played.rbegin(); game != played.rend(); ++game) {
        if (game - played.rbegin() < 5) {      // how somebody played long ago says little
            for (size_t i = 0; i < out.skill.size(); i++) out.skill[i] += game->skill[i];
            out.choices += game->choices;
            for (size_t k = 0; k < kKinds; k++) {
                out.habits.did[k] += game->habits.did[k];
                out.habits.expected[k] += game->habits.expected[k];
            }
        }
        for (size_t i = 0; i < out.traits.more.size(); i++) out.traits.more[i] += game->traits.more[i];
        out.traits.choices += game->traits.choices;
        for (size_t k = 0; k < out.traits.care.size(); k++) out.traits.care[k] += game->traits.care[k];
        const int shared = sharedWith(game->team);
        if (shared > out.shared) {
            out.shared = shared;
            out.source = "this player";
        }
        if (game == played.rbegin() && shared >= kSimilar) checkRocks(game->team);
        // Many people choose their lead after seeing our team, so a game with another team of ours says less.
        if (shared >= 5 && !game->play.lead.empty()) out.leads[baseOf(game->play.lead)] += sameTeam(*game) ? 1 : lessons.otherTeam;
        if (shared >= 5 && sameTeam(*game)) same.push_back(&*game);
        for (const SeenAction& a : game->play.actions) {
            out.actions[{baseOf(a.ours), baseOf(a.theirs)}][a.action]++;
            out.turns++;
            out.switches += a.action == "switch";
        }
        for (const Evidence& e : game->team) {
            if (!useful(e)) continue;
            std::vector<Set>& known = out.sets[baseOf(e.species)];
            if (known.empty()) {
                known.push_back({e, keepFor(shared, true)});
                continue;
            }
            // Fill the gaps from older games, as long as it can still be one set.
            Evidence& seen = known[0].seen;
            std::vector<std::string> moves = seen.moves;
            for (const std::string& m : e.moves) if (std::find(moves.begin(), moves.end(), m) == moves.end()) moves.push_back(m);
            if (moves.size() > 4) continue;
            seen.moves = moves;
            if (seen.item.empty()) seen.item = e.item;
            if (seen.ability.empty()) seen.ability = e.ability;
            if (seen.tera == Type::None) seen.tera = e.tera;
        }
    }
    double leadGames = 1;              // the extra 1 leaves room for something new
    for (const auto& [lead, times] : out.leads) leadGames += times;
    for (auto& [lead, times] : out.leads) times /= leadGames;

    if (lessons.leadResults && !ours.empty()) out.leadResults = leadResults(same);

    // The same or a similar team from somebody else. Only the most similar teams count.
    std::vector<const Team*> similar;
    std::vector<Team> others;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [name, list] : players_)
            if (name != toId(opponent)) for (const Game& g : list) if (sharedWith(g.team) >= kSimilar) others.push_back({g.date, name, g.team});
    }
    int best = kSimilar;
    for (const auto* list : {&published_, static_cast<const std::vector<Team>*>(&others)})
        for (const Team& team : *list) {
            const int shared = sharedWith(team.team);
            if (shared < best) continue;
            if (shared > best) similar.clear();
            best = shared;
            similar.push_back(&team);
        }
    if (similar.empty() || best <= out.shared) return out;
    if (played.empty()) {
        std::vector<Evidence> all;
        for (const Team* team : similar) all.insert(all.end(), team->team.begin(), team->team.end());
        checkRocks(all);
    }
    out.shared = best;
    out.source = similar.back()->from.empty() ? "a published team" : "a team that " + similar.back()->from + " played";
    std::map<std::string, std::vector<Set>> theirs;
    for (const Team* team : similar)
        for (const Evidence& e : team->team) if (useful(e)) theirs[baseOf(e.species)].push_back({e, keepFor(best, false)});
    for (auto& [name, sets] : theirs) if (!out.sets.count(name)) out.sets[name] = std::move(sets);
    return out;
}
