#include "stdafx.h"
#include "PlayerAnimationSystem.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/PlayerComponents.h"
#include "Component/AnimationComponentSystem.h"
#include <cmath>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** これより遅ければ待機 [m/秒] */
				static constexpr float IDLE_SPEED_MAX = 0.1f;

				/** これより遅ければ歩き、以上なら走り [m/秒] */
				static constexpr float WALK_SPEED_MAX = 3.0f;

				/** アニメを切り替えるときのクロスフェードの長さ [秒] */
				static constexpr float ANIM_BLEND_SEC = 0.15f;
			}


			void PlayerAnimationSystem::Update()
			{
				if (!IsGameplayActive()) { return; }

				const uint32_t idleHash = aqHash32(PLAYER_ANIM_IDLE);
				const uint32_t walkHash = aqHash32(PLAYER_ANIM_WALK);
				const uint32_t runHash  = aqHash32(PLAYER_ANIM_RUN);

				// 止まっている間はクリップを切り替えない(エンジンの AnimationSystem も止まる。06 §4)
				aq::ecs::ForeachActive<PlayerComponent, MoverComponent, aq::ecs::AnimationComponent>(
					[idleHash, walkHash, runHash](const aq::ecs::Entity&, PlayerComponent* player, MoverComponent* mover,
					                              aq::ecs::AnimationComponent* animation)
					{
						const float speed = std::sqrt(mover->velocity.x * mover->velocity.x + mover->velocity.z * mover->velocity.z);

						uint32_t nextHash = runHash;
						if (speed < IDLE_SPEED_MAX)      { nextHash = idleHash; }
						else if (speed < WALK_SPEED_MAX) { nextHash = walkHash; }

						// Play は再生位置を先頭に戻すので、切り替わるときだけ呼ぶ。
						if (nextHash == player->currentAnimHash) { return; }
						animation->Play(nextHash, true, ANIM_BLEND_SEC);
						player->currentAnimHash = nextHash;
					});
			}
		}
	}
}
