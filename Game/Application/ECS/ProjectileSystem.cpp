#include "stdafx.h"
#include "ProjectileSystem.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/MagicComponents.h"
#include "ECS/MagicFxHelper.h"
#include "Rules/GridCollision.h"
#include <cmath>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** 弾の中心が通れないマス(壁・閉じている扉・範囲外)に入っているか */
				bool IsInBlockedTile(const rules::GridMap& grid, const float x, const float z)
				{
					const int32_t cx = static_cast<int32_t>(std::floor(x / grid.tileSize));
					const int32_t cz = static_cast<int32_t>(std::floor(z / grid.tileSize));
					return grid.IsBlocked(cx, cz);
				}
			}


			void ProjectileSystem::Update()
			{
				if (!IsGameplayActive()) { return; }

				auto&       context = aq::ecs::EntityContext::Get();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();
				if (session == nullptr || !session->dungeon) { return; }

				// 閉じている扉も壁として扱う(弾は扉で消える。02 §4)。
				const rules::GridMap grid = GetBlockingGridMap(*session);
				const float          dt   = aq::Engine::GetDeltaTime();

				aq::ecs::Foreach<ProjectileComponent, aq::ecs::TransformComponent>(
					[&](const aq::ecs::Entity& entity, ProjectileComponent* projectile, aq::ecs::TransformComponent* transform)
					{
						if (projectile->consumed) { return; }

						const float moveX    = projectile->velocityX * dt;
						const float moveZ    = projectile->velocityZ * dt;
						const float moveDist = std::sqrt(moveX * moveX + moveZ * moveZ);

						// 1 フレームの移動量が弾の半径を超えるときは小さく分けて動かし、途中の壁も拾う(すり抜け防止。02 §4)。
						int32_t stepCount = 1;
						if (projectile->radius > 0.0f && moveDist > projectile->radius) {
							stepCount = static_cast<int32_t>(std::ceil(moveDist / projectile->radius));
						}
						const float stepX = moveX / static_cast<float>(stepCount);
						const float stepZ = moveZ / static_cast<float>(stepCount);

						// 撃った位置がすでに壁の中なら(壁に向かって撃ったとき)すぐ消える。
						bool hitWall = IsInBlockedTile(grid, transform->position.x, transform->position.z);
						for (int32_t i = 0; i < stepCount && !hitWall; ++i) {
							const float nextX = transform->position.x + stepX;
							const float nextZ = transform->position.z + stepZ;
							if (IsInBlockedTile(grid, nextX, nextZ)) {
								// 壁のマスに入る手前で止める(このフレームの命中判定には使わない)。
								hitWall = true;
								break;
							}
							transform->position.x = nextX;
							transform->position.z = nextZ;
						}

						projectile->remainingRange -= moveDist;
						if (!hitWall && projectile->remainingRange > 0.0f) { return; }

						// 壁か射程切れ: 消えた印を立て、同時に破棄を積む(System の中で即時に消さない。02 §6)。
						projectile->remainingRange = std::fmax(0.0f, projectile->remainingRange);
						projectile->consumed       = true;
						context.RequestDestroyEntity(entity.GetHandle());
						RequestProjectileHitFx(session->magicTable.get(), projectile->magicIndex, transform->position);
					});
			}
		}
	}
}
