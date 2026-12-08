#pragma once
#include "Types.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #9 階段で調べた印(InteractSystem が立てる InteractComponent)があり、HP が 1 以上なら結果を Cleared にする(02 §6)
			 */
			class StairsSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;

				/** 一時停止(PAUSE_GAMEPLAY)の間は Update を呼ばない(06 §3。止まっている間にする仕事が無い System) */
				aq::ecs::GroupMask GetGroupBits() const override { return group::GAMEPLAY; }
			};
		}
	}
}
