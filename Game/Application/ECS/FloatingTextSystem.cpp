#include "stdafx.h"
#include "FloatingTextSystem.h"
#include "ECS/CombatComponents.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** 上へ流れる速さ [m/秒] */
				static constexpr float FLOATING_TEXT_RISE_SPEED = 1.0f;
			}


			void FloatingTextSystem::Update()
			{
				// 一時停止中・結果が出たあとも動かす(02 §6。残った文字が消えるように)。
				// 文字の寿命を持つのはこの System だけで、Flow と UI は読むだけ。
				auto&       context = aq::ecs::EntityContext::Get();
				const float dt      = aq::Engine::GetDeltaTime();

				aq::ecs::Foreach<FloatingTextComponent>([&context, dt](const aq::ecs::Entity& entity, FloatingTextComponent* text)
					{
						if (text->destroyRequested) { return; }

						text->remaining  -= dt;
						text->position.y += FLOATING_TEXT_RISE_SPEED * dt;
						if (context.IsValid(text->owner)) {
							if (const auto* owner = context.GetComponent<aq::ecs::TransformComponent>(text->owner)) {
								text->position.x = owner->position.x;
								text->position.z = owner->position.z;
							}
						}
						if (text->remaining > 0.0f) { return; }

						// 破棄は遅延コマンドで積む(System の中で即時に消さない。02 §6)。
						text->remaining        = 0.0f;
						text->destroyRequested = true;
						context.RequestDestroyEntity(entity.GetHandle());
					});
			}
		}
	}
}
