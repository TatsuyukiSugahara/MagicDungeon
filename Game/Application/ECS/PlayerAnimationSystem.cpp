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

				/** 通常攻撃・魔法のアニメへ切り替えるときのクロスフェード [秒](振りが遅れないよう短く) */
				static constexpr float ACTION_BLEND_SEC = 0.05f;

				/** 回避のアニメへ切り替えるときのクロスフェード [秒] */
				static constexpr float DODGE_BLEND_SEC = 0.04f;

				/** 上半身だけに攻撃・魔法を重ねるときのマスクとフェード [秒](09 §12.2) */
				static constexpr const char* ACTION_LAYER_ROOT_BONE = "Spine";
				static constexpr float ACTION_LAYER_BLEND_SEC = 0.08f;
			}


			void PlayerAnimationSystem::Update()
			{
				if (!IsGameplayActive()) { return; }

				static constexpr uint32_t IDLE_HASH   = aqHash32(PLAYER_ANIM_IDLE);
				static constexpr uint32_t WALK_HASH   = aqHash32(PLAYER_ANIM_WALK);
				static constexpr uint32_t RUN_HASH    = aqHash32(PLAYER_ANIM_RUN);
				static constexpr uint32_t ATTACK_HASH = aqHash32(PLAYER_ANIM_ATTACK);
				static constexpr uint32_t DODGE_HASH    = aqHash32(PLAYER_ANIM_DODGE);
				static constexpr uint32_t BACKSTEP_HASH = aqHash32(PLAYER_ANIM_BACKSTEP);

				// 止まっている間はクリップを切り替えない(エンジンの AnimationSystem も止まる。06 §4)
				const float dt = aq::Engine::GetDeltaTime();
				aq::ecs::ForeachActive<PlayerComponent, MoverComponent, DodgeComponent, aq::ecs::AnimationComponent>(
					[dt](const aq::ecs::Entity&, PlayerComponent* player, MoverComponent* mover, DodgeComponent* dodge,
					   aq::ecs::AnimationComponent* animation)
					{
						// 回避。途中の技は打ち切る(判定は押したフレームに済んでいる)。
						if (dodge->animRequested) {
							dodge->animRequested        = false;
							player->actionAnimHash      = 0;
							player->actionAnimTime      = 0.0f;
							player->actionAnimRequested = false;

							const uint32_t dodgeHash = dodge->back ? BACKSTEP_HASH : DODGE_HASH;
							animation->StopLayer(DODGE_BLEND_SEC);
							animation->Play(dodgeHash, false, DODGE_BLEND_SEC);
							player->currentAnimHash = dodgeHash;
						}
						if (dodge->IsActive()) { return; }

						const float speed = std::sqrt(mover->velocity.x * mover->velocity.x + mover->velocity.z * mover->velocity.z);
						const bool moving = speed >= IDLE_SPEED_MAX;

						if (player->actionAnimTime > 0.0f) {
							const uint32_t actionHash = player->actionAnimHash;
							const char* actionName = (actionHash == ATTACK_HASH) ? PLAYER_ANIM_ATTACK : PLAYER_ANIM_CAST;
							if (player->actionAnimRequested) {
								player->actionAnimRequested = false;
								if (moving) {
									animation->PlayLayer(actionHash, ACTION_LAYER_ROOT_BONE, ACTION_LAYER_BLEND_SEC);
								} else {
									// 古い技のレイヤーは全身のクロスフェードと同じ長さで抜く(即座に外すと腕が跳ねる。エンジンの A2)。
									animation->StopLayer(ACTION_BLEND_SEC);
									animation->Play(actionHash, false, ACTION_BLEND_SEC);
									player->currentAnimHash = actionHash;
								}
								aq::StartupMarkf("[md] anim: action=%s layer=%d", actionName, moving ? 1 : 0);
							} else if (moving) {
								// 土台を切り替える前に、全身で流していた技の再生時刻を取る。
								const float startTime = animation->GetCurrentTime();
								animation->PlayLayer(actionHash, ACTION_LAYER_ROOT_BONE, ACTION_LAYER_BLEND_SEC, startTime);
								aq::StartupMarkf("[md] anim: action=%s to-layer start=%.4f", actionName, static_cast<double>(startTime));
							}

							// 全身の技だけが土台を占有し、レイヤーはエンジン側でクリップの終わりまで進む。
							if (!moving) {
								player->actionAnimTime -= dt;
								if (player->actionAnimTime > 0.0f) { return; }
							}
							player->actionAnimHash = 0;
							player->actionAnimTime = 0.0f;
						}

						// 回避のあと動かなければ、止まりの姿勢まで流し切る。
						const bool dodgePlaying = (player->currentAnimHash == DODGE_HASH || player->currentAnimHash == BACKSTEP_HASH) && animation->IsPlaying();
						if (!moving && dodgePlaying) { return; }

						uint32_t nextHash = RUN_HASH;
						if (!moving)                    { nextHash = IDLE_HASH; }
						else if (speed < WALK_SPEED_MAX) { nextHash = WALK_HASH; }

						// Play は再生位置を先頭に戻すので、切り替わるときだけ呼ぶ。
						if (nextHash == player->currentAnimHash) { return; }
						animation->Play(nextHash, true, ANIM_BLEND_SEC);
						player->currentAnimHash = nextHash;
					});
			}
		}
	}
}
