#include "regulars.h"

#include <algorithm>
#include <cmath>

#include "battle_view.h"
#include "replay_reader.h"

// Found by replaying 432 ladder games in order, always predicting a battle before learning from it.
constexpr int kFewBattles = 10;                  // with fewer, we measured better predictions but no better choices
constexpr size_t kKeep = 12000;                  // choices to remember per player, about 400 battles
constexpr int kOlder = 512;                      // old choices to go over again with every new battle
constexpr size_t kBatch = 32;
constexpr float kRate = 1e-4f;                   // small steps: it should bend what it knows, not forget it
constexpr int kWorlds = 8;                       // guesses at their hidden sets

Regulars::Regulars(const Simulator& sim, const SetPredictor& sets, std::shared_ptr<const PeopleModels> people)
    : sim_(sim), sets_(sets), people_(std::move(people)), thread_([this] { work(); }) {}

Regulars::~Regulars() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    changed_.notify_all();
    thread_.join();
}

void Regulars::add(const std::string& opponent, int side, std::string log) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push_back({toId(opponent), std::move(log), side});
    }
    changed_.notify_all();
}

std::shared_ptr<const ReplyModel> Regulars::of(const std::string& opponent) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = networks_.find(toId(opponent));
    return it == networks_.end() ? nullptr : it->second;
}

void Regulars::finish() {
    std::unique_lock<std::mutex> lock(mutex_);
    changed_.wait(lock, [&] { return queue_.empty() && !busy_; });
}

void Regulars::work() {
    Rng rng(7);
    std::unique_lock<std::mutex> lock(mutex_);
    while (true) {
        busy_ = false;
        changed_.notify_all();
        changed_.wait(lock, [&] { return stop_ || !queue_.empty(); });
        if (stop_) return;
        busy_ = true;
        Battle battle = std::move(queue_.front());
        queue_.pop_front();
        lock.unlock();
        Player& player = players_[battle.opponent];
        const std::string name = battle.opponent;
        if (++player.battles < kFewBattles) player.waiting.push_back(std::move(battle));
        else {
            for (; !player.waiting.empty(); player.waiting.pop_front()) study(player, player.waiting.front(), rng);
            study(player, battle, rng);
        }
        lock.lock();
        if (player.network) networks_[name] = player.network;
    }
}

// What they chose, each time with the position as we saw it.
std::vector<Regulars::Lesson> Regulars::read(const Battle& battle, Rng& rng) const {
    std::vector<Lesson> out;
    const Replay replay = readReplay(sim_.dex(), sets_, splitString(battle.log, '\n'), rng, kWorlds);
    const int them = battle.side, us = 1 - them;
    for (const ReplayTurn& t : replay.turns) {
        if (!t.known[them]) continue;
        const Side& real = t.state.sides[them];
        const Choice did = t.chosen[them];
        for (const State& world : t.eyes[us]) {              // in which they are number 1
            const Side& guess = world.sides[1];
            const ChoiceList choices = sim_.legalChoices(world, 1);
            if (choices.count < 2) break;
            const Choice* same = std::find_if(choices.begin(), choices.end(), [&](const Choice& c) {
                if (c.isSwitch() != did.isSwitch() || c.gimmick() != did.gimmick()) return false;
                if (c.isSwitch()) return guess.mons[static_cast<size_t>(c.slot())].species == real.mons[static_cast<size_t>(did.slot())].species;
                return c.isMove() && did.isMove() && c.code != Choice::kStruggle && did.code != Choice::kStruggle &&
                       guess.mon().moves[static_cast<size_t>(c.slot())].id == real.mon().moves[static_cast<size_t>(did.slot())].id;
            });
            if (same == choices.end()) continue;             // we didn't guess that move; the next guess may have it
            const Past past{&replay.plays[them], &replay.plays[us], t.turn};
            out.push_back({ReplyModel::describe(sim_, world, 1, choices, past, replay.ratings[them]), static_cast<int>(same - choices.begin())});
            break;
        }
    }
    return out;
}

// Adam once more. The new battle counts twice, and a sample of the older choices keeps the network from
// remembering only the last one.
void Regulars::study(Player& player, const Battle& battle, Rng& rng) {
    std::vector<Lesson> fresh = read(battle, rng);
    if (fresh.empty()) return;
    std::vector<const Lesson*> lessons;
    for (const Lesson& l : fresh) lessons.insert(lessons.end(), 2, &l);
    for (int i = 0; i < kOlder && !player.lessons.empty(); i++) lessons.push_back(&player.lessons[static_cast<size_t>(rng.below(static_cast<int>(player.lessons.size())))]);
    for (size_t i = lessons.size(); i > 1; i--) std::swap(lessons[i - 1], lessons[static_cast<size_t>(rng.below(static_cast<int>(i)))]);

    auto network = std::make_shared<ReplyModel>(player.network ? *player.network : people_->replies);
    const size_t n = network->numbers.size();
    std::vector<float> mean(n), spread(n), slopes(n);
    int step = 0;
    for (size_t start = 0; start < lessons.size(); start += kBatch) {
        const size_t end = std::min(lessons.size(), start + kBatch);
        std::fill(slopes.begin(), slopes.end(), 0.0f);
        for (size_t i = start; i < end; i++) network->learnFrom(lessons[i]->question, lessons[i]->picked, slopes);
        step++;
        const float young = static_cast<float>(1 / (1 - std::pow(0.9, step))), youngSpread = static_cast<float>(1 / (1 - std::pow(0.999, step)));
        for (size_t i = 0; i < n; i++) {
            const float slope = slopes[i] / static_cast<float>(end - start);
            if (slope == 0 && mean[i] == 0) continue;
            mean[i] = 0.9f * mean[i] + 0.1f * slope;
            spread[i] = 0.999f * spread[i] + 0.001f * slope * slope;
            network->numbers[i] -= kRate * mean[i] * young / (std::sqrt(spread[i] * youngSpread) + 1e-7f);
        }
    }
    player.network = std::move(network);
    player.lessons.insert(player.lessons.end(), std::make_move_iterator(fresh.begin()), std::make_move_iterator(fresh.end()));
    if (player.lessons.size() > kKeep) player.lessons.erase(player.lessons.begin(), player.lessons.end() - static_cast<long>(kKeep));
}
