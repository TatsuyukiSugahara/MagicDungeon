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

			/**
			 * 敵の攻撃が出たフレームに、ジャスト回避が成立するか(12 §2.3)。
			 * 範囲は、今の位置(hitNow)か、回避を出した位置(hitAtStart)のどちらかが入っていればよい(外へ逃げ切った回避も成立させる)。
			 * alreadyDone はこの回避でもう成立したか。成立は 1 回の回避で 1 回だけ。境目の justWindow 秒ちょうどは成立の側
			 */
			bool IsJustDodge(const DodgeDef& def, const float elapsed, const bool alreadyDone, const bool hitNow, const bool hitAtStart);

			/** 攻撃・魔法の入力を覚えておく終わり際か(終わる DODGE_ACTION_BUFFER_START 秒前から) */
			bool IsDodgeActionBufferable(const DodgeDef& def, const float elapsed);
		}
	}
}
