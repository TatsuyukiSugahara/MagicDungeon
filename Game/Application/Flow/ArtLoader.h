#pragma once
#include "Resource/Resource.h"
#include <memory>
#include <vector>


namespace app
{
	namespace md
	{
		/**
		 * ワールドを作る前に読んでおく絵のアセット(ART_TABLE。床・壁・天井・松明・がれき・宝箱・扉・階段)の読み込み(11 §16.4.2)。
		 * Start で全部の読み込みを始め、IsDone / HasError で待ち、読み終えたら Take で一覧を受け取る。
		 * メインスレッド専用(ResourceManager への読み込み依頼と状態の確認を、呼び出し側のスレッドで行う。スレッドセーフではない)。
		 */
		class ArtLoader
		{
		private:
			/** 読み込み中・読み込み済みの絵のアセット(並びは ART_TABLE と同じ) */
			std::vector<std::shared_ptr<aq::res::ResourceBase>> resources_;


		public:
			/** 表の全部の読み込みを始める。前の一覧は捨てる */
			void Start();

			/** 一覧を捨てる */
			void Clear();

			/** 全部読み終わった、またはどれかが失敗した(待つ必要がなくなった) */
			bool IsDone() const;

			/** どれかが失敗している(読み込みが無効、または失敗) */
			bool HasError() const;

			/** 表の順で最初に失敗したもののパス。無ければ nullptr */
			const char* GetFailedPath() const;

			/** 読んだリソースの一覧を渡す。自分は空になる */
			std::vector<std::shared_ptr<aq::res::ResourceBase>> Take();
		};
	}
}
