#include "stdafx.h"
#include "Attribute.h"


namespace app
{
	namespace md
	{
		namespace rules
		{
			bool CanDamage(const Attribute enemyAttr, const Attribute attackAttr, const AttributeTable& table)
			{
				const int e = static_cast<int>(enemyAttr);
				const int a = static_cast<int>(attackAttr);
				if (e < 0 || e >= ATTRIBUTE_COUNT || a < 0 || a >= ATTRIBUTE_COUNT) { return false; }
				return table.effective[e][a];
			}
		}
	}
}
