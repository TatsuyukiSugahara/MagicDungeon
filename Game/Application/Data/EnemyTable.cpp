#include "stdafx.h"
#include "EnemyTable.h"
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


			/** fx を読む(08 §4)。windup の lifetime は予備動作の長さ(windupTime)以上であること */
			bool ReadEnemyFx(const JsonValue& v, const float windupTime, const std::string& path, const std::string& prefix, EnemyFx& out, std::string& error)
			{
				if (!v.Contains("fx")) { return true; }
				const JsonValue& fx = v["fx"];
				const std::string p = prefix + "fx.";
				if (!fx.IsObject()) { return Fail(path, prefix + "fx", "オブジェクトではありません", error); }

				static const std::vector<std::string> KEYS = { "hit", "guard", "defeat", "windup", "attack" };
				if (!CheckKeys(fx, KEYS, path, p, error)) { return false; }

				if (fx.Contains("hit")    && !ReadFxDef(fx, "hit",    true, path, p, out.hit,    error)) { return false; }
				if (fx.Contains("guard")  && !ReadFxDef(fx, "guard",  true, path, p, out.guard,  error)) { return false; }
				if (fx.Contains("defeat") && !ReadFxDef(fx, "defeat", true, path, p, out.defeat, error)) { return false; }
				if (fx.Contains("windup") && !ReadFxDef(fx, "windup", true, path, p, out.windup, error)) { return false; }
				if (fx.Contains("attack") && !ReadFxDef(fx, "attack", true, path, p, out.attack, error)) { return false; }

				if (out.windup.IsSet() && out.windup.lifetime < windupTime)
				{
					return Fail(path, p + "windup.lifetime", "予備動作の長さ windup(" + std::to_string(windupTime) + ")以上ではありません", error);
				}
				return true;
			}


			/** 空でない必須の文字列項目を読む */
			bool ReadRequiredNonEmptyString(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, std::string& out, std::string& error)
			{
				if (!ReadRequiredString(v, key, path, prefix, out, error)) { return false; }
				if (out.empty()) { return Fail(path, prefix + key, "空の文字列です", error); }
				return true;
			}


			/** 省略できる文字列項目を読む。無ければ out はそのまま */
			bool ReadOptionalString(const JsonValue& v, const char* key, const std::string& path, const std::string& prefix, std::string& out, std::string& error)
			{
				if (!v.Contains(key)) { return true; }
				return ReadRequiredString(v, key, path, prefix, out, error);
			}


			/** 数値 3 つの配列を読む。checkRange が true なら各要素が 0〜1 であることも調べる */
			bool ReadFloat3(const JsonValue& v, const char* key, const bool checkRange, const std::string& path, const std::string& prefix, float (&out)[3], std::string& error)
			{
				if (!v.Contains(key)) { return Fail(path, prefix + key, "項目がありません", error); }
				const JsonValue& arr = v[key];
				if (!arr.IsArray()) { return Fail(path, prefix + key, "配列ではありません", error); }
				if (arr.Size() != 3) { return Fail(path, prefix + key, "数値 3 つではありません", error); }
				for (uint32_t i = 0; i < 3; ++i)
				{
					const std::string elem = prefix + key + "[" + std::to_string(i) + "]";
					if (!arr[i].IsNumber()) { return Fail(path, elem, "数値ではありません", error); }
					const float f = arr[i].AsFloat();
					if (checkRange && !(f >= 0.0f && f <= 1.0f)) { return Fail(path, elem, "0〜1 の範囲ではありません", error); }
					out[i] = f;
				}
				return true;
			}


			/** model.pattern を読む(03 §5.2)。省略時は out を変えない */
			bool ReadEnemyPattern(const JsonValue& model, const std::string& path, const std::string& prefix, EnemyPatternDef& out, std::string& error)
			{
				if (!model.Contains("pattern")) { return true; }
				const JsonValue& pattern = model["pattern"];
				const std::string p = prefix + "pattern.";
				if (!pattern.IsObject()) { return Fail(path, prefix + "pattern", "オブジェクトではありません", error); }

				static const std::vector<std::string> KEYS = { "color", "strength", "cellSize", "radius", "softness", "flow" };
				if (!CheckKeys(pattern, KEYS, path, p, error)) { return false; }

				EnemyPatternDef def;
				if (!ReadFloat3(pattern, "color", true, path, p, def.color, error)) { return false; }
				if (!ReadRequiredNumber(pattern, "strength", path, p, def.strength, error)) { return false; }
				if (!ReadRequiredNumber(pattern, "cellSize", path, p, def.cellSize, error)) { return false; }
				if (!ReadRequiredNumber(pattern, "radius", path, p, def.radius, error)) { return false; }
				if (!ReadRequiredNumber(pattern, "softness", path, p, def.softness, error)) { return false; }
				if (!ReadFloat3(pattern, "flow", false, path, p, def.flow, error)) { return false; }

				if (!(def.strength >= 0.0f && def.strength <= 1.0f)) { return Fail(path, p + "strength", "0〜1 の範囲ではありません", error); }
				if (!(def.cellSize > 0.0f)) { return Fail(path, p + "cellSize", "0 より大きくありません", error); }
				if (!(def.radius > 0.0f && def.radius <= 0.5f)) { return Fail(path, p + "radius", "0 より大きく 0.5 以下ではありません", error); }
				if (!(def.softness >= 0.0f && def.softness <= 0.25f)) { return Fail(path, p + "softness", "0〜0.25 の範囲ではありません", error); }

				def.enabled = true;
				out = def;
				return true;
			}


			/** model を読む(03 §5.2)。model・anims の中の知らない項目名はエラー */
			bool ReadEnemyModel(const JsonValue& v, const std::string& path, const std::string& prefix, EnemyModelDef& out, std::string& error)
			{
				if (!v.Contains("model")) { return true; }
				const JsonValue& model = v["model"];
				const std::string p = prefix + "model.";
				if (!model.IsObject()) { return Fail(path, prefix + "model", "オブジェクトではありません", error); }

				static const std::vector<std::string> KEYS = { "file", "albedo", "metallicRoughness", "normal", "anims", "pattern", "spring", "tint", "height", "emissive", "emissiveScale" };
				if (!CheckKeys(model, KEYS, path, p, error)) { return false; }

				EnemyModelDef def;
				if (!ReadRequiredNonEmptyString(model, "file", path, p, def.file, error)) { return false; }
				if (!ReadRequiredNonEmptyString(model, "albedo", path, p, def.albedo, error)) { return false; }
				if (!ReadOptionalString(model, "metallicRoughness", path, p, def.metallicRoughness, error)) { return false; }
				if (!ReadOptionalString(model, "normal", path, p, def.normal, error)) { return false; }
				if (model.Contains("spring") && !ReadRequiredNonEmptyString(model, "spring", path, p, def.spring, error)) { return false; }

				if (model.Contains("emissive") && !ReadRequiredNonEmptyString(model, "emissive", path, p, def.emissive, error)) { return false; }
				if (!ReadOptionalNumber(model, "emissiveScale", path, p, def.emissiveScale, error)) { return false; }
				if (!(def.emissiveScale >= 0.0f)) { return Fail(path, p + "emissiveScale", "0 以上の数値ではありません", error); }
				if (model.Contains("tint")) {
					if (!ReadRequiredNumber(model, "tint", path, p, def.tint, error)) { return false; }
					if (!(def.tint >= 0.0f && def.tint <= 1.0f)) { return Fail(path, p + "tint", "0〜1 の範囲ではありません", error); }
				}
				if (model.Contains("height")) {
					if (!ReadRequiredNumber(model, "height", path, p, def.height, error)) { return false; }
					if (!(def.height > 0.0f)) { return Fail(path, p + "height", "0 より大きくありません", error); }
				}

				if (!ReadEnemyPattern(model, path, p, def.pattern, error)) { return false; }

				if (!model.Contains("anims")) { return Fail(path, p + "anims", "項目がありません", error); }
				const JsonValue& anims = model["anims"];
				const std::string ap = p + "anims.";
				if (!anims.IsObject()) { return Fail(path, p + "anims", "オブジェクトではありません", error); }

				static const std::vector<std::string> ANIM_KEYS = { "idle", "move", "attack" };
				if (!CheckKeys(anims, ANIM_KEYS, path, ap, error)) { return false; }

				if (!ReadRequiredNonEmptyString(anims, "idle", path, ap, def.animIdle, error)) { return false; }
				if (!ReadRequiredNonEmptyString(anims, "move", path, ap, def.animMove, error)) { return false; }
				if (anims.Contains("attack") && !ReadRequiredNonEmptyString(anims, "attack", path, ap, def.animAttack, error)) { return false; }

				out = std::move(def);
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
				if (!ReadOptionalNumber(v, "recovery", path, prefix, e.recovery, error)) { return false; }

				if (e.hp <= 0.0f)        { return Fail(path, prefix + "hp", "0 より大きい数値ではありません", error); }
				if (e.moveSpeed <= 0.0f) { return Fail(path, prefix + "moveSpeed", "0 より大きい数値ではありません", error); }
				if (e.scale <= 0.0f)     { return Fail(path, prefix + "scale", "0 より大きい数値ではありません", error); }
				if (e.radius <= 0.0f)    { return Fail(path, prefix + "radius", "0 より大きい数値ではありません", error); }
				if (!(e.recovery >= 0.0f)) { return Fail(path, prefix + "recovery", "0 以上の数値ではありません", error); }
				if (e.shape != "Sphere" && e.shape != "Box") { return Fail(path, prefix + "shape", "Sphere か Box ではありません('" + e.shape + "')", error); }

				if (!ReadEnemyFx(v, e.windup, path, prefix, e.fx, error)) { return false; }
				if (!ReadEnemyModel(v, path, prefix, e.model, error)) { return false; }

				table.enemies.push_back(e);
			}

			out = std::move(table);
			return true;
		}
	}
}
