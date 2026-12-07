#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #2 移動の目標速度と向き、物理攻撃(自分の AttackIntent に扇を書く)、無敵時間と再使用待ちを減らす(02 §6)。
			 * スロットの切り替え、MP の自然回復、魔法の再使用待ち、魔法の発動(Cone / Nova は AttackIntent に書き、
			 * Projectile は弾の作成の遅延コマンドを積む。Cone / Nova の演出も遅延コマンドで作る)
			 */
			class PlayerControlSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
