#include "stdafx.h"
#include "DungeonSystems.h"
#include "MagicDungeon/ECS/CombatComponents.h"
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
				/** 移動速度 [m/秒]。TODO(P3): Growth.json の moveSpeed(03 §3。初期値 5.0)から取る */
				static constexpr float PLAYER_MOVE_SPEED = 5.0f;

				/** これより小さい入力は無視する(スティックの遊び) */
				static constexpr float MOVE_INPUT_DEAD_ZONE = 0.1f;

				/** 無敵時間の点滅の周期 [秒](前半は見せ、後半は隠す) */
				static constexpr float INVINCIBLE_BLINK_PERIOD = 0.12f;


				/** 止まっている間(一時停止・結果が出たあと)は点滅を止め、主人公を見える状態にする */
				void ShowPlayer()
				{
					aq::ecs::Foreach<PlayerComponent, aq::ecs::SkeletalMeshComponent>(
						[](const aq::ecs::Entity&, PlayerComponent*, aq::ecs::SkeletalMeshComponent* skeletalMesh)
						{
							skeletalMesh->SetVisible(true);
						});
				}
			}


			void PlayerControlSystem::Update()
			{
				if (!IsGameplayActive()) {
					ShowPlayer();
					return;
				}

				const auto* session = aq::ecs::EntityContext::Get().GetSingletonComponent<const DungeonSessionComponent>();
				if (session == nullptr || !session->growth) { return; }

				const MeleeDef melee = session->growth->melee;
				const float    dt    = aq::Engine::GetDeltaTime();

				// 移動はカメラの向き基準(TPS 視点)。カメラの向きは DungeonCameraSystem が書く(1 フレーム前の値を読む)。
				float cameraYaw = 0.0f;
				aq::ecs::Foreach<DungeonCameraComponent>([&cameraYaw](const aq::ecs::Entity&, DungeonCameraComponent* camera)
					{
						cameraYaw = camera->yaw;
					});
				const float forwardX = std::sin(cameraYaw);
				const float forwardZ = std::cos(cameraYaw);
				const float rightX   = std::cos(cameraYaw);
				const float rightZ   = -std::sin(cameraYaw);

				aq::ecs::Foreach<PlayerComponent, PlayerInputComponent, MoverComponent, PlayerStatsComponent, AttackIntentComponent,
				                 aq::ecs::TransformComponent, aq::ecs::SkeletalMeshComponent>(
					[&](const aq::ecs::Entity&, PlayerComponent*, PlayerInputComponent* playerInput, MoverComponent* mover,
					    PlayerStatsComponent* stats, AttackIntentComponent* intent, aq::ecs::TransformComponent* transform,
					    aq::ecs::SkeletalMeshComponent* skeletalMesh)
					{
						// 無敵時間と再使用待ちを減らす。無敵の間は点滅させる(01 §2.4)。
						stats->invincibleTimer = std::fmax(0.0f, stats->invincibleTimer - dt);
						stats->meleeCooldown   = std::fmax(0.0f, stats->meleeCooldown - dt);
						const bool blinkHidden = stats->invincibleTimer > 0.0f
						                      && std::fmod(stats->invincibleTimer, INVINCIBLE_BLINK_PERIOD) < INVINCIBLE_BLINK_PERIOD * 0.5f;
						skeletalMesh->SetVisible(!blinkHidden);

						// 移動
						const float inputX = playerInput->move.x;
						const float inputZ = playerInput->move.y;
						const float amount = std::sqrt(inputX * inputX + inputZ * inputZ);

						if (amount < MOVE_INPUT_DEAD_ZONE) {
							mover->velocity = aq::math::Vector3::Zero;
						} else {
							// 入力(右 +X、前 +Y)をカメラの向きでワールドの向きへ回す。
							// 倒し具合で速さを変える(浅く倒すと歩き、深く倒すと走り。PlayerAnimationSystem)。
							const float dirX  = rightX * inputX + forwardX * inputZ;
							const float dirZ  = rightZ * inputX + forwardZ * inputZ;
							const float speed = PLAYER_MOVE_SPEED * amount;
							mover->velocity.Set(dirX / amount * speed, 0.0f, dirZ / amount * speed);

							// 移動入力がある間は移動方向を向く(01 §1)。yaw 0 で +Z を向く。
							mover->yaw = std::atan2(dirX, dirZ);
						}

						// 物理攻撃(01 §2.1)。押した瞬間だけ、カメラの前方へ向き直って扇を出す
						// (TPS では照準が無いので、見ている方向へ殴れるようにする。次のフレームからは移動方向に戻る)。
						if (!playerInput->attackTriggered || stats->meleeCooldown > 0.0f) { return; }

						mover->yaw = cameraYaw;

						intent->shape    = AttackShape::Fan;
						intent->owner    = AttackOwner::Player;
						intent->centerX  = transform->position.x;
						intent->centerZ  = transform->position.z;
						intent->yaw      = cameraYaw;
						intent->radius   = melee.range;
						intent->angleDeg = melee.angle;
						intent->attack   = stats->attack;
						intent->serial   = (intent->serial == UINT32_MAX) ? 1 : intent->serial + 1;   // 0 は「当たっていない」に使う

						stats->meleeCooldown = melee.cooldown;
					});
			}
		}
	}
}
