#include "stdafx.h"
#include "MagicTable.h"
#include "FxDef.h"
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

			bool IsMagicAttributeName(const std::string& s)
			{
				static const char* const NAMES[] = { "Fire", "Wind", "Ice", "Thunder", "Light", "Dark" };
				for (const char* name : NAMES)
				{
					if (s == name) { return true; }
				}
				return false;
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


			/** fx を読む。形に使えない項目はエラー(綴りの間違いを黙って無視しない。03 §2.1) */
			bool ReadFx(const JsonValue& v, const MagicShape shape, const bool hasCastTime, const std::string& path, const std::string& prefix, MagicFx& out, std::string& error)
			{
				if (!v.Contains("fx")) { return true; }
				const JsonValue& fx = v["fx"];
				const std::string p = prefix + "fx.";
				if (!fx.IsObject()) { return Fail(path, prefix + "fx", "オブジェクトではありません", error); }

				static const std::vector<std::string> ALL_KEYS = { "cast", "body", "hit", "area", "charge", "target", "scatter" };
				if (!CheckKeys(fx, ALL_KEYS, path, p, error)) { return false; }

				const bool projectile = (shape == MagicShape::Projectile);
				if (!projectile && fx.Contains("body")) { return Fail(path, p + "body", "Projectile 以外では使えません", error); }
				if (!projectile && shape != MagicShape::Beam && fx.Contains("hit")) { return Fail(path, p + "hit", "Projectile / Beam 以外では使えません", error); }
				if (projectile && fx.Contains("area")) { return Fail(path, p + "area", "Cone / Nova / Beam 以外では使えません", error); }

				if (fx.Contains("charge") && !hasCastTime) { return Fail(path, p + "charge", "castTime が 0 の魔法では使えません", error); }

				if (fx.Contains("cast") && !ReadFxDef(fx, "cast", true,  path, p, out.cast, error)) { return false; }
				if (fx.Contains("body") && !ReadFxDef(fx, "body", false, path, p, out.body, error)) { return false; }
				if (fx.Contains("hit")  && !ReadFxDef(fx, "hit",  true,  path, p, out.hit,  error)) { return false; }
				if (fx.Contains("area") && !ReadFxDef(fx, "area", true,  path, p, out.area, error)) { return false; }
				if (fx.Contains("charge") && !ReadFxDef(fx, "charge", true, path, p, out.charge, error)) { return false; }
				if (fx.Contains("target") && !ReadFxDef(fx, "target", true, path, p, out.target, error)) { return false; }
				if (fx.Contains("scatter"))
				{
					const JsonValue&  scatter = fx["scatter"];
					const std::string sp      = p + "scatter.";
					if (!scatter.IsObject()) { return Fail(path, p + "scatter", "オブジェクトではありません", error); }
					if (!CheckKeys(scatter, { "file", "lifetime", "count", "start", "duration", "reach" }, path, sp, error)) { return false; }

					float count = 0.0f;
					if (!ReadRequiredString(scatter, "file", path, sp, out.scatter.fx.file, error)) { return false; }
					if (out.scatter.fx.file.empty()) { return Fail(path, sp + "file", "空の文字列です", error); }
					if (!ReadPositive(scatter, "lifetime", path, sp, out.scatter.fx.lifetime, error)) { return false; }
					if (!ReadPositive(scatter, "count", path, sp, count, error)) { return false; }
					if (!ReadRequiredNumber(scatter, "start", path, sp, out.scatter.start, error)) { return false; }
					if (!ReadPositive(scatter, "duration", path, sp, out.scatter.duration, error)) { return false; }
					if (!ReadPositive(scatter, "reach", path, sp, out.scatter.reach, error)) { return false; }
					out.scatter.count = static_cast<int32_t>(count);
				}
				return true;
			}


			/** mark を読む。形に使えない項目はエラー(03 §2.2) */
			bool ReadMark(const JsonValue& v, const MagicShape shape, const std::string& path, const std::string& prefix, MagicMark& out, std::string& error)
			{
				if (!v.Contains("mark")) { return true; }
				const JsonValue& mark = v["mark"];
				const std::string p = prefix + "mark.";
				if (!mark.IsObject()) { return Fail(path, prefix + "mark", "オブジェクトではありません", error); }
				if (shape == MagicShape::Nova) { return Fail(path, prefix + "mark", "Nova では使えません", error); }
				if (!CheckKeys(mark, { "texture", "size", "lifetime", "delay" }, path, p, error)) { return false; }

				if (!ReadRequiredString(mark, "texture", path, p, out.texture, error)) { return false; }
				if (out.texture.empty()) { return Fail(path, p + "texture", "空の文字列です", error); }
				if (!ReadPositive(mark, "size", path, p, out.size, error)) { return false; }
				if (!ReadPositive(mark, "lifetime", path, p, out.lifetime, error)) { return false; }
				if (mark.Contains("delay"))
				{
					if (shape != MagicShape::Cone) { return Fail(path, p + "delay", "Cone 以外では使えません", error); }
					if (!ReadRequiredNumber(mark, "delay", path, p, out.delay, error)) { return false; }
					if (out.delay < 0.0f) { return Fail(path, p + "delay", "0 以上の数値ではありません", error); }
				}
				return true;
			}


			/** sound を読む。使えない項目はエラー(03 §2.3) */
			bool ReadSound(const JsonValue& v, const MagicShape shape, const bool hasCastTime, const std::string& path, const std::string& prefix, MagicSound& out, std::string& error)
			{
				if (!v.Contains("sound")) { return true; }
				const JsonValue& sound = v["sound"];
				const std::string p = prefix + "sound.";
				if (!sound.IsObject()) { return Fail(path, prefix + "sound", "オブジェクトではありません", error); }
				if (!CheckKeys(sound, { "charge", "cast", "hit" }, path, p, error)) { return false; }
				if (sound.Contains("charge") && !hasCastTime) { return Fail(path, p + "charge", "castTime が 0 の魔法では使えません", error); }
				if (sound.Contains("hit") && shape != MagicShape::Projectile) { return Fail(path, p + "hit", "Projectile 以外では使えません", error); }

				const struct { const char* key; std::string* file; } items[] = { { "charge", &out.charge }, { "cast", &out.cast }, { "hit", &out.hit } };
				for (const auto& item : items)
				{
					if (!sound.Contains(item.key)) { continue; }
					if (!ReadRequiredString(sound, item.key, path, p, *item.file, error)) { return false; }
					if (item.file->empty()) { return Fail(path, p + item.key, "空の文字列です", error); }
				}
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
				"id", "name", "attribute", "shape", "power", "mpCost", "cooldown", "speed", "range", "radius", "angle", "fx", "mark",
				"level", "castTime", "width", "blast", "sound" };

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
				else if (shape == "Beam")     { m.shape = MagicShape::Beam; }
				else { return Fail(path, prefix + "shape", "Projectile / Cone / Nova / Beam ではありません('" + shape + "')", error); }

				if (v.Contains("level"))
				{
					float level = 0.0f;
					if (!ReadRequiredNumber(v, "level", path, prefix, level, error)) { return false; }
					m.level = static_cast<int32_t>(level);
					if (level != 1.0f && level != 2.0f && level != 3.0f) { return Fail(path, prefix + "level", "1 / 2 / 3 ではありません", error); }
				}
				for (const MagicDef& other : table.magics)
				{
					// メニューは属性と段階で並べるので、同じ組み合わせは 1 つだけ(14 §3.4)
					if (other.attribute == m.attribute && other.level == m.level) { return Fail(path, prefix + "level", "属性と段階が '" + other.id + "' と重複しています", error); }
				}
				if (v.Contains("castTime"))
				{
					if (!ReadRequiredNumber(v, "castTime", path, prefix, m.castTime, error)) { return false; }
					if (m.castTime < 0.0f) { return Fail(path, prefix + "castTime", "0 以上の数値ではありません", error); }
				}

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
					if (v.Contains("blast") && !ReadPositive(v, "blast", path, prefix, m.blast, error)) { return false; }
					break;
				case MagicShape::Cone:
					if (!ReadPositive(v, "range", path, prefix, m.range, error)) { return false; }
					if (!ReadPositive(v, "angle", path, prefix, m.angle, error)) { return false; }
					break;
				case MagicShape::Beam:
					if (!ReadPositive(v, "range", path, prefix, m.range, error)) { return false; }
					if (!ReadPositive(v, "width", path, prefix, m.width, error)) { return false; }
					break;
				case MagicShape::Nova:
					if (!ReadPositive(v, "range", path, prefix, m.range, error)) { return false; }
					break;
				}

				if (!ReadFx(v, m.shape, m.castTime > 0.0f, path, prefix, m.fx, error)) { return false; }
				if (!ReadMark(v, m.shape, path, prefix, m.mark, error)) { return false; }
				if (!ReadSound(v, m.shape, m.castTime > 0.0f, path, prefix, m.sound, error)) { return false; }

				table.magics.push_back(m);
			}

			out = std::move(table);
			return true;
		}
	}
}
