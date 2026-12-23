#pragma once
#include "Rules/GridCollision.h"


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * #11 TPS 視点の追従カメラ(02 §6)。主人公の後ろから追い、視点操作(右スティック・矢印キー)で
			 * 注視点のまわりを回る。壁のマスに入らないよう手前へ寄せ、天井より上に出ないよう仰角を抑える(09 §3)。
			 * 主人公とカメラの間の壁・扉は、エンジンの遮る物の透過で透かす(注目点を毎フレーム渡す)。揺らさない。
			 * 一時停止中・結果が出たあとも動かす
			 */
			class DungeonCameraSystem : public aq::ecs::SystemBase
			{
			private:
				/** 評価用のログ(`[md] camera: eye=`)を次に出せるまでの残り時間 [秒] */
				float logCooldown_ = 0.0f;

				/** 最後にログを出したときのカメラの位置(位置が変わったときだけ出す) */
				aq::math::Vector3 lastLoggedEye_ = aq::math::Vector3(-1.0e6f, -1.0e6f, -1.0e6f);


			public:
				void Update() override;


			public:
				/**
				 * 天井の高さ(壁の高さ)から、カメラが天井より下に収まる仰角の上限 [度] を求める(09 §3)。
				 * clamp(asin((wallHeight - 余白 - 注視点の高さ) / 距離), 下限, 55°)
				 */
				static float CalcPitchMaxDeg(const float wallHeight);

				/** メインカメラの画角・近遠平面・アスペクト比を設定する(ワールド作成時にメインスレッドで呼ぶ) */
				static void SetupMainCamera();

				/** メインカメラの画角を、いつもの画角 + addDeg [度] にする(開始の演出の突入。13)。SetupMainCamera で元へ戻る */
				static void WidenMainCamera(const float addDeg);

				/**
				 * 注視点 focus を yaw(Y 軸回り [rad])・仰角 pitchDeg [度] から見るカメラの位置と向きを、メインカメラへ書く。
				 * grid があれば、注視点から途切れずに壁でない点の列の上にカメラを置く(nullptr なら縮めない)。
				 * 壁で距離が縮んだときは、縮んだ分だけカメラを上へ逃がし、少し先の足元へ向ける(主人公の頭が画面をふさがないように。
				 * ceilingY はカメラの高さの上限)。向きは yaw から作るので、距離が 0 でも消えない。outEye があればカメラの位置を返す
				 */
				static void ApplyToMainCamera(const aq::math::Vector3& focus, const float yaw, const float pitchDeg,
				                              const rules::GridMap* grid, const float ceilingY, aq::math::Vector3* outEye = nullptr);
			};
		}
	}
}
