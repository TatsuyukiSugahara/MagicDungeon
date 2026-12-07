# ============================================================================
#  MagicDungeon(ゲームのルート)
#
#  エンジンはサブモジュール Engine/。ビルド定義の本体は Engine/cmake/AqEngineBuild.cmake で、
#  AQ_GAME_DIR(= Game/)の CMakeLists.txt が Game ターゲットを作る。
#  契約: Engine/設計書/リポジトリ分離設計.md §4.2
#
#  生成例:
#    cmake --preset windows-vs2026
#    cmake --build build/windows-vs2026 --config Debug --target Game
#  Windows では先に MagicDungeon.sln をビルドして Bullet の .lib を作る(README.md)。
# ============================================================================
cmake_minimum_required(VERSION 3.21)

project(MagicDungeon LANGUAGES C CXX)

set(AQ_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Engine")
set(AQ_GAME_DIR   "${CMAKE_CURRENT_SOURCE_DIR}/Game")
include("${AQ_ENGINE_DIR}/cmake/AqEngineBuild.cmake")

# ルールの自己テスト(CMake 専用。Android / iOS では実行ファイルを直接叩けないので作らない)
if(NOT ANDROID AND NOT IOS AND NOT AQ_BUILD_EDITOR)
	add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/Tools/MagicDungeonTest" Tools/MagicDungeonTest)
endif()
