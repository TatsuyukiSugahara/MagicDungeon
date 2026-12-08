#pragma once
#include "Types.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #10 扉(02 §6)。扉ごとに、開く条件の部屋の敵(倒れた印の無いもの)が 0 になったら開く
			 * (部屋に最初から敵がいなければ最初のフレームで開く)。開いたら箱を床の下へ沈め、DoorGridComponent の
			 * そのマスを通れるようにし、通知「どこかで扉が開いた」を積み、扉 ID ごとに 1 回ログを出す。
			 * MovementSystem より後に動くので、移動は前フレームの扉の状態を読む(02 §4)
			 */
			class DoorSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;

				/** 一時停止(PAUSE_GAMEPLAY)の間は Update を呼ばない(06 §3。止まっている間にする仕事が無い System) */
				aq::ecs::GroupMask GetGroupBits() const override { return group::GAMEPLAY; }
			};
		}
	}
}
