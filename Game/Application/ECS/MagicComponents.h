#pragma once
#include "Data/AttributeTable.h"
#include "Data/MagicTable.h"
#include "Rules/Magic.h"
#include "Types.h"
#include <cstdint>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/** 相性表が無いとき(ワールドが無い間)の色 */
			static const aq::math::Vector4 ATTRIBUTE_FALLBACK_COLOR = { 0.6f, 0.6f, 0.6f, 1.0f };


			/**
			 * 属性の表示色(01 §3.1。敵・弾・演出・HUD のスロット枠に使う)。Attribute.json の colors(03 §4)から取る。
			 * 表が無い・属性が範囲外のときは灰色を返す。
			 */
			inline aq::math::Vector4 GetAttributeColor(const AttributeTable* table, const Attribute attribute)
			{
				const int32_t index = static_cast<int32_t>(attribute);
				if (table == nullptr || index < 0 || index >= ATTRIBUTE_COUNT) { return ATTRIBUTE_FALLBACK_COLOR; }

				const float* rgb = table->colors[index];
				return { rgb[0], rgb[1], rgb[2], 1.0f };
			}




			/** パーティクル演出の種類(07・08。魔法は Magic.json の fx の項目名と同じ。敵・近接は 08 §2) */
			enum class FxKind : uint8_t
			{
				Cast,         // 魔法: 撃った瞬間(手元)
				Body,         // 魔法: 弾に付いて飛ぶ
				Hit,          // 魔法: 弾が消えた位置
				Area,         // 魔法: Cone / Nova / Beam の発動
				Charge,       // 魔法: 唱えている間(ownerMustCast。14)
				Target,       // 魔法: 当たった敵ごと(14 §5.1)
				EnemyHit,     // 敵: 被弾
				EnemyGuard,   // 敵: 無効(防がれた)
				EnemyDefeat,  // 敵: 撃破
				EnemyWindup,  // 敵: 攻撃の予備動作(ownerMustWindup で持ち主が予備動作の間だけ出す)
				EnemyAttack,  // 敵: 攻撃の当たり
				MeleeSwing,   // 近接攻撃の振り
				Dodge,        // 回避の残像(主人公に付いて動く。12 §3)
				Mark,         // 魔法が壁に残した痕(デカール。07 §11)
			};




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




			/** 音を鳴らす出来事の種類(14 §5.4)。詠唱の音は MagicCastComponent から分かるので、ここには無い */
			enum class MagicSoundKind : uint8_t
			{
				Cast,   // 放った
				Hit,    // 弾が消えた
			};


			/** 音を鳴らす出来事 1 件 */
			struct MagicSoundEvent
			{
				int8_t         magicIndex = -1;   // MagicTable の添字
				MagicSoundKind kind       = MagicSoundKind::Cast;
			};


			/**
			 * 鳴らしてほしい魔法の音(14 §5.4)。セッションエンティティに載せる(プレイヤーはコンポーネントの数が上限に近い)。決まりは NotificationComponent と同じ:
			 * 積むのは System(PlayerControlSystem・ProjectileSystem・CombatSystem。一列につながり、同時には動かない)、
			 * 取り出して鳴らすのはメインスレッドの InGameState だけ。System の中で SoundEngine を呼ばない。
			 */
			class MagicSoundComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::MagicSoundComponent);

			public:
				static constexpr uint32_t EVENT_COUNT = 8;

				/** 出来事。添字は 通し番号 % EVENT_COUNT */
				MagicSoundEvent events[EVENT_COUNT];

				/** 積んだ数(System だけが書く)と、取り出した数(メインスレッドだけが書く) */
				uint32_t writeCount = 0;
				uint32_t readCount  = 0;


			public:
				/** 積む(System 側)。埋まっていたら捨てる */
				void Push(const int32_t magicIndex, const MagicSoundKind kind)
				{
					if (writeCount - readCount >= EVENT_COUNT) { return; }

					events[writeCount % EVENT_COUNT] = { static_cast<int8_t>(magicIndex), kind };
					++writeCount;
				}

				/** 1 件取り出す(メインスレッド側)。無ければ false */
				bool Pop(MagicSoundEvent& out)
				{
					if (readCount == writeCount) { return false; }

					out = events[readCount % EVENT_COUNT];
					++readCount;
					return true;
				}

				/** 溜まっているものを捨てる(メインスレッド側。前のワールドの分を鳴らさない) */
				void Clear() { readCount = writeCount; }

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
				/** このコンポーネントを持つエンティティのグループ(06 §1)。一時停止・ヒットストップの対象になる */
				static constexpr aq::ecs::GroupMask EntityGroupBits = group::PROJECTILE;

				/** 魔法(MagicTable の添字) */
				int32_t magicIndex = -1;

				/** 魔法の属性(CombatSystem が rules::CanDamage で相性を見る) */
				Attribute attribute = Attribute::None;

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

				/** 爆発の半径 [m]。0 なら爆発しない(当たった 1 体だけ) */
				float blast = 0.0f;

				/** 消えて、これから爆発する。ProjectileSystem(壁・射程切れ)か CombatSystem(敵)が立て、同じフレームの CombatSystem が下ろす(14 §3.2) */
				bool blastPending = false;

				/** 爆発のきっかけ(ログ用) */
				const char* blastCause = "";

				/** body のパーティクルの粒子が初めて 1 以上になったときのログを出したか(07 §5.1) */
				bool fxAliveLogged = false;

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

				/** パーティクルの演出のとき: 種類。ログ用(07 §5.1)。箱の演出では使わない */
				FxKind kind = FxKind::Cast;

				/** ログ用の名前(魔法の ID・敵の ID。`[md] fx:` の src= に出す)。終端必須 */
				char label[24] = {};

				/** 持ち主(敵など)。無効なハンドルなら持ち主なし。ownerMustWindup か followOwner が true のときだけ見る */
				aq::ecs::EntityHandle owner;

				/** true なら、持ち主が無効になる・予備動作(EnemyState::Windup)でなくなったときに EffectSystem が破棄する(08 §2.3) */
				bool ownerMustWindup = false;

				/** true なら、持ち主が魔法を唱えなくなったとき(放った・やめた)に EffectSystem が破棄する(14 §3.1) */
				bool ownerMustCast = false;

				/** true なら、EffectSystem が毎フレーム持ち主の足元(XZ)へ動かす(12 §3) */
				bool followOwner = false;

				/** 粒子が初めて 1 以上になったときのログを出したか */
				bool aliveLogged = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 部屋のあちこちへ演出を散らす係(14 §5.1)。RequestScatter が作り、EffectSystem だけが進めて、出し終わったら消す。
			 * 見た目は持たない
			 */
			class MagicScatterComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::MagicScatterComponent);

			public:
				/** 出す演出と、残りの数 */
				MagicScatter scatter;
				int32_t      remaining = 0;

				/** 放ってからの時間 [秒] */
				float elapsed = 0.0f;

				/** 中心(唱えた人の位置)と向き、光線の長さ [m](0 なら光線ではない) */
				float originX = 0.0f;
				float originZ = 0.0f;
				float dirX    = 0.0f;
				float dirZ    = 1.0f;
				float length  = 0.0f;

				/** 乱数の状態(0 以外) */
				uint32_t random = 1;

				/** 破棄の遅延コマンドを積んだか */
				bool destroyRequested = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 魔法が壁に残した痕(07 §11)。DecalComponent + EffectComponent と同じエンティティに付ける。
			 * RequestWallMark が作り、EffectSystem だけが濃さ・数の上限・扉が開いたときの片付けを受け持つ(寿命は EffectComponent)。
			 */
			class WallMarkComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::WallMarkComponent);

			public:
				/** 作った順の番号。多すぎるとき、古いものから消す */
				uint32_t serial = 0;

				/** 付いている壁のマス(rules::GridMap の並び)。通れるようになったら(扉が開いたら)消す */
				int32_t cellX = 0;
				int32_t cellZ = 0;

				/** 出てからの時間 [秒](最初は -待ち時間。0 になるまで見せない) */
				float age = 0.0f;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 攻撃予測円(地面に敷く半透明の円。08 §2.5)。BoxStaticMeshComponent(GroundDisc)+ EffectComponent と同じエンティティに付ける。
			 * RequestTelegraph が作り、TelegraphSystem だけが経過を進めて塗りの広がり(fill)を書く。
			 */
			class TelegraphComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::TelegraphComponent);

			public:
				/** 攻撃が届く半径 [m](攻撃の円の半径 + プレイヤーの半径) */
				float radius = 0.0f;

				/** 予備動作の長さ [秒] */
				float duration = 0.0f;

				/** 経過 [秒](ゲームが動いていて、持ち主の敵が止まっていない間だけ進む) */
				float elapsed = 0.0f;

				/** 出てからの時間 [秒](持ち主が止まっていても進む)。出始めの濃さに使う(出たフレームに止まっても見えるように) */
				float age = 0.0f;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 調べた結果のうち、ほかの System に渡すもの(02 §6 #8 → #9)。プレイヤーに付ける。
			 * **InteractSystem だけが書く**(毎フレーム最初に下ろし、階段の縁で調べたフレームだけ立てる)。
			 * StairsSystem が読んで結果を Cleared にする。
			 */
			class InteractComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::InteractComponent);

			public:
				/** このフレームに階段の縁で調べたか */
				bool stairsTriggered = false;

				/**
				 * 宝箱の長押し開封の状態(10 §2.2)。以下の 4 つは書くのは InteractSystem だけ、読むのは InGameState(ゲージの表示)。
				 * 長押しを数えている宝箱
				 */
				aq::ecs::EntityHandle chestHoldTarget;

				/** 長押しの経過秒 */
				float chestHoldTime = 0.0f;

				/** true の間は数え始めない(開いた後・メニューのあと。一度離すまで) */
				bool waitRelease = false;

				/** DualSense のトリガー抵抗を今かけているか(変わったときだけ送るための前回値。10 §2.4) */
				bool triggerResistOn = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};
		}
	}
}
