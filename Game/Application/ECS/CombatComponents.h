#pragma once
#include "Data/AttributeTable.h"
#include "Data/EnemyTable.h"
#include "Types.h"
#include <cstdint>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/** 敵の状態(01 §2.3) */
			enum class EnemyState : uint8_t
			{
				Idle,       // 待機(初期位置へ戻る)
				Chase,      // 追跡
				Windup,     // 攻撃の予備動作(点滅する)
				Attack,     // 攻撃(当たりを出したあと。EnemyAttackDef::recovery の間は動かず、追跡へ戻る。0 なら次のフレームで戻る)
				Stagger,    // ひるみ
				Defeated,   // 倒れた印。見た目を縮めて消すまでの猶予(defeatTimer)の間は残り、EnemyAISystem が破棄を積む
			};


			/**
			 * 敵の見た目に今書いている色の種類(EnemyAISystem が色を変えるときだけ書くための記録)。
			 * 箱は BoxStaticMeshComponent の色、モデルは SkeletalMesh の色の重ね(09 §14.3)
			 */
			enum class EnemyColorState : uint8_t
			{
				Base,    // 属性色
				Flash,   // 予備動作の点滅の色
				Hit,     // 被弾の明るい色
				Guard,   // 無効(相性が合わない)の青灰色
				Frozen,  // ジャスト回避で止まっている間の青(12 §2.3)
				Defeat,  // 撃破の縮みの明るい色(被弾の明るい色と同じ)
			};


			/** 撃破の縮みの長さ [秒](CombatSystem が defeatTimer に入れ、EnemyAISystem が減らす。08 §2.4) */
			static constexpr float ENEMY_DEFEAT_TIME = 0.25f;


			/** モデルのある敵のアニメの登録名(AnimationComponent::AddAnimation と Play に渡す。09 §14.3) */
			static constexpr const char* ENEMY_ANIM_IDLE   = "idle";
			static constexpr const char* ENEMY_ANIM_MOVE   = "move";
			/** 予備動作に入った瞬間に 1 回流すアニメ。添字は EnemyDef::attacks と同じ(アニメのある攻撃だけ登録する) */
			static constexpr const char* ENEMY_ANIM_ATTACKS[MAX_ENEMY_ATTACK_COUNT] = { "attack0", "attack1", "attack2", "attack3" };




			/**
			 * 敵 1 体(02 §3.3)。見た目は同じエンティティの BoxStaticMeshComponent(箱)か、
			 * SkeletalMeshComponent + AnimationComponent(Enemy.json の model がある敵。09 §14)。移動は MoverComponent。
			 * 状態は EnemyAISystem が、HP・ひるみ・倒れたは CombatSystem が書く。
			 * 種類の値(HP の最大・攻撃力など)は持たず、セッションの敵表を defIndex で引く。
			 */
			class EnemyComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::EnemyComponent);

			public:
				/** このコンポーネントを持つエンティティのグループ(06 §1)。一時停止・ヒットストップの対象になる */
				static constexpr aq::ecs::GroupMask EntityGroupBits = group::ENEMY;

				/** 敵表(EnemyTable::enemies)の添字 = 種類 */
				int32_t defIndex = 0;

				/** ダンジョンの enemies の添字(ログの番号) */
				int32_t enemyIndex = 0;

				/** 所属する部屋(DungeonData::rooms の添字)。-1 は部屋に属さない */
				int32_t roomIndex = -1;

				/** 属性(作成時に EnemyDef::attribute を ParseAttribute したもの。相性と見た目の色に使う) */
				Attribute attribute = Attribute::None;

				/** 現在 HP(0 以下にはしない) */
				int32_t hp = 1;

				/** 状態と、その残り時間 [秒](予備動作・攻撃のあとの隙・ひるみで使う) */
				EnemyState state      = EnemyState::Idle;
				float      stateTimer = 0.0f;

				/** 攻撃の再使用待ちの残り時間 [秒] */
				float attackCooldown = 0.0f;

				/**
				 * 今の攻撃と次の攻撃(EnemyDef::attacks の添字。09 §16.3.1)。予備動作に入るたびに 今 = 次 とし、次を選び直す。
				 * 今の攻撃は次の予備動作まで変わらないので、同じフレームの CombatSystem・EnemyAnimationSystem も同じ攻撃を見る
				 */
				uint8_t attackIndex     = 0;
				uint8_t nextAttackIndex = 0;

				/** nextAttackIndex を続けて選んだ回数と、抽選の乱数の状態(xorshift。0 にしない) */
				uint8_t  attackRepeat = 0;
				uint32_t randomState  = 1;

				/** 初期位置(待機に戻ったら帰る先) */
				float homeX = 0.0f;
				float homeZ = 0.0f;

				/** ひるみで押される向き(XZ の単位ベクトル。CombatSystem が書く) */
				float knockbackX = 0.0f;
				float knockbackZ = 0.0f;

				/**
				 * 最後にこの敵へ当たったプレイヤーの攻撃の通し番号(AttackIntentComponent::serial)。
				 * 同じ 1 回の攻撃が同じ敵に 2 回当たらないことを保証する。0 はまだ当たっていない
				 */
				uint32_t lastHitPlayerSerial = 0;

				/** 被弾の潰れと光の残り時間 [秒](CombatSystem が立て、EnemyAISystem が減らして見た目に反映する。08 §2.3) */
				float hitTimer = 0.0f;

				/** 直近の被弾が無効(相性が合わず 0 ダメージ)だったか。見た目を青灰色にして、通ったときと区別する */
				bool hitGuarded = false;

				/** ジャスト回避で止まっている残り時間 [秒](CombatSystem が立て、EnemyAISystem が減らす。青く見せるためだけに使う。12 §2.3) */
				float justFreezeTimer = 0.0f;

				/** 今 見た目(箱の色・モデルの色の重ね)に書いている色の種類(色を変えるときだけ書くため) */
				EnemyColorState colorState = EnemyColorState::Base;

				/** 撃破の縮みの残り時間 [秒](CombatSystem が ENEMY_DEFEAT_TIME を入れ、EnemyAISystem が減らす。0 で破棄を積む) */
				float defeatTimer = 0.0f;

				/** 歩きの上下の動きの経過時間 [秒](動いている間だけ EnemyAISystem が進め、止まったら 0 へ戻す。08 §2.4) */
				float walkTimer = 0.0f;

				/** 攻撃の伸びの残り時間 [秒](攻撃を出したフレームに EnemyAISystem が立て、dt で減らす。08 §2.4) */
				float flourishTimer = 0.0f;

				/** 今流しているアニメの登録名のハッシュ(モデルの敵だけ。EnemyAnimationSystem が切り替えるときだけ Play するため。09 §14.3) */
				uint32_t currentAnimHash = 0;

				/** 前のフレームに EnemyAnimationSystem が見た状態(予備動作に入った瞬間を知るため) */
				EnemyState lastAnimState = EnemyState::Idle;

				/** 攻撃のアニメを流している最中か(終わり(IsPlaying が false)まで待機・移動へ切り替えない) */
				bool attackAnimPlaying = false;

				/** 攻撃のアニメを流し始めてからの時間 [秒](クリップが読めないときの打ち切りの上限に使う) */
				float attackAnimElapsed = 0.0f;

				/** モデルの流れる模様の今のずれ [m](flow × 経過時間。EnemyAnimationSystem が進める。09 §14.8) */
				aq::math::Vector3 patternOffset = aq::math::Vector3(0.0f, 0.0f, 0.0f);

				/** 破棄の遅延コマンドを積んだか(2 回積まないため) */
				bool removeRequested = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/** 攻撃の形 */
			enum class AttackShape : uint8_t
			{
				None,     // 今フレームは攻撃しない
				Fan,      // 扇(中心・向き・半径・角度)
				Circle,   // 円(中心・半径)
				Beam,     // 長方形(中心から向きへ radius の長さ・width の全幅。14)
			};


			/** 誰の攻撃か */
			enum class AttackOwner : uint8_t
			{
				Player,
				Enemy,
			};




			/**
			 * 今フレームの攻撃(02 §3.3)。**攻撃する側(プレイヤー・敵)に最初から付けておく。**
			 * PlayerControlSystem / EnemyAISystem が書き、同じフレームの CombatSystem が読んで「なし」に戻す。
			 * エンティティを作らないので、遅延コマンドを待たずに同じフレームで判定できる。
			 * ダメージは受ける側の防御力で変わるので、ここには攻撃力を入れ、CombatSystem が rules の式で計算する。
			 * プレイヤーの攻撃は物理(扇)か、魔法の Cone(扇)/ Nova(円)。魔法のときは magicIndex と magicPower を持ち、
			 * attack に魔力を入れる(rules::CalcMagicDamage)。属性は物理なら None、魔法ならその魔法の属性
			 * (CombatSystem が rules::CanDamage で相性を見る)。
			 */
			class AttackIntentComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::AttackIntentComponent);

			public:
				AttackShape shape = AttackShape::None;
				AttackOwner owner = AttackOwner::Player;

				/** 中心(XZ) */
				float centerX = 0.0f;
				float centerZ = 0.0f;

				/** 向き(Y 軸回り [rad]。0 で +Z)。扇だけ */
				float yaw = 0.0f;

				/** 半径 [m] */
				float radius = 0.0f;

				/** 扇の全幅 [度]。扇だけ */
				float angleDeg = 0.0f;

				/**
				 * 攻撃する側の攻撃力(ダメージは CombatSystem が受ける側の防御力から計算する)。
				 * 魔法(magicIndex が 0 以上)のときは魔力(PlayerStats.magic)
				 */
				float attack = 0.0f;

				/** 全幅 [m]。Beam だけ */
				float width = 0.0f;

				/** 魔法の攻撃なら MagicTable の添字、物理(殴り・敵の攻撃)なら -1 */
				int32_t magicIndex = -1;

				/** 魔法の power(magicIndex が 0 以上のときだけ使う) */
				float magicPower = 0.0f;

				/** 攻撃の属性(物理・敵の攻撃は None。プレイヤーへの敵の攻撃には相性を使わない) */
				Attribute attribute = Attribute::None;

				/** 攻撃の通し番号。書く側が攻撃のたびに 1 足す(0 は使わない) */
				uint32_t serial = 0;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/** 頭上の文字が出ている時間 [秒](04 §2) */
			static constexpr float FLOATING_TEXT_LIFETIME = 0.8f;

			/** 頭上の文字のバイト数(UTF-8。終端を含む。「無効」は 6 バイト) */
			static constexpr uint32_t FLOATING_TEXT_SIZE = 16;


			/**
			 * 敵の頭上に出る文字(02 §3.3)。CombatSystem が遅延コマンドで作り、FloatingTextSystem だけが
			 * 残り時間を減らして上へ動かし、0 で破棄の遅延コマンドを積む。
			 * 表示は InGameState(メインスレッド)が読んで HUD に渡す(04 §2)。
			 * 文字はダメージの数値(「12」。白)か、相性が合わないときの「無効」(灰)。
			 */
			class FloatingTextComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::FloatingTextComponent);

			public:
				/** 出す文字(UTF-8。終端あり) */
				char text[FLOATING_TEXT_SIZE] = {};

				/** 文字の色(a は出始めの濃さ。残り時間で薄くするのは HUD) */
				aq::math::Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };

				/** ワールド座標 */
				aq::math::Vector3 position;

				/** 残り時間 [秒] */
				float remaining = 0.0f;

				/** 破棄の遅延コマンドを積んだか(2 回積まないため) */
				bool destroyRequested = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};
		}
	}
}
