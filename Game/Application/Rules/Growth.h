#pragma once
#include <cstdint>
#include "Data/GrowthTable.h"


namespace app
{
	namespace md
	{
		namespace rules
		{
			/**
			 * レベル L から L + 1 に上がるのに要る経験値(03 §3。累計ではない)。
			 * 表(table)にそのレベルの nextExp があればそれ、無ければ round(expA × L ^ expB)。
			 * level は 1 以上(範囲外は 1 と maxLevel の間に丸める)。
			 * 例(初期値の式): NextExp(1) = 10、NextExp(2) = 30、NextExp(5) = 131。
			 */
			int32_t NextExp(const int32_t level, const GrowthTable& growth);

			/**
			 * そのレベルのステータス(03 §3、01 §6.2)= base + perLevel × (level − 1)。
			 * 表にそのレベルの行があれば、書いてある項目だけ置き換える(次のレベルは式に戻る。表の値から積み上げない)。
			 * level は 1〜maxLevel に丸める。
			 */
			PlayerStats6 StatsAtLevel(const int32_t level, const GrowthTable& growth);

			/**
			 * 経験値を足し、上がったレベルの数を返す(01 §6.2)。
			 * level と exp は「今のレベル」と「今のレベルで貯めた量」。exp が NextExp(level) 以上なら
			 * レベルを上げて必要量を引き、残りを持ち越す(続けて上がることもある = 一度に複数レベル)。
			 * maxLevel に着いたら exp を 0 にして、それ以上は貯めない。gained が 0 以下なら何もしない。
			 * @return 上がったレベル数(上がらなければ 0)
			 */
			int32_t AddExp(int32_t& level, int32_t& exp, const int32_t gained, const GrowthTable& growth);
		}
	}
}
