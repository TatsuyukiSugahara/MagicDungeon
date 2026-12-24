#include "stdafx.h"
#include "DungeonData.h"
#include "Util/SimpleJson.h"
#include <algorithm>
#include <cstddef>

namespace app
{
	namespace md
	{
		namespace
		{
			using aq::util::JsonParser;
			using aq::util::JsonValue;

			/** error を「ファイル名: 項目: 理由」の形で埋めて false を返す */
			bool Fail(const std::string& path, const std::string& item, const std::string& reason, std::string& error)
			{
				error = path + ": " + item + ": " + reason;
				return false;
			}


			/** 1 文字の ID(文字列の長さが 1)を取り出す */
			bool ReadCharId(const JsonValue& v, char& out)
			{
				if (!v.IsString() || v.AsString().size() != 1) { return false; }
				out = v.AsString()[0];
				return true;
			}


			/** n 個の数値からなる配列を int32_t で読む */
			bool ReadIntArray(const JsonValue& v, uint32_t n, int32_t* out)
			{
				if (!v.IsArray() || v.Size() != n) { return false; }
				for (uint32_t i = 0; i < n; ++i)
				{
					if (!v[i].IsNumber()) { return false; }
					out[i] = v[i].AsInt();
				}
				return true;
			}


			bool IsDoorChar(char c)  { return c >= '1' && c <= '9'; }
			bool IsChestChar(char c) { return c >= 'a' && c <= 'z'; }


			bool HasRoom(const DungeonData& d, const std::string& id)
			{
				return std::any_of(d.rooms.begin(), d.rooms.end(), [&](const DungeonData::Room& r) { return r.id == id; });
			}


			/** 配列の項目(省略可)を取り出す。あるのに配列でなければエラー */
			bool GetOptionalArray(const JsonValue& root, const char* key, const std::string& path, const JsonValue*& out, std::string& error)
			{
				out = nullptr;
				if (!root.Contains(key)) { return true; }
				if (!root[key].IsArray()) { return Fail(path, key, "配列ではありません", error); }
				out = &root[key];
				return true;
			}
		}


		bool LoadDungeonData(const std::string& path, DungeonData& out, std::string& error)
		{
			const JsonValue root = JsonParser::ParseFile(path.c_str());
			if (!root.IsObject()) { return Fail(path, "(ファイル全体)", "読めない、または JSON のオブジェクトではありません", error); }

			DungeonData d;

			// ---- 基本項目 ----
			if (root.Contains("name"))
			{
				if (!root["name"].IsString()) { return Fail(path, "name", "文字列ではありません", error); }
				d.name = root["name"].AsString();
			}
			if (root.Contains("tileSize"))
			{
				if (!root["tileSize"].IsNumber() || root["tileSize"].AsFloat() <= 0.0f) { return Fail(path, "tileSize", "0 より大きい数値ではありません", error); }
				d.tileSize = root["tileSize"].AsFloat();
			}
			if (root.Contains("wallHeight"))
			{
				// 天井の高さを兼ねる。カメラの仰角の上限の式が成り立つ範囲(09 §3)
				if (!root["wallHeight"].IsNumber() || root["wallHeight"].AsFloat() < 2.5f || root["wallHeight"].AsFloat() > 6.3f) { return Fail(path, "wallHeight", "2.5 以上 6.3 以下の数値ではありません", error); }
				d.wallHeight = root["wallHeight"].AsFloat();
			}

			// ---- 地図 ----
			if (!root.Contains("map")) { return Fail(path, "map", "項目がありません", error); }
			const JsonValue& map = root["map"];
			if (!map.IsArray() || map.Size() == 0) { return Fail(path, "map", "1 行以上の文字列の配列ではありません", error); }

			int32_t sCount = 0;
			int32_t gCount = 0;
			for (uint32_t y = 0; y < map.Size(); ++y)
			{
				const std::string rowName = "map[" + std::to_string(y) + "]";
				if (!map[y].IsString()) { return Fail(path, rowName, "文字列ではありません", error); }
				const std::string& row = map[y].AsString();
				if (y == 0)
				{
					d.width = static_cast<int32_t>(row.size());
					if (d.width == 0) { return Fail(path, rowName, "空の行です", error); }
				}
				else if (static_cast<int32_t>(row.size()) != d.width)
				{
					return Fail(path, rowName, "行の長さが違います(" + std::to_string(row.size()) + "。先頭行は " + std::to_string(d.width) + ")", error);
				}

				for (uint32_t x = 0; x < static_cast<uint32_t>(row.size()); ++x)
				{
					const char c = row[x];
					if (c == 'S')      { ++sCount; d.startX  = static_cast<int32_t>(x); d.startY  = static_cast<int32_t>(y); }
					else if (c == 'G') { ++gCount; d.stairsX = static_cast<int32_t>(x); d.stairsY = static_cast<int32_t>(y); }
					else if (c != '#' && c != '.' && !IsDoorChar(c) && !IsChestChar(c))
					{
						return Fail(path, rowName, "定義されていない文字 '" + std::string(1, c) + "' があります(列 " + std::to_string(x) + ")", error);
					}
				}
				d.map.push_back(row);
			}
			d.height = static_cast<int32_t>(map.Size());
			if (sCount != 1) { return Fail(path, "map", "スタート S がちょうど 1 つではありません(" + std::to_string(sCount) + " 個)", error); }
			if (gCount != 1) { return Fail(path, "map", "階段 G がちょうど 1 つではありません(" + std::to_string(gCount) + " 個)", error); }

			// 階段の入口は壁のアーチなので、壁を背にして、その反対側が床であること(09 §17)
			{
				const int32_t x        = d.stairsX;
				const int32_t y        = d.stairsY;
				const bool    left     = d.TileAt(x - 1, y) == '#';
				const bool    right    = d.TileAt(x + 1, y) == '#';
				const bool    top      = d.TileAt(x, y - 1) == '#';
				const bool    bottom   = d.TileAt(x, y + 1) == '#';
				if (left == right && top == bottom) { return Fail(path, "map", "階段 G が壁を背にしていません(向かい合う 2 辺の片方が壁、もう片方が床)", error); }
			}

			// ---- rooms ----
			const JsonValue* rooms = nullptr;
			if (!GetOptionalArray(root, "rooms", path, rooms, error)) { return false; }
			for (uint32_t i = 0; rooms && i < rooms->Size(); ++i)
			{
				const JsonValue& r = (*rooms)[i];
				const std::string name = "rooms[" + std::to_string(i) + "]";
				DungeonData::Room room;
				int32_t rect[4] = {};
				if (!r.IsObject() || !r["id"].IsString() || r["id"].AsString().empty()) { return Fail(path, name + ".id", "空でない文字列ではありません", error); }
				room.id = r["id"].AsString();
				if (!r.Contains("rect") || !ReadIntArray(r["rect"], 4, rect)) { return Fail(path, name + ".rect", "[x0, y0, x1, y1] の数値 4 つではありません", error); }
				room.x0 = rect[0]; room.y0 = rect[1]; room.x1 = rect[2]; room.y1 = rect[3];
				if (room.x0 > room.x1 || room.y0 > room.y1 || room.x0 < 0 || room.y0 < 0 || room.x1 >= d.width || room.y1 >= d.height)
				{
					return Fail(path, name + ".rect", "地図の範囲外、または x0 > x1 / y0 > y1 です", error);
				}
				if (HasRoom(d, room.id)) { return Fail(path, name + ".id", "部屋 ID '" + room.id + "' が重複しています", error); }
				d.rooms.push_back(room);
			}

			// ---- doors ----
			const JsonValue* doors = nullptr;
			if (!GetOptionalArray(root, "doors", path, doors, error)) { return false; }
			for (uint32_t i = 0; doors && i < doors->Size(); ++i)
			{
				const JsonValue& v = (*doors)[i];
				const std::string name = "doors[" + std::to_string(i) + "]";
				DungeonData::Door door;
				if (!v.IsObject() || !ReadCharId(v["id"], door.id) || !IsDoorChar(door.id)) { return Fail(path, name + ".id", "'1'〜'9' の 1 文字ではありません", error); }
				if (!v["openWhenCleared"].IsString()) { return Fail(path, name + ".openWhenCleared", "項目がない、または文字列ではありません", error); }
				door.openWhenCleared = v["openWhenCleared"].AsString();
				if (!HasRoom(d, door.openWhenCleared)) { return Fail(path, name + ".openWhenCleared", "rooms に無い部屋 ID '" + door.openWhenCleared + "' です", error); }
				for (const auto& e : d.doors)
				{
					if (e.id == door.id) { return Fail(path, name + ".id", std::string("扉 ID '") + door.id + "' が重複しています", error); }
				}
				d.doors.push_back(door);
			}

			// ---- chests ----
			const JsonValue* chests = nullptr;
			if (!GetOptionalArray(root, "chests", path, chests, error)) { return false; }
			for (uint32_t i = 0; chests && i < chests->Size(); ++i)
			{
				const JsonValue& v = (*chests)[i];
				const std::string name = "chests[" + std::to_string(i) + "]";
				DungeonData::Chest chest;
				if (!v.IsObject() || !ReadCharId(v["id"], chest.id) || !IsChestChar(chest.id)) { return Fail(path, name + ".id", "'a'〜'z' の 1 文字ではありません", error); }
				if (!v["magic"].IsString() || v["magic"].AsString().empty()) { return Fail(path, name + ".magic", "項目がない、または空でない文字列ではありません", error); }
				chest.magic = v["magic"].AsString();
				for (const auto& e : d.chests)
				{
					if (e.id == chest.id) { return Fail(path, name + ".id", std::string("宝箱 ID '") + chest.id + "' が重複しています", error); }
				}
				d.chests.push_back(chest);
			}

			// ---- 地図の文字と doors / chests の突き合わせ ----
			for (int32_t y = 0; y < d.height; ++y)
			{
				for (int32_t x = 0; x < d.width; ++x)
				{
					const char c = d.TileAt(x, y);
					if (IsDoorChar(c))
					{
						const bool found = std::any_of(d.doors.begin(), d.doors.end(), [&](const DungeonData::Door& e) { return e.id == c; });
						if (!found) { return Fail(path, "doors", std::string("地図に扉 '") + c + "' があるのに doors に定義がありません", error); }
					}
					else if (IsChestChar(c))
					{
						const bool found = std::any_of(d.chests.begin(), d.chests.end(), [&](const DungeonData::Chest& e) { return e.id == c; });
						if (!found) { return Fail(path, "chests", std::string("地図に宝箱 '") + c + "' があるのに chests に定義がありません", error); }
					}
				}
			}
			for (const auto& e : d.doors)
			{
				if (!std::any_of(d.map.begin(), d.map.end(), [&](const std::string& row) { return row.find(e.id) != std::string::npos; }))
				{
					return Fail(path, "doors", std::string("扉 '") + e.id + "' が地図にありません", error);
				}
			}
			for (const auto& e : d.chests)
			{
				if (!std::any_of(d.map.begin(), d.map.end(), [&](const std::string& row) { return row.find(e.id) != std::string::npos; }))
				{
					return Fail(path, "chests", std::string("宝箱 '") + e.id + "' が地図にありません", error);
				}
			}

			// ---- enemies ----
			const JsonValue* enemies = nullptr;
			if (!GetOptionalArray(root, "enemies", path, enemies, error)) { return false; }
			for (uint32_t i = 0; enemies && i < enemies->Size(); ++i)
			{
				const JsonValue& v = (*enemies)[i];
				const std::string name = "enemies[" + std::to_string(i) + "]";
				DungeonData::Enemy enemy;
				int32_t pos[2] = {};
				if (!v.IsObject() || !v["type"].IsString() || v["type"].AsString().empty()) { return Fail(path, name + ".type", "項目がない、または空でない文字列ではありません", error); }
				enemy.type = v["type"].AsString();
				if (!v.Contains("pos") || !ReadIntArray(v["pos"], 2, pos)) { return Fail(path, name + ".pos", "[x, y] の数値 2 つではありません", error); }
				enemy.x = pos[0];
				enemy.y = pos[1];
				if (enemy.x < 0 || enemy.y < 0 || enemy.x >= d.width || enemy.y >= d.height) { return Fail(path, name + ".pos", "地図の範囲外です", error); }
				const char tile = d.TileAt(enemy.x, enemy.y);
				if (tile == '#' || IsDoorChar(tile)) { return Fail(path, name + ".pos", "壁または扉のマスです", error); }
				if (v.Contains("room"))
				{
					if (!v["room"].IsString()) { return Fail(path, name + ".room", "文字列ではありません", error); }
					enemy.room = v["room"].AsString();
					if (!enemy.room.empty() && !HasRoom(d, enemy.room)) { return Fail(path, name + ".room", "rooms に無い部屋 ID '" + enemy.room + "' です", error); }
				}
				d.enemies.push_back(enemy);
			}

			// ---- startMagics(評価用。魔法 ID の配列。存在確認は魔法表を読む側) ----
			const JsonValue* startMagics = nullptr;
			if (!GetOptionalArray(root, "startMagics", path, startMagics, error)) { return false; }
			for (uint32_t i = 0; startMagics && i < startMagics->Size(); ++i)
			{
				const JsonValue& v = (*startMagics)[i];
				if (!v.IsString() || v.AsString().empty()) { return Fail(path, "startMagics[" + std::to_string(i) + "]", "空でない文字列ではありません", error); }
				d.startMagics.push_back(v.AsString());
			}

			out = std::move(d);
			return true;
		}


		bool LoadDungeonListStart(const std::string& path, std::string& outDungeonPath, std::string& error)
		{
			const JsonValue root = JsonParser::ParseFile(path.c_str());
			if (!root.IsObject()) { return Fail(path, "(ファイル全体)", "読めない、または JSON のオブジェクトではありません", error); }
			if (!root.Contains("start")) { return Fail(path, "start", "項目がありません", error); }
			if (!root["start"].IsString() || root["start"].AsString().empty()) { return Fail(path, "start", "空でない文字列ではありません", error); }
			outDungeonPath = root["start"].AsString();
			return true;
		}
	}
}
