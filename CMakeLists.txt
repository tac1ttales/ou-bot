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
  src/json.cpp src/dex.cpp src/damage.cpp src/simulator.cpp src/search.cpp
  src/set_predictor.cpp src/battle_view.cpp src/bots.cpp src/teams.cpp
  src/connection.cpp src/websocket.cpp src/login.cpp src/battle_room.cpp
  src/client.cpp src/game_data.cpp src/opponent_memory.cpp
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
add_library(meta_core STATIC src/meta.cpp src/teambuilder.cpp src/own_teams.cpp)
target_link_libraries(meta_core PUBLIC oubot_core)

add_executable(oubot src/main.cpp)
target_link_libraries(oubot PRIVATE meta_core)
# Suggests moves from pasted battle text. See docs/advisor.md.
add_executable(advisor src/advisor_main.cpp)
target_link_libraries(advisor PRIVATE oubot_core)
add_executable(metatool src/meta_main.cpp)
target_link_libraries(metatool PRIVATE meta_core)

enable_testing()
foreach(name damage simulator champions battle_room memory advisor)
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
