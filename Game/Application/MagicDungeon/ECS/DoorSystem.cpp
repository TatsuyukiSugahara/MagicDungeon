#include "stdafx.h"
#include "DungeonSystems.h"
#include "MagicDungeon/ECS/CombatComponents.h"
#include "MagicDungeon/ECS/DungeonObjectComponents.h"
#include "MagicDungeon/ECS/DungeonSessionComponent.h"
#include "MagicDungeon/ECS/PlayerComponents.h"
#include <vector>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/**
				 * 開いた扉の箱を沈める量の、壁の高さに足す分 [m]。
				 * 壁の高さぶんだけ沈めると箱の上面が床の上面(Y = 0)と重なってちらつくので、少し深く沈めて床の中に隠す
				 */
				static constexpr float DOOR_SINK_MARGIN = 0.05f;

				/** 扉が開いたときの通知(04 §2) */
				static const char* DOOR_OPENED_NOTIFICATION = "どこかで扉が開いた";

				/** 扉 ID の数('1'〜'9') */
				static constexpr int DOOR_ID_COUNT = 9;
			}


			void DoorSystem::Update()
			{
				// 結果が出たあと・一時停止中は動かない(02 §6 の実行条件)。
				if (!IsGameplayActive()) { return; }

				auto&       context  = aq::ecs::EntityContext::Get();
				const auto* session  = context.GetSingletonComponent<const DungeonSessionComponent>();
				auto*       doorGrid = context.GetSingletonComponent<DoorGridComponent>();
				if (session == nullptr || doorGrid == nullptr || !session->dungeon) { return; }

				const DungeonData& dungeon   = *session->dungeon;
				const size_t       roomCount = dungeon.rooms.size();

				// 部屋ごとの残りの敵の数(倒れた印の無い敵だけ数える。02 §3.3)。部屋は作成時に添字へ直してある。
				std::vector<int32_t> aliveCounts(roomCount, 0);
				aq::ecs::Foreach<EnemyComponent>([&aliveCounts, roomCount](const aq::ecs::Entity&, EnemyComponent* enemy)
					{
						if (enemy->state == EnemyState::Defeated) { return; }
						if (enemy->roomIndex < 0 || static_cast<size_t>(enemy->roomIndex) >= roomCount) { return; }
						aliveCounts[static_cast<size_t>(enemy->roomIndex)] += 1;
					});

				// 無くても扉は開く(通知だけ出さない)。
				auto* notification = context.IsValid(session->playerHandle)
				                   ? context.GetComponent<NotificationComponent>(session->playerHandle)
				                   : nullptr;

				// 同じ扉 ID のマスは同じ部屋を条件にしているので、同じフレームにそろって開く。ログと通知は扉 ID ごとに 1 回。
				bool announced[DOOR_ID_COUNT] = {};
				const float sinkDepth = dungeon.wallHeight + DOOR_SINK_MARGIN;

				aq::ecs::Foreach<DoorComponent, aq::ecs::TransformComponent>(
					[&](const aq::ecs::Entity&, DoorComponent* door, aq::ecs::TransformComponent* transform)
					{
						if (door->opened) { return; }
						if (door->roomIndex < 0 || static_cast<size_t>(door->roomIndex) >= roomCount) { return; }
						if (aliveCounts[static_cast<size_t>(door->roomIndex)] > 0) { return; }

						// 開く: 箱を床の下へ沈め、扉の表のこのマスを通れるようにする(静的な壁の表は変えない。02 §4)。
						door->opened           = true;
						transform->position.y -= sinkDepth;
						doorGrid->SetBlocked(dungeon, door->tileX, door->tileY, false);

						const int idIndex = door->doorId - '1';
						if (idIndex < 0 || idIndex >= DOOR_ID_COUNT || announced[idIndex]) { return; }
						announced[idIndex] = true;

						// 自動確認用。書式は固定(05)。
						aq::StartupMarkf("[md] door: open id=%c room=%s",
						                 door->doorId, dungeon.rooms[static_cast<size_t>(door->roomIndex)].id.c_str());
						if (notification != nullptr) {
							notification->Push(DOOR_OPENED_NOTIFICATION);
						}
					});
			}
		}
	}
}
