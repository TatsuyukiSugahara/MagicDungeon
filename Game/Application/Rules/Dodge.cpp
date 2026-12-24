#include "stdafx.h"
#include "Dodge.h"
#include <algorithm>


namespace app
{
	namespace md
	{
		namespace rules
		{
			namespace
			{
				/** 終わる何秒前から、攻撃・魔法の入力を覚えておくか */
				static constexpr float DODGE_ACTION_BUFFER_START = 0.12f;

				/** 境目(ちょうど等しい)を float の誤差で外さないための余裕 */
				static constexpr float BOUNDARY_EPSILON = 1.0e-5f;


				/** 始めてから t 秒までに進んだ距離の割合 [0,1] */
				float DodgeProgress(const DodgeDef& def, const float t)
				{
					const float rest = 1.0f - std::clamp(t / def.duration, 0.0f, 1.0f);
					return 1.0f - rest * rest;
				}
			}


			float CalcDodgeStep(const DodgeDef& def, const float elapsed, const float dt)
			{
				return def.distance * (DodgeProgress(def, elapsed + dt) - DodgeProgress(def, elapsed));
			}


			bool IsDodgeInvincible(const DodgeDef& def, const float elapsed)
			{
				return elapsed >= 0.0f && elapsed <= def.invincible + BOUNDARY_EPSILON;
			}


			bool IsJustDodge(const DodgeDef& def, const float elapsed, const bool alreadyDone, const bool hitNow, const bool hitAtStart)
			{
				if (alreadyDone || !(hitNow || hitAtStart)) { return false; }
				return elapsed >= 0.0f && elapsed <= def.justWindow + BOUNDARY_EPSILON;
			}


			bool IsDodgeActionBufferable(const DodgeDef& def, const float elapsed)
			{
				return elapsed + BOUNDARY_EPSILON >= def.duration - DODGE_ACTION_BUFFER_START;
			}
		}
	}
}
