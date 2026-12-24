#include "stdafx.h"
#include "MovementSystem.h"
#include "ECS/CombatComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/PlayerComponents.h"
#include "Rules/GridCollision.h"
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
				// 階段は床に開いた穴なので、歩いて入れない(弾とカメラは通す。09 §17)。
				rules::GridMap grid = GetBlockingGridMap(*session);
				grid.extraX = session->dungeon->stairsX;
				grid.extraZ = session->dungeon->height - 1 - session->dungeon->stairsY;
				const float dt = aq::Engine::GetDeltaTime();

				// 速度で動かし、マス目で押し戻す(02 §4)。プレイヤーと敵で共通。向きは Mover の yaw をそのまま姿勢にする。
				// 止まっている(ヒットストップの)体は動かさない(06 §4)。
				aq::ecs::ForeachActive<MoverComponent, aq::ecs::TransformComponent>(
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

				// 敵どうしは重ならないよう押し合う(01 §2.3。半径の合計より近ければ離す)。
				// 押す量もマス目で押し戻し、壁には入れない。倒れた敵は数えない(02 §3.3)。
				// 止まっている敵も相手の体としては数えるが、座標は書き換えない(離す量は rules::SeparatePair。06 §4)。
				{
					struct EnemyBody
					{
						aq::ecs::TransformComponent* transform = nullptr;
						float                        radius    = 0.0f;
						bool                         frozen    = false;
					};
					auto&                  context = aq::ecs::EntityContext::Get();
					std::vector<EnemyBody> bodies;
					aq::ecs::Foreach<EnemyComponent, MoverComponent, aq::ecs::TransformComponent>(
						[&bodies, &context](const aq::ecs::Entity& entity, EnemyComponent* enemy, MoverComponent* mover, aq::ecs::TransformComponent* transform)
						{
							if (enemy->state == EnemyState::Defeated) { return; }
							bodies.push_back({ transform, mover->radius, context.IsFrozen(entity.GetHandle()) });
						});

					for (uint32_t i = 0; i < static_cast<uint32_t>(bodies.size()); ++i) {
						for (uint32_t j = i + 1; j < static_cast<uint32_t>(bodies.size()); ++j) {
							aq::math::Vector3& a = bodies[i].transform->position;
							aq::math::Vector3& b = bodies[j].transform->position;
							const rules::PairSeparation separation = rules::SeparatePair(
								a.x, a.z, bodies[i].radius, bodies[i].frozen,
								b.x, b.z, bodies[j].radius, bodies[j].frozen);

							// 止まっている方はマス目の押し戻しも呼ばない(座標を一切書き換えない)。
							if (!bodies[i].frozen && (separation.aMoveX != 0.0f || separation.aMoveZ != 0.0f)) {
								const rules::CircleMoveResult movedA = rules::ResolveCircleVsGrid(grid, a.x, a.z, separation.aMoveX, separation.aMoveZ, bodies[i].radius);
								a.x = movedA.x;
								a.z = movedA.z;
							}
							if (!bodies[j].frozen && (separation.bMoveX != 0.0f || separation.bMoveZ != 0.0f)) {
								const rules::CircleMoveResult movedB = rules::ResolveCircleVsGrid(grid, b.x, b.z, separation.bMoveX, separation.bMoveZ, bodies[j].radius);
								b.x = movedB.x;
								b.z = movedB.z;
							}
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
