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
			                   const float px, const float pz, const float targetRadius, const bool hitWhenOverlapped)
			{
				const float dx   = px - cx;
				const float dz   = pz - cz;
				const float dist = std::sqrt(dx * dx + dz * dz);

				if (dist > range + targetRadius + BOUNDARY_EPSILON) { return false; }

				// 重なっているときは向きに関係なく当たる
				if (hitWhenOverlapped && dist <= targetRadius + BOUNDARY_EPSILON) { return true; }

				// 扇の向きと、円の中心への向きの角度差(0〜π)
				const float fanX  = std::sin(yaw);
				const float fanZ  = std::cos(yaw);
				const float dot   = fanX * dx + fanZ * dz;
				const float cross = fanX * dz - fanZ * dx;
				const float diff  = std::atan2(std::fabs(cross), dot);

				const float halfRad = angleDeg * 0.5f * PI / 180.0f;
				return diff <= halfRad + BOUNDARY_EPSILON;
			}


			bool IsCircleInBeam(const float cx, const float cz, const float yaw, const float length, const float width,
			                    const float px, const float pz, const float targetRadius)
			{
				const float dx      = px - cx;
				const float dz      = pz - cz;
				const float dirX    = std::sin(yaw);
				const float dirZ    = std::cos(yaw);
				const float forward = dx * dirX + dz * dirZ;
				const float side    = std::fabs(dx * dirZ - dz * dirX);

				// 長方形の中で円の中心に一番近い点との距離
				const float overForward = forward - std::clamp(forward, 0.0f, length);
				const float overSide    = std::fmax(0.0f, side - width * 0.5f);
				const float reach       = targetRadius + BOUNDARY_EPSILON;
				return overForward * overForward + overSide * overSide <= reach * reach;
			}


			int32_t PickAttack(const float* weights, const int32_t count, const int32_t last, const int32_t repeat, const float random01)
			{
				static constexpr int32_t REPEAT_MAX = 2;
				const int32_t excluded = (count > 1 && repeat >= REPEAT_MAX) ? last : -1;

				float total = 0.0f;
				for (int32_t i = 0; i < count; ++i) {
					if (i != excluded) { total += weights[i]; }
				}

				float   rest   = random01 * total;
				int32_t picked = 0;
				for (int32_t i = 0; i < count; ++i) {
					if (i == excluded) { continue; }
					picked = i;   // 誤差で最後まで残ったときは、選べる最後の攻撃にする
					if (rest < weights[i]) { break; }
					rest -= weights[i];
				}
				return picked;
			}
		}
	}
}
