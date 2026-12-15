#pragma once
#include "Types.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * 宝箱のふた(09 §11.2)。開いた宝箱(ChestComponent::opened)のふたを、蝶番(ふたのエンティティの原点)を軸に
			 * X 軸まわりに 0 → LID_OPEN_DEG まで LID_OPEN_SECONDS で回す(角度 = LID_OPEN_DEG × smoothstep(0, LID_OPEN_SECONDS, t))。
			 * ふたは lidHandle を IsValid で確かめてから触る。InteractSystem の後、HierarcicalTransformSystem の前に動かす
			 */
			class ChestLidSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;

				/** 一時停止(PAUSE_GAMEPLAY)の間は Update を呼ばない(06 §3。止まっている間はふたも止める) */
				aq::ecs::GroupMask GetGroupBits() const override { return group::GAMEPLAY; }
			};
		}
	}
}
