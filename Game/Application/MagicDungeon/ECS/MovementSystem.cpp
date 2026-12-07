#include "stdafx.h"
#include "DungeonSystems.h"
#include "MagicDungeon/ECS/CombatComponents.h"
#include "MagicDungeon/ECS/DungeonSessionComponent.h"
#include "MagicDungeon/ECS/PlayerComponents.h"
#include "MagicDungeon/Rules/GridCollision.h"
#include <cmath>
#include <vector>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			void MovementSystem::Update()
			{
				if (!IsGameplayActive()) { return; }

				const auto* session = aq::ecs::EntityContext::Get().GetSingletonComponent<const DungeonSessionComponent>();
				if (session == nullptr || !session->dungeon) { return; }

				// 閉じている扉も壁として扱う。扉の表は DoorSystem(移動より後)が書くので、前フレームの扉の状態になる(02 §4)。
				const rules::GridMap grid = GetBlockingGridMap(*session);
				const float          dt   = aq::Engine::GetDeltaTime();

				// 速度で動かし、マス目で押し戻す(02 §4)。プレイヤーと敵で共通。向きは Mover の yaw をそのまま姿勢にする。
				aq::ecs::Foreach<MoverComponent, aq::ecs::TransformComponent>(
					[&grid, dt](const aq::ecs::Entity&, MoverComponent* mover, aq::ecs::TransformComponent* transform)
					{
						const rules::CircleMoveResult moved = rules::ResolveCircleVsGrid(grid,
							transform->position.x, transform->position.z,
							mover->velocity.x * dt, mover->velocity.z * dt,
							mover->radius);
						transform->position.x = moved.x;
						transform->position.z = moved.z;
						transform->rotation.SetRotation(aq::math::Vector3::Up, mover->yaw);
					});

				// 敵どうしは重ならないよう押し合う(01 §2.3。半径の合計より近ければ半分ずつ離す)。
				// 押す量もマス目で押し戻し、壁には入れない。倒れた敵は数えない(02 §3.3)。
				{
					struct EnemyBody
					{
						aq::ecs::TransformComponent* transform = nullptr;
						float                        radius    = 0.0f;
					};
					std::vector<EnemyBody> bodies;
					aq::ecs::Foreach<EnemyComponent, MoverComponent, aq::ecs::TransformComponent>(
						[&bodies](const aq::ecs::Entity&, EnemyComponent* enemy, MoverComponent* mover, aq::ecs::TransformComponent* transform)
						{
							if (enemy->state == EnemyState::Defeated) { return; }
							bodies.push_back({ transform, mover->radius });
						});

					for (size_t i = 0; i < bodies.size(); ++i) {
						for (size_t j = i + 1; j < bodies.size(); ++j) {
							aq::math::Vector3& a = bodies[i].transform->position;
							aq::math::Vector3& b = bodies[j].transform->position;
							float       dx       = b.x - a.x;
							float       dz       = b.z - a.z;
							const float minDist  = bodies[i].radius + bodies[j].radius;
							float       distance = std::sqrt(dx * dx + dz * dz);
							if (distance >= minDist) { continue; }

							const float push = (minDist - distance) * 0.5f;

							// ちょうど同じ位置なら、決まった向き(+X)に離す(結果を毎回同じにするため)。
							if (distance <= 1.0e-4f) {
								dx       = 1.0f;
								dz       = 0.0f;
								distance = 1.0f;
							}
							const float pushX = dx / distance * push;
							const float pushZ = dz / distance * push;

							const rules::CircleMoveResult movedA = rules::ResolveCircleVsGrid(grid, a.x, a.z, -pushX, -pushZ, bodies[i].radius);
							const rules::CircleMoveResult movedB = rules::ResolveCircleVsGrid(grid, b.x, b.z,  pushX,  pushZ, bodies[j].radius);
							a.x = movedA.x;
							a.z = movedA.z;
							b.x = movedB.x;
							b.z = movedB.z;
						}
					}
				}

				// 自動確認用: プレイヤーのマスが変わったとき(と最初のフレーム)に位置を出す。書式は固定(05)。
				const DungeonData& dungeon  = *session->dungeon;
				const float        tileSize = dungeon.tileSize;
				aq::ecs::Foreach<PlayerComponent, aq::ecs::TransformComponent>(
					[&dungeon, tileSize](const aq::ecs::Entity&, PlayerComponent* player, aq::ecs::TransformComponent* transform)
					{
						const float   x     = transform->position.x;
						const float   z     = transform->position.z;
						const int32_t tileX = static_cast<int32_t>(std::floor(x / tileSize));
						const int32_t tileY = dungeon.height - 1 - static_cast<int32_t>(std::floor(z / tileSize));
						if (tileX == player->loggedTileX && tileY == player->loggedTileY) { return; }

						player->loggedTileX = tileX;
						player->loggedTileY = tileY;
						aq::StartupMarkf("[md] player tile=(%d,%d) pos=(%.2f,%.2f)", tileX, tileY, x, z);
					});
			}
		}
	}
}
