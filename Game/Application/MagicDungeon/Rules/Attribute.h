#pragma once
#include "MagicDungeon/Data/AttributeTable.h"


namespace app
{
	namespace md
	{
		namespace rules
		{
			/**
			 * 相性の判定(01 §3.2)。**判定はここ 1 か所だけ**(CombatSystem はこの関数だけを呼ぶ)。
			 * 敵の属性 enemyAttr に対して、属性 attackAttr の攻撃がダメージを通すか。
			 * 物理攻撃は attackAttr = Attribute::None で呼ぶ。表(table.effective)にあるものだけが true。
			 */
			bool CanDamage(const Attribute enemyAttr, const Attribute attackAttr, const AttributeTable& table);
		}
	}
}
