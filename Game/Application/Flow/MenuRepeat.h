#pragma once


namespace app
{
	namespace md
	{
		/**
		 * メニューのカーソル移動の長押し(リピート)を数える。1 軸(左右か上下)ごとに 1 つ持つ(メインスレッド)。
		 * 押した瞬間に 1 回動き、FIRST_DELAY 秒押し続けると INTERVAL 秒ごとに繰り返す。向きが変わる・離すとやり直す。
		 * 端での扱い(止まる / 回り込む)は呼び出し側が決める。Update の repeated が true の動きは長押しの繰り返しで、
		 * 端では止める。false(押し直し)なら端から反対の端へ回り込む(11 §12.3)。
		 */
		class MenuRepeat
		{
		public:
			/** 押し続けて最初の繰り返しまでの秒数 */
			static constexpr float FIRST_DELAY = 0.4f;

			/** 繰り返しの間隔(秒) */
			static constexpr float INTERVAL = 0.1f;


		private:
			/** 押している向き(-1 / 0 / +1) */
			int8_t held_ = 0;

			/** 次の繰り返しまでの残り秒数 */
			float remaining_ = 0.0f;


		public:
			/** 何も押していない状態に戻す(メニューを開くとき) */
			void Reset();

			/**
			 * このフレームの移動を返す。
			 * @param held     いま押している向き(-1 / 0 / +1)。逆向きを同時に押しているときは 0 にして渡す
			 * @param dt       前フレームからの秒数
			 * @param repeated 出力。返した移動が長押しの繰り返しなら true、押した瞬間なら false
			 * @return このフレームの移動(-1 / 0 / +1)
			 */
			int32_t Update(const int32_t held, const float dt, bool& repeated);
		};
	}
}
