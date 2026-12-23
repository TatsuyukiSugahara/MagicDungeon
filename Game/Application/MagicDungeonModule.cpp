#include "stdafx.h"
#include "MagicDungeonModule.h"
#include "Core/DebugUI.h"
#include "Debug/MagicDebugPanel.h"
#include "ECS/ChestLidSystem.h"
#include "ECS/CombatSystem.h"
#include "ECS/DoorSystem.h"
#include "ECS/DungeonCameraSystem.h"
#include "ECS/EffectSystem.h"
#include "ECS/TelegraphSystem.h"
#include "ECS/EnemyAISystem.h"
#include "ECS/EnemyAnimationSystem.h"
#include "ECS/FloatingTextSystem.h"
#include "ECS/InteractSystem.h"
#include "ECS/MovementSystem.h"
#include "ECS/PlayerAnimationSystem.h"
#include "ECS/PlayerControlSystem.h"
#include "ECS/PlayerHealthSystem.h"
#include "ECS/PlayerInputSystem.h"
#include "ECS/ProjectileSystem.h"
#include "ECS/StairsSystem.h"
#include "ECS/TorchLightSystem.h"
#include "Flow/DungeonFlow.h"
#include "Types.h"
#include "Component/AnimationComponentSystem.h"
#include "Component/ParticleComponentSystem.h"
#include "UI/Font/FontAssetCache.h"
#include "Rendering/Pipeline/Passes/OutlinePass.h"
#include "Rendering/Pipeline/Passes/SkyPass.h"
#include "Rendering/Sky/SkyRenderer.h"
#include "Rendering/Pipeline/Passes/UIPass.h"

namespace app
{
	namespace md
	{
		namespace
		{
			/** 本文のフォント(MagicDungeon.textstyle.json の fontPath と同じ)。見出しのフォントは、タイトルが出てから TitleState が読む */
			static const char* UI_FONT_PATH = "Assets/Font/BIZUDPGothic/atlas.json";

			/** 最初に見せる絵。フォント(1 つ 1 秒ほどかかる)より先に読み始める */
			static const char* TITLE_LOGO_PATH = "Assets/MagicDungeon/UI/md_title_logo.png";

			/** 画面の背景の単色塗りに使う白テクスチャ(1x1) */
			static const char* WHITE_TEXTURE_PATH = "Assets/UI/Textures/white.png";

			/**
			 * 影を落とす範囲(正射影の幅と高さ)[m]。影を落とすのは主人公だけ(02 §8.2)なので、主人公の周りだけを
			 * 細かく取る。範囲の中心は InGameState が毎フレーム主人公の位置に合わせる
			 */
			static constexpr float SHADOW_RANGE = 24.0f;

			/** 影のライトの近平面・遠平面 [m](ライトは範囲の中心から遠平面の半分だけ離れた位置に置かれる) */
			static constexpr float SHADOW_NEAR = 1.0f;
			static constexpr float SHADOW_FAR  = 60.0f;

			/**
			 * 輪郭線(09 §10)。トゥーンの物(主人公・宝箱・階段・扉)の外形と折り目だけに引く。
			 * 色は紺に近い黒。太さ 1 px・折り目の閾値 0.5(髪の中の細かい線を減らす)は、デバッグ UI で見てユーザーが決めた(2026-12-11)
			 */
			static const aq::math::Vector3 OUTLINE_COLOR     = { 0.06f, 0.04f, 0.10f };
			static constexpr float         OUTLINE_INTENSITY = 0.85f;
			static constexpr float         OUTLINE_THRESHOLD = 0.5f;
			static constexpr int32_t       OUTLINE_THICKNESS = 1;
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

			// グループのビットにデバッグ表示用の名前を付ける(06 §1)
			group::RegisterGroupNames();

#ifdef AQ_DEBUG_IMGUI
			if (aq::DebugUI::IsAvailable()) {
				magicDebugPanel_ = std::make_unique<MagicDebugPanel>();
				aq::DebugUI::Get().Register(magicDebugPanel_.get());
			}
#endif

			// 画面のフォントと背景テクスチャの先読み。未ロードの間はテキストが描画されないので、早く始めておく。
			// 状態機械の生成と開始は OnPlayBegin。
			aq::res::ResourceManager::Get().Load<aq::res::GPUResource>(WHITE_TEXTURE_PATH);
			aq::res::ResourceManager::Get().Load<aq::res::GPUResource>(TITLE_LOGO_PATH);
			aq::ui::FontAssetCache::Get().Load(UI_FONT_PATH);

			// 標準の描画構成(Shadow + Deferred + PostProcess + Sky)。影の範囲だけ主人公の周りに狭める。IBL などは既定のまま。
			{
				aq::RendererPreset preset;
				preset.shadow.orthoWidth  = SHADOW_RANGE;
				preset.shadow.orthoHeight = SHADOW_RANGE;
				preset.shadow.nearPlane   = SHADOW_NEAR;
				preset.shadow.farPlane    = SHADOW_FAR;

				auto builder = host.BuildStandardPipeline(preset);

				// トゥーンの物だけに輪郭線を引く(09 §10。エンジンのトゥーン設計)。UI の前に挿す
				{
					auto outline = std::make_unique<aq::rendering::OutlinePass>();
					outline->SetToonOnly(true);
					outline->SetColor(OUTLINE_COLOR);
					outline->SetIntensity(OUTLINE_INTENSITY);
					outline->SetThreshold(OUTLINE_THRESHOLD);
					outline->SetThickness(OUTLINE_THICKNESS);
					builder.InsertBefore<aq::rendering::UIPass>(std::move(outline));
				}

				// Build 失敗(nullptr)は黙って続けると全描画が消えるので、初期化失敗として返す。
				auto pipeline = builder.Build(aq::Engine::Get().GetRenderWidth(), aq::Engine::Get().GetRenderHeight());

				// 空は黒くする。ダンジョンは天井で閉じていて、壁が透けた先に見えるだけなので、明るいと穴が開いたように見える(09 §3)。
				// 空を外すと、画面を塗りつぶす色(白)が見えてしまう
				if (pipeline) {
					if (auto* sky = pipeline->Find<aq::rendering::SkyPass>()) {
						sky->GetSkyRenderer()->SetTint({ 0.0f, 0.0f, 0.0f, 1.0f });
					}
				}
				if (!host.SetRenderPipeline(std::move(pipeline))) {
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
#ifdef AQ_DEBUG_IMGUI
			if (magicDebugPanel_) {
				if (aq::DebugUI::IsAvailable()) { aq::DebugUI::Get().Unregister(magicDebugPanel_.get()); }
				magicDebugPanel_.reset();
			}
#endif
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
			auto& context = aq::ecs::EntityContext::Get();

			// 02 §6 の表の順に一列につなぐ(同じ Component を書く System を並走させないため)。
			// EffectSystem(演出の寿命)と TelegraphSystem(攻撃予測円)は 02 §6 の表の最後(#14・#15)。
			context.AddSystem<ecs::PlayerInputSystem>();
			context.AddSystem<ecs::PlayerControlSystem,   ecs::PlayerInputSystem>();
			context.AddSystem<ecs::EnemyAISystem,         ecs::PlayerControlSystem>();
			context.AddSystem<ecs::MovementSystem,        ecs::EnemyAISystem>();
			context.AddSystem<ecs::ProjectileSystem,      ecs::MovementSystem>();
			context.AddSystem<ecs::CombatSystem,          ecs::ProjectileSystem>();
			context.AddSystem<ecs::PlayerHealthSystem,    ecs::CombatSystem>();
			context.AddSystem<ecs::InteractSystem,        ecs::PlayerHealthSystem>();
			context.AddSystem<ecs::StairsSystem,          ecs::InteractSystem>();
			context.AddSystem<ecs::DoorSystem,            ecs::StairsSystem>();
			context.AddSystem<ecs::DungeonCameraSystem,   ecs::DoorSystem>();
			context.AddSystem<ecs::PlayerAnimationSystem, ecs::DungeonCameraSystem>();
			context.AddSystem<ecs::EnemyAnimationSystem,  ecs::PlayerAnimationSystem>();   // 09 §14.3(モデルのある敵のアニメ)
			context.AddSystem<ecs::FloatingTextSystem,    ecs::EnemyAnimationSystem>();
			context.AddSystem<ecs::EffectSystem,          ecs::FloatingTextSystem>();
			context.AddSystem<ecs::TelegraphSystem,       ecs::EffectSystem>();

			// 松明の灯り(09 §11.9.2)。LightManager を書く DungeonCameraSystem(遮る物の透過の注目点)の後に動かす。
			context.AddSystem<ecs::TorchLightSystem>();
			context.AddDependency<ecs::TorchLightSystem, ecs::DungeonCameraSystem>();

			// 宝箱のふた(09 §11.2)。InteractSystem が開けた宝箱のふたを回し、そのフレームのワールド変換へ載せる。
			context.AddSystem<ecs::ChestLidSystem>();
			context.AddDependency<ecs::ChestLidSystem, ecs::InteractSystem>();

			// エンジンの System との順: 動かした Transform をワールド変換へ、切り替えたアニメをその
			// フレームのアニメ更新へ、動かしたカメラをそのフレームの描画へ載せる。
			context.AddDependency<aq::ecs::HierarcicalTransformSystem, ecs::MovementSystem>();
			context.AddDependency<aq::ecs::HierarcicalTransformSystem, ecs::ProjectileSystem>();
			context.AddDependency<aq::ecs::HierarcicalTransformSystem, ecs::DoorSystem>();
			context.AddDependency<aq::ecs::HierarcicalTransformSystem, ecs::ChestLidSystem>();
			context.AddDependency<aq::ecs::ParticleSystem,             ecs::EffectSystem>();   // 07 D-10: エミッタの停止を先に決める
			context.AddDependency<aq::ecs::AnimationSystem,            ecs::PlayerAnimationSystem>();
			context.AddDependency<aq::ecs::AnimationSystem,            ecs::EnemyAnimationSystem>();
			context.AddDependency<aq::ecs::RenderSystem,               ecs::TelegraphSystem>();   // 08 §2.5: 予測円の fill を書いてから描画項目を集める
			context.AddDependency<aq::ecs::RenderSystem,               ecs::DungeonCameraSystem>();

			// 自動確認用(AquaDash の System が混ざっていないこと。02 §9)。
			aq::StartupMark("[md] 登録した System: PlayerInputSystem -> PlayerControlSystem -> EnemyAISystem -> MovementSystem"
			                " -> ProjectileSystem -> CombatSystem -> PlayerHealthSystem -> InteractSystem -> StairsSystem"
			                " -> DoorSystem -> DungeonCameraSystem -> PlayerAnimationSystem -> EnemyAnimationSystem -> FloatingTextSystem -> EffectSystem -> TelegraphSystem"
			                ", DungeonCameraSystem -> TorchLightSystem, InteractSystem -> ChestLidSystem(+ エンジン標準)");
		}
	}
}
