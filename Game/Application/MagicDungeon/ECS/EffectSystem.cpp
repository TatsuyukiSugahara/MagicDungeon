#include "stdafx.h"
#include "DungeonSystems.h"
#include "MagicDungeon/ECS/MagicComponents.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			void EffectSystem::Update()
			{
				// 一時停止中・結果が出たあとも動かす(FloatingTextSystem と同じ。残った演出が消えるように)。
				// 演出の寿命を持つのはこの System だけ。
				auto&       context = aq::ecs::EntityContext::Get();
				const float dt      = aq::Engine::GetDeltaTime();

				aq::ecs::Foreach<EffectComponent>([&context, dt](const aq::ecs::Entity& entity, EffectComponent* effect)
					{
						if (effect->destroyRequested) { return; }

						effect->remaining -= dt;
						if (effect->remaining > 0.0f) { return; }

						// 破棄は遅延コマンドで積む(System の中で即時に消さない。02 §6)。
						effect->remaining        = 0.0f;
						effect->destroyRequested = true;
						context.RequestDestroyEntity(entity.GetHandle());
					});
			}
		}
	}
}
