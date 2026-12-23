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
			/** 回避のアニメ(12 §3)。前(進む向き)へ抜ける物と、後ろへ下がる物 */
			static constexpr const char* PLAYER_ANIM_DODGE    = "dodge";
			static constexpr const char* PLAYER_ANIM_BACKSTEP = "backstep";

			/** 唱えてから放つまでのアニメ(14 §5)。2 段階目と極大魔法 */
			static constexpr const char* PLAYER_ANIM_CAST_MID   = "castmid";
			static constexpr const char* PLAYER_ANIM_CAST_GRAND = "castgrand";

			/** 開始の演出で極大魔法を撃つ(TitleIntro だけが流す。13) */
			static constexpr const char* PLAYER_ANIM_GRAND_CAST = "grandcast";




			/**
			 * #12 速さに応じて待機 / 歩き / 走りを切り替える(02 §6)。通常攻撃・魔法は停止中に全身、移動中に上半身だけで流す。
			 * 回避(12)は全身で 1 回流し、技のアニメより優先する。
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
