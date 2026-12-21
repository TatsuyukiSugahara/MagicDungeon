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
			struct Slot
			{
				aq::ui::UIObject* glyph   = nullptr;
				aq::ui::UIObject* keycap  = nullptr;
				aq::ui::UIObject* keyText = nullptr;
				aq::ui::UIObject* label   = nullptr;
			};

			Slot        slots_[PROMPT_MAX];
			PromptEntry entries_[PROMPT_MAX];
			uint32_t    count_    = 0;
			bool        shownPad_ = false;
			bool        dirty_    = true;

			void Layout();

		public:
			/** 要素を引き、すべて隠す。派生の OnEnter から最初に呼ぶ */
			void OnEnter() override;

			/** 入力の種類が変わったら並べ直す */
			void OnUpdate(float dt) override;

			/** 出す項目を替える(右の項目が最後。同じ内容なら何もしない。0 個で隠す) */
			void SetPrompts(std::initializer_list<PromptEntry> entries);
		};
	}
}
