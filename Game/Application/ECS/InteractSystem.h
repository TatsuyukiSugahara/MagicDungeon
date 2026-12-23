#pragma once
#include "Data/MagicTable.h"
#include "ECS/PlayerComponents.h"
#include "Rules/Magic.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * 魔法を 1 つ渡す(01 §4.2)。割り当ては rules::AcquireMagic だけが決め、持っていた魔法なら MP を全回復する(U-02)。
			 * 新しい魔法は獲得の演出(11 §18.4)、持っていた魔法は通知(04 §2)で知らせる。notification が nullptr なら知らせない。
			 * magicIndex は magicTable の範囲の中であること。宝箱と、デバッグの獲得(MagicDebugPanel)が使う
			 */
			rules::AcquireOutcome GiveMagic(const MagicTable& magicTable, const int32_t magicIndex, rules::MagicInventory& inventory,
			                                PlayerStatsComponent& stats, NotificationComponent* notification);


			/**
			 * #8 プレイヤーの近くの宝箱 / 階段に調べる入力があれば処理する(02 §6)。
			 * 宝箱(1 秒の長押し。10)→ rules::AcquireMagic → 通知(持っていた魔法なら MP 全回復)。宝箱を優先し、宝箱が無ければ
			 * 階段の縁で調べた(Confirm)印(InteractComponent)を立てる。長押しの状態と DualSense のトリガー抵抗・振動も扱う。近さの条件は FindInteractTarget(Interaction.h)
			 */
			class InteractSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;
			};
		}
	}
}
