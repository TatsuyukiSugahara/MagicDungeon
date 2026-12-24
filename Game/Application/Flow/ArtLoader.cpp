#include "stdafx.h"
#include "ArtLoader.h"
#include "Resource/ParticleSystemData.h"


namespace app
{
	namespace md
	{
		namespace
		{
			/** 先読みする絵のアセットの種類(09 §11.2) */
			enum class ArtKind : uint8_t
			{
				Mesh,      // OBJ(MeshResource)
				Texture,   // PNG(GPUResource)
				Particle,  // .particle(ParticleSystemData。松明の炎。09 §11.9)
			};

			struct ArtEntry
			{
				const char* path;
				ArtKind     kind;
			};

			/**
			 * ワールドを作る前に読んでおく絵のアセット(床・壁・天井・松明・がれき・宝箱・扉・階段)。
			 * DungeonFlow::CreateWorld が登録するメッシュ(md_floor_N / md_wall_N / md_ceiling)と松明(09 §11.9)のファイルと同じにすること
			 */
			static constexpr ArtEntry ART_TABLE[] = {
				{ "Assets/MagicDungeon/Art/md_floor.obj",    ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_box_uv.obj",   ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_floor_0.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_0_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_0_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_1.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_1_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_1_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_2.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_2_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_floor_2_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_0.png",     ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_0_n.png",   ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_0_mr.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_1.png",     ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_1_n.png",   ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_1_mr.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_2.png",     ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_2_n.png",   ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_2_mr.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_0.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_0_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_0_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_1.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_1_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_wall_broken_1_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_ceiling.png",    ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_ceiling_n.png",  ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_ceiling_mr.png", ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_torch.obj",            ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_torch.png",            ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_torch_n.png",          ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_torch_flame.particle", ArtKind::Particle },
				{ "Assets/MagicDungeon/Art/md_rubble_0.obj",         ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_rubble_1.obj",         ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_rubble_2.obj",         ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_rubble.png",           ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_rubble_n.png",         ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_rubble_mr.png",        ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_chest_body.obj",       ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_chest_lid.obj",        ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_chest.png",            ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_chest_n.png",          ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_chest_mr.png",         ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_stairs.obj",           ArtKind::Mesh },
				{ "Assets/MagicDungeon/Art/md_stairs.png",           ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_stairs_n.png",         ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_door.png",             ArtKind::Texture },
				{ "Assets/MagicDungeon/Art/md_door_n.png",           ArtKind::Texture },
			};
			static constexpr uint32_t ART_COUNT = static_cast<uint32_t>(sizeof(ART_TABLE) / sizeof(ART_TABLE[0]));
		}


		void ArtLoader::Start()
		{
			resources_.clear();
			for (uint32_t i = 0; i < ART_COUNT; ++i) {
				switch (ART_TABLE[i].kind) {
				case ArtKind::Mesh:
					resources_.push_back(aq::res::ResourceManager::Get().Load<aq::res::MeshResource>(ART_TABLE[i].path));
					break;
				case ArtKind::Texture:
					resources_.push_back(aq::res::ResourceManager::Get().Load<aq::res::GPUResource>(ART_TABLE[i].path));
					break;
				case ArtKind::Particle:
					resources_.push_back(aq::res::ResourceManager::Get().Load<aq::res::ParticleSystemData>(ART_TABLE[i].path));
					break;
				}
			}
		}


		void ArtLoader::Clear()
		{
			resources_.clear();
		}


		bool ArtLoader::IsDone() const
		{
			if (HasError()) { return true; }
			for (const auto& resource : resources_) {
				if (!resource->IsCompleted()) { return false; }
			}
			return true;
		}


		bool ArtLoader::HasError() const
		{
			return GetFailedPath() != nullptr;
		}


		const char* ArtLoader::GetFailedPath() const
		{
			for (uint32_t i = 0; i < resources_.size(); ++i) {
				if (!resources_[i] || resources_[i]->IsFailed()) { return ART_TABLE[i].path; }
			}
			return nullptr;
		}


		std::vector<std::shared_ptr<aq::res::ResourceBase>> ArtLoader::Take()
		{
			std::vector<std::shared_ptr<aq::res::ResourceBase>> taken = std::move(resources_);
			resources_.clear();   // 移動元は中身が決まっていないので、空にしておく
			return taken;
		}
	}
}
