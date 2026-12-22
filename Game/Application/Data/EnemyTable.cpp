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


			/** 予備動作の演出の lifetime が、予備動作の長さ以上であることを確かめる */
			bool CheckWindupFx(const FxDef& fx, const float windupTime, const std::string& path, const std::string& fxPrefix, std::string& error)
			{
				if (!fx.IsSet() || fx.lifetime >= windupTime) { return true; }
				return Fail(path, fxPrefix + "windup.lifetime", "予備動作の長さ windup(" + std::to_string(windupTime) + ")以上ではありません", error);
			}


			/** fx を読む(08 §4)。予備動作と攻撃の瞬間のものは attack へ入れる */
			bool ReadEnemyFx(const JsonValue& v, const std::string& path, const std::string& prefix, EnemyFx& out, EnemyAttackDef& attack, std::string& error)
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
				if (fx.Contains("windup") && !ReadFxDef(fx, "windup", true, path, p, attack.fxWindup, error)) { return false; }
				if (fx.Contains("attack") && !ReadFxDef(fx, "attack", true, path, p, attack.fxAttack, error)) { return false; }
				return CheckWindupFx(attack.fxWindup, attack.windup, path, p, error);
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


			/** model を読む(03 §5.2)。攻撃のアニメは attack へ入れる。model・anims の中の知らない項目名はエラー */
			bool ReadEnemyModel(const JsonValue& v, const std::string& path, const std::string& prefix, EnemyModelDef& out, EnemyAttackDef& attack, std::string& error)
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
				if (anims.Contains("attack") && !ReadRequiredNonEmptyString(anims, "attack", path, ap, attack.anim, error)) { return false; }

				out = std::move(def);
				return true;
			}


			/** attacks の 1 要素を読む(03 §5.3) */
			bool ReadEnemyAttack(const JsonValue& v, const bool hasModel, const std::string& path, const std::string& p, EnemyAttackDef& out, std::string& error)
			{
				static const std::vector<std::string> KEYS = { "id", "shape", "range", "angle", "windup", "recovery", "power", "weight", "anim", "fx" };
				if (!CheckKeys(v, KEYS, path, p, error)) { return false; }

				if (!ReadRequiredNonEmptyString(v, "id", path, p, out.id, error)) { return false; }

				std::string shape;
				if (!ReadRequiredString(v, "shape", path, p, shape, error)) { return false; }
				if (shape == "Fan") {
					if (!ReadRequiredNumber(v, "angle", path, p, out.angle, error)) { return false; }
					if (!(out.angle > 0.0f && out.angle <= 180.0f)) { return Fail(path, p + "angle", "0 より大きく 180 以下ではありません", error); }
				} else if (shape == "Circle") {
					if (v.Contains("angle")) { return Fail(path, p + "angle", "shape が Circle のときは書けません", error); }
				} else {
					return Fail(path, p + "shape", "Circle か Fan ではありません('" + shape + "')", error);
				}

				if (!ReadRequiredNumber(v, "range", path, p, out.range, error)) { return false; }
				if (!ReadRequiredNumber(v, "windup", path, p, out.windup, error)) { return false; }
				if (!ReadOptionalNumber(v, "recovery", path, p, out.recovery, error)) { return false; }
				if (!ReadOptionalNumber(v, "power", path, p, out.power, error)) { return false; }
				if (!ReadOptionalNumber(v, "weight", path, p, out.weight, error)) { return false; }
				if (!(out.range > 0.0f))     { return Fail(path, p + "range", "0 より大きい数値ではありません", error); }
				if (!(out.windup > 0.0f))    { return Fail(path, p + "windup", "0 より大きい数値ではありません", error); }
				if (!(out.recovery >= 0.0f)) { return Fail(path, p + "recovery", "0 以上の数値ではありません", error); }
				if (!(out.power >= 0.0f))    { return Fail(path, p + "power", "0 以上の数値ではありません", error); }
				if (!(out.weight > 0.0f))    { return Fail(path, p + "weight", "0 より大きい数値ではありません", error); }

				if (v.Contains("anim")) {
					if (!hasModel) { return Fail(path, p + "anim", "model の無い敵には書けません", error); }
					if (!ReadRequiredNonEmptyString(v, "anim", path, p, out.anim, error)) { return false; }
				}

				if (v.Contains("fx")) {
					const JsonValue&  fx = v["fx"];
					const std::string fp = p + "fx.";
					if (!fx.IsObject()) { return Fail(path, p + "fx", "オブジェクトではありません", error); }
					static const std::vector<std::string> FX_KEYS = { "windup", "attack" };
					if (!CheckKeys(fx, FX_KEYS, path, fp, error)) { return false; }
					if (fx.Contains("windup") && !ReadFxDef(fx, "windup", true, path, fp, out.fxWindup, error)) { return false; }
					if (fx.Contains("attack") && !ReadFxDef(fx, "attack", true, path, fp, out.fxAttack, error)) { return false; }
					if (!CheckWindupFx(out.fxWindup, out.windup, path, fp, error)) { return false; }
				}
				return true;
			}


			/**
			 * attacks を読んで e.attacks に入れる(09 §16.3.1)。無ければ、敵の項目から作った single を 1 つ入れる。
			 * 両方を書くと、どちらが効くか分からないのでエラーにする
			 */
			bool ReadEnemyAttacks(const JsonValue& v, const EnemyAttackDef& single, const std::string& path, const std::string& prefix, EnemyDef& e, std::string& error)
			{
				if (!v.Contains("attacks")) {
					e.attacks.push_back(single);
					return true;
				}

				const char* const BOTH = "attacks と一緒には書けません";
				for (const char* key : { "attackRange", "windup", "recovery" }) {
					if (v.Contains(key)) { return Fail(path, prefix + key, BOTH, error); }
				}
				if (single.fxWindup.IsSet()) { return Fail(path, prefix + "fx.windup", BOTH, error); }
				if (single.fxAttack.IsSet()) { return Fail(path, prefix + "fx.attack", BOTH, error); }
				if (!single.anim.empty())    { return Fail(path, prefix + "model.anims.attack", BOTH, error); }

				const JsonValue& list = v["attacks"];
				if (!list.IsArray()) { return Fail(path, prefix + "attacks", "配列ではありません", error); }
				if (list.Size() < 1 || list.Size() > MAX_ENEMY_ATTACK_COUNT) {
					return Fail(path, prefix + "attacks", "1〜" + std::to_string(MAX_ENEMY_ATTACK_COUNT) + " 個ではありません", error);
				}
				for (uint32_t i = 0; i < list.Size(); ++i) {
					const std::string item = prefix + "attacks[" + std::to_string(i) + "]";
					if (!list[i].IsObject()) { return Fail(path, item, "オブジェクトではありません", error); }

					EnemyAttackDef attack;
					if (!ReadEnemyAttack(list[i], e.model.HasModel(), path, item + ".", attack, error)) { return false; }
					for (const EnemyAttackDef& other : e.attacks) {
						if (other.id == attack.id) { return Fail(path, item + ".id", "id '" + attack.id + "' が重複しています", error); }
					}
					e.attacks.push_back(std::move(attack));
				}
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
				EnemyAttackDef single;   // attacks を書かない敵の、ただ 1 つの攻撃
				if (!ReadOptionalNumber(v, "attackRange", path, prefix, single.range, error)) { return false; }
				if (!ReadOptionalNumber(v, "windup", path, prefix, single.windup, error)) { return false; }
				if (!ReadOptionalNumber(v, "attackCooldown", path, prefix, e.attackCooldown, error)) { return false; }
				if (!ReadOptionalNumber(v, "staggerTime", path, prefix, e.staggerTime, error)) { return false; }
				if (!ReadOptionalNumber(v, "recovery", path, prefix, single.recovery, error)) { return false; }
				if (v.Contains("unflinching")) {
					if (!v["unflinching"].IsBool()) { return Fail(path, prefix + "unflinching", "真偽値ではありません", error); }
					e.unflinching = v["unflinching"].AsBool();
				}

				if (e.hp <= 0.0f)        { return Fail(path, prefix + "hp", "0 より大きい数値ではありません", error); }
				if (e.moveSpeed <= 0.0f) { return Fail(path, prefix + "moveSpeed", "0 より大きい数値ではありません", error); }
				if (e.scale <= 0.0f)     { return Fail(path, prefix + "scale", "0 より大きい数値ではありません", error); }
				if (e.radius <= 0.0f)    { return Fail(path, prefix + "radius", "0 より大きい数値ではありません", error); }
				if (!(single.recovery >= 0.0f)) { return Fail(path, prefix + "recovery", "0 以上の数値ではありません", error); }
				if (e.shape != "Sphere" && e.shape != "Box") { return Fail(path, prefix + "shape", "Sphere か Box ではありません('" + e.shape + "')", error); }

				if (!ReadEnemyFx(v, path, prefix, e.fx, single, error)) { return false; }
				if (!ReadEnemyModel(v, path, prefix, e.model, single, error)) { return false; }
				if (!ReadEnemyAttacks(v, single, path, prefix, e, error)) { return false; }

				table.enemies.push_back(e);
			}

			out = std::move(table);
			return true;
		}
	}
}
