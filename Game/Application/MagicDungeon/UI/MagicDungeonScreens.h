#pragma once
#include "UI/Screen/UIScreen.h"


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

		/** 結果画面のメニュー項目(表示順と一致させる) */
		static constexpr int MENU_RETRY        = 0;   // もう一度(ローディングへ)
		static constexpr int MENU_TITLE        = 1;   // タイトルへ
		static constexpr int RESULT_MENU_COUNT = 2;


		/**
		 * タイトル画面。P0 は文字だけの仮画面で、動きは持たない
		 */
		class TitleScreen : public aq::ui::UIScreen
		{
		};




		/**
		 * ローディング画面。P0 は文字だけの仮画面で、動きは持たない
		 */
		class LoadingScreen : public aq::ui::UIScreen
		{
		};




		/** HUD の頭上の文字のプールの大きさ(同時に出せる数。レイアウト JSON の Float0〜Float15) */
		static constexpr int HUD_FLOATING_TEXT_COUNT = 16;


		/**
		 * HUD に渡す頭上の文字 1 つ。位置は画面の割合(左上 (0, 0)・右下 (1, 1))で、画面クラスがキャンバスの座標へ直す
		 */
		struct HudFloatingText
		{
			float   u     = 0.0f;
			float   v     = 0.0f;
			int32_t value = 0;
			float   alpha = 1.0f;   // 0〜1(消える前に薄くする)
		};




		/**
		 * インゲームの画面(04 §2)。P2 は HP バー(数値つき)・敵の頭上の文字・操作説明。
		 * 値は InGameState から SetHud / SetFloatingTexts で受け取る(画面クラスは ECS を読まない。02 §7)。
		 * 要素の名前(レイアウト JSON): HpBarFill(HP の割合で幅を変える画像)、HpText、Float0〜Float15
		 */
		class HudScreen : public aq::ui::UIScreen
		{
		// ── メンバ変数 ──
		private:
			/** HP の表示(名前解決は OnEnter で一度だけ行いキャッシュ) */
			aq::ui::UIObject* hpBarFill_ = nullptr;
			aq::ui::UIObject* hpText_    = nullptr;

			/** 前回表示した HP(変わったときだけ文字を作り直す)。-1 は未表示 */
			int32_t shownHp_    = -1;
			int32_t shownMaxHp_ = -1;

			/** 頭上の文字のプール */
			aq::ui::UIObject* floatingTexts_[HUD_FLOATING_TEXT_COUNT] = {};

			/** プールの各要素に出している数値(変わったときだけ文字を作り直す) */
			int32_t shownFloatingValues_[HUD_FLOATING_TEXT_COUNT] = {};

			/** キャンバスの解像度(ルートの UICanvasComponent) */
			aq::math::Vector2 canvasSize_ = { 1920.0f, 1080.0f };


		// ── メンバ関数 ──
		public:
			void OnEnter() override;

			/** HP バーと数値(「HP 52/70」)を更新する */
			void SetHud(const int32_t hp, const int32_t maxHp);

			/** 頭上の文字を出す。count 個までをプールの先頭から使い、残りは隠す(プールより多い分は出さない) */
			void SetFloatingTexts(const HudFloatingText* texts, const int count);
		};




		/**
		 * クリアとゲームオーバーが共有する「もう一度 / タイトルへ」のメニュー画面の基底。
		 * 項目の名前は MenuRetry / MenuTitle(レイアウト JSON の UIObject 名)
		 */
		class ResultMenuScreen : public aq::ui::UIScreen
		{
		// ── メンバ変数 ──
		private:
			/** 項目のテキスト(名前解決は OnEnter で一度だけ行いキャッシュ) */
			aq::ui::UIObject* items_[RESULT_MENU_COUNT] = {};


		// ── メンバ関数 ──
		public:
			void OnEnter() override;

			/** 選択中の項目を強調する */
			void SetCursor(const int index);
		};




		/**
		 * クリア画面
		 */
		class ClearScreen : public ResultMenuScreen
		{
		};




		/**
		 * ゲームオーバー画面
		 */
		class GameOverScreen : public ResultMenuScreen
		{
		};
	}
}
