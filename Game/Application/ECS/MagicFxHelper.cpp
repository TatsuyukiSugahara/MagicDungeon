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
			const char* GetFxKindName(const FxKind kind)
			{
				switch (kind) {
				case FxKind::Cast:         return "cast";
				case FxKind::Body:         return "body";
				case FxKind::Hit:          return "hit";
				case FxKind::Area:         return "area";
				case FxKind::EnemyHit:     return "enemyHit";
				case FxKind::EnemyGuard:   return "enemyGuard";
				case FxKind::EnemyDefeat:  return "enemyDefeat";
				case FxKind::EnemyWindup:  return "enemyWindup";
				case FxKind::EnemyAttack:  return "enemyAttack";
				case FxKind::MeleeSwing:   return "meleeSwing";
				default:            return "?";
				}
			}


			bool RequestFx(const FxDef& fx, const FxKind kind, const char* label, const aq::math::Vector3& position, const float yaw,
			               const aq::ecs::EntityHandle owner, const bool ownerMustWindup)
			{
				if (!fx.IsSet()) { return false; }

				const std::string file     = fx.file;
				const float       lifetime = fx.lifetime;

				// label[24] へ安全にコピーする(長ければ切り、必ず終端する)。
				char labelCopy[24] = {};
				if (label != nullptr) {
					for (uint32_t i = 0; i + 1 < sizeof(labelCopy) && label[i] != '\0'; ++i) { labelCopy[i] = label[i]; }
				}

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

						effect->remaining       = lifetime;
						effect->kind            = kind;
						effect->owner           = owner;
						effect->ownerMustWindup = ownerMustWindup;
						for (uint32_t i = 0; i < sizeof(effect->label); ++i) { effect->label[i] = labelCopy[i]; }
						effect->label[sizeof(effect->label) - 1] = '\0';
					});

				// 自動確認用。書式は固定(07 §5.1)。
				aq::StartupMarkf("[md] fx: spawn kind=%s src=%s", GetFxKindName(kind), labelCopy);
				return true;
			}


			void RequestProjectileHitFx(const MagicTable* magicTable, const int32_t magicIndex, const aq::math::Vector3& position)
			{
				if (magicTable == nullptr || magicIndex < 0 || magicIndex >= static_cast<int32_t>(magicTable->magics.size())) { return; }

				const MagicDef& def = magicTable->magics[static_cast<uint32_t>(magicIndex)];
				RequestFx(def.fx.hit, FxKind::Hit, def.id.c_str(), position, 0.0f);
			}
		}
	}
}
