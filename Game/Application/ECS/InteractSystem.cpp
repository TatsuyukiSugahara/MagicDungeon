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
				/** DualSense のトリガー抵抗: 押し始めの位置(10 §4) */
				static constexpr float TRIGGER_RESIST_START_POS = 0.10f;

				/** DualSense のトリガー抵抗: 硬さ(10 §4) */
				static constexpr float TRIGGER_RESIST_STRENGTH = 0.9f;

				/** 宝箱が開いたときの振動: 左(低周波)・右(高周波)・秒(10 §4) */
				static constexpr float OPEN_RUMBLE_LEFT     = 0.8f;
				static constexpr float OPEN_RUMBLE_RIGHT    = 0.4f;
				static constexpr float OPEN_RUMBLE_DURATION = 0.15f;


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
				 * 持っていた魔法なら MP を全回復する(U-02)。新しい魔法は獲得の演出(11 §18.4)、持っていた魔法は通知(04 §2)で知らせる。
				 * 開けたら true(すでに開いていた・宝箱が無いときは false)。
				 */
				bool OpenChest(const aq::ecs::EntityHandle& chestHandle, const MagicTable& magicTable,
				               rules::MagicInventory& inventory, PlayerStatsComponent& stats, NotificationComponent* notification)
				{
					auto& context = aq::ecs::EntityContext::Get();
					auto* chest   = context.GetComponent<ChestComponent>(chestHandle);
					if (chest == nullptr || chest->opened) { return false; }

					// 開いた宝箱はもう開けられない(01 §7)。ふたは ChestLidSystem が開く(09 §11.2)。
					chest->opened = true;
					if (context.IsValid(chest->glowHandle)) { context.RequestDestroyEntity(chest->glowHandle); }   // 中身の光(14 §4)

					// 中身は読み込みで魔法表にあることを確かめてある(LoadingState)。無ければ開くだけ。
					const int32_t magicIndex = chest->magicIndex;
					if (magicIndex < 0 || magicIndex >= static_cast<int32_t>(magicTable.magics.size())) { return true; }
					const MagicDef& def = magicTable.magics[static_cast<uint32_t>(magicIndex)];

					const rules::AcquireOutcome outcome = GiveMagic(magicTable, magicIndex, inventory, stats, notification);

					// 自動確認用。書式は固定(05)。slot は人間向けの番号で、スロットに入らなかったときは 0。
					const int32_t slotNumber = (outcome.result == rules::AcquireResult::SlotAssigned) ? outcome.slot + 1 : 0;
					aq::StartupMarkf("[md] chest: open id=%c magic=%s result=%s slot=%d",
					                 chest->chestId, def.id.c_str(), GetAcquireResultName(outcome.result), slotNumber);
					return true;
				}
			}


			namespace
			{
				/** L2 / R2 の抵抗を、前回と変わるときだけ送る(10 §2.4)。送るのは出力バッファへの積みだけ(送信はメインスレッド) */
				void ApplyTriggerResistance(InteractComponent& interact, const bool resistOn)
				{
					if (interact.triggerResistOn == resistOn) { return; }
					interact.triggerResistOn = resistOn;

					const float strength = resistOn ? TRIGGER_RESIST_STRENGTH : 0.0f;
					auto&       input    = GameInput::Get();
					input.SetTriggerResistance(aq::hid::PadAxis::LTrigger, TRIGGER_RESIST_START_POS, strength);
					input.SetTriggerResistance(aq::hid::PadAxis::RTrigger, TRIGGER_RESIST_START_POS, strength);
				}
			}


			rules::AcquireOutcome GiveMagic(const MagicTable& magicTable, const int32_t magicIndex, rules::MagicInventory& inventory,
			                                PlayerStatsComponent& stats, NotificationComponent* notification)
			{
				const MagicDef& def = magicTable.magics[static_cast<uint32_t>(magicIndex)];

				const rules::AcquireOutcome outcome = rules::AcquireMagic(inventory, magicIndex);

				// 新しい魔法は HUD の獲得の演出で出す(文言も HUD が持つ。11 §18.4)。持っていた魔法は通知欄に出す。
				char             text[NOTIFICATION_TEXT_SIZE];
				NotificationKind kind = NotificationKind::None;
				text[0] = '\0';
				switch (outcome.result) {
				case rules::AcquireResult::SlotAssigned:
				case rules::AcquireResult::ListOnly:
					std::snprintf(text, sizeof(text), "%s", def.name.c_str());
					kind = NotificationKind::MagicAcquired;
					break;
				case rules::AcquireResult::AlreadyOwned:
					stats.mp           = stats.maxMp;
					stats.mpRegenCarry = 0.0f;
					std::snprintf(text, sizeof(text), "%s の力で MP が回復した", def.name.c_str());
					kind = NotificationKind::MpRestored;
					break;
				default:
					break;
				}
				if (notification != nullptr && text[0] != '\0') {
					if (!notification->Push(text, kind, magicIndex, outcome.slot)) {
						aq::StartupMark("[md] notification: ring is full");
					}
				}
				return outcome;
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
						query.position = transform->position;
					});
				if (foundChest) {
					query.target = InteractTarget::Chest;
					return query;
				}

				// 階段: 階段のマスの縁にいる。マスの四角までの距離で見る(角では斜めの距離)。
				const float stairsReach = tileSize * STAIRS_REACH_RATE;
				bool        nearStairs  = false;
				aq::ecs::Foreach<StairsComponent, aq::ecs::TransformComponent>(
					[&](const aq::ecs::Entity&, StairsComponent*, aq::ecs::TransformComponent* transform)
					{
						const float gapX = std::fmax(0.0f, std::fabs(playerX - transform->position.x) - tileSize * 0.5f);
						const float gapZ = std::fmax(0.0f, std::fabs(playerZ - transform->position.z) - tileSize * 0.5f);
						if (gapX * gapX + gapZ * gapZ <= stairsReach * stairsReach) {
							nearStairs     = true;
							query.position = transform->position;
						}
					});
				if (nearStairs) {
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

				auto&       context = aq::ecs::EntityContext::Get();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();
				if (session == nullptr || !session->dungeon || !session->magicTable) { return; }
				if (!context.IsValid(session->playerHandle)) { return; }

				const aq::ecs::EntityHandle playerHandle = session->playerHandle;

				const auto* playerInput    = context.GetComponent<PlayerInputComponent>(playerHandle);
				const auto* transform      = context.GetComponent<aq::ecs::TransformComponent>(playerHandle);
				auto*       stats          = context.GetComponent<PlayerStatsComponent>(playerHandle);
				auto*       magicInventory = context.GetComponent<MagicInventoryComponent>(playerHandle);
				auto*       interact       = context.GetComponent<InteractComponent>(playerHandle);
				const auto* dodge          = context.GetComponent<DodgeComponent>(playerHandle);
				const auto* cast           = context.GetComponent<MagicCastComponent>(playerHandle);
				if (playerInput == nullptr || transform == nullptr || stats == nullptr || magicInventory == nullptr || interact == nullptr) { return; }

				// 一時停止・結果が出た後(10 §2.2-1): 数えず、離すまで待つ。抵抗も解除する(止まる前に早期 return しない)。
				if (!IsGameplayActive()) {
					interact->chestHoldTime = 0.0f;
					interact->waitRelease   = true;
					ApplyTriggerResistance(*interact, false);
					return;
				}

				// 宝箱を優先する(同じ調べる入力が宝箱と階段の両方に効かないように)。
				const InteractQuery query    = FindInteractTarget(*session, transform->position.x, transform->position.z);
				const bool          hasChest = (query.target == InteractTarget::Chest);

				// 離している(10 §2.2-2): ヒットストップ中でもここは行う(止まっている間に離して押し直したのに、前の時間から続くことを防ぐ)。
				if (!playerInput->chestHeld) {
					interact->chestHoldTime = 0.0f;
					interact->waitRelease   = false;
				}

				// 回避の間と、魔法を唱えている間は、宝箱も階段も受け付けない(12 §2.2・14 §3.1)。押し続けていれば、終わってから数え直す。
				if ((dodge != nullptr && dodge->IsActive()) || (cast != nullptr && cast->IsCasting())) {
					interact->chestHoldTime = 0.0f;
					ApplyTriggerResistance(*interact, false);
					return;
				}

				// 止まっている(ヒットストップの)プレイヤーは数えない・階段も受け付けない(06 §4)。押した入力は失われる。
				const bool frozen = context.IsFrozen(playerHandle);
				if (!frozen) {
					if (interact->waitRelease) {
						// 開いた後・メニューのあと: 一度離すまで数え始めない(10 §2.2-4)。
						interact->chestHoldTime = 0.0f;
					} else if (!hasChest || interact->chestHoldTarget != query.chest) {
						// 届く宝箱が無い・別の宝箱に替わった: 数え直す(10 §2.2-5)。
						interact->chestHoldTime   = 0.0f;
						interact->chestHoldTarget = hasChest ? query.chest : aq::ecs::EntityHandle::InvalidHandle();
					} else if (playerInput->chestHeld) {
						// 届く宝箱を押している(10 §2.2-6)。
						interact->chestHoldTime += aq::Engine::GetDeltaTime();
						if (interact->chestHoldTime >= CHEST_HOLD_SECONDS) {
							// 無くても宝箱は開ける(通知だけ出さない)。
							auto* notification = context.GetComponent<NotificationComponent>(playerHandle);
							if (OpenChest(query.chest, *session->magicTable, magicInventory->inventory, *stats, notification)) {
								GameInput::Get().Rumble(OPEN_RUMBLE_LEFT, OPEN_RUMBLE_RIGHT, OPEN_RUMBLE_DURATION);
							}
							interact->chestHoldTime = 0.0f;
							interact->waitRelease   = true;   // 押し続けたままでは次の宝箱を数え始めない
						}
					}
				}

				// 抵抗: 届く宝箱があり、開いた後の待ちでないとき硬くする。開いたフレームは waitRelease が立つので、隣にも宝箱が届いていても解除される(10 §2.4)。
				ApplyTriggerResistance(*interact, hasChest && !interact->waitRelease);

				if (frozen) { return; }

				// 階段は E / R2 / L2 を押し始めたフレーム(12 §2.2)。宝箱が対象のときは長押しに使う。
				// 結果を書くのは StairsSystem(HP と結果欄を見て Cleared にする。02 §3.1)。
				if (query.target == InteractTarget::Stairs && playerInput->interactTriggered) {
					interact->stairsTriggered = true;
				}
			}
		}
	}
}
