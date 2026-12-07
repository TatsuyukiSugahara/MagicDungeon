#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * 魔法の演出(EffectComponent)の残り時間を減らし、0 になったら破棄の遅延コマンドを積む。
			 * FloatingTextSystem と同じく、一時停止中・結果が出たあとも動かす(残った演出が消えるように)
			 */
			class EffectSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
