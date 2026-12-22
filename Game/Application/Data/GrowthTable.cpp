#include "stdafx.h"
#include "GrowthTable.h"
#include "FxDef.h"
#include "Rules/Growth.h"
#include "Util/SimpleJson.h"
#include <cmath>


namespace app
{
	namespace md
	{
		namespace
		{
			using aq::util::JsonParser;
			using aq::util::JsonValue;

			/** 必須の数値項目を読む。prefix は "base." のような親の名前 */
			bool ReadNumber(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, float& out, std::string& error)
			{
				if (!v.Contains(key)) { return Fail(path, prefix + key, "項目がありません", error); }
				if (!v[key].IsNumber()) { return Fail(path, prefix + key, "数値ではありません", error); }
				out = v[key].AsFloat();
				return true;
			}


			/** 必須のオブジェクト項目を取り出す */
			bool GetObject(const JsonValue& root, const char* key, const std::string& path, const JsonValue*& out, std::string& error)
			{
				if (!root.Contains(key)) { return Fail(path, key, "項目がありません", error); }
				if (!root[key].IsObject()) { return Fail(path, key, "オブジェクトではありません", error); }
				out = &root[key];
				return true;
			}


			/** 6 ステータスを読む(base / perLevel) */
			bool ReadStats(const JsonValue& obj, const std::string& path, const std::string& prefix, PlayerStats6& s, std::string& error)
			{
				if (!CheckKeys(obj, { "maxHp", "maxMp", "attack", "magic", "defense", "moveSpeed" }, path, prefix, error)) { return false; }
				return ReadNumber(obj, "maxHp", path, prefix, s.maxHp, error)
					&& ReadNumber(obj, "maxMp", path, prefix, s.maxMp, error)
					&& ReadNumber(obj, "attack", path, prefix, s.attack, error)
					&& ReadNumber(obj, "magic", path, prefix, s.magic, error)
					&& ReadNumber(obj, "defense", path, prefix, s.defense, error)
					&& ReadNumber(obj, "moveSpeed", path, prefix, s.moveSpeed, error);
			}


			/** 任意の数値項目を読む(あれば型を確かめる) */
			bool ReadOptional(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, std::optional<float>& out, std::string& error)
			{
				if (!v.Contains(key)) { return true; }
				if (!v[key].IsNumber()) { return Fail(path, prefix + key, "数値ではありません", error); }
				out = v[key].AsFloat();
				return true;
			}
		}


		bool LoadGrowthTable(const std::string& path, GrowthTable& out, std::string& error)
		{
			const JsonValue root = JsonParser::ParseFile(path.c_str());
			if (!root.IsObject()) { return Fail(path, "(ファイル全体)", "読めない、または JSON のオブジェクトではありません", error); }

			if (!CheckKeys(root, { "maxLevel", "healOnLevelUp", "mpRegenPerSec", "base", "perLevel", "expA", "expB", "table", "melee", "dodge", "invincibleTime", "radius" }, path, "", error)) { return false; }

			GrowthTable t;

			if (!root.Contains("maxLevel")) { return Fail(path, "maxLevel", "項目がありません", error); }
			if (!root["maxLevel"].IsNumber()) { return Fail(path, "maxLevel", "数値ではありません", error); }
			{
				const double ml = root["maxLevel"].AsDouble();
				if (ml != std::floor(ml)) { return Fail(path, "maxLevel", "整数ではありません", error); }
				if (ml < 2.0 || ml > 1000000.0) { return Fail(path, "maxLevel", "2 以上の整数ではありません", error); }
				t.maxLevel = static_cast<int32_t>(ml);
			}
			if (!root.Contains("healOnLevelUp")) { return Fail(path, "healOnLevelUp", "項目がありません", error); }
			if (!root["healOnLevelUp"].IsBool()) { return Fail(path, "healOnLevelUp", "true / false ではありません", error); }
			t.healOnLevelUp = root["healOnLevelUp"].AsBool();
			if (!ReadNumber(root, "mpRegenPerSec", path, "", t.mpRegenPerSec, error)) { return false; }

			const JsonValue* base = nullptr;
			if (!GetObject(root, "base", path, base, error)) { return false; }
			if (!ReadStats(*base, path, "base.", t.base, error)) { return false; }

			const JsonValue* perLevel = nullptr;
			if (!GetObject(root, "perLevel", path, perLevel, error)) { return false; }
			if (!ReadStats(*perLevel, path, "perLevel.", t.perLevel, error)) { return false; }

			if (!ReadNumber(root, "expA", path, "", t.expA, error)) { return false; }
			if (!ReadNumber(root, "expB", path, "", t.expB, error)) { return false; }
			if (t.expA <= 0.0f) { return Fail(path, "expA", "0 より大きい数値ではありません", error); }

			if (root.Contains("table"))
			{
				if (!root["table"].IsArray()) { return Fail(path, "table", "配列ではありません", error); }
				const JsonValue& arr = root["table"];
				for (uint32_t i = 0; i < arr.Size(); ++i)
				{
					const std::string prefix = "table[" + std::to_string(i) + "].";
					const JsonValue& r = arr[i];
					if (!r.IsObject()) { return Fail(path, "table[" + std::to_string(i) + "]", "オブジェクトではありません", error); }
					if (!CheckKeys(r, { "level", "nextExp", "maxHp", "maxMp", "attack", "magic", "defense", "moveSpeed" }, path, prefix, error)) { return false; }

					if (!r.Contains("level")) { return Fail(path, prefix + "level", "項目がありません", error); }
					if (!r["level"].IsNumber()) { return Fail(path, prefix + "level", "数値ではありません", error); }
					const double lv = r["level"].AsDouble();
					if (lv != std::floor(lv) || lv < 1.0 || lv > static_cast<double>(t.maxLevel))
					{
						return Fail(path, prefix + "level", "1〜maxLevel の整数ではありません", error);
					}

					GrowthTableRow row;
					row.level = static_cast<int32_t>(lv);
					for (const GrowthTableRow& prev : t.table)
					{
						if (prev.level == row.level) { return Fail(path, prefix + "level", "同じレベルの行が重複しています", error); }
					}
					if (!ReadOptional(r, "nextExp", path, prefix, row.nextExp, error)) { return false; }
					if (!ReadOptional(r, "maxHp", path, prefix, row.maxHp, error)) { return false; }
					if (!ReadOptional(r, "maxMp", path, prefix, row.maxMp, error)) { return false; }
					if (!ReadOptional(r, "attack", path, prefix, row.attack, error)) { return false; }
					if (!ReadOptional(r, "magic", path, prefix, row.magic, error)) { return false; }
					if (!ReadOptional(r, "defense", path, prefix, row.defense, error)) { return false; }
					if (!ReadOptional(r, "moveSpeed", path, prefix, row.moveSpeed, error)) { return false; }
					t.table.push_back(row);
				}
			}

			const JsonValue* melee = nullptr;
			if (!GetObject(root, "melee", path, melee, error)) { return false; }
			if (!ReadNumber(*melee, "range", path, "melee.", t.melee.range, error)) { return false; }
			if (!ReadNumber(*melee, "angle", path, "melee.", t.melee.angle, error)) { return false; }
			if (!ReadNumber(*melee, "cooldown", path, "melee.", t.melee.cooldown, error)) { return false; }
			if (melee->Contains("fx"))
			{
				const JsonValue& fx = (*melee)["fx"];
				if (!fx.IsObject()) { return Fail(path, "melee.fx", "オブジェクトではありません", error); }
				if (!CheckKeys(fx, { "swing" }, path, "melee.fx.", error)) { return false; }
				if (fx.Contains("swing") && !ReadFxDef(fx, "swing", true, path, "melee.fx.", t.melee.fx.swing, error)) { return false; }
			}

			if (root.Contains("dodge"))
			{
				const JsonValue& dodge = root["dodge"];
				if (!dodge.IsObject()) { return Fail(path, "dodge", "オブジェクトではありません", error); }
				if (!CheckKeys(dodge, { "distance", "duration", "invincible", "cooldown", "justWindow", "justFreeze", "justMp", "justMpInterval", "justSound", "fx" }, path, "dodge.", error)) { return false; }
				if (dodge.Contains("distance")   && !ReadNumber(dodge, "distance", path, "dodge.", t.dodge.distance, error)) { return false; }
				if (dodge.Contains("duration")   && !ReadNumber(dodge, "duration", path, "dodge.", t.dodge.duration, error)) { return false; }
				if (dodge.Contains("invincible") && !ReadNumber(dodge, "invincible", path, "dodge.", t.dodge.invincible, error)) { return false; }
				if (dodge.Contains("cooldown")   && !ReadNumber(dodge, "cooldown", path, "dodge.", t.dodge.cooldown, error)) { return false; }
				if (dodge.Contains("justWindow")     && !ReadNumber(dodge, "justWindow", path, "dodge.", t.dodge.justWindow, error)) { return false; }
				if (dodge.Contains("justFreeze")     && !ReadNumber(dodge, "justFreeze", path, "dodge.", t.dodge.justFreeze, error)) { return false; }
				if (dodge.Contains("justMp")         && !ReadNumber(dodge, "justMp", path, "dodge.", t.dodge.justMp, error)) { return false; }
				if (dodge.Contains("justMpInterval") && !ReadNumber(dodge, "justMpInterval", path, "dodge.", t.dodge.justMpInterval, error)) { return false; }
				if (dodge.Contains("justSound"))
				{
					if (!dodge["justSound"].IsString() || dodge["justSound"].AsString().empty()) { return Fail(path, "dodge.justSound", "空でない文字列ではありません", error); }
					t.dodge.justSound = dodge["justSound"].AsString();
				}
				if (dodge.Contains("fx"))
				{
					const JsonValue& fx = dodge["fx"];
					if (!fx.IsObject()) { return Fail(path, "dodge.fx", "オブジェクトではありません", error); }
					if (!CheckKeys(fx, { "step", "just" }, path, "dodge.fx.", error)) { return false; }
					if (fx.Contains("step") && !ReadFxDef(fx, "step", true, path, "dodge.fx.", t.dodge.fx.step, error)) { return false; }
					if (fx.Contains("just") && !ReadFxDef(fx, "just", true, path, "dodge.fx.", t.dodge.fx.just, error)) { return false; }
				}
				if (!(t.dodge.distance > 0.0f)) { return Fail(path, "dodge.distance", "0 より大きい数値ではありません", error); }
				if (!(t.dodge.duration > 0.0f)) { return Fail(path, "dodge.duration", "0 より大きい数値ではありません", error); }
				if (!(t.dodge.invincible >= 0.0f && t.dodge.invincible <= t.dodge.duration)) { return Fail(path, "dodge.invincible", "0 以上で duration 以下ではありません", error); }
				if (!(t.dodge.cooldown >= 0.0f)) { return Fail(path, "dodge.cooldown", "0 以上の数値ではありません", error); }
				if (!(t.dodge.justWindow >= 0.0f && t.dodge.justWindow <= t.dodge.invincible)) { return Fail(path, "dodge.justWindow", "0 以上で invincible 以下ではありません", error); }
				if (!(t.dodge.justFreeze >= 0.0f)) { return Fail(path, "dodge.justFreeze", "0 以上の数値ではありません", error); }
				if (!(t.dodge.justMp >= 0.0f)) { return Fail(path, "dodge.justMp", "0 以上の数値ではありません", error); }
				if (!(t.dodge.justMpInterval >= 0.0f)) { return Fail(path, "dodge.justMpInterval", "0 以上の数値ではありません", error); }
			}

			if (!ReadNumber(root, "invincibleTime", path, "", t.invincibleTime, error)) { return false; }
			if (!ReadNumber(root, "radius", path, "", t.radius, error)) { return false; }

			if (t.base.maxHp <= 0.0f)  { return Fail(path, "base.maxHp", "0 より大きい数値ではありません", error); }
			if (t.radius <= 0.0f)      { return Fail(path, "radius", "0 より大きい数値ではありません", error); }
			if (t.melee.range <= 0.0f) { return Fail(path, "melee.range", "0 より大きい数値ではありません", error); }
			if (t.melee.angle <= 0.0f) { return Fail(path, "melee.angle", "0 より大きい数値ではありません", error); }
			if (t.melee.cooldown < 0.0f) { return Fail(path, "melee.cooldown", "0 以上の数値ではありません", error); }

			// 計算結果の検証
			for (int32_t lv = 1; lv <= t.maxLevel; ++lv)
			{
				const PlayerStats6 s = rules::StatsAtLevel(lv, t);
				if (s.maxHp <= 0.0f) { return Fail(path, "maxHp", "Lv" + std::to_string(lv) + " で 0 以下になります", error); }
				if (lv < t.maxLevel && rules::NextExp(lv, t) < 1)
				{
					return Fail(path, "nextExp", "Lv" + std::to_string(lv) + " の必要経験値が 1 未満です", error);
				}
				if (lv == 1) { continue; }
				const PlayerStats6 p = rules::StatsAtLevel(lv - 1, t);
				const char* dropped = nullptr;
				if (s.maxHp < p.maxHp) { dropped = "maxHp"; }
				else if (s.maxMp < p.maxMp) { dropped = "maxMp"; }
				else if (s.attack < p.attack) { dropped = "attack"; }
				else if (s.magic < p.magic) { dropped = "magic"; }
				else if (s.defense < p.defense) { dropped = "defense"; }
				else if (s.moveSpeed < p.moveSpeed) { dropped = "moveSpeed"; }
				if (dropped != nullptr)
				{
					return Fail(path, dropped, "Lv" + std::to_string(lv - 1) + " から Lv" + std::to_string(lv) + " で下がります", error);
				}
			}

			out = t;
			return true;
		}
	}
}
