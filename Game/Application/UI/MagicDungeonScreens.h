#pragma once
#include "UI/Screen/UIScreen.h"
#include "ButtonPrompt.h"
#include "UiMotion.h"
#include <string>


namespace app
{
	namespace md
	{
		/**
		 * 画面の登録名。他のゲームの画面(Title / Loading / AquaDash*)と衝突しないよう MD を付ける。
		 * 対応するレイアウトは Assets/MagicDungeon/UI/ 以下(04 §1)。
		 */
		static constexpr const char* SCREEN_TITLE    = "MDTitle";
		static constexpr const char* SCREEN_LOADING  = "MDLoading";
		static constexpr const char* SCREEN_HUD      = "MDHud";
		static constexpr const char* SCREEN_CLEAR    = "MDClear";
		static constexpr const char* SCREEN_GAMEOVER = "MDGameOver";
		static constexpr const char* SCREEN_MAGIC_MENU = "MDMagicMenu";
		static constexpr const char* SCREEN_QUIT_CONFIRM = "MDQuitConfirm";

		/** 結果画面のメニュー項目(表示順と一致させる) */
		static constexpr int32_t MENU_RETRY        = 0;   // もう一度(ローディングへ)
		static constexpr int32_t MENU_TITLE        = 1;   // タイトルへ
		static constexpr int32_t RESULT_MENU_COUNT = 2;


		/**
		 * タイトル画面(11 §16.3)。ロゴ・「PRESS START」・上下の帯・最前面の暗転(Fade)。
		 * 動きは自分の時間で進める。値を受けるだけで、入力は TitleState が読む。
		 * 要素の名前: Dim / BandTop / BandBottom / Logo / Press / Fade(操作ガイドは PromptedScreen)
		 */
		class TitleScreen : public PromptedScreen
		{
		private:
			aq::ui::UIObject* dim_   = nullptr;
			aq::ui::UIObject* logo_  = nullptr;
			aq::ui::UIObject* logoShade_ = nullptr;   // ロゴの後ろの暗がり(明るい石壁の前で端の字が沈まないように)
			aq::ui::UIObject* press_ = nullptr;
			aq::ui::UIObject* pressBg_ = nullptr;   // 「PRESS START」の後ろの帯(これが明滅する)
			aq::ui::UIObject* fade_  = nullptr;
			float logoBaseY_     = 0.0f;    // JSON に書いたロゴの y
			bool  ready_         = false;
			bool  starting_      = false;
			bool  startFinished_ = false;
			float promptAlpha_   = 0.0f;    // 操作ガイドの不透明度(フォントが読めてから出す)
			float introTime_     = 0.0f;    // 画面が出てからの秒数(ロゴ)
			float readyTime_     = 0.0f;    // SetReady からの秒数(後ろの場面)
			float dimTarget_     = 0.0f;    // 明けた後の Dim の濃さ
			float startTime_     = 0.0f;    // BeginStart からの秒数
			float introTextTime_ = -1.0f;   // BeginIntro からの秒数。負なら始まっていない
			float white_         = 0.0f;    // 画面を覆う白の濃さ

		public:
			void OnEnter() override;
			void OnUpdate(float dt) override;

			/**
			 * 後ろの場面の準備ができた。それまでは黒い地にロゴだけを出し、ここから場面を明ける。
			 * has3D で明けた後の Dim の濃さを決める(3D があれば 0、無ければ 0.55)。2 回目以降は何もしない
			 */
			void SetReady(bool has3D);

			/** 開始の演出(PRESS START を強め、暗転する)を始める。2 回目以降は何もしない */
			void BeginStart();

			/** 3D の開始の演出(13)のために、ロゴと文字を消す。2 回目以降は何もしない。BeginStart とは一緒に使わない */
			void BeginIntro();

			/** 画面を覆う白の濃さ(0〜1) */
			void SetWhite(const float white) { white_ = white; }

			/** 開始の演出が終わった(暗転しきった)ら true */
			bool IsStartFinished() const { return startFinished_; }
		};




		/**
		 * ローディングと HUD の入りで、画面を覆う地の明るさ(0 が黒、1 が白。13 §3)。
		 * 白く飛んだまま本編へつなぐため、画面を替える(Replace)前に TitleState が 1 にする。LoadingScreen は長引いたら黒へ変え、
		 * HudScreen がそのときの明るさを引き継いで明ける。明けたら 0 に戻る
		 */
		void SetScreenCover(const float brightness);




		/**
		 * ローディング画面(11 §13)。右下に「Now Loading」と、点の数が増えていく「...」、その左に回るリング。
		 * 左下に遊び方のヒントを 1 行出す(入るたびに次のヒントへ替える)
		 */
		class LoadingScreen : public aq::ui::UIScreen
		{
		private:
			static constexpr int32_t PART_COUNT = 7;
			aq::ui::UIObject* parts_[PART_COUNT] = {};   // 黒い地以外の要素(少し待ってから、まとめて出す)
			aq::ui::UIObject* dim_     = nullptr;
			aq::ui::UIObject* spinner_ = nullptr;
			aq::ui::UIObject* text_    = nullptr;
			float             time_    = 0.0f;   // 入ってからの秒数

		public:
			void OnEnter() override;
			void OnUpdate(float dt) override;
		};




		/** HUD の頭上の文字のプールの大きさ(同時に出せる数。レイアウト JSON の Float0〜Float15) */
		static constexpr int32_t HUD_FLOATING_TEXT_COUNT = 16;


		/**
		 * HUD に渡す頭上の文字 1 つ。位置は画面の割合(左上 (0, 0)・右下 (1, 1))で、画面クラスがキャンバスの座標へ直す。
		 * 文字はダメージの数値(「12」。白)か「無効」(灰)(04 §2)
		 */
		struct HudFloatingText
		{
			float             u     = 0.0f;
			float             v     = 0.0f;
			std::string       text;
			aq::math::Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };   // 文字の色(a は使わず、alpha で薄くする)
			float             alpha = 1.0f;                          // 0〜1(消える前に薄くする)
			float             age   = 0.0f;                          // 出てからの秒数(出るときの弾みに使う)
		};




		/** HUD の通知欄の行数(04 §2。新しいものが下。レイアウト JSON の Notice0〜Notice2 で、Notice2 が一番下) */
		static constexpr int32_t HUD_NOTIFICATION_COUNT = 3;


		/** HUD の通知欄に渡す 1 行 */
		struct HudNotice
		{
			std::string text;
			uint32_t    id        = 0;      // 通し番号(行が押し上がっても、同じ通知だと分かるように。0 は無し)
			float       age       = 0.0f;   // 出てからの秒数
			float       remaining = 0.0f;   // 消えるまでの秒数
		};


		/**
		 * HUD に渡すプレイヤーの状態(InGameState が PlayerStatsComponent と成長表から作る)
		 */
		struct HudStatus
		{
			int32_t level   = 1;
			int32_t hp      = 0;
			int32_t maxHp   = 1;
			int32_t mp      = 0;
			int32_t maxMp   = 0;
			float   mpCarry = 0.0f;   // MP の自然回復の 1 に満たない端数(0〜1)。ゲージを 1 ずつでなく連続に伸ばすため(11 §4.2)
			int32_t exp     = 0;   // 今のレベルで貯めた量
			int32_t nextExp = 0;   // 今のレベルの必要量。0 以下は最大レベル(「MAX」と出す)
		};




		/** HUD のスロット欄の数(04 §2。レイアウト JSON の Slot*0〜Slot*2) */
		static constexpr int32_t HUD_SLOT_COUNT = 3;


		/**
		 * HUD に渡すスロット 1 つ(InGameState が MagicInventoryComponent と魔法表から作る)
		 */
		struct HudSlot
		{
			bool              hasMagic = false;                         // false は空のスロット(「+」)
			std::string       name;                                     // 魔法名
			int32_t           iconIndex = -1;                           // アイコンのアトラスの番号(GetMagicCell。-1 は絵なし)
			aq::math::Vector4 color    = { 0.6f, 0.6f, 0.6f, 1.0f };   // 属性色(枠の色)
			float             cooldown = 0.0f;                          // 再使用待ちの残り [秒]。0 より大きい間は暗くして秒数を出す
			float             cooldownRate = 0.0f;                      // 再使用待ちの残りの割合(0〜1。丸の縁の弧の長さ)
			bool              lackMp   = false;                         // MP が足りない(アイコンを灰色に、枠を赤くする)
		};


		/** 極大魔法で画面の縁に出す絵(14 §5.1) */
		enum class HudVeil : uint8_t
		{
			Frost,   // 霜
			Dark,    // 包む闇
			Fire,    // 下と横から舐める炎
			Volt,    // 縁を走る稲光
		};
		static constexpr int32_t HUD_VEIL_COUNT = 4;


		/**
		 * HUD に渡す、新しく手に入れた魔法(11 §18.4)
		 */
		struct HudAcquire
		{
			std::string       name;                                    // 魔法名
			int32_t           iconIndex = -1;                          // アイコンのアトラスの番号
			int32_t           slot      = -1;                          // 入ったスロット(0〜2)。空きが無ければ -1

			/** 極大魔法(3 段階目)か。2 行目の文を変える */
			bool        grand = false;
		};


		/** アイコンに合う明るい色(絵の光の色を白へ寄せたもの。名前や広がる輪に使う)。範囲の外は白 */
		aq::math::Vector4 MagicIconColor(const int32_t iconIndex);




		/**
		 * インゲームの画面(04 §2。見た目は 11 §4)。Lv・HP / MP / 経験値の波ゲージ(数字もラベルも出さない)・左下の魔法ホイール(11 §15)・
		 * 通知欄・敵の頭上の文字・宝箱と階段の頭上の操作ガイド。
		 * 値は InGameState から SetHud / SetSlots / SetActionPrompt / SetNotifications / SetFloatingTexts で受け取り、
		 * Tick で波ゲージの時間と遅れて減る分を進める(画面クラスは ECS を読まない。02 §7)。
		 * 細かい動き(11 §18.3)は、受け取った値を前のフレームと比べて始め、Tick の dt で進める(止めている間は止まる)。
		 * 要素の名前(レイアウト JSON): LevelText(レベルの数字)・LevelLine(縦線)、{Hp,Mp,Exp}BarTrack(地)・{Hp,Mp,Exp}BarFill(波ゲージ)、
		 * 魔法ホイールの WheelRing(スロットを結ぶ輪)・SlotGlow(選択中の後ろの光)・SlotBurst(反応で広がる輪)・WheelMarker(選択中を指す山形)、
		 * スロット i(0〜2)ごとに SlotFrame{i}(選んでいない丸。属性色を掛ける)・SlotFrameSel{i}(選択中の丸)・SlotIcon{i}・SlotEmpty{i}・
		 * SlotKey{i}(キーボードの番号)・SlotDim{i}(再使用待ちの暗幕)・SlotCool{i}(残り秒数)・SlotArc{i}(残りの弧)、ActGlyph / ActKeycap / ActKeyText / ActLabel(宝箱・階段の頭上の操作ガイド。11 §14)、
		 * AcquireBand / AcquireRing / AcquireName / AcquireSub / AcquireTrail0〜9 / AcquireIcon(魔法の獲得の演出。11 §18.4)、
		 * Notice0〜Notice2、Float0〜Float15、ChestGaugeBack・ChestGauge(宝箱の長押しの円形ゲージ。下地と進み。10 §2.3)
		 */
		class HudScreen : public aq::ui::UIScreen
		{
		private:
			/**
			 * ゲージ 1 本の状態(11 §4.2)。減るときは fill がすぐ target へ下がり、増えるときは fill が target へなめらかに近づく。
			 * trail は常に fill 以上(経験値は trail を使わない)
			 */
			struct TrailGauge
			{
				float target = 0.0f;   // 本当の割合(0〜1。SetHud が書く)
				float fill   = 0.0f;   // 表示している割合(0〜1)
				float trail  = 0.0f;   // 遅れて減る分の右端(0〜1)
				float wait  = 0.0f;   // trail を動かし始めるまでの残り [秒]
			};


			/** 左上の表示の段(入りで 1 段ずつずらして滑り込む) */
			static constexpr int32_t STATUS_ROW_LEVEL = 0;
			static constexpr int32_t STATUS_ROW_HP    = 1;
			static constexpr int32_t STATUS_ROW_MP    = 2;
			static constexpr int32_t STATUS_ROW_EXP   = 3;
			static constexpr int32_t STATUS_ROW_COUNT = 4;

			/** 1 段の要素の数(レベルは数字と縦線、ゲージは地と中身) */
			static constexpr int32_t STATUS_PART_COUNT = 2;


			/** 動かす要素と、JSON に書いた元の位置 */
			struct MovingPart
			{
				aq::ui::UIObject* object = nullptr;
				aq::math::Vector2 base   = { 0.0f, 0.0f };
			};


		// ── メンバ変数 ──
		private:
			/** Lv と 3 本の波ゲージ(名前解決は OnEnter で一度だけ行いキャッシュ) */
			aq::ui::UIObject* levelText_  = nullptr;
			aq::ui::UIObject* hpBarFill_  = nullptr;
			aq::ui::UIObject* mpBarFill_  = nullptr;
			aq::ui::UIObject* expBarFill_ = nullptr;

			/** 前回表示したレベル(変わったときだけ文字を作り直す)。-1 は未表示 */
			int32_t shownLevel_ = -1;

			/** ゲージの割合(SetHud が覚え、Tick が波ゲージへ書く)。経験値は遅れて減る分を持たない */
			TrailGauge hpGauge_;
			TrailGauge mpGauge_;
			TrailGauge expGauge_;
			bool       hasStatus_ = false;   // 一度でも SetHud を受け取ったか(最初は trail = fill にする)

			/** 左上の表示(レベル・ゲージ 3 本)の要素 */
			MovingPart statusParts_[STATUS_ROW_COUNT][STATUS_PART_COUNT];

			/** ゲージの筋の元の色(JSON の glowColor。反応で明るくして戻す) */
			aq::math::Vector4 hpGlow_ = { 1.0f, 1.0f, 1.0f, 1.0f };

			/** 入りの暗転(Dim)。最初の 1 フレームは灯りやカメラがそろっておらず、しばらく止まるので、黒で隠して明ける */
			aq::ui::UIObject* dim_ = nullptr;

			/** 場面(主人公のモデル)が描ける状態か。なるまで暗転を保ち、入りの動きを始めない */
			bool worldReady_ = false;

			/** 反応の時間(11 §18.3)。どれも Tick で進める */
			UiTimer enterTimer_;                     // HUD が出た
			UiTimer hpHitTimer_;                     // HP が減った
			UiTimer levelTimer_;                     // レベルが上がった
			UiTimer selectTimer_;                    // スロットを切り替えた
			UiTimer castTimer_;                      // 魔法を撃った
			UiTimer denyTimer_;                      // 撃てなかった
			UiTimer readyTimers_[HUD_SLOT_COUNT];    // 再使用待ちが終わった
			UiTimer burstTimer_;                     // 輪が広がる
			UiTimer promptTimer_;                    // 頭上の操作ガイドが出た

			int32_t castSlot_ = 0;                   // 撃ったスロット

			/** 広がる輪(SlotBurst)。1 つを使い回し、後から始まった方を優先する */
			aq::ui::UIObject* slotBurst_    = nullptr;
			int32_t           burstSlot_    = 0;
			float             burstScale_   = 1.0f;     // 消えるときの大きさ(丸の直径に対する倍率)
			float             burstSeconds_ = 0.0f;
			float             burstAlpha_   = 1.0f;

			/** 前のフレームのスロットの魔法(アイコンの番号)と再使用待ち。撃った・待ちが終わったに気づくために比べる */
			int32_t prevSlotIcons_[HUD_SLOT_COUNT]     = { -1, -1, -1 };
			float   prevSlotCooldowns_[HUD_SLOT_COUNT] = {};

			/** Tick で受け取った dt(通知の行を滑らせるのに使う) */
			float tickDt_ = 0.0f;

			bool promptShown_ = false;   // 頭上の操作ガイドを出している

			/** 上の画面に隠れているかと、HUD 全体の不透明度(0〜1) */
			bool  covered_      = false;
			float coverVisible_ = 1.0f;

			/** LayoutWheel が最後に置いたスロットの位置と大きさ(獲得のアイコンが飛ぶ先) */
			aq::math::Vector2 slotPositions_[HUD_SLOT_COUNT] = {};
			float             slotSizes_[HUD_SLOT_COUNT]     = {};

			/** 最後に受け取ったスロット(止まる前に並べ直すのに使う) */
			HudSlot lastSlots_[HUD_SLOT_COUNT];

			/** 魔法の獲得の演出(11 §18.4) */
			static constexpr int32_t ACQUIRE_TRAIL_COUNT = 10;
			aq::ui::UIObject* acquireShade_ = nullptr;
			aq::ui::UIObject* acquireBand_ = nullptr;
			aq::ui::UIObject* acquireRing_ = nullptr;
			aq::ui::UIObject* acquireName_ = nullptr;
			aq::ui::UIObject* acquireSub_  = nullptr;
			aq::ui::UIObject* acquireIcon_ = nullptr;
			aq::ui::UIObject* acquireTrails_[ACQUIRE_TRAIL_COUNT] = {};   // 飛ぶアイコンの残像
			HudAcquire        acquire_;
			UiTimer           acquireTimer_;          // 演出の時間(終わったら Stop)
			UiTimer           arriveTimer_;           // スロットに着いてからの弾み
			int32_t           arriveSlot_   = 0;
			bool              acquireFresh_ = false;  // 始めたフレーム(最初の魔法で選択が自動で動くのを、切り替えに数えない)

			/** MP ゲージの光(持っていた魔法で全回復したとき)と、筋の元の色 */
			UiTimer           mpFlashTimer_;

			/** ジャスト回避の、画面の縁の光 */
			aq::ui::UIObject* justEdge_ = nullptr;

			/** 極大魔法で画面の縁に出す霜・闇・炎・稲光(HudVeil の並び。14 §5.1) */
			aq::ui::UIObject* veils_[HUD_VEIL_COUNT] = {};
			UiTimer           justTimer_;
			aq::math::Vector4 mpGlow_ = { 1.0f, 1.0f, 1.0f, 1.0f };

			/** 波ゲージの時間 [秒](Tick で進める。3 本に同じ値を書く) */
			float gaugeTime_ = 0.0f;

			/** スロット欄の要素(上から順にレイアウト JSON の SlotFrame / SlotFrameSel / SlotIcon / SlotEmpty / SlotKey / SlotDim / SlotCool) */
			aq::ui::UIObject* slotFrames_[HUD_SLOT_COUNT]    = {};
			aq::ui::UIObject* slotFrameSels_[HUD_SLOT_COUNT] = {};
			aq::ui::UIObject* slotIcons_[HUD_SLOT_COUNT]     = {};
			aq::ui::UIObject* slotEmpties_[HUD_SLOT_COUNT]   = {};
			aq::ui::UIObject* slotKeys_[HUD_SLOT_COUNT]      = {};
			aq::ui::UIObject* slotDims_[HUD_SLOT_COUNT]      = {};
			aq::ui::UIObject* slotCooldowns_[HUD_SLOT_COUNT] = {};
			aq::ui::UIObject* slotArcs_[HUD_SLOT_COUNT]      = {};   // 再使用待ちの残りの弧(丸の縁)

			/** 魔法ホイールの飾り(11 §15) */
			aq::ui::UIObject* wheelRing_   = nullptr;
			aq::ui::UIObject* slotGlow_    = nullptr;
			aq::ui::UIObject* wheelMarker_ = nullptr;

			/**
			 * ホイールの回り具合(スロット単位。整数のときスロット wheel_ が上に来る)。wheelTarget_ へ Tick でなめらかに近づける。
			 * 選択が 1 つ進むと wheelTarget_ を +1、戻ると -1 する(3 つなので常に近い向きへ回る)
			 */
			float   wheel_         = 0.0f;
			float   wheelTarget_   = 0.0f;
			int32_t shownSelected_ = -1;   // 前回の選択中のスロット(-1 は未表示。最初はなめらかにせず合わせる)

			/** スロット欄に出しているアイコンと文字(変わったときだけ書き直す)。秒数は 0.1 秒単位の整数で、-1 は未表示 */
			int32_t     shownSlotIcons_[HUD_SLOT_COUNT] = { -2, -2, -2 };   // 出しているアイコンの番号(-1 は隠している、-2 は未設定)
			int32_t     shownSlotCooldownTenths_[HUD_SLOT_COUNT] = { -1, -1, -1 };

			/** 宝箱・階段の頭上の操作ガイド(「(A) 降りる」など。11 §14) */
			PromptParts actionPrompt_;

			/** 宝箱の長押しゲージ(下地と進み。進みは UICircleGaugeComponent の fillAmount を書く) */
			aq::ui::UIObject* chestGaugeBack_ = nullptr;
			aq::ui::UIObject* chestGauge_     = nullptr;

			/** 通知欄の行(上から Notice0〜Notice2) */
			aq::ui::UIObject* notificationTexts_[HUD_NOTIFICATION_COUNT] = {};

			/** 通知欄の各行の後ろの帯と、左の細い線(文字と一緒に動かす)と、それぞれの元の x */
			aq::ui::UIObject* noticeShades_[HUD_NOTIFICATION_COUNT] = {};
			aq::ui::UIObject* noticeLines_[HUD_NOTIFICATION_COUNT]  = {};
			float             noticeShadeX_[HUD_NOTIFICATION_COUNT] = {};
			float             noticeLineX_[HUD_NOTIFICATION_COUNT]  = {};

			/** 通知欄の各行に出している文字(変わったときだけ書き直す) */
			std::string shownNotifications_[HUD_NOTIFICATION_COUNT];

			/** 各行の元の位置と、出している通知の番号・今の高さ(行が押し上がるときに滑らせる) */
			aq::math::Vector2 noticeBases_[HUD_NOTIFICATION_COUNT] = {};
			uint32_t          noticeIds_[HUD_NOTIFICATION_COUNT]   = {};
			float             noticeY_[HUD_NOTIFICATION_COUNT]     = {};

			/** 頭上の文字のプール */
			aq::ui::UIObject* floatingTexts_[HUD_FLOATING_TEXT_COUNT] = {};

			/** プールの各要素に出している文字(変わったときだけ書き直す) */
			std::string shownFloatingTexts_[HUD_FLOATING_TEXT_COUNT];

			/** キャンバスの解像度(ルートの UICanvasComponent) */
			aq::math::Vector2 canvasSize_ = { 1920.0f, 1080.0f };


		// ── メンバ関数 ──
		public:
			void OnEnter() override;

			/** 隠す・出す動きを進める(HUD の上に画面がある間も毎フレーム呼ばれる) */
			void OnUpdate(float dt) override;

			/**
			 * 上の画面に隠れているか。隠れている間は HUD 全体を薄くして消す(スロットの表示が 2 つ重ならないように。11 §18.5)。
			 * 開いたときは OnPause が隠し、上の画面が消え切って Pop されたら OnResume が出す(閉じ始めから出すと、2 つの画面が重なって見える)
			 */
			void SetCovered(const bool covered) { covered_ = covered; }

			void OnResume() override { covered_ = false; }


			/** 上に画面が開いた。途中の演出を終わらせて、落ち着いた表示にしておく(開いている間 Tick は呼ばれない) */
			void OnPause() override;

		private:
			/**
			 * 魔法ホイールの丸・アイコン・番号・暗幕・秒数と輪・光・三角を、今の回り具合(wheel_)で置く(11 §15)。
			 * スロットは中心のまわりに 120 度おきに並び、上に来たものほど大きく描く
			 */
			void LayoutWheel();

			/** 左上の表示(レベル・ゲージ)を、入りの滑り込みと揺れを足して置く */
			void LayoutStatus();

			/** 魔法の獲得の演出の要素を、今の時間で置く。飛ぶ先は LayoutWheel が置いたスロット */
			void LayoutAcquire();

			/** 演出中で、入る先のスロットをまだ空に見せているか */
			bool IsAcquireFlying() const;

			/** 演出を到着まで飛ばす(演出中でなければ何もしない) */
			void FinishAcquire();

			/** スロットから輪を広げる。scale は消えるときの大きさ(丸の直径に対する倍率) */
			void StartBurst(const int32_t slot, const aq::math::Vector4& color, const float scale, const float seconds, const float alpha);

		public:
			/**
			 * レベルの数字(変わったときだけ書く)を更新し、HP・MP・経験値の割合を計算して覚える(11 §4.3)。
			 * 経験値は今のレベルの必要量に対する割合で、最大レベル(nextExp ≤ 0)は 1。
			 * HP・MP が下がったら、遅れて減る分の待ちを始め直す。波ゲージへ書くのは Tick
			 */
			void SetHud(const HudStatus& status);

			/**
			 * 波ゲージの時間と遅れて減る分を dt [秒] 進め、3 本の波ゲージに fillAmount・trailAmount・time を書く(11 §4.2・§4.3)。
			 * 魔法ホイールの回転も進める(11 §15)。
			 * SetHud の後に毎フレーム呼ぶ。ゲームを止めている間は dt に 0 を渡す
			 */
			void Tick(const float dt);

			/**
			 * 魔法ホイールを更新する(04 §2。見た目は 11 §15)。slots は HUD_SLOT_COUNT 個、selectedSlot は選択中のスロット(0〜2)。
			 * 選択が変わったらホイールの回る先を決める(回すのは Tick)。
			 * 選んでいない丸は属性色を掛けた丸(SlotFrame)、選択中は真鍮の輪の丸(SlotFrameSel)に出し分ける。魔法はアイコン(SlotIcon)で示し、
			 * 空は「+」(SlotEmpty)。再使用待ちの間は暗くし残り秒数(小数 1 桁)を重ねる。MP が足りない魔法はアイコンを灰色にし、丸の輪を沈める(選択中は赤くする。11 §11.3)
			 */
			void SetSlots(const HudSlot* slots, const int32_t selectedSlot);

			/**
			 * 新しい魔法を手に入れた。画面の上でアイコンと名前を見せ、入ったスロットへ飛ばす(空きが無ければその場で消す)。
			 * SetSlots より前に呼ぶ。前の演出が残っていれば、到着まで飛ばしてから始める
			 */
			void PlayAcquire(const HudAcquire& acquire);

			/** 画面の縁の絵の濃さ(0〜1。HudVeil の並び)を書く(14 §5.1)。0 なら描かない */
			void SetVeils(const float (&rates)[HUD_VEIL_COUNT]);

			/** MP が全回復した。MP ゲージの筋を一瞬明るくする */
			void FlashMp();

			/** ジャスト回避。画面の縁を一瞬青く光らせ、MP ゲージの筋も明るくする(12 §2.3) */
			void FlashJust();

			/** 場面が描ける状態になった。暗転を明け、HUD を出し始める(2 回目以降は何もしない) */
			void SetWorldReady() { worldReady_ = true; }

			/** 魔法を撃てなかった。選択中のスロットを横に揺らす(11 §18.3) */
			void ShakeSlot();

			/**
			 * 宝箱・階段の頭上の操作ガイドを出す / 隠す(11 §14)。(u, v) は画面の割合(左上 (0, 0)・右下 (1, 1))で、ボタンの絵の中心。
			 * 絵は最後に使った入力(パッドの丸ボタンかキーキャップ)で、動作名は絵の右に置く。visible が false なら隠す
			 */
			void SetActionPrompt(const bool visible, const float u, const float v, const GameAction action, const char* label);

			/**
			 * 通知欄を更新する。notices は古い順に count 行(HUD_NOTIFICATION_COUNT まで)。
			 * 新しいものが下になるよう、下の行から詰めて置き、使わない上の行は隠す。
			 * 出るときは左から滑り、消える前に薄くなり、行が押し上がるときは今の高さから滑る(11 §18.3)
			 */
			void SetNotifications(const HudNotice* notices, const int32_t count);

			/** 頭上の文字を出す。count 個までをプールの先頭から使い、残りは隠す(プールより多い分は出さない) */
			void SetFloatingTexts(const HudFloatingText* texts, const int32_t count);

			/**
			 * 宝箱の長押しゲージを出す / 隠す(10 §2.3)。(u, v) は画面の割合(左上 (0, 0)・右下 (1, 1))で、ゲージの中心。
			 * fill は [0, 1](進み。上から時計回り)。visible が false なら下地も進みも隠す
			 */
			void SetChestGauge(const bool visible, const float u, const float v, const float fill);
		};




		/** 魔法メニューの所持魔法欄のマス数(6 属性 × 3 段階。並びは GetMagicCell(14 §3.4)。レイアウト JSON の OwnedFrame0〜OwnedFrame17) */
		static constexpr int32_t MAGIC_MENU_OWNED_COUNT = 18;

		/** 所持魔法欄の列数(上下の移動は列数だけ動く。11 §11.4) */
		static constexpr int32_t MAGIC_MENU_OWNED_COLS = 6;

		/** 魔法メニューの操作の欄(04 §3) */
		static constexpr int32_t MAGIC_MENU_FOCUS_SLOTS = 0;   // スロット欄
		static constexpr int32_t MAGIC_MENU_FOCUS_OWNED = 1;   // 所持魔法欄

		/** 詳細の値の行(属性・段階・MP・威力・詠唱・再使用。レイアウト JSON の DetailKey / DetailValue0〜5) */
		static constexpr int32_t MAGIC_MENU_DETAIL_COUNT = 6;


		/**
		 * 魔法メニューに渡す状態(InGameState が MagicInventoryComponent と魔法表から作る。画面クラスは ECS を読まない)
		 */
		struct MagicMenuView
		{
			/** スロット欄のアイコンの番号(GetMagicCell。-1 は空のスロット) */
			int32_t slotIcons[HUD_SLOT_COUNT] = { -1, -1, -1 };

			/** スロット欄・所持魔法欄の魔法の属性色(丸の輪に掛ける) */
			aq::math::Vector4 slotColors[HUD_SLOT_COUNT];
			aq::math::Vector4 ownedColors[MAGIC_MENU_OWNED_COUNT];

			/** 所持魔法欄のアイコンの番号(-1 は持っていないマス)と、入っているスロット(1〜3。0 は未装備) */
			int32_t ownedIcons[MAGIC_MENU_OWNED_COUNT];
			uint8_t ownedSlots[MAGIC_MENU_OWNED_COUNT] = {};
			uint8_t ownedCount = 0;   // 持っている魔法の数

			/** どちらの欄を操作中か(MAGIC_MENU_FOCUS_*)と、各欄のカーソル位置 */
			uint8_t focus        = MAGIC_MENU_FOCUS_SLOTS;
			uint8_t slotCursor   = 0;
			uint8_t ownedCursor  = 0;

			/** カーソルの魔法の詳細。空のスロットは名前(「空きスロット」)だけで、アイコンは -1、値は空 */
			std::string detailName;
			std::string detailValues[MAGIC_MENU_DETAIL_COUNT];
			int32_t     detailIcon = -1;


			MagicMenuView()
			{
				for (int32_t& icon : ownedIcons) { icon = -1; }
			}
		};




		/**
		 * 魔法メニュー(04 §3。見た目と動きは 11 §18.5)。HUD の上に重ねる。開いている間はゲームが止まる。
		 * 値は InGameState から SetView で受け取り、動きは OnUpdate で自分の時間で進める。
		 * カーソル(Cursor と光 CursorGlow)は 1 組だけで、選んだ丸へ滑る。操作が所持魔法欄にある間は、入れる先のスロットを SlotTarget で示す。
		 * 要素の名前(レイアウト JSON): Dim、Body(暗幕以外の全部の親)の中に SlotFrame / SlotIcon / SlotEmpty{0〜2}、
		 * OwnedFrame / OwnedIcon / OwnedBadge{0〜17}、Cursor / CursorGlow / SlotTarget / FlyIcon、
		 * DetailIcon / DetailName / DetailLine / DetailKey・DetailValue{0〜5}(操作ガイドは PromptedScreen)
		 */
		class MagicMenuScreen : public PromptedScreen
		{
		private:
			/** 丸 1 つの位置と大きさ(JSON の値) */
			struct Cell
			{
				aq::math::Vector2 position = { 0.0f, 0.0f };
				float             size     = 0.0f;
			};


		private:
			aq::ui::UIObject* dim_  = nullptr;
			aq::ui::UIObject* body_ = nullptr;
			aq::ui::UIObject* slotFrames_[HUD_SLOT_COUNT]          = {};
			aq::ui::UIObject* slotIcons_[HUD_SLOT_COUNT]           = {};
			aq::ui::UIObject* slotEmpties_[HUD_SLOT_COUNT]         = {};
			aq::ui::UIObject* ownedFrames_[MAGIC_MENU_OWNED_COUNT] = {};
			aq::ui::UIObject* ownedIcons_[MAGIC_MENU_OWNED_COUNT]  = {};
			aq::ui::UIObject* ownedBadges_[MAGIC_MENU_OWNED_COUNT] = {};
			aq::ui::UIObject* cursor_     = nullptr;
			aq::ui::UIObject* cursorGlow_ = nullptr;
			aq::ui::UIObject* slotTarget_ = nullptr;
			aq::ui::UIObject* flyIcon_    = nullptr;
			aq::ui::UIObject* detailIcon_ = nullptr;
			aq::ui::UIObject* detailName_ = nullptr;
			aq::ui::UIObject* detailLine_ = nullptr;
			aq::ui::UIObject* detailHint_ = nullptr;   // 空のスロットのときの案内
			aq::ui::UIObject* detailKeys_[MAGIC_MENU_DETAIL_COUNT]   = {};
			aq::ui::UIObject* detailValues_[MAGIC_MENU_DETAIL_COUNT] = {};

			Cell slotCells_[HUD_SLOT_COUNT];
			Cell ownedCells_[MAGIC_MENU_OWNED_COUNT];

			/** 詳細の文字の、JSON に書いた x(滑り込みの基準) */
			float detailNameX_ = 0.0f;
			float detailKeyX_  = 0.0f;
			float detailValueX_ = 0.0f;

			/** 出しているアイコン・バッジ・文字(変わったときだけ書き直す。-2 は未設定) */
			int32_t     shownSlotIcons_[HUD_SLOT_COUNT]            = { -2, -2, -2 };
			int32_t     shownOwnedIcons_[MAGIC_MENU_OWNED_COUNT]   = {};   // OnEnter で -2 にする
			uint8_t     shownOwnedSlots_[MAGIC_MENU_OWNED_COUNT]   = {};
			int32_t     shownDetailIcon_ = -2;
			std::string shownDetailName_;
			std::string shownDetailValues_[MAGIC_MENU_DETAIL_COUNT];

			/** 最後に受け取った内容(動きの行き先)。hasView_ が false の間は何も受け取っていない */
			MagicMenuView view_;
			bool          hasView_ = false;

			/** カーソルの今の位置と大きさ */
			Cell cursorNow_;

			std::string shownHint_;

			/** 入れる先を示す輪の濃さ(0〜1) */
			float targetAlpha_ = 0.0f;

			/** 時間 */
			float   time_    = 0.0f;      // 光の明滅
			UiTimer openTimer_;
			UiTimer closeTimer_;
			UiTimer detailTimer_;         // 詳細が替わった
			UiTimer assignTimer_;         // 所持魔法欄からスロットへ飛ぶ
			UiTimer popTimer_;            // 着いたスロットが弾む
			UiTimer clearTimer_;          // 外したアイコンが縮んで消える
			int32_t assignFrom_ = 0;      // 飛ぶ元(所持魔法欄のマス)
			int32_t assignTo_   = 0;      // 飛ぶ先・外したスロット


		public:
			void OnEnter() override;
			void OnUpdate(float dt) override;

			/** 欄・カーソル・アイコン・詳細を受け取る(動きは OnUpdate で進める) */
			void SetView(const MagicMenuView& view);

			/** スロットにセットした(ownedIndex は所持魔法欄のマス)。アイコンが飛んで、着いた丸が弾む */
			void PlayAssign(const int32_t ownedIndex, const int32_t slot);

			/** スロットから外した。外したアイコンが縮んで消える */
			void PlayClear(const int32_t slot, const int32_t iconIndex);

			/** 閉じる動きを始める。2 回目以降は何もしない */
			void BeginClose();

			/** 閉じる動きが終わった(消えきった)ら true */
			bool IsCloseFinished() const;
		};




		/** ゲーム終了の確認のボタン(11 §6.2。左から順) */
		static constexpr int32_t QUIT_CURSOR_YES   = 0;   // はい(アプリを終える)
		static constexpr int32_t QUIT_CURSOR_NO    = 1;   // いいえ(閉じる)
		static constexpr int32_t QUIT_CURSOR_COUNT = 2;


		/**
		 * ゲーム終了の確認(流れは 11 §6、見た目と動きは 11 §18.6)。HUD / タイトルの上に、横いっぱいの帯を開いて重ねる。
		 * 入力は状態クラス(QuitConfirm)が読み、画面は SetCursor で選択中の項目を受け取るだけ。
		 * 要素の名前(レイアウト JSON): Dim、Band・BandLineTop・BandLineBottom(帯と上下の線)、
		 * Body(Message・YesText・NoText・Underline の親)、Guide(操作ガイドの親)
		 */
		class QuitConfirmScreen : public PromptedScreen
		{
		private:
			aq::ui::UIObject* dim_        = nullptr;
			aq::ui::UIObject* band_       = nullptr;
			aq::ui::UIObject* lineTop_    = nullptr;
			aq::ui::UIObject* lineBottom_ = nullptr;
			aq::ui::UIObject* body_       = nullptr;
			aq::ui::UIObject* guide_      = nullptr;
			aq::ui::UIObject* underline_  = nullptr;
			aq::ui::UIObject* texts_[QUIT_CURSOR_COUNT] = {};   // 添字は QUIT_CURSOR_*

			float   bandHeight_ = 0.0f;                          // JSON に書いた帯の高さ
			float   textX_[QUIT_CURSOR_COUNT] = {};              // 項目の x(下線の行き先)
			float   weights_[QUIT_CURSOR_COUNT] = {};            // 項目ごとの選ばれ具合(0〜1。色と大きさ)
			float   underlineX_ = 0.0f;
			int32_t cursor_     = QUIT_CURSOR_NO;
			UiTimer openTimer_;
			UiTimer closeTimer_;


		private:
			/** 帯・文字・下線を、今の時間で置く */
			void Layout();


		public:
			/** 要素を引き、最初のカーソル(いいえ)で、帯が閉じた所から始める */
			void OnEnter() override;
			void OnUpdate(float dt) override;

			/** 選択中の項目(QUIT_CURSOR_*)。文字の明るさと下線を、そちらへ滑らせる */
			void SetCursor(const int32_t index);

			/** 閉じる動きを始める。2 回目以降は何もしない */
			void BeginClose();

			/** 閉じる動きが終わったら true */
			bool IsCloseFinished() const;
		};




		/**
		 * クリアとゲームオーバーが共有する「もう一度 / タイトルへ」のメニュー画面の基底。
		 * 要素の名前(レイアウト JSON): Dim・Header・HeaderLine・MenuRetry・MenuTitle・Underline・Guide(操作ガイドの親)。
		 * 見た目と動きは 11 §18.6
		 */
		class ResultMenuScreen : public PromptedScreen
		{
		// ── メンバ変数 ──
		private:
			/** 項目のテキスト(名前解決は OnEnter で一度だけ行いキャッシュ) */
			aq::ui::UIObject* items_[RESULT_MENU_COUNT] = {};

			aq::ui::UIObject* dim_        = nullptr;
			aq::ui::UIObject* shade_      = nullptr;   // 文字の後ろの暗がり
			aq::ui::UIObject* header_     = nullptr;
			aq::ui::UIObject* headerLine_ = nullptr;
			aq::ui::UIObject* underline_  = nullptr;   // 選択中の項目の下を滑る線
			aq::ui::UIObject* guide_      = nullptr;

			float   itemY_[RESULT_MENU_COUNT]   = {};   // JSON に書いた項目の y
			float   weights_[RESULT_MENU_COUNT] = {};   // 項目ごとの選ばれ具合(0〜1。色と大きさ)
			float   underlineOffset_ = 0.0f;            // 項目の中心から下線までの距離(JSON の値から求める)
			float   underlineY_      = 0.0f;
			float   headerSpacing_   = 0.0f;            // JSON に書いた見出しの字間
			int32_t cursor_          = MENU_RETRY;


		// ── メンバ変数(派生も使う) ──
		protected:
			UiTimer enterTimer_;   // 画面が出てからの時間


		// ── メンバ関数 ──
		public:
			void OnEnter() override;
			void OnUpdate(float dt) override;

			/** 選択中の項目。文字の明るさと下線を、そちらへ滑らせる */
			void SetCursor(const int32_t index);

		private:
			/** 見出し・項目・下線を、今の時間で置く */
			void Layout();
		};




		/** クリア画面の結果欄の行数(レイアウト JSON の StatKey / StatValue0～3) */
		static constexpr int32_t CLEAR_STAT_COUNT = 4;


		/** クリア画面に渡す結果(InGameState が集める。01 §6) */
		struct ClearStats
		{
			float   seconds = 0.0f;   // かかった時間(魔法メニューを開いている間は数えない)
			int32_t kills   = 0;      // 倒した敵の数
			int32_t level   = 1;      // 到達レベル
			int32_t magics  = 0;      // 手に入れた魔法の数
		};


		/**
		 * クリア画面。「もう一度 / タイトルへ」に加えて、かかった時間・倒した敵の数・到達レベル・手に入れた魔法の数を出す
		 */
		class ClearScreen : public ResultMenuScreen
		{
		private:
			aq::ui::UIObject* statKeys_[CLEAR_STAT_COUNT]   = {};
			aq::ui::UIObject* statValues_[CLEAR_STAT_COUNT] = {};
			aq::ui::UIObject* statLines_[CLEAR_STAT_COUNT]  = {};
			float             statKeyX_   = 0.0f;   // JSON に書いた x(滑り込みの基準)
			float             statValueX_ = 0.0f;

			/** 結果の行を、上から順に滑り込ませる */
			void LayoutStats();

		public:
			void OnEnter() override;
			void OnUpdate(float dt) override;

			/** 結果欄の値を書く */
			void SetStats(const ClearStats& stats);
		};




		/**
		 * ゲームオーバー画面
		 */
		class GameOverScreen : public ResultMenuScreen
		{
		};
	}
}
