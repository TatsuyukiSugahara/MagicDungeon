#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #7 プレイヤーの HP が 0 以下 → 結果を Dead にする(02 §6)。StairsSystem より前に置き、死亡を優先する
			 */
			class PlayerHealthSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
