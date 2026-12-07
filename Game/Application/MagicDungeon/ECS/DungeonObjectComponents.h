#pragma once


namespace app
{
	namespace md
	{
		namespace ecs
		{
			/**
			 * 階段の印(02 §3.3)。見た目は同じエンティティの BoxStaticMeshComponent
			 */
			class StairsComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::StairsComponent);

			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * 宝箱(02 §3.3)。P1 では置くだけの印で、開けられない。
			 * 中身の魔法と「開いたか」は P4 で足す。見た目は同じエンティティの BoxStaticMeshComponent
			 */
			class ChestComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::ChestComponent);

			public:
				/** 宝箱 ID(地図の文字 'a'〜'z') */
				char chestId = 0;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};




			/**
			 * ダンジョンのカメラの状態。カメラ用のエンティティ 1 体に載せ、DungeonCameraSystem だけが書く。
			 * ワールドと一緒に作り直すので、作り直したときは作成時の値(スタート位置)から追い始める。
			 */
			class DungeonCameraComponent : public aq::ecs::IComponent
			{
				ecsComponent(app::md::ecs::DungeonCameraComponent);

			public:
				/** 追っている注視点(指数平滑で主人公の位置へ寄せる) */
				aq::math::Vector3 focus;

				/** カメラの向き(Y 軸回り [rad]。0 で +Z を向く。大きくすると右へ回る)。プレイヤーの視点操作で変わる。
				    最初は +X(スタートの部屋から通路が伸びる向き)を向く */
				float yaw = 1.5707963f;

				/** カメラの仰角 [度](注視点から見たカメラの高さの角度。0 で水平、大きいほど上から見下ろす) */
				float pitchDeg = 18.0f;


			public:
				/** 実行時だけに使うので永続フィールドは無い(02 §3) */
				template <typename V>
				void Reflect(V&) {}
			};
		}
	}
}
