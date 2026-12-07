#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #4 Mover の速度で動かし、マス目で押し戻す(02 §4・§6)。敵どうしは重ならないよう押し合う。
			 * プレイヤーのマスが変わったら、自動確認用のログを出す
			 */
			class MovementSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
