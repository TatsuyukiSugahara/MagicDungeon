#pragma once
#include "UI/Screen/UIScreen.h"
#include "GameAction.h"
#include <initializer_list>


namespace app
{
	namespace md
	{
		/** 操作ガイドの 1 項目: ボタン(GameAction)と、その動作名 */
		struct PromptEntry
		{
			GameAction  action = GameAction::Confirm;
			const char* label  = "";
		};


		/** 操作ガイドの 1 項目を作る要素(丸ボタン・キーキャップ・キーの文字・動作名)。どれかが nullptr でもよい */
		struct PromptParts
		{
			aq::ui::UIObject* glyph   = nullptr;
			aq::ui::UIObject* keycap  = nullptr;
			aq::ui::UIObject* keyText = nullptr;
			aq::ui::UIObject* label   = nullptr;
		};


		/** ボタンの絵の幅(パッドは丸ボタン、キーボードはキーの名前に合わせたキーキャップ)。キャンバスの px */
		float PromptGlyphWidth(GameAction action, bool pad);

		/** 動作名の幅の見積もり(文字数から。測れないため)。キャンバスの px */
		float PromptLabelWidth(const char* label);

		/** ボタンの絵を、中心 (centerX, centerY) に置く(使わない方の絵は隠す) */
		void PlacePromptGlyph(const PromptParts& parts, GameAction action, bool pad, float centerX, float centerY);

		/** 動作名を、左端 left・中心の高さ centerY に置く */
		void PlacePromptLabel(const PromptParts& parts, const char* label, float left, float centerY);

		/** 1 項目の要素をすべて隠す */
		void HidePrompt(const PromptParts& parts);

		/** ボタンの絵と動作名の間 [px] */
		static constexpr float PROMPT_LABEL_GAP = 12.0f;


		/** 操作ガイドの同時に出せる項目の数(レイアウト JSON の PGlyph / PKeycap / PKeyText / PLabel の 0〜2) */
		static constexpr int32_t PROMPT_MAX = 3;


		/**
		 * 画面の右下に「(A) 決定　(B) 戻る」を出す画面の基底(11 §13)。
		 * 最後に使った入力(GameInput::IsPadLastUsed)で、パッドの丸ボタンとキーボードのキーキャップを切り替える。
		 * ボタンの絵は GameAction から引く(キーの割り当ては GameInput.cpp の SetupMaps と同じ)。
		 * 要素の名前(レイアウト JSON): PGlyph{0〜2}(md_buttons.png の 1 マス)/ PKeycap{0〜2}(md_keycap.png)/ PKeyText{0〜2} / PLabel{0〜2}
		 */
		class PromptedScreen : public aq::ui::UIScreen
		{
		private:
			PromptParts slots_[PROMPT_MAX];
			PromptEntry entries_[PROMPT_MAX];
			uint32_t    count_    = 0;
			bool        shownPad_ = false;
			bool        dirty_    = true;
			bool        hidden_   = false;   // 上に画面が開いている間は隠す(下の操作ガイドと重なるため)

			void Layout();

		public:
			/** 要素を引き、すべて隠す。派生の OnEnter から最初に呼ぶ */
			void OnEnter() override;

			/** 入力の種類が変わったら並べ直す */
			void OnUpdate(float dt) override;

			/** 操作ガイドの文字が描ける状態か(フォントを読み終える前に出すと、中身の無いキーの枠だけが見える) */
			static bool IsPromptFontReady();

			/** 操作ガイド全体の不透明度(0〜1)。画面の動きに合わせて出すときに使う */
			void SetPromptsAlpha(const float alpha);

			/** 上に画面が開いたら隠し、閉じたら出す */
			void OnPause() override;
			void OnResume() override;

			/** 出す項目を替える(右の項目が最後。同じ内容なら何もしない。0 個で隠す) */
			void SetPrompts(std::initializer_list<PromptEntry> entries);
		};
	}
}
