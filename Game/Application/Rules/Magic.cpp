#include "stdafx.h"
#include "Magic.h"


namespace app
{
	namespace md
	{
		namespace rules
		{
			int32_t FindOwned(const MagicInventory& inventory, const int32_t magicIndex)
			{
				for (int32_t i = 0; i < static_cast<int32_t>(inventory.ownedCount); ++i)
				{
					if (inventory.owned[i] == magicIndex) { return i; }
				}
				return -1;
			}


			AcquireOutcome AcquireMagic(MagicInventory& inventory, const int32_t magicIndex)
			{
				AcquireOutcome outcome;
				if (magicIndex < 0) { return outcome; }

				if (FindOwned(inventory, magicIndex) >= 0)
				{
					outcome.result = AcquireResult::AlreadyOwned;
					return outcome;
				}

				// 所持の上限。新しい魔法を足せない
				if (static_cast<int32_t>(inventory.ownedCount) >= MAGIC_OWNED_MAX) { return outcome; }

				// 最初のスロット割り当てかどうか(すべて空)は、スロットを書き換える前に調べる
				bool allEmpty = true;
				for (int32_t i = 0; i < MAGIC_SLOT_COUNT; ++i)
				{
					if (inventory.slots[i] >= 0) { allEmpty = false; break; }
				}

				const int32_t ownedIndex = static_cast<int32_t>(inventory.ownedCount);
				inventory.owned[ownedIndex] = static_cast<int8_t>(magicIndex);
				inventory.cooldown[ownedIndex] = 0.0f;
				inventory.ownedCount = static_cast<uint8_t>(ownedIndex + 1);

				for (int32_t i = 0; i < MAGIC_SLOT_COUNT; ++i)
				{
					if (inventory.slots[i] >= 0) { continue; }
					inventory.slots[i] = static_cast<int8_t>(magicIndex);
					if (allEmpty) { inventory.selectedSlot = i; }
					outcome.result = AcquireResult::SlotAssigned;
					outcome.slot = i;
					return outcome;
				}
				return outcome;
			}


			bool AssignSlot(MagicInventory& inventory, const int32_t slot, const int32_t magicIndex)
			{
				if (slot < 0 || slot >= MAGIC_SLOT_COUNT) { return false; }
				if (magicIndex < 0 || FindOwned(inventory, magicIndex) < 0) { return false; }
				if (inventory.slots[slot] == magicIndex) { return false; }

				// 同じ魔法が 2 スロットに入らないよう、別スロットにあれば中身を入れ替える
				for (int32_t i = 0; i < MAGIC_SLOT_COUNT; ++i)
				{
					if (i == slot || inventory.slots[i] != magicIndex) { continue; }
					inventory.slots[i] = inventory.slots[slot];
					break;
				}
				inventory.slots[slot] = static_cast<int8_t>(magicIndex);
				return true;
			}


			bool ClearSlot(MagicInventory& inventory, const int32_t slot)
			{
				if (slot < 0 || slot >= MAGIC_SLOT_COUNT) { return false; }
				if (inventory.slots[slot] < 0) { return false; }
				inventory.slots[slot] = -1;
				return true;
			}


			bool SwapSlots(MagicInventory& inventory, const int32_t slotA, const int32_t slotB)
			{
				if (slotA < 0 || slotA >= MAGIC_SLOT_COUNT || slotB < 0 || slotB >= MAGIC_SLOT_COUNT) { return false; }
				if (slotA == slotB || inventory.slots[slotA] == inventory.slots[slotB]) { return false; }
				const int8_t tmp = inventory.slots[slotA];
				inventory.slots[slotA] = inventory.slots[slotB];
				inventory.slots[slotB] = tmp;
				return true;
			}
		}
	}
}
