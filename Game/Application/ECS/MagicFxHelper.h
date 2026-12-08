#pragma once
#include "Data/FxDef.h"
#include "Data/MagicTable.h"
#include "ECS/MagicComponents.h"
#include <cstdint>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/** ログに出す種類の名前(書式は固定。06 §5.1) */
			const char* GetFxKindName(const FxKind kind);


			/**
			 * パーティクルの演出(`.particle` 1 つ)の作成を遅延コマンドで積む(System の中では CreateEntity しない。02 §6)。
			 * 作られるのはこのフレームの System がすべて終わったあとなので、次のフレームから出る。
			 * エンティティは ParticleEmitterComponent + EffectComponent。EffectSystem が fx.lifetime が過ぎたら破棄する。
			 * 向き(yaw)はエミッタの回転になる(エンジンが HierarchicalTransform の回転を使う。06 §2.4 E-B)。
			 * fx が指定なし(IsSet が false)なら何もしない。
			 * label はログ用の名前(魔法の ID・敵の ID。23 文字までコピーする)。
			 * owner / ownerMustWindup: 持ち主が予備動作でなくなったら EffectSystem が破棄する(08 §2.3)。
			 * @return 積んだら true
			 */
			bool RequestFx(const FxDef& fx, const FxKind kind, const char* label, const aq::math::Vector3& position, const float yaw,
			           const aq::ecs::EntityHandle owner = {}, const bool ownerMustWindup = false);


			/**
			 * 弾が消えた位置に、その魔法の hit を出す(07 D-6)。弾の `consumed` を立てた場所(ProjectileSystem と CombatSystem)で呼ぶ。
			 * 魔法が表に無い・hit の指定がなければ何もしない。
			 */
			void RequestProjectileHitFx(const MagicTable* magicTable, const int32_t magicIndex, const aq::math::Vector3& position);
		}
	}
}
