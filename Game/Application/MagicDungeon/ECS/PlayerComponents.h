#pragma once
#include <cstdint>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * プレイヤーの入力(md 版。02 §3.2)。PlayerInputSystem が GameInput から毎フレーム写す。
			 * AquaDash の同名の Component とは名前空間で分ける。
			 * 魔法・スロットの押下は P4 で足す。
			 */
			class PlayerInputComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::PlayerInputComponent);

			public:
				/** 移動(x = 右が +、y = 奥が +)。長さは 0〜1 */
				aq::math::Vector2 move;

				/** 視点操作(x = 右が +、y = 上を向くのが +)。長さは 0〜1 のスティック量か、キーの ±1 */
				aq::math::Vector2 look;

				/** 調べる(Confirm)を押したフレームか */
				bool interactTriggered = false;

				/** 物理攻撃(Attack)を押したフレームか */
				bool attackTriggered = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 移動の状態(02 §3.2)。プレイヤーと敵が共有する。
			 * 速度と向きは PlayerControlSystem(敵は EnemyAISystem)が書き、MovementSystem が読んで動かす。
			 */
			class MoverComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::MoverComponent);

			public:
				/** 速度 [m/秒](XZ 平面。y は使わない) */
				aq::math::Vector3 velocity;

				/** 向き(Y 軸回りの回転 [rad]。0 で +Z を向く) */
				float yaw = 0.0f;

				/** 当たり半径 [m] */
				float radius = 0.4f;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * プレイヤーの印と、プレイヤーだけが使う前回値(ログとアニメの切り替え用)。
			 * 敵と共有する MoverComponent にプレイヤー専用の値を入れないために分ける。
			 */
			class PlayerComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::PlayerComponent);

			public:
				/** 前回ログに出したマス(地図の x, y)。-1 はまだ出していない */
				int32_t loggedTileX = -1;
				int32_t loggedTileY = -1;

				/** 再生中のアニメ(aqHash32 の名前)。0 は未再生 */
				uint32_t currentAnimHash = 0;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * プレイヤーのステータスと戦闘の状態(02 §3.2)。P2 で要る分だけ持つ
			 * (レベル・経験値・MP・魔力・移動速度は P3 / P4 で足す)。
			 * 初期値はワールド作成時に Growth.json の base から入れる。
			 * 無敵の残り時間と再使用待ちを減らすのは PlayerControlSystem、HP を減らし無敵を付けるのは CombatSystem。
			 */
			class PlayerStatsComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::PlayerStatsComponent);

			public:
				/** 現在 HP と最大 HP。現在 HP が 0 になるとゲームオーバー(01 §6.1) */
				int32_t hp    = 1;
				int32_t maxHp = 1;

				/** 攻撃力・防御力(01 §6.1) */
				float attack  = 0.0f;
				float defense = 0.0f;

				/** 被弾後の無敵の残り時間 [秒]。0 より大きい間は敵の攻撃が当たらない(01 §2.4) */
				float invincibleTimer = 0.0f;

				/** 物理攻撃の再使用待ちの残り時間 [秒](01 §2.1) */
				float meleeCooldown = 0.0f;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};
		}
	}
}
