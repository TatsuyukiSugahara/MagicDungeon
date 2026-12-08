#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * 魔法の演出(EffectComponent)の寿命と、パーティクルの停止を受け持つ(06 D-7・D-10)。
			 * - 寿命: 残り時間を減らし、0 になったら破棄の遅延コマンドを積む。魔法メニュー中は止め、結果が出たあとは進める
			 *   (FloatingTextSystem と同じく、残った演出が消えるように)。
			 * - パーティクル: ゲームが動いていない間(メニュー・結果画面)は全エミッタを SetPlaying(false) にする。
			 * - ログ: 粒子が初めて 1 以上になったとき、演出とエミッタの数が変わったとき(06 §5.1)。
			 * ParticleSystem より前に動かす(ParticleEmitterComponent を並走して触らないため)。
			 */
			class EffectSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;


			private:
				/** 前回ログに出した演出とエミッタの数(変わったときだけ出す)。-1 は未出力 */
				int32_t lastEffectCount_  = -1;
				int32_t lastEmitterCount_ = -1;
			};
		}
	}
}
