#pragma once
#include <cstdint>


namespace app
{
	namespace md
	{
		namespace rules
		{
			/** 所持できる魔法の最大数(6 属性 × 3 段階。14) */
			static constexpr int32_t MAGIC_OWNED_MAX = 18;

			/** スロットの数(01 §4.1) */
			static constexpr int32_t MAGIC_SLOT_COUNT = 3;


			/**
			 * 魔法の所持とスロット(01 §4.1)。ECS・UI・描画に依存しない純粋なデータ(自己テストに入れるため)。
			 * 魔法は MagicTable の添字(0 以上)で表す。空は -1。
			 * ECS 側の MagicInventoryComponent がこの構造体を持つ。
			 */
			struct MagicInventory
			{
				/** 所持魔法リスト。入手順。先頭 ownedCount 個が有効。同じ魔法は 1 つまで(U-02) */
				int8_t  owned[MAGIC_OWNED_MAX];
				uint8_t ownedCount = 0;

				/** スロット。所持魔法の添字か、空(-1)。同じ魔法を 2 つのスロットに入れない */
				int8_t  slots[MAGIC_SLOT_COUNT] = { -1, -1, -1 };

				/** 選択中のスロット(0〜2)。魔法ボタンで撃つのはこのスロットの魔法 */
				int32_t selectedSlot = 0;

				/** 魔法ごとの再使用待ちの残り [秒]。owned と同じ並び(owned[i] の魔法の残りが cooldown[i])。
				    スロットを移しても魔法についていく(01 §4.3) */
				float cooldown[MAGIC_OWNED_MAX] = {};


				MagicInventory()
				{
					for (int8_t& magic : owned) { magic = -1; }
				}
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
				int32_t           slot   = -1;   // SlotAssigned のとき、入ったスロット(0〜2)
			};


			/**
			 * 宝箱で魔法を手に入れたときの割り当て(01 §4.2)。
			 * - すでに持っている → AlreadyOwned(何も変えない)
			 * - 持っていない → 所持魔法リストの末尾に足す。いちばん番号の小さい空きスロットがあればそこへ入れる(SlotAssigned)。
			 *   空きが無ければ ListOnly(スロットは変えない)。
			 * - 選択中スロットは変えない。ただし、**すべてのスロットが空の状態で**最初に入ったときは、入ったスロットを選択中にする。
			 * - 所持が MAGIC_OWNED_MAX に達していて新しい魔法を足せないときは、何も変えず ListOnly を返す(MagicTable が 18 種なので通常は起きない)。
			 * @param magicIndex MagicTable の添字(0 以上)
			 */
			AcquireOutcome AcquireMagic(MagicInventory& inventory, const int32_t magicIndex);

			/** 所持魔法リストの中で magicIndex を持つ位置(owned の添字)。持っていなければ -1 */
			int32_t FindOwned(const MagicInventory& inventory, const int32_t magicIndex);

			/**
			 * スロットに魔法を入れる(01 §4.3)。slot は 0〜2、magicIndex は所持している魔法。
			 * - 別の魔法(または空)が入っているスロットへは上書きで入る。
			 * - その魔法がすでに別のスロットに入っていれば、2 つのスロットの中身を入れ替える(同じ魔法が 2 スロットに入らない)。
			 * - selectedSlot と cooldown は変えない(再使用待ちは魔法についていく)。
			 * @return 何か変わったら true。未所持・範囲外・同じスロットに同じ魔法(変化なし)は false
			 */
			bool AssignSlot(MagicInventory& inventory, const int32_t slot, const int32_t magicIndex);

			/** スロットを空(-1)にする。範囲外・すでに空なら false(変化なし) */
			bool ClearSlot(MagicInventory& inventory, const int32_t slot);

			/** 2 つのスロットの中身を入れ替える。範囲外・a == b なら false(変化なし)。空どうしでも中身が同じなら変化なしの false */
			bool SwapSlots(MagicInventory& inventory, const int32_t slotA, const int32_t slotB);
		}
	}
}
