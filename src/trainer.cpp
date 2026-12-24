#include "trainer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <thread>

#include "client.h"
#include "game_data.h"
#include "game_plan.h"
#include "search.h"

// ---------------------------------------------------------------- practice in the simulator

// The same battle seen from the other chair, because search() thinks for side 0.
static State flipped(State s) {
    std::swap(s.sides[0], s.sides[1]);
    if (s.pendingSide >= 0) s.pendingSide = static_cast<int8_t>(1 - s.pendingSide);
    return s;
}

double selfPlay(const Simulator& sim, const Team& ours, const Team& theirs, const Weights& ourWeights, const Weights& theirWeights,
                int thinking, double scale, uint64_t seed, std::vector<Lesson>* lessons) {
    Rng rng(seed);
    State s;
    for (size_t i = 0; i < ours.size(); i++) s.sides[0].mons[i] = buildMon(sim.dex(), ours[i]);
    for (size_t i = 0; i < theirs.size(); i++) s.sides[1].mons[i] = buildMon(sim.dex(), theirs[i]);
    auto choose = [&](const State& view, const Weights& weights) {
        const ChoiceList options = sim.legalChoices(view, 0);
        if (options.count == 1) return options.list[0];
        SearchOptions o;
        o.threads = 1;
        o.worldsPerThread = 1;     // nothing is hidden, so there is only one world
        o.iterations = thinking;
        o.evalScale = scale;
        o.weights = weights;
        o.seed = rng.next();
        return search(sim, [&view](Rng&) { return view; }, o).actions.at(0).choice;
    };
    const size_t first = lessons ? lessons->size() : 0;
    for (int step = 0; step < 400 && !s.over(); step++) {
        if (lessons && step > 0) {
            const GamePlan plan(sim.dex(), s);
            lessons->push_back({featuresOf(sim.dex(), s, ourWeights, &plan)});
        }
        const Choice a = choose(s, ourWeights), b = choose(flipped(s), theirWeights);
        sim.step(s, a, b, rng);
    }
    const double result = s.over() ? s.result() : 0.5;   // still going after 400 steps: call it a draw
    if (lessons)
        for (size_t i = first; i < lessons->size(); i++) {
            (*lessons)[i].result = static_cast<float>(result);
            (*lessons)[i].importance = 5.0f / (lessons->size() - first);
            (*lessons)[i].heldOut = seed % 5 == 0;       // whole battles, never half of one
        }
    return result;
}

// ---------------------------------------------------------------- learning

static double predict(const Features& f, const Weights& w, double scale) {
    double lead = 0;
    for (size_t i = 0; i < kWeights; i++) lead += w.points[i] * f[i];
    return 1 / (1 + std::exp(-lead / scale));
}

double predictionError(const std::vector<Lesson>& lessons, const Weights& weights, double scale) {
    double error = 0, total = 0;
    for (const Lesson& l : lessons) {
        if (!l.heldOut) continue;
        const double p = std::clamp(predict(l.features, weights, scale), 1e-6, 1 - 1e-6);
        error -= l.importance * (l.result * std::log(p) + (1 - l.result) * std::log(1 - p));
        total += l.importance;
    }
    return total > 0 ? error / total : 0;
}

// Logistic regression with Newton's method: look at the slope and the curvature of the
// prediction error, jump to where the error would be lowest, and repeat.
Weights learn(const std::vector<Lesson>& lessons, const Weights& start, double scale) {
    constexpr double kStray = 10;  // moving a weight by this many points needs some evidence
    constexpr size_t n = kWeights;
    Weights w = start;
    for (int round = 0; round < 8; round++) {
        std::array<std::array<double, n + 1>, n> m{};    // curvature | -slope
        for (size_t i = 0; i < n; i++) {
            m[i][i] = 1 / (kStray * kStray);
            m[i][n] = -(w.points[i] - start.points[i]) / (kStray * kStray);
        }
        for (const Lesson& l : lessons) {
            if (l.heldOut) continue;
            const double p = predict(l.features, w, scale);
            const double curve = l.importance * p * (1 - p) / (scale * scale), slope = l.importance * (p - l.result) / scale;
            for (size_t i = 0; i < n; i++) {
                if (l.features[i] == 0) continue;
                for (size_t j = 0; j <= i; j++) m[i][j] += curve * l.features[i] * l.features[j];
                m[i][n] -= slope * l.features[i];
            }
        }
        for (size_t i = 0; i < n; i++) for (size_t j = i + 1; j < n; j++) m[i][j] = m[j][i];
        // Solve the n equations (Gaussian elimination). The kStray terms keep every pivot above 0.
        for (size_t c = 0; c < n; c++)
            for (size_t r = 0; r < n; r++) {
                if (r == c) continue;
                const double f = m[r][c] / m[c][c];
                for (size_t k = c; k <= n; k++) m[r][k] -= f * m[c][k];
            }
        double biggest = 0;
        for (size_t i = 0; i < n; i++) {
            const double step = m[i][n] / m[i][i];
            w.points[i] += step;
            biggest = std::max(biggest, std::abs(step));
        }
        if (biggest < 0.01) break;
    }
    return w;
}

// ---------------------------------------------------------------- judging an exam

// A sequential test: after every battle, compare two stories. "The new weights are no better"
// says they win 50%, "they are better" says 54%. Stop when one story explains the score much
// better than the other. Wrongly keeping weights that are no better happens in about 1 of 20 exams.
Verdict judge(const Score& score) {
    const double evidence = score.wins * std::log(0.54 / 0.50) + score.losses * std::log(0.46 / 0.50);
    if (evidence > std::log(0.90 / 0.05)) return Verdict::Better;
    if (evidence < std::log(0.10 / 0.95)) return Verdict::NotBetter;
    return Verdict::Undecided;
}

// ---------------------------------------------------------------- the training loop

namespace {

namespace fs = std::filesystem;
using std::chrono::seconds;

// Lets a bot play as usual and notes the position at each of its decisions. What it cannot
// see is filled in with a guess, just like when it searches.
class NoteTaker : public Bot {
public:
    NoteTaker(std::unique_ptr<Bot> player, const Simulator& sim, const SetPredictor& sets, const Weights& weights, uint64_t seed)
        : player_(std::move(player)), sim_(sim), sets_(sets), weights_(weights), rng_(seed) {}
    std::string name() const override { return player_->name(); }
    size_t choose(BattleView& view, const std::vector<BattleView::Option>& options) override {
        player_->lastIdeas.clear();
        const size_t pick = player_->choose(view, options);
        lastThought = player_->lastThought;
        lastIdeas = player_->lastIdeas;
        if (!view.preview()) {
            const State world = view.sampleWorld(sets_, rng_);
            const GamePlan plan(sim_.dex(), world);
            notes_.push_back({featuresOf(sim_.dex(), world, weights_, &plan)});
        }
        return pick;
    }
    std::vector<Lesson> lessons(double result) {
        const bool heldOut = rng_.below(5) == 0;
        for (Lesson& l : notes_) {
            l.result = static_cast<float>(result);
            l.importance = 5.0f / notes_.size();
            l.heldOut = heldOut;
        }
        return std::move(notes_);
    }

private:
    std::unique_ptr<Bot> player_;
    const Simulator& sim_;
    const SetPredictor& sets_;
    Weights weights_;
    Rng rng_;
    std::vector<Lesson> notes_;
};

class Trainer {
public:
    Trainer(const Simulator& sim, const SetPredictor& sets, const std::vector<Team>& teams, const TrainOptions& o, const std::function<bool()>& stopping)
        : sim_(sim), sets_(sets), teams_(teams), o_(o), stopping_(stopping), rng_(std::random_device{}()) {
        // Playing a rival takes one thread for us and about one for it.
        workers_ = std::max(1, o.cores - (o.rival.empty() ? 0 : 2));
    }

    void run() {
        fs::create_directories(o_.folder);
        best_ = fs::exists(bestFile()) ? loadWeights(bestFile()) : o_.start;
        if (!fs::exists(bestFile())) {
            save(bestFile(), best_, "starting point");
        }
        for (size_t i = 0; fs::exists(hunterFile(i)); i++) hunters_.push_back(loadWeights(hunterFile(i)));
        loadCount();
        say("Starting from the weights in %s. Games learned from so far: %ld practice, %ld on the server.", bestFile().c_str(), practiceGames_.load(), serverGames_.load());
        std::thread rival;
        if (!o_.rival.empty()) rival = std::thread([this] { playRival(); });
        // An exception must not leave the other thread behind.
        std::exception_ptr problem;
        try { rounds(); } catch (...) { problem = std::current_exception(); }
        done_ = true;
        if (rival.joinable()) rival.join();
        if (problem) std::rethrow_exception(problem);
        say("Stopped. The best weights are in %s, and the bot uses them from now on.", bestFile().c_str());
    }

private:
    bool stop() const { return done_ || stopping_(); }
    std::string bestFile() const { return o_.folder + "/best.txt"; }
    std::string candidateFile() const { return o_.folder + "/candidate.txt"; }
    std::string scoreFile() const { return o_.folder + "/exam-score.txt"; }

    template <class... Args>
    void say(const char* format, Args... args) {
        std::lock_guard<std::mutex> lock(printing_);
        const std::time_t now = std::time(nullptr);
        char clock[16];
        std::strftime(clock, sizeof clock, "%H:%M:%S", std::localtime(&now));
        std::printf("%s  ", clock);
        if constexpr (sizeof...(args) == 0) std::fputs(format, stdout);
        else std::printf(format, args...);
        std::printf("\n");
        std::fflush(stdout);
    }

    // Writes next to the file first, so that switching off halfway cannot ruin it.
    void save(const std::string& path, const Weights& weights, const std::string& comment) {
        saveWeights(path + ".new", weights, comment);
        fs::rename(path + ".new", path);
    }

    void history(int round, const std::string& idea, const Score& quiz, const Score& exam, const std::string& verdict) {
        const std::string path = o_.folder + "/history.csv";
        const bool isNew = !fs::exists(path);
        std::ofstream out(path, std::ios::app);
        if (isNew) out << "date,round,idea,quiz_wins,quiz_losses,quiz_ties,exam_wins,exam_losses,exam_ties,verdict,practice_games_so_far,server_games_so_far\n";
        const std::time_t now = std::time(nullptr);
        char date[32];
        std::strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&now));
        out << date << ',' << round << ',' << idea << ',' << quiz.wins << ',' << quiz.losses << ',' << quiz.ties << ',' << exam.wins << ',' << exam.losses << ','
            << exam.ties << ',' << verdict << ','
            << practiceGames_ << ',' << serverGames_ << '\n';
    }

    // How many games all the learning so far has used, over every time this was started. Quizzes
    // don't count: nothing is learned from them.
    std::string countFile() const { return o_.folder + "/games-learned-from.txt"; }
    void saveCount() { std::ofstream(countFile()) << practiceGames_ << " practice games, " << serverGames_ << " server games\n"; }
    void loadCount() {
        std::ifstream in(countFile());
        std::string word;
        long practice = 0, server = 0;
        if (in >> practice >> word >> word >> server) { practiceGames_ = practice; serverGames_ = server; }
    }

    // Runs work(0) ... work(count - 1) on several threads, until stop() or work returns false.
    void parallel(int count, int threads, const std::function<bool(int)>& work) {
        std::atomic<int> next{0};
        std::atomic<bool> enough{false};
        std::vector<std::thread> pool;
        for (int i = 0; i < threads; i++)
            pool.emplace_back([&] { for (int job; !enough && !stop() && (job = next++) < count;) if (!work(job)) enough = true; });
        for (std::thread& t : pool) t.join();
    }

    const Team& team(Rng& rng) const { return teams_[static_cast<size_t>(rng.below(static_cast<int>(teams_.size())))]; }

    Weights current() {
        std::lock_guard<std::mutex> lock(sharing_);
        return best_;
    }

    // ------------------------------------------------ the rounds

    // Search steps per choice. Weights that help a quick search can be useless to a deep one, so don't
    // make this much smaller. A real battle has some 50,000 per guess at the other team.
    static constexpr int kQuizThinking = 2048;

    void rounds() {
        // The code came with other weights than last time, so a new download may hold better ones.
        if (!fs::exists(candidateFile()) && fs::exists(o_.shipped)) {
            const Weights shipped = loadWeights(o_.shipped);
            const std::string seen = o_.folder + "/shipped.txt";
            if (!(shipped == best_) && !(fs::exists(seen) && shipped == loadWeights(seen))) {
                say("The code came with new weights. They take the exam first.");
                exam(0, "shipped", shipped, {}, {});
            }
            if (!stop()) save(seen, shipped, "the last weights from the code that took the exam");
        }
        if (!stop() && fs::exists(candidateFile())) {
            Score score;
            std::ifstream(scoreFile()) >> score.wins >> score.losses >> score.ties;
            say("Finishing the exam that was interrupted at %d won, %d lost.", score.wins, score.losses);
            exam(0, "resumed", loadWeights(candidateFile()), {}, score);
        }
        std::deque<std::vector<Lesson>> practiced;   // the last few rounds
        for (int round = 1; !stop() && (o_.rounds == 0 || round <= o_.rounds); round++) {
            testDroppedIdea(round);
            if (stop()) return;
            practiced.push_back(practice(round));
            if (practiced.size() > 3) practiced.pop_front();
            if (stop()) return;

            std::vector<Lesson> lessons;
            for (const auto& part : practiced) lessons.insert(lessons.end(), part.begin(), part.end());
            {
                std::lock_guard<std::mutex> lock(sharing_);
                lessons.insert(lessons.end(), served_.begin(), served_.end());
            }
            // Learning copies what the games show. Every third round is for the hunter instead,
            // which can find what the lessons cannot.
            const bool hunting = round % 3 == 0;
            Weights idea = learn(lessons, best_, o_.scale);
            say("Learned from %zu positions. Error when predicting winners: %.4f before, %.4f after.", lessons.size(),
                predictionError(lessons, best_, o_.scale), predictionError(lessons, idea, o_.scale));
            if (hunting) idea = hunt();
            if (stop()) return;
            const Score quizzed = quiz(idea, best_);
            if (stop()) return;
            if (hunting && quizzed.rate() > 0.5) keepHunter(idea);
            test(round, hunting ? "hunter" : "learned", idea, quizzed);
        }
    }

    // The hunter has one goal: beat the best version so far, by any means. It starts as a copy, tries
    // many small changes, and keeps moving towards the ones that beat us most ("cross-entropy method").
    Weights hunt() {
        constexpr int kTries = 12, kKeep = 4, kGames = 200, kSteps = 3;
        say("Round of the hunter: looking for a way to beat the best version.");
        Weights center = best_;
        double reach = 1;
        for (int step = 0; step < kSteps && !stop(); step++, reach *= 0.7) {
            std::vector<Weights> tries(kTries, center);
            for (Weights& w : tries)
                for (size_t i = 0; i < kWeights; i++) w.points[i] += reach * (0.25 * std::abs(best_.points[i]) + 3) * (rng_.unit() + rng_.unit() + rng_.unit() - 1.5);
            std::vector<double> wins(kTries, 0);
            std::mutex mutex;
            const uint64_t seed = rng_.next();
            parallel(kTries * kGames, workers_, [&](int job) {
                const int who = job % kTries, game = job / kTries;        // everyone plays the same battles
                const double result = pairGame(tries[static_cast<size_t>(who)], best_, 512, seed, game);
                std::lock_guard<std::mutex> lock(mutex);
                wins[static_cast<size_t>(who)] += result;
                return true;
            });
            std::vector<size_t> order(kTries);
            for (size_t i = 0; i < order.size(); i++) order[i] = i;
            std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return wins[a] > wins[b]; });
            for (size_t i = 0; i < kWeights; i++) {
                center.points[i] = 0;
                for (int k = 0; k < kKeep; k++) center.points[i] += tries[order[static_cast<size_t>(k)]].points[i] / kKeep;
            }
        }
        return center;
    }

    // Practice against the last few hunters teaches the bot to deal with them.
    void keepHunter(const Weights& hunter) {
        hunters_.push_back(hunter);
        if (hunters_.size() > 4) hunters_.erase(hunters_.begin());
        for (size_t i = 0; i < hunters_.size(); i++) save(hunterFile(i), hunters_[i], "beat the best version of its time in the quiz");
    }
    std::string hunterFile(size_t i) const { return o_.folder + "/hunter-" + std::to_string(i + 1) + ".txt"; }

    // Game number `game` between two versions in the simulator. Games come in pairs with the same
    // teams and swapped sides, so neither gets the better team. 1 = `idea` won.
    double pairGame(const Weights& idea, const Weights& against, int thinking, uint64_t seed, int game) const {
        Rng rng(seed + game / 2);
        const Team &a = team(rng), &b = team(rng);
        return game % 2 ? 1 - selfPlay(sim_, a, b, against, idea, thinking, o_.scale, seed + game, nullptr)
                        : selfPlay(sim_, a, b, idea, against, thinking, o_.scale, seed + game, nullptr);
    }

    // Only a good quiz leads to an exam.
    void test(int round, const std::string& kind, const Weights& idea, const Score& quizzed) {
        // Luck alone reaches this mark in about 1 of 20 quizzes.
        const double mark = 0.5 + 1.64 * 0.5 / std::sqrt(quizzed.games());
        say("Round %d, %s idea: won %.1f%% of %d quiz games, needs %.1f%%.", round, kind.c_str(), 100 * quizzed.rate(), quizzed.games(), 100 * mark);
        if (quizzed.rate() < mark) history(round, kind, quizzed, {}, "failed the quiz");
        else exam(round, kind, idea, quizzed, {});
    }

    // Weights from somewhere else, such as human replays, can be tested too: save them as idea.txt.
    void testDroppedIdea(int round) {
        const std::string path = o_.folder + "/idea.txt";
        if (!fs::exists(path)) return;
        try {
            const Weights idea = loadWeights(path);
            say("Found idea.txt. Testing it before the next round.");
            const Score quizzed = quiz(idea, best_);
            if (stop()) return;                               // the file stays, for next time
            fs::rename(path, o_.folder + "/idea-tested.txt");
            test(round, "idea.txt", idea, quizzed);
        } catch (const std::exception& e) {
            say("Cannot use idea.txt: %s", e.what());
            fs::rename(path, o_.folder + "/idea-unreadable.txt");
        }
    }

    // Later rounds think longer about fewer games: fewer lessons, but from better play.
    std::vector<Lesson> practice(int round) {
        const int thinking = 512 << (round % 3), games = o_.practiceGames >> (round % 3);
        say("Round %d: practicing, %d games.", round, games);
        std::vector<Lesson> all;
        std::mutex mutex;
        const uint64_t seed = rng_.next();
        parallel(games, workers_, [&](int game) {
            Rng rng(seed + game);
            const Team &a = team(rng), &b = team(rng);
            std::vector<Lesson> lessons;
            // A third of the games are against a hunter, on either side.
            const bool hunted = !hunters_.empty() && rng.below(3) == 0;
            const Weights& other = hunted ? hunters_[static_cast<size_t>(rng.below(static_cast<int>(hunters_.size())))] : best_;
            const bool swapped = rng.below(2) == 0;
            selfPlay(sim_, a, b, swapped ? other : best_, swapped ? best_ : other, thinking, o_.scale, seed + game, &lessons);
            std::lock_guard<std::mutex> lock(mutex);
            all.insert(all.end(), lessons.begin(), lessons.end());
            practiceGames_++;
            return true;
        });
        saveCount();
        return all;
    }

    Score quiz(const Weights& idea, const Weights& against) {
        Score score;
        std::mutex mutex;
        const uint64_t seed = rng_.next();
        parallel(o_.quizGames, workers_, [&](int game) {
            const double result = pairGame(idea, against, kQuizThinking, seed, game);
            std::lock_guard<std::mutex> lock(mutex);
            score.add(result);
            return true;
        });
        return score;
    }

    // ------------------------------------------------ battles on the server

    std::unique_ptr<NoteTaker> player(const Weights& weights, uint64_t seed) {
        SearchOptions so = o_.search;
        so.milliseconds = o_.milliseconds;
        so.threads = 1;
        so.evalScale = o_.scale;
        so.weights = weights;
        so.seed = seed;
        return std::make_unique<NoteTaker>(makeBot("search", sim_, sets_, so), sim_, sets_, weights, seed);
    }

    // The lessons of one server battle.
    void remember(const std::vector<Lesson>& lessons) {
        std::lock_guard<std::mutex> lock(sharing_);
        serverGames_++;
        saveCount();
        served_.insert(served_.end(), lessons.begin(), lessons.end());
        while (served_.size() > 200000) served_.pop_front();
    }

    // One battle between two versions, on the server. 1 = the idea won.
    double serverGame(const Weights& idea, int game, uint64_t seed) {
        Rng rng(seed + game / 2);
        const Team &a = team(rng), &b = team(rng);
        const bool swapped = game % 2;
        auto first = player(swapped ? best_ : idea, seed + 2 * game), second = player(swapped ? idea : best_, seed + 2 * game + 1);
        // Names must be new for every game and at most 18 characters.
        char tag[12];
        std::snprintf(tag, sizeof tag, "%08x", static_cast<unsigned>((seed ^ static_cast<uint64_t>(game) * 0x9E3779B1u) & 0xffffffffu));
        const std::string firstName = std::string("Learn") + tag + "a", secondName = std::string("Learn") + tag + "b", format(sim_.dex().rules().format);
        Client x(sim_.dex(), first.get(), {o_.host, o_.port}, firstName, format), y(sim_.dex(), second.get(), {o_.host, o_.port}, secondName, format);
        x.login();
        y.login();
        x.setTeam(a);
        y.setTeam(b);
        if (game == 0) x.onStart = [&](const std::string& room) { say("  watch: http://%s:%d/%s", o_.host.c_str(), o_.port, room.c_str()); };
        x.patience = y.patience = 60;
        y.quiet = true;
        std::exception_ptr problem;
        std::thread opponent([&] { try { y.accept(firstName); } catch (...) { problem = std::current_exception(); } });
        BattleRecord record;
        try {
            record = x.challenge(secondName);
        } catch (...) {
            opponent.join();       // it gives up by itself
            throw;
        }
        opponent.join();
        if (problem) std::rethrow_exception(problem);
        std::vector<Lesson> lessons = first->lessons(record.result);
        const std::vector<Lesson> others = second->lessons(1 - record.result);
        lessons.insert(lessons.end(), others.begin(), others.end());
        remember(lessons);
        return swapped ? 1 - record.result : record.result;
    }

    void exam(int round, const std::string& kind, const Weights& idea, const Score& quizzed, Score score) {
        save(candidateFile(), idea, "taking the exam");
        const int battles = std::max(1, workers_ / 2);   // both players think at the same time
        say("Exam on the server: new weights against the best so far, up to %d games, %d at a time.", o_.examGames, battles);
        std::mutex mutex;
        const uint64_t seed = rng_.next();
        int failures = 0;
        parallel(1 << 30, battles, [&](int game) {
            double result = 0;
            std::string problem;
            try { result = serverGame(idea, game, seed); } catch (const std::exception& e) { problem = e.what(); }
            std::unique_lock<std::mutex> lock(mutex);
            if (!problem.empty()) {
                if (failures++ % 20 == 0) say("  A game failed (%s). Is the Showdown server running? Trying again every 15 seconds.", problem.c_str());
                lock.unlock();
                for (int i = 0; i < 15 && !stop(); i++) std::this_thread::sleep_for(seconds(1));
                return true;
            }
            failures = 0;
            if (judge(score) != Verdict::Undecided || score.games() >= o_.examGames) return false;   // decided meanwhile
            score.add(result);
            std::ofstream(scoreFile()) << score.wins << ' ' << score.losses << ' ' << score.ties << '\n';
            if (score.games() % 50 == 0) say("  %d games: won %d, lost %d (%.1f%%).", score.games(), score.wins, score.losses, 100 * score.rate());
            return judge(score) == Verdict::Undecided && score.games() < o_.examGames;
        });
        const Verdict verdict = judge(score);
        if (verdict == Verdict::Undecided && score.games() < o_.examGames) return;   // stopped; the files let us go on later
        if (verdict == Verdict::Better) {
            char comment[200];
            std::snprintf(comment, sizeof comment, "won its exam against the version before it: %d wins, %d losses, %d ties. Learned from %ld practice games and %ld server games",
                          score.wins, score.losses, score.ties, practiceGames_.load(), serverGames_.load());
            save(bestFile(), idea, comment);
            std::lock_guard<std::mutex> lock(sharing_);
            best_ = idea;
        }
        fs::remove(candidateFile());
        fs::remove(scoreFile());
        say("  %s: won %d, lost %d (%.1f%%).", verdict == Verdict::Better ? "PASSED, these weights are the new best" : "Not clearly better, so the old weights stay",
            score.wins, score.losses, 100 * score.rate());
        history(round, kind, quizzed, score, verdict == Verdict::Better ? "new best" : "failed the exam");
    }

    // ------------------------------------------------ battles against another bot

    void playRival() {
        const std::string format(sim_.dex().rules().format);
        Score total;
        bool told = false;
        Rng rng(std::random_device{}());
        while (!stop()) {
            try {
                Client client(sim_.dex(), nullptr, {o_.host, o_.port}, "playboiconnie-T", format);
                client.login();
                client.patience = 30;
                while (!stop()) {
                    const auto bot = player(current(), rng.next());
                    client.setBot(bot.get());
                    client.setTeam(team(rng));
                    const BattleRecord record = client.challenge(o_.rival);
                    told = false;
                    saveGame(o_.logs, sim_.dex(), record, {"training", bot->name(), o_.rival, o_.milliseconds, ""});
                    // Not remembered when it ended because somebody left: that says nothing about the position.
                    if (record.ending != "played") { say("  A game against %s ended by %s, so it does not count.", o_.rival.c_str(), record.ending.c_str()); continue; }
                    remember(bot->lessons(record.result));
                    total.add(record.result);
                    say("  Against %s: %s. %d won, %d lost since the start.", o_.rival.c_str(), record.result == 1 ? "won" : record.result == 0 ? "lost" : "tied",
                        total.wins, total.losses);
                    // Some bots miss a challenge that arrives while they are still leaving the last battle.
                    std::this_thread::sleep_for(seconds(3));
                }
            } catch (const std::exception& e) {
                if (!told) say("  No game against %s: %s. Training goes on, and I keep trying.", o_.rival.c_str(), e.what());
                told = true;
                for (int i = 0; i < 30 && !stop(); i++) std::this_thread::sleep_for(seconds(1));
            }
        }
    }

    const Simulator& sim_;
    const SetPredictor& sets_;
    const std::vector<Team>& teams_;
    const TrainOptions& o_;
    const std::function<bool()>& stopping_;
    Rng rng_;
    int workers_ = 1;
    std::atomic<bool> done_{false};
    std::atomic<long> practiceGames_{0}, serverGames_{0};
    std::mutex printing_, sharing_;     // sharing_ guards best_ and served_ between the two threads
    std::vector<Weights> hunters_;      // versions that beat us, newest last
    Weights best_;                      // only the training thread changes it
    std::deque<Lesson> served_;         // lessons from battles on the server
};

}  // namespace

void train(const Simulator& sim, const SetPredictor& sets, const std::vector<Team>& teams, const TrainOptions& options, const std::function<bool()>& stopping) {
    Trainer(sim, sets, teams, options, stopping).run();
}
