#pragma once
#include "UI/MagicDungeonScreens.h"


namespace app
{
	namespace md
	{
		class DungeonFlow;


		/**
		 * ゲーム終了の確認(11 §6)の開閉・カーソル・決定。InGameState と TitleState が 1 つずつ持つ(メインスレッド)。
		 * 入力はここで読み、画面(QuitConfirmScreen)には SetCursor で選択中のボタンを渡すだけ(04 §3 と同じ分け方)。
		 * Push / Pop の反映待ち(Top がまだ確認画面でない / まだ確認画面)の間も「開いている」として扱い、
		 * 確認を扱ったフレームは呼び出し側が他の入力を処理しない(IsTriggered は読んでも消えないため)。
		 */
		class QuitConfirm
		{
		private:
			/** 開いているか(Push してから閉じるまで。Push の反映待ちを含む) */
			bool open_ = false;

			/** 閉じる動きの途中(終わったら Pop してゲームを動かす。それまで open_ も true) */
			bool closeStarted_ = false;

			/** 閉じて Pop したが、まだ Top が確認画面(Pop の反映待ち) */
			bool closing_ = false;

			/** 「はい」で終了を要求した(アプリが閉じるまで入力を読まない) */
			bool exitRequested_ = false;

			/** 選択中のボタン(QUIT_CURSOR_*)と、左スティック左右のエッジ検出用の前フレームの値 */
			uint8_t cursor_     = QUIT_CURSOR_NO;
			float   prevStickX_ = 0.0f;


		public:
			/** 閉じた状態に戻す(状態に入るとき) */
			void Reset();

			/** 開いているか(Push の反映待ちと、閉じる動きの途中を含む。閉じた後の Pop の反映待ちは含まない) */
			inline bool IsOpen() const { return open_; }

			/**
			 * このフレームの確認の入力を処理する。閉じているときは Menu で開き(canOpen が false なら開かない)、
			 * 開いているときは左右でカーソル、Confirm で決定(はい → RequestExit(0)、いいえ → 閉じる)、Menu で閉じる。
			 * pauseFlow が null でなければ、開くときに SetGameplayPaused(true)、閉じるときに false にする(タイトルは null)
			 * @return このフレームに確認を扱ったか(開いた・開いていた・閉じた・Pop の反映待ち)。true なら他の入力を処理しない
			 */
			bool Update(const bool canOpen, DungeonFlow* pauseFlow);


		private:
			/** 閉じる動きを始める */
			void BeginClose(QuitConfirmScreen& screen);

			/** 閉じる(Pop し、止めていたゲームを戻す)。閉じる動きが終わったフレームに 1 回だけ呼ぶ(先にゲームを動かさない。11 §18.6) */
			void Close(DungeonFlow* pauseFlow);
		};
	}
}
