#include "stdafx.h"
#include "GrowthTable.h"
#include "Util/SimpleJson.h"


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
		}


		bool LoadGrowthTable(const std::string& path, GrowthTable& out, std::string& error)
		{
			const JsonValue root = JsonParser::ParseFile(path.c_str());
			if (!root.IsObject()) { return Fail(path, "(ファイル全体)", "読めない、または JSON のオブジェクトではありません", error); }

			GrowthTable t;

			const JsonValue* base = nullptr;
			if (!GetObject(root, "base", path, base, error)) { return false; }
			if (!ReadNumber(*base, "maxHp", path, "base.", t.base.maxHp, error)) { return false; }
			if (!ReadNumber(*base, "maxMp", path, "base.", t.base.maxMp, error)) { return false; }
			if (!ReadNumber(*base, "attack", path, "base.", t.base.attack, error)) { return false; }
			if (!ReadNumber(*base, "magic", path, "base.", t.base.magic, error)) { return false; }
			if (!ReadNumber(*base, "defense", path, "base.", t.base.defense, error)) { return false; }
			if (!ReadNumber(*base, "moveSpeed", path, "base.", t.base.moveSpeed, error)) { return false; }

			const JsonValue* melee = nullptr;
			if (!GetObject(root, "melee", path, melee, error)) { return false; }
			if (!ReadNumber(*melee, "range", path, "melee.", t.melee.range, error)) { return false; }
			if (!ReadNumber(*melee, "angle", path, "melee.", t.melee.angle, error)) { return false; }
			if (!ReadNumber(*melee, "cooldown", path, "melee.", t.melee.cooldown, error)) { return false; }

			if (!ReadNumber(root, "invincibleTime", path, "", t.invincibleTime, error)) { return false; }
			if (!ReadNumber(root, "radius", path, "", t.radius, error)) { return false; }

			if (t.base.maxHp <= 0.0f)  { return Fail(path, "base.maxHp", "0 より大きい数値ではありません", error); }
			if (t.radius <= 0.0f)      { return Fail(path, "radius", "0 より大きい数値ではありません", error); }
			if (t.melee.range <= 0.0f) { return Fail(path, "melee.range", "0 より大きい数値ではありません", error); }
			if (t.melee.angle <= 0.0f) { return Fail(path, "melee.angle", "0 より大きい数値ではありません", error); }
			if (t.melee.cooldown < 0.0f) { return Fail(path, "melee.cooldown", "0 以上の数値ではありません", error); }

			out = t;
			return true;
		}
	}
}
