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
			/** 通常攻撃・魔法を撃つときに 1 回だけ流すアニメ */
			static constexpr const char* PLAYER_ANIM_ATTACK = "attack";
			static constexpr const char* PLAYER_ANIM_CAST   = "cast";




			/**
			 * #12 速さに応じて待機 / 歩き / 走りを切り替える(02 §6)。通常攻撃・魔法は停止中に全身、移動中に上半身だけで流す。
			 * 全身のアニメの途中で移動を始めた場合は、再生時刻を保って上半身のレイヤーへ移す(09 §12)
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
