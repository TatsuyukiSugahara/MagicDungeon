#include "stdafx.h"
#include "DungeonSystems.h"
#include "MagicDungeon/ECS/DungeonSessionComponent.h"
#include "MagicDungeon/ECS/MagicComponents.h"
#include "MagicDungeon/ECS/PlayerComponents.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			void StairsSystem::Update()
			{
				// 結果がまだ None のときだけ書く(IsGameplayActive が結果欄も見る)。
				// PlayerHealthSystem が先に Dead を書いていれば、ここには来ない(02 §3.1。死亡を優先する)。
				if (!IsGameplayActive()) { return; }

				auto&       context = aq::ecs::EntityContext::Get();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();
				auto*       result  = context.GetSingletonComponent<DungeonResultComponent>();
				if (session == nullptr || result == nullptr) { return; }
				if (!context.IsValid(session->playerHandle)) { return; }

				// 「階段のマスの上で調べた」は InteractSystem(#8)が立てる印を読む(02 §6)。
				const auto* interact = context.GetComponent<InteractComponent>(session->playerHandle);
				const auto* stats    = context.GetComponent<PlayerStatsComponent>(session->playerHandle);
				if (interact == nullptr || stats == nullptr) { return; }
				if (!interact->stairsTriggered) { return; }

				// HP が 1 以上のときだけクリアにする(02 §3.1)。
				if (stats->hp <= 0) { return; }

				result->result = DungeonResult::Cleared;
			}
		}
	}
}
