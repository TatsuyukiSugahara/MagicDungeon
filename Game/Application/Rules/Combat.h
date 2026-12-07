#pragma once
#include <cstdint>


namespace app
{
	namespace md
	{
		namespace rules
		{
			/**
			 * 物理攻撃のダメージ(01 §2.1)= max(1, floor(攻撃力 − 敵の防御力 / 2))。
			 * 例: 攻撃 8・防御 10 → 3、攻撃 8・防御 16 → 1(下限)、攻撃 8・防御 20 → 1。
			 */
			int32_t CalcMeleeDamage(const float attack, const float enemyDefense);

			/**
			 * 魔法のダメージ(01 §2.2)= max(1, floor(magicPower × 魔力 / 10 − 敵の防御力 / 4))。
			 * 相性(0 にする判定)はここでは見ない(P5 の rules::CanDamage)。
			 */
			int32_t CalcMagicDamage(const float magicPower, const float magicStat, const float enemyDefense);

			/**
			 * 敵の攻撃のダメージ(01 §2.3)= max(1, floor(敵の攻撃力 − プレイヤーの防御力 / 2))。
			 */
			int32_t CalcEnemyDamage(const float enemyAttack, const float playerDefense);

			/**
			 * 円と円が重なるか(接しているだけは重なる)。
			 */
			bool IsCircleOverlap(const float ax, const float az, const float aRadius,
			                     const float bx, const float bz, const float bRadius);

			/**
			 * 扇形(中心 cx, cz・向き yaw・半径 range・全幅 angleDeg)と、円(中心 px, pz・半径 targetRadius)が当たるか(02 §4)。
			 * 向きは yaw(Y 軸回り [rad]。0 で +Z、方向ベクトルは (sin yaw, cos yaw))。
			 * 当たる条件: 中心間の距離 ≤ range + targetRadius、かつ(距離 ≤ targetRadius、または
			 * 円の中心への向きと扇の向きの角度差 ≤ angleDeg / 2)。境目(ちょうど等しい)は当たる側。
			 * 円の大きさは距離にだけ効かせ、角度には中心で判定する。
			 */
			bool IsCircleInFan(const float cx, const float cz, const float yaw, const float range, const float angleDeg,
			                   const float px, const float pz, const float targetRadius);
		}
	}
}
