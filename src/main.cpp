// Command line entry point. Run without arguments for help.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <thread>

#include "client.h"
#include "game_data.h"
#include "human_model.h"
#include "judge.h"
#include "learn.h"
#include "lessons.h"
#include "login.h"
#include "luck.h"
#include "manager.h"
#include "move_network.h"
#include "network.h"
#include "masters.h"
#include "mastery.h"
#include "mistakes.h"
#include "own_teams.h"
#include "settings.h"
#include "synergy.h"
#include "team_pool.h"
#include "teams.h"
#include "trainer.h"
#include "version.h"

static const char* const kHelp = R"(usage: oubot <command> [options]

commands
  run         do everything by itself: play the ladder, accept challenges, study, test what it learned
              and report; see docs/run.md
  report      what "run" did and how the games went
  undo        take back the latest change that "run" made
  arena       play two bots against each other on a local server
  accept      log in and accept challenges, so you can play the bot in a browser; to let
              anyone on Showdown challenge it see docs/ladder.md
  challenge   log in and challenge --user; for a public bot see docs/ladder.md
  train       play nonstop to improve how the bot judges positions; see docs/training.md
  master      practice a lot with single teams, to play them better; see docs/mastery.md
  masters     choose the master teams and keep them up to date; see docs/masters.md
  grow        improve the bot's own pool of teams, for as long as you let it; see docs/meta-teams.md
  ladder      search for rated games; see docs/ladder.md
  version     print which version this is
  speed       measure how many positions this computer looks at per second
  learn       learn from replays of battles between people; see docs/human-replays.md
  mistakes    measure which mistakes people make at each rating, from the same replays
  teams       print random packed teams (used to test team legality)

options (defaults in brackets)
  --bot KIND        search, maxdamage or random [search]
  --vs KIND         arena opponent [maxdamage]
  --games N         battles to play [10]
  --ms N            thinking time per decision [arena: 500, accept and challenge: 3000,
                    ladder: 8000 for one game at a time, at least 3000 for each of several]
  --threads N       search threads per bot [arena: 2, otherwise half of what the computer has]
  --explore N       how much the search tries choices that look worse so far, x100 [30]
  --scale N         evaluation scale, see search.h [90]
  --tera N          points for keeping Terastallization in reserve [45]
  --vary N          pick at random among choices searched at least N% as much as the best
                    one and nearly as good, to be harder to read; 100 = never [100]
  --careless N      expect the opponent to choose as carelessly as they did so far, in up
                    to N% of the search; 0 = always expect their best choice, but still note how they play [0]
  --people no       leave out what people usually do from that expectation [yes]
  --reply N         in N% of the search, expect the opponent to do now what people do, learned from
                    replays, and what this player did before; takes the place of --careless; see
                    docs/predicting-opponents.md [0 = off]
  --reply-trial N   for ladder and the public ways to play: use that prediction in a random N% of the
                    games and not in the others, to find out whether it wins more; games.jsonl says
                    which games used it, and scripts/reply_trial.js counts them [0 = off]
  --regulars no     with --reply or --reply-trial: don't study the players we have played ten times or more [yes]
  --bold N          expect bold predictions as often as they made them so far; N scales that
                    share in percent, 0 = off [0]
  --clues N         let their choices change our guesses at their sets, with strength N/100;
                    0 = off [0]
  --habits yes      expect the opponent to do what they did in earlier games when the same two
                    Pokemon met; see docs/memory.md [no]
  --hide N          keep our surprises: also search N other sets that our team could have, so that
                    the opponent can't plan for what they haven't seen; 0 = off, at most 7 [0]
  --frameworks no   guess each set without looking at the rest of their team (Sticky Web, rain, stall,
                    ...); see docs/frameworks.md [yes]
  --surprises yes|no  look for reasons when a move does something unexpected, and stop repeating what doesn't work [yes]
  --damage yes|no   guess the opponent's sets from the damage they deal and take [yes]
  --scout N         look for moves that show the opponent's sets: search N possible teams of
                    theirs together instead of one by one; 0 = off, at most 8 [8]
  --scout-trees N   how many of those searches to make, one after the other [1]
  --truth N         with --hide: percent of the search that is played with our real sets [50]
  --vs-temperature N   arena: make the opponent careless itself, see skill.h [0]
  --vs-person N     arena: make the opponent choose like a person of this rating [0 = off]
  --vs-predicts N   arena: make the opponent predict our choice in N% of its choices [0]
  --pace yes        stop early on obvious turns and think longer on close ones [no]
  --endgame yes     near the end, look deeper at fewer guesses of the hidden sets [no]
  --guess WAY       how to guess hidden sets: ladder (statistics) or written [ladder]
  --weights WHAT    how the bot judges positions: "learned", "hand" (picked by hand) or a
                    file. "learned" is your own result of oubot train if there is one, and
                    otherwise what came with the code [learned]
  --late no         judge endgames with the same weights as the rest of the battle [yes, when
                    --weights is "learned" and the format has late weights]
  --playout N       with at most N Pokemon left in total, also play positions on quickly to judge
                    them; 0 = off [0]
  --plan no         forget the long-term plan (see docs/game-plan.md) even when the weights use it [yes]
  --sacrifices yes  also calculate what badly hurt Pokemon can still do, what giving one up gains
                    and when to set up, see docs/game-plan.md [no]
  --safe yes        between equally good choices, take the one that is much better when the dice go wrong,
                    such as a miss or a critical hit; see docs/luck.md [no]
  --circles yes     let the battle go in circles, even when we are ahead and Showdown would call a tie [no]
  --plan-fields no  plan only for the weather and terrain that is there now [yes]
  --styles no       forget what strong team styles are worth (see docs/team-styles.md) [yes]
  --guide N         try what people would do first, learned from replays, with strength N/100;
                    see docs/human-replays.md [30, 0 = off]
  --moves WHAT      which guide --guide follows: "human" (what strong players do), "on" (a small
                    neural network that learned from the bot's own long searches) or the file of
                    another one; see docs/network.md [human]
  --network WHAT    judge positions with a small neural network instead of the weights: "on"
                    (the one that came with the code), a file, or "off"; see docs/network.md [off]
  --vs-ms, --vs-network, --vs-moves, --vs-guide, --vs-explore, --vs-scale, --vs-tera, --vs-careless, --vs-reply, --vs-bold, --vs-clues, --vs-habits, --vs-vary, --vs-pace,
  --vs-endgame, --vs-worlds, --vs-hide, --vs-scout, --vs-damage, --vs-surprises, --vs-frameworks, --vs-guess, --vs-weights, --vs-plan, --vs-sacrifices, --vs-plan-fields, --vs-styles, --vs-safe, --vs-circles, --vs-late, --vs-playout
                    the same settings for the arena opponent
  --mastery DIR     for teams that the bot practiced: the folder with what it learned, or "off"
                    [the master teams bring theirs, otherwise off]
  --style-practice no   forget what it learned about playing whole playstyles, such as stall; see docs/stall.md [yes]
  --lessons FILE    study every lost battle, keep the lessons in this file, and use those about
                    practiced teams the next time it starts; "off" = don't. See docs/lessons.md [off]
  --vs-mastery, --vs-lessons   the same for the arena opponent [as ours]
  --worlds N        sampled opponent teams per thread [4]
  --parallel N      arena battles at the same time [1]
  --team WHAT       our team: "build" (the bot makes new ones), "masters" (the master teams, with
                    what it learned about them), a team file, a folder of team files, or
                    "random" sets [the masters, or the bot's pool in teams/pool, or build]
  --vs-team WHAT    the same for the arena opponent [random]
  --pool DIR        grow: where the bot's own teams are kept [teams/pool/<format>]
  --size N          grow: teams in the pool [8]
  --changes N       grow: changed or new teams to try per round [16]
  --versions yes    grow: only look for other sets for the teams we have [no: every fourth round]
  --invent yes      grow: only look for original teams [no: every fourth round]
  --playstyle NAME  grow: only look for teams of one playstyle: sun, rain, sand, snow, trickroom,
                    hyperoffense, bulkyoffense, balance or stall
  --theme NAME      grow: only look for teams with one theme, such as regenerator, hazardstack, boots,
                    paralysis or grassyterrain; see docs/meta-teams.md for all of them. Together
                    with --invent yes, the team must also be original
  --fix FILE, --slot NAME, --save DIR   grow: look for other sets and other Pokemon for one place of a
                    team, and save the best three in DIR. Changes nothing else
  --against DIR     with --strongest or --fix: teams that also play against us, such as teams/stall
  --against-share N how much of the opponents they are, in percent [30]
  --without NAME    with --strongest: only teams without this Pokemon
  --strongest yes   grow: look for the strongest teams against the ladder's opponents, and save the best in
                    --save DIR [teams/strongest/<format>]. Also starts from the teams in --from DIR [the masters].
                    --generations N [8] and --exam-steps N [1024] make it more thorough
  --style NAME      what to build: best (strong teams, plus a wacky one only when it clearly
                    beats them all), strong, wacky or mix (half of each) [best]
  --build-count N   how many teams to build; each battle uses one of them [6]
  --name NAME       account name on the local server [playboiconnie]
  --user NAME       who to play; "accept" takes anyone when left out
  --host, --port    server address [localhost, 8000]
  --format NAME     gen9ou or gen9championsou [gen9ou]
  --data DIR        game data [data/gen9 or data/champions, to match the format]
  --logs DIR        save every battle there: its log, a line in battles.csv and
                    the bot's decisions in games.jsonl
                    [ladder: logs/ladder, accept and challenge: logs/games, arena: off]
  --memory DIR      remember opponents from the games saved in this folder and the folders
                    inside it, or "off" [logs, arena: off]
  --lead-teams no   expect the same lead whichever team we bring [yes]
  --lead-results no  don't avoid a lead that keeps doing worse against a team than expected [yes]
  --counter yes     arena: pick our team with --memory, as accept and challenge do [no]
  --known-teams on  recognize published teams at team preview [on, arena: off]
  --seed N          seed for teams and sampling [1; teams it builds differ every time]

learn and mistakes options
  --replays DIR     where scripts/update_replays.js saved them [build/replays/FORMAT]
  --out DIR         where to save what it learned [training/FORMAT/human]
  --weights WHAT    where to start judging positions from ["learned", see above]
  --rounds N        learn: how often to go through all the choices [6]
  --suggest no      learn: don't leave the new weights for "train" to test [yes]
  --choices N       mistakes: how many choices to look at [20000]
  --details FILE    mistakes: also save the value of every option of every choice there

train options
  --cores N         processor threads to use [five eighths of what the computer has]
  --rival NAME      also keep playing this bot, which must accept challenges
  --weights FILE    where to start, the first time only ["learned", see above]
  --rounds N        stop after this many rounds, 0 = play until Ctrl+C [0]
  --practice N      practice games per round, inside our own simulator [4000]
  --exam N          most games in one exam [1000]
  --ms N            thinking time per decision in battles on the server [300]
  --logs DIR        save the battles against the rival there [logs/training]

master options
  --team WHAT       a team file, or a folder of them [teams/mastered]
  --save DIR        where to keep what it learns [data/mastery/<format>]
  --together stall  the folder holds teams of this playstyle: learn one thing for all of them, and
                    save it in the folder "styles" there [no]
  --practice N      practice games per round [4000]
  --rounds N        later rounds already use what the earlier ones taught [2]
  --steps N         search steps per choice [2048]
  --hidden no       practice with open teams, which is faster but less like real battles [yes]
  --study N         turning points to study in each lost game, 0 = none [3]
  --cores N         as for train

masters options
  --from DIR        teams that may try to become a master [the bot's pool in teams/pool]
  --logs DIR        real games, to see which masters keep losing [logs]
  --rivals DIR      strong teams for every other exam battle [data/masters/<format>/rivals]
  --places N        how many master teams there are [6]
  --retest yes      test the masters again, also when people still bring the same teams [no]
  --practice N      practice games per round, there are two rounds [3000]
  --exam N          games per exam, against teams that are not in the practice [1000]
  --cores N         as for train

ladder options
  --games N         rated games to play, 0 = until Ctrl+C [1]
  --parallel N      games at the same time, at most 5 [1; accept: 3]
  --challenges yes  also accept unrated games from anyone who challenges the bot. --games
                    doesn't count them [yes in public, no locally]
  --challengers N   how many of those at the same time, on top of --parallel; both together at
                    most 5. The bot thinks at most 3 seconds per choice in them [1]
  --pause N         seconds between two searches [20 in public, 0 locally]
  --click-delay N   on N% of its choices, wait a random 1 to 8 seconds before sending the choice, less
                    or not at all when the battle clock gets low; 0 = never. Also for challenge and
                    accept in public [50 in public, 0 locally]
  --long-pause N    on N% of its choices, pause for 10 to 30 seconds, but only when at least 100
                    seconds stay on the battle clock; 0 = never [3 in public, 0 locally]
                    To change these two while it plays, type "click-delay 20" or "long-pause 0" in
                    its window and press Enter
  --watch N         also watch up to N battles of others at the same time, at most 20, and save them for
                    "learn"; see docs/human-replays.md [0 = off]
  --watch-rating N  only when both players are rated at least this [1700]
  --watch-dir DIR   where to save them [build/replays/<format>]
  --status N        seconds without news before it says that it is still running [300]
  --refresh no      in public: don't bring the metagame data up to date when it is a week old [yes]
  --public yes      play on the public server instead of a local one [no]. Also works for
                    challenge and accept, which then use the ladder's defaults and options.
                    accept takes challenges from anyone until Ctrl+C, unless --games says otherwise

run options
  --study-hours N   hours per day for studying, in two blocks [6]
  --cores N         processor threads for studying [five eighths of what the computer has]
  --exam-games N    most games in one exam [600]
  --exam-port N     where the test server listens [8123]
  --jobs LIST       only these: refresh,own,fix,masters,learn,grow,strongest,train [all]
  all options of ladder, for the rated games
)";

struct Options {
    std::map<std::string, std::string> values;
    std::string get(const std::string& key, const std::string& fallback) const {
        auto it = values.find(key);
        return it == values.end() ? fallback : it->second;
    }
    int number(const std::string& key, int fallback) const {
        auto it = values.find(key);
        return it == values.end() ? fallback : std::stoi(it->second);
    }
};

// How to spend the thinking time. In the arena, the opponent has the same settings unless told otherwise.
static PaceOptions paceFrom(const Options& o, const std::string& prefix = "") {
    auto on = [&](const std::string& key) { return o.get(prefix + key, o.get(key, "no")) == "yes"; };
    return {on("pace"), on("endgame"), nullptr};
}

// --mastery and --lessons, or --vs-mastery and --vs-lessons: what the bot learned about single teams.
// Where "oubot masters" keeps the master teams.
static std::string mastersFolder(const Options& o) { return "data/masters/" + o.get("format", "gen9ou"); }

// Where our teams come from: --team, or the master teams when there are any, or the bot's own pool, or fresh ones.
static std::string ourTeams(const Options& o) {
    const std::string pool = "teams/pool/" + o.get("format", "gen9ou");
    if (o.values.count("team")) return o.get("team", "");
    if (o.values.count("style") || o.values.count("build-count")) return "build";
    // A ban can take several masters at once. With only one or two left, everybody would soon know them.
    const std::string masters = mastersFolder(o) + "/teams";
    const auto count = [](const std::string& folder) {
        if (!std::filesystem::is_directory(folder)) return std::ptrdiff_t{0};
        return std::count_if(std::filesystem::directory_iterator(folder), {}, [](const auto& entry) { return entry.path().extension() == ".txt"; });
    };
    if (count(masters) >= 3) return "masters";
    return loadPool(pool).empty() ? "build" : pool;
}

static std::string twin(const Options& o, const std::string& key, const std::string& prefix) { return o.get(prefix + key, o.get(key, "off")); }
static std::shared_ptr<const std::vector<Mastery>> masteriesFrom(const Options& o, const SearchOptions& search, const std::string& prefix = "") {
    std::string folder = twin(o, "mastery", prefix);
    const std::string notebook = twin(o, "lessons", prefix);
    // The master teams always come with what the bot learned about them, unless told otherwise.
    if ((prefix.empty() ? ourTeams(o) : o.get(prefix + "team", "")) == "masters" && !o.values.count(prefix + "mastery")) folder = mastersFolder(o) + "/practice";
    auto all = std::make_shared<std::vector<Mastery>>();
    if (folder != "off") *all = loadMasteries(folder);
    // What it learned about whole playstyles helps with every team of that style that has no practice of its own.
    if (o.get(prefix + "style-practice", o.get("style-practice", "yes")) == "yes")
        for (Mastery& m : loadMasteries("data/mastery/" + o.get("format", "gen9ou") + "/styles")) all->push_back(std::move(m));
    if (all->empty()) return nullptr;
    if (notebook != "off") {
        const std::vector<LossLesson> lessons = loadLessons(notebook);
        for (Mastery& m : *all) correct(m, lessons, search.weights, search.evalScale);
    }
    return all;
}
static std::vector<std::shared_ptr<Influence>> influencesFrom(const Options& o, const Simulator& sim, const SearchOptions& search, const std::string& prefix = "") {
    std::vector<std::shared_ptr<Influence>> out;
    if (const std::string notebook = twin(o, "lessons", prefix); notebook != "off") out.push_back(std::make_shared<LossCoach>(sim, notebook, search));
    if (o.get(prefix + "safe", o.get("safe", "no")) == "yes") out.push_back(std::make_shared<LuckGuard>(sim, search));
    return out;
}

// The late weights were learned together with the ones that came with the code, so they only join those.
// prefix: "" for our own options, "vs-" for the arena opponent's.
static std::shared_ptr<const Weights> chooseLateWeights(const Options& o, const std::string& prefix, std::shared_ptr<const Weights> usual, const std::string& format) {
    if (o.get(prefix + "late", "yes") == "no") return nullptr;
    if (o.values.count(prefix + "weights")) return o.get(prefix + "weights", "") == "learned" ? loadLateWeights(format) : nullptr;
    return prefix.empty() || o.get("late", "yes") == "no" ? loadLateWeights(format) : usual;
}

// What the bot knows about sacrifices and setting up (docs/game-plan.md) is in two files of its own,
// for the usual and the late weights.
static void useSacrifices(SearchOptions& search, bool wanted, const std::string& format) {
    const std::string path = "data/weights/" + format + "-sacrifices";
    search.weights.takeSacrifices(wanted ? loadWeights(path + ".txt") : Weights());
    if (!search.lateWeights) return;
    Weights late = *search.lateWeights;
    late.takeSacrifices(wanted ? loadWeights(path + "-late.txt") : Weights());
    search.lateWeights = std::make_shared<const Weights>(late);
}

// Showdown requires bots to be registered before they play on the public server (docs/ladder.md).
// Everything except "--public yes" (ladder, challenge and accept) only talks to this machine or network.
static bool isLocal(const std::string& host) {
    return host == "localhost" || host == "::1" || host.rfind("127.", 0) == 0 || host.rfind("192.168.", 0) == 0 || host.rfind("10.", 0) == 0;
}

// Four letters and digits that are different for every number below 36^4.
static std::string shortCode(uint64_t n) {
    std::string out;
    for (int i = 0; i < 4; i++, n /= 36) out += "0123456789abcdefghijklmnopqrstuvwxyz"[n % 36];
    return out;
}


struct Totals {
    int wins = 0, losses = 0, ties = 0, rejected = 0, crashes = 0, turns = 0, decisions = 0;
    double ms = 0, slowest = 0;
};

// Prints the address where a browser can watch the battle.
static void printAddress(const std::string& host, int port, const std::string& room) {
    std::printf("watch: http://%s:%d/%s\n", host.c_str(), port, room.c_str());
    static std::once_flag once;   // battles can start at the same time, but one hint is enough
    std::call_once(once, [] {
        std::printf("       Hold Ctrl and click the address to open it, or copy it with Ctrl+Shift+C.\n"
                    "       Don't press plain Ctrl+C: that stops the bots in the middle of the battle.\n");
    });
    std::fflush(stdout);
}

// The metagame moves within weeks. When our data is a week old, a script brings it up to date while we
// play; the bot uses it from its next start on. The script itself looks at how old the data is.
constexpr int kFreshDays = 7;
static void refreshMetagame(const std::string& format, int daysOld) {
    if (!std::filesystem::exists("scripts/weekly.sh")) return;
    // "nice" lets everything else on the computer go first, and "&" means that we don't wait for it.
    const std::string command = "nice bash scripts/weekly.sh " + format + " --data-only --if-older " + std::to_string(daysOld) + " > build/weekly.log 2>&1 &";
    if (std::system(command.c_str()) != 0) std::printf("Could not start scripts/weekly.sh, so the metagame data stays as it is.\n");
}

// Finds a team for each battle. spec is "build" (the bot makes its own), "masters", a team file,
// a folder of team files, or "random".
class TeamPicker {
public:
    TeamPicker(const Options& o, const Simulator& sim, const SetPredictor& sets) : o_(o), sim_(sim), sets_(sets) {}

    // Building takes a while, so do it before anyone is waiting for a battle.
    void prepare(const std::string& spec) {
        judge(spec);
        if (spec != "build" || !built_.empty()) return;
        // Without --seed the teams are different every time.
        const uint64_t seed = o_.values.count("seed") ? static_cast<uint64_t>(o_.number("seed", 1)) : std::random_device{}() % 1000000;
        built_ = buildOwnTeams(sim_, o_.get("style", "best"), std::max(1, o_.number("build-count", 6)), seed, "teams/built/" + std::string(sim_.dex().rules().format));
    }

    std::vector<FullSet> pick(const std::string& spec, Rng& rng) const {
        if (spec == "random") return sets_.randomTeam(rng);
        const auto all = allowed(spec);
        return all[static_cast<size_t>(rng.below(static_cast<int>(all.size())))];
    }

    // The team for a real opponent. It should do well against what they usually bring, and be
    // one that they haven't seen lately. opponent is "" when we can't know who it will be.
    std::vector<FullSet> pickFor(const std::string& opponent, const std::string& spec, Rng& rng, const OpponentMemory* memory) {
        if (spec == "random") return sets_.randomTeam(rng);
        const auto all = allowed(spec);
        const auto games = memory && !opponent.empty() ? memory->games(opponent) : std::vector<OpponentMemory::Game>();
        // Against anyone in this run, then against this player. The same six Pokemon with another
        // set count as the same team, because the opponent recognizes them.
        std::vector<std::string> shown = used_;
        for (const auto& game : games) shown.push_back(sixOf(game.ourTeam));
        std::vector<double> score = games.empty() || all.size() < 2 ? std::vector<double>(all.size(), 0.5) : practice(all, games, *memory, opponent, rng);
        double total = 0;
        std::vector<std::string> six;
        for (const auto& team : all) six.push_back(sixOf(packTeam(sim_.dex(), team)));
        // A good team comes more often, but all of them keep turning up: that surprises people, and only a
        // team that plays can show that we were wrong about it.
        for (size_t i = 0; i < all.size(); i++)
            if (const auto known = better_.find(six[i]); known != better_.end()) score[i] += std::clamp(known->second, -kMostPreferred, kMostPreferred);
        // The half of our teams that was shown last has to wait, whatever its chances. So with six
        // teams, nobody sees one again before three others.
        const std::set<std::string> different(six.begin(), six.end());
        std::set<std::string> waiting;
        for (auto last = shown.rbegin(); last != shown.rend() && waiting.size() < different.size() / 2; ++last) if (different.count(*last)) waiting.insert(*last);
        for (size_t i = 0; i < all.size(); i++) {
            const auto last = std::find(shown.rbegin(), shown.rend(), six[i]);
            // Of the others, the ones shown lately come less often: one game ago costs as much as winning
            // 25% less often, two games ago half that.
            if (last != shown.rend()) score[i] -= 0.25 / static_cast<double>(last - shown.rbegin() + 1);
            // Usually the best one, but not always: a win chance 20 points higher is picked 5 times as often.
            // Two versions of a team share its chance.
            score[i] = waiting.count(six[i]) ? 0 : std::exp(8 * score[i]) / static_cast<double>(std::count(six.begin(), six.end(), six[i]));
            total += score[i];
        }
        double left = rng.unit() * total;
        size_t pick = 0;
        while (pick + 1 < all.size() && (left -= score[pick]) >= 0) pick++;
        used_.push_back(six[pick]);
        return all[pick];
    }

    // Showdown does not allow this team any more. False when no other team is left.
    bool refuse(const std::vector<FullSet>& team, const std::string& spec) {
        refused_.insert(packTeam(sim_.dex(), team));
        return mayPlay(spec);
    }
    bool mayPlay(const std::string& spec) const { return spec != "random" && !allowed(spec).empty(); }

private:
    // At most 2.2 times as often as an average team (see the 8 in pickFor), and at least 1 / 2.2 times.
    static constexpr double kMostPreferred = 0.1;

    // Puts together what the exam and our own ladder games say about each team.
    void judge(const std::string& spec) {
        const Dex& dex = sim_.dex();
        std::vector<PoolTeam> teams;
        std::vector<TeamRecord> records;
        const std::string logs = o_.get("memory", "logs");
        if (logs == "off") return;
        if (spec == "masters") {
            const MasterTeams masters(dex, Meta(dex, "data/meta/" + std::string(dex.rules().format)), mastersFolder(o_));
            // Scores from different exams can't be compared.
            const bool sameExam = std::all_of(masters.teams().begin(), masters.teams().end(), [&](const MasterTeam& m) { return m.field == masters.teams()[0].field; });
            for (const MasterTeam& m : masters.teams()) {
                teams.push_back({});
                teams.back().name = m.name;
                teams.back().sets = m.team;
                records.push_back({sameExam ? m.score.rate() : 0});
            }
        } else if (std::filesystem::exists(spec + "/pool.json")) {
            teams = loadPool(spec);
            for (const PoolTeam& t : teams) records.push_back({t.practice()});
        }
        countRealGames(dex, logs, teams);
        for (size_t i = 0; i < teams.size(); i++) { records[i].realGames = teams[i].realGames; records[i].realSurprise = teams[i].realSurprise; }
        const std::vector<Judgement> judgements = judgeTeams(records);
        for (size_t i = 0; i < teams.size(); i++) {
            better_[sixOf(packTeam(dex, teams[i].sets))] = judgements[i].better;
            std::printf("%-28s %3d ladder games, %+5.1f wins more than its ratings predict. Judged %+.0f points against our average, give or take %.0f.\n", teams[i].name.c_str(), teams[i].realGames,
                        teams[i].realSurprise, 100 * judgements[i].better, 100 * judgements[i].doubt);
        }
    }

    // Our teams without the ones that Showdown refused.
    std::vector<std::vector<FullSet>> allowed(const std::string& spec) const {
        auto all = choices(spec);
        std::erase_if(all, [&](const auto& team) { return refused_.count(packTeam(sim_.dex(), team)) > 0; });
        return all;
    }

    // The names of the six Pokemon of a packed team, in alphabetical order.
    static std::string sixOf(const std::string& packed) {
        std::vector<std::string> names;
        for (const std::string& mon : splitString(packed, ']')) names.push_back(mon.substr(0, mon.find('|')));
        std::sort(names.begin(), names.end());
        std::string out;
        for (const std::string& name : names) out += name + ",";
        return out;
    }

    // How often each of our teams beats the teams this player used before, in quick battles
    // inside the simulator. Takes about a second.
    std::vector<double> practice(const std::vector<std::vector<FullSet>>& teams, const std::vector<OpponentMemory::Game>& games, const OpponentMemory& memory,
                                 const std::string& opponent, Rng& rng) const {
        constexpr int kRounds = 32, kThinking = 128;
        std::vector<std::vector<FullSet>> theirs;
        for (int round = 0; round < kRounds; round++) {
            // The latest game counts most, the one before two thirds of that, and so on.
            size_t game = games.size() - 1;
            while (game > 0 && rng.unit() < 0.4) game--;
            std::vector<std::string> species;
            for (const Evidence& e : games[game].team) species.push_back(e.species);
            const auto recall = memory.recall(opponent, species);
            std::vector<FullSet> team;
            for (const Evidence& e : games[game].team) {
                Evidence known = e;
                for (const auto& [name, sets] : recall.sets)
                    if (sim_.dex().species(std::max(0, sim_.dex().speciesIndex(e.species))).base == name) known = sets[0].seen;
                known.species = e.species;
                team.push_back(sets_.sample(known, rng));
            }
            theirs.push_back(team);
        }
        std::vector<double> wins(teams.size() * kRounds);
        std::atomic<size_t> next{0};
        const uint64_t seed = rng.next();
        auto worker = [&] {
            for (size_t job; (job = next++) < wins.size();)
                wins[job] = practiceBattle(sim_, teams[job / kRounds], theirs[job % kRounds], kThinking, seed + job);
        };
        std::vector<std::thread> threads;
        for (unsigned i = 1; i < std::max(1u, std::thread::hardware_concurrency()); i++) threads.emplace_back(worker);
        worker();
        for (std::thread& t : threads) t.join();
        std::vector<double> out(teams.size(), 0);
        for (size_t job = 0; job < wins.size(); job++) out[job / kRounds] += wins[job] / kRounds;
        return out;
    }

    const Options& o_;
    const Simulator& sim_;
    const SetPredictor& sets_;
    std::vector<std::vector<FullSet>> choices(const std::string& spec) const {
        std::vector<std::vector<FullSet>> out;
        if (spec == "build") {
            for (const OwnTeam& team : built_) out.push_back(team.sets);
            return out;
        }
        const std::string place = spec == "masters" ? mastersFolder(o_) + "/teams" : spec;
        if (spec == "masters" && !std::filesystem::is_directory(place)) throw std::runtime_error("no master teams yet, run \"oubot masters\" first");
        if (!std::filesystem::is_directory(place)) return {loadTeam(place)};
        std::vector<std::string> files;
        for (const auto& entry : std::filesystem::directory_iterator(place))
            if (entry.path().extension() == ".txt") files.push_back(entry.path().string());
        if (files.empty()) throw std::runtime_error("no .txt team files in " + spec);
        std::sort(files.begin(), files.end());   // folder order differs between systems
        if (spec == "masters") {
            // A new download that is unpacked over an old one leaves the files of former masters behind.
            // Only the list says who is a master now.
            const Dex& dex = sim_.dex();
            const MasterTeams masters(dex, Meta(dex, "data/meta/" + std::string(dex.rules().format)), mastersFolder(o_));
            const auto isMaster = [&](const std::string& file) {
                return std::any_of(masters.teams().begin(), masters.teams().end(), [&](const MasterTeam& m) { return std::filesystem::path(file).stem() == m.name; });
            };
            if (!masters.teams().empty()) files.erase(std::remove_if(files.begin(), files.end(), [&](const std::string& f) { return !isMaster(f); }), files.end());
        }
        for (const std::string& file : files) out.push_back(loadTeam(file));
        return out;
    }

    std::vector<OwnTeam> built_;
    std::set<std::string> refused_;   // packed
    std::map<std::string, double> better_;     // by sixOf(): how much better than our average, see judge.h
    std::vector<std::string> used_;   // the six Pokemon of each team of this run, oldest first
};

// Reads the games against earlier opponents and the published teams. fallback "off" means that
// both stay off unless asked for: in the arena most teams are published ones, so knowing those
// would make the bot look stronger than it is.
static std::unique_ptr<OpponentMemory> loadMemory(const Options& o, const Simulator& sim, const SetPredictor& sets, const SearchOptions& search, const std::string& fallback) {
    const Dex& dex = sim.dex();
    const std::string folder = o.get("memory", fallback), known = o.get("known-teams", fallback == "off" ? "off" : "on");
    if (folder == "off" && known == "off") return nullptr;
    auto memory = std::make_unique<OpponentMemory>(dex);
    if (o.get("lead-teams", "yes") == "no") memory->lessons.otherTeam = 1;
    memory->lessons.leadResults = o.get("lead-results", "yes") == "yes";
    // Only the prediction uses what they learn.
    if (folder != "off" && search.expectPeople && (search.replyShare > 0 || o.number("reply-trial", 0) > 0) && o.get("regulars", "yes") == "yes")
        memory->studyWith(std::make_shared<Regulars>(sim, sets, search.expectPeople));
    const int games = folder == "off" ? 0 : memory->load(folder);
    const int teams = known == "off" ? 0 : memory->loadPublished("data/meta/" + std::string(dex.rules().format));
    std::printf("memory: %d earlier games, %d published teams\n", games, teams);
    return memory;
}

static void remember(OpponentMemory* memory, const BattleRecord& r) {
    if (!memory || r.me < 0) return;
    OpponentMemory::Game game{"", r.ourTeam, {}, readPlay(r.log, 1 - r.me), r.skill.evidence(), r.skill.habits(), r.skill.choices()};
    for (const SeenMon& mon : r.theirs) game.team.push_back(mon.seen);
    if (!r.choices.empty() && r.choices[0].turn == 0)
        for (const auto& idea : r.choices[0].ideas) if (idea.label == r.choices[0].chosen) game.remember(idea.label, idea.winChance, r.result);
    memory->add(r.opponent, std::move(game), 1 - r.me, r.log);
}

static int arena(const Options& o, const Dex& dex, const Simulator& sim, const SetPredictor& sets, const SetPredictor& theirSets, const HumanModel& people, const std::shared_ptr<const Frameworks>& theirFrameworks, SearchOptions search) {
    const int games = o.number("games", 10), parallel = std::max(1, o.number("parallel", 1));
    const uint64_t seed = static_cast<uint64_t>(o.number("seed", 1));
    std::atomic<int> nextGame{0};
    std::mutex mutex;
    Totals total;

    const std::string ourSpec = ourTeams(o), theirSpec = o.get("vs-team", "random");
    TeamPicker teams(o, sim, sets);
    teams.prepare(ourSpec);
    teams.prepare(theirSpec);
    const auto memory = loadMemory(o, sim, sets, search, "off");
    const auto masteries = masteriesFrom(o, search), theirMasteries = masteriesFrom(o, search, "vs-");
    auto teamFor = [&](const std::string& spec, int game, int salt) {
        Rng rng(seed * 100003 + game * 17 + salt);
        return teams.pick(spec, rng);
    };
    auto worker = [&] {
        for (int game; (game = nextGame++) < games;) {
            try {
                SearchOptions so = search;
                so.seed = seed * 1000 + game * 2 + 1;
                so.masteries = masteries;
                auto us = makeBot(o.get("bot", "search"), sim, sets, so, paceFrom(o), influencesFrom(o, sim, so));
                so.seed++;
                so.milliseconds = o.number("vs-ms", so.milliseconds);
                so.evalScale = o.number("vs-scale", static_cast<int>(so.evalScale));
                so.worldsPerThread = o.number("vs-worlds", so.worldsPerThread);
                if (o.values.count("vs-weights")) so.weights = chooseWeights(o.get("vs-weights", ""), std::string(dex.rules().format));
                if (o.values.count("vs-late") || o.values.count("vs-weights")) so.lateWeights = chooseLateWeights(o, "vs-", so.lateWeights, std::string(dex.rules().format));
                so.playOut = o.number("vs-playout", so.playOut);
                so.leaveCircles = o.get("vs-circles", so.leaveCircles ? "no" : "yes") == "no";
                if (o.get("vs-plan", "yes") == "no") so.weights.dropPlan();
                if (o.values.count("vs-sacrifices")) useSacrifices(so, o.get("vs-sacrifices", "no") == "yes", std::string(dex.rules().format));
                if (o.get("vs-styles", "yes") == "no") so.weights.dropStyles();
                if (o.values.count("vs-plan-fields")) so.planFields = o.get("vs-plan-fields", "yes") == "yes";
                if (o.values.count("vs-tera")) so.weights[Weight::CanTerastallize] = o.number("vs-tera", 45);
                if (o.values.count("vs-network")) so.judgeFor = judgeWith(dex, chooseNetwork(o.get("vs-network", "off"), std::string(dex.rules().format)));
                so.varyShare = o.number("vs-vary", static_cast<int>(so.varyShare * 100 + 0.5)) / 100.0;
                so.theirCareless = o.number("vs-careless", static_cast<int>(so.theirCareless * 100 + 0.5)) / 100.0;
                so.replyShare = o.number("vs-reply", static_cast<int>(so.replyShare * 100 + 0.5)) / 100.0;
                so.disguises = o.number("vs-hide", so.disguises);
                so.scout = o.number("vs-scout", so.scout);
                so.scoutTrees = std::max(1, o.number("vs-scout-trees", so.scoutTrees));
                so.truthTries = o.number("vs-truth", static_cast<int>(so.truthTries * 100 + 0.5)) / 100.0;
                so.theirBold = o.number("vs-bold", static_cast<int>(so.theirBold * 100 + 0.5)) / 100.0;
                so.followClues = o.number("vs-clues", static_cast<int>(so.followClues * 100 + 0.5)) / 100.0;
                so.oldHabits = o.get("vs-habits", so.oldHabits ? "yes" : "no") == "yes";
                so.frameworks = o.get("vs-frameworks", o.get("frameworks", "yes")) == "yes" ? theirFrameworks : nullptr;
                so.surprises = o.get("vs-surprises", so.surprises ? "yes" : "no") == "yes";
                so.readDamage = o.get("vs-damage", so.readDamage ? "yes" : "no") == "yes";
                so.ownPerson = o.number("vs-person", 0);
                so.ownBold = o.number("vs-predicts", 0) / 100.0;
                so.ownTemperature = o.number("vs-temperature", 0) / 100.0;
                if (o.values.count("vs-moves")) chooseGuide(so, sim, people, o.get("vs-moves", "human"));
                so.guideWeight = o.number("vs-guide", static_cast<int>(so.guideWeight * 100 + 0.5)) / 100.0;
                so.exploration = o.number("vs-explore", static_cast<int>(so.exploration * 100 + 0.5)) / 100.0;
                so.masteries = theirMasteries;
                auto them = makeBot(o.get("vs", "maxdamage"), sim, theirSets, so, paceFrom(o, "vs-"), influencesFrom(o, sim, so, "vs-"));
                const std::string host = o.get("host", "localhost");
                const int port = o.number("port", 8000);
                // Names must be new for every game and at most 18 characters.
                const std::string tag = "-" + shortCode((seed % 1000) * 1000 + static_cast<uint64_t>(game % 1000));
                const std::string ourName = "playboiconnie" + tag, theirName = (them->name() == "search" ? "Rival" : them->name() == "random" ? "Random" : "MaxDmg") + tag;
                Client a(dex, us.get(), {host, port}, ourName, dex.rules().format.data());
                Client b(dex, them.get(), {host, port}, theirName, dex.rules().format.data());
                a.onStart = [&](const std::string& room) { printAddress(host, port, room); };
                a.useMemory(memory.get());
                a.login();
                b.login();
                std::vector<FullSet> ourTeam = teamFor(ourSpec, game, 1);
                if (o.get("counter", "no") == "yes") {
                    std::lock_guard<std::mutex> lock(mutex);
                    Rng rng(so.seed);
                    ourTeam = teams.pickFor(theirName, ourSpec, rng, memory.get());
                }
                const std::vector<FullSet> theirTeam = teamFor(theirSpec, game, 2);
                a.setTeam(ourTeam);
                b.setTeam(theirTeam);
                BattleRecord other;
                std::string otherError;
                std::thread opponent([&] {
                    try { other = b.accept(ourName); } catch (const std::exception& e) { otherError = e.what(); }
                });
                BattleRecord r;
                std::string error;
                try { r = a.challenge(theirName); } catch (const std::exception& e) { error = e.what(); }
                if (!error.empty()) { std::fprintf(stderr, "game %d failed: %s\n", game + 1, error.c_str()); std::fflush(stderr); }
                opponent.join();
                if (!error.empty() || !otherError.empty()) throw std::runtime_error(error + " / " + otherError);
                std::lock_guard<std::mutex> lock(mutex);   // one thread at a time from here on
                for (const BattleRecord* record : {&r, &other})
                    for (const std::string& line : splitString(record->log, '\n')) if (line.rfind("|error|", 0) == 0) std::printf("%s: %s\n", r.room.c_str(), line.c_str());
                saveGame(o.get("logs", ""), dex, r, {"arena", us->name(), them->name(), search.milliseconds, packTeam(dex, theirTeam)});
                total.wins += r.result == 1;
                total.losses += r.result == 0;
                total.ties += r.result == 0.5;
                total.rejected += r.rejected + other.rejected;
                total.turns += r.turns;
                total.decisions += r.decisions;
                total.ms += r.totalMs;
                total.slowest = std::max(total.slowest, r.slowestMs);
                std::printf("game %d: %s in %d turns (%s)%s\n", game + 1, r.result == 1 ? "win" : r.result == 0 ? "loss" : "tie", r.turns, r.room.c_str(), r.rejected + other.rejected ? "  REJECTED CHOICE" : "");
                std::fflush(stdout);
            } catch (const std::exception& e) {
                std::lock_guard<std::mutex> lock(mutex);
                total.crashes++;
                std::printf("game %d: FAILED: %s\n", game + 1, e.what());
                std::fflush(stdout);
            }
        }
    };
    std::vector<std::thread> threads;
    for (int i = 0; i < parallel; i++) threads.emplace_back(worker);
    for (std::thread& t : threads) t.join();

    const int n = total.wins + total.losses + total.ties;
    if (n > 0) {
        // Wilson score interval: the range the true win rate is likely in (95%).
        const double p = (total.wins + 0.5 * total.ties) / n, z = 1.96, d = 1 + z * z / n;
        const double mid = (p + z * z / (2 * n)) / d, half = z * std::sqrt(p * (1 - p) / n + z * z / (4.0 * n * n)) / d;
        std::printf("\n%s vs %s: %d wins, %d losses, %d ties (%.1f%%, 95%% range %.0f-%.0f%%)\n", o.get("bot", "search").c_str(), o.get("vs", "maxdamage").c_str(),
                    total.wins, total.losses, total.ties, 100 * p, 100 * (mid - half), 100 * (mid + half));
        std::printf("%.1f turns per game, %.0f ms per decision (slowest %.0f ms)\n", double(total.turns) / n, total.ms / std::max(1, total.decisions), total.slowest);
    }
    std::printf("rejected choices: %d, failed games: %d\n", total.rejected, total.crashes);
    return total.crashes || total.rejected ? 1 : 0;
}

// Ctrl+C on the ladder: the first one finishes the running games, the second one quits.
static volatile std::sig_atomic_t interrupts = 0;
static void onInterrupt(int) { interrupts = interrupts + 1; if (interrupts > 1) std::_Exit(130); }

// How many games accept plays at the same time in public. Enough for a few people to try the bot at once.
static constexpr int kChallengers = 3;
static constexpr int kMostGames = 5;      // Showdown allows no more at once
static constexpr int kMostWatched = 20;   // a polite number of battles to sit in the audience of
// Next to rated games, challengers get less thinking time, so that the rated ones hardly notice.
static constexpr int kChallengerMs = 3000;

// command: "ladder" searches for rated games, "challenge" challenges --user to unrated ones, and
// "accept" plays unrated ones against anyone who challenges us.
static int ladder(const Options& o, const Dex& dex, const Simulator& sim, const SetPredictor& sets, SearchOptions search, const std::string& command) {
    const std::string rival = command == "challenge" ? o.get("user", "") : "";
    const bool isPublic = o.get("public", "no") == "yes";
    const std::string name = o.get("name", "playboiconnie"), format(dex.rules().format), logs = o.get("logs", "logs/ladder");
    LadderPlan plan;
    plan.search = command != "accept";
    plan.games = std::max(0, o.number("games", plan.search ? 1 : 0));
    plan.parallel = o.number("parallel", plan.search ? 1 : kChallengers);
    if (command == "accept") plan.challengers = plan.parallel;
    if (command == "ladder" && o.get("challenges", isPublic || o.values.count("challengers") ? "yes" : "no") == "yes")
        plan.challengers = o.number("challengers", std::clamp(kMostGames - plan.parallel, 0, 1));
    // The server allows 12 in 3 minutes. Searches alone stay below that with --pause.
    if (isPublic && plan.challengers) plan.startsAllowed = 10;
    plan.pauseSeconds = o.number("pause", isPublic ? 20 : 0);
    plan.opponent = rival;
    plan.clicks.percent = std::clamp(o.number("click-delay", isPublic ? 50 : 0), 0, 100);
    plan.clicks.longPercent = std::clamp(o.number("long-pause", isPublic ? 3 : 0), 0, 100);
    plan.statusSeconds = std::max(1, o.number("status", 300));
    plan.watch.most = std::clamp(o.number("watch", 0), 0, kMostWatched);
    plan.watch.minRating = std::max(1000, o.number("watch-rating", 1700));
    plan.watch.format = format;
    plan.watch.folder = o.get("watch-dir", "build/replays/" + format);
    if (!rival.empty() && plan.parallel != 1) throw std::runtime_error("challenge plays one game at a time, so leave out --parallel");
    if (!rival.empty() && rival.find_first_of(",|\n") != std::string::npos) throw std::runtime_error("--user must be one account name");
    if (plan.parallel < 1 || plan.parallel > kMostGames) throw std::runtime_error("--parallel must be 1 to 5; Showdown allows no more than 5 games at once");
    if (plan.search && (plan.challengers < 0 || plan.parallel + plan.challengers > kMostGames)) throw std::runtime_error("--parallel and --challengers together must be at most 5; Showdown allows no more games at once");
    // The server allows 12 searches in 3 minutes.
    if (isPublic && plan.pauseSeconds < 15) throw std::runtime_error("--pause must be at least 15 on the public server");

    ServerAddress server{o.get("host", "localhost"), o.number("port", 8000), false};
    // These two are only for testing the login against a stand-in on this machine.
    ServerAddress loginServer{o.get("login-host", ""), o.number("login-port", 443), true};
    if (!loginServer.host.empty()) server.tls = true;
    ServerAddress website = loginServer;                // where the accounts' public pages are
    if (isPublic) {
        server = {"sim3.psim.us", 443, true};
        loginServer = {"play.pokemonshowdown.com", 443, true};
        website = {"pokemonshowdown.com", 443, true};
    } else if (!isLocal(server.host) || (!loginServer.host.empty() && !isLocal(loginServer.host))) {
        throw std::runtime_error("only --public yes may leave this machine");
    }

    std::string teamSpec = ourTeams(o);
    TeamPicker teams(o, sim, sets);
    teams.prepare(teamSpec);
    Client::Prove prove;
    if (!loginServer.host.empty()) {
        // Kept in memory only, to log in again when the connection breaks.
        prove = [=, password = askPassword(name)](const std::string& challenge) { return getAssertion(loginServer.host, loginServer.port, name, password, challenge); };
    }
    const auto memory = loadMemory(o, sim, sets, search, "logs");
    Client client(dex, nullptr, server, name, format, prove);
    client.useMemory(memory.get());
    if (!website.host.empty()) client.askIfBot = [website](const std::string& account) { return askIfBot(website.host, website.port, account); };
    client.login();
    if (plan.challengers)
        std::printf("Anyone can now challenge %s to unrated %s games. It plays at most %d of them at the same time.\n", name.c_str(), std::string(dex.rules().title).c_str(), plan.challengers);
    else if (command == "ladder" && isPublic)
        std::printf("It doesn't accept challenges: %s.\n", o.get("challenges", "yes") == "yes" ? "--parallel leaves no place for them" : "--challenges is off");
    std::printf("logged in as %s. Press Ctrl+C once to finish the running games and stop, twice to quit at once.\n", name.c_str());
    std::signal(SIGINT, onInterrupt);
    client.onStart = [&](const std::string& room) {
        if (isPublic) std::printf("watch: https://play.pokemonshowdown.com/%s\n", room.c_str());
        else std::printf("watch: http://%s:%d/%s\n", server.host.c_str(), server.port, room.c_str());
        std::fflush(stdout);
    };
    Rng rng(o.values.count("seed") ? search.seed : std::random_device{}());
    int played = 0, wins = 0;
    plan.nextTeam = [&](const std::string& opponent) { return teams.pickFor(opponent, teamSpec, rng, memory.get()); };
    plan.onRefusedTeam = [&](const std::vector<FullSet>& team, const std::string&) {
        bool more = teams.refuse(team, teamSpec);
        const std::string pool = "teams/pool/" + format;
        if (!more && teamSpec == "masters" && !loadPool(pool).empty()) more = teams.mayPlay(teamSpec = pool);
        // Something was banned since our last update, so get the new rules now, for the next start.
        if (isPublic && o.get("refresh", "yes") == "yes") refreshMetagame(format, 0);
        std::printf(more ? "going on with another team\n" : "none of our teams is allowed any more. bash scripts/weekly.sh gets the new rules and looks for new teams\n");
        return more;
    };
    const auto clocks = std::make_shared<SharedClock>();
    const int trial = o.number("reply-trial", 0);
    const double usualReply = search.replyShare;
    const int usualMs = search.milliseconds;
    auto msFor = [&](bool challenged) { return challenged && plan.search ? std::min(usualMs, kChallengerMs) : usualMs; };
    plan.nextBot = [&, clocks](const std::string& room, bool challenged) {
        search.milliseconds = msFor(challenged);
        search.seed = rng.next();
        if (trial) search.replyShare = chosenForTrial(room, trial) ? (usualReply > 0 ? usualReply : kReplyTrialPercent / 100.0) : 0;
        PaceOptions pace = paceFrom(o);
        pace.clocks = clocks;
        search.masteries = masteriesFrom(o, search);      // again, because the last battle may have added a lesson
        return makeBot(o.get("bot", "search"), sim, sets, search, pace, influencesFrom(o, sim, search));
    };
    const RunningGames running(logs, name + "@" + server.host);
    if (!logs.empty()) plan.running = &running;
    TypedLines typed;
    if (TypedLines::possible())
        std::printf("To change how often it waits before clicking (now click-delay %d, long-pause %d), type for example \"click-delay 20\" here and press Enter.\n",
                    plan.clicks.percent, plan.clicks.longPercent);
    plan.changeClicks = [&](ClickSettings& clicks) {
        const ClickSettings before = clicks;
        while (const auto line = typed.next())
            if (const std::string answer = changeClicks(*line, clicks); !answer.empty()) std::printf("%s\n", answer.c_str());
        std::fflush(stdout);
        return clicks.percent != before.percent || clicks.longPercent != before.longPercent;
    };
    plan.stopping = [] { return interrupts > 0; };
    plan.onFinish = [&](BattleRecord& r) {
        saveGame(logs, dex, r, {std::string(isPublic ? "public " : "local ") + (r.challenged ? "accept" : command), o.get("bot", "search"), r.opponent, msFor(r.challenged), "", trial});
        remember(memory.get(), r);
        played++;
        wins += r.result == 1;
        std::printf("game %d: %s in %d turns (%s)", played, r.result == 1 ? "win" : r.result == 0 ? "loss" : "tie", r.turns, r.ending.c_str());
        if (r.ratingAfter) std::printf(", rating %d, was %d", r.ratingAfter, r.ratingBefore);
        if (r.challenged) std::printf(", unrated, against %s", r.opponent.c_str());
        if (r.lowestClock >= 0) std::printf(", never below %.0f s on the clock", r.lowestClock);
        if (r.opponentIsBot) std::printf(", opponent: %s", *r.opponentIsBot ? "registered bot" : "no registered bot");
        std::printf(". %d of %d won. Saved in %s\n", wins, played, logs.c_str());
        std::fflush(stdout);
    };
    std::fflush(stdout);
    client.ladder(plan);
    return 0;
}

// Smogon's sample teams and tournament teams.
static std::vector<Team> realTeams(const Dex& dex) {
    const Meta meta(dex, "data/meta/" + std::string(dex.rules().format));
    std::vector<Team> teams;
    for (const auto* list : {&meta.sampleTeams(), &meta.tournamentTeams()})
        for (const SampleTeam& team : *list) if (team.pokemon.size() == 6) teams.push_back(team.pokemon);
    return teams;
}

// Practices with every team of a folder, or with one team file, and saves what it learned about each.
static int masterTeams(const Options& o, const Simulator& sim, const SetPredictor& sets, SearchOptions search) {
    const std::string format(sim.dex().rules().format), source = o.get("team", "teams/mastered"), folder = o.get("save", "data/mastery/" + format);
    std::vector<std::string> files{source};
    if (std::filesystem::is_directory(source)) {
        files.clear();
        for (const auto& entry : std::filesystem::directory_iterator(source)) if (entry.path().extension() == ".txt") files.push_back(entry.path().string());
        std::sort(files.begin(), files.end());
    }
    const std::vector<Team> field = realTeams(sim.dex());
    if (field.empty()) throw std::runtime_error("no teams to practice against in data/meta/" + format);
    std::filesystem::create_directories(folder);
    search.iterations = std::max(64, o.number("steps", 2048));
    PracticeOptions p;
    p.games = std::max(100, o.number("practice", p.games));
    p.rounds = std::max(1, o.number("rounds", p.rounds));
    p.study.turns = std::max(0, o.number("study", p.study.turns));
    p.threads = std::max(1, o.number("cores", static_cast<int>(std::thread::hardware_concurrency()) * 5 / 8));
    p.seed = search.seed;
    if (!o.values.count("guide")) search.guideWeight = 0;    // it would make practice several times slower
    if (o.get("hidden", "yes") == "yes") p.sets = &sets;
    p.say = [](const std::string& text) { std::printf("%s\n", text.c_str()); std::fflush(stdout); };
    std::signal(SIGINT, onInterrupt);
    p.stopping = [] { return interrupts > 0; };
    if (const std::string id = o.get("together", "no"); id != "no") {
        const int style = playstyleFromId(id);
        if (style >= kPlaystyles) throw std::runtime_error("--together needs a playstyle, such as stall");
        std::vector<Team> teams;
        for (const std::string& file : files) teams.push_back(loadTeam(file));
        if (teams.empty()) throw std::runtime_error("no teams in " + source);
        const Mastery learned = practiceStyle(sim, static_cast<Playstyle>(style), teams, field, search, p);
        std::filesystem::create_directories(folder + "/styles");
        if (learned.games) saveMastery(folder + "/styles/" + learned.name + ".txt", learned);
        return 0;
    }
    for (const std::string& file : files) {
        if (interrupts) break;
        const std::string name = std::filesystem::path(file).stem().string();
        const Mastery learned = practiceTeam(sim, name, loadTeam(file), field, search, p);
        if (learned.games) saveMastery(folder + "/" + name + ".txt", learned);
    }
    return 0;
}

// Tests the master teams again when the metagame changed, and lets other teams try to become one.
static int updateMasters(const Options& o, const Simulator& sim, const SetPredictor& sets, SearchOptions search) {
    const std::string format(sim.dex().rules().format), folder = o.get("save", mastersFolder(o)), from = o.get("from", "teams/pool/" + format);
    const Meta meta(sim.dex(), "data/meta/" + format);
    std::vector<std::pair<std::string, Team>> challengers;
    if (std::filesystem::is_directory(from)) {
        for (const auto& entry : std::filesystem::directory_iterator(from))
            if (entry.path().extension() == ".txt") challengers.emplace_back(entry.path().stem().string(), loadTeam(entry.path().string()));
        std::sort(challengers.begin(), challengers.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    }
    MasterOptions m;
    // In the exams both sides play as they do in real games, because that can change which team is best.
    m.examGuide = search.guideWeight;
    m.places = std::max(1, o.number("places", m.places));
    m.examGames = std::max(100, o.number("exam", m.examGames));
    m.retest = o.get("retest", "no") == "yes";
    m.games = o.get("logs", "logs");
    m.misfit = [&sim](const Team& team) {
        std::string all;
        for (const std::string& reason : mismatches(sim.dex(), team)) all += (all.empty() ? "" : "; ") + reason;
        return all;
    };
    m.practice.games = std::max(100, o.number("practice", 3000));
    m.practice.study.turns = std::max(0, o.number("study", 0));      // no gain shown, and it takes a third longer
    m.practice.threads = std::max(1, o.number("cores", static_cast<int>(std::thread::hardware_concurrency()) * 5 / 8));
    m.practice.seed = search.seed;
    m.practice.sets = &sets;
    m.practice.say = [](const std::string& text) { std::printf("%s\n", text.c_str()); std::fflush(stdout); };
    m.practice.stopping = [] { return interrupts > 0; };
    search.iterations = std::max(64, o.number("steps", 512));
    if (!o.values.count("guide")) search.guideWeight = 0;    // it would make practice several times slower
    std::signal(SIGINT, onInterrupt);
    MasterTeams masters(sim.dex(), meta, folder);
    std::vector<Team> rivals;
    const std::string strong = o.get("rivals", mastersFolder(o) + "/rivals");
    if (std::filesystem::is_directory(strong)) {
        std::vector<std::string> files;
        for (const auto& entry : std::filesystem::directory_iterator(strong)) if (entry.path().extension() == ".txt") files.push_back(entry.path().string());
        std::sort(files.begin(), files.end());
        for (const std::string& file : files) rivals.push_back(loadTeam(file));
    }
    masters.update(sim, challengers, splitField(sim.dex(), meta.month() + (m.examGuide > 0 ? "-guided-" : "-") + std::to_string(m.examSteps), realTeams(sim.dex()), rivals), search, m);
    std::printf("\nThe master teams, and how often they win in an exam against teams they never practiced against:\n");
    for (const MasterTeam& t : masters.teams())
        std::printf("  %-24s %.1f%% of %d%s\n", t.name.c_str(), 100 * t.score.rate(), t.score.games, t.practice.games ? "" : "  (better without practice)");
    if (masters.teams().empty()) std::printf("  none yet. --from FOLDER lets the teams of a folder try.\n");
    return 0;
}

// Changes the bot's own teams bit by bit and keeps what wins.
// "grow --fix": other sets and Pokemon for one place of a team, as files in a folder of their own.
static int fixTeam(const Options& o, const Simulator& sim, const GrowOptions& g) {
    const Dex& dex = sim.dex();
    const std::vector<FullSet> team = loadTeam(o.get("fix", ""));
    const std::string species = toId(o.get("slot", "")), folder = o.get("save", "");
    const auto found = std::find_if(team.begin(), team.end(), [&](const FullSet& set) { return set.species == species; });
    if (found == team.end()) throw std::runtime_error("--slot must name a Pokemon of the team in --fix");
    if (folder.empty()) throw std::runtime_error("--fix needs --save FOLDER for the new teams");
    const std::vector<Fix> fixes = findFixes(sim, g, team, static_cast<int>(found - team.begin()));
    if (interrupts) return 1;
    std::filesystem::create_directories(folder);
    const Meta meta(dex, "data/meta/" + std::string(dex.rules().format));
    std::ofstream list(folder + "/fixes.txt");
    list << "# file, set or pokemon, wins with the change, wins of the old team, battles of each\n";
    for (size_t i = 0; i < fixes.size(); i++) {
        const Fix& f = fixes[i];
        const std::string name = "fix_" + std::to_string(i + 1) + ".txt";
        std::ofstream(folder + "/" + name) << exportTeam(dex, meta, f.sets);
        list << name << (f.samePokemon ? " set " : " pokemon ") << f.wins << " " << f.oldWins << " " << f.games << "\n";
        std::printf("%s: %s. Won %.1f%%, the old team %.1f%% of %d battles.\n", name.c_str(), f.difference.c_str(), 100 * f.wins / f.games, 100 * f.oldWins / f.games, f.games);
    }
    if (fixes.empty()) std::printf("Found nothing that fits the team.\n");
    return 0;
}

// "grow --strongest yes": the strongest teams for the ladder, as files in a folder of their own.
static int strongestTeams(const Options& o, const Simulator& sim, const GrowOptions& g) {
    const Dex& dex = sim.dex();
    const std::string from = o.get("from", mastersFolder(o) + "/teams"), folder = o.get("save", "teams/strongest/" + std::string(dex.rules().format));
    std::vector<std::pair<std::string, Team>> known;
    if (std::filesystem::exists(from))
        for (const auto& entry : std::filesystem::directory_iterator(from)) if (entry.path().extension() == ".txt") known.push_back({entry.path().stem().string(), loadTeam(entry.path().string())});
    std::sort(known.begin(), known.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const StrongTeams result = findStrongest(sim, g, known);
    if (interrupts) return 1;
    std::filesystem::create_directories(folder);
    const Meta meta(dex, "data/meta/" + std::string(dex.rules().format));
    std::ofstream list(folder + "/strongest.csv");
    list << "file,exam wins,exam battles\n";
    for (size_t i = 0; i < result.found.size(); i++) {
        const StrongTeam& t = result.found[i];
        const std::string name = "strong_" + std::to_string(i + 1) + ".txt";
        std::ofstream(folder + "/" + name) << exportTeam(dex, meta, t.sets);
        list << name << "," << t.wins << "," << t.games << "\n";
        std::string names;
        for (const FullSet& set : t.sets) names += (names.empty() ? "" : ", ") + dex.species(dex.speciesIndex(set.species)).name;
        std::printf("%s: %s (%s). Won %.1f%% of %d exam battles.\n", name.c_str(), names.c_str(), t.origin.c_str(), 100 * t.wins / t.games, t.games);
    }
    // The opponents of the exam, for a match on a real server (scripts/find_strongest.sh).
    std::filesystem::create_directories(folder + "/opponents");
    for (size_t i = 0; i < result.opponents.size(); i++) std::ofstream(folder + "/opponents/" + std::to_string(i + 1) + ".txt") << exportTeam(dex, meta, result.opponents[i]);
    for (const StrongTeam& t : result.known) std::printf("To compare, %s won %.1f%%.\n", t.origin.c_str(), 100 * t.wins / t.games);
    return 0;
}

static int growTeams(const Options& o, const Simulator& sim, const SetPredictor& sets, const SearchOptions& search) {
    GrowOptions g;
    g.folder = o.get("pool", "teams/pool/" + std::string(sim.dex().rules().format));
    g.games = o.get("logs", "logs");
    g.size = std::max(4, o.number("size", g.size));
    g.rounds = o.number("rounds", 0);
    g.changes = std::max(2, o.number("changes", g.changes));
    g.practiceGames = std::max(10, o.number("practice", g.practiceGames));
    g.examGames = std::max(20, o.number("exam", g.examGames));
    g.against = o.get("against", "");
    g.without = toId(o.get("without", ""));
    g.againstShare = std::clamp(o.number("against-share", 30) / 100.0, 0.05, 0.95);
    g.onlyInvent = o.get("invent", "no") == "yes";
    g.onlyVersions = o.get("versions", "no") == "yes";
    if (o.values.count("playstyle")) {
        const int style = playstyleFromId(o.get("playstyle", ""));
        if (style >= kPlaystyles) throw std::runtime_error("--playstyle must be sun, rain, sand, snow, trickroom, hyperoffense, bulkyoffense, balance or stall");
        g.playstyle = static_cast<Playstyle>(style);
    }
    if (o.values.count("theme")) {
        g.theme = themeFromId(o.get("theme", ""));
        if (!g.theme || g.playstyle) {
            std::string all;
            for (int i = 0; i < kThemes; i++) all += (i ? ", " : "") + std::string(themeId(static_cast<Theme>(i)));
            throw std::runtime_error(g.theme ? "use --playstyle or --theme, not both" : "--theme must be one of " + all);
        }
    }
    g.threads = std::max(1, o.number("cores", static_cast<int>(std::thread::hardware_concurrency()) * 5 / 8));
    g.seed = o.values.count("seed") ? search.seed : std::random_device{}();
    g.search = search;
    g.search.iterations = std::max(64, o.number("steps", 256));
    g.examGuide = g.search.guideWeight;
    if (!o.values.count("guide")) g.search.guideWeight = 0;    // it would make practice several times slower
    if (o.get("hidden", "yes") == "yes") g.sets = &sets;
    g.say = [](const std::string& text) { std::printf("%s\n", text.c_str()); std::fflush(stdout); };
    std::signal(SIGINT, onInterrupt);
    g.stopping = [] { return interrupts > 0; };
    g.generations = std::max(1, o.number("generations", g.generations));
    g.examSteps = std::max(64, o.number("exam-steps", g.examSteps));
    if (o.get("strongest", "no") == "yes") return strongestTeams(o, sim, g);
    if (o.values.count("fix")) return fixTeam(o, sim, g);
    growPool(sim, g);
    return 0;
}

static int trainBot(const Options& o, const Simulator& sim, const SetPredictor& sets, const SearchOptions& search) {
    const std::string format(sim.dex().rules().format);
    TrainOptions t;
    t.host = o.get("host", "localhost");
    t.port = o.number("port", 8000);
    t.cores = std::max(1, o.number("cores", static_cast<int>(std::thread::hardware_concurrency()) * 5 / 8));
    t.milliseconds = o.number("ms", 300);
    t.scale = search.evalScale;
    t.search = search;
    t.practiceGames = std::max(100, o.number("practice", t.practiceGames));
    t.examGames = std::max(20, o.number("exam", t.examGames));
    t.rounds = o.number("rounds", 0);
    t.rival = o.get("rival", "");
    t.start = search.weights;
    t.shipped = "data/weights/" + format + ".txt";
    t.folder = "training/" + format;
    t.logs = o.get("logs", "logs/training");

    const std::vector<Team> teams = realTeams(sim.dex());
    if (teams.empty()) throw std::runtime_error("no teams to train with in data/meta/" + format);
    std::printf("Training with %zu real teams on %d processor threads. Press Ctrl+C once to stop after the running games\n"
                "(up to a minute or two), twice to stop at once. Nothing is lost either way.\n", teams.size(), t.cores);
    std::signal(SIGINT, onInterrupt);
    train(sim, sets, teams, t, [] { return interrupts > 0; });
    return 0;
}

// Thinks about the same positions every time, so that two builds or two computers can be compared.
static int measureSpeed(const Options& o, const Dex& dex, const Simulator& sim, const SetPredictor& sets, SearchOptions search) {
    search.threads = 1;
    search.milliseconds = 0;
    search.iterations = o.number("steps", 6000);
    Rng rng(static_cast<uint64_t>(o.number("seed", 1)));
    double seconds = 0, positions = 0;
    for (int battle = 0; battle < o.number("games", 12); battle++) {
        State s;
        for (Side& side : s.sides) {
            const auto team = sets.randomTeam(rng);
            for (size_t i = 0; i < team.size(); i++) side.mons[i] = buildMon(dex, team[i]);
        }
        for (int turn = 1; turn <= 24 && !s.over(); turn++) {
            if (turn % 6 == 0) {
                search.seed = rng.next();
                const auto start = std::chrono::steady_clock::now();
                positions += static_cast<double>(::search(sim, [&](Rng&) { return s; }, search).iterations);
                seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            }
            const auto ours = sim.legalChoices(s, 0), theirs = sim.legalChoices(s, 1);
            sim.step(s, ours.list[rng.below(ours.count)], theirs.list[rng.below(theirs.count)], rng);
        }
    }
    std::printf("%.0f positions per second with one thread\n", positions / std::max(seconds, 1e-9));
    return 0;
}

int main(int argc, char** argv) try {
    if (argc < 2) { std::fputs(kHelp, stdout); return 0; }
    const std::string command = argv[1];
    if (command == "version") { std::printf("%s\n", kVersion); return 0; }
    if (command != "teams") std::printf("ou-bot, version %s\n", kVersion);   // teams only prints teams
    Options o;
    for (int i = 2; i < argc; i++) {
        const std::string key = argv[i];
        if (key.rfind("--", 0) != 0 || i + 1 >= argc) { std::fprintf(stderr, "option not understood: %s\n", key.c_str()); return 2; }
        o.values[key.substr(2)] = argv[++i];
    }
    // These only look after other programs, so they need nothing that takes long to load.
    if (command == "run") return runManager(o.values);
    if (command == "report") return printReport(o.values);
    if (command == "undo") return undoChange(o.values);
    const auto ruleset = rules::find_rules(o.get("format", "gen9ou"));
    if (!ruleset) { std::fputs("unknown format; use gen9ou or gen9championsou\n", stderr); return 2; }
    const Dex dex(o.get("data", "data/" + std::string(ruleset->mod)), *ruleset);
    const Simulator sim(dex);
    auto usesLadder = [&](const std::string& way) {
        if (way != "ladder" && way != "written") throw std::runtime_error("--guess must be ladder or written");
        return way == "ladder";
    };
    const std::string guess = o.get("guess", "ladder");
    const SetPredictor sets(dex, usesLadder(guess));
    const SetPredictor theirSets(dex, usesLadder(o.get("vs-guess", guess)));   // for the arena opponent
    const auto frameworks = loadFrameworks(dex, sets), theirFrameworks = loadFrameworks(dex, theirSets);
    if (command == "teams") {
        Rng rng(static_cast<uint64_t>(o.number("seed", 1)));
        for (int i = 0; i < o.number("games", 10); i++) std::printf("%s\n", packTeam(dex, sets.randomTeam(rng)).c_str());
        return 0;
    }
    if (command == "mistakes") {
        const std::string format(dex.rules().format);
        MistakeOptions m;
        m.folder = o.get("replays", "build/replays/" + format);
        m.out = o.get("out", "training/" + format + "/human");
        m.weights = chooseWeights(o.get("weights", "learned"), format);
        m.details = o.get("details", "");
        m.choices = o.number("choices", m.choices);
        m.threads = std::max(1, o.number("threads", 4));
        m.seed = static_cast<uint64_t>(o.number("seed", 1));
        return measureMistakes(sim, sets, m);
    }
    if (command == "learn") {
        const std::string format(dex.rules().format);
        LearnOptions l;
        l.folder = o.get("replays", "build/replays/" + format);
        l.out = o.get("out", "training/" + format + "/human");
        l.known = "data/human/" + format;
        l.idea = o.get("suggest", "yes") == "yes" ? "training/" + format + "/idea.txt" : "";
        l.start = chooseWeights(o.get("weights", "learned"), format);
        l.rounds = o.number("rounds", l.rounds);
        l.threads = std::max(1, o.number("threads", 4));
        l.seed = static_cast<uint64_t>(o.number("seed", 1));
        return learnFromReplays(sim, sets, l);
    }
    if (!isLocal(o.get("host", "localhost"))) {
        std::fputs("This only connects to a local server. For the public one see docs/ladder.md.\n", stderr);
        return 2;
    }
    SearchOptions search;
    // Against people there is time to think: twice the time wins about 60% of the games between
    // otherwise equal bots. The arena is for measuring, where many short battles say more.
    const bool forReal = command == "accept" || command == "challenge" || command == "ladder";
    const int half = std::max(2, static_cast<int>(std::thread::hardware_concurrency()) / 2);
    // The ladder's battle clock gives back 10 seconds per turn, so one game at a time can use most of that.
    // --login-host only tests the public login on this machine.
    const bool publicWay = o.get("public", "no") == "yes" || o.values.count("login-host") > 0;
    if (publicWay && command != "ladder" && command != "challenge" && command != "accept") throw std::runtime_error("--public yes only works with ladder, challenge and accept");
    // With --parallel, accept plays several people at once on a local server too.
    const bool openHouse = command == "accept" && (publicWay || o.values.count("parallel") > 0);
    const int patient = command == "ladder" || publicWay || openHouse ? std::max(3000, 8000 / std::max(1, o.number("parallel", openHouse ? kChallengers : 1))) : 3000;
    if (o.get("public", "no") == "yes" && o.get("refresh", "yes") == "yes") refreshMetagame(std::string(ruleset->format), kFreshDays);
    search.milliseconds = o.number("ms", forReal ? patient : 500);
    search.threads = std::max(1, o.number("threads", forReal ? half : 2));
    search.worldsPerThread = std::max(1, o.number("worlds", 4));
    search.seed = static_cast<uint64_t>(o.number("seed", 1));
    search.evalScale = o.number("scale", 90);
    search.weights = chooseWeights(o.get("weights", "learned"), std::string(ruleset->format));
    search.lateWeights = chooseLateWeights(o, "", nullptr, std::string(ruleset->format));
    search.playOut = o.number("playout", 0);
    search.leaveCircles = o.get("circles", "no") == "no";
    if (o.get("plan", "yes") == "no") search.weights.dropPlan();
    if (o.values.count("sacrifices")) useSacrifices(search, o.get("sacrifices", "no") == "yes", std::string(ruleset->format));
    if (o.get("styles", "yes") == "no") search.weights.dropStyles();
    search.planFields = o.get("plan-fields", "yes") == "yes";
    if (o.values.count("tera")) search.weights[Weight::CanTerastallize] = o.number("tera", 45);
    search.judgeFor = judgeWith(dex, chooseNetwork(o.get("network", "off"), std::string(ruleset->format)));
    search.varyShare = o.number("vary", 100) / 100.0;
    search.theirCareless = o.number("careless", 0) / 100.0;
    search.disguises = o.number("hide", 0);
    search.scout = o.number("scout", kScoutTeams);
    search.scoutTrees = std::max(1, o.number("scout-trees", 1));
    search.borrow = o.number("borrow", 8);
    search.truthTries = o.number("truth", 50) / 100.0;
    search.theirBold = o.number("bold", 0) / 100.0;
    search.followClues = o.number("clues", 0) / 100.0;
    search.oldHabits = o.get("habits", "no") == "yes";
    search.frameworks = o.get("frameworks", "yes") == "yes" ? frameworks : nullptr;
    search.surprises = o.get("surprises", kSurprises ? "yes" : "no") == "yes";
    search.readDamage = o.get("damage", kReadDamage ? "yes" : "no") == "yes";
    HumanModel people;
    if (useHumanGuide(search, sim, people)) {
        if (o.get("people", "yes") == "yes") search.people = [&](const State& s, int side, const ChoiceList& choices, int rating) { return people.chances(sim, s, side, choices, rating); };
        search.guideWeight = o.number("guide", kGuidePercent) / 100.0;
        chooseGuide(search, sim, people, o.get("moves", "human"));
    } else if (o.number("guide", 0) > 0 || o.number("vs-guide", 0) > 0) {
        throw std::runtime_error("there is no model of how people play this format, so --guide cannot work");
    }
    search.exploration = o.number("explore", kExplorePercent) / 100.0;
    search.expectPeople = loadPeople(dex);
    search.replyShare = o.number("reply", kReplyPercent) / 100.0;
    if (!search.expectPeople && (o.number("reply", 0) > 0 || o.number("vs-reply", 0) > 0)) throw std::runtime_error("there is no model of people's replies for this format, so --reply cannot work");
    if (o.values.count("reply-trial")) {
        const int trial = o.number("reply-trial", 0);
        if (trial < 0 || trial > 100) throw std::runtime_error("--reply-trial must be 0 to 100");
        if (trial && !(command == "ladder" || (command == "challenge" && publicWay) || openHouse)) throw std::runtime_error("--reply-trial only works with ladder, and with accept or challenge in public");
        if (trial && !search.expectPeople) throw std::runtime_error("there is no model of people's replies for this format, so --reply-trial cannot work");
    }

    if (command == "speed") return measureSpeed(o, dex, sim, sets, search);
    if (command == "master") return masterTeams(o, sim, sets, search);
    if (command == "masters") return updateMasters(o, sim, sets, search);
    if (command == "grow") return growTeams(o, sim, sets, search);
    if (command == "train") return trainBot(o, sim, sets, search);
    if (command == "ladder") return ladder(o, dex, sim, sets, search, command);
    if (command == "challenge" && publicWay) {
        if (o.get("user", "").empty()) { std::fputs("challenge needs --user NAME\n", stderr); return 2; }
        return ladder(o, dex, sim, sets, search, command);
    }
    if (openHouse) {
        if (!o.get("user", "").empty()) throw std::runtime_error("accept with --public or --parallel takes challenges from anyone, so leave out --user");
        return ladder(o, dex, sim, sets, search, command);
    }
    if (command == "arena") return arena(o, dex, sim, sets, theirSets, people, theirFrameworks, search);
    if (command == "accept" || command == "challenge") {
        search.masteries = masteriesFrom(o, search);
        auto bot = makeBot(o.get("bot", "search"), sim, sets, search, paceFrom(o), influencesFrom(o, sim, search));
        const std::string name = o.get("name", "playboiconnie"), user = o.get("user", "");
        if (command == "challenge" && user.empty()) { std::fputs("challenge needs --user NAME\n", stderr); return 2; }
        const std::string teamSpec = ourTeams(o);
        TeamPicker teams(o, sim, sets);
        teams.prepare(teamSpec);
        Client client(dex, bot.get(), {o.get("host", "localhost"), o.number("port", 8000)}, name, dex.rules().format.data());
        const auto memory = loadMemory(o, sim, sets, search, "logs");
        client.useMemory(memory.get());
        client.onStart = [&](const std::string& room) { printAddress(o.get("host", "localhost"), o.number("port", 8000), room); };
        client.login();
        std::printf("logged in as %s\n", name.c_str());
        const std::string title(dex.rules().title);
        if (command == "accept")
            std::printf("Ready. In the browser, find the user %s and challenge it. Choose the format %s first (the page starts\n"
                        "on Random Battle), and one of your own teams for it.\n", name.c_str(), title.c_str());
        Rng rng(o.values.count("seed") ? search.seed : std::random_device{}());
        const std::string logs = o.get("logs", "logs/games");
        // Who challenges us is only known when it happens, so accept picks the team then.
        client.teamFor = [&](const std::string& opponent) { return teams.pickFor(opponent, teamSpec, rng, memory.get()); };
        for (int i = 0; i < o.number("games", 10); i++) {
            if (command == "challenge") client.setTeam(client.teamFor(user));
            std::fflush(stdout);
            // Some bots miss a challenge that arrives while they are still leaving the last battle.
            if (command == "challenge" && i > 0) std::this_thread::sleep_for(std::chrono::seconds(3));
            const BattleRecord r = command == "accept" ? client.accept(user) : client.challenge(user);
            remember(memory.get(), r);
            saveGame(logs, dex, r, {command, bot->name(), r.opponent, search.milliseconds, ""});
            std::printf("game %d: %s in %d turns, rejected choices: %d, slowest decision %.0f ms. Saved in %s\n", i + 1, r.result == 1 ? "win" : r.result == 0 ? "loss" : "tie", r.turns, r.rejected, r.slowestMs, logs.c_str());
        }
        return 0;
    }
    std::fprintf(stderr, "unknown command: %s\n\n%s", command.c_str(), kHelp);
    return 2;
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
