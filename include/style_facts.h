// What strong team styles are worth in a position: weather, terrains, Regenerator, stall, hazard stack, screens and more.
//
// Each of these styles wins by an advantage that doesn't show in the HP bars. Rain with four turns left is
// good for whoever has more Pokemon that profit from it. A Regenerator Pokemon at half HP is hardly hurt.
// This works out once per decision who profits from what, and then answers quickly for every position.
#pragma once
#include <array>

#include "state.h"

class StyleFacts {
public:
    enum Fact {
        WeatherGain, WeatherTurns, TerrainGain, TerrainTurns,   // living Pokemon that profit now, and the same times the turns left
        WeatherReturns, TerrainReturns,                         // the same for a weather or terrain that a living Pokemon could bring
        RegeneratorAlive, RegeneratorHurt, HealerAlive, HealerHurt,   // how many, and the HP they are missing
        HazardsStay,                                            // hazards on our side, and nobody left to remove them
        BootsHelp,                                              // Heavy-Duty Boots while hazards are there or can come
        ScreensForSetup,                                        // turns of screens, times the partners that raise their stats
        WebHelps,                                               // foes that ours outspeed only because of Sticky Web
        Count
    };
    using Facts = std::array<float, Count>;

    StyleFacts() = default;
    StyleFacts(const Dex& dex, const State& start);
    std::array<Facts, 2> look(const State& s) const;

    // What this Pokemon brings when it comes in, or with a move. None = nothing.
    static Weather weatherFrom(const Dex& dex, const Mon& m);
    static Terrain terrainFrom(const Dex& dex, const Mon& m);

private:
    struct Traits {
        std::array<float, 7> weather{};     // by Weather: above 0 when it profits, below 0 when it suffers
        std::array<float, 5> terrain{};
        Weather bringsWeather = Weather::None;
        Terrain bringsTerrain = Terrain::None;
        bool regenerator = false, heals = false, removes = false, setsHazards = false, setsUp = false, grounded = true;
        float speed = 0;
    };
    std::array<std::array<Traits, 6>, 2> traits_{};
};
