#pragma once
#include "Flow/ArtLoader.h"
#include "Flow/DungeonFlow.h"
#include "Flow/QuitConfirm.h"
#include "Flow/TitleIntro.h"
#include "Data/AttributeTable.h"
#include "Data/DungeonData.h"
#include "Data/EnemyTable.h"
#include "Data/GrowthTable.h"
#include "Data/MagicTable.h"
#include "UI/Input/UIRepeat.h"
#include "UI/MagicDungeonScreens.h"
#include <memory>
#include <string>
#include <vector>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			class DungeonSessionComponent;
		}


		/**
		 * タイトル。入るときに前のワールドを壊す(02 §8.3)。決定入力でローディングへ遷移する。
		 * Menu でゲーム終了の確認を出す(11 §6)。確認を扱ったフレームは決定入力でゲームを始めない。
		 */
		class TitleState : public IDungeonState
		{
		private:
			/** ゲーム終了の確認(タイトルには止めるものが無いので、ゲームは止めない) */
			QuitConfirm quitConfirm_;

			/** 背景の 3D の場面(11 §16.4)の読み込み */
			std::shared_ptr<DungeonData> dungeon_;
			ArtLoader                    artLoader_;
			std::string                  mapError_;       // マップが読めなかった理由(空なら読めた)
			bool                         mapLoaded_ = false;

			/** 進行(読み込みが終わって画面を見せてよい / 3D を作れた / 開始の演出中) */
			bool ready_    = false;
			bool has3D_    = false;
			bool  worldCreated_ = false;   // 3D の場面を作った(魔女のモデルが描けるようになるのを待っている)
			float modelWait_    = 0.0f;    // 待っている秒数
			bool starting_ = false;

			/** ready になってからの秒数(カメラの動きの時刻。11 §16.5) */
			float cameraTime_ = 0.0f;

			/** 決定してからインゲームへ移るまでの演出(13)。3D の場面があるときだけ使う */
			TitleIntro intro_;

			/** 魔女の足元と前向き(XZ の単位ベクトル。カメラの基準) */
			aq::math::Vector3 witchFoot_    = aq::math::Vector3(0.0f, 0.0f, 0.0f);
			aq::math::Vector3 witchForward_ = aq::math::Vector3(0.0f, 0.0f, 1.0f);


		public:
			const char* GetName() const override { return "Title"; }

			void OnEnter (DungeonFlow& flow)                 override;
			void OnUpdate(DungeonFlow& flow, const float dt) override;


		private:
			/** t 秒目のカメラの置き方(11 §16.5。寄りながら左右にゆっくり振る) */
			static TitleCamera CalcIdleCamera(const float t);

			/** メインカメラへ位置と注視点を書く */
			void WriteCamera(const TitleCamera& placement);

			/** 開始の演出を進める(13)。終わったらローディングへ */
			void UpdateIntro(DungeonFlow& flow, TitleScreen* title, const float dt);
		};




		/**
		 * ローディング。入るときに前のワールドを壊す(02 §8.3)。ロード画面を数フレーム見せてから
		 * ダンジョン・敵表・成長表・魔法表の JSON を読み、ワールドを作って InGame へ遷移する。読めなければタイトルへ戻す。
		 */
		class LoadingState : public IDungeonState
		{
		private:
			/** 待ったフレーム数 */
			int32_t frameCount_ = 0;

			/** JSON を読み終え、魔法のエフェクトの .particle と絵のアセットの読み込みを待っている間の持ち物(07 D-9。09 §11.2) */
			bool                                            waitingFx_ = false;
			std::shared_ptr<DungeonData>                    dungeon_;
			std::shared_ptr<EnemyTable>                     enemyTable_;
			std::shared_ptr<GrowthTable>                    growth_;
			std::shared_ptr<MagicTable>                     magicTable_;
			std::shared_ptr<AttributeTable>                 attributeTable_;
			std::vector<aq::res::RefParticleSystemResource> fxResources_;
			std::vector<std::string>                        fxFiles_;

			/** エフェクトが使う画像と板、音。.particle を読み終えてから始める。初めて出すときに遅れたり、画像の代わりの丸が出たりしないように先に読む */
			bool                                                 extraStarted_ = false;
			std::vector<std::shared_ptr<aq::res::ResourceBase>> extraResources_;

			/** 床・壁・天井の絵のアセット(OBJ・PNG)の読み込み。fx と一緒に始め、全部読み終わるまで待つ(09 §11.2。11 §16.4.2) */
			ArtLoader artLoader_;


		public:
			const char* GetName() const override { return "Loading"; }

			void OnEnter (DungeonFlow& flow)                 override;
			void OnUpdate(DungeonFlow& flow, const float dt) override;


		private:
			/** 読み終えた .particle が使う画像と板(パスは Assets/ から始まるものだけ)と、魔法の痕の画像、音の読み込みを始める */
			void StartExtraResources();
		};




		/**
		 * インゲーム。毎フレーム PlayerStatsComponent・MagicInventoryComponent・FloatingTextComponent と魔法表を読んで
		 * HUD に渡す(02 §7)。画面下の案内は ecs::FindInteractTarget(InteractSystem と同じ条件)で決める。
		 * NotificationComponent から通知を取り出し、通知欄に出す(最大 3 行、4 秒で消える。04 §2)。
		 * DungeonResultComponent を読み、結果が出ていればクリア / ゲームオーバーへ遷移する。
		 */
		class InGameState : public IDungeonState
		{
		private:
			/** 通知欄に出している通知(古い順)。id は通し番号 */
			HudNotice notices_[HUD_NOTIFICATION_COUNT];
			uint8_t   noticeCount_  = 0;
			uint32_t  noticeSerial_ = 0;

			/** 魔法を撃てなかった通知を受け取った(次に HUD を更新するときにスロットを揺らす) */
			bool castDenied_ = false;

			/** 持っていた魔法で MP が全回復した通知を受け取った(次に HUD を更新するときに MP ゲージを光らせる) */
			bool mpRestored_ = false;

			/** ジャスト回避が成立した。画面の縁を光らせ、音を鳴らす */
			bool justDodged_ = false;

			/** 新しい魔法を手に入れた(MagicTable の添字。-1 は無し)と、入ったスロット。次に HUD を更新するときに演出を始める */
			int32_t acquiredMagic_ = -1;
			int32_t acquiredSlot_  = -1;

			/** 魔法メニュー(04 §3)。開いている間は一時停止(SetGameplayPaused)。カーソルと欄は InGameState が持つ */
			bool  menuOpen_        = false;
			bool  menuClosing_     = false;   // 閉じる動きの途中(終わったら Pop してゲームを動かす。それまで menuOpen_ も true)
			uint8_t   menuFocus_       = MAGIC_MENU_FOCUS_SLOTS;
			uint8_t   menuSlotCursor_  = 0;
			uint8_t   menuOwnedCursor_ = 0;
			aq::ui::UIRepeat menuRepeatX_;  // 魔法メニューのカーソル移動の長押し(左右。11 §12.3)
			aq::ui::UIRepeat menuRepeatY_;  // 同(上下)

			/** ゲーム終了の確認(11 §6)。開いている間は一時停止(SetGameplayPaused)。開閉とカーソルは QuitConfirm が持つ */
			QuitConfirm quitConfirm_;

			/** ゲームに入ってから、主人公のモデルが描けるようになるのを待っている秒数 */
			float modelWait_ = 0.0f;

			/** 魔法の見せ方(14 §5.1)。部屋の明るさ・画角・魔法の光を動かしている間 true */
			bool              castViewActive_ = false;

			/** その間の 1 フレームの長さの最大 [秒](自動確認用のログに出す) */
			float             castViewMaxDt_  = 0.0f;

			/** 画面の縁に出す絵の濃さ(0〜1。HudVeil の並び。HUD へ渡す) */
			float             veils_[HUD_VEIL_COUNT] = {};

			/** 飛んでいる爆発する弾の、最後に見た位置と属性(MagicTable の添字。-1 なら無し)。消えたら、そこを光らせる */
			aq::math::Vector3 boltPosition_;
			int32_t           boltMagic_ = -1;

			/** 爆発の光を出してからの時間 [秒](負なら出していない)と、その魔法 */
			float             blastTime_  = -1.0f;
			int32_t           blastMagic_ = -1;

			/** 詠唱の音(14 §5.4)。唱えている魔法(MagicTable の添字。-1 なら無し)と、鳴らしている音 */
			int32_t                chargeMagic_ = -1;
			aq::sound::SoundHandle chargeSound_;

			/** メニューか終了の確認のために、効果音を止めているか */
			bool soundPaused_ = false;

			/** かかった時間 [秒]。魔法メニューかゲーム終了の確認を開いている間は数えない(クリア画面に出す) */
			float elapsed_ = 0.0f;


		public:
			const char* GetName() const override { return "InGame"; }

			void OnEnter (DungeonFlow& flow)                 override;
			void OnUpdate(DungeonFlow& flow, const float dt) override;
			void OnExit  (DungeonFlow& flow)                 override;


		private:
			/**
			 * 唱えている間と放った後の見せ方(14 §5.1): 極大魔法で部屋を暗くし、手元と爆発を光らせ、放つと画角を広げる。
			 * 見せるものが無くなったフレームに、すべて元へ戻す。止まっている間は呼ばない(そのまま保つ)
			 */
			void UpdateCastView(const ecs::DungeonSessionComponent& session, const float dt);

			/** 魔法の音(14 §5.4): 放った・当たった音を鳴らし、詠唱の音を始める・消す。結果が出ていたら詠唱の音は消す */
			void UpdateMagicSound(const ecs::DungeonSessionComponent& session, const bool resultDecided);

			/** 詠唱の音を消す(鳴らしていなければ何もしない)。reason はログ用 */
			void StopChargeSound(const MagicTable* magicTable, const char* reason, const float fadeSeconds);

			/** 部屋の明るさ・画角・魔法の光を元へ戻す */
			void ResetCastView();

			/** 通知の時間を dt 進めて(メニューを開いている間は 0)消えたものを除き、NotificationComponent の未読を取り出して足す */
			void UpdateNotifications(const ecs::DungeonSessionComponent& session, const float dt);

			/**
			 * ゲーム終了の確認を処理する(11 §6.3)。UpdateMagicMenu の前に呼ぶ。魔法メニューを開いているときは何もせず false、
			 * 結果が出た後(resultDecided)は開かない。
			 * @return このフレームに確認を扱ったか。true のフレームは UpdateMagicMenu を呼ばない
			 */
			bool UpdateQuitConfirm(DungeonFlow& flow, const bool resultDecided);

			/**
			 * 魔法メニューの開閉・カーソル・決定・外すを処理して画面を更新する(メインスレッド。02 §7)。
			 * `MagicMenu` で開く。中では `MagicMenu` と `Menu` のどちらも「戻る / 閉じる」に効く(11 §5)。
			 * 開閉と戻るの処理はここの 1 か所だけ(1 回の押下で 1 段だけ進む)。スロットの書き換えは rules:: を呼ぶだけ。
			 * 結果が出た後(resultDecided)は開かない(結果画面の Replace と重なり、HUD がスタックに残るため)。
			 * 閉じるときは画面の閉じる動きを待ち、終わったフレームに Pop してゲームを動かす
			 */
			void UpdateMagicMenu(DungeonFlow& flow, const ecs::DungeonSessionComponent& session, const bool resultDecided, const float dt);
		};




		/**
		 * クリアとゲームオーバーが共有する「もう一度 / タイトルへ」の選択。
		 * カーソルの上下と決定の処理を持ち、画面と状態名だけを派生側が決める。
		 */
		class ResultMenuState : public IDungeonState
		{
		private:
			/** 選択中の項目(MENU_RETRY / MENU_TITLE) */
			uint8_t   cursor_     = 0;
			aq::ui::UIRepeat repeatY_;   // カーソル移動の長押し(上下)


		public:
			void OnEnter (DungeonFlow& flow)                 override;
			void OnUpdate(DungeonFlow& flow, const float dt) override;
		};




		/**
		 * クリア。「もう一度」でローディングへ、「タイトルへ」でタイトルへ遷移する。
		 */
		class ClearState : public ResultMenuState
		{
		private:
			ClearStats stats_;
			bool       statsShown_ = false;   // 結果欄を画面へ渡したか(画面の Replace が反映されてから 1 回だけ)


		public:
			explicit ClearState(const ClearStats& stats) : stats_(stats) {}

			const char* GetName() const override { return "Clear"; }

			void OnUpdate(DungeonFlow& flow, const float dt) override;
		};




		/**
		 * ゲームオーバー。「もう一度」でローディングへ、「タイトルへ」でタイトルへ遷移する。
		 */
		class GameOverState : public ResultMenuState
		{
		public:
			const char* GetName() const override { return "GameOver"; }
		};
	}
}
