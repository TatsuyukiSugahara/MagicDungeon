#include "stdafx.h"
#include "DungeonSystems.h"
#include "MagicDungeon/ECS/DungeonObjectComponents.h"
#include "MagicDungeon/ECS/DungeonSessionComponent.h"
#include "MagicDungeon/ECS/PlayerComponents.h"
#include <cmath>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** ワールドの X / Z が入っているマス(rules::GridMap と同じ数え方の列 cx・段 cz) */
				struct WorldCell
				{
					int32_t cx = 0;
					int32_t cz = 0;
				};


				WorldCell ToWorldCell(const aq::math::Vector3& position, const float tileSize)
				{
					WorldCell cell;
					cell.cx = static_cast<int32_t>(std::floor(position.x / tileSize));
					cell.cz = static_cast<int32_t>(std::floor(position.z / tileSize));
					return cell;
				}
			}


			void StairsSystem::Update()
			{
				// 結果がまだ None のときだけ書く(IsGameplayActive が結果欄も見る)。
				// PlayerHealthSystem が先に Dead を書いていれば、ここには来ない(02 §3.1。死亡を優先する)。
				if (!IsGameplayActive()) { return; }

				auto&       context = aq::ecs::EntityContext::Get();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();
				auto*       result  = context.GetSingletonComponent<DungeonResultComponent>();
				if (session == nullptr || result == nullptr || !session->dungeon) { return; }
				if (!context.IsValid(session->playerHandle)) { return; }

				// P1 の仮: InteractSystem(#8)が無いので、「階段のマスの上で調べた」をここで直接見る。
				// TODO(P4): InteractSystem が立てる「階段で調べた印」を読む形に置き換える(02 §6)。
				const auto* playerInput = context.GetComponent<PlayerInputComponent>(session->playerHandle);
				const auto* transform   = context.GetComponent<aq::ecs::TransformComponent>(session->playerHandle);
				const auto* stats       = context.GetComponent<PlayerStatsComponent>(session->playerHandle);
				if (playerInput == nullptr || transform == nullptr || stats == nullptr) { return; }
				if (!playerInput->interactTriggered) { return; }

				// HP が 1 以上のときだけクリアにする(02 §3.1)。
				if (stats->hp <= 0) { return; }

				const float     tileSize   = session->dungeon->tileSize;
				const WorldCell playerCell = ToWorldCell(transform->position, tileSize);

				bool onStairs = false;
				aq::ecs::Foreach<StairsComponent, aq::ecs::TransformComponent>(
					[&onStairs, &playerCell, tileSize](const aq::ecs::Entity&, StairsComponent*, aq::ecs::TransformComponent* stairsTransform)
					{
						const WorldCell stairsCell = ToWorldCell(stairsTransform->position, tileSize);
						if (stairsCell.cx == playerCell.cx && stairsCell.cz == playerCell.cz) {
							onStairs = true;
						}
					});

				if (onStairs) {
					result->result = DungeonResult::Cleared;
				}
			}
		}
	}
}
