#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * 攻撃予測円(TelegraphComponent + BoxStaticMeshComponent の GroundDisc。08 §2.5)の経過と見た目を受け持つ。
			 * - 経過: ゲームが動いている間(IsGameplayActive)だけ elapsed を進める。魔法メニュー中は止める。
			 * - 塗り: 中心から縁へ波が広がる(経過に合わせて fill を 0 → 1)。縁の線は常に出ている。
			 * - 色: 出始めはすばやく濃くし、当たる直前に一瞬だけ明るくする。
			 * - 位置: 持ち主(敵)の足元を追う(予備動作の間も、敵どうしの押し合いで動くため。09 §16.3.1)。
			 * - 破棄は EffectSystem(持ち主が予備動作でなくなる・寿命)。ここでは消さない。
			 * - ログ: 予測円の数が変わったとき。
			 * 箱のマテリアルを書くので、エンジンの RenderSystem(描画項目の収集)より前に動かす。
			 */
			class TelegraphSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;


			private:
				/** 前回ログに出した予測円の数(変わったときだけ出す)。-1 は未出力 */
				int32_t lastCount_ = -1;
			};
		}
	}
}
