#include "stdafx.h"
#include "EnemyAnimationSystem.h"
#include "ECS/CombatComponents.h"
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
				/** これより遅ければ待機 [m/秒](EnemyAISystem の歩きの判定と同じ値。09 §14.3) */
				static constexpr float IDLE_SPEED_MAX = 0.1f;

				/** 待機・移動を切り替えるときのクロスフェード [秒] */
				static constexpr float ANIM_BLEND_SEC = 0.15f;

				/** 攻撃のアニメへ切り替えるときのクロスフェード [秒](溜めが遅れないよう短く) */
				static constexpr float ATTACK_BLEND_SEC = 0.08f;

				/** 攻撃のアニメの打ち切りの上限 [秒](クリップが読めないと IsPlaying が true のままになるため。09 §14.3) */
				static constexpr float ENEMY_ATTACK_ANIM_MAX_SEC = 3.0f;


				/** 登録名のハッシュから、ログに出す名前を返す */
				const char* GetAnimName(const uint32_t hash)
				{
					if (hash == aqHash32(ENEMY_ANIM_ATTACK)) { return "attack"; }
					if (hash == aqHash32(ENEMY_ANIM_MOVE))   { return "move"; }
					return "idle";
				}
			}


			void EnemyAnimationSystem::Update()
			{
				if (!IsGameplayActive()) { return; }

				const auto* session = aq::ecs::EntityContext::Get().GetSingletonComponent<const DungeonSessionComponent>();
				if (session == nullptr || !session->enemyTable) { return; }
				const EnemyTable& enemyTable = *session->enemyTable;

				static constexpr uint32_t IDLE_HASH   = aqHash32(ENEMY_ANIM_IDLE);
				static constexpr uint32_t MOVE_HASH   = aqHash32(ENEMY_ANIM_MOVE);
				static constexpr uint32_t ATTACK_HASH = aqHash32(ENEMY_ANIM_ATTACK);

				// 止まっている敵(ヒットストップ)はクリップを切り替えない(エンジンの AnimationSystem も止まる。06 §4)
				const float dt = aq::Engine::GetDeltaTime();
				aq::ecs::ForeachActive<EnemyComponent, MoverComponent, aq::ecs::AnimationComponent, aq::ecs::SkeletalMeshComponent>(
					[&](const aq::ecs::Entity&, EnemyComponent* enemy, MoverComponent* mover, aq::ecs::AnimationComponent* animation, aq::ecs::SkeletalMeshComponent* skeletalMesh)
					{
						if (enemy->defIndex < 0 || enemy->defIndex >= static_cast<int32_t>(enemyTable.enemies.size())) { return; }
						const EnemyDef& def = enemyTable.enemies[static_cast<uint32_t>(enemy->defIndex)];

						const EnemyState state     = enemy->state;
						const EnemyState lastState = enemy->lastAnimState;
						enemy->lastAnimState = state;

						// 倒れたら今の姿勢で止める(縮みの間に動かない。混ぜの途中だった分だけは動く。09 §14.3)
						if (state == EnemyState::Defeated) {
							if (lastState != EnemyState::Defeated) { animation->Stop(); }
							return;
						}

						// 流れる模様を進める(倒れた敵は上で抜けるので進まない。攻撃のアニメ中も流す。09 §14.8)
						if (def.model.pattern.enabled) {
							const auto& flow = def.model.pattern.flow;
							enemy->patternOffset.x += flow[0] * dt;
							enemy->patternOffset.y += flow[1] * dt;
							enemy->patternOffset.z += flow[2] * dt;
							skeletalMesh->GetSkeletalMesh()->SetPatternOffset(enemy->patternOffset);
						}

						// 攻撃のアニメは終わりまで流す(追跡へ戻って動き出しても打ち切らない)。ひるんだら打ち切る
						if (enemy->attackAnimPlaying) {
							enemy->attackAnimElapsed += dt;
							const bool finished = !animation->IsPlaying() || enemy->attackAnimElapsed >= ENEMY_ATTACK_ANIM_MAX_SEC;
							if (!finished && state != EnemyState::Stagger) { return; }
							enemy->attackAnimPlaying = false;
						}

						// 予備動作に入った瞬間に攻撃を 1 回(体当たりの一番前が、予備動作の終わり = 当たりの瞬間に来るよう作ってある)
						if (state == EnemyState::Windup && lastState != EnemyState::Windup && !def.model.animAttack.empty()) {
							animation->Play(ATTACK_HASH, false, ATTACK_BLEND_SEC);
							enemy->currentAnimHash   = ATTACK_HASH;
							enemy->attackAnimPlaying = true;
							enemy->attackAnimElapsed = 0.0f;
							aq::StartupMarkf("[md] enemy-anim: %s#%d anim=attack", def.id.c_str(), enemy->enemyIndex);
							return;
						}

						const float speed    = std::sqrt(mover->velocity.x * mover->velocity.x + mover->velocity.z * mover->velocity.z);
						const uint32_t next  = (state == EnemyState::Stagger || speed < IDLE_SPEED_MAX) ? IDLE_HASH : MOVE_HASH;

						// Play は再生位置を先頭に戻すので、切り替わるときだけ呼ぶ。
						if (next == enemy->currentAnimHash) { return; }
						animation->Play(next, true, ANIM_BLEND_SEC);
						enemy->currentAnimHash = next;
						aq::StartupMarkf("[md] enemy-anim: %s#%d anim=%s", def.id.c_str(), enemy->enemyIndex, GetAnimName(next));
					});
			}
		}
	}
}
