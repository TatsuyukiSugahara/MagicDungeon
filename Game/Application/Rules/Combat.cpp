#include "stdafx.h"
#include "Combat.h"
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
				/** 境目(ちょうど等しい)を float の誤差で外さないための余裕 */
				static constexpr float BOUNDARY_EPSILON = 1.0e-5f;

				static constexpr float PI = 3.14159265358979323846f;


				/** 小数を切り捨てて、下限 1 を掛けたダメージにする */
				int32_t ToDamage(const float value)
				{
					return std::max(1, static_cast<int32_t>(std::floor(value)));
				}
			}


			int32_t CalcMeleeDamage(const float attack, const float enemyDefense)
			{
				return ToDamage(attack - enemyDefense / 2.0f);
			}


			int32_t CalcMagicDamage(const float magicPower, const float magicStat, const float enemyDefense)
			{
				return ToDamage(magicPower * magicStat / 10.0f - enemyDefense / 4.0f);
			}


			int32_t CalcEnemyDamage(const float enemyAttack, const float playerDefense)
			{
				return ToDamage(enemyAttack - playerDefense / 2.0f);
			}


			bool IsCircleOverlap(const float ax, const float az, const float aRadius,
			                     const float bx, const float bz, const float bRadius)
			{
				const float dx  = bx - ax;
				const float dz  = bz - az;
				const float sum = aRadius + bRadius;
				return dx * dx + dz * dz <= sum * sum + BOUNDARY_EPSILON * sum;
			}


			bool IsCircleInFan(const float cx, const float cz, const float yaw, const float range, const float angleDeg,
			                   const float px, const float pz, const float targetRadius)
			{
				const float dx   = px - cx;
				const float dz   = pz - cz;
				const float dist = std::sqrt(dx * dx + dz * dz);

				if (dist > range + targetRadius + BOUNDARY_EPSILON) { return false; }

				// 重なっているときは向きに関係なく当たる
				if (dist <= targetRadius + BOUNDARY_EPSILON) { return true; }

				// 扇の向きと、円の中心への向きの角度差(0〜π)
				const float fanX  = std::sin(yaw);
				const float fanZ  = std::cos(yaw);
				const float dot   = fanX * dx + fanZ * dz;
				const float cross = fanX * dz - fanZ * dx;
				const float diff  = std::atan2(std::fabs(cross), dot);

				const float halfRad = angleDeg * 0.5f * PI / 180.0f;
				return diff <= halfRad + BOUNDARY_EPSILON;
			}
		}
	}
}
