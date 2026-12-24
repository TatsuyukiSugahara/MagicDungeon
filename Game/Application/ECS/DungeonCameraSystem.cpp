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

				/** カメラの周りに空ける余白(壁の面までの最短距離)[m]。近平面が壁の面を切らないようにする(09 §3) */
				static constexpr float CAMERA_WALL_MARGIN = 0.3f;

				/** 壁の判定で線を進める刻み [m](09 §3。カメラが壁のマスに入らないよう細かく調べる) */
				static constexpr float CAMERA_PROBE_STEP = 0.05f;

				/**
				 * 壁で寄ったときにカメラを上へ逃がす(09 §3 の (4))。距離がこれより縮むと上がり始め、距離 0 で LIFT だけ上がる [m]。
				 * 向きは、注視点より先(AHEAD)・足元からの高さ(HEIGHT)の点へ寄せる [m]
				 */
				static constexpr float CAMERA_NEAR_DISTANCE = 3.2f;
				static constexpr float CAMERA_NEAR_LIFT     = 1.55f;
				static constexpr float CAMERA_NEAR_AHEAD    = 2.5f;
				static constexpr float CAMERA_NEAR_HEIGHT   = 0.8f;

				/** 天井(壁の高さ)とカメラの間に空ける余白 [m](09 §3) */
				static constexpr float CAMERA_CEILING_MARGIN = 0.4f;

				/** 遮る物の透過の注目点の高さ(主人公の足元から)[m] と半径 [m](09 §3) */
				static constexpr float OCCLUDER_FOCUS_HEIGHT = 1.0f;
				static constexpr float OCCLUDER_RADIUS       = 1.2f;

				/**
				 * カメラが近いときは、透かす半径を縮める [m](カメラと主人公の水平の距離。MIN 以下で透かさず、MAX 以上で元の半径)。
				 * 近いときは間に壁が入らず、上から見ると、主人公の横の壁まで透けてダンジョンの外が見えるため(09 §3 の (4))
				 */
				static constexpr float OCCLUDER_FADE_MIN_DISTANCE = 1.2f;
				static constexpr float OCCLUDER_FADE_MAX_DISTANCE = 2.6f;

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

				/**
				 * 光線の魔法の間、カメラを右へずらす距離 [m](14 §5.1)。真後ろからだと、光線が点に潰れて見えないため。
				 * 唱え始めから寄せ、放って HOLD 秒たったら戻す。RATE は寄せる速さ(指数平滑の係数 [1/秒])
				 */
				static constexpr float CAMERA_BEAM_SHIFT = 2.4f;
				static constexpr float CAMERA_BEAM_HOLD  = 0.8f;
				static constexpr float CAMERA_BEAM_RATE  = 4.5f;


				/** 光線の魔法を唱えているか、放った直後か */
				bool IsBeamView(const DungeonSessionComponent& session)
				{
					const auto* cast = aq::ecs::EntityContext::Get().GetComponent<MagicCastComponent>(session.playerHandle);
					if (cast == nullptr || !session.magicTable) { return false; }

					const int32_t magic = cast->IsCasting() ? cast->magicIndex : (cast->releasedTime < CAMERA_BEAM_HOLD) ? cast->releasedIndex : -1;
					return magic >= 0 && magic < static_cast<int32_t>(session.magicTable->magics.size())
					    && session.magicTable->magics[static_cast<uint32_t>(magic)].shape == MagicShape::Beam;
				}


				/**
				 * 点 (x, z) の周りの半径 radius の円が、通れないマスに重ならないか
				 * @return 重ならなければ true
				 */
				bool IsCircleClear(const rules::GridMap& grid, const float x, const float z, const float radius)
				{
					const int32_t minX = static_cast<int32_t>(std::floor((x - radius) / grid.tileSize));
					const int32_t maxX = static_cast<int32_t>(std::floor((x + radius) / grid.tileSize));
					const int32_t minZ = static_cast<int32_t>(std::floor((z - radius) / grid.tileSize));
					const int32_t maxZ = static_cast<int32_t>(std::floor((z + radius) / grid.tileSize));
					const float   radiusSq = radius * radius;
					for (int32_t cz = minZ; cz <= maxZ; ++cz) {
						for (int32_t cx = minX; cx <= maxX; ++cx) {
							if (!grid.IsBlocked(cx, cz)) { continue; }
							// マスの中で円の中心に一番近い点までの距離で調べる
							const float nearX = std::fmax(cx * grid.tileSize, std::fmin(x, (cx + 1) * grid.tileSize));
							const float nearZ = std::fmax(cz * grid.tileSize, std::fmin(z, (cz + 1) * grid.tileSize));
							const float dx    = x - nearX;
							const float dz    = z - nearZ;
							if (dx * dx + dz * dz < radiusSq) { return false; }
						}
					}
					return true;
				}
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

				const bool beamView = IsBeamView(*session);

				float eyeDistance = CAMERA_DISTANCE;   // カメラと主人公の水平の距離

				// 閉じている扉も壁として寄せる(扉の表は同じフレームの DoorSystem が書いたあと)。
				const rules::GridMap grid = GetBlockingGridMap(*session);

				aq::ecs::Foreach<DungeonCameraComponent>([&](const aq::ecs::Entity&, DungeonCameraComponent* camera)
					{
						// 右を押すと右へ回り、上を押すと上を向く(= カメラが下がる)。
						camera->yaw      += aq::math::DegToRadian(CAMERA_YAW_SPEED_DEG * look.x * dt);
						camera->pitchDeg -= CAMERA_PITCH_SPEED_DEG * look.y * dt;
						camera->pitchDeg  = std::fmax(CAMERA_PITCH_MIN_DEG, std::fmin(camera->pitchMaxDeg, camera->pitchDeg));

						// 注視点は指数平滑で追う。角を回るときの近道で壁に余白より近づいたら、主人公の位置に合わせる(09 §3 の (1))。
						// 主人公は壁から半径(0.4 m)以上離れているので、合わせた注視点は必ず余白を満たす
						camera->focus += (target - camera->focus) * blend;
						if (grid.blocked != nullptr && !IsCircleClear(grid, camera->focus.x, camera->focus.z, CAMERA_WALL_MARGIN)) {
							camera->focus = target;
						}

						// 光線の魔法の間は右へずらす。壁があれば、手前で止める。
						camera->beamShift += ((beamView ? 1.0f : 0.0f) - camera->beamShift) * (1.0f - std::exp(-CAMERA_BEAM_RATE * dt));
						aq::math::Vector3 focus = camera->focus;
						for (float d = CAMERA_PROBE_STEP; d <= CAMERA_BEAM_SHIFT * camera->beamShift; d += CAMERA_PROBE_STEP) {
							const aq::math::Vector3 next(camera->focus.x + std::cos(camera->yaw) * d, camera->focus.y, camera->focus.z - std::sin(camera->yaw) * d);
							if (grid.blocked != nullptr && !IsCircleClear(grid, next.x, next.z, CAMERA_WALL_MARGIN)) { break; }
							focus = next;
						}

						aq::math::Vector3 eye;
						ApplyToMainCamera(focus, camera->yaw, camera->pitchDeg, &grid,
						                  session->dungeon->wallHeight - CAMERA_CEILING_MARGIN, &eye);

						{
							const float dx = eye.x - target.x;
							const float dz = eye.z - target.z;
							eyeDistance    = std::sqrt(dx * dx + dz * dz);
						}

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
				const float occluderRate = (eyeDistance - OCCLUDER_FADE_MIN_DISTANCE) / (OCCLUDER_FADE_MAX_DISTANCE - OCCLUDER_FADE_MIN_DISTANCE);
				if (occluderRate <= 0.0f) {
					aq::graphics::LightManager::Get().ClearOccluderFocus();
				} else {
					aq::graphics::LightManager::Get().SetOccluderFocus(
						aq::math::Vector3(target.x, target.y + OCCLUDER_FOCUS_HEIGHT, target.z), OCCLUDER_RADIUS * std::fmin(1.0f, occluderRate));
				}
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


			void DungeonCameraSystem::WidenMainCamera(const float addDeg)
			{
				if (auto* camera = aq::CameraManager::Get().GetCamera(aq::CameraType::Main)) { camera->SetViewAngle(aq::math::DegToRadian(CAMERA_FOV_DEG + addDeg)); }
			}


			void DungeonCameraSystem::ApplyToMainCamera(const aq::math::Vector3& focus, const float yaw, const float pitchDeg,
			                                            const rules::GridMap* grid, const float ceilingY, aq::math::Vector3* outEye)
			{
				aq::Camera* const camera = aq::CameraManager::Get().GetCamera(aq::CameraType::Main);
				if (camera == nullptr) { return; }

				// 注視点(頭のあたり)の後ろ・上にカメラを置く。yaw の向きを見るので、後ろは向きの反対側。
				const float pitch = aq::math::DegToRadian(pitchDeg);
				const aq::math::Vector3 lookAt(focus.x, focus.y + CAMERA_FOCUS_HEIGHT, focus.z);
				const float backX =  -std::sin(yaw) * std::cos(pitch);
				const float backZ =  -std::cos(yaw) * std::cos(pitch);
				const float backY =   std::sin(pitch);

				// 壁にめり込まないよう、注視点からカメラへの線を刻みで進め、周りの半径「余白」の円が壁に重ならない点が
				// 注視点から途切れずに続く最後の点までを距離にする。カメラは常に壁の面から余白以上離れる
				// (斜めに見ても近平面が壁の面を切らない。09 §3 の (2)。最短距離の制限は無い)
				float distance = CAMERA_DISTANCE;
				if (grid != nullptr && grid->blocked != nullptr) {
					float lastFree = 0.0f;
					for (float d = 0.0f; d <= CAMERA_DISTANCE; d += CAMERA_PROBE_STEP) {
						if (!IsCircleClear(*grid, lookAt.x + backX * d, lookAt.z + backZ * d, CAMERA_WALL_MARGIN)) {
							distance = lastFree;
							break;
						}
						lastFree = d;
					}
				}

				// 縮んだ分だけ上へ逃がす。水平の位置は変えないので、壁の面からの余白はそのまま守られる
				float raise = std::fmax(0.0f, std::fmin(1.0f, 1.0f - distance / CAMERA_NEAR_DISTANCE));
				raise       = raise * raise * (3.0f - 2.0f * raise);
				const float baseY = lookAt.y + backY * distance;
				const aq::math::Vector3 eye(lookAt.x + backX * distance,
				                            std::fmax(baseY, std::fmin(baseY + CAMERA_NEAR_LIFT * raise, ceilingY)),
				                            lookAt.z + backZ * distance);

				// 向きは yaw と仰角から作る(距離が 0 でもビュー行列が壊れない。09 §3 の (3))。
				// 上へ逃げた分だけ、yaw の向きの少し先の足元へ寄せる(yaw の前後の向きは変わらないので、操作の向きとずれない)
				const aq::math::Vector3 aim(focus.x + std::sin(yaw) * CAMERA_NEAR_AHEAD, focus.y + CAMERA_NEAR_HEIGHT,
				                            focus.z + std::cos(yaw) * CAMERA_NEAR_AHEAD);
				aq::math::Vector3 aimDirection = aim - eye;
				aimDirection.Normalize();   // 水平に AHEAD 以上離れているので 0 にならない
				const aq::math::Vector3 target(eye.x - backX * (1.0f - raise) + aimDirection.x * raise,
				                               eye.y - backY * (1.0f - raise) + aimDirection.y * raise,
				                               eye.z - backZ * (1.0f - raise) + aimDirection.z * raise);
				camera->SetPosition(eye);
				camera->SetTarget(target);
				if (outEye != nullptr) { *outEye = eye; }
			}
		}
	}
}
