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
				/** 縁の線の太さ [m] */
				static constexpr float LINE_WIDTH = 0.012f;

				/** ふだんの色(赤)と、当たる直前の色(明るい赤) */
				static const aq::math::Vector4 COLOR       = { 1.0f, 0.13f, 0.07f, 0.95f };
				static const aq::math::Vector4 COLOR_FLASH = { 1.5f, 0.34f, 0.16f, 1.0f };

				/** 出始めに濃くなるまでの長さ [秒] と、当たる直前に明るくなる長さ [秒] */
				static constexpr float FADE_IN_TIME = 0.10f;
				static constexpr float FLASH_TIME   = 0.10f;
			}


			void TelegraphSystem::Update()
			{
				const float dt     = aq::Engine::GetDeltaTime();
				const bool  active = IsGameplayActive();

				auto&   context = aq::ecs::EntityContext::Get();
				int32_t count   = 0;
				aq::ecs::Foreach<TelegraphComponent, EffectComponent, aq::ecs::BoxStaticMeshComponent, aq::ecs::TransformComponent>(
					[&](const aq::ecs::Entity&, TelegraphComponent* telegraph, EffectComponent* effect,
					    aq::ecs::BoxStaticMeshComponent* mesh, aq::ecs::TransformComponent* transform)
					{
						++count;

						// 判定の中心は、予備動作の終わりの持ち主の位置なので、表示も合わせる
						const auto* owner = context.IsValid(effect->owner) ? context.GetComponent<aq::ecs::TransformComponent>(effect->owner) : nullptr;
						if (owner != nullptr) {
							transform->position.x = owner->position.x;
							transform->position.z = owner->position.z;
						}

						// 持ち主が止まっている間は、予備動作の残りも減らないので、波も止める(12 §2.3)
						if (active) {
							telegraph->age += dt;
							if (!context.IsFrozen(effect->owner)) { telegraph->elapsed += dt; }
						}
						const float progress = (telegraph->duration > 0.0f) ? std::min(1.0f, telegraph->elapsed / telegraph->duration) : 1.0f;

						// 塗りは中心から縁へ広がる(経過 0 → 1 で fill 0 → 1)。縁に届いたときが当たりの瞬間。
						mesh->SetDiscParams(progress, LINE_WIDTH);

						const float remaining = telegraph->duration - telegraph->elapsed;
						const float appear    = std::min(1.0f, telegraph->age / FADE_IN_TIME);
						const float flash     = std::clamp(1.0f - remaining / FLASH_TIME, 0.0f, 1.0f);
						aq::math::Vector4 color(COLOR.x + (COLOR_FLASH.x - COLOR.x) * flash,
						                        COLOR.y + (COLOR_FLASH.y - COLOR.y) * flash,
						                        COLOR.z + (COLOR_FLASH.z - COLOR.z) * flash,
						                        (COLOR.w + (COLOR_FLASH.w - COLOR.w) * flash) * appear);
						mesh->SetColor(color);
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
