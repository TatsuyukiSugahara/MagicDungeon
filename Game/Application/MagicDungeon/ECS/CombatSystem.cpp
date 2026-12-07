#include "stdafx.h"
#include "DungeonSystems.h"
#include "MagicDungeon/ECS/CombatComponents.h"
#include "MagicDungeon/ECS/DungeonSessionComponent.h"
#include "MagicDungeon/ECS/PlayerComponents.h"
#include "MagicDungeon/Rules/Combat.h"
#include <algorithm>
#include <cmath>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** 頭上の文字を出す高さ(敵の見た目の大きさの上にこれだけ足す)[m] */
				static constexpr float FLOATING_TEXT_HEAD_MARGIN = 0.3f;


				/**
				 * 頭上の文字の作成を遅延コマンドで積む(System の中では CreateEntity しない。02 §6)。
				 * 作られるのはこのフレームの System がすべて終わったあと(02 §0)。
				 */
				void RequestFloatingText(const int32_t value, const aq::math::Vector3& position)
				{
					aq::ecs::EntityContext::Get().RequestCreateEntity<FloatingTextComponent>(
						[value, position](aq::ecs::Entity entity)
						{
							auto* text = entity.GetComponent<FloatingTextComponent>();
							if (text == nullptr) { return; }
							text->value     = value;
							text->position  = position;
							text->remaining = FLOATING_TEXT_LIFETIME;
						});
				}
			}


			void CombatSystem::Update()
			{
				if (!IsGameplayActive()) { return; }

				auto&       context = aq::ecs::EntityContext::Get();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();
				auto*       result  = context.GetSingletonComponent<DungeonResultComponent>();
				if (session == nullptr || result == nullptr || !session->enemyTable || !session->growth) { return; }
				if (!context.IsValid(session->playerHandle)) { return; }

				auto* playerStats     = context.GetComponent<PlayerStatsComponent>(session->playerHandle);
				auto* playerIntent    = context.GetComponent<AttackIntentComponent>(session->playerHandle);
				auto* playerTransform = context.GetComponent<aq::ecs::TransformComponent>(session->playerHandle);
				auto* playerMover     = context.GetComponent<MoverComponent>(session->playerHandle);
				if (playerStats == nullptr || playerIntent == nullptr || playerTransform == nullptr || playerMover == nullptr) { return; }

				const EnemyTable&  enemyTable = *session->enemyTable;
				const GrowthTable& growth     = *session->growth;
				const float        playerX    = playerTransform->position.x;
				const float        playerZ    = playerTransform->position.z;

				// 1. プレイヤーの扇 × 敵の円。同じ 1 回の攻撃(通し番号)は同じ敵に 1 回だけ当たる。
				//    倒れた敵(印のあるもの)は、このあとの処理でも次のフレーム以降も当たらない(02 §3.3)。
				if (playerIntent->shape == AttackShape::Fan) {
					const AttackIntentComponent& fan = *playerIntent;

					aq::ecs::Foreach<EnemyComponent, MoverComponent, aq::ecs::TransformComponent>(
						[&](const aq::ecs::Entity& entity, EnemyComponent* enemy, MoverComponent* mover, aq::ecs::TransformComponent* transform)
						{
							if (enemy->state == EnemyState::Defeated) { return; }
							if (enemy->lastHitPlayerSerial == fan.serial) { return; }
							if (enemy->defIndex < 0 || enemy->defIndex >= static_cast<int32_t>(enemyTable.enemies.size())) { return; }
							const EnemyDef& def = enemyTable.enemies[static_cast<size_t>(enemy->defIndex)];

							const float x = transform->position.x;
							const float z = transform->position.z;
							if (!rules::IsCircleInFan(fan.centerX, fan.centerZ, fan.yaw, fan.radius, fan.angleDeg, x, z, mover->radius)) { return; }

							enemy->lastHitPlayerSerial = fan.serial;

							const int32_t damage = rules::CalcMeleeDamage(fan.attack, def.defense);
							enemy->hp = std::max(0, enemy->hp - damage);

							// 自動確認用。書式は固定(05)。
							aq::StartupMarkf("[md] hit: attacker=player target=%s#%d damage=%d hp=%d",
							                 def.id.c_str(), enemy->enemyIndex, damage, enemy->hp);

							RequestFloatingText(damage, aq::math::Vector3(x, def.scale + FLOATING_TEXT_HEAD_MARGIN, z));

							if (enemy->hp <= 0) {
								// 倒れた印を立て、同時に破棄を積む(反映はこのフレームの System がすべて終わったあと)。
								enemy->state      = EnemyState::Defeated;
								enemy->stateTimer = 0.0f;
								mover->velocity   = aq::math::Vector3::Zero;
								context.RequestDestroyEntity(entity.GetHandle());
								result->killCount += 1;
								aq::StartupMarkf("[md] defeated: %s#%d", def.id.c_str(), enemy->enemyIndex);
								return;
							}

							// ひるむ(01 §2.4)。押される向きは殴った位置から敵へ。
							float awayX = x - playerX;
							float awayZ = z - playerZ;
							const float awayLength = std::sqrt(awayX * awayX + awayZ * awayZ);
							if (awayLength > 1.0e-4f) {
								awayX /= awayLength;
								awayZ /= awayLength;
							} else {
								awayX = std::sin(fan.yaw);
								awayZ = std::cos(fan.yaw);
							}
							enemy->state      = EnemyState::Stagger;
							enemy->stateTimer = def.staggerTime;
							enemy->knockbackX = awayX;
							enemy->knockbackZ = awayZ;
						});
				}
				playerIntent->shape = AttackShape::None;

				// 2. 敵の円 × プレイヤーの円。無敵時間中は当たらない。このフレームに倒れた敵の攻撃は出ない。
				aq::ecs::Foreach<EnemyComponent, AttackIntentComponent>(
					[&](const aq::ecs::Entity&, EnemyComponent* enemy, AttackIntentComponent* intent)
					{
						if (intent->shape == AttackShape::None) { return; }

						// 読んだら「なし」に戻す(当たらなくても戻す)。
						const AttackShape shape = intent->shape;
						intent->shape = AttackShape::None;

						if (shape != AttackShape::Circle) { return; }
						if (enemy->state == EnemyState::Defeated) { return; }
						if (playerStats->hp <= 0 || playerStats->invincibleTimer > 0.0f) { return; }
						if (!rules::IsCircleOverlap(intent->centerX, intent->centerZ, intent->radius, playerX, playerZ, playerMover->radius)) { return; }

						const int32_t damage = rules::CalcEnemyDamage(intent->attack, playerStats->defense);
						playerStats->hp              = std::max(0, playerStats->hp - damage);
						playerStats->invincibleTimer = growth.invincibleTime;

						const char* typeId = "?";
						if (enemy->defIndex >= 0 && enemy->defIndex < static_cast<int32_t>(enemyTable.enemies.size())) {
							typeId = enemyTable.enemies[static_cast<size_t>(enemy->defIndex)].id.c_str();
						}
						// 自動確認用。書式は固定(05)。
						aq::StartupMarkf("[md] hit: attacker=%s#%d target=player damage=%d hp=%d",
						                 typeId, enemy->enemyIndex, damage, playerStats->hp);
					});
			}
		}
	}
}
