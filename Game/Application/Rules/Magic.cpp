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


			bool AssignSlot(MagicInventory& inventory, const int slot, const int magicIndex)
			{
				if (slot < 0 || slot >= MAGIC_SLOT_COUNT) { return false; }
				if (magicIndex < 0 || FindOwned(inventory, magicIndex) < 0) { return false; }
				if (inventory.slots[slot] == magicIndex) { return false; }

				// 同じ魔法が 2 スロットに入らないよう、別スロットにあれば中身を入れ替える
				for (int i = 0; i < MAGIC_SLOT_COUNT; ++i)
				{
					if (i == slot || inventory.slots[i] != magicIndex) { continue; }
					inventory.slots[i] = inventory.slots[slot];
					break;
				}
				inventory.slots[slot] = magicIndex;
				return true;
			}


			bool ClearSlot(MagicInventory& inventory, const int slot)
			{
				if (slot < 0 || slot >= MAGIC_SLOT_COUNT) { return false; }
				if (inventory.slots[slot] < 0) { return false; }
				inventory.slots[slot] = -1;
				return true;
			}


			bool SwapSlots(MagicInventory& inventory, const int slotA, const int slotB)
			{
				if (slotA < 0 || slotA >= MAGIC_SLOT_COUNT || slotB < 0 || slotB >= MAGIC_SLOT_COUNT) { return false; }
				if (slotA == slotB || inventory.slots[slotA] == inventory.slots[slotB]) { return false; }
				const int tmp = inventory.slots[slotA];
				inventory.slots[slotA] = inventory.slots[slotB];
				inventory.slots[slotB] = tmp;
				return true;
			}
		}
	}
}
