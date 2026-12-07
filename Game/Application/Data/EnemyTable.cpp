#include "stdafx.h"
#include "EnemyTable.h"
#include "Util/SimpleJson.h"
#include <cstddef>


namespace app
{
	namespace md
	{
		namespace
		{
			using aq::util::JsonParser;
			using aq::util::JsonValue;

			/** error を「パス: 項目: 理由」の形で埋めて false を返す */
			bool Fail(const std::string& path, const std::string& item, const std::string& reason, std::string& error)
			{
				error = path + ": " + item + ": " + reason;
				return false;
			}


			bool IsAttributeName(const std::string& s)
			{
				static const char* const NAMES[] = { "None", "Fire", "Wind", "Ice", "Thunder", "Light", "Dark" };
				for (const char* name : NAMES)
				{
					if (s == name) { return true; }
				}
				return false;
			}


			/** 必須の数値項目を読む */
			bool ReadRequiredNumber(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, float& out, std::string& error)
			{
				if (!v.Contains(key)) { return Fail(path, prefix + key, "項目がありません", error); }
				if (!v[key].IsNumber()) { return Fail(path, prefix + key, "数値ではありません", error); }
				out = v[key].AsFloat();
				return true;
			}


			/** 省略できる数値項目を読む。無ければ out はそのまま */
			bool ReadOptionalNumber(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, float& out, std::string& error)
			{
				if (!v.Contains(key)) { return true; }
				return ReadRequiredNumber(v, key, path, prefix, out, error);
			}


			bool ReadRequiredString(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, std::string& out, std::string& error)
			{
				if (!v.Contains(key)) { return Fail(path, prefix + key, "項目がありません", error); }
				if (!v[key].IsString()) { return Fail(path, prefix + key, "文字列ではありません", error); }
				out = v[key].AsString();
				return true;
			}
		}


		bool LoadEnemyTable(const std::string& path, EnemyTable& out, std::string& error)
		{
			const JsonValue root = JsonParser::ParseFile(path.c_str());
			if (!root.IsObject()) { return Fail(path, "(ファイル全体)", "読めない、または JSON のオブジェクトではありません", error); }
			if (!root.Contains("enemies") || !root["enemies"].IsArray()) { return Fail(path, "enemies", "配列ではありません", error); }

			const JsonValue& list = root["enemies"];
			EnemyTable table;
			for (uint32_t i = 0; i < list.Size(); ++i)
			{
				const JsonValue& v = list[i];
				const std::string prefix = "enemies[" + std::to_string(i) + "].";
				if (!v.IsObject()) { return Fail(path, "enemies[" + std::to_string(i) + "]", "オブジェクトではありません", error); }

				EnemyDef e;
				if (!ReadRequiredString(v, "id", path, prefix, e.id, error)) { return false; }
				if (e.id.empty()) { return Fail(path, prefix + "id", "空の文字列です", error); }
				if (table.Find(e.id) != nullptr) { return Fail(path, prefix + "id", "id '" + e.id + "' が重複しています", error); }

				if (!ReadRequiredString(v, "name", path, prefix, e.name, error)) { return false; }
				if (!ReadRequiredString(v, "attribute", path, prefix, e.attribute, error)) { return false; }
				if (!IsAttributeName(e.attribute)) { return Fail(path, prefix + "attribute", "知らない属性 '" + e.attribute + "' です(None / Fire / Wind / Ice / Thunder / Light / Dark)", error); }

				if (!ReadRequiredNumber(v, "hp", path, prefix, e.hp, error)) { return false; }
				if (!ReadRequiredNumber(v, "attack", path, prefix, e.attack, error)) { return false; }
				if (!ReadRequiredNumber(v, "defense", path, prefix, e.defense, error)) { return false; }
				if (!ReadRequiredNumber(v, "exp", path, prefix, e.exp, error)) { return false; }
				if (!ReadRequiredNumber(v, "moveSpeed", path, prefix, e.moveSpeed, error)) { return false; }
				if (!ReadRequiredNumber(v, "sightRange", path, prefix, e.sightRange, error)) { return false; }
				if (!ReadRequiredString(v, "shape", path, prefix, e.shape, error)) { return false; }
				if (!ReadRequiredNumber(v, "scale", path, prefix, e.scale, error)) { return false; }

				// 省略できる項目。radius は省略時に scale × 0.5
				e.radius = e.scale * 0.5f;
				if (!ReadOptionalNumber(v, "radius", path, prefix, e.radius, error)) { return false; }
				if (!ReadOptionalNumber(v, "attackRange", path, prefix, e.attackRange, error)) { return false; }
				if (!ReadOptionalNumber(v, "windup", path, prefix, e.windup, error)) { return false; }
				if (!ReadOptionalNumber(v, "attackCooldown", path, prefix, e.attackCooldown, error)) { return false; }
				if (!ReadOptionalNumber(v, "staggerTime", path, prefix, e.staggerTime, error)) { return false; }

				if (e.hp <= 0.0f)        { return Fail(path, prefix + "hp", "0 より大きい数値ではありません", error); }
				if (e.moveSpeed <= 0.0f) { return Fail(path, prefix + "moveSpeed", "0 より大きい数値ではありません", error); }
				if (e.scale <= 0.0f)     { return Fail(path, prefix + "scale", "0 より大きい数値ではありません", error); }
				if (e.radius <= 0.0f)    { return Fail(path, prefix + "radius", "0 より大きい数値ではありません", error); }
				if (e.shape != "Sphere" && e.shape != "Box") { return Fail(path, prefix + "shape", "Sphere か Box ではありません('" + e.shape + "')", error); }

				table.enemies.push_back(e);
			}

			out = std::move(table);
			return true;
		}
	}
}
