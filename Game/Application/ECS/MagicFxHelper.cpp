#include "stdafx.h"
#include "MagicFxHelper.h"
#include "Component/BodyComponentSystem.h"
#include "Component/DecalComponent.h"
#include "Component/ParticleComponentSystem.h"
#include "ECS/MagicComponents.h"
#include <chrono>
#include <cmath>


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

				/** 予測円の念のための寿命に足す余裕 [秒](予備動作の長さに足す) */
				static constexpr float TELEGRAPH_LIFETIME_MARGIN = 0.15f;

				/**
				 * 壁の痕のデカールの箱の厚み [m](壁の面をまたいで半分ずつ)と、貼る面の傾きの下限(cos)。
				 * 傾きは法線マップ込みの法線で見るので、下限を上げるとレンガの目地で痕が切れる。隣の面へのにじみは箱の薄さで防ぐ
				 */
				static constexpr float MARK_DEPTH          = 0.2f;
				static constexpr float MARK_ANGLE_FADE_MIN = 0.0f;

				/** 範囲の魔法の演出(平たい箱)の寿命 [秒] */
				static constexpr float MAGIC_EFFECT_LIFETIME = 0.25f;

				/** 同じ絵に見えないように変える、痕の傾き [rad](弾は一周、扇は向きのある絵なので少しだけ)と大きさの割合 */
				static constexpr float PI                = 3.14159265f;
				static constexpr float MARK_CONE_ROLL    = 0.30f;
				static constexpr float MARK_SIZE_VARIANT = 0.12f;
			}


			const char* GetFxKindName(const FxKind kind)
			{
				switch (kind) {
				case FxKind::Cast:         return "cast";
				case FxKind::Body:         return "body";
				case FxKind::Hit:          return "hit";
				case FxKind::Area:         return "area";
				case FxKind::Charge:       return "charge";
				case FxKind::Target:       return "target";
				case FxKind::EnemyHit:     return "enemyHit";
				case FxKind::EnemyGuard:   return "enemyGuard";
				case FxKind::EnemyDefeat:  return "enemyDefeat";
				case FxKind::EnemyWindup:  return "enemyWindup";
				case FxKind::EnemyAttack:  return "enemyAttack";
				case FxKind::MeleeSwing:   return "meleeSwing";
				case FxKind::Dodge:        return "dodge";
				case FxKind::Mark:         return "mark";
				default:            return "?";
				}
			}


			bool RequestFx(const FxDef& fx, const FxKind kind, const char* label, const aq::math::Vector3& position, const float yaw,
			               const aq::ecs::EntityHandle owner, const bool ownerMustWindup, const bool followOwner, const bool ownerMustCast)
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
						effect->followOwner     = followOwner;
						effect->ownerMustCast   = ownerMustCast;
						for (uint32_t i = 0; i < sizeof(effect->label); ++i) { effect->label[i] = labelCopy[i]; }
						effect->label[sizeof(effect->label) - 1] = '\0';
					});

				// 自動確認用。書式は固定(07 §5.1)。
				aq::StartupMarkf("[md] fx: spawn kind=%s src=%s", GetFxKindName(kind), labelCopy);
				return true;
			}


			void RequestScatter(const MagicScatter& scatter, const float originX, const float originZ, const float yaw, const float length)
			{
				if (!scatter.IsSet()) { return; }

				// 種は時刻から作り、撃つたびに違う場所へ散らす。
				const uint64_t ticks = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
				const uint32_t seed  = static_cast<uint32_t>(ticks ^ (ticks >> 32)) | 1u;
				aq::ecs::EntityContext::Get().RequestCreateEntity<MagicScatterComponent>(
					[=](aq::ecs::Entity entity)
					{
						auto* component = entity.GetComponent<MagicScatterComponent>();
						if (component == nullptr) { return; }

						component->scatter   = scatter;
						component->remaining = scatter.count;
						component->originX   = originX;
						component->originZ   = originZ;
						component->dirX      = std::sin(yaw);
						component->dirZ      = std::cos(yaw);
						component->length    = length;
						component->random    = seed;
					});
			}


			void RequestAreaBox(const aq::math::Vector3& position, const aq::math::Vector3& size, const float yaw, const aq::math::Vector4& color)
			{
				aq::ecs::EntityContext::Get().RequestCreateEntity<aq::ecs::BoxStaticMeshComponent, EffectComponent>(
					[=](aq::ecs::Entity entity)
					{
						auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
						auto* mesh      = entity.GetComponent<aq::ecs::BoxStaticMeshComponent>();
						auto* effect    = entity.GetComponent<EffectComponent>();
						if (transform == nullptr || mesh == nullptr || effect == nullptr) { return; }

						transform->position = position;
						transform->scale    = size;
						transform->rotation.SetRotation(aq::math::Vector3::Up, yaw);
						mesh->SetColor(color);

						effect->remaining = MAGIC_EFFECT_LIFETIME;
					});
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
						mesh->SetColor(aq::math::Vector4(0.0f, 0.0f, 0.0f, 0.0f));   // 色と塗りは、次の TelegraphSystem が書くまで見せない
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

				if (auto* sound = aq::ecs::EntityContext::Get().GetSingletonComponent<MagicSoundComponent>()) { sound->Push(magicIndex, MagicSoundKind::Hit); }
			}


			void RequestWallMark(const MagicDef& def, const rules::GridRayHit& hit, const float height, const float delay)
			{
				if (!def.mark.IsSet() || !hit.hit) { return; }

				// 呼ぶ System(PlayerControlSystem・ProjectileSystem)は一列につながっていて、同時には動かない。
				static uint32_t nextSerial = 0;
				const uint32_t  serial     = nextSerial++;

				// 番号から -1〜+1 のばらつきを作る(無理数の倍数の小数部。続けて撃っても似た値が並ばない)。
				const float spread0 = 2.0f * std::fmod(static_cast<float>(serial % 1024) * 0.618034f, 1.0f) - 1.0f;
				const float spread1 = 2.0f * std::fmod(static_cast<float>(serial % 1024) * 0.754878f, 1.0f) - 1.0f;
				const float roll    = PI + spread0 * ((def.shape == MagicShape::Cone) ? MARK_CONE_ROLL : PI);   // PI で画像の上が壁の上になる
				const float size    = def.mark.size * (1.0f + spread1 * MARK_SIZE_VARIANT);

				// デカールはローカルの -Y へ貼る。+Y を壁の面の向きへ合わせる(傾き → 立てる → 面の向き)。
				aq::math::Quaternion rollRotation, standRotation, yawRotation;
				rollRotation.SetRotation(aq::math::Vector3::Up, roll);
				standRotation.SetRotation(aq::math::Vector3(1.0f, 0.0f, 0.0f), PI * 0.5f);
				yawRotation.SetRotation(aq::math::Vector3::Up, std::atan2(hit.normalX, hit.normalZ));
				const aq::math::Quaternion rotation = rollRotation * standRotation * yawRotation;

				const aq::math::Vector3 position(hit.x, height, hit.z);
				const std::string       texture  = def.mark.texture;
				const std::string       id       = def.id;
				const float             lifetime = def.mark.lifetime + delay;
				const int32_t           cellX    = hit.cellX;
				const int32_t           cellZ    = hit.cellZ;

				aq::ecs::EntityContext::Get().RequestCreateEntity<aq::ecs::DecalComponent, EffectComponent, WallMarkComponent>(
					[=](aq::ecs::Entity entity)
					{
						auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
						auto* decal     = entity.GetComponent<aq::ecs::DecalComponent>();
						auto* effect    = entity.GetComponent<EffectComponent>();
						auto* mark      = entity.GetComponent<WallMarkComponent>();
						if (transform == nullptr || decal == nullptr || effect == nullptr || mark == nullptr) { return; }

						transform->position = position;
						transform->rotation = rotation;

						decal->SetTexturePath(texture.c_str());
						decal->SetSize(aq::math::Vector3(size, MARK_DEPTH, size));
						decal->SetAngleFadeMin(MARK_ANGLE_FADE_MIN);
						decal->SetOpacity(0.0f);   // 濃さは EffectSystem が書くまで見せない

						mark->serial = serial;
						mark->cellX  = cellX;
						mark->cellZ  = cellZ;
						mark->age    = -delay;

						effect->remaining = lifetime;
						effect->kind      = FxKind::Mark;
						for (uint32_t i = 0; i + 1 < sizeof(effect->label) && i < id.size(); ++i) { effect->label[i] = id[i]; }
					});

				// 自動確認用。書式は固定(07 §11)。
				aq::StartupMarkf("[md] mark: spawn magic=%s pos=(%.2f,%.2f,%.2f) normal=(%.0f,%.0f)", def.id.c_str(),
				                 static_cast<double>(position.x), static_cast<double>(position.y), static_cast<double>(position.z),
				                 static_cast<double>(hit.normalX), static_cast<double>(hit.normalZ));
			}
		}
	}
}
