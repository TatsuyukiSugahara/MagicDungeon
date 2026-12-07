#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #1 GameInput → PlayerInputComponent(02 §6)。一時停止中・結果が出たあとも動かす
			 */
			class PlayerInputSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
