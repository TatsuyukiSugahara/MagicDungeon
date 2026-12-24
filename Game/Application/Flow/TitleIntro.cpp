#include "stdafx.h"
#include "TitleIntro.h"
#include "Component/AnimationComponentSystem.h"
#include "Component/ParticleComponentSystem.h"
#include "ECS/DungeonObjectComponents.h"
#include "ECS/MagicFxHelper.h"
#include "ECS/PlayerAnimationSystem.h"
#include "Flow/DungeonFlow.h"
#include "Sound/SoundEngine.h"
#include <algorithm>
#include <cmath>
#include <string>


namespace app
{
	namespace md
	{
		namespace
		{
			/** 進行の時刻 [秒](決定から。13 §3) */
			static constexpr float CAST_TIME    = 0.03f;   // GrandCast の 56 コマ目(放つ)が BLAST_TIME に来る(make_intro.py の RELEASE)
			static constexpr float ORB_TIME     = 0.30f;   // 9 コマ目で掲げきる
			static constexpr float ABSORB_START = 0.35f;
			static constexpr float ABSORB_END   = 1.10f;
			static constexpr float SILENCE_TIME = 1.75f;
			static constexpr float BLAST_TIME   = 1.90f;
			static constexpr float BLAST_LEAD   = 0.035f;   // 粒は頼んでから出るまで遅れるので、その分だけ早く頼む
			static constexpr float DASH_TIME    = 2.45f;
			static constexpr float WHITE_TIME   = 3.30f;
			static constexpr float END_TIME     = 3.40f;

			/** 1 フレームに進める量の上限 [秒](長い 1 フレームで発射が飛ばないように) */
			static constexpr float MAX_DT = 1.0f / 30.0f;

			/** 飛ばす: 受け付け始める時刻と、白くなるまでの長さ [秒] */
			static constexpr float SKIP_ENABLE_TIME = 0.25f;
			static constexpr float SKIP_SECONDS     = 0.12f;

			/** 火の玉が飛ぶ長さ [秒](近いほど短い)と、途中で上へふくらむ量 [m] */
			static constexpr float FLIGHT_MIN = 0.35f;
			static constexpr float FLIGHT_MAX = 0.55f;
			static constexpr float FLIGHT_ARC = 0.5f;

			/** 火を集める所(掲げた手の少し上)と、振り下ろして放つ所。足元から 前・右・上 [m](make_intro.py が表示する手の位置から) */
			static constexpr float ORB_ALONG = 0.24f;
			static constexpr float ORB_SIDE  = 0.50f;
			static constexpr float ORB_UP    = 1.74f;
			static constexpr float AIM_ALONG = 0.70f;
			static constexpr float AIM_SIDE  = 0.42f;
			static constexpr float AIM_UP    = 1.12f;

			/** 詠唱と走りへの切り替えの長さ [秒] */
			static constexpr float CAST_BLEND = 0.08f;
			static constexpr float RUN_BLEND  = 0.20f;

			/** リボン: 回り始めと終わりの時刻 [秒]・半径 [m]・高さ [m]・回る数 */
			static constexpr float RIBBON_START       = 0.10f;
			static constexpr float RIBBON_END         = 1.75f;
			static constexpr float RIBBON_RADIUS_LOW  = 1.05f;
			static constexpr float RIBBON_RADIUS_HIGH = 0.62f;
			static constexpr float RIBBON_LOW         = 0.15f;
			static constexpr float RIBBON_HIGH        = 1.75f;
			static constexpr float RIBBON_TURNS       = 2.0f;

			/** 走り: 最高の速さ [m/秒] と、そこまでの加速の長さ [秒] */
			static constexpr float RUN_SPEED      = 9.0f;
			static constexpr float RUN_ACCEL_TIME = 0.45f;

			/** 光の頭: 進む距離 [m] と長さ [秒] */
			static constexpr float HEAD_DISTANCE = 26.0f;
			static constexpr float HEAD_SECONDS  = 0.30f;

			/** 通路の灯り: 最初の位置と間隔(魔女から前へ [m])・高さ・届く距離 [m]・通り過ぎた瞬間と残りの強さ・落ち着くまでの秒数 */
			static constexpr float CORRIDOR_FIRST  = 4.0f;
			static constexpr float CORRIDOR_STEP   = 5.0f;
			static constexpr float CORRIDOR_HEIGHT = 1.8f;
			static constexpr float CORRIDOR_RANGE  = 9.0f;
			static constexpr float CORRIDOR_PEAK   = 9.0f;
			static constexpr float CORRIDOR_REST_NEAR = 0.9f;   // 手前は闇へ戻し、奥ほど明るく残す
			static constexpr float CORRIDOR_REST_FAR  = 5.0f;
			static constexpr float CORRIDOR_DECAY  = 0.32f;

			/** 右手の灯り: 届く距離 [m] と、溜め・静止・発射・発射のあとの強さ */
			static constexpr float HAND_RANGE        = 8.0f;
			static constexpr float HAND_CHARGE_POWER = 2.2f;
			static constexpr float HAND_SILENT_POWER = 0.6f;
			static constexpr float HAND_BLAST_POWER  = 7.0f;
			static constexpr float HAND_AFTER_POWER  = 0.8f;

			/** 色: 吸った火(橙)と発射(白金) */
			static const aq::math::Vector3 FIRE_COLOR  = { 1.0f, 0.55f, 0.22f };
			static const aq::math::Vector3 BLAST_COLOR = { 1.0f, 0.70f, 0.36f };

			/** 環境光とディレクショナルの割合: 暗闇と、発射のあと */
			static constexpr float SCENE_LIGHT_DARK  = 0.10f;
			static constexpr float SCENE_LIGHT_BLAST = 0.30f;

			/** カメラ: 暗闇の置き方、寄る量、発射の反動 [m] と行き帰りの秒数、走りで離される距離 [m] */
			static constexpr float CAMERA_DISTANCE      = 3.0f;
			static constexpr float CAMERA_HEIGHT        = 1.0f;
			static constexpr float CAMERA_TARGET_HEIGHT = 1.45f;
			static constexpr float CAMERA_CREEP         = 0.15f;
			static constexpr float CAMERA_RECOIL        = 0.35f;
			static constexpr float CAMERA_RECOIL_IN     = 0.10f;
			static constexpr float CAMERA_RECOIL_OUT    = 0.40f;
			static constexpr float CAMERA_LAG           = 2.6f;

			/** 発射でカメラを低く左へずらす量 [m](光線が目の高さの真正面だと、点に潰れて線に見えない)と、戻る時刻 [秒]。突入で広げる画角 [度] */
			static constexpr float CAMERA_BLAST_SIDE = -0.60f;
			static constexpr float CAMERA_BLAST_DROP = 0.42f;
			static constexpr float CAMERA_BLAST_BACK = 2.35f;
			static constexpr float CAMERA_DASH_WIDEN = 16.0f;

			/** 突き当たりから迫る光: 始めの距離・終わりの距離(カメラの基準から前へ [m])・高さ [m]・動き出す時刻 [秒] */
			static constexpr float LIGHT_FAR    = 25.0f;
			static constexpr float LIGHT_NEAR   = -1.9f;   // 魔女を追い越し、カメラのすぐ前まで来る
			static constexpr float LIGHT_HEIGHT = 0.95f;   // 低くして、床から昇る形にする
			static constexpr float LIGHT_LAMP   = 2.6f;    // 一緒に動く点光源の高さ [m](低いと床だけが白く飛ぶ)
			static constexpr float LIGHT_POWER  = 9.0f;     // 一緒に動いて壁を照らす点光源の強さ
			static constexpr float LIGHT_START  = 2.25f;

			/** 暗闇で魔女の輪郭を残す灯り: 足元から 前・右・上 [m]、届く距離 [m]、強さ */
			static constexpr float RIM_ALONG = -0.9f;
			static constexpr float RIM_SIDE  = 1.0f;
			static constexpr float RIM_UP    = 1.9f;
			static constexpr float RIM_RANGE = 3.0f;
			static constexpr float RIM_POWER = 2.2f;

			/** 灯りの通し番号の始まり(壁・階段の松明と重ならない番号) */
			static constexpr int32_t LIGHT_SERIAL = 2000;

			/** 粒(Tools/GenerateTitleIntro.py)と、出しておく秒数 */
			static constexpr const char* FLAME_PATH  = "Assets/MagicDungeon/Effects/Intro_Flame.particle";
			static constexpr const char* ORB_PATH    = "Assets/MagicDungeon/Effects/Intro_Orb.particle";
			static constexpr const char* AURA_PATH   = "Assets/MagicDungeon/Effects/Intro_Aura.particle";
			static constexpr const char* RIBBON_PATH = "Assets/MagicDungeon/Effects/Intro_Ribbon.particle";
			static constexpr const char* GATE_PATH   = "Assets/MagicDungeon/Effects/Intro_Gate.particle";
			static constexpr const char* BLAST_PATH  = "Assets/MagicDungeon/Effects/Intro_Blast.particle";
			static constexpr const char* AFTER_PATH  = "Assets/MagicDungeon/Effects/Intro_After.particle";
			static constexpr const char* LIGHT_PATH  = "Assets/MagicDungeon/Effects/Intro_Light.particle";
			static constexpr const char* SPEED_PATH  = "Assets/MagicDungeon/Effects/Intro_Speed.particle";
			static constexpr const char* TEXTURE_FOLDER = "Assets/MagicDungeon/Effects/Textures/";
			static constexpr float       FX_LIFE     = 3.0f;

			/** 音(Tools/GenerateIntroSound.py。並びは Sound と同じ)と、飛ばしたときに消す秒数 */
			static constexpr const char* SOUND_PATHS[] = {
				"Assets/MagicDungeon/Sound/Intro_Absorb.wav",
				"Assets/MagicDungeon/Sound/Intro_Charge.wav",
				"Assets/MagicDungeon/Sound/Intro_Blast.wav",
			};
			static constexpr const char* SOUND_NAMES[]    = { "absorb", "charge", "blast" };
			static constexpr float       SOUND_FADE_OUT   = 0.15f;


			/** value が a から b へ動く間の割合(0〜1) */
			float Rate(const float value, const float a, const float b)
			{
				return std::clamp((value - a) / (b - a), 0.0f, 1.0f);
			}


			/** なめらかに動き出して止まる(0〜1) */
			float Smooth(const float t)
			{
				return t * t * (3.0f - 2.0f * t);
			}


			float Lerp(const float a, const float b, const float t)
			{
				return a + (b - a) * t;
			}


			void SetLight(const aq::ecs::EntityHandle light, const float intensity, const aq::math::Vector3& color)
			{
				auto* torch = aq::ecs::EntityContext::Get().GetComponent<ecs::TorchComponent>(light);
				if (torch == nullptr) { return; }
				torch->lightIntensity = intensity;
				torch->lightColor     = color;
			}


			void MoveTo(const aq::ecs::EntityHandle entity, const aq::math::Vector3& position)
			{
				if (auto* transform = aq::ecs::EntityContext::Get().GetComponent<aq::ecs::TransformComponent>(entity)) { transform->position = position; }
			}


			/** エンティティを消して、ハンドルを無効にする */
			void Remove(aq::ecs::EntityHandle& entity)
			{
				auto& context = aq::ecs::EntityContext::Get();
				if (context.IsValid(entity)) { context.RequestDestroyEntity(entity); }
				entity = aq::ecs::EntityHandle();
			}
		}


		void TitleIntro::Preload()
		{
			resources_.clear();
			images_.clear();
			for (const char* path : { FLAME_PATH, ORB_PATH, AURA_PATH, RIBBON_PATH, GATE_PATH, BLAST_PATH, AFTER_PATH, LIGHT_PATH, SPEED_PATH }) {
				resources_.push_back(aq::res::ResourceManager::Get().Load<aq::res::ParticleSystemData>(path));
			}
			for (const char* path : { "intro_glow.png", "intro_circle.png", "intro_ring.png", "intro_gate.png", "intro_beam.png", "just_glint.png", "just_wave.png" }) {
				images_.push_back(aq::res::ResourceManager::Get().Load<aq::res::GPUResource>((std::string(TEXTURE_FOLDER) + path).c_str()));
			}
			for (const char* path : { "floor_quad.obj", "intro_beam.obj" }) {
				images_.push_back(aq::res::ResourceManager::Get().Load<aq::res::MeshResource>((std::string(TEXTURE_FOLDER) + path).c_str()));
			}
			for (uint32_t i = 0; i < SOUND_COUNT; ++i) { sounds_[i] = aq::res::ResourceManager::Get().Load<aq::sound::SoundClip>(SOUND_PATHS[i]); }
		}


		void TitleIntro::Start(DungeonFlow& flow, const aq::ecs::EntityHandle witch, const aq::math::Vector3& foot,
		                       const aq::math::Vector3& forward, const TitleCamera& camera)
		{
			if (started_) { return; }
			started_     = true;
			witch_       = witch;
			foot_        = foot;
			forward_     = forward;
			cameraStart_ = camera;
			orb_         = Offset(ORB_ALONG, ORB_SIDE, ORB_UP);

			// 奥の松明から順に、間隔を詰めながら消す。
			aq::ecs::Foreach<ecs::TorchComponent>([this](const aq::ecs::Entity& entity, ecs::TorchComponent* torch)
				{
					Flame flame;
					flame.torch = entity.GetHandle();
					flame.from  = torch->lightPosition;
					flame.along = (torch->lightPosition.x - foot_.x) * forward_.x + (torch->lightPosition.z - foot_.z) * forward_.z;
					flames_.push_back(flame);
				});
			std::sort(flames_.begin(), flames_.end(), [](const Flame& a, const Flame& b) { return a.along > b.along; });
			const float last = std::max(1.0f, static_cast<float>(flames_.size()) - 1.0f);
			for (uint32_t i = 0; i < flames_.size(); ++i) {
				Flame& flame   = flames_[i];
				flame.outTime  = Lerp(ABSORB_START, ABSORB_END, std::pow(static_cast<float>(i) / last, 0.75f));
				flame.duration = Lerp(FLIGHT_MIN, FLIGHT_MAX, Rate(std::fabs(flame.along), 0.0f, HEAD_DISTANCE));
			}

			// 右手の灯り。枠が空いて点ききるまで時間がかかるので、強さ 0 で先に置く(13 §4)。
			handLight_ = CreateLight(flow, orb_, HAND_RANGE, LIGHT_SERIAL);
			aq::StartupMarkf("[md] intro: start torches=%u", static_cast<uint32_t>(flames_.size()));
		}


		void TitleIntro::Update(DungeonFlow& flow, const float dt)
		{
			if (!started_ || finished_) { return; }

			// 白くなりきった絵を 1 回描いてから終わる。
			if (GetWhite() >= 1.0f) {
				finished_ = true;
				const int32_t counted = std::max(static_cast<int32_t>(1), frameCount_ - 3);
				aq::StartupMarkf("[md] intro: end t=%.2f dt max=%.1fms avg=%.1fms", static_cast<double>(time_),
				                 static_cast<double>(maxDt_ * 1000.0f), static_cast<double>(sumDt_ / static_cast<float>(counted) * 1000.0f));
				return;
			}

			if (++frameCount_ > 3) {
				maxDt_  = std::max(maxDt_, dt);
				sumDt_ += dt;
			}

			const float step = std::min(dt, MAX_DT);
			if (skipTime_ >= 0.0f) {
				// 飛ばしたあとは、その場の絵のまま白くする。
				skipTime_ += step;
				return;
			}

			time_ += step;
			RunSteps(flow);
			UpdateFlames(flow);
			UpdateRibbons();
			UpdateWitch(step);
			UpdateLights();
		}


		void TitleIntro::Skip()
		{
			if (!started_ || finished_ || skipTime_ >= 0.0f) { return; }
			if (time_ < SKIP_ENABLE_TIME || time_ >= WHITE_TIME) { return; }

			skipWhite_ = GetWhite();
			skipTime_  = 0.0f;
			if (auto* animation = aq::ecs::EntityContext::Get().GetComponent<aq::ecs::AnimationComponent>(witch_)) { animation->SetPlaySpeed(0.0f); }
			if (aq::sound::SoundEngine::IsAvailable()) {
				for (const auto& handle : playing_) { aq::sound::SoundEngine::Get().FadeOut(handle, SOUND_FADE_OUT); }
			}
			aq::StartupMarkf("[md] intro: skip t=%.2f", static_cast<double>(time_));
		}


		void TitleIntro::RunSteps(DungeonFlow& flow)
		{
			auto* animation = aq::ecs::EntityContext::Get().GetComponent<aq::ecs::AnimationComponent>(witch_);

			const float yaw = std::atan2(forward_.x, forward_.z);
			while (nextStep_ != Step::End) {
				switch (nextStep_) {
				case Step::Cast:
					if (time_ < CAST_TIME) { return; }
					if (animation != nullptr) { animation->Play(aqHash32(ecs::PLAYER_ANIM_GRAND_CAST), false, CAST_BLEND); }
					ecs::RequestFx({ AURA_PATH, FX_LIFE }, ecs::FxKind::Cast, "Intro", foot_, yaw);
					for (int32_t i = 0; i < RIBBON_COUNT; ++i) { ribbons_[i] = CreateEmitter(flow, RIBBON_PATH, foot_); }
					aq::StartupMarkf("[md] intro: cast t=%.2f", static_cast<double>(time_));
					break;

				case Step::Orb:
					if (time_ < ORB_TIME) { return; }
					ecs::RequestFx({ ORB_PATH, FX_LIFE }, ecs::FxKind::Cast, "Intro", orb_, yaw);
					PlaySound(Sound::Absorb);
					break;

				case Step::Dark:
					if (time_ < ABSORB_END) { return; }
					for (int32_t i = 0; i < CORRIDOR_LIGHT_COUNT; ++i) {
						corridorLights_[i] = CreateLight(flow, Offset(CORRIDOR_FIRST + CORRIDOR_STEP * static_cast<float>(i), 0.0f, CORRIDOR_HEIGHT),
						                                 CORRIDOR_RANGE, LIGHT_SERIAL + 1 + i);
					}
					rimLight_ = CreateLight(flow, Offset(RIM_ALONG, RIM_SIDE, RIM_UP), RIM_RANGE, LIGHT_SERIAL + 1 + CORRIDOR_LIGHT_COUNT);
					ecs::RequestFx({ GATE_PATH, FX_LIFE }, ecs::FxKind::Cast, "Intro", foot_, yaw);
					PlaySound(Sound::Charge);
					break;

				case Step::BlastFx:
					if (time_ < BLAST_TIME - BLAST_LEAD) { return; }
					ecs::RequestFx({ BLAST_PATH, FX_LIFE }, ecs::FxKind::Cast, "Intro", Offset(AIM_ALONG, AIM_SIDE, AIM_UP), yaw);
					ecs::RequestFx({ AFTER_PATH, FX_LIFE }, ecs::FxKind::Cast, "Intro", foot_, yaw);
					light_ = CreateEmitter(flow, LIGHT_PATH, Offset(LIGHT_FAR, 0.0f, LIGHT_HEIGHT));
					break;

				case Step::Blast:
					if (time_ < BLAST_TIME) { return; }
					PlaySound(Sound::Blast);
					aq::StartupMarkf("[md] intro: blast t=%.2f", static_cast<double>(time_));
					break;

				case Step::Dash:
					if (time_ < DASH_TIME) { return; }
					if (animation != nullptr) { animation->Play(aqHash32(ecs::PLAYER_ANIM_RUN), true, RUN_BLEND); }
					speed_ = CreateEmitter(flow, SPEED_PATH, foot_);
					aq::StartupMarkf("[md] intro: dash t=%.2f", static_cast<double>(time_));
					break;

				case Step::White:
					if (time_ < WHITE_TIME) { return; }
					aq::StartupMarkf("[md] intro: white t=%.2f", static_cast<double>(time_));
					break;

				default:
					break;
				}
				nextStep_ = static_cast<Step>(static_cast<uint8_t>(nextStep_) + 1);
			}
		}


		void TitleIntro::UpdateFlames(DungeonFlow& flow)
		{
			if (flames_.empty()) { return; }
			auto& context = aq::ecs::EntityContext::Get();

			int32_t arrived = 0;
			int32_t outNow  = 0;
			int32_t left    = 0;
			for (uint32_t i = 0; i < flames_.size(); ++i) {
				Flame& flame = flames_[i];

				if (!flame.out && time_ >= flame.outTime) {
					flame.out = true;
					++outNow;
					if (auto* torch = context.GetComponent<ecs::TorchComponent>(flame.torch)) {
						torch->lit = false;
						Remove(torch->flameHandle);
					}
					flame.ball = CreateEmitter(flow, FLAME_PATH, flame.from);
				}
				if (!flame.out) {
					++left;
					continue;
				}
				if (flame.arrived) {
					++arrived;
					continue;
				}

				// 初めはゆっくり、手に近づくほど速く吸い込まれる。
				const float t    = Rate(time_, flame.outTime, flame.outTime + flame.duration);
				const float ease = t * t;
				const float side = (i % 2 == 0) ? 1.0f : -1.0f;
				const float arc  = std::sin(t * 3.14159265f) * FLIGHT_ARC;
				MoveTo(flame.ball, aq::math::Vector3(Lerp(flame.from.x, orb_.x, ease) + forward_.z * arc * side * 0.6f,
				                                     Lerp(flame.from.y, orb_.y, ease) + arc,
				                                     Lerp(flame.from.z, orb_.z, ease) - forward_.x * arc * side * 0.6f));
				if (t < 1.0f) { continue; }

				flame.arrived = true;
				++arrived;
				Remove(flame.ball);
			}
			power_ = static_cast<float>(arrived) / static_cast<float>(flames_.size());
			if (outNow > 0 && left % 6 == 0) {
				aq::StartupMarkf("[md] intro: torch out n=%d t=%.2f", left, static_cast<double>(time_));
			}
		}


		void TitleIntro::UpdateRibbons()
		{
			if (time_ >= RIBBON_END) {
				for (auto& ribbon : ribbons_) { Remove(ribbon); }
				return;
			}

			// 足元から、輪を絞りながら昇る。昇るほど速く回る。
			const float rate = Rate(time_, RIBBON_START, RIBBON_END);
			for (int32_t i = 0; i < RIBBON_COUNT; ++i) {
				constexpr float TWO_PI = 6.28318531f;
				const float angle  = TWO_PI * (RIBBON_TURNS * (0.6f * rate + 0.4f * rate * rate) + static_cast<float>(i) / static_cast<float>(RIBBON_COUNT));
				const float radius = Lerp(RIBBON_RADIUS_LOW, RIBBON_RADIUS_HIGH, rate);
				MoveTo(ribbons_[i], Offset(std::cos(angle) * radius, std::sin(angle) * radius, Lerp(RIBBON_LOW, RIBBON_HIGH, Smooth(rate))));
			}
		}


		void TitleIntro::UpdateLights()
		{
			// 右手: 火が集まるほど強く、静止の間は縮み、発射で弾ける。
			float handPower = HAND_CHARGE_POWER * power_;
			if (time_ >= SILENCE_TIME) { handPower = Lerp(handPower, HAND_SILENT_POWER, Smooth(Rate(time_, SILENCE_TIME, BLAST_TIME))); }
			if (time_ >= BLAST_TIME)   { handPower = Lerp(HAND_BLAST_POWER, HAND_AFTER_POWER, Rate(time_, BLAST_TIME, BLAST_TIME + CORRIDOR_DECAY)); }
			SetLight(handLight_, handPower, (time_ >= BLAST_TIME) ? BLAST_COLOR : FIRE_COLOR);

			// 魔女の輪郭: 暗くなったら点け、発射で消す。
			SetLight(rimLight_, (time_ < BLAST_TIME) ? RIM_POWER * Rate(time_, ABSORB_END, ABSORB_END + 0.4f) : 0.0f, FIRE_COLOR);

			const float headTime = time_ - BLAST_TIME;
			if (headTime < 0.0f) {
				DungeonFlow::SetSceneLightScale(Lerp(1.0f, SCENE_LIGHT_DARK, Smooth(Rate(time_, ABSORB_START, ABSORB_END))));
				return;
			}

			// 通路: 光の頭が通り過ぎた所から点く。
			DungeonFlow::SetSceneLightScale(SCENE_LIGHT_BLAST);
			for (int32_t i = 0; i < CORRIDOR_LIGHT_COUNT; ++i) {
				const float along  = CORRIDOR_FIRST + CORRIDOR_STEP * static_cast<float>(i);
				const float passed = headTime - along / HEAD_DISTANCE * HEAD_SECONDS;
				float       rest   = Lerp(CORRIDOR_REST_NEAR, CORRIDOR_REST_FAR, static_cast<float>(i) / static_cast<float>(CORRIDOR_LIGHT_COUNT - 1));
				if (i == CORRIDOR_LIGHT_COUNT - 1) { rest = Lerp(rest, LIGHT_POWER, Rate(time_, LIGHT_START, DASH_TIME)); }   // 一番奥の 1 つは、迫ってくる光と一緒に動く
				SetLight(corridorLights_[i], (passed < 0.0f) ? 0.0f : Lerp(CORRIDOR_PEAK, rest, Smooth(Rate(passed, 0.0f, CORRIDOR_DECAY))), BLAST_COLOR);
			}
		}


		void TitleIntro::UpdateWitch(const float dt)
		{
			if (time_ < DASH_TIME) { return; }

			travel_ += RUN_SPEED * Smooth(Rate(time_, DASH_TIME, DASH_TIME + RUN_ACCEL_TIME)) * dt;
			MoveTo(witch_, GetFoot());

			// 突き当たりの光が、加速しながら迫ってくる。
			const float approach = Rate(time_, LIGHT_START, END_TIME);
			const float along    = std::min(LIGHT_FAR, GetCamera().travel + Lerp(LIGHT_FAR, LIGHT_NEAR, std::pow(approach, 1.5f)));   // 突き当たりの壁より奥へは出さない
			MoveTo(light_, Offset(along, 0.0f, LIGHT_HEIGHT));
			if (auto* torch = aq::ecs::EntityContext::Get().GetComponent<ecs::TorchComponent>(corridorLights_[CORRIDOR_LIGHT_COUNT - 1])) {
				torch->lightPosition = Offset(std::min(along, CORRIDOR_FIRST + CORRIDOR_STEP * static_cast<float>(CORRIDOR_LIGHT_COUNT - 1)), 0.0f, LIGHT_LAMP);
			}
			MoveTo(speed_, GetFoot());

			// 走り出したら、手の灯りを体に付いて行かせる。
			if (auto* torch = aq::ecs::EntityContext::Get().GetComponent<ecs::TorchComponent>(handLight_)) {
				torch->lightPosition = Offset(AIM_ALONG + travel_, AIM_SIDE, AIM_UP);
			}
		}


		float TitleIntro::GetWhite() const
		{
			if (skipTime_ >= 0.0f) { return Lerp(skipWhite_, 1.0f, Rate(skipTime_, 0.0f, SKIP_SECONDS)); }

			// 画面を白くするのは迫ってくる光で、重ねる白は最後の仕上げだけ(暗い絵に白を重ねると灰色に濁る)。
			return Rate(time_, WHITE_TIME, END_TIME);
		}


		TitleCamera TitleIntro::GetCamera() const
		{
			const float low = Smooth(Rate(time_, ABSORB_START, ABSORB_END + 0.2f));

			TitleCamera camera;
			camera.distance     = Lerp(cameraStart_.distance, CAMERA_DISTANCE, low);
			camera.height       = Lerp(cameraStart_.height, CAMERA_HEIGHT, low);
			camera.targetHeight = Lerp(cameraStart_.targetHeight, CAMERA_TARGET_HEIGHT, low);
			camera.swing        = Lerp(cameraStart_.swing, 0.0f, low);

			// 暗闇で少し寄り、静止で止まる。
			camera.distance -= CAMERA_CREEP * Smooth(Rate(time_, ABSORB_END, SILENCE_TIME));

			// 発射の反動: すばやく引いて、ゆっくり戻る。
			const float recoil = time_ - BLAST_TIME;
			if (recoil >= 0.0f) {
				const float back = (recoil < CAMERA_RECOIL_IN) ? Rate(recoil, 0.0f, CAMERA_RECOIL_IN)
				                                               : 1.0f - Smooth(Rate(recoil, CAMERA_RECOIL_IN, CAMERA_RECOIL_IN + CAMERA_RECOIL_OUT));
				camera.distance += CAMERA_RECOIL * back;
			}

			// 発射の間だけ、低く左へずらして、光線を線に見せる。
			if (time_ >= BLAST_TIME) {
				const float shift = Smooth(Rate(time_, BLAST_TIME, BLAST_TIME + 0.08f)) * (1.0f - Smooth(Rate(time_, CAMERA_BLAST_BACK, CAMERA_BLAST_BACK + 0.45f)));
				camera.side    = CAMERA_BLAST_SIDE * shift;
				camera.height -= CAMERA_BLAST_DROP * shift;
			}
			camera.widenDeg = CAMERA_DASH_WIDEN * Smooth(Rate(time_, DASH_TIME, END_TIME));

			// 走り: 先に行かれてから追う。
			camera.travel = std::max(0.0f, travel_ - CAMERA_LAG * (1.0f - std::exp(-travel_ / CAMERA_LAG)));
			return camera;
		}


		aq::math::Vector3 TitleIntro::GetFoot() const
		{
			return Offset(travel_, 0.0f, 0.0f);
		}


		void TitleIntro::PlaySound(const Sound sound)
		{
			const uint32_t index = static_cast<uint32_t>(sound);
			const auto&    clip  = sounds_[index];
			const bool     ready = aq::sound::SoundEngine::IsAvailable() && clip && clip->IsCompleted();
			if (ready) { playing_[index] = aq::sound::SoundEngine::Get().Play(clip, aq::sound::SoundBusId::SE); }
			// 自動確認用。書式は固定(13 §5)。
			aq::StartupMarkf("[md] intro: sound %s ready=%d t=%.2f", SOUND_NAMES[index], ready ? 1 : 0, static_cast<double>(time_));
		}


		aq::ecs::EntityHandle TitleIntro::CreateLight(DungeonFlow& flow, const aq::math::Vector3& position, const float range, const int32_t serialIndex)
		{
			auto  entity = aq::ecs::EntityContext::Get().CreateEntity<ecs::TorchComponent>();
			auto* torch  = entity.GetComponent<ecs::TorchComponent>();
			torch->lightPosition  = position;
			torch->lightColor     = BLAST_COLOR;
			torch->lightIntensity = 0.0f;
			torch->lightRange     = range;
			torch->serialIndex    = serialIndex;
			flow.AddWorldEntity(entity.GetHandle());
			return entity.GetHandle();
		}


		aq::ecs::EntityHandle TitleIntro::CreateEmitter(DungeonFlow& flow, const char* file, const aq::math::Vector3& position)
		{
			auto  entity    = aq::ecs::EntityContext::Get().CreateEntity<aq::ecs::ParticleEmitterComponent>();
			auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
			transform->position = position;
			transform->rotation.SetRotation(aq::math::Vector3::Up, std::atan2(forward_.x, forward_.z));
			entity.GetComponent<aq::ecs::ParticleEmitterComponent>()->SetAsset(file);
			flow.AddWorldEntity(entity.GetHandle());
			return entity.GetHandle();
		}


		aq::math::Vector3 TitleIntro::Offset(const float along, const float side, const float up) const
		{
			// 右は、前向き (x, z) に対して (z, -x)
			return aq::math::Vector3(foot_.x + forward_.x * along + forward_.z * side,
			                         foot_.y + up,
			                         foot_.z + forward_.z * along - forward_.x * side);
		}
	}
}
