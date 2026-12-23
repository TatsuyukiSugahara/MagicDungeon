#include "stdafx.h"
#include "MagicDebugPanel.h"
#ifdef AQ_DEBUG_IMGUI
#include "ECS/CombatComponents.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/InteractSystem.h"
#include "ECS/MagicComponents.h"
#include "ECS/PlayerComponents.h"
#include "Rules/Magic.h"
#include <imgui/imgui.h>
#include <cstdio>


namespace app
{
	namespace md
	{
		namespace
		{
			/** 表の列(属性)の並び。魔法メニューと同じ */
			static const char* const ATTRIBUTE_NAMES[] = { "Fire", "Wind", "Ice", "Thunder", "Light", "Dark" };

			/** 段階の数(最後が極大魔法) */
			static constexpr int32_t LEVEL_COUNT = 3;

			/** 魔法のボタンの高さ [px](ID と状態の 2 行) */
			static constexpr float BUTTON_HEIGHT = 40.0f;


			/** 魔法が入っているスロット(1〜3)。どこにも入っていなければ 0 */
			int32_t FindSlotNumber(const rules::MagicInventory& inventory, const int32_t magicIndex)
			{
				for (int32_t i = 0; i < rules::MAGIC_SLOT_COUNT; ++i) {
					if (inventory.slots[i] == magicIndex) { return i + 1; }
				}
				return 0;
			}
		}


		void MagicDebugPanel::DebugRenderMenu()
		{
			ImGui::MenuItem("Magic", nullptr, &show_);
		}


		void MagicDebugPanel::DebugRender()
		{
			if (!show_) { return; }

			ImGui::SetNextWindowPos(ImVec2(260.0f, 100.0f), ImGuiCond_FirstUseEver);
			ImGui::SetNextWindowSize(ImVec2(760.0f, 330.0f), ImGuiCond_FirstUseEver);
			if (ImGui::Begin("MagicDungeon: Magic", &show_)) { RenderContent(); }
			ImGui::End();
		}


		void MagicDebugPanel::RenderContent()
		{
			auto&       context = aq::ecs::EntityContext::Get();
			const auto* session = context.GetSingletonComponent<const ecs::DungeonSessionComponent>();

			// 止まっている間(魔法メニュー・終了の確認・結果の画面)は触らない。メニューのカーソルと所持の数が食い違わないように。
			if (session == nullptr || !session->magicTable || !ecs::IsGameplayActive() || !context.IsValid(session->playerHandle)) {
				ImGui::TextDisabled("Available only while playing in the dungeon (close the menu).");
				return;
			}
			auto* magicInventory = context.GetComponent<ecs::MagicInventoryComponent>(session->playerHandle);
			auto* stats          = context.GetComponent<ecs::PlayerStatsComponent>(session->playerHandle);
			auto* notification   = context.GetComponent<ecs::NotificationComponent>(session->playerHandle);
			if (magicInventory == nullptr || stats == nullptr) { return; }

			const MagicTable&      table     = *session->magicTable;
			rules::MagicInventory& inventory = magicInventory->inventory;

			ImGui::Text("Owned %d / %d    MP %d / %d", static_cast<int32_t>(inventory.ownedCount), static_cast<int32_t>(table.magics.size()),
			            stats->mp, stats->maxMp);

			// 入れる先
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted("Set to:");
			ImGui::SameLine();
			ImGui::RadioButton("Auto (same as chest)", &targetSlot_, -1);
			for (int32_t i = 0; i < rules::MAGIC_SLOT_COUNT; ++i) {
				char label[16];
				std::snprintf(label, sizeof(label), "Slot %d", i + 1);
				ImGui::SameLine();
				ImGui::RadioButton(label, &targetSlot_, i);
			}
			ImGui::SameLine();
			ImGui::Checkbox("Show notice", &showNotice_);

			// 属性 × 段階の表。押すと手に入れる(持っていれば、入れる先のスロットへ入れるだけ)
			static constexpr int32_t COLUMN_COUNT = static_cast<int32_t>(sizeof(ATTRIBUTE_NAMES) / sizeof(ATTRIBUTE_NAMES[0])) + 1;
			if (ImGui::BeginTable("magics", COLUMN_COUNT, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchProp)) {
				ImGui::TableSetupColumn("Lv", ImGuiTableColumnFlags_WidthFixed, 44.0f);
				for (const char* attribute : ATTRIBUTE_NAMES) { ImGui::TableSetupColumn(attribute, ImGuiTableColumnFlags_WidthStretch, 1.0f); }
				ImGui::TableHeadersRow();

				for (int32_t level = 1; level <= LEVEL_COUNT; ++level) {
					ImGui::TableNextRow();
					ImGui::TableNextColumn();
					ImGui::Text("%d", level);
					if (level == LEVEL_COUNT) { ImGui::TextDisabled("Grand"); }

					for (const char* attribute : ATTRIBUTE_NAMES) {
						ImGui::TableNextColumn();
						const int32_t magicIndex = table.FindByAttributeLevel(attribute, level);
						if (magicIndex < 0) { continue; }

						const MagicDef& def   = table.magics[static_cast<uint32_t>(magicIndex)];
						const bool      owned = rules::FindOwned(inventory, magicIndex) >= 0;
						const int32_t   slot  = FindSlotNumber(inventory, magicIndex);
						char            label[64];
						if (slot > 0) {
							std::snprintf(label, sizeof(label), "%s\nSlot %d", def.id.c_str(), slot);
						} else {
							std::snprintf(label, sizeof(label), "%s\n%s", def.id.c_str(), owned ? "owned" : "-");
						}

						if (owned) { ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.48f, 0.24f, 1.0f)); }
						ImGui::PushID(magicIndex);
						const bool pressed = ImGui::Button(label, ImVec2(-1.0f, BUTTON_HEIGHT));
						ImGui::PopID();
						if (owned) { ImGui::PopStyleColor(); }
						if (ImGui::IsItemHovered()) {
							ImGui::SetTooltip("power %.0f  MP %.0f  cast %.1fs  cooldown %.1fs", static_cast<double>(def.power),
							                  static_cast<double>(def.mpCost), static_cast<double>(def.castTime), static_cast<double>(def.cooldown));
						}
						if (!pressed) { continue; }

						if (!owned) { ecs::GiveMagic(table, magicIndex, inventory, *stats, showNotice_ ? notification : nullptr); }
						if (targetSlot_ >= 0) { rules::AssignSlot(inventory, targetSlot_, magicIndex); }
						aq::StartupMarkf("[md] debug: magic=%s slots=%d,%d,%d", def.id.c_str(), inventory.slots[0], inventory.slots[1], inventory.slots[2]);
					}
				}
				ImGui::EndTable();
			}

			// まとめて手に入れるときは、通知があふれるので知らせない
			if (ImGui::Button("Get all")) {
				for (int32_t i = 0; i < static_cast<int32_t>(table.magics.size()); ++i) {
					if (rules::FindOwned(inventory, i) < 0) { ecs::GiveMagic(table, i, inventory, *stats, nullptr); }
				}
				aq::StartupMarkf("[md] debug: magic=all owned=%d", static_cast<int32_t>(inventory.ownedCount));
			}
			ImGui::SameLine();
			if (ImGui::Button("Remove all")) {
				inventory = rules::MagicInventory();
				aq::StartupMark("[md] debug: magic=none");
			}
			ImGui::SameLine();
			if (ImGui::Button("Refill MP / cooldown")) {
				stats->mp = stats->maxMp;
				for (float& cooldown : inventory.cooldown) { cooldown = 0.0f; }
			}
		}
	}
}
#endif
