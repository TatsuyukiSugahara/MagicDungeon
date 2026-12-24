#pragma once
#include "Data/AttributeTable.h"
#include "Data/DungeonData.h"
#include "Data/EnemyTable.h"
#include "Data/MagicTable.h"


namespace app
{
	namespace md
	{
		namespace rules
		{
			/**
			 * 詰み防止の検査(03 §6.3)。スタートから階段へ、進行が止まらずに届くかを返す。
			 * スタートから閉じた扉を通らずに歩けるマスを塗り(壁は通れない)、届いた宝箱の魔法を集める。
			 * 扉は「openWhenCleared の部屋の敵すべてに、集めた魔法のどれかでダメージが通る」(物理は属性なしの敵にだけ通る)なら
			 * 開いたとみなし、扉のマスも通れるとして再び塗る。変化がなくなるまで繰り返し、階段に届くかを返す。
			 * 宝箱は届いたマスのものだけ取れる。ECS・UI・描画に依存しない(自己テストに入れるため)。
			 * 敵の種類・魔法・属性が表に無いときは、ダメージが通らないものとして扱う。
			 */
			bool CanReachStairs(const DungeonData& dungeon, const EnemyTable& enemies, const MagicTable& magics, const AttributeTable& attributes);

			/** 宝箱 chestId に届くか(CanReachStairs と同じ進み方)。地図に無ければ false */
			bool CanReachChest(const DungeonData& dungeon, const EnemyTable& enemies, const MagicTable& magics, const AttributeTable& attributes,
			                   const char chestId);
		}
	}
}
