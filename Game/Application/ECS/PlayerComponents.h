#pragma once
#include "Data/GrowthTable.h"
#include "Types.h"
#include <cmath>
#include <cstdint>
#include <cstring>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * プレイヤーの入力(md 版。02 §3.2)。PlayerInputSystem が GameInput から毎フレーム写す。
			 * AquaDash の同名の Component とは名前空間で分ける。
			 */
			class PlayerInputComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::PlayerInputComponent);

			public:
				/** 移動(x = 右が +、y = 奥が +)。長さは 0〜1 */
				aq::math::Vector2 move;

				/** 視点操作(x = 右が +、y = 上を向くのが +)。長さは 0〜1 のスティック量か、キーの ±1 */
				aq::math::Vector2 look;

				/** 階段を降りる(E / R2 / L2)を押し始めたフレームか */
				bool interactTriggered = false;

				/** 宝箱を開ける長押し(E / R2 / L2)を押している間 true(10 §2.1) */
				bool chestHeld = false;

				/** 前のフレームに R2 / L2 を押していたか(押し始めを知るため) */
				bool triggerHeld = false;

				/**
				 * 回避の先行入力(12 §2.1)。押すと DODGE_BUFFER_TIME を入れ、時間で減る。0 より大きい間は、出せるようになったら出す。
				 * ヒットストップの間も減り、一時停止の間と結果が出たあとは 0 にする。dodgeMove は押した瞬間の移動の入力
				 */
				float             dodgeBuffer = 0.0f;
				aq::math::Vector2 dodgeMove;

				/** 物理攻撃(Attack)を押したフレームか */
				bool attackTriggered = false;

				/** 魔法(CastMagic)を押したフレームか */
				bool castTriggered = false;

				/** スロットの直接指定(Slot1〜Slot3)。0 は指定なし、1〜3 はそのスロット(人間向けの番号) */
				int32_t slotSelect = 0;

				/** スロットの前後切り替え(SlotPrev = -1 / なし = 0 / SlotNext = +1) */
				int32_t slotStep = 0;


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
			 * プレイヤーの回避(12)。始めるのと進めるのは PlayerControlSystem。無敵は CombatSystem が、受け付けない入力は InteractSystem が見る
			 */
			class DodgeComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::DodgeComponent);

			public:
				/** 始めてからの時間 [秒]。負なら回避していない */
				float elapsed = -1.0f;

				/** 進む向き(XZ の単位ベクトル)と、後ろへ下がる回避か(向きを変えない) */
				float dirX = 0.0f;
				float dirZ = 0.0f;
				bool  back = false;

				/** 始めた位置(XZ)。ジャスト回避の判定に使う */
				float startX = 0.0f;
				float startZ = 0.0f;

				/** この回避でジャスト回避が成立したか */
				bool justDone = false;

				/** 次の回避までの待ち [秒] */
				float cooldown = 0.0f;

				/** ジャスト回避で次に MP が回復するまでの待ち [秒] */
				float mpWait = 0.0f;

				/** 終わり際に押した攻撃・魔法の残り時間 [秒]。0 より大きい間は、終わったあと待ちが明けたら出す */
				float attackBuffer = 0.0f;
				float castBuffer   = 0.0f;

				/** 始めたフレームか(PlayerAnimationSystem が読んで下ろす) */
				bool animRequested = false;


			public:
				bool IsActive() const { return elapsed >= 0.0f; }

				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 唱えている魔法(14 §3.1)。**書くのは PlayerControlSystem だけ**。
			 * 唱え始めた魔法はここで固定し、途中でスロットを変えても変わらない。MP と再使用待ちは放つときに動く
			 */
			class MagicCastComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::MagicCastComponent);

			public:
				/** 唱えている魔法(MagicTable の添字)。-1 なら唱えていない */
				int32_t magicIndex = -1;

				/** 唱え始めたときのスロット(ログ用) */
				int32_t slot = -1;

				/** 唱え始めてからの時間と、放つまでの長さ [秒] */
				float elapsed  = 0.0f;
				float duration = 0.0f;

				/** 最後に放った詠唱の魔法と、放ってからの時間 [秒](見せ方に使う。14 §5.1)。無ければ -1 */
				int32_t releasedIndex = -1;
				float   releasedTime  = 0.0f;


			public:
				bool IsCasting() const { return magicIndex >= 0; }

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
				/** このコンポーネントを持つエンティティのグループ(06 §1)。一時停止・ヒットストップの対象になる */
				static constexpr aq::ecs::GroupMask EntityGroupBits = group::PLAYER;

				/** 前回ログに出したマス(地図の x, y)。-1 はまだ出していない */
				int32_t loggedTileX = -1;
				int32_t loggedTileY = -1;

				/** 土台で再生中のアニメ(aqHash32 の名前)。0 は未再生 */
				uint32_t currentAnimHash = 0;

				/** 前のフレームにヒットストップで止まっていたか(止まった・動き出したフレームのログ用。06 §5) */
				bool wasFrozen = false;

				/** 再生を頼まれたか、全身で再生中の通常攻撃・魔法のアニメ(aqHash32 の名前)と残りの秒。レイヤーの終了はエンジンが扱う */
				uint32_t actionAnimHash = 0;
				float    actionAnimTime = 0.0f;

				/** 同じ技の連続入力でも先頭から流せるよう、新しい再生要求を記録する */
				bool actionAnimRequested = false;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * プレイヤーのステータスと戦闘の状態(02 §3.2)。
			 * 初期値はワールド作成時に rules::StatsAtLevel(1) から入れる(DungeonFlow::CreateWorld)。
			 * 無敵の残り時間と再使用待ちを減らすのと、MP の消費と自然回復は PlayerControlSystem、
			 * HP を減らし無敵を付けるのと、経験値・レベル・ステータスを書き換えるのは CombatSystem、
			 * 宝箱で持っている魔法を引いたときの MP 全回復は InteractSystem。
			 */
			class PlayerStatsComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::PlayerStatsComponent);

			public:
				/** レベルと、今のレベルで貯めた経験値(累計ではない。01 §6.2) */
				int32_t level = 1;
				int32_t exp   = 0;

				/** 現在 HP と最大 HP。現在 HP が 0 になるとゲームオーバー(01 §6.1) */
				int32_t hp    = 1;
				int32_t maxHp = 1;

				/** 現在 MP と最大 MP(01 §6.1) */
				int32_t mp    = 0;
				int32_t maxMp = 0;

				/** MP の自然回復(mpRegenPerSec。01 §2.2)の、まだ 1 に満たない端数 */
				float mpRegenCarry = 0.0f;

				/** 攻撃力・魔力・防御力(01 §6.1) */
				float attack  = 0.0f;
				float magic   = 0.0f;
				float defense = 0.0f;

				/** 移動速度 [m/秒](01 §6.1) */
				float moveSpeed = 5.0f;

				/** 被弾後の無敵の残り時間 [秒]。0 より大きい間は敵の攻撃が当たらない(01 §2.4) */
				float invincibleTimer = 0.0f;

				/** 物理攻撃の再使用待ちの残り時間 [秒](01 §2.1) */
				float meleeCooldown = 0.0f;


			public:
				/**
				 * ステータス 6 種(rules::StatsAtLevel の結果)を書く。最大 HP / MP は四捨五入した整数(最大 HP は 1 以上)。
				 * 現在 HP / MP は変えない(レベルアップで増えた分を足すのは呼ぶ側。01 §6.2)
				 */
				void SetStats(const PlayerStats6& stats)
				{
					maxHp     = static_cast<int32_t>(std::lround(stats.maxHp));
					maxHp     = (maxHp < 1) ? 1 : maxHp;
					maxMp     = static_cast<int32_t>(std::lround(stats.maxMp));
					maxMp     = (maxMp < 0) ? 0 : maxMp;
					attack    = stats.attack;
					magic     = stats.magic;
					defense   = stats.defense;
					moveSpeed = stats.moveSpeed;
				}

				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/** 通知のリングに溜められる数(読む側は毎フレーム取り出すので、1 フレームに積む数より多ければ足りる) */
			static constexpr uint32_t NOTIFICATION_RING_COUNT = 8;

			/** 通知 1 件の文字列のバイト数(終端を含む。UTF-8 で全角 40 文字程度まで) */
			static constexpr uint32_t NOTIFICATION_TEXT_SIZE = 128;


			/** 通知の種類(11 §18.4)。文字のほかに HUD が反応を出すもの */
			enum class NotificationKind : uint8_t
			{
				None,            // 文字だけ
				CastFailed,      // 魔法を撃てなかった(MP 不足・魔法なし)。選択中のスロットが揺れる
				MagicAcquired,   // 新しい魔法を手に入れた。通知欄ではなく獲得の演出で出す(magicIndex と slot を使う)
				MpRestored,      // 持っていた魔法で MP が全回復した。MP ゲージが光る
				JustDodge,       // ジャスト回避。通知欄には出さず、画面の縁と MP ゲージが光る(12 §2.3)
			};


			/** 通知 1 件 */
			struct Notification
			{
				/** 通知の文字列(UTF-8。終端あり) */
				char text[NOTIFICATION_TEXT_SIZE] = {};

				NotificationKind kind = NotificationKind::None;

				/** MagicAcquired の魔法(MagicTable の添字)と、入ったスロット(0〜2。空きが無ければ -1) */
				int8_t magicIndex = -1;
				int8_t slot       = -1;
			};


			/**
			 * 表示待ちの通知(02 §3.2・§7)。プレイヤーのエンティティに付ける。
			 * System(P3 は CombatSystem のレベルアップ)が Push で積み、メインスレッドの InGameState が
			 * Front / Pop で取り出して HUD の通知欄へ出す。
			 * 書く側の位置(writeCount)は System だけが、読む側の位置(readCount)はメインスレッドだけが書く。
			 * 読むのはそのフレームの System がすべて終わったあと(02 §0)なので、atomic にはしない。
			 * P3 は文字列 ID にせず、最終の文言をそのまま持つ。
			 */
			class NotificationComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::NotificationComponent);

			public:
				/** 通知。添字は 通し番号 % NOTIFICATION_RING_COUNT */
				Notification notifications[NOTIFICATION_RING_COUNT];

				/** 積んだ数の通し番号(System だけが書く) */
				uint32_t writeCount = 0;

				/** 取り出した数の通し番号(メインスレッドだけが書く) */
				uint32_t readCount = 0;


			public:
				/**
				 * 通知を積む(System 側)。リングが埋まっていたら積まずに false(読む側の位置は書かない)。
				 * 長すぎる文字列は、UTF-8 の文字の途中で切らないように詰める。
				 */
				bool Push(const char* text, const NotificationKind kind = NotificationKind::None, const int32_t magicIndex = -1, const int32_t magicSlot = -1)
				{
					if (text == nullptr) { return false; }
					if (writeCount - readCount >= NOTIFICATION_RING_COUNT) { return false; }

					uint32_t length = static_cast<uint32_t>(std::strlen(text));
					if (length >= NOTIFICATION_TEXT_SIZE) {
						length = NOTIFICATION_TEXT_SIZE - 1;
						// 続きのバイト(10xxxxxx)で切らない。
						while (length > 0 && (static_cast<uint8_t>(text[length]) & 0xC0) == 0x80) { --length; }
					}

					Notification& slot = notifications[writeCount % NOTIFICATION_RING_COUNT];
					std::memcpy(slot.text, text, length);
					slot.text[length] = '\0';
					slot.kind         = kind;
					slot.magicIndex   = static_cast<int8_t>(magicIndex);
					slot.slot         = static_cast<int8_t>(magicSlot);
					++writeCount;
					return true;
				}

				/** 取り出していない通知があるか(メインスレッド側) */
				bool HasPending() const { return readCount != writeCount; }

				/** 一番古い未読の通知(メインスレッド側)。無ければ nullptr */
				const Notification* Front() const
				{
					return HasPending() ? &notifications[readCount % NOTIFICATION_RING_COUNT] : nullptr;
				}

				/** 一番古い未読の通知を取り出し済みにする(メインスレッド側) */
				void Pop()
				{
					if (HasPending()) { ++readCount; }
				}

				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};
		}
	}
}
