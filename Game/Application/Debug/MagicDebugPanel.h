#pragma once
#ifdef AQ_DEBUG_IMGUI
#include "Core/IDebugRenderable.h"
#include <cstdint>


namespace app
{
	namespace md
	{
		/**
		 * アプリ専用のデバッグウィンドウ: 魔法の獲得(14 §5.2)。メニューバーの MagicDungeon > Magic で開く。
		 * 属性 × 段階の表から、魔法を選んで手に入れる・スロットへ入れる・全部外す。ダンジョンの中だけで使える。
		 * エンジンの ImGui は日本語の字形を持たないので、表示は英数字だけにする
		 */
		class MagicDebugPanel : public aq::IDebugRenderable
		{
		private:
			/** 入れる先のスロット(0〜2)。-1 は宝箱と同じ決まり(空いていれば入る) */
			int32_t targetSlot_ = -1;

			/** 獲得の演出を出すか */
			bool showNotice_ = true;

			bool show_ = false;


		public:
			void DebugRenderMenu() override;
			void DebugRender()     override;
			void RenderContent()   override;
			const char* GetDebugLabel()    const override { return "Magic"; }
			const char* GetDebugCategory() const override { return "MagicDungeon"; }
		};
	}
}
#endif
