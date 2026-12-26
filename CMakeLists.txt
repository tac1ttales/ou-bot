cmake_minimum_required(VERSION 3.16)
project(oubot LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# The search is many times slower without optimisation, so default to Release.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

add_library(oubot_core STATIC
  src/json.cpp src/dex.cpp src/damage.cpp src/simulator.cpp
  src/evaluation.cpp src/network.cpp src/move_network.cpp src/game_plan.cpp src/search.cpp src/mastery.cpp src/lessons.cpp src/pace.cpp src/settings.cpp
  src/set_predictor.cpp src/damage_clues.cpp src/outcome_clues.cpp src/playstyle.cpp src/synergy.cpp src/frameworks.cpp src/human_model.cpp src/reply_model.cpp src/habit_model.cpp src/expectation.cpp src/replay_reader.cpp src/battle_view.cpp src/surprises.cpp src/bots.cpp src/teams.cpp
  src/connection.cpp src/websocket.cpp src/login.cpp src/account.cpp src/battle_room.cpp src/click_delay.cpp
  src/client.cpp src/game_data.cpp src/running_games.cpp src/opponent_memory.cpp
  src/play_reader.cpp src/skill.cpp
  src/log_reader.cpp src/advisor.cpp)
target_include_directories(oubot_core PUBLIC include)
target_link_libraries(oubot_core PUBLIC Threads::Threads)
# Only the public server needs encryption, so the bot also builds without OpenSSL.
find_package(OpenSSL)
if(OPENSSL_FOUND)
  target_compile_definitions(oubot_core PRIVATE OUBOT_TLS)
  target_link_libraries(oubot_core PUBLIC OpenSSL::SSL)
else()
  message(STATUS "No OpenSSL: local battles work, the public server does not (sudo apt install libssl-dev)")
endif()
if(WIN32)
  target_link_libraries(oubot_core PUBLIC ws2_32)
endif()
if(MSVC)
  target_compile_options(oubot_core PUBLIC /W3)
else()
  target_compile_options(oubot_core PUBLIC -Wall -Wextra)
endif()


# The metagame tool: usage report and team generator. See docs/meta-teams.md.
add_library(meta_core STATIC src/meta.cpp src/style_stats.cpp src/teambuilder.cpp src/own_teams.cpp src/team_pool.cpp src/masters.cpp src/trainer.cpp src/network_trainer.cpp src/learn.cpp src/framework_learner.cpp src/tera_types.cpp src/mistakes.cpp)
target_link_libraries(meta_core PUBLIC oubot_core)

add_executable(oubot src/main.cpp)
target_link_libraries(oubot PRIVATE meta_core)
# Suggests moves from pasted battle text. See docs/advisor.md.
add_executable(advisor src/advisor_main.cpp)
target_link_libraries(advisor PRIVATE oubot_core)
add_executable(metatool src/meta_main.cpp)
target_link_libraries(metatool PRIVATE meta_core)

# Trains and tests the neural network. See docs/network.md.
add_executable(nettool src/network_main.cpp)
target_link_libraries(nettool PRIVATE meta_core)

enable_testing()
foreach(name damage damage_clues surprises simulator game_plan champions battle_room memory skill secrets advisor guesses frameworks running_games)
  add_executable(test_${name} tests/test_${name}.cpp)
  target_link_libraries(test_${name} PRIVATE oubot_core)
  add_test(NAME ${name} COMMAND test_${name} ${CMAKE_SOURCE_DIR})
endforeach()
add_test(NAME champions_damage COMMAND test_damage ${CMAKE_SOURCE_DIR} gen9championsou)
add_executable(test_rules tests/test_rules.cpp)
target_link_libraries(test_rules PRIVATE oubot_core)
add_test(NAME rules COMMAND test_rules ${CMAKE_SOURCE_DIR}/tests/rules_fixture.txt)
add_executable(test_meta tests/test_meta.cpp)
target_link_libraries(test_meta PRIVATE meta_core)
add_test(NAME meta COMMAND test_meta ${CMAKE_SOURCE_DIR})
add_executable(test_pool tests/test_pool.cpp)
target_link_libraries(test_pool PRIVATE meta_core)
add_test(NAME pool COMMAND test_pool ${CMAKE_SOURCE_DIR})
add_executable(test_synergy tests/test_synergy.cpp)
target_link_libraries(test_synergy PRIVATE meta_core)
add_test(NAME synergy COMMAND test_synergy ${CMAKE_SOURCE_DIR})
add_executable(test_replays tests/test_replays.cpp)
target_link_libraries(test_replays PRIVATE meta_core)
add_test(NAME replays COMMAND test_replays ${CMAKE_SOURCE_DIR})
add_executable(test_trainer tests/test_trainer.cpp)
target_link_libraries(test_trainer PRIVATE meta_core)
add_test(NAME trainer COMMAND test_trainer ${CMAKE_SOURCE_DIR})
add_executable(test_pace tests/test_pace.cpp)
target_link_libraries(test_pace PRIVATE oubot_core)
add_test(NAME pace COMMAND test_pace ${CMAKE_SOURCE_DIR})
add_executable(test_click_delay tests/test_click_delay.cpp)
target_link_libraries(test_click_delay PRIVATE oubot_core)
add_test(NAME click_delay COMMAND test_click_delay ${CMAKE_SOURCE_DIR})
add_executable(test_mastery tests/test_mastery.cpp)
target_link_libraries(test_mastery PRIVATE oubot_core)
add_test(NAME mastery COMMAND test_mastery ${CMAKE_SOURCE_DIR})
add_executable(test_masters tests/test_masters.cpp)
target_link_libraries(test_masters PRIVATE meta_core)
add_test(NAME masters COMMAND test_masters ${CMAKE_SOURCE_DIR})
add_executable(test_network tests/test_network.cpp)
target_link_libraries(test_network PRIVATE meta_core)
add_test(NAME network COMMAND test_network ${CMAKE_SOURCE_DIR})
# The same turns as in the real Pokemon Showdown. It has loaded dice, so it compiles its own copy of the simulator.
add_executable(test_turns tests/test_turns.cpp src/json.cpp src/dex.cpp src/damage.cpp src/simulator.cpp src/set_predictor.cpp src/playstyle.cpp)
target_include_directories(test_turns PRIVATE include)
target_compile_definitions(test_turns PRIVATE OUBOT_FIXED_DICE)
add_test(NAME turns COMMAND test_turns ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests/turns.jsonl 100)
# The same for everything about touching the ground: Roost, Levitate, Air Balloon, Gravity and so on (scripts/ground_cases.js).
add_test(NAME ground_turns COMMAND test_turns ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests/ground_turns.jsonl 100)
# The bot reads real battle messages, and must know the true position afterwards.
add_executable(test_views tests/test_views.cpp)
target_link_libraries(test_views PRIVATE oubot_core)
add_test(NAME views COMMAND test_views ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests/views.jsonl 99)
add_test(NAME ground_views COMMAND test_views ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/tests/ground_views.jsonl 100)
