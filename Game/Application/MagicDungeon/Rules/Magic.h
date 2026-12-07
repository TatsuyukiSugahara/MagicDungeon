#pragma once


namespace app
{
	namespace md
	{
		namespace rules
		{
			/** 所持できる魔法の最大数(01 §4.3。魔法は 6 種類) */
			static constexpr int MAGIC_OWNED_MAX = 6;

			/** スロットの数(01 §4.1) */
			static constexpr int MAGIC_SLOT_COUNT = 3;


			/**
			 * 魔法の所持とスロット(01 §4.1)。ECS・UI・描画に依存しない純粋なデータ(自己テストに入れるため)。
			 * 魔法は MagicTable の添字(0 以上)で表す。空は -1。
			 * ECS 側の MagicInventoryComponent がこの構造体を持つ。
			 */
			struct MagicInventory
			{
				/** 所持魔法リスト。入手順。先頭 ownedCount 個が有効。同じ魔法は 1 つまで(U-02) */
				int owned[MAGIC_OWNED_MAX] = { -1, -1, -1, -1, -1, -1 };
				int ownedCount = 0;

				/** スロット。所持魔法の添字か、空(-1)。同じ魔法を 2 つのスロットに入れない */
				int slots[MAGIC_SLOT_COUNT] = { -1, -1, -1 };

				/** 選択中のスロット(0〜2)。魔法ボタンで撃つのはこのスロットの魔法 */
				int selectedSlot = 0;

				/** 魔法ごとの再使用待ちの残り [秒]。owned と同じ並び(owned[i] の魔法の残りが cooldown[i])。
				    スロットを移しても魔法についていく(01 §4.3) */
				float cooldown[MAGIC_OWNED_MAX] = { 0, 0, 0, 0, 0, 0 };
			};


			/** AcquireMagic の結果の種類 */
			enum class AcquireResult
			{
				SlotAssigned,   // 持っていなかった。空きスロットに入った(AcquireOutcome::slot)
				ListOnly,       // 持っていなかった。空きスロットが無く、所持魔法リストだけに入った
				AlreadyOwned,   // すでに持っていた。何も変えない(呼び出し側が MP を全回復する。01 §4.2・U-02)
			};


			/** AcquireMagic の結果 */
			struct AcquireOutcome
			{
				AcquireResult result = AcquireResult::ListOnly;
				int           slot   = -1;   // SlotAssigned のとき、入ったスロット(0〜2)
			};


			/**
			 * 宝箱で魔法を手に入れたときの割り当て(01 §4.2)。
			 * - すでに持っている → AlreadyOwned(何も変えない)
			 * - 持っていない → 所持魔法リストの末尾に足す。いちばん番号の小さい空きスロットがあればそこへ入れる(SlotAssigned)。
			 *   空きが無ければ ListOnly(スロットは変えない)。
			 * - 選択中スロットは変えない。ただし、**すべてのスロットが空の状態で**最初に入ったときは、入ったスロットを選択中にする。
			 * - 所持が MAGIC_OWNED_MAX に達していて新しい魔法を足せないときは、何も変えず ListOnly を返す(MagicTable が 6 種なので通常は起きない)。
			 * @param magicIndex MagicTable の添字(0 以上)
			 */
			AcquireOutcome AcquireMagic(MagicInventory& inventory, const int magicIndex);

			/** 所持魔法リストの中で magicIndex を持つ位置(owned の添字)。持っていなければ -1 */
			int FindOwned(const MagicInventory& inventory, const int magicIndex);
		}
	}
}
