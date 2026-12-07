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
			 * 攻撃・魔法・スロットの押下は P2 / P4 で足す。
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


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 移動の状態(02 §3.2)。プレイヤーと敵が共有する。
			 * 速度と向きは PlayerControlSystem(敵は P2 の EnemyAISystem)が書き、MovementSystem が読んで動かす。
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
		}
	}
}
