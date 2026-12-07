#pragma once
#include "MagicDungeon/Rules/Magic.h"
#include <cstdint>
#include <string>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * 属性の表示色(01 §3.1。弾・演出・HUD のスロット枠に使う)。値は 03 §4 の colors と同じ。
			 * 知らない属性は None の灰色を返す。
			 * TODO(P5): Attribute.json の colors から取る(ここは 1 か所にまとめた仮の表)
			 */
			inline aq::math::Vector4 GetAttributeColor(const std::string& attribute)
			{
				if (attribute == "Fire")    { return { 0.90f, 0.25f, 0.15f, 1.0f }; }
				if (attribute == "Wind")    { return { 0.30f, 0.80f, 0.35f, 1.0f }; }
				if (attribute == "Ice")     { return { 0.45f, 0.80f, 0.95f, 1.0f }; }
				if (attribute == "Thunder") { return { 0.95f, 0.85f, 0.20f, 1.0f }; }
				if (attribute == "Light")   { return { 0.95f, 0.95f, 0.90f, 1.0f }; }
				if (attribute == "Dark")    { return { 0.50f, 0.25f, 0.70f, 1.0f }; }
				return { 0.60f, 0.60f, 0.60f, 1.0f };
			}




			/**
			 * 魔法の所持とスロット(02 §3.2・01 §4)。プレイヤーに付ける。
			 * 中身は rules::MagicInventory(所持魔法リスト・スロット・選択中スロット・魔法ごとの再使用待ち)。
			 * スロットの切り替え・再使用待ち・発動は PlayerControlSystem、宝箱で手に入れたときの割り当ては InteractSystem が書く。
			 * 割り当てのルールは rules::AcquireMagic にだけあり、ここから直接スロットを書き換えない(01 §4.4)。
			 */
			class MagicInventoryComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::MagicInventoryComponent);

			public:
				rules::MagicInventory inventory;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 飛んでいる魔法の弾(02 §3.3)。PlayerControlSystem が作成の遅延コマンドで作るので、撃った次のフレームから飛ぶ。
			 * 動かすのは ProjectileSystem、命中は CombatSystem。見た目は同じエンティティの BoxStaticMeshComponent。
			 * MoverComponent は付けない(MovementSystem に動かされないため)。
			 * ダメージは受ける側の防御力で変わるので、魔法の power と撃ったときの魔力を持ち、CombatSystem が式で計算する。
			 */
			class ProjectileComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::ProjectileComponent);

			public:
				/** 魔法(MagicTable の添字) */
				int32_t magicIndex = -1;

				/** ダメージの元になる値: 魔法の power と、撃ったときの魔力(PlayerStats.magic) */
				float power     = 0.0f;
				float magicStat = 0.0f;

				/** 速度 [m/秒](XZ 平面) */
				float velocityX = 0.0f;
				float velocityZ = 0.0f;

				/** 当たり半径 [m] */
				float radius = 0.0f;

				/** 残りの射程 [m] */
				float remainingRange = 0.0f;

				/**
				 * 消えた印。壁・射程切れ(ProjectileSystem)か命中(CombatSystem)で、破棄の遅延コマンドと同時に立てる。
				 * 破棄が反映されるまでの間、どの System もこの印の付いた弾を無視する(02 §3.3)
				 */
				bool consumed = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 寿命だけを持つ演出(Cone / Nova の判定が一瞬なので、見分けがつくよう出す平たい箱)。
			 * PlayerControlSystem が作成の遅延コマンドで作り、EffectSystem だけが残り時間を減らして 0 で破棄の遅延コマンドを積む。
			 * 見た目は同じエンティティの BoxStaticMeshComponent。
			 */
			class EffectComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::EffectComponent);

			public:
				/** 残り時間 [秒] */
				float remaining = 0.0f;

				/** 破棄の遅延コマンドを積んだか(2 回積まないため) */
				bool destroyRequested = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 調べた結果のうち、ほかの System に渡すもの(02 §6 #8 → #9)。プレイヤーに付ける。
			 * **InteractSystem だけが書く**(毎フレーム最初に下ろし、階段のマスの上で調べたフレームだけ立てる)。
			 * StairsSystem が読んで結果を Cleared にする。
			 */
			class InteractComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::InteractComponent);

			public:
				/** このフレームに階段のマスの上で調べたか */
				bool stairsTriggered = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};
		}
	}
}
