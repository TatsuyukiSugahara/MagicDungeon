#pragma once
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
			const char* GetMagicFxKindName(const MagicFxKind kind);


			/**
			 * パーティクルの演出(`.particle` 1 つ)の作成を遅延コマンドで積む(System の中では CreateEntity しない。02 §6)。
			 * 作られるのはこのフレームの System がすべて終わったあとなので、次のフレームから出る。
			 * エンティティは ParticleEmitterComponent + EffectComponent。EffectSystem が fx.lifetime が過ぎたら破棄する。
			 * 向き(yaw)はエミッタの回転になる(エンジンが HierarchicalTransform の回転を使う。06 §2.4 E-B)。
			 * fx が指定なし(IsSet が false)なら何もしない。
			 * @return 積んだら true
			 */
			bool RequestMagicFx(const MagicFxDef& fx, const MagicFxKind kind, const int32_t magicIndex, const char* magicId,
			                    const aq::math::Vector3& position, const float yaw);


			/**
			 * 弾が消えた位置に、その魔法の hit を出す(06 D-6)。弾の `consumed` を立てた場所(ProjectileSystem と CombatSystem)で呼ぶ。
			 * 魔法が表に無い・hit の指定がなければ何もしない。
			 */
			void RequestProjectileHitFx(const MagicTable* magicTable, const int32_t magicIndex, const aq::math::Vector3& position);
		}
	}
}
