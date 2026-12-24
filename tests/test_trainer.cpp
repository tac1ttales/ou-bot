// Checks the learning maths with lessons whose right answer is known, and that weights
// survive being saved.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "trainer.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

int main(int argc, char** argv) {
    const std::string root = argc > 1 ? argv[1] : ".";
    const Dex dex(root + "/data/gen9");
    const Simulator sim(dex);
    const SetPredictor sets(dex);
    const Weights hand;
    Rng rng(7);

    {   // A made-up world where Stealth Rock costs 40 points instead of 8. Learning must find out.
        Weights truth;
        truth[Weight::StealthRock] = -40;
        std::vector<Lesson> lessons;
        for (int i = 0; i < 40000; i++) {
            Lesson l;
            l.features[static_cast<size_t>(Weight::StealthRock)] = static_cast<float>(rng.below(7) - 3);
            l.features[static_cast<size_t>(Weight::Hp)] = static_cast<float>(rng.unit() * 4 - 2);
            double lead = 0;
            for (size_t k = 0; k < kWeights; k++) lead += truth.points[k] * l.features[k];
            l.result = rng.unit() < 1 / (1 + std::exp(-lead / 90)) ? 1.0f : 0.0f;
            l.heldOut = i % 5 == 0;
            lessons.push_back(l);
        }
        const Weights learned = learn(lessons, hand, 90);
        CHECK(std::abs(learned[Weight::StealthRock] + 40) < 4);
        CHECK(std::abs(learned[Weight::Hp] - 60) < 5);
        CHECK(std::abs(learned[Weight::Yawn] - hand[Weight::Yawn]) < 0.01);   // never seen, so left alone
        CHECK(predictionError(lessons, learned, 90) < predictionError(lessons, hand, 90));
    }
    {   // An exam ends early only when the score is clear.
        CHECK(judge({5, 5, 0}) == Verdict::Undecided);
        CHECK(judge({60, 10, 0}) == Verdict::Better);
        CHECK(judge({400, 400, 0}) == Verdict::NotBetter);
        CHECK(judge({10, 40, 0}) == Verdict::NotBetter);
    }
    {   // Features and points describe the same lead, and swapping the sides turns it around.
        const Team a = sets.randomTeam(rng), b = sets.randomTeam(rng);
        std::vector<Lesson> lessons, again;
        const double result = selfPlay(sim, a, b, hand, hand, 64, 90, 11, &lessons);
        CHECK(selfPlay(sim, a, b, hand, hand, 64, 90, 11, &again) == result);   // the same seed, the same battle
        CHECK(lessons.size() > 5 && lessons.size() == again.size());
        for (const Lesson& l : lessons) CHECK(l.result == static_cast<float>(result));

        State s;
        for (int i = 0; i < 6; i++) { s.sides[0].mons[i] = buildMon(dex, a[i]); s.sides[1].mons[i] = buildMon(dex, b[i]); }
        sim.step(s, Choice::switchTo(0), Choice::switchTo(0), rng);
        s.sides[0].stealthRock = 1;
        s.sides[1].mons[2].hp /= 2;
        const Features f = featuresOf(dex, s, hand);
        double lead = 0;
        for (size_t k = 0; k < kWeights; k++) lead += hand.points[k] * f[k];
        CHECK(std::abs(evaluate(dex, s, hand, 90) - 1 / (1 + std::exp(-lead / 90))) < 1e-5);
        std::swap(s.sides[0], s.sides[1]);
        CHECK(std::abs(evaluate(dex, s, hand, 90) - 1 / (1 + std::exp(lead / 90))) < 1e-5);
    }
    {   // Saving and loading, and a file from before a weight existed.
        const std::string path = (std::filesystem::temp_directory_path() / "oubot_test_weights.txt").string();
        Weights w;
        w[Weight::Faster] = 12.25;
        saveWeights(path, w, "test");
        CHECK(loadWeights(path) == w);
        std::ofstream(path) << "# an old file\nalive 55\n";
        CHECK(loadWeights(path)[Weight::Alive] == 55 && loadWeights(path)[Weight::Hp] == 60);
        std::filesystem::remove(path);
    }
    std::printf(failures ? "%d checks failed\n" : "all trainer checks passed\n", failures);
    return failures != 0;
}
