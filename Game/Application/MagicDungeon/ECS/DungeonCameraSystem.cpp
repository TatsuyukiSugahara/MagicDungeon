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
				/** 注視点からカメラまでの距離 [m] */
				static constexpr float CAMERA_DISTANCE = 4.5f;

				/** 壁に押されても、これより近くには寄せない [m] */
				static constexpr float CAMERA_MIN_DISTANCE = 1.2f;

				/** 壁との間に空ける余白 [m] */
				static constexpr float CAMERA_WALL_MARGIN = 0.3f;

				/** 壁の判定で線を進める刻み [m] */
				static constexpr float CAMERA_PROBE_STEP = 0.2f;

				/** 縦の画角 [度] */
				static constexpr float CAMERA_FOV_DEG = 60.0f;

				/** 注視点の高さ(足元から頭のあたり)[m] */
				static constexpr float CAMERA_FOCUS_HEIGHT = 1.4f;

				/** 視点操作の速さ [度/秒](入力 1.0 のとき) */
				static constexpr float CAMERA_YAW_SPEED_DEG   = 140.0f;
				static constexpr float CAMERA_PITCH_SPEED_DEG = 70.0f;

				/** 仰角の範囲 [度] */
				static constexpr float CAMERA_PITCH_MIN_DEG = 3.0f;
				static constexpr float CAMERA_PITCH_MAX_DEG = 55.0f;

				/** 近平面・遠平面 [m] */
				static constexpr float CAMERA_NEAR = 0.1f;
				static constexpr float CAMERA_FAR  = 300.0f;

				/** 追従の速さ(指数平滑の係数 [1/秒])。大きいほど遅れが小さい */
				static constexpr float CAMERA_FOLLOW_RATE = 14.0f;
			}


			void DungeonCameraSystem::Update()
			{
				// 一時停止中・結果が出たあとも動かす(02 §6)。ワールドが無い間は何もしない。
				auto&       context = aq::ecs::EntityContext::Get();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();
				if (session == nullptr || !session->dungeon) { return; }
				if (!context.IsValid(session->playerHandle)) { return; }

				const auto* playerTransform = context.GetComponent<aq::ecs::TransformComponent>(session->playerHandle);
				if (playerTransform == nullptr) { return; }

				const aq::math::Vector3 target = playerTransform->position;
				const float             dt     = aq::Engine::GetDeltaTime();

				// フレームの長さに依らず同じ追い方になるよう、指数で寄せる。揺れ・ずらしは足さない。
				const float blend = 1.0f - std::exp(-CAMERA_FOLLOW_RATE * dt);

				// 視点操作は、一時停止中・結果が出たあとも受ける(カメラは止めない。02 §6)。
				aq::math::Vector2 look;
				aq::ecs::Foreach<PlayerInputComponent>([&look](const aq::ecs::Entity&, PlayerInputComponent* playerInput)
					{
						look = playerInput->look;
					});

				// 閉じている扉も壁として寄せる(扉の表は同じフレームの DoorSystem が書いたあと)。
				const rules::GridMap grid = GetBlockingGridMap(*session);

				aq::ecs::Foreach<DungeonCameraComponent>([&](const aq::ecs::Entity&, DungeonCameraComponent* camera)
					{
						// 右を押すと右へ回り、上を押すと上を向く(= カメラが下がる)。
						camera->yaw      += aq::math::DegToRadian(CAMERA_YAW_SPEED_DEG * look.x * dt);
						camera->pitchDeg -= CAMERA_PITCH_SPEED_DEG * look.y * dt;
						camera->pitchDeg  = std::fmax(CAMERA_PITCH_MIN_DEG, std::fmin(CAMERA_PITCH_MAX_DEG, camera->pitchDeg));

						camera->focus += (target - camera->focus) * blend;
						ApplyToMainCamera(camera->focus, camera->yaw, camera->pitchDeg, &grid);
					});
			}


			void DungeonCameraSystem::SetupMainCamera()
			{
				aq::Camera* const camera = aq::CameraManager::Get().GetCamera(aq::CameraType::Main);
				if (camera == nullptr) { return; }

				camera->SetNear(CAMERA_NEAR);
				camera->SetFar(CAMERA_FAR);
				camera->SetViewAngle(aq::math::DegToRadian(CAMERA_FOV_DEG));
				camera->SetUp(aq::math::Vector3::Up);
				camera->SetViewportSize(static_cast<float>(aq::Engine::Get().GetRenderWidth()),
				                        static_cast<float>(aq::Engine::Get().GetRenderHeight()));
			}


			void DungeonCameraSystem::ApplyToMainCamera(const aq::math::Vector3& focus, const float yaw, const float pitchDeg,
			                                            const rules::GridMap* grid)
			{
				aq::Camera* const camera = aq::CameraManager::Get().GetCamera(aq::CameraType::Main);
				if (camera == nullptr) { return; }

				// 注視点(頭のあたり)の後ろ・上にカメラを置く。yaw の向きを見るので、後ろは向きの反対側。
				const float pitch = aq::math::DegToRadian(pitchDeg);
				const aq::math::Vector3 lookAt(focus.x, focus.y + CAMERA_FOCUS_HEIGHT, focus.z);
				const float backX =  -std::sin(yaw) * std::cos(pitch);
				const float backZ =  -std::cos(yaw) * std::cos(pitch);
				const float backY =   std::sin(pitch);

				// 壁にめり込まないよう、注視点からカメラへの線を刻みで進め、壁のマスに入る手前で止める。
				float distance = CAMERA_DISTANCE;
				if (grid != nullptr && grid->blocked != nullptr) {
					for (float d = CAMERA_PROBE_STEP; d <= CAMERA_DISTANCE + CAMERA_WALL_MARGIN; d += CAMERA_PROBE_STEP) {
						const float px = lookAt.x + backX * d;
						const float pz = lookAt.z + backZ * d;
						const int32_t cx = static_cast<int32_t>(std::floor(px / grid->tileSize));
						const int32_t cz = static_cast<int32_t>(std::floor(pz / grid->tileSize));
						if (grid->IsBlocked(cx, cz)) {
							distance = std::fmax(CAMERA_MIN_DISTANCE, d - CAMERA_WALL_MARGIN);
							break;
						}
					}
				}

				const aq::math::Vector3 eye(lookAt.x + backX * distance,
				                            lookAt.y + backY * distance,
				                            lookAt.z + backZ * distance);
				camera->SetPosition(eye);
				camera->SetTarget(lookAt);
			}
		}
	}
}
