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

			/** 敵の色(BoxStaticMeshComponent)。属性の色は P5(01 §3.1)。予備動作の間は点滅の色と交互にする(01 §2.3) */
			static const aq::math::Vector4 ENEMY_BASE_COLOR  = { 0.6f, 0.6f, 0.6f, 1.0f };
			static const aq::math::Vector4 ENEMY_FLASH_COLOR = { 1.0f, 0.3f, 0.2f, 1.0f };




			/**
			 * #1 GameInput → PlayerInputComponent(02 §6)。一時停止中・結果が出たあとも動かす
			 */
			class PlayerInputSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #2 移動の目標速度と向き、物理攻撃(自分の AttackIntent に扇を書く)、無敵時間と再使用待ちを減らす(02 §6)
			 */
			class PlayerControlSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #3 敵の状態機械(01 §2.3・02 §6)。待機 → 追跡 → 予備動作 → 攻撃 → 追跡、ひるみ。
			 * 攻撃は予備動作の終わりに自分の AttackIntent に円を書く。予備動作の間は色を点滅させる
			 */
			class EnemyAISystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #4 Mover の速度で動かし、マス目で押し戻す(02 §4・§6)。敵どうしは重ならないよう押し合う。
			 * プレイヤーのマスが変わったら、自動確認用のログを出す
			 */
			class MovementSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #6 全員の AttackIntent を集めてダメージを決める(02 §6。P2 は物理のみ)。
			 * HP を減らし、ひるみ・無敵を付け、頭上の文字を出す(作成の遅延コマンド)。
			 * 撃破 → 倒れた印 + 破棄の遅延コマンド + 撃破数 + 経験値(rules::AddExp)。レベルが上がったら
			 * ステータスを計算し直し、通知を積む(P3)。読んだ AttackIntent は「なし」に戻す
			 */
			class CombatSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #7 プレイヤーの HP が 0 以下 → 結果を Dead にする(02 §6)。StairsSystem より前に置き、死亡を優先する
			 */
			class PlayerHealthSystem : public aq::ecs::SystemBase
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




			/**
			 * #13 頭上の文字の残り時間を減らし、上へ動かす。0 になったら破棄の遅延コマンドを積む(02 §6)。
			 * 一時停止中・結果が出たあとも動かす(残った文字が消えるように)
			 */
			class FloatingTextSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
