#pragma once
#include <vector>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * 松明の灯り(09 §11.9.2)。点光源の上限(MaxPointLights = 8)の枠を持ち、主人公に近い松明だけを点ける。
			 * - 毎フレーム、主人公から近い順の 8 本(距離が同じなら通し番号の小さい順)を「点けたい組」にする。
			 * - 枠にいて組に無い松明は fade を TORCH_FADE_SECONDS で 0 へ下げ、0 になったら枠を空ける。
			 *   空いた枠には、組にいて枠に無い松明を近い順に入れ、fade を 0 から上げる(消え切るまで新しい灯りは点かない)。
			 * - 強さ = 基準の強さ × fade × 揺れ。毎フレーム ClearPointLights してから、枠の松明を AddPointLight で入れ直す。
			 * - 点光源を書くのはこの System だけ(ワールドを作るときに DungeonFlow が点光源を空にし、ResetSlots で枠を空ける)。
			 * 一時停止中・結果が出たあとも動かす(DungeonCameraSystem と同じ)。DungeonCameraSystem の後に動かす
			 */
			class TorchLightSystem : public aq::ecs::SystemBase
			{
			private:
				/** 枠 1 つ。handle が空なら空き */
				struct Slot
				{
					aq::ecs::EntityHandle handle;
					float                 fade = 0.0f;   // 0〜1
				};

				/** 点けたい組の候補(毎フレーム作り直す) */
				struct Candidate
				{
					aq::ecs::EntityHandle handle;
					float                 distanceSq  = 0.0f;
					int32_t               serialIndex = 0;
				};


			private:
				/** 点光源の枠 */
				Slot slots_[aq::graphics::MaxPointLights];

				/** 揺れの時間 [秒] */
				float time_ = 0.0f;

				/** 松明の明るさの倍率(極大魔法の間だけ下げる) */
				float torchScale_ = 1.0f;

				/** 魔法の光(14 §5.1)。強さが 0 なら無し */
				aq::math::Vector3 magicPosition_;
				aq::math::Vector3 magicColor_;
				float             magicIntensity_ = 0.0f;
				float             magicRange_     = 0.0f;

				/** 前回ログに出した、点いている枠の数(変わったときだけ出す)。-1 は未出力 */
				int32_t lastLoggedCount_ = -1;

				/** 候補の作業用(毎フレームの確保を避ける) */
				std::vector<Candidate> candidates_;


			public:
				void Update() override;

				/**
				 * 枠を全部空ける。ワールドを作るたびに DungeonFlow::CreateWorld が呼ぶ(09 §11.9.2)。
				 * メインスレッドの System の外(EntityContext::Update の後)でだけ呼ぶこと
				 */
				void ResetSlots();

				/** 松明の明るさの倍率(14 §5.1)。次の Update から効く。メインスレッドの System の外でだけ呼ぶこと */
				void SetTorchScale(const float scale) { torchScale_ = scale; }

				/**
				 * 魔法の光を 1 つ置く(14 §5.1)。点光源の枠が足りなければ、一番遠い松明の代わりに入れる。強さ 0 で消す。
				 * 次の Update から効く。メインスレッドの System の外でだけ呼ぶこと
				 */
				void SetMagicLight(const aq::math::Vector3& position, const aq::math::Vector3& color, const float intensity, const float range);
			};
		}
	}
}
