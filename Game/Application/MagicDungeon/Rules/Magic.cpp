#include "stdafx.h"
#include "Magic.h"


namespace app
{
	namespace md
	{
		namespace rules
		{
			int FindOwned(const MagicInventory& inventory, const int magicIndex)
			{
				for (int i = 0; i < inventory.ownedCount; ++i)
				{
					if (inventory.owned[i] == magicIndex) { return i; }
				}
				return -1;
			}


			AcquireOutcome AcquireMagic(MagicInventory& inventory, const int magicIndex)
			{
				AcquireOutcome outcome;
				if (magicIndex < 0) { return outcome; }

				if (FindOwned(inventory, magicIndex) >= 0)
				{
					outcome.result = AcquireResult::AlreadyOwned;
					return outcome;
				}

				// 所持の上限。新しい魔法を足せない
				if (inventory.ownedCount >= MAGIC_OWNED_MAX) { return outcome; }

				// 最初のスロット割り当てかどうか(すべて空)は、スロットを書き換える前に調べる
				bool allEmpty = true;
				for (int i = 0; i < MAGIC_SLOT_COUNT; ++i)
				{
					if (inventory.slots[i] >= 0) { allEmpty = false; break; }
				}

				const int ownedIndex = inventory.ownedCount;
				inventory.owned[ownedIndex] = magicIndex;
				inventory.cooldown[ownedIndex] = 0.0f;
				inventory.ownedCount = ownedIndex + 1;

				for (int i = 0; i < MAGIC_SLOT_COUNT; ++i)
				{
					if (inventory.slots[i] >= 0) { continue; }
					inventory.slots[i] = magicIndex;
					if (allEmpty) { inventory.selectedSlot = i; }
					outcome.result = AcquireResult::SlotAssigned;
					outcome.slot = i;
					return outcome;
				}
				return outcome;
			}
		}
	}
}
