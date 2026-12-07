#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #9 階段で調べた印(InteractSystem が立てる InteractComponent)があり、HP が 1 以上なら結果を Cleared にする(02 §6)
			 */
			class StairsSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
