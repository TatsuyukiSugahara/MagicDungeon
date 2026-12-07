#include "stdafx.h"
#include "MagicTable.h"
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


			bool IsMagicAttributeName(const std::string& s)
			{
				static const char* const NAMES[] = { "Fire", "Wind", "Ice", "Thunder", "Light", "Dark" };
				for (const char* name : NAMES)
				{
					if (s == name) { return true; }
				}
				return false;
			}


			/** obj の項目名が allowed のどれかであること(知らない項目名はエラー) */
			bool CheckKeys(const JsonValue& obj, const std::vector<std::string>& allowed, const std::string& path, const std::string& prefix, std::string& error)
			{
				for (const auto& kv : obj.GetObject())
				{
					bool known = false;
					for (const std::string& a : allowed) { if (a == kv.first) { known = true; break; } }
					if (!known) { return Fail(path, prefix + kv.first, "知らない項目名です", error); }
				}
				return true;
			}


			bool ReadRequiredNumber(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, float& out, std::string& error)
			{
				if (!v.Contains(key)) { return Fail(path, prefix + key, "項目がありません", error); }
				if (!v[key].IsNumber()) { return Fail(path, prefix + key, "数値ではありません", error); }
				out = v[key].AsFloat();
				return true;
			}


			bool ReadRequiredString(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, std::string& out, std::string& error)
			{
				if (!v.Contains(key)) { return Fail(path, prefix + key, "項目がありません", error); }
				if (!v[key].IsString()) { return Fail(path, prefix + key, "文字列ではありません", error); }
				out = v[key].AsString();
				return true;
			}


			/** 必須の数値項目を読み、0 より大きいことを確かめる */
			bool ReadPositive(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, float& out, std::string& error)
			{
				if (!ReadRequiredNumber(v, key, path, prefix, out, error)) { return false; }
				if (out <= 0.0f) { return Fail(path, prefix + key, "0 より大きい数値ではありません", error); }
				return true;
			}
		}


		bool LoadMagicTable(const std::string& path, MagicTable& out, std::string& error)
		{
			const JsonValue root = JsonParser::ParseFile(path.c_str());
			if (!root.IsObject()) { return Fail(path, "(ファイル全体)", "読めない、または JSON のオブジェクトではありません", error); }
			if (!CheckKeys(root, { "magics" }, path, "", error)) { return false; }
			if (!root.Contains("magics") || !root["magics"].IsArray()) { return Fail(path, "magics", "配列ではありません", error); }

			static const std::vector<std::string> ALLOWED = {
				"id", "name", "attribute", "shape", "power", "mpCost", "cooldown", "speed", "range", "radius", "angle" };

			const JsonValue& list = root["magics"];
			MagicTable table;
			for (uint32_t i = 0; i < list.Size(); ++i)
			{
				const JsonValue& v = list[i];
				const std::string prefix = "magics[" + std::to_string(i) + "].";
				if (!v.IsObject()) { return Fail(path, "magics[" + std::to_string(i) + "]", "オブジェクトではありません", error); }
				if (!CheckKeys(v, ALLOWED, path, prefix, error)) { return false; }

				MagicDef m;
				if (!ReadRequiredString(v, "id", path, prefix, m.id, error)) { return false; }
				if (m.id.empty()) { return Fail(path, prefix + "id", "空の文字列です", error); }
				if (table.IndexOf(m.id) >= 0) { return Fail(path, prefix + "id", "id '" + m.id + "' が重複しています", error); }

				if (!ReadRequiredString(v, "name", path, prefix, m.name, error)) { return false; }
				if (!ReadRequiredString(v, "attribute", path, prefix, m.attribute, error)) { return false; }
				if (!IsMagicAttributeName(m.attribute)) { return Fail(path, prefix + "attribute", "知らない属性 '" + m.attribute + "' です(Fire / Wind / Ice / Thunder / Light / Dark。None は不可)", error); }

				std::string shape;
				if (!ReadRequiredString(v, "shape", path, prefix, shape, error)) { return false; }
				if (shape == "Projectile")    { m.shape = MagicShape::Projectile; }
				else if (shape == "Cone")     { m.shape = MagicShape::Cone; }
				else if (shape == "Nova")     { m.shape = MagicShape::Nova; }
				else { return Fail(path, prefix + "shape", "Projectile / Cone / Nova ではありません('" + shape + "')", error); }

				if (!ReadPositive(v, "power", path, prefix, m.power, error)) { return false; }
				if (!ReadRequiredNumber(v, "mpCost", path, prefix, m.mpCost, error)) { return false; }
				if (m.mpCost < 0.0f) { return Fail(path, prefix + "mpCost", "0 以上の数値ではありません", error); }
				if (!ReadRequiredNumber(v, "cooldown", path, prefix, m.cooldown, error)) { return false; }
				if (m.cooldown < 0.0f) { return Fail(path, prefix + "cooldown", "0 以上の数値ではありません", error); }

				switch (m.shape)
				{
				case MagicShape::Projectile:
					if (!ReadPositive(v, "speed", path, prefix, m.speed, error)) { return false; }
					if (!ReadPositive(v, "range", path, prefix, m.range, error)) { return false; }
					if (!ReadPositive(v, "radius", path, prefix, m.radius, error)) { return false; }
					break;
				case MagicShape::Cone:
					if (!ReadPositive(v, "range", path, prefix, m.range, error)) { return false; }
					if (!ReadPositive(v, "angle", path, prefix, m.angle, error)) { return false; }
					break;
				case MagicShape::Nova:
					if (!ReadPositive(v, "range", path, prefix, m.range, error)) { return false; }
					break;
				}

				table.magics.push_back(m);
			}

			out = std::move(table);
			return true;
		}
	}
}
