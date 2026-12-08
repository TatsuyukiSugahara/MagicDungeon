#include "stdafx.h"
#include "TelegraphSystem.h"
#include "Component/BodyComponentSystem.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/MagicComponents.h"
#include <algorithm>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** 輪郭の太さ(半径に対する割合。RequestTelegraph の初期値と同じ) */
				static constexpr float RING_WIDTH = 0.06f;
			}


			void TelegraphSystem::Update()
			{
				const float dt     = aq::Engine::GetDeltaTime();
				const bool  active = IsGameplayActive();

				int32_t count = 0;
				aq::ecs::Foreach<TelegraphComponent, aq::ecs::BoxStaticMeshComponent>(
					[&](const aq::ecs::Entity&, TelegraphComponent* telegraph, aq::ecs::BoxStaticMeshComponent* mesh)
					{
						++count;

						if (active) { telegraph->elapsed += dt; }
						const float progress = (telegraph->duration > 0.0f) ? std::min(1.0f, telegraph->elapsed / telegraph->duration) : 1.0f;

						// 塗りは中心から縁へ広がる(経過 0 → 1 で fill 0 → 1)。輪郭は常に出ている。
						mesh->SetDiscParams(progress, RING_WIDTH);
					});

				// ログ: 予測円の数が変わったとき(自動確認用。書式は固定)。
				if (count != lastCount_) {
					lastCount_ = count;
					aq::StartupMarkf("[md] telegraph: count n=%d", count);
				}
			}
		}
	}
}
