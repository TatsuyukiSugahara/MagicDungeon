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
			 * 敵の予備動作の点滅の色(BoxStaticMeshComponent。01 §2.3)。ふだんの色は属性の表示色(GetAttributeColor。01 §3.1)で、
			 * 予備動作の間は属性色とこの色を交互にする
			 */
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
			 * #2 移動の目標速度と向き、物理攻撃(自分の AttackIntent に扇を書く)、無敵時間と再使用待ちを減らす(02 §6)。
			 * スロットの切り替え、MP の自然回復、魔法の再使用待ち、魔法の発動(Cone / Nova は AttackIntent に書き、
			 * Projectile は弾の作成の遅延コマンドを積む。Cone / Nova の演出も遅延コマンドで作る)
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
			 * #5 弾を動かす(02 §6)。壁のマスに入る・射程が尽きる → 消えた印 + 破棄の遅延コマンド。
			 * 1 フレームの移動量が弾の半径を超えるときは小さく分けて壁を判定する(すり抜け防止)
			 */
			class ProjectileSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #6 全員の AttackIntent と、消えていない弾の命中を集めてダメージを決める(02 §6)。
			 * 相性は出口の 1 か所で rules::CanDamage を呼んで決め、合わなければダメージ 0(「無効」を出し、ひるみは与える)。
			 * HP を減らし、ひるみ・無敵を付け、頭上の文字を出す(作成の遅延コマンド)。命中した弾 → 消えた印 + 破棄。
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
			 * #8 プレイヤーの近くの宝箱 / 階段に調べる入力があれば処理する(02 §6)。
			 * 宝箱 → rules::AcquireMagic → 通知(持っていた魔法なら MP 全回復)。宝箱を優先し、宝箱が無ければ
			 * 階段のマスの上で調べた印(InteractComponent)を立てる。近さの条件は FindInteractTarget(Interaction.h)
			 */
			class InteractSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #9 階段で調べた印(InteractSystem が立てる InteractComponent)があり、HP が 1 以上なら結果を Cleared にする(02 §6)
			 */
			class StairsSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};




			/**
			 * #10 扉(02 §6)。扉ごとに、開く条件の部屋の敵(倒れた印の無いもの)が 0 になったら開く
			 * (部屋に最初から敵がいなければ最初のフレームで開く)。開いたら箱を床の下へ沈め、DoorGridComponent の
			 * そのマスを通れるようにし、通知「どこかで扉が開いた」を積み、扉 ID ごとに 1 回ログを出す。
			 * MovementSystem より後に動くので、移動は前フレームの扉の状態を読む(02 §4)
			 */
			class DoorSystem : public aq::ecs::SystemBase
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




			/**
			 * 魔法の演出(EffectComponent)の残り時間を減らし、0 になったら破棄の遅延コマンドを積む。
			 * FloatingTextSystem と同じく、一時停止中・結果が出たあとも動かす(残った演出が消えるように)
			 */
			class EffectSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
