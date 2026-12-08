#pragma once
#include "Types.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #6 全員の AttackIntent と、消えていない弾の命中を集めてダメージを決める(02 §6)。
			 * 相性は出口の 1 か所で rules::CanDamage を呼んで決め、合わなければダメージ 0(「無効」を出し、ひるみは与える)。
			 * HP を減らし、ひるみ・無敵を付け、頭上の文字を出す(作成の遅延コマンド)。命中した弾 → 消えた印 + 破棄。
			 * 撃破 → 倒れた印 + 破棄の遅延コマンド + 撃破数 + 経験値(rules::AddExp)。レベルが上がったら
			 * ステータスを計算し直し、通知を積む(P3)。読んだ AttackIntent は「なし」に戻す
			 */
			class CombatSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;

				/** 一時停止(PAUSE_GAMEPLAY)の間は Update を呼ばない(06 §3。止まっている間にする仕事が無い System) */
				aq::ecs::GroupMask GetGroupBits() const override { return group::GAMEPLAY; }
			};
		}
	}
}
