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


				/** 壁の中から始まった弾のとき、当たった面を探すために戻る距離 [m](弾を出す位置は主人公の 0.6m 前) */
				static constexpr float WALL_TRACE_BACK = 0.7f;

				/** 爆発の中心を壁の面から離す距離 [m](面の上だと、壁の中のマスと判定される) */
				static constexpr float BLAST_WALL_GAP = 0.05f;


				/** 弾が当たった壁の面を探す。壁の手前にいればそこから、壁の中にいれば来た方へ戻った所から、進む向きへ線を飛ばす */
				rules::GridRayHit FindHitWall(const rules::GridMap& grid, const ProjectileComponent& projectile, const float x, const float z)
				{
					const float speed = std::sqrt(projectile.velocityX * projectile.velocityX + projectile.velocityZ * projectile.velocityZ);
					if (speed <= 0.0f) { return {}; }

					const float back = IsInBlockedTile(grid, x, z) ? WALL_TRACE_BACK : 0.0f;
					return rules::RaycastGrid(grid, x - projectile.velocityX / speed * back, z - projectile.velocityZ / speed * back,
					                          projectile.velocityX, projectile.velocityZ, projectile.radius + back);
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
						const rules::GridRayHit wall = hitWall ? FindHitWall(grid, *projectile, transform->position.x, transform->position.z) : rules::GridRayHit();

						// 当たった壁に痕を残す(07 §11)。射程切れでは残さない。
						const int32_t magicIndex = projectile->magicIndex;
						if (hitWall && session->magicTable && magicIndex >= 0 && magicIndex < static_cast<int32_t>(session->magicTable->magics.size())) {
							RequestWallMark(session->magicTable->magics[static_cast<uint32_t>(magicIndex)],
							                wall, transform->position.y, 0.0f);
						}

						// 爆発する弾(14 §3.2)。ダメージは同じフレームの CombatSystem が決める。中心が壁の中なら、壁の手前へ戻す。
						if (projectile->blast > 0.0f) {
							projectile->blastPending = true;
							projectile->blastCause   = hitWall ? "Wall" : "Range";
							if (IsInBlockedTile(grid, transform->position.x, transform->position.z)) {
								const auto* player = context.IsValid(session->playerHandle) ? context.GetComponent<aq::ecs::TransformComponent>(session->playerHandle) : nullptr;
								if (wall.hit) {
									transform->position.x = wall.x + wall.normalX * BLAST_WALL_GAP;
									transform->position.z = wall.z + wall.normalZ * BLAST_WALL_GAP;
								} else if (player != nullptr) {
									transform->position.x = player->position.x;
									transform->position.z = player->position.z;
								}
							}
						}
					});
			}
		}
	}
}
