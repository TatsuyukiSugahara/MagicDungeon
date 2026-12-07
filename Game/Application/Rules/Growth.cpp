#include "stdafx.h"
#include "Growth.h"
#include <algorithm>
#include <cmath>


namespace app
{
	namespace md
	{
		namespace rules
		{
			namespace
			{
				/** level を 1〜maxLevel に丸める */
				int32_t ClampLevel(const int32_t level, const GrowthTable& growth)
				{
					return std::max(1, std::min(level, std::max(1, growth.maxLevel)));
				}


				/** その level の表の行(無ければ nullptr) */
				const GrowthTableRow* FindRow(const int32_t level, const GrowthTable& growth)
				{
					for (const GrowthTableRow& row : growth.table)
					{
						if (row.level == level) { return &row; }
					}
					return nullptr;
				}
			}


			int32_t NextExp(const int32_t level, const GrowthTable& growth)
			{
				const int32_t lv = ClampLevel(level, growth);
				const GrowthTableRow* row = FindRow(lv, growth);
				if (row != nullptr && row->nextExp.has_value())
				{
					return static_cast<int32_t>(std::lround(*row->nextExp));
				}
				const double v = static_cast<double>(growth.expA) * std::pow(static_cast<double>(lv), static_cast<double>(growth.expB));
				return static_cast<int32_t>(std::llround(v));
			}


			PlayerStats6 StatsAtLevel(const int32_t level, const GrowthTable& growth)
			{
				const int32_t lv = ClampLevel(level, growth);
				const float n = static_cast<float>(lv - 1);

				PlayerStats6 s;
				s.maxHp     = growth.base.maxHp     + growth.perLevel.maxHp     * n;
				s.maxMp     = growth.base.maxMp     + growth.perLevel.maxMp     * n;
				s.attack    = growth.base.attack    + growth.perLevel.attack    * n;
				s.magic     = growth.base.magic     + growth.perLevel.magic     * n;
				s.defense   = growth.base.defense   + growth.perLevel.defense   * n;
				s.moveSpeed = growth.base.moveSpeed + growth.perLevel.moveSpeed * n;

				if (const GrowthTableRow* row = FindRow(lv, growth))
				{
					if (row->maxHp.has_value())     { s.maxHp     = *row->maxHp; }
					if (row->maxMp.has_value())     { s.maxMp     = *row->maxMp; }
					if (row->attack.has_value())    { s.attack    = *row->attack; }
					if (row->magic.has_value())     { s.magic     = *row->magic; }
					if (row->defense.has_value())   { s.defense   = *row->defense; }
					if (row->moveSpeed.has_value()) { s.moveSpeed = *row->moveSpeed; }
				}
				return s;
			}


			int32_t AddExp(int32_t& level, int32_t& exp, const int32_t gained, const GrowthTable& growth)
			{
				if (gained <= 0) { return 0; }

				const int32_t maxLevel = std::max(1, growth.maxLevel);
				int32_t ups = 0;
				exp += gained;
				while (level < maxLevel)
				{
					const int32_t need = std::max(1, NextExp(level, growth));
					if (exp < need) { break; }
					exp -= need;
					++level;
					++ups;
				}
				if (level >= maxLevel) { exp = 0; }
				return ups;
			}
		}
	}
}
