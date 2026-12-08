#pragma once
#include "Types.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #4 Mover の速度で動かし、マス目で押し戻す(02 §4・§6)。敵どうしは重ならないよう押し合う。
			 * プレイヤーのマスが変わったら、自動確認用のログを出す
			 */
			class MovementSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;

				/** 一時停止(PAUSE_GAMEPLAY)の間は Update を呼ばない(06 §3。止まっている間にする仕事が無い System) */
				aq::ecs::GroupMask GetGroupBits() const override { return group::GAMEPLAY; }
			};
		}
	}
}
