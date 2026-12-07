#include "stdafx.h"
#include "MagicDungeonModule.h"
#include "MagicDungeon/Flow/DungeonFlow.h"
#include "UI/Font/FontAssetCache.h"

namespace app
{
	namespace md
	{
		namespace
		{
			/** 仮の画面が使う日本語フォント(全文字版) */
			static const char* UI_FONT_PATH = "Assets/Font/CorporateLogo/atlas.json";

			/** 画面の背景の単色塗りに使う白テクスチャ(1x1) */
			static const char* WHITE_TEXTURE_PATH = "Assets/UI/Textures/white.png";
		}


		// unique_ptr<DungeonFlow> の破棄に完全型が必要なため、ここで定義する。
		MagicDungeonModule::MagicDungeonModule()
		{
		}


		MagicDungeonModule::~MagicDungeonModule()
		{
		}


		bool MagicDungeonModule::OnInitialize(aq::AppHost& host)
		{
			GameInput::Initialize();

			// 画面のフォントと背景テクスチャの先読み。未ロードの間はテキストが描画されないので、早く始めておく。
			// 状態機械の生成と開始は OnPlayBegin。
			aq::ui::FontAssetCache::Get().Load(UI_FONT_PATH);
			aq::res::ResourceManager::Get().Load<aq::res::GPUResource>(WHITE_TEXTURE_PATH);

			// 標準の描画構成(Shadow + Deferred + PostProcess + Sky)。影・IBL などは既定のまま。
			{
				auto builder = host.BuildStandardPipeline();

				// Build 失敗(nullptr)は黙って続けると全描画が消えるので、初期化失敗として返す。
				if (!host.SetRenderPipeline(builder.Build(aq::Engine::Get().GetRenderWidth(),
				                                          aq::Engine::Get().GetRenderHeight()))) {
					return false;
				}
			}

			return true;
		}


		void MagicDungeonModule::OnPlayBegin()
		{
			// 再生のたびに作り直す。画面の登録とタイトルの表示は DungeonFlow::Initialize。
			flow_ = std::make_unique<DungeonFlow>();
			flow_->Initialize();
		}


		void MagicDungeonModule::OnPlayEnd()
		{
			if (flow_) {
				flow_->Finalize();
				flow_.reset();
			}
		}


		void MagicDungeonModule::OnFinalize()
		{
			if (flow_) {
				flow_->Finalize();
				flow_.reset();
			}
			GameInput::Finalize();
		}


		void MagicDungeonModule::OnUpdate()
		{
			if (flow_) {
				flow_->Update(aq::Engine::GetDeltaTime());
			}
		}


		void MagicDungeonModule::OnRegister()
		{
			// P0 時点ではエンジン標準以外の System は登録しない(固有の System は P1 以降で足す)。
			aq::StartupMark("[md] 登録した System なし(エンジン標準のみ)");
		}
	}
}
