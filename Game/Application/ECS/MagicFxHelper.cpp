#include "stdafx.h"
#include "MagicFxHelper.h"
#include "Component/BodyComponentSystem.h"
#include "Component/ParticleComponentSystem.h"
#include "ECS/MagicComponents.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** 予測円の板の厚み [m] と、床(y = 0)から板の下端までの高さ [m] */
				static constexpr float TELEGRAPH_THICKNESS = 0.02f;
				static constexpr float TELEGRAPH_FLOOR_GAP = 0.03f;

				/** 予測円の色(赤)と、輪郭の太さ(半径に対する割合) */
				static const aq::math::Vector4 TELEGRAPH_COLOR(1.0f, 0.2f, 0.15f, 0.9f);
				static constexpr float TELEGRAPH_RING_WIDTH = 0.06f;

				/** 予測円の念のための寿命に足す余裕 [秒](予備動作の長さに足す) */
				static constexpr float TELEGRAPH_LIFETIME_MARGIN = 0.15f;
			}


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


			void RequestTelegraph(const aq::math::Vector3& position, const float yaw, const float radius, const float angleDeg,
			                      const float duration, const aq::ecs::EntityHandle owner, const char* label)
			{
				// label[24] へ安全にコピーする(長ければ切り、必ず終端する)。
				char labelCopy[24] = {};
				if (label != nullptr) {
					for (uint32_t i = 0; i + 1 < sizeof(labelCopy) && label[i] != '\0'; ++i) { labelCopy[i] = label[i]; }
				}

				const aq::math::Vector3 center(position.x, TELEGRAPH_FLOOR_GAP + TELEGRAPH_THICKNESS * 0.5f, position.z);
				const float diameter = 2.0f * radius;

				// 床に敷く板 1 枚(エンジンの GroundDisc。塗りの広がりは TelegraphSystem が fill で動かす)。
				aq::ecs::EntityContext::Get().RequestCreateEntity<aq::ecs::BoxStaticMeshComponent, EffectComponent, TelegraphComponent>(
					[=](aq::ecs::Entity entity)
					{
						auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
						auto* mesh      = entity.GetComponent<aq::ecs::BoxStaticMeshComponent>();
						auto* effect    = entity.GetComponent<EffectComponent>();
						auto* telegraph = entity.GetComponent<TelegraphComponent>();
						if (transform == nullptr || mesh == nullptr || effect == nullptr || telegraph == nullptr) { return; }

						transform->position = center;
						transform->scale    = aq::math::Vector3(diameter, TELEGRAPH_THICKNESS, diameter);
						transform->rotation.SetRotation(aq::math::Vector3::Up, yaw);

						mesh->SetGroundDisc();
						mesh->SetColor(TELEGRAPH_COLOR);
						mesh->SetDiscParams(0.0f, TELEGRAPH_RING_WIDTH);
						mesh->SetDiscSector(aq::math::DegToRadian(angleDeg * 0.5f));

						telegraph->radius   = radius;
						telegraph->duration = duration;
						telegraph->elapsed  = 0.0f;

						// 寿命は念のため(通常は持ち主が予備動作を抜けたときに EffectSystem が消す)。
						effect->remaining       = duration + TELEGRAPH_LIFETIME_MARGIN;
						effect->kind            = FxKind::EnemyWindup;
						effect->owner           = owner;
						effect->ownerMustWindup = true;
						for (uint32_t j = 0; j < sizeof(effect->label); ++j) { effect->label[j] = labelCopy[j]; }
						effect->label[sizeof(effect->label) - 1] = '\0';
					});

				// 自動確認用。書式は固定(08 §2.5)。1 呼び出しにつき 1 行。
				if (angleDeg > 0.0f) {
					aq::StartupMarkf("[md] telegraph: spawn %s radius=%.2f angle=%.0f", labelCopy, radius, angleDeg);
				} else {
					aq::StartupMarkf("[md] telegraph: spawn %s radius=%.2f", labelCopy, radius);
				}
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
