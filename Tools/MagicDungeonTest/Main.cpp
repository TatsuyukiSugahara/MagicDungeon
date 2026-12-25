// MagicDungeonTest — ルール関数とデータ読み込みの自己テスト。使い方は CMakeLists.txt。
#include "Combat.h"
#include "Dodge.h"
#include "GridCollision.h"
#include "EnemyTable.h"
#include "GrowthTable.h"
#include "Growth.h"
#include "Magic.h"
#include "Attribute.h"
#include "Reachability.h"
#include "AttributeTable.h"
#include "MagicTable.h"
#include "DungeonData.h"
#include "Types.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <string>
#include <vector>

using namespace app::md;

namespace
{
	int32_t g_checkCount = 0;
	int32_t g_failCount  = 0;

	void Report(const bool ok, const char* expr, const int32_t line)
	{
		++g_checkCount;
		if (!ok)
		{
			++g_failCount;
			std::printf("  FAIL (Main.cpp:%d): %s\n", line, expr);
		}
	}

#define CHECK(expr) Report((expr), #expr, __LINE__)

	bool Near(const float a, const float b, const float tol = 1.0e-3f) { return std::fabs(a - b) <= tol; }

	void Section(const char* name) { std::printf("[%s]\n", name); }

	std::string g_gameDir = MAGICDUNGEON_TEST_GAME_DIR;
}


// ---- T1 ダメージ式 --------------------------------------------------------
static void TestDamage()
{
	Section("T1 ダメージ式");
	// 物理 = max(1, floor(攻撃 - 防御 / 2))
	CHECK(rules::CalcMeleeDamage(8.0f, 10.0f) == 3);
	CHECK(rules::CalcMeleeDamage(8.0f, 0.0f) == 8);
	CHECK(rules::CalcMeleeDamage(8.0f, 11.0f) == 2);   // 8 - 5.5 = 2.5 → 2(切り捨て)
	CHECK(rules::CalcMeleeDamage(8.0f, 14.0f) == 1);   // ちょうど 1
	CHECK(rules::CalcMeleeDamage(8.0f, 15.0f) == 1);   // 0.5 → 0 → 下限 1
	CHECK(rules::CalcMeleeDamage(8.0f, 16.0f) == 1);   // 0 → 下限
	CHECK(rules::CalcMeleeDamage(8.0f, 20.0f) == 1);   // 負 → 下限

	// 魔法 = max(1, floor(power * 魔力 / 10 - 防御 / 4))
	CHECK(rules::CalcMagicDamage(12.0f, 10.0f, 0.0f) == 12);
	CHECK(rules::CalcMagicDamage(12.0f, 10.0f, 40.0f) == 2);
	CHECK(rules::CalcMagicDamage(12.0f, 10.0f, 44.0f) == 1);    // ちょうど 1
	CHECK(rules::CalcMagicDamage(12.0f, 10.0f, 47.0f) == 1);    // 0.25 → 0 → 下限
	CHECK(rules::CalcMagicDamage(12.0f, 10.0f, 100.0f) == 1);
	CHECK(rules::CalcMagicDamage(12.0f, 10.0f, 2.0f) == 11);    // 12 - 0.5 = 11.5 → 11

	// 敵の攻撃 = max(1, floor(攻撃 - 防御 / 2))
	CHECK(rules::CalcEnemyDamage(6.0f, 4.0f) == 4);
	CHECK(rules::CalcEnemyDamage(6.0f, 5.0f) == 3);    // 3.5 → 3
	CHECK(rules::CalcEnemyDamage(6.0f, 10.0f) == 1);   // ちょうど 1
	CHECK(rules::CalcEnemyDamage(6.0f, 12.0f) == 1);
	CHECK(rules::CalcEnemyDamage(6.0f, 20.0f) == 1);
}


// ---- T2 扇と円 ------------------------------------------------------------
static void TestFan()
{
	Section("T2 扇と円");
	const float PI = 3.14159265358979323846f;
	const float deg = PI / 180.0f;

	// 扇: 中心 (0,0)・向き +Z(yaw 0)・半径 1.6・全幅 100°。角度 a[度] で距離 d の位置に半径 r の円を置く
	auto fan = [&](const float yawDeg, const float aDeg, const float d, const float r)
	{
		const float a = yawDeg + aDeg;
		return rules::IsCircleInFan(0.0f, 0.0f, yawDeg * deg, 1.6f, 100.0f, std::sin(a * deg) * d, std::cos(a * deg) * d, r);
	};

	// 角度の境目(中心判定。半径 0.2 の円)
	CHECK(fan(0.0f, 0.0f, 1.0f, 0.2f));
	CHECK(fan(0.0f, 49.0f, 1.0f, 0.2f));
	CHECK(fan(0.0f, 50.0f, 1.0f, 0.2f));      // ちょうど 50°は当たる
	CHECK(!fan(0.0f, 50.5f, 1.0f, 0.2f));
	CHECK(fan(0.0f, -50.0f, 1.0f, 0.2f));
	CHECK(!fan(0.0f, -50.5f, 1.0f, 0.2f));
	CHECK(!fan(0.0f, 90.0f, 1.0f, 0.2f));
	CHECK(!fan(0.0f, 180.0f, 1.0f, 0.2f));    // 後ろ
	CHECK(!fan(0.0f, 180.0f, 0.5f, 0.2f));    // 後ろ(近くても)
	// 向きを変えても同じ(yaw 135°)
	CHECK(fan(135.0f, 50.0f, 1.0f, 0.2f));
	CHECK(!fan(135.0f, 50.5f, 1.0f, 0.2f));
	CHECK(fan(135.0f, -50.0f, 1.0f, 0.2f));
	CHECK(!fan(135.0f, 180.0f, 1.0f, 0.2f));
	// 円の大きさは角度に効かない(大きい円でも中心が扇の外なら外れる)
	CHECK(!fan(0.0f, 60.0f, 1.0f, 0.5f));

	// 距離の境目(range 1.6 + targetRadius)
	CHECK(fan(0.0f, 0.0f, 1.6f, 0.0f));
	CHECK(fan(0.0f, 0.0f, 2.1f, 0.5f));       // 1.6 + 0.5 ちょうど
	CHECK(!fan(0.0f, 0.0f, 2.2f, 0.5f));
	CHECK(fan(0.0f, 0.0f, 1.9f, 0.5f));
	CHECK(!fan(0.0f, 0.0f, 1.7f, 0.0f));
	CHECK(rules::IsCircleInFan(1.0f, 2.0f, 0.0f, 1.6f, 100.0f, 1.0f, 3.0f, 0.2f));    // 中心がずれていても相対で判定
	CHECK(!rules::IsCircleInFan(1.0f, 2.0f, 0.0f, 1.6f, 100.0f, 1.0f, 1.0f, 0.2f));   // 後ろ

	// 重なっているとき(距離 <= 半径)は向きに関係なく当たる
	CHECK(fan(0.0f, 180.0f, 0.3f, 0.5f));
	CHECK(fan(0.0f, 90.0f, 0.5f, 0.5f));      // 距離 = 半径ちょうど
	CHECK(!fan(0.0f, 180.0f, 0.6f, 0.5f));    // 半径の外で後ろ
	CHECK(rules::IsCircleInFan(0.0f, 0.0f, 0.0f, 1.6f, 100.0f, 0.0f, 0.0f, 0.1f));    // 同じ位置

	// 重なりの例外を使わないとき(敵の扇の攻撃。09 §16.3.1)は、近くても向きを見る
	auto strict = [&](const float aDeg, const float d)
	{
		return rules::IsCircleInFan(0.0f, 0.0f, 0.0f, 1.3f, 90.0f, std::sin(aDeg * deg) * d, std::cos(aDeg * deg) * d, 0.4f, false);
	};
	for (const float d : { 0.3f, 0.5f })
	{
		CHECK(!strict(180.0f, d) && !strict(90.0f, d) && !strict(-90.0f, d));
		CHECK(strict(0.0f, d) && strict(44.0f, d) && !strict(46.0f, d));
	}
	CHECK(strict(0.0f, 1.7f) && !strict(0.0f, 1.71f));

	// IsCircleOverlap
	CHECK(rules::IsCircleOverlap(0.0f, 0.0f, 0.5f, 1.0f, 0.0f, 0.5f));    // ちょうど接する
	CHECK(!rules::IsCircleOverlap(0.0f, 0.0f, 0.5f, 1.01f, 0.0f, 0.5f));  // 離れる
	CHECK(rules::IsCircleOverlap(0.0f, 0.0f, 0.5f, 0.99f, 0.0f, 0.5f));   // 重なる
	CHECK(rules::IsCircleOverlap(0.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.1f));    // 同じ中心
	CHECK(rules::IsCircleOverlap(0.0f, 0.0f, 0.3f, 0.0f, 0.4f, 0.1f));    // Z 方向で接する
	CHECK(!rules::IsCircleOverlap(0.0f, 0.0f, 0.3f, 0.0f, 0.5f, 0.1f));
	CHECK(rules::IsCircleOverlap(0.0f, 0.0f, 1.0f, 0.6f, 0.8f, 0.0f));    // 斜め: 距離 1.0 = 半径和
	CHECK(!rules::IsCircleOverlap(0.0f, 0.0f, 1.0f, 0.7f, 0.8f, 0.0f));
}


// ---- T3 円とマス目 --------------------------------------------------------
namespace
{
	/** 文字列の地図('#' が壁)から GridMap を作る */
	struct TestGrid
	{
		std::vector<uint8_t> cells;
		rules::GridMap       map;

		explicit TestGrid(const std::vector<std::string>& rows)
		{
			map.height   = static_cast<int32_t>(rows.size());
			map.width    = static_cast<int32_t>(rows[0].size());
			map.tileSize = 1.0f;
			for (const auto& row : rows)
			{
				for (const char c : row) { cells.push_back(c == '#' ? 1 : 0); }
			}
			map.blocked = cells.data();
		}
	};

	/** 円が通れないマスに入り込んでいないか(円の中心から壁のマスまでの最近点が半径以上) */
	bool IsClear(const rules::GridMap& grid, const float x, const float z, const float radius)
	{
		for (int32_t cz = 0; cz < grid.height; ++cz)
		{
			for (int32_t cx = 0; cx < grid.width; ++cx)
			{
				if (!grid.IsBlocked(cx, cz)) { continue; }
				const float nx = std::fmax(static_cast<float>(cx), std::fmin(x, static_cast<float>(cx + 1)));
				const float nz = std::fmax(static_cast<float>(cz), std::fmin(z, static_cast<float>(cz + 1)));
				const float d  = std::sqrt((x - nx) * (x - nx) + (z - nz) * (z - nz));
				if (d < radius - 1.0e-3f) { return false; }
			}
		}
		return true;
	}
}

static void TestGridCollision()
{
	Section("T3 円とマス目の押し戻し");
	const float R = 0.4f;

	// 動かさなければ動かない / 空きマスは素通り
	{
		TestGrid g({ "#####", "#...#", "#...#", "#...#", "#####" });
		const auto r = rules::ResolveCircleVsGrid(g.map, 2.5f, 2.5f, 0.2f, -0.1f, R);
		CHECK(Near(r.x, 2.7f) && Near(r.z, 2.4f) && !r.hitX && !r.hitZ);
	}

	// 角に斜めに入る: 壁のマス (2,2) の角 (2,2) へ斜めに動いても壁に入らない(どちらかの軸で滑る)
	{
		TestGrid g({ "#####", "#...#", "#.#.#", "#...#", "#####" });
		const auto r = rules::ResolveCircleVsGrid(g.map, 1.5f, 1.5f, 0.4f, 0.4f, R);
		CHECK(IsClear(g.map, r.x, r.z, R));
		CHECK(r.hitX || r.hitZ);
		CHECK(r.x > 1.5f && r.z > 1.5f);   // 滑って進んでいる
		// 4 つの角すべて・さらに大きく動かしても入らない
		const float dirs[4][2] = { { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
		const float starts[4][2] = { { 1.5f, 1.5f }, { 1.5f, 3.5f }, { 3.5f, 1.5f }, { 3.5f, 3.5f } };
		for (int32_t i = 0; i < 4; ++i)
		{
			const auto q = rules::ResolveCircleVsGrid(g.map, starts[i][0], starts[i][1], dirs[i][0] * 0.4f, dirs[i][1] * 0.4f, R);
			CHECK(IsClear(g.map, q.x, q.z, R));
			const auto q2 = rules::ResolveCircleVsGrid(g.map, starts[i][0], starts[i][1], dirs[i][0] * 1.0f, dirs[i][1] * 1.0f, R);
			CHECK(IsClear(g.map, q2.x, q2.z, R));
		}
	}

	// 2 マス幅の壁の境目: 壁 (2,4)(3,4)。境目 x = 3.0 から +Z へ動いても壁に入らず、手前で止まる
	{
		TestGrid w({ "######", "#....#", "#....#", "#....#", "#.##.#", "######" });
		const auto r = rules::ResolveCircleVsGrid(w.map, 3.0f, 3.5f, 0.0f, 0.5f, R);
		CHECK(Near(r.z, 4.0f - R) && Near(r.x, 3.0f) && r.hitZ);
		CHECK(IsClear(w.map, r.x, r.z, R));
		// 壁の面に沿って境目をまたいで滑る: z を押し付けたまま x 方向へ動く
		const auto s = rules::ResolveCircleVsGrid(w.map, 2.5f, 3.6f, 1.0f, 0.1f, R);
		CHECK(Near(s.x, 3.5f) && Near(s.z, 4.0f - R) && !s.hitX);
		CHECK(IsClear(w.map, s.x, s.z, R));
	}

	// 1 回の移動が半径を超えてもすり抜けない(壁 1 マス・移動は半径の 10 倍)
	{
		TestGrid g({ "#########", "#...#...#", "#########" });
		const auto r = rules::ResolveCircleVsGrid(g.map, 1.5f, 1.5f, 4.0f, 0.0f, R);
		CHECK(Near(r.x, 4.0f - R) && r.hitX);
		const auto l = rules::ResolveCircleVsGrid(g.map, 7.5f, 1.5f, -4.0f, 0.0f, R);
		CHECK(Near(l.x, 5.0f + R) && l.hitX);
		// 外周の壁も越えない
		const auto o = rules::ResolveCircleVsGrid(g.map, 1.5f, 1.5f, -10.0f, 0.0f, R);
		CHECK(Near(o.x, 1.0f + R));
	}

	// 壁に沿って滑る: 壁の列 x=4 へ斜めに押し付けると、X は止まり Z は進む
	{
		TestGrid g({ "#####", "#...#", "#...#", "#...#", "#...#", "#####" });
		const auto r = rules::ResolveCircleVsGrid(g.map, 3.5f, 1.5f, 0.3f, 0.3f, R);
		CHECK(Near(r.x, 4.0f - R) && Near(r.z, 1.8f) && r.hitX && !r.hitZ);
		// 壁に接したまま長く沿って動く
		const auto s = rules::ResolveCircleVsGrid(g.map, 3.6f, 1.5f, 0.5f, 2.0f, R);
		CHECK(Near(s.x, 3.6f) && Near(s.z, 3.5f));
	}
}


// ---- データ読み込み -------------------------------------------------------
namespace
{
	std::string DataPath(const char* name) { return g_gameDir + "/Assets/MagicDungeon/Data/" + name; }

	std::string WriteTemp(const char* fileName, const std::string& text)
	{
		const auto dir = std::filesystem::temp_directory_path() / "MagicDungeonTest";
		std::filesystem::create_directories(dir);
		const auto path = (dir / fileName).string();
		std::ofstream(path, std::ios::binary) << text;
		return path;
	}

	/** 壊した Enemy.json の本文(1 種類だけ入れる。変更する項目は引数で差し替える) */
	std::string EnemyJson(const std::string& fields)
	{
		return "{ \"enemies\": [ { " + fields + " } ] }";
	}

	const char* const GOOD_FIELDS =
		"\"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"hp\": 10, \"attack\": 5, \"defense\": 1, \"exp\": 3, "
		"\"moveSpeed\": 2.0, \"sightRange\": 6.0, \"shape\": \"Sphere\", \"scale\": 0.8";

	bool EnemyFails(const std::string& json, const char* expectInError)
	{
		EnemyTable t;
		std::string error;
		const bool ok = LoadEnemyTable(WriteTemp("bad_enemy.json", json), t, error);
		if (ok) { return false; }
		if (error.find(expectInError) == std::string::npos) { std::printf("    エラー文に '%s' が無い: %s\n", expectInError, error.c_str()); return false; }
		return true;
	}

	bool LoadsEnemyOk(const std::string& json)
	{
		EnemyTable t;
		std::string error;
		const bool ok = LoadEnemyTable(WriteTemp("ok_enemy.json", json), t, error);
		if (!ok) { std::printf("    読み込み失敗: %s\n", error.c_str()); }
		return ok;
	}

	bool GrowthFails(const std::string& json, const char* expectInError)
	{
		GrowthTable t;
		std::string error;
		const bool ok = LoadGrowthTable(WriteTemp("bad_growth.json", json), t, error);
		if (ok) { return false; }
		if (error.find(expectInError) == std::string::npos) { std::printf("    エラー文に '%s' が無い: %s\n", expectInError, error.c_str()); return false; }
		return true;
	}

	const char* const GOOD_GROWTH_TAIL =
		"\"melee\": { \"range\": 1.6, \"angle\": 100.0, \"cooldown\": 0.45 }, \"invincibleTime\": 0.8, \"radius\": 0.4 }";
}

static void TestEnemyTable()
{
	Section("Enemy.json");
	EnemyTable t;
	std::string error;
	const bool ok = LoadEnemyTable(DataPath("Enemy.json"), t, error);
	if (!ok) { std::printf("  エラー: %s\n", error.c_str()); }
	CHECK(ok);
	CHECK(t.enemies.size() == 7);

	struct Row { const char* id; const char* attr; float hp, atk, def, exp, speed, sight; const char* shape; float scale; };
	static const Row ROWS[] = {
		{ "Slime", "None", 12, 6, 0, 5, 2.0f, 6, "Sphere", 0.8f },
		{ "IceGolem", "Ice", 30, 10, 4, 12, 1.6f, 6, "Box", 1.2f },
		{ "FireImp", "Fire", 25, 12, 2, 15, 3.0f, 7, "Sphere", 0.7f },
		{ "WindBird", "Wind", 20, 8, 2, 10, 3.5f, 8, "Sphere", 0.6f },
		{ "ThunderBeast", "Thunder", 32, 12, 3, 18, 2.8f, 7, "Box", 1.0f },
		{ "LightWisp", "Light", 28, 10, 3, 15, 2.2f, 7, "Sphere", 0.6f },
		{ "DarkKnight", "Dark", 45, 14, 6, 25, 1.8f, 6, "Box", 1.4f },
	};
	for (const Row& r : ROWS)
	{
		const EnemyDef* e = t.Find(r.id);
		CHECK(e != nullptr);
		if (e == nullptr) { continue; }
		CHECK(e->attribute == r.attr);
		CHECK(Near(e->hp, r.hp) && Near(e->attack, r.atk) && Near(e->defense, r.def) && Near(e->exp, r.exp));
		CHECK(Near(e->moveSpeed, r.speed) && Near(e->sightRange, r.sight));
		CHECK(e->shape == r.shape && Near(e->scale, r.scale));
		CHECK(Near(e->radius, r.scale * 0.5f));
		CHECK(Near(e->attackCooldown, 1.2f) && Near(e->staggerTime, 0.4f));
		CHECK(!e->attacks.empty() && e->attacks.size() <= MAX_ENEMY_ATTACK_COUNT);
		// 攻撃が 1 つの敵は、円・1.0 m。予備動作と隙はアイスゴーレムだけ長い(09 §15)。ダークナイトは 3 つ(09 §16)
		const bool heavy = (e->id == "IceGolem");
		if (e->id == "DarkKnight") {
			CHECK(e->attacks.size() == 3 && e->unflinching);
			continue;
		}
		CHECK(e->attacks.size() == 1 && !e->unflinching);
		CHECK(!e->attacks[0].IsFan() && Near(e->attacks[0].range, 1.0f) && Near(e->attacks[0].power, 1.0f));
		CHECK(Near(e->attacks[0].windup, heavy ? 0.7f : 0.5f) && Near(e->attacks[0].recovery, heavy ? 0.5f : 0.0f));
	}
	CHECK(t.Find("Nothing") == nullptr);

	// 省略した項目は既定値(radius は scale × 0.5)
	{
		EnemyTable m;
		CHECK(LoadEnemyTable(WriteTemp("min_enemy.json", EnemyJson(GOOD_FIELDS)), m, error));
		CHECK(m.enemies.size() == 1 && Near(m.enemies[0].radius, 0.4f) && m.enemies[0].attacks.size() == 1 && Near(m.enemies[0].attacks[0].range, 1.0f) && Near(m.enemies[0].staggerTime, 0.4f));
	}

	// 壊した入力
	const std::string good = GOOD_FIELDS;
	CHECK(EnemyFails("{ }", "enemies"));
	CHECK(EnemyFails("{ \"enemies\": {} }", "enemies"));
	CHECK(EnemyFails("これは JSON ではない", "ファイル全体"));
	CHECK(EnemyFails(EnemyJson(good.substr(good.find("\"name\"")) ), "id"));                       // id なし
	CHECK(EnemyFails(EnemyJson("\"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"hp\": 10, \"attack\": 5, \"defense\": 1, \"exp\": 3, \"moveSpeed\": 2.0, \"sightRange\": 6.0, \"shape\": \"Sphere\""), "scale"));  // 必須なし
	CHECK(EnemyFails(EnemyJson("\"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"attack\": 5, \"defense\": 1, \"exp\": 3, \"moveSpeed\": 2.0, \"sightRange\": 6.0, \"shape\": \"Sphere\", \"scale\": 0.8"), "hp"));
	CHECK(EnemyFails(EnemyJson("\"id\": \"A\", \"name\": \"a\", \"attribute\": \"Water\", \"hp\": 10, \"attack\": 5, \"defense\": 1, \"exp\": 3, \"moveSpeed\": 2.0, \"sightRange\": 6.0, \"shape\": \"Sphere\", \"scale\": 0.8"), "Water"));   // 未知の属性
	CHECK(EnemyFails("{ \"enemies\": [ { " + good + " }, { " + good + " } ] }", "重複"));          // id 重複
	CHECK(EnemyFails(EnemyJson("\"id\": \"\", \"name\": \"a\", \"attribute\": \"Fire\", \"hp\": 10, \"attack\": 5, \"defense\": 1, \"exp\": 3, \"moveSpeed\": 2.0, \"sightRange\": 6.0, \"shape\": \"Sphere\", \"scale\": 0.8"), "id"));
	CHECK(EnemyFails(EnemyJson("\"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"hp\": -5, \"attack\": 5, \"defense\": 1, \"exp\": 3, \"moveSpeed\": 2.0, \"sightRange\": 6.0, \"shape\": \"Sphere\", \"scale\": 0.8"), "hp"));   // 負の値
	CHECK(EnemyFails(EnemyJson("\"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"hp\": 10, \"attack\": 5, \"defense\": 1, \"exp\": 3, \"moveSpeed\": 0, \"sightRange\": 6.0, \"shape\": \"Sphere\", \"scale\": 0.8"), "moveSpeed"));
	CHECK(EnemyFails(EnemyJson(good + ", \"radius\": -1"), "radius"));
	CHECK(EnemyFails(EnemyJson("\"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"hp\": 10, \"attack\": 5, \"defense\": 1, \"exp\": 3, \"moveSpeed\": 2.0, \"sightRange\": 6.0, \"shape\": \"Cone\", \"scale\": 0.8"), "shape"));
	CHECK(EnemyFails(EnemyJson("\"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"hp\": \"many\", \"attack\": 5, \"defense\": 1, \"exp\": 3, \"moveSpeed\": 2.0, \"sightRange\": 6.0, \"shape\": \"Sphere\", \"scale\": 0.8"), "hp"));
}

static void TestGrowthTable()
{
	Section("Growth.json");
	GrowthTable t;
	std::string error;
	const bool ok = LoadGrowthTable(DataPath("Growth.json"), t, error);
	if (!ok) { std::printf("  エラー: %s\n", error.c_str()); }
	CHECK(ok);
	CHECK(Near(t.base.maxHp, 40.0f) && Near(t.base.maxMp, 20.0f) && Near(t.base.attack, 8.0f));
	CHECK(Near(t.base.magic, 10.0f) && Near(t.base.defense, 4.0f) && Near(t.base.moveSpeed, 5.0f));
	CHECK(Near(t.melee.range, 1.6f) && Near(t.melee.angle, 100.0f) && Near(t.melee.cooldown, 0.45f));
	CHECK(Near(t.invincibleTime, 0.8f) && Near(t.radius, 0.4f));
}


// ---- T4〜T6 成長(式・表・経験値・読み込みの検証) ---------------------------
namespace
{
	/** Growth.json の本文を作る。項目ごとに差し替えられる(既定は 03 §3 の例。table は無し) */
	struct GJ
	{
		std::string top   = "\"maxLevel\": 20, \"healOnLevelUp\": true, \"mpRegenPerSec\": 1.0, ";
		std::string base  = "\"maxHp\": 40, \"maxMp\": 20, \"attack\": 8, \"magic\": 10, \"defense\": 4, \"moveSpeed\": 5.0";
		std::string per   = "\"maxHp\": 6, \"maxMp\": 3, \"attack\": 2, \"magic\": 3, \"defense\": 1, \"moveSpeed\": 0.0";
		std::string exp   = "\"expA\": 10.0, \"expB\": 1.6, ";
		std::string table = "";
		std::string melee = "\"melee\": { \"range\": 1.6, \"angle\": 100.0, \"cooldown\": 0.45 }, ";
		std::string tail  = "\"invincibleTime\": 0.8, \"radius\": 0.4";

		std::string Str() const
		{
			return "{ " + top + "\"base\": { " + base + " }, \"perLevel\": { " + per + " }, " + exp + table + melee + tail + " }";
		}
	};

	GrowthTable LoadGJ(const GJ& g, bool* ok = nullptr)
	{
		GrowthTable t;
		std::string error;
		const bool r = LoadGrowthTable(WriteTemp("good_growth.json", g.Str()), t, error);
		if (!r) { std::printf("    読み込み失敗: %s\n", error.c_str()); }
		if (ok != nullptr) { *ok = r; }
		return t;
	}

	bool GJFails(const GJ& g, const char* expectInError) { return GrowthFails(g.Str(), expectInError); }

	std::string Tbl(const std::string& rows) { return "\"table\": [ " + rows + " ], "; }
}

static void TestGrowthFormula()
{
	Section("T4 成長の式と表");
	bool ok = false;
	GrowthTable t = LoadGJ(GJ(), &ok);
	CHECK(ok);

	// 式だけ
	CHECK(rules::NextExp(1, t) == 10);
	CHECK(rules::NextExp(2, t) == 30);
	CHECK(rules::NextExp(5, t) == 131);
	CHECK(rules::NextExp(10, t) == 398);     // 10 * 10^1.6 = 398.1
	{
		const PlayerStats6 s1 = rules::StatsAtLevel(1, t);
		CHECK(Near(s1.maxHp, 40) && Near(s1.maxMp, 20) && Near(s1.attack, 8) && Near(s1.magic, 10) && Near(s1.defense, 4) && Near(s1.moveSpeed, 5));
		const PlayerStats6 s10 = rules::StatsAtLevel(10, t);
		CHECK(Near(s10.maxHp, 94) && Near(s10.maxMp, 47) && Near(s10.attack, 26) && Near(s10.magic, 37) && Near(s10.defense, 13) && Near(s10.moveSpeed, 5));
		const PlayerStats6 s20 = rules::StatsAtLevel(20, t);
		CHECK(Near(s20.maxHp, 154) && Near(s20.defense, 23));
		// 範囲外は丸める
		CHECK(Near(rules::StatsAtLevel(0, t).maxHp, 40) && Near(rules::StatsAtLevel(99, t).maxHp, 154));
		CHECK(rules::NextExp(0, t) == 10);
	}

	// 式に表を重ねる(書いたレベルの、書いた項目だけ置き換わる)
	{
		GJ g; g.table = Tbl("{ \"level\": 10, \"nextExp\": 500, \"maxHp\": 98 }, { \"level\": 3, \"attack\": 13 }, { \"level\": 20, \"moveSpeed\": 6 }");
		GrowthTable u = LoadGJ(g, &ok);
		CHECK(ok);
		CHECK(u.table.size() == 3);
		CHECK(Near(rules::StatsAtLevel(10, u).maxHp, 98));
		CHECK(Near(rules::StatsAtLevel(10, u).maxMp, 47) && Near(rules::StatsAtLevel(10, u).attack, 26));   // 書かない項目は式
		CHECK(Near(rules::StatsAtLevel(11, u).maxHp, 100));    // 次のレベルは式に戻る(98 から積み上がらない)
		CHECK(Near(rules::StatsAtLevel(9, u).maxHp, 88));
		CHECK(Near(rules::StatsAtLevel(3, u).attack, 13) && Near(rules::StatsAtLevel(3, u).moveSpeed, 5));
		CHECK(Near(rules::StatsAtLevel(20, u).moveSpeed, 6) && Near(rules::StatsAtLevel(19, u).moveSpeed, 5));
		CHECK(Near(rules::StatsAtLevel(3, u).maxHp, 52));
		CHECK(Near(rules::StatsAtLevel(4, u).attack, 14));
		CHECK(rules::NextExp(10, u) == 500);
		CHECK(rules::NextExp(9, u) == rules::NextExp(9, t));
		CHECK(rules::NextExp(11, u) == rules::NextExp(11, t));
		CHECK(rules::NextExp(3, u) == rules::NextExp(3, t));    // nextExp を書かない行は式
	}

	// 実際の Growth.json
	{
		GrowthTable r;
		std::string error;
		CHECK(LoadGrowthTable(DataPath("Growth.json"), r, error));
		if (!error.empty()) { std::printf("  エラー: %s\n", error.c_str()); }
		CHECK(r.maxLevel == 20 && r.healOnLevelUp && Near(r.mpRegenPerSec, 1.0f));
		CHECK(Near(r.perLevel.maxHp, 6) && Near(r.perLevel.maxMp, 3) && Near(r.perLevel.attack, 2));
		CHECK(Near(r.perLevel.magic, 3) && Near(r.perLevel.defense, 1) && Near(r.perLevel.moveSpeed, 0));
		CHECK(Near(r.expA, 10.0f) && Near(r.expB, 1.6f));
		CHECK(r.table.size() == 1 && r.table[0].level == 10);
		CHECK(r.table[0].nextExp.has_value() && Near(*r.table[0].nextExp, 500));
		CHECK(r.table[0].maxHp.has_value() && Near(*r.table[0].maxHp, 98) && !r.table[0].maxMp.has_value());
		CHECK(rules::NextExp(10, r) == 500 && rules::NextExp(5, r) == 131);
		CHECK(Near(rules::StatsAtLevel(10, r).maxHp, 98) && Near(rules::StatsAtLevel(11, r).maxHp, 100));
	}
}

static void TestAddExp()
{
	Section("T5 経験値とレベルアップ");
	GrowthTable t = LoadGJ(GJ());
	int32_t lv = 1, exp = 0;

	CHECK(rules::AddExp(lv, exp, 40, t) == 2 && lv == 3 && exp == 0);    // 10 + 30 ちょうど
	lv = 1; exp = 0;
	CHECK(rules::AddExp(lv, exp, 9, t) == 0 && lv == 1 && exp == 9);     // 足りない
	CHECK(rules::AddExp(lv, exp, 1, t) == 1 && lv == 2 && exp == 0);     // ちょうど必要量で上がる(以上)
	lv = 1; exp = 0;
	CHECK(rules::AddExp(lv, exp, 15, t) == 1 && lv == 2 && exp == 5);    // 持ち越し
	CHECK(rules::AddExp(lv, exp, 26, t) == 1 && lv == 3 && exp == 1);    // 5 + 26 = 31 → 30 を引いて 1
	lv = 1; exp = 0;
	CHECK(rules::AddExp(lv, exp, 50, t) == 2 && lv == 3 && exp == 10);   // 複数レベル + 持ち越し
	lv = 1; exp = 3;
	CHECK(rules::AddExp(lv, exp, 0, t) == 0 && lv == 1 && exp == 3);     // gained <= 0 は何もしない
	CHECK(rules::AddExp(lv, exp, -5, t) == 0 && lv == 1 && exp == 3);

	// 最大レベルで止まる
	lv = 19; exp = 0;
	CHECK(rules::AddExp(lv, exp, 1000000, t) == 1 && lv == 20 && exp == 0);
	CHECK(rules::AddExp(lv, exp, 100, t) == 0 && lv == 20 && exp == 0);
	lv = 1; exp = 0;
	const int32_t up = rules::AddExp(lv, exp, 100000000, t);
	CHECK(up == 19 && lv == 20 && exp == 0);

	// 表の nextExp が効く
	{
		GJ g; g.table = Tbl("{ \"level\": 1, \"nextExp\": 100 }");
		GrowthTable u = LoadGJ(g);
		lv = 1; exp = 0;
		CHECK(rules::AddExp(lv, exp, 99, u) == 0 && lv == 1 && exp == 99);
		CHECK(rules::AddExp(lv, exp, 1, u) == 1 && lv == 2 && exp == 0);
	}

	// healOnLevelUp は true / false 両方読める
	{
		GJ g; g.top = "\"maxLevel\": 20, \"healOnLevelUp\": false, \"mpRegenPerSec\": 2.5, ";
		bool ok = false;
		GrowthTable u = LoadGJ(g, &ok);
		CHECK(ok && !u.healOnLevelUp && Near(u.mpRegenPerSec, 2.5f));
		CHECK(t.healOnLevelUp);
		CHECK(LoadGJ(GJ()).healOnLevelUp);
	}
}

static void TestGrowthValidation()
{
	Section("T6 Growth.json の検証");
	const std::string good = GJ().Str();
	CHECK(LoadGJ(GJ()).maxLevel == 20);

	// 知らない項目名
	{ GJ g; g.top += "\"bogus\": 1, "; CHECK(GJFails(g, "bogus")); }
	{ GJ g; g.base += ", \"luck\": 1"; CHECK(GJFails(g, "base.luck")); }
	{ GJ g; g.per += ", \"luck\": 1"; CHECK(GJFails(g, "perLevel.luck")); }
	{ GJ g; g.table = Tbl("{ \"level\": 2, \"hp\": 5 }"); CHECK(GJFails(g, "hp")); }
	{ GJ g; g.table = Tbl("{ \"level\": 2, \"maxHP\": 5 }"); CHECK(GJFails(g, "maxHP")); }

	// 型違い
	{ GJ g; g.base = "\"maxHp\": \"x\", \"maxMp\": 20, \"attack\": 8, \"magic\": 10, \"defense\": 4, \"moveSpeed\": 5.0"; CHECK(GJFails(g, "base.maxHp")); }
	{ GJ g; g.per = "\"maxHp\": true, \"maxMp\": 3, \"attack\": 2, \"magic\": 3, \"defense\": 1, \"moveSpeed\": 0.0"; CHECK(GJFails(g, "perLevel.maxHp")); }
	{ GJ g; g.exp = "\"expA\": \"10\", \"expB\": 1.6, "; CHECK(GJFails(g, "expA")); }
	{ GJ g; g.top = "\"maxLevel\": \"20\", \"healOnLevelUp\": true, \"mpRegenPerSec\": 1.0, "; CHECK(GJFails(g, "maxLevel")); }
	{ GJ g; g.top = "\"maxLevel\": 20, \"healOnLevelUp\": 1, \"mpRegenPerSec\": 1.0, "; CHECK(GJFails(g, "healOnLevelUp")); }
	{ GJ g; g.top = "\"maxLevel\": 20, \"healOnLevelUp\": true, \"mpRegenPerSec\": \"a\", "; CHECK(GJFails(g, "mpRegenPerSec")); }
	{ GJ g; g.table = "\"table\": { }, "; CHECK(GJFails(g, "table")); }
	{ GJ g; g.table = Tbl("{ \"level\": 2, \"maxHp\": \"a\" }"); CHECK(GJFails(g, "maxHp")); }
	{ GJ g; g.table = Tbl("{ \"level\": \"2\" }"); CHECK(GJFails(g, "level")); }
	{ GJ g; g.table = Tbl("5"); CHECK(GJFails(g, "table[0]")); }
	{ GJ g; g.melee = "\"melee\": { \"range\": \"a\", \"angle\": 100.0, \"cooldown\": 0.45 }, "; CHECK(GJFails(g, "melee.range")); }

	// 必須項目なし
	{ GJ g; g.exp = "\"expB\": 1.6, "; CHECK(GJFails(g, "expA")); }
	{ GJ g; g.exp = "\"expA\": 10.0, "; CHECK(GJFails(g, "expB")); }
	{ GJ g; g.melee = ""; CHECK(GJFails(g, "melee")); }
	{ GJ g; g.top = "\"healOnLevelUp\": true, \"mpRegenPerSec\": 1.0, "; CHECK(GJFails(g, "maxLevel")); }
	{ GJ g; g.top = "\"maxLevel\": 20, \"mpRegenPerSec\": 1.0, "; CHECK(GJFails(g, "healOnLevelUp")); }
	{ GJ g; g.top = "\"maxLevel\": 20, \"healOnLevelUp\": true, "; CHECK(GJFails(g, "mpRegenPerSec")); }
	{ GJ g; g.tail = "\"radius\": 0.4"; CHECK(GJFails(g, "invincibleTime")); }
	{ GJ g; g.tail = "\"invincibleTime\": 0.8"; CHECK(GJFails(g, "radius")); }
	{
		static const char* const KEYS[] = { "maxHp", "maxMp", "attack", "magic", "defense", "moveSpeed" };
		const char* const BASE_V[] = { "40", "20", "8", "10", "4", "5.0" };
		const char* const PER_V[]  = { "6", "3", "2", "3", "1", "0.0" };
		for (int32_t omit = 0; omit < 6; ++omit)
		{
			GJ gb, gp; gb.base.clear(); gp.per.clear();
			for (int32_t i = 0; i < 6; ++i)
			{
				if (i == omit) { continue; }
				gb.base += std::string(gb.base.empty() ? "" : ", ") + "\"" + KEYS[i] + "\": " + BASE_V[i];
				gp.per  += std::string(gp.per.empty() ? "" : ", ") + "\"" + KEYS[i] + "\": " + PER_V[i];
			}
			CHECK(GJFails(gb, KEYS[omit]));
			CHECK(GJFails(gp, KEYS[omit]));
		}
		GJ gn; gn.base.clear(); CHECK(GJFails(gn, "maxHp"));
	}
	{ GJ g; g.table = Tbl("{ \"nextExp\": 5 }"); CHECK(GJFails(g, "level")); }
	CHECK(GrowthFails("{ }", "maxLevel"));
	CHECK(GrowthFails("これは JSON ではない", "ファイル全体"));

	// 範囲
	{ GJ g; g.top = "\"maxLevel\": 1, \"healOnLevelUp\": true, \"mpRegenPerSec\": 1.0, "; CHECK(GJFails(g, "maxLevel")); }
	{ GJ g; g.top = "\"maxLevel\": 0, \"healOnLevelUp\": true, \"mpRegenPerSec\": 1.0, "; CHECK(GJFails(g, "maxLevel")); }
	{ GJ g; g.top = "\"maxLevel\": 2, \"healOnLevelUp\": true, \"mpRegenPerSec\": 1.0, "; CHECK(LoadGJ(g).maxLevel == 2); }
	{ GJ g; g.exp = "\"expA\": 0, \"expB\": 1.6, "; CHECK(GJFails(g, "expA")); }
	{ GJ g; g.exp = "\"expA\": -3, \"expB\": 1.6, "; CHECK(GJFails(g, "expA")); }
	{ GJ g; g.table = Tbl("{ \"level\": 0, \"maxHp\": 5 }"); CHECK(GJFails(g, "level")); }
	{ GJ g; g.table = Tbl("{ \"level\": 21, \"maxHp\": 5 }"); CHECK(GJFails(g, "level")); }
	{ GJ g; g.table = Tbl("{ \"level\": 2.5, \"maxHp\": 5 }"); CHECK(GJFails(g, "level")); }
	{ GJ g; g.table = Tbl("{ \"level\": 20, \"maxHp\": 200 }"); CHECK(LoadGJ(g).table.size() == 1); }
	{ GJ g; g.table = Tbl("{ \"level\": 5, \"maxHp\": 70 }, { \"level\": 5, \"attack\": 30 }"); CHECK(GJFails(g, "重複")); }

	// 計算結果
	{ GJ g; g.table = Tbl("{ \"level\": 5, \"maxHp\": 1 }"); CHECK(GJFails(g, "maxHp")); }          // Lv5 だけ極端に小さい(下がる)
	{ GJ g; g.table = Tbl("{ \"level\": 6, \"attack\": 5 }"); CHECK(GJFails(g, "attack")); }
	{ GJ g; g.per = "\"maxHp\": 6, \"maxMp\": 3, \"attack\": 2, \"magic\": 3, \"defense\": -1, \"moveSpeed\": 0.0"; CHECK(GJFails(g, "defense")); }
	{ GJ g; g.table = Tbl("{ \"level\": 4, \"nextExp\": 0 }"); CHECK(GJFails(g, "nextExp")); }
	{ GJ g; g.table = Tbl("{ \"level\": 4, \"nextExp\": -3 }"); CHECK(GJFails(g, "nextExp")); }
	{ GJ g; g.exp = "\"expA\": 0.01, \"expB\": 1.0, "; CHECK(GJFails(g, "nextExp")); }          // round(0.01) = 0
	{ GJ g; g.table = Tbl("{ \"level\": 20, \"nextExp\": 0 }"); CHECK(LoadGJ(g).maxLevel == 20); }   // maxLevel の nextExp は使わない
	{ GJ g; g.per = "\"maxHp\": 6, \"maxMp\": 3, \"attack\": 2, \"magic\": 3, \"defense\": 1, \"moveSpeed\": -0.1"; CHECK(GJFails(g, "moveSpeed")); }
}


// ---- T7 / T8 魔法の所持とスロット -----------------------------------------
namespace
{
	/** slots と選択中スロットを指定した所持状態を作る。所持リストは slots の魔法を番号順に入れる */
	rules::MagicInventory MakeInv(const int32_t s0, const int32_t s1, const int32_t s2, const int32_t selected = 0)
	{
		rules::MagicInventory inv;
		inv.slots[0] = static_cast<int8_t>(s0); inv.slots[1] = static_cast<int8_t>(s1); inv.slots[2] = static_cast<int8_t>(s2);
		inv.selectedSlot = selected;
		for (int32_t i = 0; i < 3; ++i)
		{
			if (inv.slots[i] >= 0) { inv.owned[inv.ownedCount] = inv.slots[i]; inv.cooldown[inv.ownedCount] = 1.5f; ++inv.ownedCount; }
		}
		return inv;
	}

	bool SameInv(const rules::MagicInventory& a, const rules::MagicInventory& b)
	{
		if (a.ownedCount != b.ownedCount || a.selectedSlot != b.selectedSlot) { return false; }
		for (int32_t i = 0; i < rules::MAGIC_OWNED_MAX; ++i)
		{
			if (a.owned[i] != b.owned[i] || a.cooldown[i] != b.cooldown[i]) { return false; }
		}
		for (int32_t i = 0; i < rules::MAGIC_SLOT_COUNT; ++i)
		{
			if (a.slots[i] != b.slots[i]) { return false; }
		}
		return true;
	}
}

static void TestAcquireMagic()
{
	Section("T7 AcquireMagic");
	using rules::AcquireResult;

	// 空のとき: スロット 0 に入り、選択中になる
	{
		rules::MagicInventory inv;
		inv.selectedSlot = 2;   // 最初の 1 つ目は、入ったスロットを選択中にする
		const rules::AcquireOutcome o = rules::AcquireMagic(inv, 3);
		CHECK(o.result == AcquireResult::SlotAssigned && o.slot == 0);
		CHECK(inv.ownedCount == 1 && inv.owned[0] == 3);
		CHECK(inv.slots[0] == 3 && inv.slots[1] == -1 && inv.slots[2] == -1);
		CHECK(inv.selectedSlot == 0);
		CHECK(rules::FindOwned(inv, 3) == 0 && rules::FindOwned(inv, 4) == -1);
	}
	// 2 つ目は次のスロット。選択中は変えない
	{
		rules::MagicInventory inv;
		rules::AcquireMagic(inv, 3);
		const rules::AcquireOutcome o = rules::AcquireMagic(inv, 1);
		CHECK(o.result == AcquireResult::SlotAssigned && o.slot == 1);
		CHECK(inv.slots[0] == 3 && inv.slots[1] == 1 && inv.slots[2] == -1);
		CHECK(inv.selectedSlot == 0);
		CHECK(inv.ownedCount == 2 && inv.owned[0] == 3 && inv.owned[1] == 1);
		CHECK(rules::FindOwned(inv, 1) == 1);
	}
	// 空きが 1 つ(末尾)
	{
		rules::MagicInventory inv = MakeInv(0, 1, -1, 1);
		const rules::AcquireOutcome o = rules::AcquireMagic(inv, 2);
		CHECK(o.result == AcquireResult::SlotAssigned && o.slot == 2);
		CHECK(inv.slots[0] == 0 && inv.slots[1] == 1 && inv.slots[2] == 2);
		CHECK(inv.selectedSlot == 1);     // 選択中は変えない
		CHECK(inv.ownedCount == 3 && inv.owned[2] == 2);
	}
	// 空きが 1 つ(先頭)
	{
		rules::MagicInventory inv = MakeInv(-1, 1, 2, 2);
		const rules::AcquireOutcome o = rules::AcquireMagic(inv, 0);
		CHECK(o.result == AcquireResult::SlotAssigned && o.slot == 0);
		CHECK(inv.slots[0] == 0 && inv.slots[1] == 1 && inv.slots[2] == 2);
		CHECK(inv.selectedSlot == 2);
	}
	// 満杯: 所持リストだけに足す
	{
		rules::MagicInventory inv = MakeInv(0, 1, 2, 1);
		const rules::AcquireOutcome o = rules::AcquireMagic(inv, 4);
		CHECK(o.result == AcquireResult::ListOnly && o.slot == -1);
		CHECK(inv.slots[0] == 0 && inv.slots[1] == 1 && inv.slots[2] == 2);
		CHECK(inv.ownedCount == 4 && inv.owned[3] == 4);
		CHECK(inv.selectedSlot == 1);
		CHECK(rules::FindOwned(inv, 4) == 3);
	}
	// すでに持っている: 何も変えない
	{
		const rules::MagicInventory before = MakeInv(0, -1, 2, 2);
		rules::MagicInventory inv = before;
		const rules::AcquireOutcome o = rules::AcquireMagic(inv, 2);
		CHECK(o.result == AcquireResult::AlreadyOwned);
		CHECK(SameInv(inv, before));
		// スロットに入っていない所持魔法(ListOnly で持った分)でも同じ
		rules::MagicInventory full = MakeInv(0, 1, 2, 0);
		rules::AcquireMagic(full, 5);
		const rules::MagicInventory before2 = full;
		CHECK(rules::AcquireMagic(full, 5).result == AcquireResult::AlreadyOwned);
		CHECK(SameInv(full, before2));
	}
}

static void TestAcquireMagicSlots()
{
	Section("T8 スロットの空き・再使用待ち・所持の上限");
	using rules::AcquireResult;

	// 真ん中だけ空き → スロット 1(画面ではスロット 2)
	{
		rules::MagicInventory inv = MakeInv(0, -1, 2, 2);
		const rules::AcquireOutcome o = rules::AcquireMagic(inv, 4);
		CHECK(o.result == AcquireResult::SlotAssigned && o.slot == 1);
		CHECK(inv.slots[0] == 0 && inv.slots[1] == 4 && inv.slots[2] == 2);
		CHECK(inv.selectedSlot == 2);
	}
	// 再使用待ちは新しい魔法の分が 0(以前の値が残っていても)
	{
		rules::MagicInventory inv = MakeInv(0, -1, 2, 0);
		inv.cooldown[2] = 9.0f;   // 未使用の添字に残骸があっても 0 にする
		rules::AcquireMagic(inv, 4);
		CHECK(inv.ownedCount == 3 && inv.owned[2] == 4);
		CHECK(inv.cooldown[2] == 0.0f);
		CHECK(inv.cooldown[0] == 1.5f && inv.cooldown[1] == 1.5f);   // ほかの魔法の分は変わらない
	}
	// 18 種を全部取ると ownedCount = 18。19 個目は足されない
	{
		rules::MagicInventory inv;
		for (int32_t m = 0; m < rules::MAGIC_OWNED_MAX; ++m)
		{
			const rules::AcquireOutcome o = rules::AcquireMagic(inv, m);
			CHECK(o.result == (m < 3 ? AcquireResult::SlotAssigned : AcquireResult::ListOnly));
		}
		CHECK(inv.ownedCount == rules::MAGIC_OWNED_MAX);
		for (int32_t m = 0; m < rules::MAGIC_OWNED_MAX; ++m) { CHECK(inv.owned[m] == m); }
		CHECK(inv.slots[0] == 0 && inv.slots[1] == 1 && inv.slots[2] == 2 && inv.selectedSlot == 0);

		const rules::MagicInventory before = inv;
		const rules::AcquireOutcome o = rules::AcquireMagic(inv, rules::MAGIC_OWNED_MAX);
		CHECK(o.result == AcquireResult::ListOnly && o.slot == -1);
		CHECK(SameInv(inv, before));
		CHECK(rules::FindOwned(inv, rules::MAGIC_OWNED_MAX) == -1);
		CHECK(rules::AcquireMagic(inv, 5).result == AcquireResult::AlreadyOwned);
	}
	// 所持が上限で空きスロットがあっても足さない(通常は起きないが安全側)
	{
		rules::MagicInventory inv;
		for (int32_t m = 0; m < rules::MAGIC_OWNED_MAX; ++m) { inv.owned[m] = m; }
		inv.ownedCount = static_cast<uint8_t>(rules::MAGIC_OWNED_MAX);
		const rules::MagicInventory before = inv;
		CHECK(rules::AcquireMagic(inv, rules::MAGIC_OWNED_MAX).result == AcquireResult::ListOnly);
		CHECK(SameInv(inv, before) && inv.slots[0] == -1);
	}
}


// ---- T11 〜 T13 スロットの付け替え -----------------------------------------
static void TestAssignSlot()
{
	Section("T11 AssignSlot / ClearSlot / SwapSlots");

	// 空きスロットへ入る(3 は所持しているがスロットに無い)
	{
		rules::MagicInventory inv = MakeInv(0, -1, 2, 2);
		inv.owned[inv.ownedCount] = 3; inv.cooldown[inv.ownedCount] = 0.0f; ++inv.ownedCount;
		CHECK(rules::AssignSlot(inv, 1, 3));
		CHECK(inv.slots[0] == 0 && inv.slots[1] == 3 && inv.slots[2] == 2);
		CHECK(inv.selectedSlot == 2);
	}
	// 別の魔法が入っているスロットへ上書き(その魔法はスロットから外れる)
	{
		rules::MagicInventory inv = MakeInv(0, 1, 2, 0);
		inv.owned[inv.ownedCount] = 3; ++inv.ownedCount;
		CHECK(rules::AssignSlot(inv, 0, 3));
		CHECK(inv.slots[0] == 3 && inv.slots[1] == 1 && inv.slots[2] == 2);
	}
	// 別スロットにある魔法を選ぶと入れ替わる
	{
		rules::MagicInventory inv = MakeInv(0, 1, 2, 0);
		CHECK(rules::AssignSlot(inv, 0, 2));
		CHECK(inv.slots[0] == 2 && inv.slots[1] == 1 && inv.slots[2] == 0);
	}
	// 別スロットにある魔法を空きスロットへ → 元のスロットが空になる
	{
		rules::MagicInventory inv = MakeInv(0, -1, 2, 0);
		CHECK(rules::AssignSlot(inv, 1, 2));
		CHECK(inv.slots[0] == 0 && inv.slots[1] == 2 && inv.slots[2] == -1);
	}
	// 同じスロットに同じ魔法は変化なし
	{
		rules::MagicInventory inv = MakeInv(0, 1, 2, 1);
		const rules::MagicInventory before = inv;
		CHECK(!rules::AssignSlot(inv, 1, 1));
		CHECK(SameInv(inv, before));
	}
	// 未所持・範囲外・負は false で変化なし
	{
		rules::MagicInventory inv = MakeInv(0, 1, -1, 1);
		const rules::MagicInventory before = inv;
		CHECK(!rules::AssignSlot(inv, 2, 4));    // 未所持
		CHECK(!rules::AssignSlot(inv, 2, -1));   // 負
		CHECK(!rules::AssignSlot(inv, 2, 99));   // 範囲外の魔法
		CHECK(!rules::AssignSlot(inv, -1, 0));   // 範囲外のスロット
		CHECK(!rules::AssignSlot(inv, 3, 0));
		CHECK(SameInv(inv, before));
	}
	// ClearSlot
	{
		rules::MagicInventory inv = MakeInv(0, 1, -1, 1);
		CHECK(rules::ClearSlot(inv, 0));
		CHECK(inv.slots[0] == -1 && inv.slots[1] == 1 && inv.selectedSlot == 1);
		const rules::MagicInventory before = inv;
		CHECK(!rules::ClearSlot(inv, 0));   // すでに空
		CHECK(!rules::ClearSlot(inv, 2));
		CHECK(!rules::ClearSlot(inv, -1));
		CHECK(!rules::ClearSlot(inv, 3));
		CHECK(SameInv(inv, before));
	}
	// SwapSlots
	{
		rules::MagicInventory inv = MakeInv(0, 1, -1, 0);
		CHECK(rules::SwapSlots(inv, 0, 2));
		CHECK(inv.slots[0] == -1 && inv.slots[1] == 1 && inv.slots[2] == 0);
		CHECK(rules::SwapSlots(inv, 1, 2));
		CHECK(inv.slots[1] == 0 && inv.slots[2] == 1);
		const rules::MagicInventory before = inv;
		CHECK(!rules::SwapSlots(inv, 1, 1));    // 同じスロット
		CHECK(!rules::SwapSlots(inv, -1, 1));
		CHECK(!rules::SwapSlots(inv, 0, 3));
		CHECK(SameInv(inv, before));
	}
}

namespace
{
	/** slots に同じ魔法(-1 以外)が 2 回出ず、すべて所持している */
	bool SlotsValid(const rules::MagicInventory& inv)
	{
		for (int32_t i = 0; i < rules::MAGIC_SLOT_COUNT; ++i)
		{
			if (inv.slots[i] < 0) { continue; }
			if (rules::FindOwned(inv, inv.slots[i]) < 0) { return false; }
			for (int32_t j = i + 1; j < rules::MAGIC_SLOT_COUNT; ++j)
			{
				if (inv.slots[i] == inv.slots[j]) { return false; }
			}
		}
		return true;
	}

	/** 操作 op を適用する。0〜(3*ownedCount-1): AssignSlot、続く 3: ClearSlot、続く 3: SwapSlots(0,1)(0,2)(1,2) */
	void ApplyOp(rules::MagicInventory& inv, const int32_t op)
	{
		const int32_t assignCount = rules::MAGIC_SLOT_COUNT * inv.ownedCount;
		if (op < assignCount) { rules::AssignSlot(inv, op / inv.ownedCount, inv.owned[op % inv.ownedCount]); return; }
		const int32_t rest = op - assignCount;
		if (rest < 3) { rules::ClearSlot(inv, rest); return; }
		static const int32_t PAIRS[3][2] = { { 0, 1 }, { 0, 2 }, { 1, 2 } };
		rules::SwapSlots(inv, PAIRS[rest - 3][0], PAIRS[rest - 3][1]);
	}
}

static void TestSlotInvariants()
{
	Section("T12 スロット操作の総当たり(深さ 3)");

	for (int32_t owned = 3; owned <= 4; ++owned)
	{
		// 魔法の添字は 0 始まりでなくてよい(owned の添字と区別する)
		rules::MagicInventory start;
		for (int32_t i = 0; i < owned; ++i) { start.owned[i] = i + 2; }
		start.ownedCount = owned;
		start.slots[0] = 2; start.slots[1] = 3; start.slots[2] = 4;
		const int32_t opCount = rules::MAGIC_SLOT_COUNT * owned + 3 + 3;

		bool allValid = true;
		int32_t sequences = 0;
		for (int32_t a = 0; a < opCount; ++a)
		{
			rules::MagicInventory s1 = start;
			ApplyOp(s1, a);
			allValid = allValid && SlotsValid(s1);
			for (int32_t b = 0; b < opCount; ++b)
			{
				rules::MagicInventory s2 = s1;
				ApplyOp(s2, b);
				allValid = allValid && SlotsValid(s2);
				for (int32_t c = 0; c < opCount; ++c)
				{
					rules::MagicInventory s3 = s2;
					ApplyOp(s3, c);
					allValid = allValid && SlotsValid(s3);
					++sequences;
				}
			}
		}
		CHECK(allValid);
		CHECK(sequences == opCount * opCount * opCount);
	}
}

static void TestSlotCooldown()
{
	Section("T13 スロットを動かしても再使用待ちは魔法についていく");

	// 魔法 5・3・7 を所持(owned の添字 0・1・2)。再使用待ちはそれぞれ違う値
	rules::MagicInventory inv;
	inv.owned[0] = 5; inv.owned[1] = 3; inv.owned[2] = 7; inv.ownedCount = 3;
	inv.cooldown[0] = 0.5f; inv.cooldown[1] = 1.0f; inv.cooldown[2] = 2.0f;
	inv.slots[0] = 5; inv.slots[1] = 3; inv.slots[2] = -1;
	inv.selectedSlot = 1;

	CHECK(rules::AssignSlot(inv, 2, 7));
	CHECK(rules::AssignSlot(inv, 0, 7));   // 入れ替え
	CHECK(inv.slots[0] == 7 && inv.slots[1] == 3 && inv.slots[2] == 5);
	CHECK(rules::SwapSlots(inv, 0, 1));
	CHECK(rules::ClearSlot(inv, 2));
	CHECK(rules::AssignSlot(inv, 2, 5));

	// cooldown と selectedSlot は変わらない。魔法 → 再使用待ちの対応も変わらない
	CHECK(inv.cooldown[0] == 0.5f && inv.cooldown[1] == 1.0f && inv.cooldown[2] == 2.0f);
	CHECK(inv.selectedSlot == 1);
	CHECK(inv.ownedCount == 3 && inv.owned[0] == 5 && inv.owned[1] == 3 && inv.owned[2] == 7);
	CHECK(inv.cooldown[rules::FindOwned(inv, 5)] == 0.5f);
	CHECK(inv.cooldown[rules::FindOwned(inv, 3)] == 1.0f);
	CHECK(inv.cooldown[rules::FindOwned(inv, 7)] == 2.0f);
	// 最終的なスロットは 3・7・5。各スロットの魔法の残りは、スロットの位置ではなく魔法で引ける
	CHECK(inv.slots[0] == 3 && inv.slots[1] == 7 && inv.slots[2] == 5);
	CHECK(inv.cooldown[rules::FindOwned(inv, inv.slots[1])] == 2.0f);
}



// ---- 魔法表(Magic.json)と評価用ダンジョン -------------------------------
namespace
{
	std::string MagicJson(const std::string& entries) { return "{ \"magics\": [ " + entries + " ] }"; }

	const char* const GOOD_PROJ =
		"{ \"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"shape\": \"Projectile\", \"power\": 10, \"mpCost\": 4, \"cooldown\": 0.5, "
		"\"speed\": 10, \"range\": 8, \"radius\": 0.4 }";

	bool MagicFails(const std::string& json, const char* expectInError)
	{
		MagicTable t;
		std::string error;
		const bool ok = LoadMagicTable(WriteTemp("bad_magic.json", json), t, error);
		if (ok) { return false; }
		if (error.find(expectInError) == std::string::npos) { std::printf("    エラー文に '%s' が無い: %s\n", expectInError, error.c_str()); return false; }
		return true;
	}

	/** 共通項目 + 形ごとの項目 1 つ分の JSON を作る */
	std::string MagicEntry(const char* attr, const char* shape, const std::string& extra, const char* mpCost = "4")
	{
		return std::string("{ \"id\": \"A\", \"name\": \"a\", \"attribute\": \"") + attr + "\", \"shape\": \"" + shape +
			"\", \"power\": 10, \"mpCost\": " + mpCost + ", \"cooldown\": 0.5" + (extra.empty() ? "" : ", " + extra) + " }";
	}

	bool LoadsOk(const std::string& json)
	{
		MagicTable t;
		std::string error;
		const bool ok = LoadMagicTable(WriteTemp("ok_magic.json", json), t, error);
		if (!ok) { std::printf("    エラー: %s\n", error.c_str()); }
		return ok;
	}
}

static void TestMagicShapes()
{
	Section("光線と壁越しの判定(14 §3.2)");

	// +Z へ長さ 10・幅 2 の光線と、半径 0.5 の円
	const auto beam = [](const float x, const float z) { return rules::IsCircleInBeam(0.0f, 0.0f, 0.0f, 10.0f, 2.0f, x, z, 0.5f); };
	CHECK(beam(0.0f, 5.0f) && beam(1.5f, 5.0f) && beam(-1.5f, 5.0f) && !beam(1.51f, 5.0f) && !beam(-1.51f, 5.0f));
	CHECK(beam(0.0f, 10.5f) && !beam(0.0f, 10.51f) && beam(0.0f, -0.5f) && !beam(0.0f, -0.51f));
	CHECK(!beam(1.4f, 10.4f));   // 角は丸く見る
	const float yaw = 3.14159265f / 2.0f;   // +X 向き。始点がずれていても相対で判定
	CHECK(rules::IsCircleInBeam(1.0f, 2.0f, yaw, 10.0f, 2.0f, 9.0f, 2.0f, 0.5f) && !rules::IsCircleInBeam(1.0f, 2.0f, yaw, 10.0f, 2.0f, 1.0f, 9.0f, 0.5f));

	// 5 × 3 マス(1 マス 2 m)。真ん中の列は、z = 0〜2 の行だけ通れる
	const uint8_t blocked[] = { 0, 0, 0, 0, 0,   0, 0, 1, 0, 0,   0, 0, 1, 0, 0 };
	rules::GridMap grid;
	grid.blocked = blocked; grid.width = 5; grid.height = 3; grid.tileSize = 2.0f;
	CHECK(rules::IsLineClear(grid, 1.0f, 1.0f, 9.0f, 1.0f));      // 通れる行
	CHECK(!rules::IsLineClear(grid, 1.0f, 3.0f, 9.0f, 3.0f));     // 壁の向こう
	CHECK(rules::IsLineClear(grid, 1.0f, 3.0f, 3.9f, 3.0f));      // 壁の手前
	CHECK(rules::IsLineClear(grid, 3.0f, 3.0f, 3.0f, 3.0f));      // 同じ点
	CHECK(!rules::IsLineClear(grid, 5.0f, 3.0f, 9.0f, 3.0f));     // 始点が壁の中
	CHECK(!rules::IsLineClear(grid, 4.0f, 3.0f, 1.0f, 3.0f));     // 始点が壁の面の上(壁のマスになる)
	CHECK(rules::IsLineClear(grid, 3.95f, 3.0f, 1.0f, 3.0f));     // 面から少し離せばよい
}

static void TestMagicTable()
{
	Section("Magic.json");
	MagicTable t;
	std::string error;
	const bool ok = LoadMagicTable(DataPath("Magic.json"), t, error);
	if (!ok) { std::printf("  エラー: %s\n", error.c_str()); }
	CHECK(ok);
	CHECK(t.magics.size() == 18);

	struct Row { const char* id; const char* attr; MagicShape shape; float power, mp, cd, speed, range, radius, angle; };
	static const Row ROWS[] = {
		{ "FireBall",   "Fire",    MagicShape::Projectile, 12, 4, 0.6f, 14, 12, 0.4f, 0 },
		{ "WindCutter", "Wind",    MagicShape::Cone,       10, 5, 0.8f, 0, 4, 0, 70 },
		{ "IceLance",   "Ice",     MagicShape::Projectile, 14, 5, 0.8f, 18, 14, 0.3f, 0 },
		{ "Thunder",    "Thunder", MagicShape::Cone,       16, 7, 1.2f, 0, 5, 0, 40 },
		{ "Holy",       "Light",   MagicShape::Nova,       14, 8, 1.5f, 0, 3.5f, 0, 0 },
		{ "DarkOrb",    "Dark",    MagicShape::Projectile, 16, 6, 1.0f, 10, 10, 0.6f, 0 },
	};
	for (const Row& r : ROWS)
	{
		const int32_t idx = t.IndexOf(r.id);
		CHECK(idx >= 0);
		if (idx < 0) { continue; }
		const MagicDef& m = t.magics[static_cast<uint32_t>(idx)];
		CHECK(m.attribute == r.attr && m.shape == r.shape);
		CHECK(Near(m.power, r.power) && Near(m.mpCost, r.mp) && Near(m.cooldown, r.cd));
		CHECK(Near(m.speed, r.speed) && Near(m.range, r.range) && Near(m.radius, r.radius) && Near(m.angle, r.angle));
	}
	// 段階(14 §3.3): 6 属性 × 3 段階が 1 つずつ。上の段階ほど強く、詠唱が長い。極大魔法は Lv1 の MP(20)で撃てる
	for (int32_t column = 0; column < MAGIC_ATTRIBUTE_COUNT; ++column)
	{
		const int32_t i1 = t.FindByCell(column), i2 = t.FindByCell(column + MAGIC_ATTRIBUTE_COUNT), i3 = t.FindByCell(column + MAGIC_ATTRIBUTE_COUNT * 2);
		CHECK(i1 >= 0 && i2 >= 0 && i3 >= 0);
		if (i1 < 0 || i2 < 0 || i3 < 0) { continue; }
		const MagicDef& m1 = t.magics[static_cast<uint32_t>(i1)];
		const MagicDef& m2 = t.magics[static_cast<uint32_t>(i2)];
		const MagicDef& m3 = t.magics[static_cast<uint32_t>(i3)];
		CHECK(m1.attribute == MAGIC_ATTRIBUTES[column] && m2.attribute == m1.attribute && m3.attribute == m1.attribute);
		CHECK(m1.level == 1 && m2.level == 2 && m3.level == 3);
		CHECK(m1.castTime == 0.0f && m1.castTime < m2.castTime && m2.castTime < m3.castTime);
		CHECK(m1.power < m2.power && m2.power < m3.power && m1.mpCost < m2.mpCost && m2.mpCost < m3.mpCost && m3.mpCost <= 20.0f);
	}
	CHECK(t.FindByCell(-1) == -1 && t.FindByCell(MAGIC_CELL_COUNT) == -1);
	{
		// Magic.json を並べ替えても、マスと魔法の対応は変わらない
		MagicTable reversed = t;
		std::reverse(reversed.magics.begin(), reversed.magics.end());
		for (int32_t cell = 0; cell < MAGIC_CELL_COUNT; ++cell)
		{
			const int32_t a = t.FindByCell(cell), b = reversed.FindByCell(cell);
			CHECK(a >= 0 && b >= 0 && t.magics[static_cast<uint32_t>(a)].id == reversed.magics[static_cast<uint32_t>(b)].id);
		}
	}

	// 段階・詠唱・光線・爆発の項目
	CHECK(LoadsOk(MagicJson(MagicEntry("Fire", "Beam", "\"range\": 8, \"width\": 2, \"level\": 3, \"castTime\": 1.5"))));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Beam", "\"range\": 8")), "width"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Beam", "\"width\": 2")), "range"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"level\": 4")), "level"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"level\": 1.5")), "level"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"castTime\": -1")), "castTime"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", "\"speed\": 8, \"range\": 8, \"radius\": 0.4, \"blast\": 0")), "blast"));
	{
		std::string other = MagicEntry("Light", "Nova", "\"range\": 3");
		other.replace(other.find("\"A\""), 3, "\"B\"");
		CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3") + ", " + other), "重複"));
	}
	CHECK(LoadsOk(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"castTime\": 1, \"fx\": { \"charge\": { \"file\": \"a\", \"lifetime\": 1 } }"))));
	CHECK(LoadsOk(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"fx\": { \"target\": { \"file\": \"a\", \"lifetime\": 1 } }"))));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"fx\": { \"charge\": { \"file\": \"a\", \"lifetime\": 1 } }")), "fx.charge"));

	// 音(14 §5.4)
	CHECK(LoadsOk(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"castTime\": 1, \"sound\": { \"charge\": \"a\", \"cast\": \"b\" }"))));
	CHECK(LoadsOk(MagicJson(MagicEntry("Fire", "Projectile", "\"speed\": 1, \"range\": 3, \"radius\": 1, \"sound\": { \"cast\": \"a\", \"hit\": \"b\" }"))));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"sound\": 1")), "sound"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"sound\": { \"x\": \"a\" }")), "sound.x"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"sound\": { \"cast\": \"\" }")), "sound.cast"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"sound\": { \"cast\": 1 }")), "sound.cast"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"sound\": { \"charge\": \"a\" }")), "sound.charge"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"sound\": { \"hit\": \"a\" }")), "sound.hit"));

	// 実データ: 18 種すべてに放つ音があり、書いた wav がすべてある
	{
		MagicTable  real;
		std::string soundError;
		CHECK(LoadMagicTable(DataPath("Magic.json"), real, soundError));
		for (const MagicDef& magic : real.magics)
		{
			CHECK(!magic.sound.cast.empty());
			CHECK(magic.sound.charge.empty() == (magic.castTime <= 0.0f));
			CHECK(magic.sound.hit.empty() == (magic.shape != MagicShape::Projectile));
			for (const std::string* file : { &magic.sound.charge, &magic.sound.cast, &magic.sound.hit })
			{
				if (file->empty()) { continue; }
				std::FILE* fp = std::fopen((g_gameDir + "/" + *file).c_str(), "rb");
				CHECK(fp != nullptr);
				if (fp != nullptr) { std::fclose(fp); }
			}
		}
	}

	CHECK(t.IndexOf("Nothing") == -1);
	CHECK(t.IndexOf("FireBall") == 0 && t.IndexOf("DarkOrb") == 5);

	// 正しい最小の入力(Cone / Nova / mpCost 0 は可)
	CHECK(LoadsOk(MagicJson(GOOD_PROJ)));
	CHECK(LoadsOk(MagicJson(MagicEntry("Wind", "Cone", "\"range\": 4, \"angle\": 70"))));
	CHECK(LoadsOk(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3"))));
	CHECK(LoadsOk(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3", "0"))));
	CHECK(LoadsOk(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"speed\": 5"))));   // 形に使わない項目は無視する

	// 壊した入力
	const std::string proj = GOOD_PROJ;
	CHECK(MagicFails("{ }", "magics"));
	CHECK(MagicFails("{ \"magics\": {} }", "magics"));
	CHECK(MagicFails("これは JSON ではない", "ファイル全体"));
	CHECK(MagicFails("{ \"magics\": [], \"bogus\": 1 }", "bogus"));
	CHECK(MagicFails(MagicJson("5"), "magics[0]"));
	// 必須項目なし
	CHECK(MagicFails(MagicJson("{ \"name\": \"a\", \"attribute\": \"Fire\", \"shape\": \"Nova\", \"power\": 1, \"mpCost\": 1, \"cooldown\": 1, \"range\": 1 }"), "magics[0].id"));
	CHECK(MagicFails(MagicJson("{ \"id\": \"A\", \"attribute\": \"Fire\", \"shape\": \"Nova\", \"power\": 1, \"mpCost\": 1, \"cooldown\": 1, \"range\": 1 }"), "name"));
	CHECK(MagicFails(MagicJson("{ \"id\": \"A\", \"name\": \"a\", \"shape\": \"Nova\", \"power\": 1, \"mpCost\": 1, \"cooldown\": 1, \"range\": 1 }"), "attribute"));
	CHECK(MagicFails(MagicJson("{ \"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"power\": 1, \"mpCost\": 1, \"cooldown\": 1, \"range\": 1 }"), "shape"));
	CHECK(MagicFails(MagicJson("{ \"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"shape\": \"Nova\", \"mpCost\": 1, \"cooldown\": 1, \"range\": 1 }"), "power"));
	CHECK(MagicFails(MagicJson("{ \"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"shape\": \"Nova\", \"power\": 1, \"cooldown\": 1, \"range\": 1 }"), "mpCost"));
	CHECK(MagicFails(MagicJson("{ \"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"shape\": \"Nova\", \"power\": 1, \"mpCost\": 1, \"range\": 1 }"), "cooldown"));
	// attribute
	CHECK(MagicFails(MagicJson(MagicEntry("None", "Nova", "\"range\": 3")), "attribute"));
	CHECK(MagicFails(MagicJson(MagicEntry("Water", "Nova", "\"range\": 3")), "Water"));
	// shape
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Laser", "\"range\": 3")), "Laser"));
	// 形ごとの必須項目
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", "\"range\": 8, \"radius\": 0.4")), "speed"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", "\"speed\": 8, \"radius\": 0.4")), "range"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", "\"speed\": 8, \"range\": 8")), "radius"));
	CHECK(MagicFails(MagicJson(MagicEntry("Wind", "Cone", "\"angle\": 70")), "range"));
	CHECK(MagicFails(MagicJson(MagicEntry("Wind", "Cone", "\"range\": 4")), "angle"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "")), "range"));
	// id
	CHECK(MagicFails(MagicJson(proj + ", " + proj), "重複"));
	CHECK(MagicFails(MagicJson("{ \"id\": \"\", \"name\": \"a\", \"attribute\": \"Fire\", \"shape\": \"Nova\", \"power\": 1, \"mpCost\": 1, \"cooldown\": 1, \"range\": 1 }"), "id"));
	// 型違い・範囲
	CHECK(MagicFails(MagicJson("{ \"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"shape\": \"Nova\", \"power\": \"x\", \"mpCost\": 1, \"cooldown\": 1, \"range\": 1 }"), "power"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3", "-1")), "mpCost"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": -3")), "range"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 0")), "range"));
	CHECK(MagicFails(MagicJson(MagicEntry("Wind", "Cone", "\"range\": 4, \"angle\": -70")), "angle"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", "\"speed\": -8, \"range\": 8, \"radius\": 0.4")), "speed"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", "\"speed\": 8, \"range\": 8, \"radius\": -0.4")), "radius"));
	CHECK(MagicFails(MagicJson("{ \"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"shape\": \"Nova\", \"power\": 0, \"mpCost\": 1, \"cooldown\": 1, \"range\": 1 }"), "power"));
	CHECK(MagicFails(MagicJson("{ \"id\": \"A\", \"name\": \"a\", \"attribute\": \"Fire\", \"shape\": \"Nova\", \"power\": 1, \"mpCost\": 1, \"cooldown\": -1, \"range\": 1 }"), "cooldown"));
	// 知らない項目名
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", "\"range\": 3, \"rangee\": 1")), "rangee"));
	CHECK(MagicFails(MagicJson(proj.substr(0, proj.size() - 2) + ", \"mp_cost\": 1 }"), "mp_cost"));
}

static void TestMagicDungeons()
{
	Section("魔法の評価用ダンジョンと宝箱の魔法 ID");
	MagicTable t;
	std::string error;
	CHECK(LoadMagicTable(DataPath("Magic.json"), t, error));
	EnemyTable enemies;
	CHECK(LoadEnemyTable(DataPath("Enemy.json"), enemies, error));

	const std::string dungeonDir = g_gameDir + "/Assets/MagicDungeon/Dungeons/";

	// 評価用ダンジョン: 検証を通り、宝箱 a / b / c が FireBall / WindCutter / Holy
	{
		DungeonData d;
		const bool ok = LoadDungeonData(dungeonDir + "DungeonTest_Magic.dungeon.json", d, error);
		if (!ok) { std::printf("  エラー: %s\n", error.c_str()); }
		CHECK(ok);
		if (ok)
		{
			CHECK(d.width == 16 && d.height == 10);
			CHECK(d.startX == 1 && d.startY == 4 && d.stairsX == 14 && d.stairsY == 8);
			CHECK(d.doors.empty());
			CHECK(d.chests.size() == 3);
			for (const DungeonData::Chest& c : d.chests) { CHECK(t.IndexOf(c.magic) >= 0); }
			CHECK(d.chests.size() == 3 && d.chests[0].id == 'a' && d.chests[0].magic == "FireBall");
			CHECK(d.chests.size() == 3 && d.chests[1].id == 'b' && d.chests[1].magic == "WindCutter");
			CHECK(d.chests.size() == 3 && d.chests[2].id == 'c' && d.chests[2].magic == "Holy");
			CHECK(d.enemies.size() == 4);
			for (const DungeonData::Enemy& e : d.enemies) { CHECK(enemies.Find(e.type) != nullptr && d.TileAt(e.x, e.y) == '.' && e.room == "R1"); }
		}
	}

	// Dungeon01 の宝箱 a〜f
	{
		DungeonData d;
		const bool ok = LoadDungeonData(dungeonDir + "Dungeon01.dungeon.json", d, error);
		if (!ok) { std::printf("  エラー: %s\n", error.c_str()); }
		CHECK(ok);
		if (ok)
		{
			// 18 種が 1 つずつ(14 §4)
			CHECK(d.chests.size() == 18);
			for (const MagicDef& magic : t.magics)
			{
				CHECK(std::count_if(d.chests.begin(), d.chests.end(), [&](const DungeonData::Chest& c) { return c.magic == magic.id; }) == 1);
			}
			for (const DungeonData::Chest& c : d.chests)
			{
				const bool found = t.IndexOf(c.magic) >= 0;
				if (!found) { std::printf("    宝箱 %c の魔法 '%s' が Magic.json に無い\n", c.id, c.magic.c_str()); }
				CHECK(found);
			}
		}
	}
}


// ---- T9 / T10 属性と相性 --------------------------------------------------
namespace
{
	const Attribute ALL_ATTRS[ATTRIBUTE_COUNT] = {
		Attribute::None, Attribute::Fire, Attribute::Wind, Attribute::Ice, Attribute::Thunder, Attribute::Light, Attribute::Dark };

	/** 同属性が効く表(03 §4。"Fire": ["Fire"] のように書き換えたもの)。None の敵だけは初期値のまま */
	const char* const SAME_ATTR_JSON =
		"{ \"effective\": { \"None\": [\"None\", \"Fire\", \"Wind\", \"Ice\", \"Thunder\", \"Light\", \"Dark\"], "
		"\"Fire\": [\"Fire\"], \"Ice\": [\"Ice\"], \"Wind\": [\"Wind\"], \"Thunder\": [\"Thunder\"], \"Light\": [\"Light\"], \"Dark\": [\"Dark\"] }, "
		"\"colors\": { \"None\": [0.6, 0.6, 0.6], \"Fire\": [0.9, 0.25, 0.15], \"Wind\": [0.3, 0.8, 0.35], \"Ice\": [0.45, 0.8, 0.95], "
		"\"Thunder\": [0.95, 0.85, 0.2], \"Light\": [0.95, 0.95, 0.9], \"Dark\": [0.5, 0.25, 0.7] } }";

	const char* const COLORS_JSON =
		"\"colors\": { \"None\": [0.6, 0.6, 0.6], \"Fire\": [0.9, 0.25, 0.15], \"Wind\": [0.3, 0.8, 0.35], \"Ice\": [0.45, 0.8, 0.95], "
		"\"Thunder\": [0.95, 0.85, 0.2], \"Light\": [0.95, 0.95, 0.9], \"Dark\": [0.5, 0.25, 0.7] }";

	const char* const EFFECTIVE_JSON =
		"\"effective\": { \"None\": [\"None\", \"Fire\", \"Wind\", \"Ice\", \"Thunder\", \"Light\", \"Dark\"], "
		"\"Fire\": [\"Ice\"], \"Ice\": [\"Fire\"], \"Wind\": [\"Thunder\"], \"Thunder\": [\"Wind\"], \"Light\": [\"Dark\"], \"Dark\": [\"Light\"] }";

	/** effective / colors の本文を差し替えられる Attribute.json の本文 */
	std::string AttrJson(const std::string& effective, const std::string& colors, const std::string& extra = "")
	{
		return "{ " + effective + ", " + colors + extra + " }";
	}

	bool AttrFails(const std::string& json, const char* expectInError)
	{
		AttributeTable t;
		std::string error;
		const bool ok = LoadAttributeTable(WriteTemp("bad_attribute.json", json), t, error);
		if (ok) { return false; }
		if (error.find(expectInError) == std::string::npos) { std::printf("    エラー文に '%s' が無い: %s\n", expectInError, error.c_str()); return false; }
		return true;
	}
}

static void TestCanDamage()
{
	Section("T9 相性の判定(7 x 7)");
	AttributeTable t;
	std::string error;
	const bool ok = LoadAttributeTable(DataPath("Attribute.json"), t, error);
	if (!ok) { std::printf("  エラー: %s\n", error.c_str()); }
	CHECK(ok);

	// 期待値の表(01 §3.2 の初期値)。enemy[行] <- attack[列]
	// 列順: None Fire Wind Ice Thunder Light Dark
	static const bool EXPECT[ATTRIBUTE_COUNT][ATTRIBUTE_COUNT] = {
		{ true,  true,  true,  true,  true,  true,  true  },    // None の敵: すべて通る
		{ false, false, false, true,  false, false, false },    // Fire <- Ice
		{ false, false, false, false, true,  false, false },    // Wind <- Thunder
		{ false, true,  false, false, false, false, false },    // Ice <- Fire
		{ false, false, true,  false, false, false, false },    // Thunder <- Wind
		{ false, false, false, false, false, false, true  },    // Light <- Dark
		{ false, false, false, false, false, true,  false },    // Dark <- Light
	};
	int32_t mismatches = 0;
	for (int32_t e = 0; e < ATTRIBUTE_COUNT; ++e)
	{
		for (int32_t a = 0; a < ATTRIBUTE_COUNT; ++a)
		{
			const bool got = rules::CanDamage(ALL_ATTRS[e], ALL_ATTRS[a], t);
			if (got != EXPECT[e][a]) { ++mismatches; std::printf("    敵 %s <- 攻撃 %s: 期待 %d 結果 %d\n", AttributeToString(ALL_ATTRS[e]), AttributeToString(ALL_ATTRS[a]), EXPECT[e][a], got); }
			CHECK(got == EXPECT[e][a]);
		}
	}
	CHECK(mismatches == 0);

	// 名指しの確認
	CHECK(rules::CanDamage(Attribute::Fire, Attribute::Ice, t));
	CHECK(rules::CanDamage(Attribute::Ice, Attribute::Fire, t));
	CHECK(rules::CanDamage(Attribute::Wind, Attribute::Thunder, t));
	CHECK(rules::CanDamage(Attribute::Thunder, Attribute::Wind, t));
	CHECK(rules::CanDamage(Attribute::Light, Attribute::Dark, t));
	CHECK(rules::CanDamage(Attribute::Dark, Attribute::Light, t));
	CHECK(!rules::CanDamage(Attribute::Fire, Attribute::Fire, t));    // 同属性は通らない

	// 物理(None の攻撃)は None の敵にだけ通り、他の 6 属性の敵には通らない
	CHECK(rules::CanDamage(Attribute::None, Attribute::None, t));
	for (int32_t e = 1; e < ATTRIBUTE_COUNT; ++e) { CHECK(!rules::CanDamage(ALL_ATTRS[e], Attribute::None, t)); }
	// None の敵には 7 属性すべてが通る
	for (int32_t a = 0; a < ATTRIBUTE_COUNT; ++a) { CHECK(rules::CanDamage(Attribute::None, ALL_ATTRS[a], t)); }

	// 範囲外の値は false
	CHECK(!rules::CanDamage(static_cast<Attribute>(99), Attribute::Fire, t));
	CHECK(!rules::CanDamage(Attribute::None, static_cast<Attribute>(-1), t));
}

static void TestCanDamageSwap()
{
	Section("T10 表だけで相性が入れ替わる");
	AttributeTable normal, same;
	std::string error;
	CHECK(LoadAttributeTable(DataPath("Attribute.json"), normal, error));
	const bool ok = LoadAttributeTable(WriteTemp("same_attribute.json", SAME_ATTR_JSON), same, error);
	if (!ok) { std::printf("  エラー: %s\n", error.c_str()); }
	CHECK(ok);

	// 初期値: Fire <- Ice だけ。同属性の表: Fire <- Fire だけ
	CHECK(rules::CanDamage(Attribute::Fire, Attribute::Ice, normal) && !rules::CanDamage(Attribute::Fire, Attribute::Fire, normal));
	CHECK(rules::CanDamage(Attribute::Fire, Attribute::Fire, same) && !rules::CanDamage(Attribute::Fire, Attribute::Ice, same));
	// 6 属性すべてで入れ替わる(同属性だけが通る)。None の敵は変わらない
	for (int32_t e = 1; e < ATTRIBUTE_COUNT; ++e)
	{
		for (int32_t a = 0; a < ATTRIBUTE_COUNT; ++a) { CHECK(rules::CanDamage(ALL_ATTRS[e], ALL_ATTRS[a], same) == (e == a)); }
	}
	for (int32_t a = 0; a < ATTRIBUTE_COUNT; ++a) { CHECK(rules::CanDamage(Attribute::None, ALL_ATTRS[a], same)); }
	// 空配列は可(何も通らない)
	{
		AttributeTable t;
		const std::string eff = "\"effective\": { \"None\": [], \"Fire\": [], \"Ice\": [], \"Wind\": [], \"Thunder\": [], \"Light\": [], \"Dark\": [] }";
		CHECK(LoadAttributeTable(WriteTemp("empty_attribute.json", AttrJson(eff, COLORS_JSON)), t, error));
		for (int32_t e = 0; e < ATTRIBUTE_COUNT; ++e)
		{
			for (int32_t a = 0; a < ATTRIBUTE_COUNT; ++a) { CHECK(!rules::CanDamage(ALL_ATTRS[e], ALL_ATTRS[a], t)); }
		}
	}
}

static void TestAttributeTable()
{
	Section("Attribute.json と属性 ID");

	// ParseAttribute / AttributeToString の往復
	static const char* const NAMES[ATTRIBUTE_COUNT] = { "None", "Fire", "Wind", "Ice", "Thunder", "Light", "Dark" };
	for (int32_t i = 0; i < ATTRIBUTE_COUNT; ++i)
	{
		CHECK(std::strcmp(AttributeToString(ALL_ATTRS[i]), NAMES[i]) == 0);
		Attribute a = Attribute::Dark;
		CHECK(ParseAttribute(NAMES[i], a) && a == ALL_ATTRS[i]);
		CHECK(ParseAttribute(AttributeToString(ALL_ATTRS[i]), a) && a == ALL_ATTRS[i]);
	}
	{
		Attribute a = Attribute::Ice;
		CHECK(!ParseAttribute("Water", a) && a == Attribute::Ice);    // 失敗しても変えない
		CHECK(!ParseAttribute("", a) && !ParseAttribute("fire", a) && a == Attribute::Ice);
	}

	// 実際の Attribute.json の colors
	AttributeTable t;
	std::string error;
	CHECK(LoadAttributeTable(DataPath("Attribute.json"), t, error));
	// 並びは None Fire Wind Ice Thunder Light Dark(enum の順)
	static const float COLORS_BY_ENUM[ATTRIBUTE_COUNT][3] = {
		{ 0.6f, 0.6f, 0.6f }, { 0.9f, 0.25f, 0.15f }, { 0.3f, 0.8f, 0.35f }, { 0.45f, 0.8f, 0.95f },
		{ 0.95f, 0.85f, 0.2f }, { 0.95f, 0.95f, 0.9f }, { 0.5f, 0.25f, 0.7f } };
	for (int32_t i = 0; i < ATTRIBUTE_COUNT; ++i)
	{
		for (int32_t c = 0; c < 3; ++c) { CHECK(Near(t.colors[i][c], COLORS_BY_ENUM[i][c])); }
	}

	// 正しい入力
	CHECK(LoadAttributeTable(WriteTemp("ok_attribute.json", AttrJson(EFFECTIVE_JSON, COLORS_JSON)), t, error));

	// 壊した入力
	const std::string eff = EFFECTIVE_JSON, col = COLORS_JSON;
	CHECK(AttrFails("これは JSON ではない", "ファイル全体"));
	CHECK(AttrFails("[]", "ファイル全体"));
	CHECK(AttrFails("{ " + col + " }", "effective"));                               // effective なし
	CHECK(AttrFails("{ " + eff + " }", "colors"));                                  // colors なし
	CHECK(AttrFails(AttrJson("\"effective\": []", col), "effective"));              // 型違い
	CHECK(AttrFails(AttrJson(eff, "\"colors\": 5"), "colors"));
	// effective のキー不足
	CHECK(AttrFails(AttrJson("\"effective\": { \"None\": [\"None\"], \"Fire\": [\"Ice\"], \"Ice\": [\"Fire\"], \"Wind\": [\"Thunder\"], \"Thunder\": [\"Wind\"], \"Light\": [\"Dark\"] }", col), "effective.Dark"));
	CHECK(AttrFails(AttrJson("\"effective\": { }", col), "effective.None"));
	// effective の値
	CHECK(AttrFails(AttrJson("\"effective\": { \"None\": [\"None\"], \"Fire\": [\"Ice\", \"Water\"], \"Ice\": [], \"Wind\": [], \"Thunder\": [], \"Light\": [], \"Dark\": [] }", col), "effective.Fire[1]"));   // 知らない属性 ID
	CHECK(AttrFails(AttrJson("\"effective\": { \"None\": [\"None\"], \"Fire\": [\"Ice\", \"Ice\"], \"Ice\": [], \"Wind\": [], \"Thunder\": [], \"Light\": [], \"Dark\": [] }", col), "effective.Fire[1]"));      // 重複
	CHECK(AttrFails(AttrJson("\"effective\": { \"None\": [\"None\"], \"Fire\": [\"Ice\", \"Ice\"], \"Ice\": [], \"Wind\": [], \"Thunder\": [], \"Light\": [], \"Dark\": [] }", col), "重複"));
	CHECK(AttrFails(AttrJson("\"effective\": { \"None\": [\"None\"], \"Fire\": [5], \"Ice\": [], \"Wind\": [], \"Thunder\": [], \"Light\": [], \"Dark\": [] }", col), "effective.Fire[0]"));                       // 要素の型違い
	CHECK(AttrFails(AttrJson("\"effective\": { \"None\": [\"None\"], \"Fire\": \"Ice\", \"Ice\": [], \"Wind\": [], \"Thunder\": [], \"Light\": [], \"Dark\": [] }", col), "effective.Fire"));                    // 値が配列でない
	CHECK(AttrFails(AttrJson("\"effective\": { \"None\": [], \"Fire\": [], \"Ice\": [], \"Wind\": [], \"Thunder\": [], \"Light\": [], \"Dark\": [], \"Water\": [] }", col), "effective.Water"));                // 知らないキー
	// colors のキー不足・知らないキー
	CHECK(AttrFails(AttrJson(eff, "\"colors\": { \"None\": [0.6, 0.6, 0.6], \"Fire\": [0.9, 0.25, 0.15], \"Wind\": [0.3, 0.8, 0.35], \"Thunder\": [0.95, 0.85, 0.2], \"Light\": [0.95, 0.95, 0.9], \"Dark\": [0.5, 0.25, 0.7] }"), "colors.Ice"));
	CHECK(AttrFails(AttrJson(eff, "\"colors\": { }"), "colors.None"));
	CHECK(AttrFails(AttrJson(eff, "\"colors\": { \"None\": [0.6, 0.6, 0.6], \"Fire\": [0.9, 0.25, 0.15], \"Wind\": [0.3, 0.8, 0.35], \"Ice\": [0.45, 0.8, 0.95], \"Thunder\": [0.95, 0.85, 0.2], \"Light\": [0.95, 0.95, 0.9], \"Dark\": [0.5, 0.25, 0.7], \"Water\": [0, 0, 1] }"), "colors.Water"));
	// colors の値
	CHECK(AttrFails(AttrJson(eff, "\"colors\": { \"None\": [0.6, 0.6, 0.6], \"Fire\": [0.9, 0.25, 0.15], \"Wind\": [0.3, 0.8, 0.35], \"Ice\": [0.45, 0.8], \"Thunder\": [0.95, 0.85, 0.2], \"Light\": [0.95, 0.95, 0.9], \"Dark\": [0.5, 0.25, 0.7] }"), "colors.Ice"));          // 2 つ
	CHECK(AttrFails(AttrJson(eff, "\"colors\": { \"None\": [0.6, 0.6, 0.6], \"Fire\": [0.9, 0.25, 0.15], \"Wind\": [0.3, 0.8, 0.35], \"Ice\": [0.45, 0.8, 0.95, 1.0], \"Thunder\": [0.95, 0.85, 0.2], \"Light\": [0.95, 0.95, 0.9], \"Dark\": [0.5, 0.25, 0.7] }"), "colors.Ice"));   // 4 つ
	CHECK(AttrFails(AttrJson(eff, "\"colors\": { \"None\": [0.6, 0.6, 0.6], \"Fire\": [1.5, 0.25, 0.15], \"Wind\": [0.3, 0.8, 0.35], \"Ice\": [0.45, 0.8, 0.95], \"Thunder\": [0.95, 0.85, 0.2], \"Light\": [0.95, 0.95, 0.9], \"Dark\": [0.5, 0.25, 0.7] }"), "colors.Fire[0]"));   // 範囲外
	CHECK(AttrFails(AttrJson(eff, "\"colors\": { \"None\": [0.6, 0.6, 0.6], \"Fire\": [0.9, -0.1, 0.15], \"Wind\": [0.3, 0.8, 0.35], \"Ice\": [0.45, 0.8, 0.95], \"Thunder\": [0.95, 0.85, 0.2], \"Light\": [0.95, 0.95, 0.9], \"Dark\": [0.5, 0.25, 0.7] }"), "colors.Fire[1]"));
	CHECK(AttrFails(AttrJson(eff, "\"colors\": { \"None\": [0.6, 0.6, 0.6], \"Fire\": [0.9, \"a\", 0.15], \"Wind\": [0.3, 0.8, 0.35], \"Ice\": [0.45, 0.8, 0.95], \"Thunder\": [0.95, 0.85, 0.2], \"Light\": [0.95, 0.95, 0.9], \"Dark\": [0.5, 0.25, 0.7] }"), "colors.Fire[1]"));    // 型違い
	CHECK(AttrFails(AttrJson(eff, "\"colors\": { \"None\": 0.6, \"Fire\": [0.9, 0.25, 0.15], \"Wind\": [0.3, 0.8, 0.35], \"Ice\": [0.45, 0.8, 0.95], \"Thunder\": [0.95, 0.85, 0.2], \"Light\": [0.95, 0.95, 0.9], \"Dark\": [0.5, 0.25, 0.7] }"), "colors.None"));
	// トップレベルの知らない項目名
	CHECK(AttrFails(AttrJson(eff, col, ", \"bogus\": 1"), "bogus"));
	// 境界(0 と 1 は可)
	{
		AttributeTable b;
		const std::string edge = "\"colors\": { \"None\": [0, 0, 0], \"Fire\": [1, 1, 1], \"Wind\": [0.3, 0.8, 0.35], \"Ice\": [0.45, 0.8, 0.95], \"Thunder\": [0.95, 0.85, 0.2], \"Light\": [0.95, 0.95, 0.9], \"Dark\": [0.5, 0.25, 0.7] }";
		CHECK(LoadAttributeTable(WriteTemp("edge_attribute.json", AttrJson(eff, edge)), b, error));
		CHECK(Near(b.colors[0][0], 0.0f) && Near(b.colors[1][2], 1.0f));
	}

	// Enemy.json / Magic.json の属性がすべて解ける
	EnemyTable enemies;
	CHECK(LoadEnemyTable(DataPath("Enemy.json"), enemies, error));
	CHECK(!enemies.enemies.empty());
	for (const EnemyDef& e : enemies.enemies)
	{
		Attribute a = Attribute::None;
		const bool parsed = ParseAttribute(e.attribute, a);
		if (!parsed) { std::printf("    敵 %s の属性 '%s' が解けない\n", e.id.c_str(), e.attribute.c_str()); }
		CHECK(parsed);
	}
	MagicTable magics;
	CHECK(LoadMagicTable(DataPath("Magic.json"), magics, error));
	CHECK(!magics.magics.empty());
	for (const MagicDef& m : magics.magics)
	{
		Attribute a = Attribute::None;
		const bool parsed = ParseAttribute(m.attribute, a);
		if (!parsed) { std::printf("    魔法 %s の属性 '%s' が解けない\n", m.id.c_str(), m.attribute.c_str()); }
		CHECK(parsed && a != Attribute::None);
	}
}


// ---- T15 魔法のエフェクト fx(03 §2.1・07) -----------------------------------
static void TestMagicFx()
{
	Section("T15 Magic.json の fx の読み込みと検証");

	const std::string proj = "\"speed\": 10, \"range\": 8, \"radius\": 0.4";
	const std::string cone = "\"range\": 4, \"angle\": 70";
	const std::string nova = "\"range\": 3";
	auto Fx = [](const std::string& body) { return ", \"fx\": { " + body + " }"; };
	const std::string cast = "\"cast\": { \"file\": \"Assets/A_Cast.particle\", \"lifetime\": 0.5 }";
	const std::string body = "\"body\": { \"file\": \"Assets/A_Body.particle\" }";
	const std::string hit  = "\"hit\": { \"file\": \"Assets/A_Hit.particle\", \"lifetime\": 0.8 }";
	const std::string area = "\"area\": { \"file\": \"Assets/A_Area.particle\", \"lifetime\": 1.0 }";

	// fx が無い(今までどおり)/ 形ごとに使える項目
	CHECK(LoadsOk(MagicJson(MagicEntry("Fire", "Projectile", proj))));
	CHECK(LoadsOk(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx(cast + ", " + body + ", " + hit)))));
	CHECK(LoadsOk(MagicJson(MagicEntry("Wind", "Cone", cone + Fx(cast + ", " + area)))));
	CHECK(LoadsOk(MagicJson(MagicEntry("Light", "Nova", nova + Fx(area)))));
	CHECK(LoadsOk(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx("")))));

	// 読んだ値
	{
		MagicTable t;
		std::string error;
		CHECK(LoadMagicTable(WriteTemp("fx_magic.json", MagicJson(MagicEntry("Fire", "Projectile", proj + Fx(cast + ", " + body + ", " + hit)))), t, error));
		CHECK(t.magics.size() == 1);
		const MagicFx& fx = t.magics[0].fx;
		CHECK(fx.cast.IsSet() && fx.cast.file == "Assets/A_Cast.particle" && fx.cast.lifetime == 0.5f);
		CHECK(fx.body.IsSet() && fx.body.file == "Assets/A_Body.particle" && fx.body.lifetime == 0.0f);
		CHECK(fx.hit.IsSet() && fx.hit.lifetime == 0.8f);
		CHECK(!fx.area.IsSet());
	}

	// 形に使えない項目はエラー
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx(area))), "fx.area"));
	CHECK(MagicFails(MagicJson(MagicEntry("Wind", "Cone", cone + Fx(body))), "fx.body"));
	CHECK(MagicFails(MagicJson(MagicEntry("Wind", "Cone", cone + Fx(hit))), "fx.hit"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", nova + Fx(body))), "fx.body"));
	CHECK(LoadsOk(MagicJson(MagicEntry("Fire", "Beam", "\"range\": 8, \"width\": 2" + Fx(area + ", " + hit)))));   // 光線の先
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Beam", "\"range\": 8, \"width\": 2" + Fx(body))), "fx.body"));

	// 部屋へ散らす演出
	const std::string scatter = "\"scatter\": { \"file\": \"a\", \"lifetime\": 1, \"count\": 8, \"start\": 0, \"duration\": 1, \"reach\": 5 }";
	CHECK(LoadsOk(MagicJson(MagicEntry("Light", "Nova", nova + Fx(scatter)))));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", nova + Fx("\"scatter\": { \"file\": \"a\", \"lifetime\": 1, \"count\": 8, \"start\": 0, \"duration\": 1 }"))), "fx.scatter.reach"));
	CHECK(MagicFails(MagicJson(MagicEntry("Light", "Nova", nova + Fx("\"scatter\": { \"file\": \"a\", \"lifetime\": 1, \"count\": 0, \"start\": 0, \"duration\": 1, \"reach\": 5 }"))), "fx.scatter.count"));

	// 知らない項目名・型違い
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx("\"cats\": {}"))), "fx.cats"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", proj + ", \"fx\": 1")), "fx"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx("\"cast\": 1"))), "fx.cast"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx("\"cast\": { \"file\": \"a\", \"lifetime\": 1, \"x\": 1 }"))), "fx.cast.x"));

	// file と lifetime
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx("\"cast\": { \"lifetime\": 1 }"))), "fx.cast.file"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx("\"cast\": { \"file\": \"\", \"lifetime\": 1 }"))), "fx.cast.file"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx("\"cast\": { \"file\": \"a\" }"))), "fx.cast.lifetime"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx("\"cast\": { \"file\": \"a\", \"lifetime\": 0 }"))), "fx.cast.lifetime"));
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx("\"hit\": { \"file\": \"a\", \"lifetime\": -1 }"))), "fx.hit.lifetime"));
	// body に lifetime を書くとエラー
	CHECK(MagicFails(MagicJson(MagicEntry("Fire", "Projectile", proj + Fx("\"body\": { \"file\": \"a\", \"lifetime\": 1 }"))), "fx.body.lifetime"));

	// 実際の Magic.json が読める
	{
		MagicTable t;
		std::string error;
		CHECK(LoadMagicTable(DataPath("Magic.json"), t, error));
	}
}

// ---- T16 敵・主人公の物理攻撃の fx(08 §4) -----------------------------------
static void TestEnemyGrowthFx()
{
	Section("T16 Enemy.json / Growth.json の fx の読み込みと検証");

	const std::string good = GOOD_FIELDS;
	auto EFx = [&good](const std::string& body) { return good + ", \"fx\": { " + body + " }"; };
	const std::string hit    = "\"hit\": { \"file\": \"Assets/E_Hit.particle\", \"lifetime\": 0.6 }";
	const std::string guard  = "\"guard\": { \"file\": \"Assets/E_Guard.particle\", \"lifetime\": 0.5 }";
	const std::string defeat = "\"defeat\": { \"file\": \"Assets/E_Defeat.particle\", \"lifetime\": 1.2 }";
	const std::string windup = "\"windup\": { \"file\": \"Assets/E_Windup.particle\", \"lifetime\": 0.5 }";
	const std::string attack = "\"attack\": { \"file\": \"Assets/E_Attack.particle\", \"lifetime\": 0.7 }";

	// 正しい fx が読める
	{
		EnemyTable t;
		std::string error;
		const bool ok = LoadEnemyTable(WriteTemp("fx_enemy.json", EnemyJson(EFx(hit + ", " + guard + ", " + defeat + ", " + windup + ", " + attack))), t, error);
		if (!ok) { std::printf("    読み込み失敗: %s\n", error.c_str()); }
		CHECK(ok);
		CHECK(t.enemies.size() == 1);
		if (ok && t.enemies.size() == 1)
		{
			const EnemyFx&        fx     = t.enemies[0].fx;
			const EnemyAttackDef& single = t.enemies[0].attacks[0];
			CHECK(fx.hit.IsSet() && fx.hit.file == "Assets/E_Hit.particle" && Near(fx.hit.lifetime, 0.6f));
			CHECK(fx.guard.IsSet() && fx.guard.file == "Assets/E_Guard.particle" && Near(fx.guard.lifetime, 0.5f));
			CHECK(fx.defeat.IsSet() && Near(fx.defeat.lifetime, 1.2f));
			CHECK(single.fxWindup.IsSet() && Near(single.fxWindup.lifetime, 0.5f));   // 敵の windup(既定 0.5)と同じ長さは可
			CHECK(single.fxAttack.IsSet() && Near(single.fxAttack.lifetime, 0.7f));
		}
	}
	// 一部だけ・空の fx
	{
		EnemyTable t;
		std::string error;
		CHECK(LoadEnemyTable(WriteTemp("fx_enemy_part.json", EnemyJson(EFx(hit))), t, error));
		CHECK(t.enemies.size() == 1 && t.enemies[0].fx.hit.IsSet() && !t.enemies[0].fx.guard.IsSet() && !t.enemies[0].fx.defeat.IsSet()
		      && !t.enemies[0].attacks[0].fxWindup.IsSet() && !t.enemies[0].attacks[0].fxAttack.IsSet());
		CHECK(LoadEnemyTable(WriteTemp("fx_enemy_empty.json", EnemyJson(EFx(""))), t, error));
	}
	// fx を省略したら全部 IsSet() が false
	{
		EnemyTable t;
		std::string error;
		CHECK(LoadEnemyTable(WriteTemp("fx_enemy_none.json", EnemyJson(good)), t, error));
		CHECK(t.enemies.size() == 1);
		if (t.enemies.size() == 1)
		{
			const EnemyFx& fx = t.enemies[0].fx;
			CHECK(!fx.hit.IsSet() && !fx.guard.IsSet() && !fx.defeat.IsSet());
			CHECK(!t.enemies[0].attacks[0].fxWindup.IsSet() && !t.enemies[0].attacks[0].fxAttack.IsSet());
		}
	}
	// windup の長さは敵の windup が基準(windup を長くすれば、長い lifetime が要る)
	CHECK(LoadsEnemyOk(EnemyJson(good + ", \"windup\": 0.8, \"fx\": { \"windup\": { \"file\": \"a\", \"lifetime\": 0.8 } }")));

	// 不正な形
	CHECK(EnemyFails(EnemyJson(good + ", \"fx\": 1"), "fx"));
	CHECK(EnemyFails(EnemyJson(EFx("\"hit\": 1")), "fx.hit"));
	CHECK(EnemyFails(EnemyJson(EFx("\"hit\": { \"lifetime\": 1 }")), "fx.hit.file"));
	CHECK(EnemyFails(EnemyJson(EFx("\"hit\": { \"file\": \"\", \"lifetime\": 1 }")), "fx.hit.file"));
	CHECK(EnemyFails(EnemyJson(EFx("\"guard\": { \"file\": \"a\" }")), "fx.guard.lifetime"));
	CHECK(EnemyFails(EnemyJson(EFx("\"defeat\": { \"file\": \"a\", \"lifetime\": 0 }")), "fx.defeat.lifetime"));
	CHECK(EnemyFails(EnemyJson(EFx("\"attack\": { \"file\": \"a\", \"lifetime\": -1 }")), "fx.attack.lifetime"));
	CHECK(EnemyFails(EnemyJson(EFx("\"cats\": {}")), "fx.cats"));                                                         // fx の中の不明なキー
	CHECK(EnemyFails(EnemyJson(EFx("\"hit\": { \"file\": \"a\", \"lifetime\": 1, \"x\": 1 }")), "fx.hit.x"));
	CHECK(EnemyFails(EnemyJson(EFx("\"windup\": { \"file\": \"a\", \"lifetime\": 0.4 }")), "fx.windup.lifetime"));         // 既定の windup 0.5 未満
	CHECK(EnemyFails(EnemyJson(good + ", \"windup\": 0.8, \"fx\": { \"windup\": { \"file\": \"a\", \"lifetime\": 0.7 } }"), "fx.windup.lifetime"));
	// fx の外の不明なキーは今までどおり調べない
	CHECK(LoadsEnemyOk(EnemyJson(good + ", \"bogus\": 1")));

	// Growth.json の melee.fx.swing
	{
		GJ g;
		g.melee = "\"melee\": { \"range\": 1.6, \"angle\": 100.0, \"cooldown\": 0.45, \"fx\": { \"swing\": { \"file\": \"Assets/P_Swing.particle\", \"lifetime\": 0.4 } } }, ";
		bool ok = false;
		const GrowthTable t = LoadGJ(g, &ok);
		CHECK(ok);
		CHECK(t.melee.fx.swing.IsSet() && t.melee.fx.swing.file == "Assets/P_Swing.particle" && Near(t.melee.fx.swing.lifetime, 0.4f));
		CHECK(Near(t.melee.range, 1.6f) && Near(t.melee.cooldown, 0.45f));
	}
	{
		bool ok = false;
		const GrowthTable t = LoadGJ(GJ(), &ok);    // fx 省略
		CHECK(ok && !t.melee.fx.swing.IsSet());
	}
	{
		GJ g;
		g.melee = "\"melee\": { \"range\": 1.6, \"angle\": 100.0, \"cooldown\": 0.45, \"fx\": { } }, ";
		bool ok = false;
		const GrowthTable t = LoadGJ(g, &ok);
		CHECK(ok && !t.melee.fx.swing.IsSet());
	}
	{
		const std::string head = "\"melee\": { \"range\": 1.6, \"angle\": 100.0, \"cooldown\": 0.45, \"fx\": ";
		GJ g;
		g.melee = head + "1 }, ";                                                                                    CHECK(GJFails(g, "melee.fx"));
		g.melee = head + "{ \"swing\": 1 } }, ";                                                                    CHECK(GJFails(g, "melee.fx.swing"));
		g.melee = head + "{ \"swing\": { \"lifetime\": 1 } } }, ";                                                  CHECK(GJFails(g, "melee.fx.swing.file"));
		g.melee = head + "{ \"swing\": { \"file\": \"\", \"lifetime\": 1 } } }, ";                                  CHECK(GJFails(g, "melee.fx.swing.file"));
		g.melee = head + "{ \"swing\": { \"file\": \"a\" } } }, ";                                                  CHECK(GJFails(g, "melee.fx.swing.lifetime"));
		g.melee = head + "{ \"swing\": { \"file\": \"a\", \"lifetime\": 0 } } }, ";                                 CHECK(GJFails(g, "melee.fx.swing.lifetime"));
		g.melee = head + "{ \"swing\": { \"file\": \"a\", \"lifetime\": 1, \"x\": 1 } } }, ";                       CHECK(GJFails(g, "melee.fx.swing.x"));
		g.melee = head + "{ \"cats\": {} } }, ";                                                                    CHECK(GJFails(g, "melee.fx.cats"));    // fx の中の不明なキー
	}

	// 実データ(fx はまだ無くても読める)
	{
		EnemyTable t;
		GrowthTable g;
		std::string error;
		CHECK(LoadEnemyTable(DataPath("Enemy.json"), t, error));
		CHECK(LoadGrowthTable(DataPath("Growth.json"), g, error));
	}
}





// ---- T14 詰み防止(階段へ届くか) -------------------------------------------
static void TestCanReachStairs()
{
	Section("T14 詰み防止(CanReachStairs)");
	std::string error;
	EnemyTable enemies;
	MagicTable magics;
	AttributeTable attributes;
	CHECK(LoadEnemyTable(DataPath("Enemy.json"), enemies, error));
	CHECK(LoadMagicTable(DataPath("Magic.json"), magics, error));
	CHECK(LoadAttributeTable(DataPath("Attribute.json"), attributes, error));

	DungeonData real;
	const bool ok = LoadDungeonData(g_gameDir + "/Assets/MagicDungeon/Dungeons/Dungeon01.dungeon.json", real, error);
	if (!ok) { std::printf("  エラー: %s\n", error.c_str()); }
	CHECK(ok);
	if (ok)
	{
		// 実データは階段に届く
		CHECK(rules::CanReachStairs(real, enemies, magics, attributes));

		// 宝箱も全部に届く。試練の宝物庫(m〜r)は、その属性の 1・2 段階目を両方取り除くと届かず、片方あれば届く(14 §4)
		for (const DungeonData::Chest& c : real.chests) { CHECK(rules::CanReachChest(real, enemies, magics, attributes, c.id)); }
		CHECK(!rules::CanReachChest(real, enemies, magics, attributes, 'z'));
		for (const DungeonData::Chest& vault : real.chests)
		{
			const int32_t index = magics.IndexOf(vault.magic);
			if (index < 0 || magics.magics[static_cast<uint32_t>(index)].level != 3) { continue; }
			const int32_t column = GetMagicCell(magics.magics[static_cast<uint32_t>(index)]) % MAGIC_ATTRIBUTE_COUNT;
			const std::string first  = magics.magics[static_cast<uint32_t>(magics.FindByCell(column))].id;
			const std::string second = magics.magics[static_cast<uint32_t>(magics.FindByCell(column + MAGIC_ATTRIBUTE_COUNT))].id;
			const auto without = [&](const bool removeFirst, const bool removeSecond)
			{
				DungeonData d = real;
				d.chests.erase(std::remove_if(d.chests.begin(), d.chests.end(), [&](const DungeonData::Chest& c)
					{ return (removeFirst && c.magic == first) || (removeSecond && c.magic == second); }), d.chests.end());
				return rules::CanReachChest(d, enemies, magics, attributes, vault.id);
			};
			CHECK(!without(true, true) && without(false, true));
			// 1 段階目だけを外すと、そこまでの道に要る属性(炎・雷など)では手前で止まることがあるので、寄り道だけで使う風・氷で確かめる
			if (column == 1 || column == 2) { CHECK(without(true, false)); }
		}

		// 宝箱 a(ファイアボール)を無くすと R2 のアイスゴーレムに物理も他の魔法も効かず、扉 1 が開かない
		DungeonData noFire = real;
		for (uint32_t i = 0; i < static_cast<uint32_t>(noFire.chests.size()); ++i)
		{
			if (noFire.chests[i].id == 'a') { noFire.chests.erase(noFire.chests.begin() + static_cast<std::ptrdiff_t>(i)); break; }
		}
		CHECK(noFire.chests.size() == real.chests.size() - 1);
		CHECK(!rules::CanReachStairs(noFire, enemies, magics, attributes));

		// 全宝箱を外しても届かない
		DungeonData noChests = real;
		noChests.chests.clear();
		CHECK(!rules::CanReachStairs(noChests, enemies, magics, attributes));
	}

	// 扉が無い最小の地図: 階段に届けば true、壁で隔てられていれば false
	{
		DungeonData d;
		d.map = { "#####", "#S.G#", "#####" };
		d.width = 5; d.height = 3;
		d.startX = 1; d.startY = 1; d.stairsX = 3; d.stairsY = 1;
		CHECK(rules::CanReachStairs(d, enemies, magics, attributes));

		d.map = { "#####", "#S#G#", "#####" };
		CHECK(!rules::CanReachStairs(d, enemies, magics, attributes));
	}
}


// ---- T17 グループのビット(06 §1) ------------------------------------------
static void TestGroupBits()
{
	Section("T17 グループのビット(Types.h)");
	using namespace app::md::group;

	// 1 ビットずつで、互いに重ならない(static_assert と同じことを実行時にも確かめる)
	const aq::ecs::GroupMask bits[] = { PLAYER, ENEMY, PROJECTILE, GAMEPLAY };
	aq::ecs::GroupMask used = 0;
	for (const aq::ecs::GroupMask bit : bits)
	{
		CHECK(bit != 0 && (bit & (bit - 1)) == 0);
		CHECK((used & bit) == 0);
		used |= bit;
	}
	CHECK(aq::ecs::GroupMasksAreUnique({ PLAYER, ENEMY, PROJECTILE, GAMEPLAY }));
	CHECK(!aq::ecs::GroupMasksAreUnique({ PLAYER, PLAYER }));

	// 「対象」は 0〜7、「処理」は 8〜15(アプリの規則)
	CHECK(GetBitIndex(PLAYER) <= 7 && GetBitIndex(ENEMY) <= 7 && GetBitIndex(PROJECTILE) <= 7);
	CHECK(GetBitIndex(GAMEPLAY) >= 8 && GetBitIndex(GAMEPLAY) <= 15);

	// まとまりの中身
	CHECK(ACTORS == (PLAYER | ENEMY | PROJECTILE));
	CHECK(PAUSE_GAMEPLAY == (GAMEPLAY | PLAYER | ENEMY | PROJECTILE));
}


// ---- T20 回避(12) ----------------------------------------------------------
static void TestDodge()
{
	Section("T20 回避(CalcDodgeStep・IsDodgeInvincible・IsJustDodge・Growth.json の dodge)");
	const DodgeDef def;

	// フレームの長さによらず、合計が距離になる。どのフレームも後ろへは戻らず、だんだん遅くなる
	for (const float fps : { 30.0f, 60.0f, 144.0f })
	{
		float total = 0.0f, last = 100.0f;
		bool  slowing = true;
		for (float t = 0.0f; t < def.duration; t += 1.0f / fps)
		{
			const float step = rules::CalcDodgeStep(def, t, 1.0f / fps);
			slowing = slowing && step >= 0.0f && step <= last + 1.0e-5f;
			last    = step;
			total  += step;
		}
		CHECK(std::fabs(total - def.distance) < 0.001f);
		CHECK(slowing);
	}
	{
		// 長さがばらつくフレーム
		const float dts[] = { 0.004f, 0.03f, 0.007f, 0.05f, 0.016f, 0.09f, 0.002f, 0.12f, 0.1f };
		float t = 0.0f, total = 0.0f;
		for (const float dt : dts) { total += rules::CalcDodgeStep(def, t, dt); t += dt; }
		CHECK(t > def.duration && std::fabs(total - def.distance) < 0.001f);
		CHECK(Near(rules::CalcDodgeStep(def, def.duration, 0.016f), 0.0f));
	}

	// 無敵と先行入力の境目
	CHECK(!rules::IsDodgeInvincible(def, -1.0f) && rules::IsDodgeInvincible(def, 0.0f) && rules::IsDodgeInvincible(def, 0.25f));
	CHECK(!rules::IsDodgeInvincible(def, 0.26f) && !rules::IsDodgeInvincible(def, 0.32f));
	CHECK(!rules::IsDodgeActionBufferable(def, 0.19f) && rules::IsDodgeActionBufferable(def, 0.20f) && rules::IsDodgeActionBufferable(def, 0.32f));

	// ジャスト回避(12 §2.3)。境目の 0.20 秒、今の位置と出した位置のどちらか、1 回の回避で 1 回だけ
	CHECK(rules::IsJustDodge(def, 0.0f, false, true, true) && rules::IsJustDodge(def, 0.20f, false, true, true));
	CHECK(!rules::IsJustDodge(def, 0.21f, false, true, true) && !rules::IsJustDodge(def, -1.0f, false, true, true));
	CHECK(rules::IsJustDodge(def, 0.1f, false, true, false) && rules::IsJustDodge(def, 0.1f, false, false, true));
	CHECK(!rules::IsJustDodge(def, 0.1f, false, false, false));
	CHECK(!rules::IsJustDodge(def, 0.1f, true, true, true));

	// Growth.json の dodge。melee のあとに書き足して試す
	const std::string melee = "\"melee\": { \"range\": 1.6, \"angle\": 100.0, \"cooldown\": 0.45 }, ";
	auto With = [&melee](const std::string& body) { GJ g; g.melee = melee + "\"dodge\": " + body + ", "; return g; };
	{
		bool ok = false;
		const GrowthTable t = LoadGJ(GJ(), &ok);     // 省略
		CHECK(ok && Near(t.dodge.distance, 2.8f) && Near(t.dodge.duration, 0.32f) && Near(t.dodge.invincible, 0.25f) && Near(t.dodge.cooldown, 0.5f));
		CHECK(Near(t.dodge.justWindow, 0.2f) && Near(t.dodge.justFreeze, 0.6f) && Near(t.dodge.justMp, 8.0f) && Near(t.dodge.justMpInterval, 3.0f));
		const GrowthTable u = LoadGJ(With("{ \"distance\": 3.5, \"cooldown\": 0 }"), &ok);
		CHECK(ok && Near(u.dodge.distance, 3.5f) && Near(u.dodge.cooldown, 0.0f) && Near(u.dodge.duration, 0.32f));
	}
	CHECK(GJFails(With("1"), "dodge"));
	CHECK(GJFails(With("{ \"distance\": 0 }"), "dodge.distance"));
	CHECK(GJFails(With("{ \"duration\": 0 }"), "dodge.duration"));
	CHECK(GJFails(With("{ \"invincible\": 0.4 }"), "dodge.invincible"));
	CHECK(GJFails(With("{ \"invincible\": -0.1 }"), "dodge.invincible"));
	CHECK(GJFails(With("{ \"cooldown\": -1 }"), "dodge.cooldown"));
	CHECK(GJFails(With("{ \"distance\": \"far\" }"), "dodge.distance"));
	CHECK(GJFails(With("{ \"justWindow\": 0.3 }"), "dodge.justWindow"));
	CHECK(GJFails(With("{ \"justFreeze\": -1 }"), "dodge.justFreeze"));
	CHECK(GJFails(With("{ \"justMp\": -1 }"), "dodge.justMp"));
	CHECK(GJFails(With("{ \"justMpInterval\": -1 }"), "dodge.justMpInterval"));
	CHECK(GJFails(With("{ \"justSound\": \"\" }"), "dodge.justSound") && GJFails(With("{ \"justSound\": 1 }"), "dodge.justSound"));
	CHECK(GJFails(With("{ \"bogus\": 1 }"), "dodge.bogus"));
	{
		bool ok = false;
		const GrowthTable t = LoadGJ(With("{ \"fx\": { \"step\": { \"file\": \"a.particle\", \"lifetime\": 0.9 } } }"), &ok);
		CHECK(ok && t.dodge.fx.step.IsSet() && Near(t.dodge.fx.step.lifetime, 0.9f));
	}
	CHECK(GJFails(With("{ \"fx\": 1 }"), "dodge.fx"));
	CHECK(GJFails(With("{ \"fx\": { \"step\": { \"file\": \"a\" } } }"), "dodge.fx.step.lifetime"));
	CHECK(GJFails(With("{ \"fx\": { \"cats\": {} } }"), "dodge.fx.cats"));
}


// ---- T19 敵の攻撃の一覧と抽選(09 §16.3.1) ----------------------------------
static void TestEnemyAttacks()
{
	Section("T19 敵の攻撃の一覧(attacks)と抽選(PickAttack)");

	const std::string good = GOOD_FIELDS;
	const std::string thrust = "\"id\": \"A\", \"shape\": \"Fan\", \"range\": 1.6, \"angle\": 40, \"windup\": 0.5";
	const std::string circle = "\"id\": \"B\", \"shape\": \"Circle\", \"range\": 1.0, \"windup\": 0.6";
	auto List = [&good](const std::string& items) { return EnemyJson(good + ", \"attacks\": [" + items + "]"); };
	auto One  = [&List](const std::string& body) { return List("{ " + body + " }"); };

	// 正しいもの
	{
		EnemyTable  t;
		std::string error;
		CHECK(LoadEnemyTable(WriteTemp("attacks.json", List("{ " + thrust + ", \"recovery\": 0.4, \"power\": 0.8, \"weight\": 3 }, { " + circle + " }")), t, error));
		CHECK(t.enemies.size() == 1 && t.enemies[0].attacks.size() == 2);
		if (t.enemies.size() == 1 && t.enemies[0].attacks.size() == 2)
		{
			const EnemyAttackDef& a = t.enemies[0].attacks[0];
			const EnemyAttackDef& b = t.enemies[0].attacks[1];
			CHECK(a.id == "A" && a.IsFan() && Near(a.angle, 40.0f) && Near(a.range, 1.6f) && Near(a.windup, 0.5f));
			CHECK(Near(a.recovery, 0.4f) && Near(a.power, 0.8f) && Near(a.weight, 3.0f));
			CHECK(b.id == "B" && !b.IsFan() && Near(b.recovery, 0.0f) && Near(b.power, 1.0f) && Near(b.weight, 1.0f));
		}
	}
	// 敵の項目だけの敵は、同じ値の攻撃 1 つになる
	{
		EnemyTable  t;
		std::string error;
		CHECK(LoadEnemyTable(WriteTemp("attacks_none.json", EnemyJson(good + ", \"attackRange\": 1.3, \"windup\": 0.7, \"recovery\": 0.2")), t, error));
		CHECK(t.enemies.size() == 1 && t.enemies[0].attacks.size() == 1 && !t.enemies[0].unflinching);
		const EnemyAttackDef& a = t.enemies[0].attacks[0];
		CHECK(!a.IsFan() && Near(a.range, 1.3f) && Near(a.windup, 0.7f) && Near(a.recovery, 0.2f) && Near(a.power, 1.0f));
	}
	CHECK(LoadsEnemyOk(EnemyJson(good + ", \"unflinching\": true")));
	CHECK(EnemyFails(EnemyJson(good + ", \"unflinching\": 1"), "unflinching"));

	// 数と形
	CHECK(EnemyFails(EnemyJson(good + ", \"attacks\": 1"), "attacks"));
	CHECK(EnemyFails(List(""), "attacks"));
	{
		std::string five;
		for (int32_t i = 0; i < 5; ++i)
		{
			five += (i > 0 ? ", " : "") + std::string("{ \"id\": \"") + std::to_string(i) + "\", \"shape\": \"Circle\", \"range\": 1, \"windup\": 0.5 }";
		}
		CHECK(EnemyFails(List(five), "attacks"));
	}
	CHECK(EnemyFails(List("1"), "attacks[0]"));
	CHECK(EnemyFails(List("{ " + circle + " }, { " + circle + " }"), "attacks[1].id"));
	CHECK(EnemyFails(One("\"id\": \"\", \"shape\": \"Circle\", \"range\": 1, \"windup\": 0.5"), "attacks[0].id"));
	CHECK(EnemyFails(One("\"id\": \"A\", \"shape\": \"Box\", \"range\": 1, \"windup\": 0.5"), "attacks[0].shape"));
	CHECK(EnemyFails(One("\"id\": \"A\", \"shape\": \"Fan\", \"range\": 1, \"windup\": 0.5"), "attacks[0].angle"));
	CHECK(EnemyFails(One("\"id\": \"A\", \"shape\": \"Fan\", \"range\": 1, \"windup\": 0.5, \"angle\": 0"), "attacks[0].angle"));
	CHECK(EnemyFails(One("\"id\": \"A\", \"shape\": \"Fan\", \"range\": 1, \"windup\": 0.5, \"angle\": 181"), "attacks[0].angle"));
	CHECK(EnemyFails(One(circle + ", \"angle\": 40"), "attacks[0].angle"));
	CHECK(EnemyFails(One("\"id\": \"A\", \"shape\": \"Circle\", \"range\": 0, \"windup\": 0.5"), "attacks[0].range"));
	CHECK(EnemyFails(One("\"id\": \"A\", \"shape\": \"Circle\", \"range\": 1, \"windup\": 0"), "attacks[0].windup"));
	CHECK(EnemyFails(One(circle + ", \"recovery\": -0.1"), "attacks[0].recovery"));
	CHECK(EnemyFails(One(circle + ", \"power\": -1"), "attacks[0].power"));
	CHECK(EnemyFails(One(circle + ", \"weight\": 0"), "attacks[0].weight"));
	CHECK(EnemyFails(One(circle + ", \"bogus\": 1"), "attacks[0].bogus"));
	CHECK(EnemyFails(One(circle + ", \"anim\": \"X\""), "attacks[0].anim"));      // model が無い
	CHECK(EnemyFails(One(circle + ", \"fx\": { \"hit\": {} }"), "attacks[0].fx.hit"));
	CHECK(EnemyFails(One(circle + ", \"fx\": { \"windup\": { \"file\": \"a\", \"lifetime\": 0.5 } }"), "attacks[0].fx.windup.lifetime"));
	// 敵の項目との両方書き
	const std::string both = ", \"attacks\": [{ " + circle + " }]";
	CHECK(EnemyFails(EnemyJson(good + both + ", \"attackRange\": 1"), "attackRange"));
	CHECK(EnemyFails(EnemyJson(good + both + ", \"windup\": 0.5"), "windup"));
	CHECK(EnemyFails(EnemyJson(good + both + ", \"recovery\": 0"), "recovery"));
	CHECK(EnemyFails(EnemyJson(good + both + ", \"fx\": { \"windup\": { \"file\": \"a\", \"lifetime\": 1 } }"), "fx.windup"));
	CHECK(EnemyFails(EnemyJson(good + both + ", \"fx\": { \"attack\": { \"file\": \"a\", \"lifetime\": 1 } }"), "fx.attack"));
	CHECK(EnemyFails(EnemyJson(good + both + ", \"model\": { \"file\": \"a\", \"albedo\": \"b\", \"anims\": { \"idle\": \"i\", \"move\": \"m\", \"attack\": \"x\" } }"),
	                 "model.anims.attack"));

	// 抽選: 3 回続かない・全部出る・重い順に多い
	{
		const float weights[3] = { 3.0f, 3.0f, 2.0f };
		int32_t  counts[3] = {};
		int32_t  last = -1, repeat = 0, longest = 0;
		uint32_t random = 12345;
		static constexpr int32_t TRIAL_COUNT = 100000;
		for (int32_t i = 0; i < TRIAL_COUNT; ++i)
		{
			random ^= random << 13; random ^= random >> 17; random ^= random << 5;
			const int32_t picked = rules::PickAttack(weights, 3, last, repeat, static_cast<float>(random >> 8) / 16777216.0f);
			if (picked < 0 || picked >= 3) { CHECK(false); break; }
			repeat  = (picked == last) ? repeat + 1 : 1;
			last    = picked;
			longest = std::max(longest, repeat);
			++counts[picked];
		}
		std::printf("    割合 %.3f %.3f %.3f 最長 %d\n", counts[0] / 100000.0, counts[1] / 100000.0, counts[2] / 100000.0, longest);
		CHECK(longest == 2);
		CHECK(counts[2] > TRIAL_COUNT / 5 && counts[0] > counts[2] && counts[1] > counts[2]);
	}
	// 端
	{
		const float weights[3] = { 1.0f, 1.0f, 1.0f };
		const float JUST_BELOW_ONE = 16777215.0f / 16777216.0f;
		CHECK(rules::PickAttack(weights, 3, -1, 0, 0.0f) == 0 && rules::PickAttack(weights, 3, -1, 0, JUST_BELOW_ONE) == 2);
		CHECK(rules::PickAttack(weights, 3, 0, 2, 0.0f) == 1 && rules::PickAttack(weights, 3, 2, 2, JUST_BELOW_ONE) == 1);   // 2 回続いたら除く
		CHECK(rules::PickAttack(weights, 3, 0, 1, 0.0f) == 0);                                                              // 1 回なら続けてよい
		CHECK(rules::PickAttack(weights, 1, 0, 5, 0.0f) == 0 && rules::PickAttack(weights, 1, 0, 5, JUST_BELOW_ONE) == 0);   // 1 種類だけ
	}
}


// ---- T18 押し合い(SeparatePair。06 §4) ------------------------------------
static void TestSeparatePair()
{
	Section("T18 押し合い(SeparatePair)");
	const float R = 0.4f;

	// 重なっていなければ動かさない
	{
		const auto r = rules::SeparatePair(0.0f, 0.0f, R, false, 1.0f, 0.0f, R, false);
		CHECK(r.aMoveX == 0.0f && r.aMoveZ == 0.0f && r.bMoveX == 0.0f && r.bMoveZ == 0.0f);
	}

	// 両方動ける → 重なり(0.8 - 0.5 = 0.3)の半分ずつ、反対向きに
	{
		const auto r = rules::SeparatePair(0.0f, 0.0f, R, false, 0.5f, 0.0f, R, false);
		CHECK(Near(r.aMoveX, -0.15f) && Near(r.aMoveZ, 0.0f));
		CHECK(Near(r.bMoveX,  0.15f) && Near(r.bMoveZ, 0.0f));
	}

	// A だけ止まっている → A は 0、B が全量
	{
		const auto r = rules::SeparatePair(0.0f, 0.0f, R, true, 0.0f, 0.5f, R, false);
		CHECK(r.aMoveX == 0.0f && r.aMoveZ == 0.0f);
		CHECK(Near(r.bMoveX, 0.0f) && Near(r.bMoveZ, 0.3f));
	}

	// B だけ止まっている → B は 0、A が全量
	{
		const auto r = rules::SeparatePair(0.0f, 0.0f, R, false, 0.5f, 0.0f, R, true);
		CHECK(Near(r.aMoveX, -0.3f) && Near(r.aMoveZ, 0.0f));
		CHECK(r.bMoveX == 0.0f && r.bMoveZ == 0.0f);
	}

	// 両方止まっている → どちらも動かさない
	{
		const auto r = rules::SeparatePair(0.0f, 0.0f, R, true, 0.5f, 0.0f, R, true);
		CHECK(r.aMoveX == 0.0f && r.aMoveZ == 0.0f && r.bMoveX == 0.0f && r.bMoveZ == 0.0f);
	}

	// ちょうど同じ位置 → B を +X、A を -X に(重なりは半径の合計)
	{
		const auto r = rules::SeparatePair(1.0f, 1.0f, R, false, 1.0f, 1.0f, R, false);
		CHECK(Near(r.aMoveX, -0.4f) && Near(r.bMoveX, 0.4f) && Near(r.aMoveZ, 0.0f) && Near(r.bMoveZ, 0.0f));
	}
}


int32_t main(int32_t argc, char** argv)
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	bool selftest = false;
	for (int32_t i = 1; i < argc; ++i)
	{
		if (std::strcmp(argv[i], "--selftest") == 0) { selftest = true; }
		else if (std::strcmp(argv[i], "--game-dir") == 0 && i + 1 < argc) { g_gameDir = argv[++i]; }
		else { std::printf("不明な引数: %s\n", argv[i]); return 2; }
	}
	if (!selftest)
	{
		std::printf("使い方: MagicDungeonTest --selftest [--game-dir <Game のパス>]\n");
		return 2;
	}

	std::printf("game-dir: %s\n", g_gameDir.c_str());
	TestDamage();
	TestFan();
	TestGridCollision();
	TestEnemyTable();
	TestGrowthTable();
	TestGrowthFormula();
	TestAddExp();
	TestGrowthValidation();
	TestAcquireMagic();
	TestAcquireMagicSlots();
	TestAssignSlot();
	TestSlotInvariants();
	TestSlotCooldown();
	TestMagicShapes();
	TestMagicTable();
	TestMagicDungeons();
	TestCanDamage();
	TestCanDamageSwap();
	TestAttributeTable();
	TestCanReachStairs();
	TestMagicFx();
	TestEnemyGrowthFx();
	TestGroupBits();
	TestSeparatePair();
	TestEnemyAttacks();
	TestDodge();

	std::printf("\n%d 項目中 %d 件失敗\n", g_checkCount, g_failCount);
	return g_failCount == 0 ? 0 : 1;
}
