#pragma once
#include "ECS/CombatComponents.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * 敵の予備動作の点滅の色(01 §2.3)。ふだんの色は属性の表示色(GetAttributeColor。01 §3.1)で、
			 * 予備動作の間は属性色とこの色を交互にする
			 */
			static const aq::math::Vector4 ENEMY_FLASH_COLOR = { 1.0f, 0.3f, 0.2f, 1.0f };


			/**
			 * 敵の見た目に色の種類 colorState の色を書く(08 §2.3・09 §14.3)。箱(BoxStaticMeshComponent)なら SetColor、
			 * モデル(SkeletalMeshComponent)なら SkeletalMesh::SetTintColor で色を重ねる(強さは色の種類ごと)。
			 * EnemyAISystem と、作った時点の色(Base)を書く DungeonFlow が使い、色と強さの値をここ 1 か所に持つ。
			 * baseTint は、モデルにふだん(Base)属性の色を重ねる強さ(EnemyModelDef::tint。負なら共通の値)。
			 * どちらも持たないエンティティには何もしない。
			 */
			void ApplyEnemyColor(const aq::ecs::Entity& entity, EnemyColorState colorState, Attribute attribute, const AttributeTable* attributeTable,
			                     float baseTint);


			/**
			 * 敵の攻撃の抽選を始める(09 §16.3.1)。DungeonFlow が敵を作ったときに 1 回呼び、最初の攻撃を選ぶ。
			 * @param seed 乱数の種(敵ごとに変える。0 でもよい)
			 */
			void InitializeEnemyAttack(EnemyComponent& enemy, const EnemyDef& def, uint32_t seed);




			/**
			 * #3 敵の状態機械(01 §2.3・02 §6)。待機 → 追跡 → 予備動作 → 攻撃 → 追跡、ひるみ。
			 * 攻撃は予備動作の終わりに自分の AttackIntent に円か扇を書く。予備動作の間は色を点滅させる
			 */
			class EnemyAISystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
