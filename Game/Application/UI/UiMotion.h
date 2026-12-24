#pragma once


namespace app
{
	namespace md
	{
		// UI の動きの曲線(11 §18.2)。t は 0〜1 の進み(範囲の外は端に丸める)

		/** 出る動き: 速く始まり、減速して 1 に着く(3 次) */
		float EaseOut(const float t);

		/** 退く動き: ゆっくり始まり、加速して 1 に着く(2 次) */
		float EaseIn(const float t);

		/** 弾む動き: 1 を少し越えてから戻る。「手に入れた」「選んだ」など良い反応にだけ使う */
		float EaseOutBack(const float t);

		/** 0 → 1 → 0 の山。頂点を手前(約 0.3)に寄せ、すぐ反応して、ゆっくり戻る */
		float Pulse(const float t);

		/** 減りながら左右(上下)に揺れる値(−1〜1。t = 1 で 0)。cycles は往復の回数 */
		float Shake(const float t, const float cycles);

		/** value を target へ指数的に近づける(残りが毎秒 e^-speed 倍に縮む)。差が snap 未満なら合わせる */
		float Approach(const float value, const float target, const float speed, const float dt, const float snap);




		/**
		 * 1 回きりの反応の時間。始めていないときは「終わった後」として扱うので、呼び出し側は毎フレーム Rate を使うだけでよい
		 */
		class UiTimer
		{
		private:
			float time_ = -1.0f;   // 始めてからの秒数。負は始めていない


		public:
			/** 最初から始める(途中でも始め直す) */
			inline void Start() { time_ = 0.0f; }

			/** やめて、終わった後の状態にする */
			inline void Stop() { time_ = -1.0f; }

			inline void Update(const float dt) { if (time_ >= 0.0f) { time_ += dt; } }

			/** 始めてからの秒数(始めていなければ負) */
			inline float GetTime() const { return time_; }

			/** 始めてから seconds 秒たっていないか */
			inline bool IsPlaying(const float seconds) const { return time_ >= 0.0f && time_ < seconds; }

			/** delay 秒後から seconds 秒かけて 0 → 1 に進む割合。始めていなければ 1 */
			float Rate(const float seconds, const float delay = 0.0f) const;
		};
	}
}
