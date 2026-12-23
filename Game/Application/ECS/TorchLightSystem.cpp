#include "stdafx.h"
#include "TorchLightSystem.h"
#include "ECS/DungeonObjectComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include <algorithm>
#include <cmath>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** 灯りが点く・消えるまでの時間 [秒](09 §11.9.2) */
				static constexpr float TORCH_FADE_SECONDS = 0.3f;

				/**
				 * 揺れ: 1 + Σ 振れ幅 × sin(t × 速さ + 番号 × 位相)(乱数なし。09 §11.9.2)。
				 * 炎のちらつきに合わせ、ゆっくりした揺らぎ・中くらいの揺れ・細かいちらつきの 3 つを足す(2026-12-11 ユーザー確認)。
				 * 振れ幅の合計(0.15)が、明るさの変わる最大の割合
				 */
				struct FlickerWave
				{
					float amplitude;
					float speed;   // [rad/s]
					float phase;   // 松明の番号ごとにずらす量 [rad]
				};
				static constexpr FlickerWave TORCH_FLICKER_WAVES[] = {
					{ 0.07f,  4.3f, 1.7f },
					{ 0.05f,  9.7f, 2.9f },
					{ 0.03f, 17.9f, 0.8f },
				};

				/** 枠の数(点光源の上限) */
				static constexpr uint32_t SLOT_COUNT = aq::graphics::MaxPointLights;


				/** 揺れの倍率 */
				float CalcFlicker(const float time, const int32_t serialIndex)
				{
					const float index = static_cast<float>(serialIndex);
					float flicker = 1.0f;
					for (const FlickerWave& wave : TORCH_FLICKER_WAVES) {
						flicker += wave.amplitude * std::sin(time * wave.speed + index * wave.phase);
					}
					return flicker;
				}
			}


			void TorchLightSystem::Update()
			{
				auto&       context = aq::ecs::EntityContext::Get();
				const float dt      = aq::Engine::GetDeltaTime();
				const float step    = dt / TORCH_FADE_SECONDS;
				// 揺れの時刻は、ゲームが動いている間だけ進める(止まっている間は炎のパーティクルも止まる。EffectSystem と合わせる)
				if (IsGameplayActive()) { time_ += dt; }

				// 1. 消えた松明(ワールドを壊した等)の枠をすぐ空ける。
				for (auto& slot : slots_) {
					if (!slot.handle.IsValid()) { continue; }
					if (!context.IsValid(slot.handle) || context.GetComponent<TorchComponent>(slot.handle) == nullptr) {
						slot = Slot();
					}
				}

				// 2. 点けたい組: 主人公から近い順の SLOT_COUNT 本(距離が同じなら通し番号の小さい順)。主人公がいなければ空。
				candidates_.clear();
				const auto* session = context.GetSingletonComponent<const DungeonSessionComponent>();
				const aq::ecs::TransformComponent* playerTransform = nullptr;
				if (session != nullptr && context.IsValid(session->playerHandle)) {
					playerTransform = context.GetComponent<aq::ecs::TransformComponent>(session->playerHandle);
				}
				if (playerTransform != nullptr) {
					const aq::math::Vector3 playerPosition = playerTransform->position;
					aq::ecs::Foreach<TorchComponent>([this, &playerPosition](const aq::ecs::Entity& entity, TorchComponent* torch)
						{
							if (!torch->lit) { return; }

							// 松明はどれも同じ高さなので、床の上(XZ)の距離で比べる
							const float dx = torch->lightPosition.x - playerPosition.x;
							const float dz = torch->lightPosition.z - playerPosition.z;
							Candidate candidate;
							candidate.handle      = entity.GetHandle();
							candidate.distanceSq  = dx * dx + dz * dz;
							candidate.serialIndex = torch->serialIndex;
							candidates_.push_back(candidate);
						});
					std::sort(candidates_.begin(), candidates_.end(), [](const Candidate& a, const Candidate& b)
						{
							if (a.distanceSq != b.distanceSq) { return a.distanceSq < b.distanceSq; }
							return a.serialIndex < b.serialIndex;
						});
					if (candidates_.size() > SLOT_COUNT) { candidates_.resize(SLOT_COUNT); }
				}

				const auto isDesired = [this](const aq::ecs::EntityHandle& handle)
					{
						for (const auto& candidate : candidates_) {
							if (candidate.handle == handle) { return true; }
						}
						return false;
					};

				// 3. 枠の fade を進める。組にいれば 1 へ上げ、組に無ければ 0 へ下げて、0 になったら枠を空ける。
				for (auto& slot : slots_) {
					if (!slot.handle.IsValid()) { continue; }
					if (isDesired(slot.handle)) {
						slot.fade = std::fmin(1.0f, slot.fade + step);
					} else {
						slot.fade -= step;
						if (slot.fade <= 0.0f) { slot = Slot(); }
					}
				}

				// 4. 空いた枠に、組にいて枠に無い松明を近い順に入れる(fade 0 から。次のフレームから上がる)。
				for (const auto& candidate : candidates_) {
					bool slotted = false;
					for (const auto& slot : slots_) {
						if (slot.handle == candidate.handle) {
							slotted = true;
							break;
						}
					}
					if (slotted) { continue; }

					for (auto& slot : slots_) {
						if (slot.handle.IsValid()) { continue; }
						slot.handle = candidate.handle;
						slot.fade   = 0.0f;
						break;
					}
				}

				// 5. 点光源を入れ直す(0 本でも古い灯りが残らないよう、必ず先に空にする)。
				auto&   lights    = aq::graphics::LightManager::Get();
				int32_t slotCount = 0;
				lights.ClearPointLights();
				const Slot* skipped = nullptr;
				if (magicIntensity_ > 0.0f) {
					// 魔法の光を先に入れる。枠が全部埋まっていれば、一番遠い松明を抜く。
					lights.AddPointLight(magicPosition_, magicColor_, magicIntensity_, magicRange_);
					float farthest = -1.0f;
					bool  full     = true;
					for (const auto& slot : slots_) {
						const auto* torch = slot.handle.IsValid() ? context.GetComponent<TorchComponent>(slot.handle) : nullptr;
						if (torch == nullptr) { full = false; break; }
						const float dx = torch->lightPosition.x - magicPosition_.x;
						const float dz = torch->lightPosition.z - magicPosition_.z;
						if (dx * dx + dz * dz > farthest) {
							farthest = dx * dx + dz * dz;
							skipped  = &slot;
						}
					}
					if (!full) { skipped = nullptr; }
				}
				for (const auto& slot : slots_) {
					if (&slot == skipped) { continue; }
					if (!slot.handle.IsValid()) { continue; }
					const auto* torch = context.GetComponent<TorchComponent>(slot.handle);
					if (torch == nullptr) { continue; }

					const float intensity = torch->lightIntensity * slot.fade * torchScale_ * CalcFlicker(time_, torch->serialIndex);
					lights.AddPointLight(torch->lightPosition, torch->lightColor, intensity, torch->lightRange);
					++slotCount;
				}

				// 6. ログ: 点いている枠の数が変わったとき(自動確認用。書式は固定)。
				if (slotCount != lastLoggedCount_) {
					lastLoggedCount_ = slotCount;
					aq::StartupMarkf("[md] torch: lights=%d", slotCount);
				}
			}


			void TorchLightSystem::ResetSlots()
			{
				for (auto& slot : slots_) {
					slot = Slot();
				}
				torchScale_     = 1.0f;
				magicIntensity_ = 0.0f;
			}


			void TorchLightSystem::SetMagicLight(const aq::math::Vector3& position, const aq::math::Vector3& color, const float intensity, const float range)
			{
				magicPosition_  = position;
				magicColor_     = color;
				magicIntensity_ = intensity;
				magicRange_     = range;
			}
		}
	}
}
