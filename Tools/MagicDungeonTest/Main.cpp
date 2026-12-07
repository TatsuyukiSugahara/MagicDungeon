// MagicDungeonTest — ルール関数とデータ読み込みの自己テスト。使い方は CMakeLists.txt。
#include "Combat.h"
#include "GridCollision.h"
#include "EnemyTable.h"
#include "GrowthTable.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace app::md;

namespace
{
	int g_checkCount = 0;
	int g_failCount  = 0;

	void Report(const bool ok, const char* expr, const int line)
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
		for (int i = 0; i < 4; ++i)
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
		CHECK(Near(e->attackRange, 1.0f) && Near(e->windup, 0.5f) && Near(e->attackCooldown, 1.2f) && Near(e->staggerTime, 0.4f));
	}
	CHECK(t.Find("Nothing") == nullptr);

	// 省略した項目は既定値(radius は scale × 0.5)
	{
		EnemyTable m;
		CHECK(LoadEnemyTable(WriteTemp("min_enemy.json", EnemyJson(GOOD_FIELDS)), m, error));
		CHECK(m.enemies.size() == 1 && Near(m.enemies[0].radius, 0.4f) && Near(m.enemies[0].attackRange, 1.0f) && Near(m.enemies[0].staggerTime, 0.4f));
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

	const std::string base6 = "\"base\": { \"maxHp\": 40, \"maxMp\": 20, \"attack\": 8, \"magic\": 10, \"defense\": 4, \"moveSpeed\": 5.0 }, ";
	// P2 で読まない項目・知らない項目名があっても読める
	{
		GrowthTable m;
		CHECK(LoadGrowthTable(WriteTemp("ok_growth.json", "{ \"unknownThing\": 1, " + base6 + GOOD_GROWTH_TAIL), m, error));
	}
	CHECK(GrowthFails("{ }", "base"));
	CHECK(GrowthFails("{ " + std::string(GOOD_GROWTH_TAIL), "base"));
	CHECK(GrowthFails("{ \"base\": { \"maxHp\": 40, \"maxMp\": 20, \"attack\": 8, \"magic\": 10, \"defense\": 4 }, " + std::string(GOOD_GROWTH_TAIL), "moveSpeed"));
	CHECK(GrowthFails("{ \"base\": { \"maxHp\": -1, \"maxMp\": 20, \"attack\": 8, \"magic\": 10, \"defense\": 4, \"moveSpeed\": 5 }, " + std::string(GOOD_GROWTH_TAIL), "maxHp"));
	CHECK(GrowthFails("{ " + base6 + "\"invincibleTime\": 0.8, \"radius\": 0.4 }", "melee"));
	CHECK(GrowthFails("{ " + base6 + "\"melee\": { \"range\": 1.6, \"angle\": 100.0 }, \"invincibleTime\": 0.8, \"radius\": 0.4 }", "cooldown"));
	CHECK(GrowthFails("{ " + base6 + "\"melee\": { \"range\": 0, \"angle\": 100.0, \"cooldown\": 0.45 }, \"invincibleTime\": 0.8, \"radius\": 0.4 }", "range"));
	CHECK(GrowthFails("{ " + base6 + "\"melee\": { \"range\": 1.6, \"angle\": -10, \"cooldown\": 0.45 }, \"invincibleTime\": 0.8, \"radius\": 0.4 }", "angle"));
	CHECK(GrowthFails("{ " + base6 + "\"melee\": { \"range\": 1.6, \"angle\": 100, \"cooldown\": -0.1 }, \"invincibleTime\": 0.8, \"radius\": 0.4 }", "cooldown"));
	CHECK(GrowthFails("{ " + base6 + "\"melee\": { \"range\": 1.6, \"angle\": 100, \"cooldown\": 0.45 }, \"radius\": 0.4 }", "invincibleTime"));
	CHECK(GrowthFails("{ " + base6 + "\"melee\": { \"range\": 1.6, \"angle\": 100, \"cooldown\": 0.45 }, \"invincibleTime\": 0.8, \"radius\": 0 }", "radius"));
}


int main(int argc, char** argv)
{
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	bool selftest = false;
	for (int i = 1; i < argc; ++i)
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

	std::printf("\n%d 項目中 %d 件失敗\n", g_checkCount, g_failCount);
	return g_failCount == 0 ? 0 : 1;
}
