#pragma once
#include <string>
#include <vector>
#include "FxDef.h"


namespace app
{
	namespace md
	{
		/**
		 * 敵のエフェクト(08 §4)。省略したものは指定なし(IsSet() が false)。
		 * hit: 被弾 / guard: ダメージ 0 の被弾 / defeat: 撃破 / windup: 予備動作の間 / attack: 攻撃の瞬間
		 */
		struct EnemyFx
		{
			FxDef hit;
			FxDef guard;
			FxDef defeat;
			FxDef windup;
			FxDef attack;
		};


		/**
		 * 敵 1 種類の定義(03 §5)。ECS・UI・描画に依存しない。
		 */
		struct EnemyDef
		{
			std::string id;
			std::string name;
			std::string attribute = "None";   // None / Fire / Wind / Ice / Thunder / Light / Dark(P5 で使う)
			float hp = 1.0f;
			float attack = 1.0f;
			float defense = 0.0f;
			float exp = 0.0f;
			float moveSpeed = 2.0f;
			float radius = 0.4f;              // 省略時は scale × 0.5
			float sightRange = 6.0f;
			float attackRange = 1.0f;         // 省略時 1.0
			float windup = 0.5f;              // 省略時 0.5
			float attackCooldown = 1.2f;      // 省略時 1.2
			float staggerTime = 0.4f;         // 省略時 0.4
			std::string shape = "Sphere";     // Sphere / Box
			float scale = 0.8f;
			EnemyFx fx;                       // エフェクト(省略可。08 §4)
		};


		/**
		 * Enemy.json の読み込み結果。読み込んだあとは変更しない値として共有する。
		 */
		struct EnemyTable
		{
			std::vector<EnemyDef> enemies;

			/** id で引く。無ければ nullptr */
			const EnemyDef* Find(const std::string& id) const
			{
				for (const auto& enemy : enemies) {
					if (enemy.id == id) { return &enemy; }
				}
				return nullptr;
			}
		};


		/**
		 * Enemy.json を読んで検証する。成功したら true。失敗したら false を返し、error に
		 * 「パス: 項目: 理由」を日本語で入れる。検証: enemies が配列 / id が一意で空でない /
		 * id・name・attribute(7 属性のどれか)・hp・attack・defense・exp・moveSpeed・sightRange・shape・scale は必須 /
		 * hp・moveSpeed・scale・radius は 0 より大きい / shape は Sphere か Box。
		 * attackRange・windup・attackCooldown・staggerTime・radius は省略できる(既定値は EnemyDef のコメント)。
		 * fx は省略できる。あれば hit・guard・defeat・windup・attack だけで(知らない項目名はエラー)、各項目は file(空でない文字列)と
		 * lifetime(0 より大きい数)が必須。windup の lifetime は、その敵の windup 以上でなければエラー。
		 */
		bool LoadEnemyTable(const std::string& path, EnemyTable& out, std::string& error);
	}
}
