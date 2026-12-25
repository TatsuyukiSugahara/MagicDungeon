#include "stdafx.h"
#include "DungeonFlow.h"
#include "Data/AttributeTable.h"
#include "Data/DungeonData.h"
#include "Data/EnemyTable.h"
#include "Data/GrowthTable.h"
#include "Data/MagicTable.h"
#include "ECS/CombatComponents.h"
#include "ECS/DungeonObjectComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/DungeonCameraSystem.h"
#include "ECS/EnemyAISystem.h"
#include "ECS/PlayerAnimationSystem.h"
#include "ECS/MagicComponents.h"
#include "ECS/PlayerComponents.h"
#include "ECS/TorchLightSystem.h"
#include "Flow/DungeonStates.h"
#include "Rules/Growth.h"
#include "Types.h"
#include "UI/MagicDungeonScreens.h"
#include "Component/AnimationComponentSystem.h"
#include "Component/SpringBoneComponentSystem.h"
#include "Util/SimpleJson.h"
#include "Component/InstancedPointListComponentSystem.h"
#include "Component/InstancedStaticMeshComponentSystem.h"
#include "Component/ParticleComponentSystem.h"
#include "Core/AppHost.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace app
{
	namespace md
	{
		namespace
		{
			/**
			 * 主人公のモデルとアニメ(02 §3.3・09 §12)。生成 AI(Meshy)の魔女のモデルに、Tools/WitchRig/rig_witch.py(Blender)で
			 * 骨とアニメを付けた FBX。メートル・高さ 1.6 m・足元が原点・前向きで書き出してあるので、拡大や移動の補正をかけずにそのまま読む
			 * (エンティティの大きさは 1 倍)。材質のマップは Tools/WitchRig/convert_textures.py でエンジンの並び(R = metallic・G = roughness)に直した物
			 */
			static constexpr const char* PLAYER_MODEL_PATH   = "Assets/modelData/Witch/witch_rigged.fbx";
			static constexpr const char* PLAYER_TEXTURE_PATH = "Assets/modelData/Witch/witch_albedo.png";
			static constexpr const char* PLAYER_MR_PATH      = "Assets/modelData/Witch/witch_mr.png";
			static constexpr const char* PLAYER_NORMAL_PATH  = "Assets/modelData/Witch/witch_normal.png";   // DirectX の向き(convert_textures.py)
			static constexpr const char* PLAYER_IDLE_PATH    = "Assets/modelData/Witch/witch_rigged.fbx#WitchArmature|Idle";
			static constexpr const char* PLAYER_WALK_PATH    = "Assets/modelData/Witch/witch_rigged.fbx#WitchArmature|Walk";
			static constexpr const char* PLAYER_RUN_PATH     = "Assets/modelData/Witch/witch_rigged.fbx#WitchArmature|Run";
			static constexpr const char* PLAYER_ATTACK_PATH  = "Assets/modelData/Witch/witch_rigged.fbx#WitchArmature|Attack";
			static constexpr const char* PLAYER_CAST_PATH    = "Assets/modelData/Witch/witch_rigged.fbx#WitchArmature|Cast";
			/** 回避(12 §3)。体は使わず、アニメだけを読む(Tools/WitchRig/make_dodge.py) */
			static constexpr const char* PLAYER_DODGE_PATH    = "Assets/modelData/Witch/witch_dodge.fbx#WitchArmature|Dodge";
			static constexpr const char* PLAYER_BACKSTEP_PATH = "Assets/modelData/Witch/witch_dodge.fbx#WitchArmature|BackStep";
			static constexpr const char* PLAYER_GRAND_CAST_PATH = "Assets/modelData/Witch/witch_intro.fbx#WitchArmature|GrandCast";   // Tools/WitchRig/make_intro.py(13)
			static constexpr const char* PLAYER_CAST_MID_PATH   = "Assets/modelData/Witch/witch_cast.fbx#WitchArmature|CastMid";      // Tools/WitchRig/make_cast.py(14)
			static constexpr const char* PLAYER_CAST_GRAND_PATH = "Assets/modelData/Witch/witch_cast.fbx#WitchArmature|CastGrand";
			static constexpr const char* PLAYER_SPRING_PATH  = "Assets/modelData/Witch/witch_spring.json";   // 揺れもの(髪・ローブ・帽子の飾り。09 §13)

			/** 床の厚み [m](上面を Y = 0 に置く) */
			static constexpr float FLOOR_THICKNESS = 0.2f;

			/** ベイクのセルの 1 辺 [m](視錐台カリングの単位) */
			static constexpr float BAKE_CELL_SIZE = 16.0f;

			/** 絵のアセットのフォルダ(09 §11。床・壁・天井の OBJ とテクスチャ。ArtLoader で先に読んでおく) */
			static constexpr const char* ART_DIR = "Assets/MagicDungeon/Art/";

			/** 床・壁・天井の見た目の種類の数(マスごとに (x * 7 + y * 13) % 種類数 で選ぶ。09 §11.1) */
			static constexpr int32_t TILE_VARIANT_COUNT = 3;

			/**
			 * 床・壁・天井の共有メッシュ(InstancedPBRLit。G-Buffer に書き、ライトと影を受ける。09 §3・§11)。材質と影の設定はメッシュ単位。
			 * 床と壁は種類ごとに別メッシュ(md_floor_0..2 / md_wall_0..2)。名前は種類の添字を付けて作る
			 */
			static constexpr const char* FLOOR_MESH_NAMES[TILE_VARIANT_COUNT] = { "md_floor_0", "md_floor_1", "md_floor_2" };
			/** 壁の種類: 普通の 3 種 + 崩れた 2 種(09 §11.9)。並びは WallKind の戻り値と同じ */
			static constexpr int32_t     WALL_KIND_COUNT = TILE_VARIANT_COUNT + 2;
			static constexpr const char* WALL_MESH_NAMES[WALL_KIND_COUNT] = {
				"md_wall_0", "md_wall_1", "md_wall_2", "md_wall_broken_0", "md_wall_broken_1" };
			static constexpr int32_t     BROKEN_WALL_PERIOD = 16;   // (x * 7 + y * 13) % 16 が 0 か 1 のマスを崩れた壁にする

			/** 天井の共有メッシュ(InstancedPBRLit。影を落とさない・透かさない。09 §3) */
			static constexpr const char* CEILING_MESH_NAME = "md_ceiling";

			/** 床・壁・天井の OBJ(床は md_floor.obj、壁と天井は md_box_uv.obj。09 §11.1) */
			static constexpr const char* FLOOR_OBJ_PATH = "Assets/MagicDungeon/Art/md_floor.obj";
			static constexpr const char* BOX_OBJ_PATH   = "Assets/MagicDungeon/Art/md_box_uv.obj";

			/** 天井の板の厚み [m](下面を wallHeight に置く) */
			static constexpr float CEILING_THICKNESS = 0.2f;

			/** 床・壁・印の箱の材質(PBR。誘電体・粗い面。床・壁・天井は metallic/roughness マップが読めるまでの定数) */
			static constexpr float BOX_METALLIC  = 0.0f;
			static constexpr float BOX_ROUGHNESS = 0.85f;

			/** 壁の鏡面反射の強さ(F0 の倍率。既定 0.5)。粗さのマップを下げて凹凸を立てたぶん、壁が光りすぎないよう抑える(2026-12-11 ユーザー確認) */
			static constexpr float WALL_SPECULAR = 0.10f;

			/** 種類ごとの明るさの係数(インスタンス色 = 白 × 係数。タイルの繰り返しを目立たなくする。09 §11.1) */
			static constexpr float TILE_VARIANT_BRIGHTNESS[TILE_VARIANT_COUNT] = { 1.00f, 0.95f, 1.05f };

			/** 天井の色(基本色。テクスチャの色をそのまま出す) */
			static const aq::math::Vector4 CEILING_COLOR = { 1.0f, 1.0f, 1.0f, 1.0f };

			/**
			 * 宝箱・階段・扉(StaticMeshComponent。OBJ + 絵 + 法線マップ。PBR で描き、トゥーンにする。09 §11.2)。
			 * 宝箱の大きさは本体の実寸(md_chest_body.obj はメートルで、エンティティの scale は 1。ふたは md_chest_lid.obj の
			 * かまぼこ形で高さ 0.25 m。曲面の法線を崩さないよう伸ばさない。2026-12-12 ユーザー確認で上面を曲面にした)。
			 * ふたの原点(蝶番)は本体の後ろの上の辺 = 本体の中心 + (0, CHEST_SIZE.y / 2, −CHEST_SIZE.z / 2)
			 */
			static const aq::math::Vector3 CHEST_SIZE       = { 1.0f, 0.5f, 0.7f };
			static const aq::math::Vector3 CHEST_MODEL_SCALE = { 1.0f, 1.0f, 1.0f };   // OBJ が実寸なので伸ばさない

			/**
			 * 階段(壁のアーチの入口へ、床から下りていく段。09 §17)。md_stairs.obj はメートルの実寸で、マスの大きさ 2 m・壁の高さ 5 m に合わせてある
			 * (原点は階段のマスの中心の床の上面。+Z が手前)。階段のマスの床と、奥の壁のマスを、このモデルが受け持つ。
			 * 松明は、入口の左右の壁に付ける(中心から STAIRS_TORCH_X、高さ STAIRS_TORCH_Y)
			 */
			static const aq::math::Vector3 STAIRS_MODEL_SCALE = { 1.0f, 1.0f, 1.0f };
			static constexpr float         STAIRS_TORCH_X     = 1.17f;
			static constexpr float         STAIRS_TORCH_Y     = 1.55f;

			/** 階段の松明の通し番号の始まり(壁の松明と重ならない番号。揺れをずらすのに使う) */
			static constexpr int32_t STAIRS_TORCH_SERIAL = 1000;

			/** 宝箱・階段・扉の絵のアセット(ArtLoader で先に読んでおく。09 §11.3)。扉の形は床・壁と同じ md_box_uv.obj */
			static constexpr const char* CHEST_BODY_OBJ_PATH = "Assets/MagicDungeon/Art/md_chest_body.obj";
			static constexpr const char* CHEST_LID_OBJ_PATH  = "Assets/MagicDungeon/Art/md_chest_lid.obj";
			static constexpr const char* CHEST_TEXTURE_PATH  = "Assets/MagicDungeon/Art/md_chest.png";
			static constexpr const char* CHEST_NORMAL_PATH   = "Assets/MagicDungeon/Art/md_chest_n.png";
			static constexpr const char* CHEST_MR_PATH       = "Assets/MagicDungeon/Art/md_chest_mr.png";   // 金具だけ metallic 1(09 §11.10)
			static constexpr const char* STAIRS_OBJ_PATH     = "Assets/MagicDungeon/Art/md_stairs.obj";
			static constexpr const char* STAIRS_TEXTURE_PATH = "Assets/MagicDungeon/Art/md_stairs.png";
			static constexpr const char* STAIRS_NORMAL_PATH  = "Assets/MagicDungeon/Art/md_stairs_n.png";
			static constexpr const char* DOOR_TEXTURE_PATH   = "Assets/MagicDungeon/Art/md_door.png";
			static constexpr const char* DOOR_NORMAL_PATH    = "Assets/MagicDungeon/Art/md_door_n.png";

			/** 環境光(弱め。一様な光を減らして、松明の陰影と法線の凹凸を見せる。初めの値。ユーザー確認で決める。09 §11.9.2) */
			static const aq::math::Vector3 AMBIENT_COLOR     = { 0.30f, 0.30f, 0.36f };
			static constexpr float         AMBIENT_INTENSITY = 0.35f;

			/** ディレクショナルライト(弱め。主人公の影を落とすのと、部屋の外で主人公が暗くなりすぎないため。初めの値。09 §11.9.2) */
			static const aq::math::Vector3 DIRECTIONAL_DIRECTION = { 0.3f, -1.0f, 0.4f };
			static const aq::math::Vector3 DIRECTIONAL_COLOR     = { 1.0f, 0.95f, 0.9f };
			static constexpr float         DIRECTIONAL_INTENSITY = 0.2f;

			/**
			 * 松明の点光源(09 §11.9.2)。どれを点けるかと揺れ・fade は TorchLightSystem が決める。
			 * 位置は炎の位置から面の外向きに TORCH_LIGHT_FORWARD だけ前
			 */
			static const aq::math::Vector3 TORCH_LIGHT_COLOR     = { 1.0f, 0.62f, 0.30f };
			static constexpr float         TORCH_LIGHT_INTENSITY = 4.0f;
			static constexpr float         TORCH_LIGHT_RANGE     = 7.0f;
			static constexpr float         TORCH_LIGHT_FORWARD   = 0.10f;

			/** 松明の取り付け点の高さ [m](床の上面から。09 §11.9.3) */
			static constexpr float TORCH_HEIGHT = 2.2f;

			/** 松明の取り付け点を壁の面から浮かせる量 [m](面と重なってちらつかないように) */
			static constexpr float TORCH_WALL_GAP = 0.002f;

			/** 炎の位置(松明のモデルの空間。棒の上端の中心。+Y が上、+Z が壁の外。md_torch.obj と合わせる) */
			static const aq::math::Vector3 TORCH_FLAME_OFFSET = { 0.0f, 0.40f, 0.12f };

			/** 松明を付ける間隔(壁の面の (x * 5 + y * 3 + d) をこれで割った余りが 0 の面に付ける。部屋の中と通路。09 §11.9.3) */
			static constexpr int32_t TORCH_ROOM_PERIOD     = 4;
			static constexpr int32_t TORCH_CORRIDOR_PERIOD = 6;

			/** 松明の材質(PBR。トゥーンにしない。09 §11.9.2) */
			static constexpr float TORCH_METALLIC  = 0.0f;
			static constexpr float TORCH_ROUGHNESS = 0.8f;

			/** 松明の絵のアセット(ArtLoader で先に読んでおく。09 §11.9) */
			static constexpr const char* TORCH_OBJ_PATH      = "Assets/MagicDungeon/Art/md_torch.obj";
			static constexpr const char* TORCH_TEXTURE_PATH  = "Assets/MagicDungeon/Art/md_torch.png";
			static constexpr const char* TORCH_NORMAL_PATH   = "Assets/MagicDungeon/Art/md_torch_n.png";
			static constexpr const char* TORCH_PARTICLE_PATH = "Assets/MagicDungeon/Art/md_torch_flame.particle";

			/**
			 * がれき(09 §11.9.3)。種類ごとに別のメッシュ(md_rubble_N.obj。原点は底面の中心・+Y が上・メートル)で、絵は md_rubble.png を共有する。
			 * 当たりは持たない(見た目だけ)。並びは種類の番号 ((x * 5 + y * 3) % 9) / 3 と同じ
			 */
			static constexpr int32_t     RUBBLE_KIND_COUNT  = 3;
			static constexpr int32_t     RUBBLE_KIND_PERIOD = RUBBLE_KIND_COUNT * 3;
			static constexpr const char* RUBBLE_MESH_NAMES[RUBBLE_KIND_COUNT] = { "md_rubble_0", "md_rubble_1", "md_rubble_2" };
			static constexpr const char* RUBBLE_OBJ_PATHS [RUBBLE_KIND_COUNT] = {
				"Assets/MagicDungeon/Art/md_rubble_0.obj", "Assets/MagicDungeon/Art/md_rubble_1.obj", "Assets/MagicDungeon/Art/md_rubble_2.obj" };
			static constexpr const char* RUBBLE_ART_BASE_NAME = "md_rubble";

			/** がれきを置くマスの間引き((x * 11 + y * 17) をこれで割った余りが 0 でないマスに置く) */
			static constexpr int32_t RUBBLE_SKIP_PERIOD = 3;

			/**
			 * がれきのモデルの床の上の半幅 [m](md_rubble_N.obj は |x|・|z| ≤ 0.175)。置く点は、壁の面からこの半幅 × 倍率だけ内側
			 * (大きいものほど中心寄り。45° 回したときの角は壁に少し埋まるが、壁に隠れる)
			 */
			static constexpr float RUBBLE_HALF_WIDTH = 0.175f;

			/** がれきの Y 軸の回転の刻み(45° = π/4 [rad])と段の数 */
			static constexpr float   RUBBLE_YAW_STEP  = 0.785398163f;
			static constexpr int32_t RUBBLE_YAW_COUNT = 8;

			/**
			 * がれきの大きさの倍率: RUBBLE_SCALE_BASE + RUBBLE_SCALE_STEP × (((x * 2 + y * 13) % RUBBLE_SCALE_PERIOD) / 3)(1.0〜3.0)。
			 * 大きさをばらつかせる(2026-12-12 ユーザー確認で 0.8〜1.2 から変えた。小さすぎて見えなかった)
			 */
			static constexpr float   RUBBLE_SCALE_BASE   = 1.0f;
			static constexpr float   RUBBLE_SCALE_STEP   = 0.5f;
			static constexpr int32_t RUBBLE_SCALE_COUNT  = 5;
			static constexpr int32_t RUBBLE_SCALE_PERIOD = RUBBLE_SCALE_COUNT * 3;   // 隅の座標は規則的なので、% 5 より大きな周期で割って段を散らす

			/** 向きの番号 d = 0..3 の隣のマスへのずれ(09 §11.9.3。0 = (x + 1, y)、1 = (x - 1, y)、2 = (x, y + 1)、3 = (x, y - 1)) */
			static constexpr int32_t DIRECTION_COUNT = 4;
			static constexpr int32_t DIRECTION_DX[DIRECTION_COUNT] = { 1, -1, 0,  0 };
			static constexpr int32_t DIRECTION_DY[DIRECTION_COUNT] = { 0,  0, 1, -1 };

			/**
			 * トゥーンの金属のハイライトと法線の凹凸(09 §11.10。エンジンのトゥーン設計 §8)。全体で 1 組。
			 * 凹凸は法線マップをかけた N·L を段に混ぜる割合。ハイライトは段の閾値・ぼかし・強さ・白に寄せる割合。
			 * 値は 2026-12-12 のユーザー確認で決めた(デバッグ UI で合わせた値を丸めた。初めの値は 0.3・0.5・0.05・1.5・0.5)
			 */
			static constexpr float TOON_DETAIL_MIX   = 0.5f;
			static constexpr float TOON_HL_THRESHOLD = 0.5f;
			static constexpr float TOON_HL_SOFTNESS  = 0.05f;
			static constexpr float TOON_HL_INTENSITY = 10.0f;
			static constexpr float TOON_HL_WHITE_MIX = 0.7f;

			/** トゥーンの陰の段(09 §10。エンジンのトゥーン設計)。境目の N·L・境目のぼかし・陰の側に残す光の割合 */
			static constexpr float TOON_THRESHOLD   = 0.3f;
			static constexpr float TOON_SOFTNESS    = 0.04f;
			static constexpr float TOON_SHADOW_TONE = 0.35f;


			/** 地図の文字が静的な壁のマスか。扉('1'〜'9')は床として作り、閉じている間の通れなさは扉の表が持つ(02 §4) */
			bool IsWallTile(const char tile)
			{
				return tile == '#';
			}


			/** 地図の文字が扉のマスか */
			bool IsDoorTile(const char tile)
			{
				return tile >= '1' && tile <= '9';
			}


			/** 静的な壁だけの通れないマスの表を作る(rules::GridMap の並び。段 cz = height - 1 - y) */
			void BuildBlockedTiles(const DungeonData& dungeon, std::vector<uint8_t>& out)
			{
				out.assign(static_cast<uint32_t>(dungeon.width) * static_cast<uint32_t>(dungeon.height), 0);
				for (int32_t y = 0; y < dungeon.height; ++y) {
					const int32_t cz = dungeon.height - 1 - y;
					for (int32_t x = 0; x < dungeon.width; ++x) {
						out[static_cast<uint32_t>(cz) * static_cast<uint32_t>(dungeon.width) + static_cast<uint32_t>(x)] =
							IsWallTile(dungeon.TileAt(x, y)) ? 1 : 0;
					}
				}
			}


			/** 部屋 ID を rooms の添字にする(System が毎フレーム文字列を比べないよう、作成時に 1 回だけ引く)。無ければ -1 */
			int32_t FindRoomIndex(const DungeonData& dungeon, const std::string& roomId)
			{
				if (roomId.empty()) { return -1; }
				for (uint32_t r = 0; r < dungeon.rooms.size(); ++r) {
					if (dungeon.rooms[r].id == roomId) { return static_cast<int32_t>(r); }
				}
				return -1;
			}


			/** マス (x, y) の見た目の種類(0..TILE_VARIANT_COUNT-1。09 §11.1) */
			int32_t TileVariant(const int32_t x, const int32_t y)
			{
				return (x * 7 + y * 13) % TILE_VARIANT_COUNT;
			}


			/** 壁のマス (x, y) の種類(0..WALL_KIND_COUNT-1。3・4 が崩れた壁。09 §11.9) */
			int32_t WallKind(const int32_t x, const int32_t y)
			{
				const int32_t h = (x * 7 + y * 13) % BROKEN_WALL_PERIOD;
				if (h == 0) { return TILE_VARIANT_COUNT; }
				if (h == 1) { return TILE_VARIANT_COUNT + 1; }
				return TileVariant(x, y);
			}


			/**
			 * 絵のアセットのメッシュを登録する(OBJ + 色 + 法線マップ + metallic/roughness マップ。09 §11.1)。
			 * テクスチャは ART_DIR の baseName.png / baseName_n.png / baseName_mr.png。名前レジストリが持つので、2 回目以降は既存を返す
			 */
			aq::graphics::InstancedStaticMesh* RegisterArtMesh(const char* meshName, const char* objPath, const char* baseName)
			{
				const std::string basePath = std::string(ART_DIR) + baseName;
				const std::string albedo   = basePath + ".png";
				const std::string normal   = basePath + "_n.png";
				const std::string mr       = basePath + "_mr.png";
				auto* mesh = aq::graphics::InstancedStaticMesh::RegisterFromModel(
					meshName, objPath, albedo.c_str(), aq::graphics::StaticMesh::ShaderType::InstancedPBRLit);
				if (mesh != nullptr) {
					mesh->SetNormalMap(normal.c_str());
					mesh->SetMetallicRoughnessMap(mr.c_str());
					mesh->SetPBRMaterial(BOX_METALLIC, BOX_ROUGHNESS);
				}
				return mesh;
			}


			/**
			 * 共有のメッシュ(床・壁・天井の箱)をインスタンス点に並べたエンティティを作り、動かないのでベイクする(02 §3.3)。
			 * 点はワールド座標で置く(エンティティは原点・無回転・等倍)。meshName は RegisterArtMesh で登録した名前。
			 */
			aq::ecs::EntityHandle CreateInstancedBoxes(const char* debugName, const char* meshName, std::vector<aq::ecs::InstancePoint>&& points)
			{
				auto entity = aq::ecs::EntityContext::Get().CreateEntity<
					aq::ecs::InstancedStaticMeshComponent,
					aq::ecs::InstancedPointListComponent>();
				entity.GetComponent<aq::ecs::InstancedStaticMeshComponent>()->SetMesh(meshName);

				auto* pointList = entity.GetComponent<aq::ecs::InstancedPointListComponent>();
				pointList->InstancePoints() = std::move(points);

				// 床・壁・天井のメッシュは ±0.5 の単位キューブ(md_floor.obj / md_box_uv.obj)。
				const aq::math::AABB boxBounds(aq::math::Vector3(0.0f, 0.0f, 0.0f), aq::math::Vector3(0.5f, 0.5f, 0.5f));
				pointList->BakeStatic(aq::math::Matrix4x4::Identity, boxBounds, BAKE_CELL_SIZE);
#ifdef AQ_DEBUG_IMGUI
				entity.GetComponent<aq::ecs::EntityDebugTag>()->SetName(debugName);
#else
				(void)debugName;
#endif
				return entity.GetHandle();
			}


			/**
			 * 1 つずつ置く印のモデル(宝箱の本体とふた・階段・扉)を作る。Component T を一緒に付ける。
			 * PBR で描き(ライトと影を受ける。09 §3)、トゥーンにする(09 §10)。OBJ はメートル・+Y 上なので既定の Z-up 補正をかけない(09 §11.2)。
			 * metallic/roughness のマップは、金属のハイライトを付ける物(宝箱)だけ渡す(トゥーンは金属のハイライトにだけ使う。
			 * エンジンのトゥーン設計 §8・09 §11.10)。nullptr なら材質の定数のまま
			 */
			template <typename T>
			aq::ecs::Entity CreateMarkerModel(const char* debugName, const char* kind, const aq::math::Vector3& position,
			                                  const aq::math::Vector3& size, const char* modelPath, const char* texturePath,
			                                  const char* normalPath, const char* metallicRoughnessPath = nullptr)
			{
				aq::ecs::Entity entity = aq::ecs::EntityContext::Get().CreateEntity<aq::ecs::StaticMeshComponent, T>();

				auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
				transform->position = position;
				transform->scale    = size;

				// SetShaderType・材質・フラグ・法線マップは SetModelPath より前に呼ぶ(読み込みの完了時に効く)
				auto* mesh = entity.GetComponent<aq::ecs::StaticMeshComponent>();
				mesh->SetShaderType(aq::graphics::StaticMesh::ShaderType::PBRLit);
				mesh->SetModelLocalMatrix(aq::math::Matrix4x4::Identity);
				mesh->GetStaticMesh()->SetMetallic(BOX_METALLIC);
				mesh->GetStaticMesh()->SetRoughness(BOX_ROUGHNESS);
				mesh->GetStaticMesh()->SetMaterialFlag(aq::graphics::MatFlag_Toon, true);
				if (metallicRoughnessPath != nullptr) { mesh->SetMetallicRoughnessPath(metallicRoughnessPath); }
				mesh->SetNormalMapPath(normalPath);
				mesh->SetModelPath(modelPath, texturePath);
				aq::StartupMarkf("[md] marker: pbr=1 toon=1 kind=%s model=%s", kind, modelPath);
#ifdef AQ_DEBUG_IMGUI
				entity.GetComponent<aq::ecs::EntityDebugTag>()->SetName(debugName);
#else
				(void)debugName;
#endif
				return entity;
			}


			/**
			 * ライト(02 §8.2): 弱い環境光 + 弱いディレクショナル(影用)。点光源はここでは空にするだけで、
			 * 松明の灯りは TorchLightSystem が毎フレーム入れ直す(09 §11.9.2)。
			 * 床・壁(InstancedPBRLit)と印の箱(PBR)もライトと影を受ける(09 §3)。
			 */
			void SetupLights()
			{
				auto& lights = aq::graphics::LightManager::Get();
				lights.SetAmbientColor(AMBIENT_COLOR);
				lights.SetAmbientIntensity(AMBIENT_INTENSITY);
				lights.SetToonParams(TOON_THRESHOLD, TOON_SOFTNESS, TOON_SHADOW_TONE);   // トゥーンの物(主人公・宝箱・階段・扉)の陰(09 §10)
				lights.SetToonDetail(TOON_DETAIL_MIX);                                  // 法線の凹凸(09 §11.10)
				lights.SetToonHighlight(TOON_HL_THRESHOLD, TOON_HL_SOFTNESS, TOON_HL_INTENSITY, TOON_HL_WHITE_MIX);   // 金具のハイライト(09 §11.10)

				aq::math::Vector3 direction = DIRECTIONAL_DIRECTION;
				direction.Normalize();
				lights.SetDirectionalLightCount(1);
				lights.SetDirectionalLight(0, direction, DIRECTIONAL_COLOR, DIRECTIONAL_INTENSITY);

				lights.ClearPointLights();
			}


			/** マス (x, y) がどれかの部屋の矩形(両端を含む)に入るか(09 §11.9.3) */
			bool IsInRoom(const DungeonData& dungeon, const int32_t x, const int32_t y)
			{
				for (const auto& room : dungeon.rooms) {
					if (x >= room.x0 && x <= room.x1 && y >= room.y0 && y <= room.y1) { return true; }
				}
				return false;
			}


			/** 隣に松明を付けないマス(開始・階段・宝箱)か(09 §11.9.3) */
			bool IsTorchExcludedTile(const DungeonData& dungeon, const int32_t x, const int32_t y)
			{
				if (x == dungeon.startX && y == dungeon.startY) { return true; }
				const char tile = dungeon.TileAt(x, y);
				return tile == 'G' || (tile >= 'a' && tile <= 'z');
			}


			/**
			 * 松明を 1 本作る(09 §11.9)。本体(StaticMeshComponent + TorchComponent)と炎(ParticleEmitterComponent)の 2 体。
			 * mountPosition は壁の面の取り付け点、outward は面の外向きの単位ベクトル(XZ)。作ったハンドルは outEntities に積む
			 */
			void CreateTorch(const aq::math::Vector3& mountPosition, const aq::math::Vector3& outward, const int32_t serialIndex,
			                 std::vector<aq::ecs::EntityHandle>& outEntities)
			{
				auto& context = aq::ecs::EntityContext::Get();

				// モデルの +Z を面の外向きにする。Y 軸回りに +θ 回すと (0, 0, 1) は (sinθ, 0, cosθ) へ向く
				const float yaw = std::atan2(outward.x, outward.z);

				// 炎の位置 = 取り付け点 + 回したオフセット(Y 軸回りの回転なので、高さはそのまま・前は外向きへ)
				const aq::math::Vector3 flamePosition(mountPosition.x + outward.x * TORCH_FLAME_OFFSET.z,
				                                      mountPosition.y + TORCH_FLAME_OFFSET.y,
				                                      mountPosition.z + outward.z * TORCH_FLAME_OFFSET.z);

				aq::ecs::EntityHandle torchHandle;

				// 本体。PBR で描き、トゥーンにしない(背景の一部。09 §11.9.2)。SetShaderType・材質・法線マップは SetModelPath より前に呼ぶ
				{
					auto entity = context.CreateEntity<aq::ecs::StaticMeshComponent, ecs::TorchComponent>();

					auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
					transform->position = mountPosition;
					transform->rotation.SetRotation(aq::math::Vector3::Up, yaw);

					auto* mesh = entity.GetComponent<aq::ecs::StaticMeshComponent>();
					mesh->SetShaderType(aq::graphics::StaticMesh::ShaderType::PBRLit);
					mesh->SetModelLocalMatrix(aq::math::Matrix4x4::Identity);   // OBJ はメートル・+Y 上(既定の Z-up 補正をかけない)
					mesh->GetStaticMesh()->SetMetallic(TORCH_METALLIC);
					mesh->GetStaticMesh()->SetRoughness(TORCH_ROUGHNESS);
					mesh->SetNormalMapPath(TORCH_NORMAL_PATH);
					mesh->SetModelPath(TORCH_OBJ_PATH, TORCH_TEXTURE_PATH);

					auto* torch = entity.GetComponent<ecs::TorchComponent>();
					torch->lightPosition  = aq::math::Vector3(flamePosition.x + outward.x * TORCH_LIGHT_FORWARD,
					                                          flamePosition.y,
					                                          flamePosition.z + outward.z * TORCH_LIGHT_FORWARD);
					torch->lightColor     = TORCH_LIGHT_COLOR;
					torch->lightIntensity = TORCH_LIGHT_INTENSITY;
					torch->lightRange     = TORCH_LIGHT_RANGE;
					torch->serialIndex    = serialIndex;
#ifdef AQ_DEBUG_IMGUI
					entity.GetComponent<aq::ecs::EntityDebugTag>()->SetName("MDTorch");
#endif
					torchHandle = entity.GetHandle();
					outEntities.push_back(torchHandle);
				}

				// 炎(ループするパーティクル。止めるのは EffectSystem)
				{
					auto entity = context.CreateEntity<aq::ecs::ParticleEmitterComponent>();

					auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
					transform->position = flamePosition;
					transform->rotation.SetRotation(aq::math::Vector3::Up, yaw);
					entity.GetComponent<aq::ecs::ParticleEmitterComponent>()->SetAsset(TORCH_PARTICLE_PATH);
#ifdef AQ_DEBUG_IMGUI
					entity.GetComponent<aq::ecs::EntityDebugTag>()->SetName("MDTorchFlame");
#endif
					if (auto* torch = context.GetComponent<ecs::TorchComponent>(torchHandle)) { torch->flameHandle = entity.GetHandle(); }
					outEntities.push_back(entity.GetHandle());
				}
			}


			/**
			 * 壁の面に松明を置く(09 §11.9.3。地図から決定的に決める)。地図を y → x の順に走査し、壁のマスごとに向き d = 0〜3 の順で調べ、
			 * 隣が床(扉を除く)で、開始・階段・宝箱でなく、(x * 5 + y * 3 + d) が部屋の中なら 4・通路なら 6 で割り切れる面に付ける。
			 * 付けた順が通し番号。作ったハンドルは outEntities に積む
			 * @return 置いた松明の数
			 */
			uint32_t PlaceTorches(const DungeonData& dungeon, std::vector<aq::ecs::EntityHandle>& outEntities)
			{
				uint32_t torchCount = 0;
				for (int32_t y = 0; y < dungeon.height; ++y) {
					for (int32_t x = 0; x < dungeon.width; ++x) {
						if (!IsWallTile(dungeon.TileAt(x, y))) { continue; }

						for (int32_t d = 0; d < DIRECTION_COUNT; ++d) {
							const int32_t nx       = x + DIRECTION_DX[d];
							const int32_t ny       = y + DIRECTION_DY[d];
							const char    neighbor = dungeon.TileAt(nx, ny);   // 範囲外は '#'
							if (IsWallTile(neighbor) || IsDoorTile(neighbor)) { continue; }
							if (IsTorchExcludedTile(dungeon, nx, ny)) { continue; }

							const int32_t period = IsInRoom(dungeon, nx, ny) ? TORCH_ROOM_PERIOD : TORCH_CORRIDOR_PERIOD;
							if ((x * 5 + y * 3 + d) % period != 0) { continue; }

							// 面の外向き = 隣のマスの中心 - 壁のマスの中心(Z の向きは TileCenterZ に任せる)
							aq::math::Vector3 outward(dungeon.TileCenterX(nx) - dungeon.TileCenterX(x), 0.0f,
							                          dungeon.TileCenterZ(ny) - dungeon.TileCenterZ(y));
							outward.Normalize();

							const float             faceDistance = dungeon.tileSize * 0.5f + TORCH_WALL_GAP;
							const aq::math::Vector3 mountPosition(dungeon.TileCenterX(x) + outward.x * faceDistance,
							                                      TORCH_HEIGHT,
							                                      dungeon.TileCenterZ(y) + outward.z * faceDistance);
							CreateTorch(mountPosition, outward, static_cast<int32_t>(torchCount), outEntities);
							++torchCount;
						}
					}
				}
				return torchCount;
			}


			/**
			 * 階段の手前(人が来る側)の向きの番号 d。隣が床で、反対側が壁の側から、スタートに近い側を選ぶ(09 §17)。
			 * 少なくとも 1 つあることは、LoadDungeonData が確かめている。奥の壁のマスは、反対の向きの隣
			 */
			int32_t FindStairsFront(const DungeonData& dungeon)
			{
				const int32_t x = dungeon.stairsX;
				const int32_t y = dungeon.stairsY;

				int32_t bestScore = INT32_MAX;
				int32_t best      = 0;
				for (int32_t d = 0; d < DIRECTION_COUNT; ++d) {
					const int32_t nx = x + DIRECTION_DX[d];
					const int32_t ny = y + DIRECTION_DY[d];
					if (IsWallTile(dungeon.TileAt(nx, ny))) { continue; }
					if (!IsWallTile(dungeon.TileAt(x - DIRECTION_DX[d], y - DIRECTION_DY[d]))) { continue; }

					const int32_t score = std::abs(nx - dungeon.startX) + std::abs(ny - dungeon.startY);
					if (score < bestScore) {
						bestScore = score;
						best      = d;
					}
				}
				return best;
			}


			/** マス (x, y) が扉のマスに 4 近傍で接するか(がれきを置かないマス。09 §11.9.3) */
			bool IsNextToDoor(const DungeonData& dungeon, const int32_t x, const int32_t y)
			{
				for (int32_t d = 0; d < DIRECTION_COUNT; ++d) {
					if (IsDoorTile(dungeon.TileAt(x + DIRECTION_DX[d], y + DIRECTION_DY[d]))) { return true; }
				}
				return false;
			}


			/** がれきを置かないマス(開始・階段・宝箱・敵の初期位置)か(09 §11.9.3) */
			bool IsRubbleExcludedTile(const DungeonData& dungeon, const int32_t x, const int32_t y)
			{
				if (IsTorchExcludedTile(dungeon, x, y)) { return true; }
				for (const auto& enemy : dungeon.enemies) {
					if (enemy.x == x && enemy.y == y) { return true; }
				}
				return false;
			}


			/**
			 * 部屋の隅のマスにがれきを置く(09 §11.9.3。地図から決定的に決める)。床のマス(扉を除く)で、横(向き 0・1)と縦(向き 2・3)の
			 * 両方に壁が接し、除くマスでも扉の隣でもなく、(x * 11 + y * 17) % 3 != 0 のマスに 1 個。横・縦それぞれ番号の小さい向きの間の隅へ、大きさに合わせて寄せる。
			 * 点は種類ごとに outPoints に積む
			 * @return 置いたがれきの数
			 */
			uint32_t PlaceRubble(const DungeonData& dungeon, std::vector<aq::ecs::InstancePoint> (&outPoints)[RUBBLE_KIND_COUNT])
			{
				uint32_t rubbleCount = 0;
				for (int32_t y = 0; y < dungeon.height; ++y) {
					for (int32_t x = 0; x < dungeon.width; ++x) {
						const char tile = dungeon.TileAt(x, y);
						if (IsWallTile(tile) || IsDoorTile(tile)) { continue; }
						if (IsRubbleExcludedTile(dungeon, x, y) || IsNextToDoor(dungeon, x, y)) { continue; }
						if ((x * 11 + y * 17) % RUBBLE_SKIP_PERIOD == 0) { continue; }

						// 横と縦で、壁が接する番号の小さい向き(無ければ -1)。向かい合う 2 面だけ(まっすぐな通路)は隅ではない
						int32_t sideDirection     = -1;
						int32_t verticalDirection = -1;
						for (int32_t d = DIRECTION_COUNT - 1; d >= 0; --d) {
							if (!IsWallTile(dungeon.TileAt(x + DIRECTION_DX[d], y + DIRECTION_DY[d]))) { continue; }
							if (DIRECTION_DY[d] == 0) { sideDirection = d; } else { verticalDirection = d; }
						}
						if (sideDirection < 0 || verticalDirection < 0) { continue; }

						const float scale = RUBBLE_SCALE_BASE + RUBBLE_SCALE_STEP * static_cast<float>(((x * 2 + y * 13) % RUBBLE_SCALE_PERIOD) / 3);

						// 隅へ寄せる: 各向きの隣のマスの中心へ向かう向きに、壁の面から半幅 × 倍率だけ内側まで(Z の向きは TileCenterZ に任せる)
						const float centerX = dungeon.TileCenterX(x);
						const float centerZ = dungeon.TileCenterZ(y);
						const float shift   = dungeon.tileSize * 0.5f - RUBBLE_HALF_WIDTH * scale;
						const float shiftX  = (dungeon.TileCenterX(x + DIRECTION_DX[sideDirection]) > centerX) ? shift : -shift;
						const float shiftZ  = (dungeon.TileCenterZ(y + DIRECTION_DY[verticalDirection]) > centerZ) ? shift : -shift;

						// 種類は間引きの式と独立に選ぶ((x + y) % 3 だと、間引きの (x * 11 + y * 17) % 3 = 2(x + y) % 3 と重なり、種類 0 が出ない)
						const int32_t kind  = ((x * 5 + y * 3) % RUBBLE_KIND_PERIOD) / RUBBLE_KIND_COUNT;
						const float   yaw   = static_cast<float>((x * 13 + y * 7) % RUBBLE_YAW_COUNT) * RUBBLE_YAW_STEP;

						aq::ecs::InstancePoint point;
						point.position.Set(centerX + shiftX, 0.0f, centerZ + shiftZ);   // 底面を床の上面(Y = 0)に置く
						point.rotation.SetRotation(aq::math::Vector3::Up, yaw);
						point.scale.Set(scale, scale, scale);
						outPoints[kind].push_back(point);
						++rubbleCount;
					}
				}
				return rubbleCount;
			}
		}


		DungeonFlow::DungeonFlow()
		{
		}


		DungeonFlow::~DungeonFlow()
		{
		}


		void DungeonFlow::Initialize()
		{
			// 画面の登録。名前は他のゲームの画面(Title / Loading / AquaDash*)と衝突しないよう MD を付ける。
			auto& screens = aq::ui::UIContext::Get().Screens();
			screens.Register<TitleScreen>   (SCREEN_TITLE,    "Assets/MagicDungeon/UI/Title.screen.json");
			screens.Register<LoadingScreen> (SCREEN_LOADING,  "Assets/MagicDungeon/UI/Loading.screen.json");
			screens.Register<HudScreen>     (SCREEN_HUD,      "Assets/MagicDungeon/UI/Hud.screen.json");
			screens.Register<ClearScreen>   (SCREEN_CLEAR,    "Assets/MagicDungeon/UI/Clear.screen.json");
			screens.Register<MagicMenuScreen>(SCREEN_MAGIC_MENU, "Assets/MagicDungeon/UI/MagicMenu.screen.json");
			screens.Register<QuitConfirmScreen>(SCREEN_QUIT_CONFIRM, "Assets/MagicDungeon/UI/QuitConfirm.screen.json");
			screens.Register<GameOverScreen>(SCREEN_GAMEOVER, "Assets/MagicDungeon/UI/GameOver.screen.json");

			// セッションエンティティ(1 体だけ)。ワールドを作り直しても残し、中身だけ入れ替える(02 §3.1)。
			// 扉の状態を足した通れないマスの表(DoorGridComponent。02 §4)と、鳴らしてほしい魔法の音(MagicSoundComponent。14 §5.4)も、ここに載せる。
			{
				auto entity = aq::ecs::EntityContext::Get().CreateEntity<
					ecs::DungeonSessionComponent,
					ecs::DungeonResultComponent,
					ecs::DoorGridComponent,
					ecs::MagicSoundComponent>();
#ifdef AQ_DEBUG_IMGUI
				entity.GetComponent<aq::ecs::EntityDebugTag>()->SetName("MDSession");
#endif
				sessionHandle_ = entity.GetHandle();
			}

			// 最初の状態はタイトル。画面は遷移元が Replace してから ChangeState する流儀なので、ここでも同じ順にする。
			screens.Replace(SCREEN_TITLE);
			current_ = std::make_unique<TitleState>();
			EnterState();
		}


		void DungeonFlow::Finalize()
		{
			pending_.reset();
			if (current_) {
				current_->OnExit(*this);
				current_.reset();
			}

			// ワールドとセッションを壊す。セッションは GPU のリソースを持たないので、ワールドの破棄の確定のあとに積んで確定する。
			DestroyWorld();

			auto& context = aq::ecs::EntityContext::Get();
			if (context.IsValid(sessionHandle_)) {
				context.RequestDestroyEntity(sessionHandle_);
				context.FlushPendingCommands();
			}
			sessionHandle_ = aq::ecs::EntityHandle();
		}


		void DungeonFlow::Update(const float dt)
		{
			// 操作ガイドの絵(パッドかキーボードか)のため、最後に操作した入力を覚える(11 §13)。
			GameInput::Get().UpdateLastDevice();

			// 保留中の遷移を境界で適用する(状態の OnUpdate 内から ChangeState しても安全)。
			if (pending_) {
				if (current_) { current_->OnExit(*this); }
				current_ = std::move(pending_);
				EnterState();
			}

			if (current_) { current_->OnUpdate(*this, dt); }
		}


		void DungeonFlow::ChangeState(std::unique_ptr<IDungeonState> next)
		{
			pending_ = std::move(next);
		}


		void DungeonFlow::BuildStage(const DungeonData& data, const char* logPrefix, const bool hasStairs)
		{
			const float tileSize = data.tileSize;

			// 床と壁と天井(02 §3.3)。全マスを床か壁のインスタンス点にし、見た目の種類(09 §11.1)ごとに 1 体にまとめる。
			// 扉のマスは床にし、その上に扉の箱を別に置く(開いたら沈めるので、下に床が要る)。
			{
				// 床・壁・天井は別のメッシュにする(材質と影の設定はメッシュ単位。09 §3)。名前レジストリが持つので、2 回目以降は既存を返す。
				// 絵のアセット(OBJ・PNG)は ArtLoader で読み終えてから呼ぶ(09 §11.2)
				for (int32_t v = 0; v < TILE_VARIANT_COUNT; ++v) {
					const std::string floorBase = "md_floor_" + std::to_string(v);
					RegisterArtMesh(FLOOR_MESH_NAMES[v], FLOOR_OBJ_PATH, floorBase.c_str());
				}
				for (int32_t k = 0; k < WALL_KIND_COUNT; ++k) {
					// 絵の基底名はメッシュ名と同じ(md_wall_N / md_wall_broken_N)
					auto* wallMesh = RegisterArtMesh(WALL_MESH_NAMES[k], BOX_OBJ_PATH, WALL_MESH_NAMES[k]);
					if (wallMesh != nullptr) {
						wallMesh->SetMaterialFlag(aq::graphics::PBRFlag_OccluderFade, true);   // 主人公とカメラの間なら透かす
						wallMesh->SetPBRMaterial(BOX_METALLIC, BOX_ROUGHNESS, WALL_SPECULAR);   // 粗さはマップが持つ。鏡面の強さだけ抑える
					}
				}
				auto* ceilingMesh = RegisterArtMesh(CEILING_MESH_NAME, BOX_OBJ_PATH, "md_ceiling");
				if (ceilingMesh != nullptr) {
					ceilingMesh->SetCastShadow(false);   // 落とすと上からの光が全部遮られ、主人公の影も消える(09 §3)
				}

				std::vector<aq::ecs::InstancePoint> floorPoints[TILE_VARIANT_COUNT];
				std::vector<aq::ecs::InstancePoint> wallPoints [WALL_KIND_COUNT];
				std::vector<aq::ecs::InstancePoint> ceilingPoints;
				uint32_t                            floorCount = 0;

				// 階段の奥の壁のマス(09 §17)。階段を置かないとき(タイトル)は無し
				const int32_t stairsFront = hasStairs ? FindStairsFront(data) : 0;
				const int32_t stairsBackX = hasStairs ? data.stairsX - DIRECTION_DX[stairsFront] : -1;
				const int32_t stairsBackY = hasStairs ? data.stairsY - DIRECTION_DY[stairsFront] : -1;
				for (int32_t y = 0; y < data.height; ++y) {
					for (int32_t x = 0; x < data.width; ++x) {
						const int32_t variant = TileVariant(x, y);
						const float   bright  = TILE_VARIANT_BRIGHTNESS[variant];
						aq::ecs::InstancePoint point;
						point.color = aq::math::Vector4(bright, bright, bright, 1.0f);
						if (IsWallTile(data.TileAt(x, y))) {
							if (x == stairsBackX && y == stairsBackY) { continue; }   // 階段の入口のある壁は、階段のモデルが持つ
							point.position.Set(data.TileCenterX(x), data.wallHeight * 0.5f, data.TileCenterZ(y));
							point.scale.Set(tileSize, data.wallHeight, tileSize);
							wallPoints[WallKind(x, y)].push_back(point);
						} else {
							// 階段のマスは床を張らない(穴と段のモデルが入る。09 §17)
							if (!hasStairs || data.TileAt(x, y) != 'G') {
								point.position.Set(data.TileCenterX(x), -FLOOR_THICKNESS * 0.5f, data.TileCenterZ(y));
								point.scale.Set(tileSize, FLOOR_THICKNESS, tileSize);
								floorPoints[variant].push_back(point);
								++floorCount;
							}

							// 天井: 床のマス(扉のマスを含む)の真上に板を置く。下面が wallHeight
							aq::ecs::InstancePoint ceiling;
							ceiling.position.Set(data.TileCenterX(x), data.wallHeight + CEILING_THICKNESS * 0.5f, data.TileCenterZ(y));
							ceiling.scale.Set(tileSize, CEILING_THICKNESS, tileSize);
							ceiling.color = CEILING_COLOR;
							ceilingPoints.push_back(ceiling);
						}
					}
				}
				aq::StartupMarkf("[md] %s: floor=%u ceiling=%u", logPrefix, floorCount, static_cast<uint32_t>(ceilingPoints.size()));
				{
					uint32_t wallCount = 0;
					for (int32_t k = 0; k < WALL_KIND_COUNT; ++k) { wallCount += static_cast<uint32_t>(wallPoints[k].size()); }
					const uint32_t brokenCount = static_cast<uint32_t>(wallPoints[TILE_VARIANT_COUNT].size() + wallPoints[TILE_VARIANT_COUNT + 1].size());
					aq::StartupMarkf("[md] %s: walls=%u broken=%u", logPrefix, wallCount, brokenCount);   // 自動確認用(09 §11.9)
				}

				// 点が 1 つも無い種類のエンティティは作らない
				for (int32_t v = 0; v < TILE_VARIANT_COUNT; ++v) {
					if (!floorPoints[v].empty()) {
						worldEntities_.push_back(CreateInstancedBoxes("MDFloor", FLOOR_MESH_NAMES[v], std::move(floorPoints[v])));
					}
				}
				for (int32_t k = 0; k < WALL_KIND_COUNT; ++k) {
					if (!wallPoints[k].empty()) {
						worldEntities_.push_back(CreateInstancedBoxes("MDWalls", WALL_MESH_NAMES[k], std::move(wallPoints[k])));
					}
				}
				if (!ceilingPoints.empty()) {
					worldEntities_.push_back(CreateInstancedBoxes("MDCeiling", CEILING_MESH_NAME, std::move(ceilingPoints)));
				}
			}

			// 壁の松明(09 §11.9.3)。本体と炎をどちらも一覧に入れ、ほかのワールドの物と同じ経路で壊す。
			{
				const uint32_t torchCount = PlaceTorches(data, worldEntities_);
				aq::StartupMarkf("[md] %s: torches=%u", logPrefix, torchCount);   // 自動確認用(09 §11.9.5)
			}

			// 部屋の隅のがれき(09 §11.9.3)。種類ごとに 1 体のインスタンス描画で、床・壁と同じくベイクする。当たりは持たない。
			{
				for (int32_t k = 0; k < RUBBLE_KIND_COUNT; ++k) {
					RegisterArtMesh(RUBBLE_MESH_NAMES[k], RUBBLE_OBJ_PATHS[k], RUBBLE_ART_BASE_NAME);
				}
				std::vector<aq::ecs::InstancePoint> rubblePoints[RUBBLE_KIND_COUNT];
				const uint32_t rubbleCount = PlaceRubble(data, rubblePoints);
				aq::StartupMarkf("[md] %s: rubble=%u", logPrefix, rubbleCount);   // 自動確認用(09 §11.9.5)
				for (int32_t k = 0; k < RUBBLE_KIND_COUNT; ++k) {
					if (!rubblePoints[k].empty()) {
						// モデルは ±0.5 の中に収まる(md_rubble_N.obj)ので、床・壁と同じ境界の箱でよい
						worldEntities_.push_back(CreateInstancedBoxes("MDRubble", RUBBLE_MESH_NAMES[k], std::move(rubblePoints[k])));
					}
				}
			}
		}


		void DungeonFlow::SetupWitchModel(aq::ecs::Entity& entity)
		{
			auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
			transform->scale.Set(1.0f, 1.0f, 1.0f);   // FBX は書き出しで大きさを合わせてある

			// 影は主人公だけが落とす(02 §8.2)。SetShaderType は SetModelPath より前に呼ぶ。
			auto* skeletalMesh = entity.GetComponent<aq::ecs::SkeletalMeshComponent>();
			skeletalMesh->SetShaderType(aq::graphics::SkeletalMesh::ShaderType::SkeletalPBRLit);
			skeletalMesh->SetModelLocalMatrix(aq::math::Matrix4x4::Identity);   // ufbx が左手系 Y 上に直す。既定の Z 上の補正はかけない
			skeletalMesh->SetMetallicRoughnessPath(PLAYER_MR_PATH);
			skeletalMesh->SetNormalMapPath(PLAYER_NORMAL_PATH);
			skeletalMesh->SetModelPath(PLAYER_MODEL_PATH, PLAYER_TEXTURE_PATH);
			skeletalMesh->GetSkeletalMesh()->SetCastShadow(true);
			skeletalMesh->GetSkeletalMesh()->SetReceiveShadow(true);
			skeletalMesh->GetSkeletalMesh()->SetReceivesDecal(false);
			skeletalMesh->GetSkeletalMesh()->SetMaterialFlag(aq::graphics::MatFlag_Toon, true);   // 陰を段に分ける(09 §10)

			// 切り替えは PlayerAnimationSystem。ここでは候補を登録して待機から始める。
			auto* animation = entity.GetComponent<aq::ecs::AnimationComponent>();
			animation->AddAnimation(ecs::PLAYER_ANIM_IDLE,   PLAYER_IDLE_PATH);
			animation->AddAnimation(ecs::PLAYER_ANIM_WALK,   PLAYER_WALK_PATH);
			animation->AddAnimation(ecs::PLAYER_ANIM_RUN,    PLAYER_RUN_PATH);
			animation->AddAnimation(ecs::PLAYER_ANIM_ATTACK, PLAYER_ATTACK_PATH);   // 通常攻撃・魔法は出した瞬間に 1 回流す(PlayerAnimationSystem)
			animation->AddAnimation(ecs::PLAYER_ANIM_CAST,   PLAYER_CAST_PATH);
			animation->AddAnimation(ecs::PLAYER_ANIM_DODGE,    PLAYER_DODGE_PATH);
			animation->AddAnimation(ecs::PLAYER_ANIM_BACKSTEP, PLAYER_BACKSTEP_PATH);
			animation->AddAnimation(ecs::PLAYER_ANIM_GRAND_CAST, PLAYER_GRAND_CAST_PATH);
			animation->AddAnimation(ecs::PLAYER_ANIM_CAST_MID,   PLAYER_CAST_MID_PATH);
			animation->AddAnimation(ecs::PLAYER_ANIM_CAST_GRAND, PLAYER_CAST_GRAND_PATH);
			animation->RequestLoadAll();   // 初めての回避で姿勢が止まらないよう、先に読む
			animation->Play(aqHash32(ecs::PLAYER_ANIM_IDLE), true, 0.0f);

			// 揺れもの(09 §13)。読めなければエラーを出し、揺れなしで続ける(設定の無い SpringBoneComponent は何もしない)
			{
				aq::ecs::SpringBoneSettings springSettings;
				std::string                 springError;
				const aq::util::JsonValue   springJson = aq::util::JsonParser::ParseFile(PLAYER_SPRING_PATH);
				if (aq::ecs::ParseSpringBoneSettings(springJson, springSettings, springError)) {
					entity.GetComponent<aq::ecs::SpringBoneComponent>()->SetSettings(springSettings);
					aq::StartupMarkf("[md] spring: chains=%u colliders=%u",
					                 static_cast<uint32_t>(springSettings.chains.size()), static_cast<uint32_t>(springSettings.colliders.size()));
				} else {
					aq::StartupMarkf("[md] spring: error %s (%s)", springError.c_str(), PLAYER_SPRING_PATH);
				}
			}
		}


		void DungeonFlow::CreateWorld(const std::shared_ptr<const DungeonData>&    dungeon,
		                              const std::shared_ptr<const EnemyTable>&     enemyTable,
		                              const std::shared_ptr<const GrowthTable>&    growth,
		                              const std::shared_ptr<const MagicTable>&     magicTable,
		                              const std::shared_ptr<const AttributeTable>& attributeTable,
		                              const std::vector<aq::res::RefParticleSystemResource>& fxResources,
		                              const std::vector<std::shared_ptr<aq::res::ResourceBase>>& artResources)
		{
			auto& context = aq::ecs::EntityContext::Get();

			// 自動確認用(前のワールドの松明と宝箱のふたが残っていないこと。何も作る前に数える)。書式は固定(09 §11.9.5・§11.5)
			{
				int32_t staleTorchCount = 0;
				aq::ecs::Foreach<ecs::TorchComponent>([&staleTorchCount](const aq::ecs::Entity&, ecs::TorchComponent*)
					{
						++staleTorchCount;
					});
				aq::StartupMarkf("[md] world: stale torches=%d", staleTorchCount);

				int32_t staleLidCount = 0;
				aq::ecs::Foreach<ecs::ChestLidComponent>([&staleLidCount](const aq::ecs::Entity&, ecs::ChestLidComponent*)
					{
						++staleLidCount;
					});
				aq::StartupMarkf("[md] world: stale lids=%d", staleLidCount);   // 09 §11.5 V3b
			}

			if (!dungeon || !enemyTable || !growth || !magicTable || !attributeTable) { return; }

			auto* session = context.GetComponent<ecs::DungeonSessionComponent>(sessionHandle_);
			auto* result  = context.GetComponent<ecs::DungeonResultComponent>(sessionHandle_);
			if (session == nullptr || result == nullptr) { return; }

			const DungeonData& data     = *dungeon;
			const float        tileSize = data.tileSize;

			// 床と壁と天井 → 壁の松明 → 部屋の隅のがれき(02 §3.3。09 §11.9.3)
			BuildStage(data, "world", true);

			// 宝箱と階段の印と扉。宝箱の中身は chests 配列の魔法 ID を魔法表の添字にして持たせる(開けるのは InteractSystem)。
			// 扉はマスごとに 1 体(同じ扉 ID が複数マスにまたがる)。開く条件の部屋は rooms の添字にして持たせる(開けるのは DoorSystem)。
			for (int32_t y = 0; y < data.height; ++y) {
				for (int32_t x = 0; x < data.width; ++x) {
					const char tile = data.TileAt(x, y);
					if (IsDoorTile(tile)) {
						int32_t roomIndex = -1;
						for (const auto& doorData : data.doors) {
							if (doorData.id == tile) {
								roomIndex = FindRoomIndex(data, doorData.openWhenCleared);
								break;
							}
						}

						const aq::math::Vector3 position(data.TileCenterX(x), data.wallHeight * 0.5f, data.TileCenterZ(y));
						const aq::math::Vector3 size(tileSize, data.wallHeight, tileSize);
						auto  entity = CreateMarkerModel<ecs::DoorComponent>("MDDoor", "door", position, size,
						                                                     BOX_OBJ_PATH, DOOR_TEXTURE_PATH, DOOR_NORMAL_PATH);
						entity.GetComponent<aq::ecs::StaticMeshComponent>()->GetStaticMesh()->SetMaterialFlag(
							aq::graphics::MatFlag_OccluderFade, true);   // 壁と同じく透かす(09 §3)
						aq::StartupMark("[md] door: occluderFade=1");
						auto* door   = entity.GetComponent<ecs::DoorComponent>();
						door->doorId    = tile;
						door->roomIndex = roomIndex;
						door->tileX     = x;
						door->tileY     = y;
						door->opened    = false;
						worldEntities_.push_back(entity.GetHandle());
					} else if (tile >= 'a' && tile <= 'z') {
						int32_t magicIndex = -1;
						for (const auto& chestData : data.chests) {
							if (chestData.id == tile) {
								magicIndex = magicTable->IndexOf(chestData.magic);
								break;
							}
						}

						const aq::math::Vector3 position(data.TileCenterX(x), CHEST_SIZE.y * 0.5f, data.TileCenterZ(y));
						auto  entity = CreateMarkerModel<ecs::ChestComponent>("MDChest", "chest", position, CHEST_MODEL_SCALE,
						                                                      CHEST_BODY_OBJ_PATH, CHEST_TEXTURE_PATH, CHEST_NORMAL_PATH, CHEST_MR_PATH);

						// ふたは別のエンティティ(原点は蝶番 = 本体の後ろの上の辺)。開くと ChestLidSystem が X 軸まわりに回す(09 §11.2)。
						// 本体と同じく一覧に入れ、同じ経路で壊す。
						const aq::math::Vector3 hingePosition(position.x, position.y + CHEST_SIZE.y * 0.5f, position.z - CHEST_SIZE.z * 0.5f);
						auto  lid = CreateMarkerModel<ecs::ChestLidComponent>("MDChestLid", "chest", hingePosition, CHEST_MODEL_SCALE,
						                                                      CHEST_LID_OBJ_PATH, CHEST_TEXTURE_PATH, CHEST_NORMAL_PATH, CHEST_MR_PATH);
						lid.GetComponent<ecs::ChestLidComponent>()->chestId = tile;
						worldEntities_.push_back(lid.GetHandle());

						auto* chest  = entity.GetComponent<ecs::ChestComponent>();
						chest->chestId    = tile;
						chest->magicIndex = magicIndex;
						chest->opened     = false;
						chest->lidHandle  = lid.GetHandle();

						// 強い魔法の宝箱には光を立てる(14 §4)。
						const int32_t level = (magicIndex >= 0) ? magicTable->magics[static_cast<uint32_t>(magicIndex)].level : 1;
						if (level >= 2) {
							auto glow = context.CreateEntity<aq::ecs::ParticleEmitterComponent>();
							glow.GetComponent<aq::ecs::TransformComponent>()->position = aq::math::Vector3(position.x, 0.0f, position.z);
							glow.GetComponent<aq::ecs::ParticleEmitterComponent>()->SetAsset((level == 2) ? ecs::CHEST_GLOW_LEVEL2_PATH : ecs::CHEST_GLOW_LEVEL3_PATH);
							chest->glowHandle = glow.GetHandle();
							worldEntities_.push_back(glow.GetHandle());
						}
						worldEntities_.push_back(entity.GetHandle());
					} else if (tile == 'G') {
						const aq::math::Vector3 position(data.TileCenterX(x), 0.0f, data.TileCenterZ(y));
						const int32_t           d = FindStairsFront(data);
						aq::math::Vector3       front(data.TileCenterX(x + DIRECTION_DX[d]) - position.x, 0.0f, data.TileCenterZ(y + DIRECTION_DY[d]) - position.z);
						front.Normalize();
						auto entity = CreateMarkerModel<ecs::StairsComponent>("MDStairs", "stairs", position, STAIRS_MODEL_SCALE,
						                                                      STAIRS_OBJ_PATH, STAIRS_TEXTURE_PATH, STAIRS_NORMAL_PATH);
						auto* stairsMesh = entity.GetComponent<aq::ecs::StaticMeshComponent>()->GetStaticMesh();
						stairsMesh->SetMaterialFlag(aq::graphics::MatFlag_Toon, false);          // 隣の壁と同じ描き方にそろえる(壁の面を含むため)
						stairsMesh->SetMaterialFlag(aq::graphics::MatFlag_OccluderFade, true);   // 壁と同じく透かす(09 §3)
						entity.GetComponent<aq::ecs::TransformComponent>()->rotation.SetRotation(aq::math::Vector3::Up, std::atan2(front.x, front.z));
						worldEntities_.push_back(entity.GetHandle());

						// 入口の左右の松明。その側の壁が続いていて、前が床のときだけ付ける(部屋の隅では付けない)
						for (int32_t side = 0; side < DIRECTION_COUNT; ++side) {
							if (DIRECTION_DX[side] * DIRECTION_DX[d] + DIRECTION_DY[side] * DIRECTION_DY[d] != 0) { continue; }
							const int32_t sx = x + DIRECTION_DX[side];
							const int32_t sy = y + DIRECTION_DY[side];
							if (IsWallTile(data.TileAt(sx, sy)) || !IsWallTile(data.TileAt(sx - DIRECTION_DX[d], sy - DIRECTION_DY[d]))) { continue; }

							aq::math::Vector3 across(data.TileCenterX(sx) - position.x, 0.0f, data.TileCenterZ(sy) - position.z);
							across.Normalize();
							const float             back = tileSize * 0.5f - TORCH_WALL_GAP;
							const aq::math::Vector3 mount(position.x + across.x * STAIRS_TORCH_X - front.x * back, STAIRS_TORCH_Y,
							                              position.z + across.z * STAIRS_TORCH_X - front.z * back);
							CreateTorch(mount, front, STAIRS_TORCH_SERIAL + side, worldEntities_);
						}
					}
				}
			}

			// 敵(02 §3.3。1 体ずつ BoxStaticMeshComponent)。種類は LoadingState で敵表にあることを確かめてある。
			// エンジンに球のメッシュが無いので、shape が Sphere でも箱で描く。色は属性の表示色(Attribute.json の colors)。
			// 敵表に model がある種類(03 §5.2)は、箱の代わりに SkeletalMeshComponent + AnimationComponent で描く(09 §14.3)。
			for (uint32_t i = 0; i < data.enemies.size(); ++i) {
				const DungeonData::Enemy& placement = data.enemies[i];

				int32_t defIndex = -1;
				for (uint32_t d = 0; d < enemyTable->enemies.size(); ++d) {
					if (enemyTable->enemies[d].id == placement.type) {
						defIndex = static_cast<int32_t>(d);
						break;
					}
				}
				if (defIndex < 0) { continue; }
				const EnemyDef& def = enemyTable->enemies[static_cast<uint32_t>(defIndex)];

				const int32_t roomIndex = FindRoomIndex(data, placement.room);

				// 属性は LoadingState で解けることを確かめてある(解けなければ None のまま)。
				Attribute attribute = Attribute::None;
				ParseAttribute(def.attribute, attribute);

				const float x = data.TileCenterX(placement.x);
				const float z = data.TileCenterZ(placement.y);

				aq::ecs::Entity entity;
				if (def.model.HasModel()) {
					entity = context.CreateEntity<
						aq::ecs::SkeletalMeshComponent,
						aq::ecs::AnimationComponent,
						aq::ecs::SpringBoneComponent,
						ecs::EnemyComponent,
						ecs::MoverComponent,
						ecs::AttackIntentComponent>();

					// FBX は書き出しで大きさと底の原点を合わせてあるので、大きさは 1 倍・高さは 0(主人公と同じ)。
					auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
					transform->position.Set(x, 0.0f, z);
					transform->scale.Set(1.0f, 1.0f, 1.0f);

					// 描き方は主人公と同じ。SetShaderType は SetModelPath より前に呼ぶ。
					auto* skeletalMesh = entity.GetComponent<aq::ecs::SkeletalMeshComponent>();
					skeletalMesh->SetShaderType(aq::graphics::SkeletalMesh::ShaderType::SkeletalPBRLit);
					skeletalMesh->SetModelLocalMatrix(aq::math::Matrix4x4::Identity);   // ufbx が左手系 Y 上に直す。既定の Z 上の補正はかけない
					if (!def.model.metallicRoughness.empty()) { skeletalMesh->SetMetallicRoughnessPath(def.model.metallicRoughness.c_str()); }
					if (!def.model.normal.empty())            { skeletalMesh->SetNormalMapPath(def.model.normal.c_str()); }
					if (!def.model.emissive.empty()) {
						skeletalMesh->SetEmissiveMapPath(def.model.emissive.c_str());
						skeletalMesh->GetSkeletalMesh()->SetEmissiveScale(def.model.emissiveScale);
					}
					skeletalMesh->SetModelPath(def.model.file.c_str(), def.model.albedo.c_str());
					skeletalMesh->GetSkeletalMesh()->SetCastShadow(true);
					skeletalMesh->GetSkeletalMesh()->SetReceiveShadow(true);
					skeletalMesh->GetSkeletalMesh()->SetReceivesDecal(false);
					skeletalMesh->GetSkeletalMesh()->SetMaterialFlag(aq::graphics::MatFlag_Toon, true);   // 陰を段に分ける(09 §10)
					if (def.model.pattern.enabled) {
						// 流れる模様(09 §14.8)。ずれは 0 から始め、EnemyAnimationSystem が flow で進める
						const auto& pattern = def.model.pattern;
						aq::graphics::SkeletalPatternParams params;
						params.color    = aq::math::Vector3(pattern.color[0], pattern.color[1], pattern.color[2]);
						params.strength = pattern.strength;
						params.cellSize = pattern.cellSize;
						params.radius   = pattern.radius;
						params.softness = pattern.softness;
						skeletalMesh->GetSkeletalMesh()->SetPatternParams(params);
						skeletalMesh->GetSkeletalMesh()->SetPatternOffset(aq::math::Vector3(0.0f, 0.0f, 0.0f));
					}

					// 候補を登録して待機から始める。最初の攻撃で判定とずれないよう、アニメは先に読む(09 §14.3)。
					// AddAnimation はパスを文字列で写し取るので、一時の文字列を渡してよい。
					auto* animation = entity.GetComponent<aq::ecs::AnimationComponent>();
					animation->AddAnimation(ecs::ENEMY_ANIM_IDLE, (def.model.file + "#" + def.model.animIdle).c_str());
					animation->AddAnimation(ecs::ENEMY_ANIM_MOVE, (def.model.file + "#" + def.model.animMove).c_str());
					for (uint32_t attackNo = 0; attackNo < static_cast<uint32_t>(def.attacks.size()); ++attackNo) {
						if (def.attacks[attackNo].anim.empty()) { continue; }
						animation->AddAnimation(ecs::ENEMY_ANIM_ATTACKS[attackNo], (def.model.file + "#" + def.attacks[attackNo].anim).c_str());
					}
					animation->RequestLoadAll();

					// 揺れもの(09 §14.10)。読めなければエラーを出し、揺れなしで続ける(設定の無い SpringBoneComponent は何もしない。主人公と同じ)
					if (!def.model.spring.empty()) {
						aq::ecs::SpringBoneSettings springSettings;
						std::string                 springError;
						const aq::util::JsonValue   springJson = aq::util::JsonParser::ParseFile(def.model.spring.c_str());
						if (aq::ecs::ParseSpringBoneSettings(springJson, springSettings, springError)) {
							entity.GetComponent<aq::ecs::SpringBoneComponent>()->SetSettings(springSettings);
							aq::StartupMarkf("[md] spring: %s#%u chains=%u", def.id.c_str(), i, static_cast<uint32_t>(springSettings.chains.size()));
						} else {
							aq::StartupMarkf("[md] spring: error %s (%s)", springError.c_str(), def.model.spring.c_str());
						}
					}
					animation->Play(aqHash32(ecs::ENEMY_ANIM_IDLE), true, 0.0f);
				} else {
					entity = context.CreateEntity<
						aq::ecs::BoxStaticMeshComponent,
						ecs::EnemyComponent,
						ecs::MoverComponent,
						ecs::AttackIntentComponent>();

					auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
					transform->position.Set(x, def.scale * 0.5f, z);
					transform->scale.Set(def.scale, def.scale, def.scale);
				}

				// 最初の色(colorState の初期値 Base。属性の表示色)。以後は色の種類が変わるときだけ EnemyAISystem が書く。
				ecs::ApplyEnemyColor(entity, ecs::EnemyColorState::Base, attribute, attributeTable.get(), def.model.tint);

				auto* enemy = entity.GetComponent<ecs::EnemyComponent>();
				enemy->defIndex   = defIndex;
				enemy->enemyIndex = static_cast<int32_t>(i);
				enemy->roomIndex  = roomIndex;
				enemy->attribute  = attribute;
				enemy->hp         = std::max(1, static_cast<int32_t>(std::lround(def.hp)));
				enemy->state      = ecs::EnemyState::Idle;
				if (def.model.HasModel()) { enemy->currentAnimHash = aqHash32(ecs::ENEMY_ANIM_IDLE); }   // 上で待機を流し始めた
				enemy->homeX      = x;
				enemy->homeZ      = z;

				// 最初の攻撃を選ぶ。種を時刻から作り、遊ぶたびに順番を変える
				const uint64_t ticks = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
				ecs::InitializeEnemyAttack(*enemy, def, static_cast<uint32_t>(ticks ^ (ticks >> 32)) ^ ((i + 1u) * 2654435761u));

				entity.GetComponent<ecs::MoverComponent>()->radius = def.radius;
				entity.GetComponent<ecs::AttackIntentComponent>()->owner = ecs::AttackOwner::Enemy;
#ifdef AQ_DEBUG_IMGUI
				entity.GetComponent<aq::ecs::EntityDebugTag>()->SetName("MDEnemy");
#endif
				worldEntities_.push_back(entity.GetHandle());
			}

			// 主人公(スタートのマスの中心。02 §3.3)。
			const aq::math::Vector3 startPosition(data.TileCenterX(data.startX), 0.0f, data.TileCenterZ(data.startY));
			aq::ecs::EntityHandle playerHandle;
			{
				auto entity = context.CreateEntity<
					aq::ecs::SkeletalMeshComponent,
					aq::ecs::AnimationComponent,
					aq::ecs::SpringBoneComponent,
					ecs::PlayerComponent,
					ecs::PlayerInputComponent,
					ecs::MoverComponent,
					ecs::PlayerStatsComponent,
					ecs::NotificationComponent,
					ecs::AttackIntentComponent,
					ecs::MagicInventoryComponent,
					ecs::DodgeComponent,
					ecs::MagicCastComponent,
					ecs::InteractComponent>();

				auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
				transform->position = startPosition;
				SetupWitchModel(entity);
				entity.GetComponent<ecs::PlayerComponent>()->currentAnimHash = aqHash32(ecs::PLAYER_ANIM_IDLE);

				entity.GetComponent<ecs::MoverComponent>()->radius = growth->radius;

				// ステータスはレベル 1 の値(rules::StatsAtLevel。表に Lv1 の行があればそれも効く。03 §3)。
				auto* stats = entity.GetComponent<ecs::PlayerStatsComponent>();
				stats->level = 1;
				stats->exp   = 0;
				stats->SetStats(rules::StatsAtLevel(1, *growth));
				stats->hp              = stats->maxHp;
				stats->mp              = stats->maxMp;
				stats->mpRegenCarry    = 0.0f;
				stats->invincibleTimer = 0.0f;
				stats->meleeCooldown   = 0.0f;

				// 魔法は持たずに始める(所持もスロットも空。選択中はスロット 1)。
				// 評価用の startMagics があれば、宝箱と同じ割り当て(rules::AcquireMagic)で最初から持たせる。
				auto& startInventory = entity.GetComponent<ecs::MagicInventoryComponent>()->inventory;
				startInventory = rules::MagicInventory();
				for (const std::string& magicId : data.startMagics) {
					const int32_t magicIndex = magicTable->IndexOf(magicId);
					if (magicIndex >= 0) { rules::AcquireMagic(startInventory, magicIndex); }
				}
				entity.GetComponent<ecs::InteractComponent>()->stairsTriggered = false;

				entity.GetComponent<ecs::AttackIntentComponent>()->owner = ecs::AttackOwner::Player;
#ifdef AQ_DEBUG_IMGUI
				entity.GetComponent<aq::ecs::EntityDebugTag>()->SetName("MDPlayer");
#endif
				playerHandle = entity.GetHandle();
				worldEntities_.push_back(playerHandle);
			}

			// カメラ(スタート位置から追い始める)。最初のフレームから正しい位置で描くよう、ここでも 1 回書いておく。
			{
				auto entity = context.CreateEntity<ecs::DungeonCameraComponent>();
				auto* camera = entity.GetComponent<ecs::DungeonCameraComponent>();
				camera->focus       = startPosition;
				camera->pitchMaxDeg = ecs::DungeonCameraSystem::CalcPitchMaxDeg(data.wallHeight);   // 天井より下に収める(09 §3)
				camera->pitchDeg    = std::fmin(camera->pitchDeg, camera->pitchMaxDeg);
#ifdef AQ_DEBUG_IMGUI
				entity.GetComponent<aq::ecs::EntityDebugTag>()->SetName("MDCamera");
#endif
				worldEntities_.push_back(entity.GetHandle());

				ecs::DungeonCameraSystem::SetupMainCamera();
				{
					const auto* cameraComponent = entity.GetComponent<ecs::DungeonCameraComponent>();
					ecs::DungeonCameraSystem::ApplyToMainCamera(startPosition, cameraComponent->yaw, cameraComponent->pitchDeg, nullptr, dungeon->wallHeight);
				}
			}

			// ライト。点光源は空にし、松明の灯りの枠も空ける(どの松明を点けるかは TorchLightSystem が毎フレーム決める。09 §11.9.2)。
			// ここはメインスレッドの System の外(EntityContext::Update の後)なので、System を直接触ってよい
			SetupLights();
			if (auto* torchLightSystem = context.GetSystem<ecs::TorchLightSystem>()) {
				torchLightSystem->ResetSlots();
			}

			// セッションを書き、結果を初期値に戻す(02 §8.2)。
			// CreateEntity でチャンクが動いていることがあるので、ポインタは取り直す。
			session = context.GetComponent<ecs::DungeonSessionComponent>(sessionHandle_);
			result  = context.GetComponent<ecs::DungeonResultComponent>(sessionHandle_);
			// 停止マスクを残さない(前のワールドで一時停止したまま壊した場合も、新しいワールドは動いた状態で始める。06 §3)。
			context.SetPausedMask(0);
			if (session != nullptr) {
				session->dungeon        = dungeon;
				session->enemyTable     = enemyTable;
				session->growth         = growth;
				session->magicTable     = magicTable;
				session->attributeTable = attributeTable;
				session->fxResources    = fxResources;
				artResources_           = artResources;   // 絵のアセットはワールドの間だけ持つ(DestroyWorld で放す。09 §11.2)
				session->playerHandle   = playerHandle;
				BuildBlockedTiles(data, session->blockedTiles);

				// 魔法の属性を表の添字で引けるようにする(LoadingState で解けることを確かめてある。解けなければ None)。
				session->magicAttributes.assign(magicTable->magics.size(), Attribute::None);
				for (uint32_t i = 0; i < magicTable->magics.size(); ++i) {
					ParseAttribute(magicTable->magics[i].attribute, session->magicAttributes[i]);
				}

				// 扉の表: 静的な壁 + 全部の扉を閉じた状態から始める(開けるのは DoorSystem。02 §4)。
				if (auto* doorGrid = context.GetComponent<ecs::DoorGridComponent>(sessionHandle_)) {
					doorGrid->blockedTiles = session->blockedTiles;
					for (int32_t y = 0; y < data.height; ++y) {
						for (int32_t x = 0; x < data.width; ++x) {
							if (IsDoorTile(data.TileAt(x, y))) {
								doorGrid->SetBlocked(data, x, y, true);
							}
						}
					}
				}
			}
			if (result != nullptr) {
				result->result    = ecs::DungeonResult::None;
				result->killCount = 0;
			}

			// 自動確認用(「もう一度」でエンティティが増えていかないこと)。書式は固定(05)。
			aq::StartupMarkf("[md] world: created entities=%d", static_cast<int32_t>(worldEntities_.size()));
		}


		bool DungeonFlow::IsPlayerModelReady() const
		{
			auto&       context = aq::ecs::EntityContext::Get();
			const auto* session = context.GetSingletonComponent<const ecs::DungeonSessionComponent>();
			if (session == nullptr || !context.IsValid(session->playerHandle)) { return false; }

			const auto* mesh = context.GetComponent<aq::ecs::SkeletalMeshComponent>(session->playerHandle);
			return mesh != nullptr && mesh->IsCompleted();
		}


		bool DungeonFlow::CreateTitleWorld(const std::shared_ptr<const DungeonData>& dungeon,
		                                   const std::vector<std::shared_ptr<aq::res::ResourceBase>>& artResources)
		{
			if (!dungeon) { return false; }

			auto& context = aq::ecs::EntityContext::Get();

			auto* session = context.GetComponent<ecs::DungeonSessionComponent>(sessionHandle_);
			auto* result  = context.GetComponent<ecs::DungeonResultComponent>(sessionHandle_);
			if (session == nullptr || result == nullptr) { return false; }

			const DungeonData& data = *dungeon;

			// 床と壁と天井 → 壁の松明 → 部屋の隅のがれき(ログの接頭辞はタイトル用)
			BuildStage(data, "title", false);   // タイトルの G は向きの目印だけで、階段は置かない

			// 魔女(S のマスの中心に立ち、G の方を向く。TransformComponent は CreateEntity が既定で付ける)。
			// 向きの取り決めは松明と同じ(Y 軸回りに +θ 回すと (0, 0, 1) は (sinθ, 0, cosθ) へ向く)
			aq::ecs::EntityHandle witchHandle;
			{
				const float dirX = data.TileCenterX(data.stairsX) - data.TileCenterX(data.startX);
				const float dirZ = data.TileCenterZ(data.stairsY) - data.TileCenterZ(data.startY);
				const float yaw  = std::atan2(dirX, dirZ);

				auto entity = context.CreateEntity<
					aq::ecs::SkeletalMeshComponent,
					aq::ecs::AnimationComponent,
					aq::ecs::SpringBoneComponent>();

				auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
				transform->position = aq::math::Vector3(data.TileCenterX(data.startX), 0.0f, data.TileCenterZ(data.startY));
				transform->rotation.SetRotation(aq::math::Vector3::Up, yaw);
				SetupWitchModel(entity);
#ifdef AQ_DEBUG_IMGUI
				entity.GetComponent<aq::ecs::EntityDebugTag>()->SetName("MDTitleWitch");
#endif
				witchHandle = entity.GetHandle();
				worldEntities_.push_back(witchHandle);
			}

			// カメラ。DungeonCameraComponent は作らない(位置は TitleState が同じフレームのうちに書く)
			ecs::DungeonCameraSystem::SetupMainCamera();

			// ライト(CreateWorld と同じ。メインスレッドの System の外なので System を直接触ってよい)
			SetupLights();
			if (auto* torchLightSystem = context.GetSystem<ecs::TorchLightSystem>()) {
				torchLightSystem->ResetSlots();
			}

			// セッションと結果(IsGameplayActive() を true にするため)。CreateEntity でチャンクが動いていることがあるので、ポインタは取り直す。
			session = context.GetComponent<ecs::DungeonSessionComponent>(sessionHandle_);
			result  = context.GetComponent<ecs::DungeonResultComponent>(sessionHandle_);
			context.SetPausedMask(0);
			if (session == nullptr || result == nullptr) { return false; }

			session->dungeon      = dungeon;
			session->playerHandle = witchHandle;
			BuildBlockedTiles(data, session->blockedTiles);
			if (auto* doorGrid = context.GetComponent<ecs::DoorGridComponent>(sessionHandle_)) {
				doorGrid->blockedTiles = session->blockedTiles;   // タイトルのマップに扉は無い
			}
			artResources_ = artResources;   // ワールドの間だけ持つ(DestroyWorld で放す)

			result->result    = ecs::DungeonResult::None;
			result->killCount = 0;

			aq::StartupMarkf("[md] title: world created entities=%d", static_cast<int32_t>(worldEntities_.size()));
			return true;
		}


		void DungeonFlow::DestroyWorld()
		{
			if (worldEntities_.empty()) { return; }

			// 1. 一覧のハンドルの破棄を積む。System が途中で作った頭上の文字(FloatingTextComponent)・弾(ProjectileComponent)・
			//    魔法の演出(EffectComponent)も、一覧に入っていないので同じく積む(02 §8.3)。
			// 遮る物の透過の注目点を解除する(タイトルなどで古い注目点が残らないように。09 §3)
			aq::graphics::LightManager::Get().ClearOccluderFocus();
			aq::StartupMark("[md] occluder: clear");

			auto& context = aq::ecs::EntityContext::Get();
			for (const auto& handle : worldEntities_) {
				if (context.IsValid(handle)) {
					context.RequestDestroyEntity(handle);
				}
			}
			worldEntities_.clear();

			aq::ecs::Foreach<ecs::FloatingTextComponent>([&context](const aq::ecs::Entity& entity, ecs::FloatingTextComponent*)
				{
					context.RequestDestroyEntity(entity.GetHandle());
				});
			aq::ecs::Foreach<ecs::ProjectileComponent>([&context](const aq::ecs::Entity& entity, ecs::ProjectileComponent*)
				{
					context.RequestDestroyEntity(entity.GetHandle());
				});
			aq::ecs::Foreach<ecs::EffectComponent>([&context](const aq::ecs::Entity& entity, ecs::EffectComponent*)
				{
					context.RequestDestroyEntity(entity.GetHandle());
				});
			aq::ecs::Foreach<ecs::MagicScatterComponent>([&context](const aq::ecs::Entity& entity, ecs::MagicScatterComponent*)
				{
					context.RequestDestroyEntity(entity.GetHandle());
				});

			// 2. セッションのデータとハンドルを空にする。
			if (auto* session = context.GetComponent<ecs::DungeonSessionComponent>(sessionHandle_)) {
				session->dungeon.reset();
				session->enemyTable.reset();
				session->growth.reset();
				session->magicTable.reset();
				session->attributeTable.reset();
				session->fxResources.clear();
				session->magicAttributes.clear();
				session->playerHandle = aq::ecs::EntityHandle();
				session->blockedTiles.clear();
			}
			if (auto* doorGrid = context.GetComponent<ecs::DoorGridComponent>(sessionHandle_)) {
				doorGrid->blockedTiles.clear();
			}
			aq::graphics::LightManager::Get().ClearPointLights();

			// 止めた状態を残さない(06 §3)。1 体の時限は対象の破棄で消える。
			context.SetPausedMask(0);

			// 3. レンダースレッドを止めて GPU を待ってから破棄を確定する(描画中のフレームが参照しているバッファを消さないため)。
			if (aq::AppHost::IsAvailable()) {
				aq::AppHost::Get().WaitForRenderIdle();
			}
			context.FlushPendingCommands();

			// 絵のアセットの持ち物を放す(破棄が確定してから。メッシュ側の参照が無くなってから消える)
			artResources_.clear();
		}


		void DungeonFlow::AddWorldEntity(const aq::ecs::EntityHandle handle)
		{
			worldEntities_.push_back(handle);
		}


		void DungeonFlow::SetSceneLightScale(const float scale)
		{
			auto& lights = aq::graphics::LightManager::Get();
			lights.SetAmbientIntensity(AMBIENT_INTENSITY * scale);

			aq::math::Vector3 direction = DIRECTIONAL_DIRECTION;
			direction.Normalize();
			lights.SetDirectionalLight(0, direction, DIRECTIONAL_COLOR, DIRECTIONAL_INTENSITY * scale);
		}


		void DungeonFlow::SetGameplayPaused(const bool paused)
		{
			// System とプレイヤー・敵・弾をまとめて止める(06 §2)。止めた System は次のフレームから呼ばれない
			auto& context = aq::ecs::EntityContext::Get();
			if (paused) {
				context.PauseGroups(group::PAUSE_GAMEPLAY);
			} else {
				context.ResumeGroups(group::PAUSE_GAMEPLAY);
			}
		}


		void DungeonFlow::EnterState()
		{
			if (!current_) { return; }

			// 自動確認(ログに状態名が順に出ること)に使う。書式は固定。
			aq::StartupMarkf("[md] state: %s", current_->GetName());
			current_->OnEnter(*this);
		}
	}
}
