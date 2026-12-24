#pragma once

namespace app
{
	enum class GameAction : uint32_t
	{
		MoveLeft,
		MoveRight,
		MoveForward,
		MoveBackward,
		Move,           // 左スティック
		Look,           // 右スティック
		LookLeft,       // ←キー
		LookRight,      // →キー
		LookUp,         // ↑キー（ピッチ増加）
		LookDown,       // ↓キー（ピッチ減少）

		Confirm,        // 決定（キーボード Space / パッド A）。タイトル→ロード開始などに使う

		// ── マジックダンジョン用（AquaDash は使わない。割り当ては 01_ゲームルール設計.md §1）──
		Attack,         // 物理攻撃（パッド X）
		CastMagic,      // 魔法を撃つ（パッド B）
		SlotPrev,       // 選択スロットを前へ（パッド LB）
		SlotNext,       // 選択スロットを次へ（パッド RB）
		Slot1,          // スロット 1 を直接指定（キーボード 1）
		Slot2,          // スロット 2 を直接指定（キーボード 2）
		Slot3,          // スロット 3 を直接指定（キーボード 3）
		Menu,           // ゲーム終了の確認を開く / 閉じる。魔法メニューの中では「戻る / 閉じる」（キーボード Esc / パッド Start。11 §5・§6）
		Walk,           // 押している間は歩く（キーボード Shift。09 §12 段4-4）
		OpenChest,      // 宝箱を開ける(長押し。キーボード E。パッドは R2 / L2 を軸で読む。10 §2.1)
		MagicMenu,      // 魔法メニューを開く / 閉じる / 戻る(キーボード Tab / パッド Y。11 §5)
		Dodge,          // 回避(キーボード Space / パッド A。12 §2.2)
		Interact,       // 階段を降りる(キーボード E。パッドは R2 / L2 を軸で読む。12 §2.2)
	};
}
