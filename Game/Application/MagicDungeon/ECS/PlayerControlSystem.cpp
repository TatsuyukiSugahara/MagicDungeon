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
				/** 移動速度 [m/秒]。TODO(P3): Growth.json の moveSpeed(03 §3。初期値 5.0)から取る */
				static constexpr float PLAYER_MOVE_SPEED = 5.0f;

				/** これより小さい入力は無視する(スティックの遊び) */
				static constexpr float MOVE_INPUT_DEAD_ZONE = 0.1f;
			}


			void PlayerControlSystem::Update()
			{
				if (!IsGameplayActive()) { return; }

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

				aq::ecs::Foreach<PlayerComponent, PlayerInputComponent, MoverComponent>(
					[forwardX, forwardZ, rightX, rightZ](const aq::ecs::Entity&, PlayerComponent*, PlayerInputComponent* playerInput, MoverComponent* mover)
					{
						const float inputX = playerInput->move.x;
						const float inputZ = playerInput->move.y;
						const float amount = std::sqrt(inputX * inputX + inputZ * inputZ);

						if (amount < MOVE_INPUT_DEAD_ZONE) {
							mover->velocity = aq::math::Vector3::Zero;
							return;
						}

						// 入力(右 +X、前 +Y)をカメラの向きでワールドの向きへ回す。
						// 倒し具合で速さを変える(浅く倒すと歩き、深く倒すと走り。PlayerAnimationSystem)。
						const float dirX  = rightX * inputX + forwardX * inputZ;
						const float dirZ  = rightZ * inputX + forwardZ * inputZ;
						const float speed = PLAYER_MOVE_SPEED * amount;
						mover->velocity.Set(dirX / amount * speed, 0.0f, dirZ / amount * speed);

						// 移動入力がある間は移動方向を向く(01 §1)。yaw 0 で +Z を向く。
						mover->yaw = std::atan2(dirX, dirZ);
					});
			}
		}
	}
}
