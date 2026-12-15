#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #8 プレイヤーの近くの宝箱 / 階段に調べる入力があれば処理する(02 §6)。
			 * 宝箱(1 秒の長押し。10)→ rules::AcquireMagic → 通知(持っていた魔法なら MP 全回復)。宝箱を優先し、宝箱が無ければ
			 * 階段のマスの上で調べた(Confirm)印(InteractComponent)を立てる。長押しの状態と DualSense のトリガー抵抗・振動も扱う。近さの条件は FindInteractTarget(Interaction.h)
			 */
			class InteractSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
