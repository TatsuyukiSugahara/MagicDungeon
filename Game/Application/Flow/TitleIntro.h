#pragma once
#include "Resource/ParticleSystemData.h"
#include "Sound/SoundClip.h"
#include "Sound/SoundHandle.h"
#include <cstdint>
#include <memory>
#include <vector>


namespace app
{
	namespace md
	{
		class DungeonFlow;


		/**
		 * タイトルのカメラの置き方(11 §16.5)。魔女の足元と前向きを基準にした値で、TitleState がメインカメラへ書く
		 */
		struct TitleCamera
		{
			float distance     = 0.0f;   // 魔女の後ろへの距離 [m]
			float height       = 0.0f;   // 足元からの高さ [m]
			float targetHeight = 0.0f;   // 注視点の足元からの高さ [m]
			float swing        = 0.0f;   // 前向きを Y 軸回りに振る角度 [rad]
			float travel       = 0.0f;   // 基準の足元を前へ動かす量 [m]
			float side         = 0.0f;   // カメラと注視点を右へずらす量 [m]
			float widenDeg     = 0.0f;   // いつもの画角に足す角度 [度]
		};




		/**
		 * タイトルからインゲームへの演出の進行役(13)。
		 * 松明の火を奥から吸い上げる → 暗闇で静止 → 極大魔法を撃つ → 光の中へ走り込んで白く飛ぶ。
		 *
		 * TitleState が持ち、System の外(メインスレッドの状態の OnUpdate)でだけ呼ぶ。画面と状態の切り替えは知らない。
		 * 作ったエンティティは DungeonFlow の一覧に入れるので、ワールドを壊すときに一緒に消える。
		 * 点光源は直接書かず、強さを書き換える TorchComponent を置いて TorchLightSystem に任せる。
		 */
		class TitleIntro
		{
		private:
			/** 1 本の松明と、そこから飛ぶ火の玉 */
			struct Flame
			{
				aq::ecs::EntityHandle torch;
				aq::ecs::EntityHandle ball;                 // 飛んでいる火の玉(飛んでいない間は無効)
				aq::math::Vector3     from = { 0.0f, 0.0f, 0.0f };
				float                 along    = 0.0f;      // 魔女から前への距離 [m](奥の松明から消す)
				float                 outTime  = 0.0f;      // 消える時刻 [秒]
				float                 duration = 0.0f;      // 火の玉が飛ぶ秒数
				bool                  out      = false;
				bool                  arrived  = false;
			};

			/** 決まった時刻に 1 回だけ行うこと(時刻の順) */
			enum class Step : uint8_t
			{
				Cast,       // 腕を掲げ始める。足元の魔法陣と、まわりを昇る光を出す
				Orb,        // 掲げた手の上に光の玉を出す
				Dark,       // 松明が全部消えた。通路の灯りを強さ 0 で用意し、前方の魔法陣を出す
				BlastFx,    // 発射の粒を頼む(出るのは次のフレームからなので、少し早く)
				Blast,      // 発射
				Dash,       // 走り出す
				White,      // 白くなり始める
				End,
			};


		private:
			/** 通路に並べる灯りの数(右手の 1 つと合わせて、点光源の上限 8 に収める) */
			static constexpr int32_t CORRIDOR_LIGHT_COUNT = 5;   // 縁を照らす 1 つも合わせて 7

			/** 魔女のまわりを回って昇るリボンの数 */
			static constexpr int32_t RIBBON_COUNT = 3;

			/** 音の種類(sounds_ の並び) */
			enum class Sound : uint8_t
			{
				Absorb,   // 火を吸う
				Charge,   // うなり
				Blast,    // 発射
				Count,
			};
			static constexpr uint32_t SOUND_COUNT = static_cast<uint32_t>(Sound::Count);

			aq::ecs::EntityHandle witch_;
			aq::math::Vector3     foot_    = { 0.0f, 0.0f, 0.0f };
			aq::math::Vector3     forward_ = { 0.0f, 0.0f, 1.0f };
			aq::math::Vector3     orb_     = { 0.0f, 0.0f, 0.0f };   // 火を集める所(掲げた右手の上)
			TitleCamera           cameraStart_;

			std::vector<Flame>    flames_;
			aq::ecs::EntityHandle handLight_;
			aq::ecs::EntityHandle rimLight_;                          // 暗闇で魔女の輪郭を残す、後ろからの弱い灯り
			aq::ecs::EntityHandle light_;                             // 突き当たりから迫ってくる光
			aq::ecs::EntityHandle speed_;                             // 突入で流れる筋
			aq::ecs::EntityHandle ribbons_[RIBBON_COUNT];
			aq::ecs::EntityHandle corridorLights_[CORRIDOR_LIGHT_COUNT];

			bool  started_   = false;
			Step  nextStep_  = Step::Cast;
			float time_      = 0.0f;     // 決定からの秒数(1 フレームに進む量を抑えてある)
			float skipTime_  = -1.0f;    // 飛ばしてからの秒数。負なら飛ばしていない
			float skipWhite_ = 0.0f;     // 飛ばしたときの白さ
			float travel_    = 0.0f;     // 走った距離 [m]
			float power_     = 0.0f;     // 右手に集まった火の割合(0〜1)
			bool  finished_  = false;

			/** フレーム時間の記録(自動確認用。最初の 3 フレームは数えない) */
			int32_t frameCount_ = 0;
			float   maxDt_      = 0.0f;
			float   sumDt_      = 0.0f;

			/** 先読みした .particle と、その画像・板(出した瞬間に読み込みを待たないように持っておく) */
			std::vector<aq::res::RefParticleSystemResource>      resources_;
			std::vector<std::shared_ptr<aq::res::ResourceBase>> images_;

			/** 音と、鳴らしている音(飛ばしたときに消す) */
			std::shared_ptr<aq::sound::SoundClip> sounds_ [SOUND_COUNT];
			aq::sound::SoundHandle                playing_[SOUND_COUNT];


		public:
			/** 演出で使うものの読み込みを始める(タイトルの準備中に呼ぶ) */
			void Preload();

			/**
			 * 演出を始める。
			 * @param witch   タイトルの魔女
			 * @param foot    魔女の足元
			 * @param forward 魔女の前向き(XZ の単位ベクトル)
			 * @param camera  今のカメラの置き方(ここからつなぐ)
			 */
			void Start(DungeonFlow& flow, const aq::ecs::EntityHandle witch, const aq::math::Vector3& foot,
			           const aq::math::Vector3& forward, const TitleCamera& camera);

			void Update(DungeonFlow& flow, const float dt);

			/** 白飛びまで飛ばす。始まってすぐ(決定の連打)と、もう白くなり始めた後は何もしない */
			void Skip();

			bool IsStarted()  const { return started_; }

			/** 画面が白くなりきって、その絵を 1 回描いたら true */
			bool IsFinished() const { return finished_; }

			/** 画面を覆う白の濃さ(0〜1) */
			float GetWhite() const;

			/** カメラの置き方 */
			TitleCamera GetCamera() const;

			/** 魔女の今の足元(影の範囲の中心) */
			aq::math::Vector3 GetFoot() const;


		private:
			/** 進行の各部分。どれも time_ を見る */
			void RunSteps(DungeonFlow& flow);
			void UpdateFlames(DungeonFlow& flow);
			void UpdateRibbons();
			void UpdateLights();
			void UpdateWitch(const float dt);

			/** 音を鳴らす(読めていなければ鳴らさずに進む) */
			void PlaySound(const Sound sound);

			/** 灯りだけのエンティティ(炎も本体も無い TorchComponent)を強さ 0 で作る */
			aq::ecs::EntityHandle CreateLight(DungeonFlow& flow, const aq::math::Vector3& position, const float range, const int32_t serialIndex);

			/** 粒のエンティティを作る */
			aq::ecs::EntityHandle CreateEmitter(DungeonFlow& flow, const char* file, const aq::math::Vector3& position);

			/** 前へ along・右へ side・上へ up だけ動かした位置 */
			aq::math::Vector3 Offset(const float along, const float side, const float up) const;
		};
	}
}
