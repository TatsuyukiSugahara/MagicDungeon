#include "stdafx.h"
#include "DungeonSystems.h"
#include "MagicDungeon/ECS/DungeonSessionComponent.h"
#include "MagicDungeon/ECS/PlayerComponents.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			void PlayerHealthSystem::Update()
			{
				// 結果がまだ None のときだけ書く(IsGameplayActive が結果欄も見る)。
				if (!IsGameplayActive()) { return; }

				auto* result =aq::ecs::EntityContext::Get().GetSingletonComponent<DungeonResultComponent>();
				if (result == nullptr) { return; }

				bool dead = false;
				aq::ecs::Foreach<PlayerComponent, PlayerStatsComponent>(
					[&dead](const aq::ecs::Entity&, PlayerComponent*, PlayerStatsComponent* stats)
					{
						if (stats->hp <= 0) { dead = true; }
					});

				// StairsSystem より前に書くので、同じフレームのクリアより死亡が優先される(02 §3.1)。
				if (dead) {
					result->result = DungeonResult::Dead;
				}
			}
		}
	}
}
