#include "stdafx.h"
#include "DungeonCameraSystem.h"
#include "ECS/DungeonObjectComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/PlayerComponents.h"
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

				/** 壁との間に空ける余白 [m] */
				static constexpr float CAMERA_WALL_MARGIN = 0.3f;

				/** 壁の判定で線を進める刻み [m](09 §3。カメラが壁のマスに入らないよう細かく調べる) */
				static constexpr float CAMERA_PROBE_STEP = 0.05f;

				/** 天井(壁の高さ)とカメラの間に空ける余白 [m](09 §3) */
				static constexpr float CAMERA_CEILING_MARGIN = 0.4f;

				/** 遮る物の透過の注目点の高さ(主人公の足元から)[m] と半径 [m](09 §3) */
				static constexpr float OCCLUDER_FOCUS_HEIGHT = 1.0f;
				static constexpr float OCCLUDER_RADIUS       = 1.2f;

				/** 評価用のカメラのログの最短の間隔 [秒] */
				static constexpr float CAMERA_LOG_INTERVAL = 0.5f;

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
						camera->pitchDeg  = std::fmax(CAMERA_PITCH_MIN_DEG, std::fmin(camera->pitchMaxDeg, camera->pitchDeg));

						// 注視点は指数平滑で追う。角を回るときの近道で壁のマスに入ったら、主人公の位置に合わせる(09 §3 の (1))
						camera->focus += (target - camera->focus) * blend;
						const int32_t focusCellX = static_cast<int32_t>(std::floor(camera->focus.x / grid.tileSize));
						const int32_t focusCellZ = static_cast<int32_t>(std::floor(camera->focus.z / grid.tileSize));
						if (grid.blocked != nullptr && grid.IsBlocked(focusCellX, focusCellZ)) {
							camera->focus = target;
						}

						aq::math::Vector3 eye;
						ApplyToMainCamera(camera->focus, camera->yaw, camera->pitchDeg, &grid, &eye);

						// 評価用のログ(カメラの位置が変わったときだけ、0.5 秒に 1 回まで)。カメラの位置のマスが壁かどうかも出す
						logCooldown_ -= dt;
						const aq::math::Vector3 eyeMove = eye - lastLoggedEye_;
						if (logCooldown_ <= 0.0f && eyeMove.LengthSq() > 0.0001f) {
							const int32_t eyeCellX = static_cast<int32_t>(std::floor(eye.x / grid.tileSize));
							const int32_t eyeCellZ = static_cast<int32_t>(std::floor(eye.z / grid.tileSize));
							const bool    eyeInWall = (grid.blocked != nullptr) && grid.IsBlocked(eyeCellX, eyeCellZ);
							aq::StartupMarkf("[md] camera: eye=(%.2f,%.2f,%.2f) pitch=%.1f wall=%d",
							                 eye.x, eye.y, eye.z, camera->pitchDeg, eyeInWall ? 1 : 0);
							lastLoggedEye_ = eye;
							logCooldown_        = CAMERA_LOG_INTERVAL;
						}
					});

				// 主人公とカメラの間の壁・扉を透かす(エンジンの遮る物の透過。09 §3)
				aq::graphics::LightManager::Get().SetOccluderFocus(
					aq::math::Vector3(target.x, target.y + OCCLUDER_FOCUS_HEIGHT, target.z), OCCLUDER_RADIUS);
			}


			float DungeonCameraSystem::CalcPitchMaxDeg(const float wallHeight)
			{
				const float ratio    = (wallHeight - CAMERA_CEILING_MARGIN - CAMERA_FOCUS_HEIGHT) / CAMERA_DISTANCE;
				const float clamped  = std::fmax(-1.0f, std::fmin(1.0f, ratio));
				const float pitchDeg = aq::math::RadToDegree(std::asin(clamped));
				return std::fmax(CAMERA_PITCH_MIN_DEG, std::fmin(CAMERA_PITCH_MAX_DEG, pitchDeg));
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
			                                            const rules::GridMap* grid, aq::math::Vector3* outEye)
			{
				aq::Camera* const camera = aq::CameraManager::Get().GetCamera(aq::CameraType::Main);
				if (camera == nullptr) { return; }

				// 注視点(頭のあたり)の後ろ・上にカメラを置く。yaw の向きを見るので、後ろは向きの反対側。
				const float pitch = aq::math::DegToRadian(pitchDeg);
				const aq::math::Vector3 lookAt(focus.x, focus.y + CAMERA_FOCUS_HEIGHT, focus.z);
				const float backX =  -std::sin(yaw) * std::cos(pitch);
				const float backZ =  -std::cos(yaw) * std::cos(pitch);
				const float backY =   std::sin(pitch);

				// 壁のマスに入らないよう、注視点からカメラへの線を刻みで進め、注視点から途切れずに壁でない最後の点 e を求める。
				// 距離 = max(0, e - 余白)。カメラは常に「壁でない点の列」の上にある(09 §3 の (2)。最短距離の制限は無い)
				float distance = CAMERA_DISTANCE;
				if (grid != nullptr && grid->blocked != nullptr) {
					float lastFree = 0.0f;
					bool  hitWall  = false;
					for (float d = 0.0f; d <= CAMERA_DISTANCE + CAMERA_WALL_MARGIN; d += CAMERA_PROBE_STEP) {
						const float px = lookAt.x + backX * d;
						const float pz = lookAt.z + backZ * d;
						const int32_t cx = static_cast<int32_t>(std::floor(px / grid->tileSize));
						const int32_t cz = static_cast<int32_t>(std::floor(pz / grid->tileSize));
						if (grid->IsBlocked(cx, cz)) {
							hitWall = true;
							break;
						}
						lastFree = d;
					}
					if (hitWall) {
						distance = std::fmin(CAMERA_DISTANCE, std::fmax(0.0f, lastFree - CAMERA_WALL_MARGIN));
					}
				}

				const aq::math::Vector3 eye(lookAt.x + backX * distance,
				                            lookAt.y + backY * distance,
				                            lookAt.z + backZ * distance);
				// 向きは注視点ではなく yaw と仰角から作る(距離が 0 でもビュー行列が壊れない。09 §3 の (3))
				const aq::math::Vector3 target(eye.x - backX, eye.y - backY, eye.z - backZ);
				camera->SetPosition(eye);
				camera->SetTarget(target);
				if (outEye != nullptr) { *outEye = eye; }
			}
		}
	}
}
