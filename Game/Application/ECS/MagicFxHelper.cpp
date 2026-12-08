#include "stdafx.h"
#include "MagicFxHelper.h"
#include "Component/ParticleComponentSystem.h"
#include "ECS/MagicComponents.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			const char* GetMagicFxKindName(const MagicFxKind kind)
			{
				switch (kind) {
				case MagicFxKind::Cast: return "cast";
				case MagicFxKind::Body: return "body";
				case MagicFxKind::Hit:  return "hit";
				case MagicFxKind::Area: return "area";
				default:                return "?";
				}
			}


			bool RequestMagicFx(const MagicFxDef& fx, const MagicFxKind kind, const int32_t magicIndex, const char* magicId,
			                    const aq::math::Vector3& position, const float yaw)
			{
				if (!fx.IsSet()) { return false; }

				const std::string file     = fx.file;
				const float       lifetime = fx.lifetime;

				aq::ecs::EntityContext::Get().RequestCreateEntity<aq::ecs::ParticleEmitterComponent, EffectComponent>(
					[=](aq::ecs::Entity entity)
					{
						auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
						auto* emitter   = entity.GetComponent<aq::ecs::ParticleEmitterComponent>();
						auto* effect    = entity.GetComponent<EffectComponent>();
						if (transform == nullptr || emitter == nullptr || effect == nullptr) { return; }

						transform->position = position;
						transform->rotation.SetRotation(aq::math::Vector3::Up, yaw);
						emitter->SetAsset(file.c_str());

						effect->remaining  = lifetime;
						effect->kind       = kind;
						effect->magicIndex = magicIndex;
					});

				// 自動確認用。書式は固定(06 §5.1)。
				aq::StartupMarkf("[md] fx: spawn kind=%s magic=%s", GetMagicFxKindName(kind), magicId);
				return true;
			}


			void RequestProjectileHitFx(const MagicTable* magicTable, const int32_t magicIndex, const aq::math::Vector3& position)
			{
				if (magicTable == nullptr || magicIndex < 0 || magicIndex >= static_cast<int32_t>(magicTable->magics.size())) { return; }

				const MagicDef& def = magicTable->magics[static_cast<uint32_t>(magicIndex)];
				RequestMagicFx(def.fx.hit, MagicFxKind::Hit, magicIndex, def.id.c_str(), position, 0.0f);
			}
		}
	}
}
