#pragma once
#include "Types.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #12b モデルのある敵(03 §5.2)のアニメを、状態と速さで待機 / 移動 / 攻撃に切り替える(09 §14.3)。
			 * ひるみ・止まっている → 待機、動いている → 移動、予備動作に入った瞬間 → 攻撃を 1 回(終わりまで流し、ひるんだら打ち切る)。
			 * 倒れたら今の姿勢で止める。箱の敵(AnimationComponent を持たない)は回らない
			 */
			class EnemyAnimationSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;

				/** 一時停止(PAUSE_GAMEPLAY)の間は Update を呼ばない(06 §3。止まっている間にする仕事が無い System) */
				aq::ecs::GroupMask GetGroupBits() const override { return group::GAMEPLAY; }
			};
		}
	}
}
