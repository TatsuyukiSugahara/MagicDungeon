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
#include "ECS/PlayerAnimationSystem.h"
#include "ECS/MagicComponents.h"
#include "ECS/PlayerComponents.h"
#include "Flow/DungeonStates.h"
#include "Rules/Growth.h"
#include "Types.h"
#include "UI/MagicDungeonScreens.h"
#include "Component/AnimationComponentSystem.h"
#include "Component/InstancedPointListComponentSystem.h"
#include "Component/InstancedStaticMeshComponentSystem.h"
#include "Core/AppHost.h"
#include <algorithm>
#include <cmath>

namespace app
{
	namespace md
	{
		namespace
		{
			/** 主人公のモデルとアニメ(02 §3.3) */
			static const char* PLAYER_MODEL_PATH = "Assets/modelData/unityChan.tkm";
			static const char* PLAYER_IDLE_PATH  = "Assets/animData/idle.tka";
			static const char* PLAYER_WALK_PATH  = "Assets/animData/walk.tka";
			static const char* PLAYER_RUN_PATH   = "Assets/animData/run.tka";

			/**
			 * 主人公の大きさ。unityChan.tkm はメートル基準でなく、SkeletalMeshComponent の既定の補正(0.05 倍)だけでは
			 * 約 6m になる。AquaDash と同じく 0.25 倍して約 1.5m にする
			 */
			static constexpr float PLAYER_MODEL_SCALE = 0.25f;

			/** 床の厚み [m](上面を Y = 0 に置く) */
			static constexpr float FLOOR_THICKNESS = 0.2f;

			/** ベイクのセルの 1 辺 [m](視錐台カリングの単位) */
			static constexpr float BAKE_CELL_SIZE = 16.0f;

			/** 床・壁の共有メッシュ(InstancedPBRLit。G-Buffer に書き、ライトと影を受ける。09 §3)。材質と影の設定はメッシュ単位 */
			static constexpr const char* FLOOR_MESH_NAME = "md_floor";
			static constexpr const char* WALL_MESH_NAME  = "md_wall";

			/** 天井の共有メッシュ(InstancedPBRLit。影を落とさない・透かさない。09 §3) */
			static constexpr const char* CEILING_MESH_NAME = "md_ceiling";

			/** 天井の板の厚み [m](下面を wallHeight に置く) */
			static constexpr float CEILING_THICKNESS = 0.2f;

			/** 天井の色(基本色) */
			static const aq::math::Vector4 CEILING_COLOR = { 0.24f, 0.24f, 0.29f, 1.0f };

			/** 床・壁・印の箱の材質(PBR。誘電体・粗い面) */
			static constexpr float BOX_METALLIC  = 0.0f;
			static constexpr float BOX_ROUGHNESS = 0.85f;

			/** 床と壁の色(基本色。ライトと影は G-Buffer のライティングで付く) */
			static const aq::math::Vector4 FLOOR_COLOR_A = { 0.46f, 0.43f, 0.38f, 1.0f };
			static const aq::math::Vector4 FLOOR_COLOR_B = { 0.40f, 0.37f, 0.33f, 1.0f };   // 市松にして動きを見やすくする
			static const aq::math::Vector4 WALL_COLOR    = { 0.28f, 0.30f, 0.38f, 1.0f };

			/** 宝箱と階段の印(BoxStaticMeshComponent。PBR の単色。09 §3) */
			static const aq::math::Vector4 CHEST_COLOR  = { 0.70f, 0.42f, 0.16f, 1.0f };
			static const aq::math::Vector4 STAIRS_COLOR = { 0.95f, 0.85f, 0.25f, 1.0f };
			static const aq::math::Vector3 CHEST_SIZE   = { 1.0f, 0.7f, 0.7f };
			static constexpr float         STAIRS_SIZE_RATE = 0.8f;    // マスに対する大きさ
			static constexpr float         STAIRS_HEIGHT    = 0.2f;

			/** 扉の 1 マス(BoxStaticMeshComponent。壁より少し違う、木の扉のような茶色。高さは wallHeight、1 マス分) */
			static const aq::math::Vector4 DOOR_COLOR = { 0.45f, 0.29f, 0.15f, 1.0f };

			/** 環境光(弱め) */
			static const aq::math::Vector3 AMBIENT_COLOR     = { 0.30f, 0.30f, 0.36f };
			static constexpr float         AMBIENT_INTENSITY = 1.0f;

			/** ディレクショナルライト(弱め。主人公の影を落とすのと、部屋の外で主人公が暗くなりすぎないため) */
			static const aq::math::Vector3 DIRECTIONAL_DIRECTION = { 0.3f, -1.0f, 0.4f };
			static const aq::math::Vector3 DIRECTIONAL_COLOR     = { 1.0f, 0.95f, 0.9f };
			static constexpr float         DIRECTIONAL_INTENSITY = 0.5f;

			/** 部屋ごとの天井の点光源(02 §8.2) */
			static const aq::math::Vector3 ROOM_LIGHT_COLOR      = { 1.0f, 0.85f, 0.6f };
			static constexpr float         ROOM_LIGHT_INTENSITY  = 2.0f;
			static constexpr float         ROOM_LIGHT_RANGE_RATE = 0.75f;   // 部屋の対角線に対する届く距離
			static constexpr float         ROOM_LIGHT_DROP       = 0.2f;    // 天井からの下げ幅 [m]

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


			/**
			 * 共有の箱をインスタンス点に並べたエンティティを作り、動かないのでベイクする(02 §3.3)。
			 * 点はワールド座標で置く(エンティティは原点・無回転・等倍)。meshName は RegisterInstancedMesh で登録した名前。
			 */
			aq::ecs::EntityHandle CreateInstancedBoxes(const char* debugName, const char* meshName, std::vector<aq::ecs::InstancePoint>&& points)
			{
				auto entity = aq::ecs::EntityContext::Get().CreateEntity<
					aq::ecs::InstancedStaticMeshComponent,
					aq::ecs::InstancedPointListComponent>();
				entity.GetComponent<aq::ecs::InstancedStaticMeshComponent>()->SetMesh(meshName);

				auto* pointList = entity.GetComponent<aq::ecs::InstancedPointListComponent>();
				pointList->InstancePoints() = std::move(points);

				// 共有の箱は ±0.5 の単位キューブ(BoxStaticMeshComponent::RegisterInstancedMesh)。
				const aq::math::AABB boxBounds(aq::math::Vector3(0.0f, 0.0f, 0.0f), aq::math::Vector3(0.5f, 0.5f, 0.5f));
				pointList->BakeStatic(aq::math::Matrix4x4::Identity, boxBounds, BAKE_CELL_SIZE);
#ifdef AQ_DEBUG_IMGUI
				entity.GetComponent<aq::ecs::EntityDebugTag>()->SetName(debugName);
#else
				(void)debugName;
#endif
				return entity.GetHandle();
			}


			/** 1 つずつ置く印の箱(宝箱・階段・扉)を作る。Component T を一緒に付ける。PBR で描き(ライトと影を受ける。09 §3)、トゥーンにする(09 §10) */
			template <typename T>
			aq::ecs::Entity CreateMarkerBox(const char* debugName, const char* kind, const aq::math::Vector3& position,
			                                const aq::math::Vector3& size, const aq::math::Vector4& color)
			{
				aq::ecs::Entity entity = aq::ecs::EntityContext::Get().CreateEntity<aq::ecs::BoxStaticMeshComponent, T>();

				auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
				transform->position = position;
				transform->scale    = size;

				auto* box = entity.GetComponent<aq::ecs::BoxStaticMeshComponent>();
				box->SetColor(color);
				box->SetPBRMaterial(BOX_METALLIC, BOX_ROUGHNESS);   // 最初の Update より前に呼ぶ(初期化時に効く)
				box->SetToon(true);
				aq::StartupMarkf("[md] marker: pbr=%d toon=%d kind=%s", box->IsPBR() ? 1 : 0, 1, kind);
#ifdef AQ_DEBUG_IMGUI
				entity.GetComponent<aq::ecs::EntityDebugTag>()->SetName(debugName);
#else
				(void)debugName;
#endif
				return entity;
			}


			/**
			 * ライト(02 §8.2): 弱い環境光 + 弱いディレクショナル(影用)+ 部屋ごとの天井の点光源。
			 * 点光源はエンジンの上限(MaxPointLights)までで、超えた部屋には置かない。
			 * 床・壁(InstancedPBRLit)と印の箱(PBR)もライトと影を受ける(09 §3)。数値は V1b で合わせる。
			 */
			void SetupLights(const DungeonData& dungeon)
			{
				auto& lights = aq::graphics::LightManager::Get();
				lights.SetAmbientColor(AMBIENT_COLOR);
				lights.SetAmbientIntensity(AMBIENT_INTENSITY);
				lights.SetToonParams(TOON_THRESHOLD, TOON_SOFTNESS, TOON_SHADOW_TONE);   // トゥーンの物(主人公・宝箱・階段・扉)の陰(09 §10)

				aq::math::Vector3 direction = DIRECTIONAL_DIRECTION;
				direction.Normalize();
				lights.SetDirectionalLightCount(1);
				lights.SetDirectionalLight(0, direction, DIRECTIONAL_COLOR, DIRECTIONAL_INTENSITY);

				lights.ClearPointLights();
				for (const auto& room : dungeon.rooms) {
					if (lights.GetPointLightCount() >= aq::graphics::MaxPointLights) { break; }

					const float centerX = (dungeon.TileCenterX(room.x0) + dungeon.TileCenterX(room.x1)) * 0.5f;
					const float centerZ = (dungeon.TileCenterZ(room.y0) + dungeon.TileCenterZ(room.y1)) * 0.5f;
					const float sizeX   = static_cast<float>(room.x1 - room.x0 + 1) * dungeon.tileSize;
					const float sizeZ   = static_cast<float>(room.y1 - room.y0 + 1) * dungeon.tileSize;
					const float range   = std::sqrt(sizeX * sizeX + sizeZ * sizeZ) * ROOM_LIGHT_RANGE_RATE;

					lights.AddPointLight(aq::math::Vector3(centerX, dungeon.wallHeight - ROOM_LIGHT_DROP, centerZ),
					                     ROOM_LIGHT_COLOR, ROOM_LIGHT_INTENSITY, range);
				}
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
			screens.Register<GameOverScreen>(SCREEN_GAMEOVER, "Assets/MagicDungeon/UI/GameOver.screen.json");

			// セッションエンティティ(1 体だけ)。ワールドを作り直しても残し、中身だけ入れ替える(02 §3.1)。
			// 扉の状態を足した通れないマスの表(DoorGridComponent。02 §4)も、ここに載せる。
			{
				auto entity = aq::ecs::EntityContext::Get().CreateEntity<
					ecs::DungeonSessionComponent,
					ecs::DungeonResultComponent,
					ecs::DoorGridComponent>();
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


		void DungeonFlow::CreateWorld(const std::shared_ptr<const DungeonData>&    dungeon,
		                              const std::shared_ptr<const EnemyTable>&     enemyTable,
		                              const std::shared_ptr<const GrowthTable>&    growth,
		                              const std::shared_ptr<const MagicTable>&     magicTable,
		                              const std::shared_ptr<const AttributeTable>& attributeTable,
		                              const std::vector<aq::res::RefParticleSystemResource>& fxResources)
		{
			if (!dungeon || !enemyTable || !growth || !magicTable || !attributeTable) { return; }

			auto& context = aq::ecs::EntityContext::Get();
			auto* session = context.GetComponent<ecs::DungeonSessionComponent>(sessionHandle_);
			auto* result  = context.GetComponent<ecs::DungeonResultComponent>(sessionHandle_);
			if (session == nullptr || result == nullptr) { return; }

			const DungeonData& data     = *dungeon;
			const float        tileSize = data.tileSize;

			// 床と壁(02 §3.3)。全マスを床か壁のインスタンス点にして、それぞれ 1 体にまとめる。
			// 扉のマスは床にし、その上に扉の箱を別に置く(開いたら沈めるので、下に床が要る)。
			{
				// 床と壁は別のメッシュにする(材質と影の設定はメッシュ単位。09 §3)。名前レジストリが持つので、2 回目以降は既存を返す
				using ShaderType = aq::graphics::StaticMesh::ShaderType;
				auto* floorMesh = aq::ecs::BoxStaticMeshComponent::RegisterInstancedMesh(FLOOR_MESH_NAME, ShaderType::InstancedPBRLit);
				auto* wallMesh  = aq::ecs::BoxStaticMeshComponent::RegisterInstancedMesh(WALL_MESH_NAME,  ShaderType::InstancedPBRLit);
				auto* ceilingMesh = aq::ecs::BoxStaticMeshComponent::RegisterInstancedMesh(CEILING_MESH_NAME, ShaderType::InstancedPBRLit);
				if (floorMesh != nullptr) { floorMesh->SetPBRMaterial(BOX_METALLIC, BOX_ROUGHNESS); }
				if (wallMesh  != nullptr) {
					wallMesh->SetPBRMaterial(BOX_METALLIC, BOX_ROUGHNESS);
					wallMesh->SetMaterialFlag(aq::graphics::PBRFlag_OccluderFade, true);   // 主人公とカメラの間なら透かす
				}
				if (ceilingMesh != nullptr) {
					ceilingMesh->SetPBRMaterial(BOX_METALLIC, BOX_ROUGHNESS);
					ceilingMesh->SetCastShadow(false);   // 落とすと上からの光が全部遮られ、主人公の影も消える(09 §3)
				}

				std::vector<aq::ecs::InstancePoint> floorPoints;
				std::vector<aq::ecs::InstancePoint> wallPoints;
				std::vector<aq::ecs::InstancePoint> ceilingPoints;
				for (int32_t y = 0; y < data.height; ++y) {
					for (int32_t x = 0; x < data.width; ++x) {
						aq::ecs::InstancePoint point;
						if (IsWallTile(data.TileAt(x, y))) {
							point.position.Set(data.TileCenterX(x), data.wallHeight * 0.5f, data.TileCenterZ(y));
							point.scale.Set(tileSize, data.wallHeight, tileSize);
							point.color = WALL_COLOR;
							wallPoints.push_back(point);
						} else {
							point.position.Set(data.TileCenterX(x), -FLOOR_THICKNESS * 0.5f, data.TileCenterZ(y));
							point.scale.Set(tileSize, FLOOR_THICKNESS, tileSize);
							point.color = ((x + y) % 2 == 0) ? FLOOR_COLOR_A : FLOOR_COLOR_B;
							floorPoints.push_back(point);

							// 天井: 床のマス(扉のマスを含む)の真上に板を置く。下面が wallHeight
							aq::ecs::InstancePoint ceiling;
							ceiling.position.Set(data.TileCenterX(x), data.wallHeight + CEILING_THICKNESS * 0.5f, data.TileCenterZ(y));
							ceiling.scale.Set(tileSize, CEILING_THICKNESS, tileSize);
							ceiling.color = CEILING_COLOR;
							ceilingPoints.push_back(ceiling);
						}
					}
				}
				aq::StartupMarkf("[md] world: floor=%u ceiling=%u",
				                 static_cast<uint32_t>(floorPoints.size()), static_cast<uint32_t>(ceilingPoints.size()));
				worldEntities_.push_back(CreateInstancedBoxes("MDFloor",   FLOOR_MESH_NAME,   std::move(floorPoints)));
				worldEntities_.push_back(CreateInstancedBoxes("MDWalls",   WALL_MESH_NAME,    std::move(wallPoints)));
				worldEntities_.push_back(CreateInstancedBoxes("MDCeiling", CEILING_MESH_NAME, std::move(ceilingPoints)));
			}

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
						auto  entity = CreateMarkerBox<ecs::DoorComponent>("MDDoor", "door", position, size, DOOR_COLOR);
						entity.GetComponent<aq::ecs::BoxStaticMeshComponent>()->SetOccluderFade(true);   // 壁と同じく透かす(09 §3)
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
						auto  entity = CreateMarkerBox<ecs::ChestComponent>("MDChest", "chest", position, CHEST_SIZE, CHEST_COLOR);
						auto* chest  = entity.GetComponent<ecs::ChestComponent>();
						chest->chestId    = tile;
						chest->magicIndex = magicIndex;
						chest->opened     = false;
						worldEntities_.push_back(entity.GetHandle());
					} else if (tile == 'G') {
						const aq::math::Vector3 position(data.TileCenterX(x), STAIRS_HEIGHT * 0.5f, data.TileCenterZ(y));
						const aq::math::Vector3 size(tileSize * STAIRS_SIZE_RATE, STAIRS_HEIGHT, tileSize * STAIRS_SIZE_RATE);
						auto entity = CreateMarkerBox<ecs::StairsComponent>("MDStairs", "stairs", position, size, STAIRS_COLOR);
						worldEntities_.push_back(entity.GetHandle());
					}
				}
			}

			// 敵(02 §3.3。1 体ずつ BoxStaticMeshComponent)。種類は LoadingState で敵表にあることを確かめてある。
			// エンジンに球のメッシュが無いので、shape が Sphere でも箱で描く。色は属性の表示色(Attribute.json の colors)。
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

				const float             x = data.TileCenterX(placement.x);
				const float             z = data.TileCenterZ(placement.y);
				const aq::math::Vector3 position(x, def.scale * 0.5f, z);
				const aq::math::Vector3 size(def.scale, def.scale, def.scale);

				auto entity = context.CreateEntity<
					aq::ecs::BoxStaticMeshComponent,
					ecs::EnemyComponent,
					ecs::MoverComponent,
					ecs::AttackIntentComponent>();

				auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
				transform->position = position;
				transform->scale    = size;
				entity.GetComponent<aq::ecs::BoxStaticMeshComponent>()->SetColor(ecs::GetAttributeColor(attributeTable.get(), attribute));

				auto* enemy = entity.GetComponent<ecs::EnemyComponent>();
				enemy->defIndex   = defIndex;
				enemy->enemyIndex = static_cast<int32_t>(i);
				enemy->roomIndex  = roomIndex;
				enemy->attribute  = attribute;
				enemy->hp         = std::max(1, static_cast<int32_t>(std::lround(def.hp)));
				enemy->state      = ecs::EnemyState::Idle;
				enemy->homeX      = x;
				enemy->homeZ      = z;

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
					ecs::PlayerComponent,
					ecs::PlayerInputComponent,
					ecs::MoverComponent,
					ecs::PlayerStatsComponent,
					ecs::NotificationComponent,
					ecs::AttackIntentComponent,
					ecs::MagicInventoryComponent,
					ecs::InteractComponent>();

				auto* transform = entity.GetComponent<aq::ecs::TransformComponent>();
				transform->position = startPosition;
				transform->scale.Set(PLAYER_MODEL_SCALE, PLAYER_MODEL_SCALE, PLAYER_MODEL_SCALE);

				// 影は主人公だけが落とす(02 §8.2)。SetShaderType は SetModelPath より前に呼ぶ。
				auto* skeletalMesh = entity.GetComponent<aq::ecs::SkeletalMeshComponent>();
				skeletalMesh->SetShaderType(aq::graphics::SkeletalMesh::ShaderType::SkeletalPBRLit);
				skeletalMesh->SetModelPath(PLAYER_MODEL_PATH);
				skeletalMesh->GetSkeletalMesh()->SetCastShadow(true);
				skeletalMesh->GetSkeletalMesh()->SetReceiveShadow(true);
				skeletalMesh->GetSkeletalMesh()->SetReceivesDecal(false);
				skeletalMesh->GetSkeletalMesh()->SetMaterialFlag(aq::graphics::MatFlag_Toon, true);   // 陰を段に分ける(09 §10)

				// 切り替えは PlayerAnimationSystem。ここでは候補を登録して待機から始める。
				auto* animation = entity.GetComponent<aq::ecs::AnimationComponent>();
				animation->AddAnimation(ecs::PLAYER_ANIM_IDLE, PLAYER_IDLE_PATH);
				animation->AddAnimation(ecs::PLAYER_ANIM_WALK, PLAYER_WALK_PATH);
				animation->AddAnimation(ecs::PLAYER_ANIM_RUN,  PLAYER_RUN_PATH);
				animation->Play(aqHash32(ecs::PLAYER_ANIM_IDLE), true, 0.0f);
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
				entity.GetComponent<ecs::MagicInventoryComponent>()->inventory = rules::MagicInventory();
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
					ecs::DungeonCameraSystem::ApplyToMainCamera(startPosition, cameraComponent->yaw, cameraComponent->pitchDeg, nullptr);
				}
			}

			SetupLights(data);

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
