#pragma once
#include "Data/FxDef.h"
#include "Data/MagicTable.h"
#include "ECS/MagicComponents.h"
#include "Rules/GridCollision.h"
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
			 * followOwner: 毎フレーム、持ち主の足元(XZ)へ動かす(12 §3)
			 * ownerMustCast: 持ち主が魔法を唱えなくなったら EffectSystem が破棄する(14 §3.1)
			 * @return 積んだら true
			 */
			bool RequestFx(const FxDef& fx, const FxKind kind, const char* label, const aq::math::Vector3& position, const float yaw,
			               const aq::ecs::EntityHandle owner = {}, const bool ownerMustWindup = false,
			               const bool followOwner = false, const bool ownerMustCast = false);


			/**
			 * 部屋のあちこちへ演出を散らし始める(14 §5.1)。作成は遅延コマンドで積み、場所は EffectSystem が 1 つずつ選ぶ。
			 * length は光線の長さ [m](0 なら光線ではない)。指定が無い魔法なら何もしない
			 */
			void RequestScatter(const MagicScatter& scatter, const float originX, const float originZ, const float yaw, const float length);


			/** 範囲の魔法で、パーティクルの指定が無いときの平たい箱(短い時間だけ出す)の作成を遅延コマンドで積む。size は (幅, 厚み, 奥行き) */
			void RequestAreaBox(const aq::math::Vector3& position, const aq::math::Vector3& size, const float yaw, const aq::math::Vector4& color);


			/**
			 * 攻撃の予測(地面に敷く円か扇)の作成を遅延コマンドで積む(08 §2.5)。
			 * エンティティは BoxStaticMeshComponent(GroundDisc の板)+ EffectComponent + TelegraphComponent。
			 * 持ち主(owner)が予備動作でなくなったら EffectSystem が破棄する。経過と見た目は TelegraphSystem が書く。
			 * position は敵の足元(XZ を使い、高さは床の少し上に固定。以後は TelegraphSystem が持ち主を追わせる)。
			 * yaw は扇の向き [rad]、angleDeg は扇の全幅 [度](0 なら円)。radius は攻撃が届く半径 [m]、duration は予備動作の長さ [秒]。
			 * label はログ用の名前(23 文字までコピーする)。
			 */
			void RequestTelegraph(const aq::math::Vector3& position, const float yaw, const float radius, const float angleDeg,
			                      const float duration, const aq::ecs::EntityHandle owner, const char* label);


			/**
			 * 弾が消えた位置に、その魔法の hit を出す(07 D-6)。弾の `consumed` を立てた場所(ProjectileSystem と CombatSystem)で呼ぶ。
			 * 当たった音も頼む(14 §5.4)。魔法が表に無ければ何もしない。hit の指定がなければ演出は出さない。
			 */
			void RequestProjectileHitFx(const MagicTable* magicTable, const int32_t magicIndex, const aq::math::Vector3& position);


			/**
			 * 魔法が当たった壁に残す痕(デカール)の作成を遅延コマンドで積む(07 §11)。
			 * エンティティは DecalComponent + EffectComponent + WallMarkComponent。濃さと片付けは EffectSystem。
			 * 魔法に mark の指定が無い・壁に当たっていない(hit.hit が false)なら何もしない。
			 * hit は当たった面(rules::RaycastGrid)、height は痕の中心の高さ [m]、delay は見せるまでの時間 [秒]。
			 */
			void RequestWallMark(const MagicDef& def, const rules::GridRayHit& hit, const float height, const float delay);
		}
	}
}
