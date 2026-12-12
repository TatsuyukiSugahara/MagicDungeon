#include "stdafx.h"
#include "ChestLidSystem.h"
#include "ECS/DungeonObjectComponents.h"
#include "ECS/DungeonSessionComponent.h"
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
				/** ふたが開き切る角度 [度](X 軸まわり。負で前の端が上がって後ろへ倒れる。09 §11.2) */
				static constexpr float LID_OPEN_DEG = -110.0f;

				/** ふたが開き切るまでの秒(09 §11.2) */
				static constexpr float LID_OPEN_SECONDS = 0.4f;

				/** 自動確認用に「開いている途中」のログを出す時刻 [秒](09 §11.4) */
				static constexpr float LID_MID_LOG_TIME = 0.2f;

				/** 度 → ラジアン */
				static constexpr float DEG_TO_RAD = 3.14159265f / 180.0f;


				/** 0〜1 のなめらかな補間(smoothstep(0, edge, t)) */
				float SmoothStep(const float edge, const float t)
				{
					const float x = std::clamp(t / edge, 0.0f, 1.0f);
					return x * x * (3.0f - 2.0f * x);
				}


				/** ふたの Transform を読み直してログに出す(書いた目標の値ではなく、書き込んだあとの値。09 §11.4) */
				void LogLid(const char* label, const char chestId, const float t, const aq::ecs::TransformComponent& transform)
				{
					const aq::math::Quaternion& q = transform.rotation;
					const float deg = 2.0f * std::atan2(q.x, q.w) / DEG_TO_RAD;
					aq::StartupMarkf("[md] chest: lid %s id=%c t=%.3f deg=%.1f pos=%.3f,%.3f,%.3f", label, chestId, t, deg,
					                 transform.position.x, transform.position.y, transform.position.z);
				}
			}


			void ChestLidSystem::Update()
			{
				// 結果が出たあと・一時停止中は動かない(02 §6 の実行条件)。
				if (!IsGameplayActive()) { return; }

				auto&       context = aq::ecs::EntityContext::Get();
				const float dt      = aq::Engine::GetDeltaTime();

				aq::ecs::Foreach<ChestComponent>([&context, dt](const aq::ecs::Entity&, ChestComponent* chest)
					{
						if (!chest->opened || chest->lidOpenedLogged) { return; }
						if (!context.IsValid(chest->lidHandle)) { return; }
						auto* transform = context.GetComponent<aq::ecs::TransformComponent>(chest->lidHandle);
						if (transform == nullptr) { return; }

						chest->lidOpenTime += dt;
						const float t = chest->lidOpenTime;
						transform->rotation.SetRotation(aq::math::Vector3(1.0f, 0.0f, 0.0f), LID_OPEN_DEG * SmoothStep(LID_OPEN_SECONDS, t) * DEG_TO_RAD);

						if (!chest->lidMidLogged && t > LID_MID_LOG_TIME) {
							chest->lidMidLogged = true;
							LogLid("mid", chest->chestId, t, *transform);
						}
						if (t >= LID_OPEN_SECONDS) {
							chest->lidOpenedLogged = true;   // 開き切ったら、もう回さない
							LogLid("opened", chest->chestId, t, *transform);
						}
					});
			}
		}
	}
}
