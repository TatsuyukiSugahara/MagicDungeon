#include "stdafx.h"
#include "GameModule.h"
#include "MagicDungeon/MagicDungeonModule.h"
#include "Platform/Common/DebugOutput.h"


namespace app
{
	void RegisterAppModules(aq::AppModuleRegistry& registry)
	{
		// アプリ名(保存先フォルダ名・logcat タグ)。保存先が決まる前に設定する(Editor もここを通る)
		aq::SetAppName("MagicDungeon");

		// 名前は MagicDungeonModule::GetName と揃える(起動引数 -app= と照合する)。1 本だけなので、引数なしの起動もこれになる
		registry.Register("MagicDungeon", []
			{
				return std::make_unique<md::MagicDungeonModule>();
			});
	}
}
