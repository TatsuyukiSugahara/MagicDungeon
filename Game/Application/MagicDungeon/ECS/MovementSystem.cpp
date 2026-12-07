#include "stdafx.h"
#include "DungeonSystems.h"
#include "MagicDungeon/ECS/DungeonSessionComponent.h"
#include "MagicDungeon/ECS/PlayerComponents.h"
#include "MagicDungeon/Rules/GridCollision.h"
#include <cmath>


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

				const rules::GridMap grid = session->GetGridMap();
				const float          dt   = aq::Engine::GetDeltaTime();

				// 速度で動かし、マス目で押し戻す(02 §4)。向きは Mover の yaw をそのまま姿勢にする。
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
