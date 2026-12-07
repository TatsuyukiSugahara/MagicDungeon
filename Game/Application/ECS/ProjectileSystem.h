#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #5 弾を動かす(02 §6)。壁のマスに入る・射程が尽きる → 消えた印 + 破棄の遅延コマンド。
			 * 1 フレームの移動量が弾の半径を超えるときは小さく分けて壁を判定する(すり抜け防止)
			 */
			class ProjectileSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
