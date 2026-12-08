#pragma once
#include "Types.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/** 主人公のアニメの登録名(AnimationComponent::AddAnimation と Play に渡す) */
			static constexpr const char* PLAYER_ANIM_IDLE = "idle";
			static constexpr const char* PLAYER_ANIM_WALK = "walk";
			static constexpr const char* PLAYER_ANIM_RUN  = "run";




			/**
			 * #12 速さに応じて待機 / 歩き / 走りを切り替える(02 §6)
			 */
			class PlayerAnimationSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;

				/** 一時停止(PAUSE_GAMEPLAY)の間は Update を呼ばない(06 §3。止まっている間にする仕事が無い System) */
				aq::ecs::GroupMask GetGroupBits() const override { return group::GAMEPLAY; }
			};
		}
	}
}
