#pragma once

namespace aq { class AppModuleRegistry; }

namespace app
{
	/**
	 * このゲームのモジュールをレジストリへ登録する。エントリ(各プラットフォームの main と Editor の main)が
	 * Engine::Initialize より前に呼ぶ(設計書/リポジトリ分離設計.md §4.3 の契約)。
	 * アプリ名(保存先フォルダ名など)もここで設定する。
	 */
	void RegisterAppModules(aq::AppModuleRegistry& registry);
}
