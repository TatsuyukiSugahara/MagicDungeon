# ----------------------------------------------------------------------------
#  MagicDungeonTest — ルール関数とデータ読み込みの自己テスト(05_実装フェーズ計画.md のテスト方針)
#
#  Game/Application/Rules/*.cpp と Data/*.cpp を直接コンパイルして、画面を作らずに試す。
#  `--selftest` で全項目を走らせ、失敗が 1 つでもあれば 0 以外で終わる。
#  `--game-dir <Game のパス>` で Game/ の場所を変えられる(既定はビルドで埋め込んだ絶対パス)。
#
#  Rules/*.cpp と Data/*.cpp は先頭で stdafx.h を include するが、ゲームの stdafx.h は ECS や UI を引くので、
#  ここでは Shim/stdafx.h(標準ライブラリだけ)を include パスの先頭に置いて差し替える。
#  JSON の読み込みは Engine の Util/SimpleJson.cpp(aq.h を include する)が要るので、aqEngine ごとリンクする
#  (Engine/Tools/ReflectionTest と同じ方法)。
#
#  CMake 専用。vcxproj は用意していない。
# ----------------------------------------------------------------------------
set(MD_APP_DIR "${AQ_GAME_DIR}/Application")

add_executable(MagicDungeonTest
	"${CMAKE_CURRENT_SOURCE_DIR}/Main.cpp"
	"${MD_APP_DIR}/Rules/Attribute.cpp"
	"${MD_APP_DIR}/Rules/Combat.cpp"
	"${MD_APP_DIR}/Rules/Dodge.cpp"
	"${MD_APP_DIR}/Rules/GridCollision.cpp"
	"${MD_APP_DIR}/Rules/Growth.cpp"
	"${MD_APP_DIR}/Rules/Magic.cpp"
	"${MD_APP_DIR}/Rules/Reachability.cpp"
	"${MD_APP_DIR}/Data/AttributeTable.cpp"
	"${MD_APP_DIR}/Data/DungeonData.cpp"
	"${MD_APP_DIR}/Data/EnemyTable.cpp"
	"${MD_APP_DIR}/Data/FxDef.cpp"
	"${MD_APP_DIR}/Data/GrowthTable.cpp"
	"${MD_APP_DIR}/Data/MagicTable.cpp")

target_link_libraries(MagicDungeonTest PRIVATE aqEngine)

target_include_directories(MagicDungeonTest PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/Shim"
	"${MD_APP_DIR}/Rules"
	"${MD_APP_DIR}/Data"
	"${AQ_GAME_DIR}/Application"
	"${AQ_ENGINE_DIR}/aqEngine")

target_compile_definitions(MagicDungeonTest PRIVATE
	MAGICDUNGEON_TEST_GAME_DIR="${AQ_GAME_DIR}")

aq_apply_common_compile_options(MagicDungeonTest)

set_target_properties(MagicDungeonTest PROPERTIES FOLDER "Tools")
