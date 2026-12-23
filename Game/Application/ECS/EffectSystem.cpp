#include "stdafx.h"
#include "EffectSystem.h"
#include "Component/DecalComponent.h"
#include "Component/ParticleComponentSystem.h"
#include "ECS/CombatComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/MagicComponents.h"
#include "ECS/MagicFxHelper.h"
#include "ECS/PlayerComponents.h"
#include <algorithm>
#include <vector>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** 壁の痕(07 §11)を同時に残す数。デカールは 1 枚ごとに全画面を 1 回描くので、増やすと重くなる */
				static constexpr uint32_t MARK_MAX_COUNT = 12;

				/** 壁の痕が付くまでの時間と、消えていく時間 [秒] */
				static constexpr float MARK_FADE_IN  = 0.06f;
				static constexpr float MARK_FADE_OUT = 1.5f;


				/** magicIndex から魔法の ID を引く(ログ用。引けなければ "?") */
				const char* GetMagicId(const DungeonSessionComponent* session, const int32_t magicIndex)
				{
					if (session == nullptr || !session->magicTable) { return "?"; }
					if (magicIndex < 0 || magicIndex >= static_cast<int32_t>(session->magicTable->magics.size())) { return "?"; }
					return session->magicTable->magics[static_cast<uint32_t>(magicIndex)].id.c_str();
				}


				/** 予備動作・詠唱の間だけ出す演出で、その持ち主が止まっているか */
				bool IsWaitingOwner(const EffectComponent& effect)
				{
					return (effect.ownerMustWindup || effect.ownerMustCast) && aq::ecs::EntityContext::Get().IsFrozen(effect.owner);
				}


				/** 壁の痕の片付けと濃さ(07 §11)。寿命を減らすのは、ほかの演出と同じ所。残っている痕の数を返す */
				int32_t UpdateWallMarks(const DungeonSessionComponent* session, const float dt)
				{
					if (session == nullptr || !session->dungeon) { return 0; }
					auto&                context = aq::ecs::EntityContext::Get();
					const rules::GridMap grid    = GetBlockingGridMap(*session);

					// まだ消え始めていない痕の番号。上限を超えたぶんの古い番号を消し始める。
					std::vector<uint32_t> serials;
					aq::ecs::Foreach<WallMarkComponent, EffectComponent>(
						[&serials](const aq::ecs::Entity&, WallMarkComponent* mark, EffectComponent* effect)
						{
							if (effect->remaining > MARK_FADE_OUT) { serials.push_back(mark->serial); }
						});
					uint32_t oldestKept = 0;
					int32_t  count      = 0;
					if (serials.size() > MARK_MAX_COUNT) {
						std::sort(serials.begin(), serials.end());
						oldestKept = serials[serials.size() - MARK_MAX_COUNT];
					}

					aq::ecs::Foreach<WallMarkComponent, EffectComponent, aq::ecs::DecalComponent>(
						[&](const aq::ecs::Entity& entity, WallMarkComponent* mark, EffectComponent* effect, aq::ecs::DecalComponent* decal)
						{
							if (effect->destroyRequested) { return; }
							if (!grid.IsBlocked(mark->cellX, mark->cellZ)) {
								effect->destroyRequested = true;
								decal->SetOpacity(0.0f);
								context.RequestDestroyEntity(entity.GetHandle());
								return;
							}
							if (mark->serial < oldestKept) { effect->remaining = std::min(effect->remaining, MARK_FADE_OUT); }

							++count;
							mark->age += dt;
							const float in  = std::clamp(mark->age / MARK_FADE_IN, 0.0f, 1.0f);
							const float out = std::clamp(effect->remaining / MARK_FADE_OUT, 0.0f, 1.0f);
							decal->SetOpacity(in * out);
						});
					return count;
				}
			}


			void EffectSystem::Update()
			{
				auto&       context = aq::ecs::EntityContext::Get();
				const float dt      = aq::Engine::GetDeltaTime();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();

				// 魔法メニュー中(一時停止で、結果がまだ出ていない)だけ寿命を止める。結果が出たあとは進めて、残った演出を消す。
				const bool menuPaused = IsMenuPaused();
				const bool active     = IsGameplayActive();

				// 1. 寿命。破棄は遅延コマンドで積む(System の中で即時に消さない。02 §6)。
				if (!menuPaused) {
					aq::ecs::Foreach<EffectComponent>([&context, dt](const aq::ecs::Entity& entity, EffectComponent* effect)
						{
							if (effect->destroyRequested) { return; }

							// 持ち主の予備動作の間だけ出す演出(08 §2.3): 持ち主が消えた・予備動作でなくなったら破棄する。
							if (effect->ownerMustWindup) {
								const auto* enemy = context.IsValid(effect->owner) ? context.GetComponent<EnemyComponent>(effect->owner) : nullptr;
								if (enemy == nullptr || enemy->state != EnemyState::Windup) {
									effect->destroyRequested = true;
									context.RequestDestroyEntity(entity.GetHandle());
									return;
								}
							}

							// 詠唱の間だけ出す演出(14 §3.1): 放った・やめたら破棄する。
							if (effect->ownerMustCast) {
								const auto* cast = context.IsValid(effect->owner) ? context.GetComponent<MagicCastComponent>(effect->owner) : nullptr;
								if (cast == nullptr || !cast->IsCasting()) {
									effect->destroyRequested = true;
									context.RequestDestroyEntity(entity.GetHandle());
									return;
								}
							}

							// 予備動作が止まっている間は、寿命も止める(12 §2.3)。
							if (IsWaitingOwner(*effect)) { return; }

							effect->remaining -= dt;
							if (effect->remaining > 0.0f) { return; }

							effect->remaining        = 0.0f;
							effect->destroyRequested = true;
							context.RequestDestroyEntity(entity.GetHandle());
						});
				}

				// 1b. 持ち主に付いて動く演出(12 §3)。出し終わった粒はワールドに残るので、尾になる。
				aq::ecs::Foreach<EffectComponent, aq::ecs::TransformComponent>(
					[&context](const aq::ecs::Entity&, EffectComponent* effect, aq::ecs::TransformComponent* transform)
					{
						if (!effect->followOwner || !context.IsValid(effect->owner)) { return; }
						const auto* owner = context.GetComponent<aq::ecs::TransformComponent>(effect->owner);
						if (owner == nullptr) { return; }
						transform->position.x = owner->position.x;
						transform->position.z = owner->position.z;
					});

				// 1c. 壁の痕(07 §11): 開いた扉に付いた痕を消し、多すぎれば古いものから消し始め、濃さを書く。
				if (!menuPaused) {
					const int32_t markCount = UpdateWallMarks(session, dt);
					if (markCount != lastMarkCount_) {
						lastMarkCount_ = markCount;
						aq::StartupMarkf("[md] mark: count n=%d", markCount);   // 自動確認用。書式は固定(07 §11)
					}
				}

				// 2. パーティクル: ゲームが動いていない間と、持ち主の予備動作が止まっている間は止める(粒子の更新も新規放出も止まる。弾の位置に塊ができない)。
				int32_t emitterCount = 0;
				aq::ecs::Foreach<aq::ecs::ParticleEmitterComponent>([&](const aq::ecs::Entity& entity, aq::ecs::ParticleEmitterComponent* emitter)
					{
						const auto* effect = entity.GetComponent<EffectComponent>();
						emitter->SetPlaying(active && (effect == nullptr || !IsWaitingOwner(*effect)));
						++emitterCount;
					});

				// 3. ログ: 粒子が初めて 1 以上になり、描画のシェーダも読めているとき(自動確認用。書式は固定。06 §5.1)。
				int32_t effectCount = 0;
				aq::ecs::Foreach<EffectComponent, aq::ecs::ParticleEmitterComponent>(
					[&](const aq::ecs::Entity&, EffectComponent* effect, aq::ecs::ParticleEmitterComponent* emitter)
					{
						++effectCount;
						if (effect->aliveLogged || emitter->GetAliveCount() == 0 || !emitter->ShadersReady()) { return; }
						effect->aliveLogged = true;
						aq::StartupMarkf("[md] fx: alive kind=%s src=%s particles=%u shaders=%d", GetFxKindName(effect->kind),
						                 effect->label, emitter->GetAliveCount(), emitter->ShadersReady() ? 1 : 0);
					});
				aq::ecs::Foreach<ProjectileComponent, aq::ecs::ParticleEmitterComponent>(
					[&](const aq::ecs::Entity&, ProjectileComponent* projectile, aq::ecs::ParticleEmitterComponent* emitter)
					{
						if (projectile->fxAliveLogged || emitter->GetAliveCount() == 0 || !emitter->ShadersReady()) { return; }
						projectile->fxAliveLogged = true;
						aq::StartupMarkf("[md] fx: alive kind=body src=%s particles=%u shaders=%d",
						                 GetMagicId(session, projectile->magicIndex), emitter->GetAliveCount(), emitter->ShadersReady() ? 1 : 0);
					});

				// 4. 演出とエミッタの数が変わったとき(破棄漏れの確認用)。
				if (effectCount != lastEffectCount_ || emitterCount != lastEmitterCount_) {
					lastEffectCount_  = effectCount;
					lastEmitterCount_ = emitterCount;
					aq::StartupMarkf("[md] fx: count effects=%d emitters=%d", effectCount, emitterCount);
				}
			}
		}
	}
}
