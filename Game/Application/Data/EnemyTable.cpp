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


			/** model を読む(03 §5.2)。model・anims の中の知らない項目名はエラー */
			bool ReadEnemyModel(const JsonValue& v, const std::string& path, const std::string& prefix, EnemyModelDef& out, std::string& error)
			{
				if (!v.Contains("model")) { return true; }
				const JsonValue& model = v["model"];
				const std::string p = prefix + "model.";
				if (!model.IsObject()) { return Fail(path, prefix + "model", "オブジェクトではありません", error); }

				static const std::vector<std::string> KEYS = { "file", "albedo", "metallicRoughness", "normal", "anims" };
				if (!CheckKeys(model, KEYS, path, p, error)) { return false; }

				EnemyModelDef def;
				if (!ReadRequiredNonEmptyString(model, "file", path, p, def.file, error)) { return false; }
				if (!ReadRequiredNonEmptyString(model, "albedo", path, p, def.albedo, error)) { return false; }
				if (!ReadOptionalString(model, "metallicRoughness", path, p, def.metallicRoughness, error)) { return false; }
				if (!ReadOptionalString(model, "normal", path, p, def.normal, error)) { return false; }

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

				if (e.hp <= 0.0f)        { return Fail(path, prefix + "hp", "0 より大きい数値ではありません", error); }
				if (e.moveSpeed <= 0.0f) { return Fail(path, prefix + "moveSpeed", "0 より大きい数値ではありません", error); }
				if (e.scale <= 0.0f)     { return Fail(path, prefix + "scale", "0 より大きい数値ではありません", error); }
				if (e.radius <= 0.0f)    { return Fail(path, prefix + "radius", "0 より大きい数値ではありません", error); }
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
