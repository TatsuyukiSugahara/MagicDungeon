#pragma once
#include "Data/GrowthTable.h"


namespace app
{
	namespace md
	{
		namespace rules
		{
			/**
			 * 回避を始めてから elapsed 秒の時点から dt 秒の間に進む距離 [m](12 §2.1)。
			 * 位置の式 s(t) = 距離 × (1 − (1 − t / 長さ)²) の差なので、フレームの長さによらず合計が DodgeDef::distance になる。
			 * 長さを過ぎた分は 0。
			 */
			float CalcDodgeStep(const DodgeDef& def, const float elapsed, const float dt);

			/** 回避の無敵の間か(始めから DodgeDef::invincible 秒まで。境目は無敵の側) */
			bool IsDodgeInvincible(const DodgeDef& def, const float elapsed);

			/** 攻撃・魔法の入力を覚えておく終わり際か(終わる DODGE_ACTION_BUFFER_START 秒前から) */
			bool IsDodgeActionBufferable(const DodgeDef& def, const float elapsed);
		}
	}
}
