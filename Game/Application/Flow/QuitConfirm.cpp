#include "stdafx.h"
#include "QuitConfirm.h"
#include "Flow/DungeonFlow.h"


namespace app
{
	namespace md
	{
		namespace
		{
			/** 左スティック左右のエッジとみなす倒し量(DungeonStates.cpp の上下と同じ値) */
			static constexpr float STICK_EDGE = 0.5f;
		}


		/**
		 * ゲーム終了の確認
		 */
		void QuitConfirm::Reset()
		{
			open_          = false;
			closing_       = false;
			closeStarted_  = false;
			exitRequested_ = false;
			cursor_        = QUIT_CURSOR_NO;
			prevStickX_    = 0.0f;
		}


		bool QuitConfirm::Update(const bool canOpen, DungeonFlow* pauseFlow)
		{
			auto& input   = GameInput::Get();
			auto& screens = aq::ui::UIContext::Get().Screens();

			// カーソル移動(A/D・十字キー左右の押した瞬間 + 左スティック左右のエッジ)。
			int32_t move = 0;
			if (input.IsTriggered(GameAction::MoveLeft))  { move = -1; }
			if (input.IsTriggered(GameAction::MoveRight)) { move = +1; }
			const float stickX = input.GetStick(GameAction::Move).x;
			if (prevStickX_ > -STICK_EDGE && stickX <= -STICK_EDGE) {
				move = -1;
			} else if (prevStickX_ < STICK_EDGE && stickX >= STICK_EDGE) {
				move = +1;
			}
			prevStickX_ = stickX;

			// 閉じた後、Pop が反映されるまでは「開いている」として扱う(閉じた入力で別のものが動かないように)。
			if (closing_) {
				if (dynamic_cast<QuitConfirmScreen*>(screens.Top()) != nullptr) { return true; }
				closing_ = false;
			}

			if (!open_) {
				// 閉じている: Menu で開く(1 回の押下で開くだけ)。最初のカーソルは「いいえ」(誤って終了しないため)。
				if (!canOpen || !input.IsTriggered(GameAction::Menu)) { return false; }

				open_   = true;
				cursor_ = QUIT_CURSOR_NO;
				if (pauseFlow != nullptr) { pauseFlow->SetGameplayPaused(true); }
				screens.Push(SCREEN_QUIT_CONFIRM);
				aq::StartupMark("[md] quit: open");
				return true;
			}

			// 終了を要求した後はアプリが閉じるまで何もしない。
			if (exitRequested_) { return true; }

			// 開いている。Top が確認画面になる(Push の反映)まで操作しない。
			auto* screen = dynamic_cast<QuitConfirmScreen*>(screens.Top());
			if (screen == nullptr) { return true; }

			// 閉じる動きの途中は入力を読まない。終わったら Pop し、同時にゲームを動かす。
			if (closeStarted_) {
				if (screen->IsCloseFinished()) { Close(pauseFlow); }
				return true;
			}

			// 2 つしかないので、左右の端で止める(回り込まない)。
			if (move < 0) { cursor_ = QUIT_CURSOR_YES; }
			if (move > 0) { cursor_ = QUIT_CURSOR_NO; }

			if (input.IsTriggered(GameAction::Confirm)) {
				if (cursor_ == QUIT_CURSOR_YES) {
					exitRequested_ = true;
					screen->SetCursor(cursor_);
					aq::StartupMark("[md] quit: exit");
					aq::Engine::Get().RequestExit(0);
				} else {
					BeginClose(*screen);
				}
				return true;
			}
			if (input.IsTriggered(GameAction::Menu)) {
				BeginClose(*screen);
				return true;
			}

			screen->SetCursor(cursor_);
			return true;
		}


		void QuitConfirm::BeginClose(QuitConfirmScreen& screen)
		{
			closeStarted_ = true;
			screen.BeginClose();
			HudScreen::RevealBelow();
		}


		void QuitConfirm::Close(DungeonFlow* pauseFlow)
		{
			open_         = false;
			closing_      = true;
			closeStarted_ = false;
			if (pauseFlow != nullptr) { pauseFlow->SetGameplayPaused(false); }
			aq::ui::UIContext::Get().Screens().Pop();
			aq::StartupMark("[md] quit: close");
		}
	}
}
