#include "stdafx.h"
#include "InteractSystem.h"
#include "ECS/DungeonObjectComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/Interaction.h"
#include "ECS/MagicComponents.h"
#include "ECS/PlayerComponents.h"
#include "Rules/Magic.h"
#include <cmath>
#include <cstdio>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** 開いた宝箱の色(開く前の茶色を暗くしたもの。DungeonFlow の CHEST_COLOR) */
				static const aq::math::Vector4 CHEST_OPENED_COLOR = { 0.22f, 0.14f, 0.08f, 1.0f };


				/** ログに出す結果の名前(書式は固定。05) */
				const char* GetAcquireResultName(const rules::AcquireResult result)
				{
					switch (result) {
					case rules::AcquireResult::SlotAssigned: return "SlotAssigned";
					case rules::AcquireResult::ListOnly:     return "ListOnly";
					case rules::AcquireResult::AlreadyOwned: return "AlreadyOwned";
					default:                                 return "?";
					}
				}


				/**
				 * 宝箱を開けて中身の魔法を渡す(01 §4.2)。割り当ては rules::AcquireMagic だけが決める。
				 * 持っていた魔法なら MP を全回復する(U-02)。通知の文言は 04 §2(「[Tab]」は 01 §1 の割り当てで「[Esc]」)。
				 */
				void OpenChest(const aq::ecs::EntityHandle& chestHandle, const MagicTable& magicTable,
				               rules::MagicInventory& inventory, PlayerStatsComponent& stats, NotificationComponent* notification)
				{
					auto& context = aq::ecs::EntityContext::Get();
					auto* chest   = context.GetComponent<ChestComponent>(chestHandle);
					if (chest == nullptr || chest->opened) { return; }

					// 開いた宝箱は暗くし、もう開けられない(01 §7)。
					chest->opened = true;
					if (auto* mesh = context.GetComponent<aq::ecs::BoxStaticMeshComponent>(chestHandle)) {
						mesh->SetColor(CHEST_OPENED_COLOR);
					}

					// 中身は読み込みで魔法表にあることを確かめてある(LoadingState)。無ければ開くだけ。
					const int32_t magicIndex = chest->magicIndex;
					if (magicIndex < 0 || magicIndex >= static_cast<int32_t>(magicTable.magics.size())) { return; }
					const MagicDef& def = magicTable.magics[static_cast<uint32_t>(magicIndex)];

					const rules::AcquireOutcome outcome = rules::AcquireMagic(inventory, magicIndex);

					char text[NOTIFICATION_TEXT_SIZE];
					text[0] = '\0';
					switch (outcome.result) {
					case rules::AcquireResult::SlotAssigned:
						std::snprintf(text, sizeof(text), "%s を スロット%d に セットした", def.name.c_str(), outcome.slot + 1);
						break;
					case rules::AcquireResult::ListOnly:
						std::snprintf(text, sizeof(text), "%s を 手に入れた / スロットがいっぱい [Esc]で魔法メニュー", def.name.c_str());
						break;
					case rules::AcquireResult::AlreadyOwned:
						stats.mp           = stats.maxMp;
						stats.mpRegenCarry = 0.0f;
						std::snprintf(text, sizeof(text), "%s の力で MP が回復した", def.name.c_str());
						break;
					default:
						break;
					}
					if (notification != nullptr && text[0] != '\0') {
						notification->Push(text);
					}

					// 自動確認用。書式は固定(05)。slot は人間向けの番号で、スロットに入らなかったときは 0。
					const int32_t slotNumber = (outcome.result == rules::AcquireResult::SlotAssigned) ? outcome.slot + 1 : 0;
					aq::StartupMarkf("[md] chest: open id=%c magic=%s result=%s slot=%d",
					                 chest->chestId, def.id.c_str(), GetAcquireResultName(outcome.result), slotNumber);
				}
			}


			InteractQuery FindInteractTarget(const DungeonSessionComponent& session, const float playerX, const float playerZ)
			{
				InteractQuery query;
				if (!session.dungeon) { return query; }

				const float tileSize = session.dungeon->tileSize;

				// 宝箱(優先): 開いていないもののうち、届く距離で一番近い 1 つ。
				const float reach         = tileSize * CHEST_REACH_RATE;
				float       nearestDistSq = reach * reach;
				bool        foundChest    = false;
				aq::ecs::Foreach<ChestComponent, aq::ecs::TransformComponent>(
					[&](const aq::ecs::Entity& entity, ChestComponent* chest, aq::ecs::TransformComponent* transform)
					{
						if (chest->opened) { return; }

						const float dx     = transform->position.x - playerX;
						const float dz     = transform->position.z - playerZ;
						const float distSq = dx * dx + dz * dz;
						if (distSq > nearestDistSq) { return; }
						// 同じ距離なら先に見つけた方(作成順)。
						if (foundChest && distSq == nearestDistSq) { return; }

						nearestDistSq = distSq;
						foundChest    = true;
						query.chest   = entity.GetHandle();
					});
				if (foundChest) {
					query.target = InteractTarget::Chest;
					return query;
				}

				// 階段: 階段のマスの上にいる(マスはワールドの X / Z を tileSize で割って数える)。
				const int32_t playerCellX = static_cast<int32_t>(std::floor(playerX / tileSize));
				const int32_t playerCellZ = static_cast<int32_t>(std::floor(playerZ / tileSize));
				bool          onStairs    = false;
				aq::ecs::Foreach<StairsComponent, aq::ecs::TransformComponent>(
					[&](const aq::ecs::Entity&, StairsComponent*, aq::ecs::TransformComponent* transform)
					{
						const int32_t cellX = static_cast<int32_t>(std::floor(transform->position.x / tileSize));
						const int32_t cellZ = static_cast<int32_t>(std::floor(transform->position.z / tileSize));
						if (cellX == playerCellX && cellZ == playerCellZ) { onStairs = true; }
					});
				if (onStairs) {
					query.target = InteractTarget::Stairs;
				}
				return query;
			}


			void InteractSystem::Update()
			{
				// 階段の印は毎フレーム下ろす(止まっている間も。古い印が再開後に効かないように)。書くのはこの System だけ。
				aq::ecs::Foreach<InteractComponent>([](const aq::ecs::Entity&, InteractComponent* interact)
					{
						interact->stairsTriggered = false;
					});

				if (!IsGameplayActive()) { return; }

				auto&       context = aq::ecs::EntityContext::Get();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();
				if (session == nullptr || !session->dungeon || !session->magicTable) { return; }
				if (!context.IsValid(session->playerHandle)) { return; }

				// 止まっている(ヒットストップの)プレイヤーは調べる入力を受け付けない(宝箱も階段も。06 §4)。押した入力は失われる。
				const aq::ecs::EntityHandle playerHandle = session->playerHandle;
				if (context.IsFrozen(playerHandle)) { return; }

				const auto* playerInput    = context.GetComponent<PlayerInputComponent>(playerHandle);
				const auto* transform      = context.GetComponent<aq::ecs::TransformComponent>(playerHandle);
				auto*       stats          = context.GetComponent<PlayerStatsComponent>(playerHandle);
				auto*       magicInventory = context.GetComponent<MagicInventoryComponent>(playerHandle);
				auto*       interact       = context.GetComponent<InteractComponent>(playerHandle);
				if (playerInput == nullptr || transform == nullptr || stats == nullptr || magicInventory == nullptr || interact == nullptr) { return; }
				if (!playerInput->interactTriggered) { return; }

				// 無くても宝箱は開ける(通知だけ出さない)。
				auto* notification = context.GetComponent<NotificationComponent>(playerHandle);

				// 宝箱を優先する(同じ調べる入力が宝箱と階段の両方に効かないように)。
				const InteractQuery query = FindInteractTarget(*session, transform->position.x, transform->position.z);
				switch (query.target) {
				case InteractTarget::Chest:
					OpenChest(query.chest, *session->magicTable, magicInventory->inventory, *stats, notification);
					break;
				case InteractTarget::Stairs:
					// 結果を書くのは StairsSystem(HP と結果欄を見て Cleared にする。02 §3.1)。
					interact->stairsTriggered = true;
					break;
				case InteractTarget::None:
				default:
					break;
				}
			}
		}
	}
}
