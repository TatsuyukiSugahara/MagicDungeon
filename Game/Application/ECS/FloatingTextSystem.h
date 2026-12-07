#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #13 頭上の文字の残り時間を減らし、上へ動かす。0 になったら破棄の遅延コマンドを積む(02 §6)。
			 * 一時停止中・結果が出たあとも動かす(残った文字が消えるように)
			 */
			class FloatingTextSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
