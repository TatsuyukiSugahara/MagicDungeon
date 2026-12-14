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
			/** 通常攻撃・魔法を撃つときに 1 回だけ流すアニメ(登録したモデルだけ。PlayerComponent::hasActionAnims) */
			static constexpr const char* PLAYER_ANIM_ATTACK = "attack";
			static constexpr const char* PLAYER_ANIM_CAST   = "cast";




			/**
			 * #12 速さに応じて待機 / 歩き / 走りを切り替える(02 §6)。通常攻撃・魔法のアニメ(PlayerComponent::actionAnimHash)が
			 * 残っている間はそれを 1 回流し、終わったら速さによる切り替えに戻る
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
