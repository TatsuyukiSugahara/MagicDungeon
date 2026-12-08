#pragma once
#include <string>
#include <vector>
#include "Util/SimpleJson.h"


namespace app
{
	namespace md
	{
		/**
		 * エフェクト 1 つ(03 §2.1、07、08)。file は `.particle` のパス、lifetime は演出を破棄するまでの秒数(魔法の body は 0)。
		 * file が空なら「指定なし」(今までの見た目)。魔法・敵・主人公の物理攻撃の fx が共通で使う。
		 */
		struct FxDef
		{
			std::string file;
			float       lifetime = 0.0f;

			bool IsSet() const { return !file.empty(); }
		};


		/** error を「パス: 項目: 理由」の形で埋めて false を返す */
		bool Fail(const std::string& path, const std::string& item, const std::string& reason, std::string& error);

		/** obj の項目名が allowed のどれかであること(知らない項目名はエラー。項目名は prefix を付けて報告する) */
		bool CheckKeys(const aq::util::JsonValue& obj, const std::vector<std::string>& allowed, const std::string& path, const std::string& prefix, std::string& error);

		/**
		 * fx の項目 1 つ(fx[key])を読む。file は空でない文字列。hasLifetime が true なら lifetime(0 より大きい数)が必須、
		 * false なら lifetime を書いてはいけない(魔法の body)。fx[key] が無いときの呼び出しは呼び出し側が避ける(あるときだけ呼ぶ)。
		 * prefix は "magics[0].fx." のような親の名前。
		 */
		bool ReadFxDef(const aq::util::JsonValue& fx, const char* key, bool hasLifetime, const std::string& path, const std::string& prefix,
		               FxDef& out, std::string& error);
	}
}
