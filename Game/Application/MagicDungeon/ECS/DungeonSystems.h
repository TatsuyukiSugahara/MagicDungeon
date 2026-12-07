#pragma once
#include "MagicDungeon/Rules/GridCollision.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/** 主人公のアニメの登録名(AnimationComponent::AddAnimation と Play に渡す) */
			static constexpr const char* PLAYER_ANIM_IDLE = "idle";
			static constexpr const char* PLAYER_ANIM_WALK = "walk";
			static constexpr const char* PLAYER_ANIM_RUN  = "run";




			/**
			 * #1 GameInput → PlayerInputComponent(02 §6)。一時停止中・結果が出たあとも動かす
			 */
			class PlayerInputSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #2 移動の目標速度と向き(02 §6)。P1 は移動だけ
			 */
			class PlayerControlSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #4 Mover の速度で動かし、マス目で押し戻す(02 §4・§6)。
			 * プレイヤーのマスが変わったら、自動確認用のログを出す
			 */
			class MovementSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #9 階段で調べたら結果を Cleared にする(02 §6)。
			 * P1 には InteractSystem(#8)が無いので、「階段のマスの上で Confirm」をここで直接見る
			 */
			class StairsSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #11 TPS 視点の追従カメラ(02 §6)。主人公の後ろから追い、視点操作(右スティック・矢印キー)で
			 * 注視点のまわりを回る。壁にめり込まないよう、壁に当たる手前まで寄せる。揺らさない。
			 * 一時停止中・結果が出たあとも動かす
			 */
			class DungeonCameraSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;


			public:
				/** メインカメラの画角・近遠平面・アスペクト比を設定する(ワールド作成時にメインスレッドで呼ぶ) */
				static void SetupMainCamera();

				/**
				 * 注視点 focus を yaw(Y 軸回り [rad])・仰角 pitchDeg [度] から見るカメラの位置と注視点を、メインカメラへ書く。
				 * grid があれば、注視点からカメラまでの線が壁のマスに入る手前まで距離を縮める(nullptr なら縮めない)
				 */
				static void ApplyToMainCamera(const aq::math::Vector3& focus, const float yaw, const float pitchDeg,
				                              const rules::GridMap* grid);
			};




			/**
			 * #12 速さに応じて待機 / 歩き / 走りを切り替える(02 §6)
			 */
			class PlayerAnimationSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
