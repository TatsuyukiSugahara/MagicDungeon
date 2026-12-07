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
			 * 注視点のまわりを回る。壁にめり込まないよう、壁に当たる手前まで寄せる。揺らさない。
			 * 一時停止中・結果が出たあとも動かす
			 */
			class DungeonCameraSystem : public aq::ecs::SystemBase
			{
			public:
				void Update() override;


			public:
				/** メインカメラの画角・近遠平面・アスペクト比を設定する(ワールド作成時にメインスレッドで呼ぶ) */
				static void SetupMainCamera();

				/**
				 * 注視点 focus を yaw(Y 軸回り [rad])・仰角 pitchDeg [度] から見るカメラの位置と注視点を、メインカメラへ書く。
				 * grid があれば、注視点からカメラまでの線が壁のマスに入る手前まで距離を縮める(nullptr なら縮めない)
				 */
				static void ApplyToMainCamera(const aq::math::Vector3& focus, const float yaw, const float pitchDeg,
				                              const rules::GridMap* grid);
			};
		}
	}
}
