#include "stdafx.h"
#include "MagicDungeonScreens.h"
#include "UI/UIObject.h"
#include "UI/Component/UICanvasComponent.h"
#include "UI/Component/UICircleGaugeComponent.h"
#include "UI/Component/UIImageComponent.h"
#include "UI/Component/UITextComponent.h"
#include "UI/Component/UITransformComponent.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace app
{
	namespace md
	{
		namespace
		{
			/** スロット 1 つの大きさ [px](レイアウト JSON の SlotFrame と同じ値) */
			static const aq::math::Vector2 SLOT_SIZE = { 220.0f, 90.0f };

			/** 枠の太さ [px]。選択中は太くし、枠ごと少し大きくする(04 §2「選択中は太枠」) */
			static constexpr float SLOT_BORDER          = 3.0f;
			static constexpr float SLOT_BORDER_SELECTED = 8.0f;
			static constexpr float SLOT_SELECTED_GROW   = 12.0f;

			/** 空のスロットの枠の色と、選んでいないスロットの枠の濃さ(属性色に掛ける) */
			static const aq::math::Vector4 SLOT_EMPTY_COLOR    = { 0.45f, 0.45f, 0.45f, 1.0f };
			static constexpr float         SLOT_UNSELECTED_RATE = 0.7f;

			/** 魔法名の色(通常・MP が足りない・空) */
			static const aq::math::Vector4 SLOT_NAME_COLOR       = { 1.0f, 1.0f, 1.0f, 1.0f };
			static const aq::math::Vector4 SLOT_NAME_LACK_COLOR  = { 1.0f, 0.3f, 0.3f, 1.0f };
			static const aq::math::Vector4 SLOT_NAME_EMPTY_COLOR = { 0.6f, 0.6f, 0.6f, 1.0f };

			/** 空のスロットに出す文字(atlas に U+2212 の「−」が無いので ASCII のハイフン) */
			static const char* SLOT_EMPTY_TEXT = "-";
		}


		/**
		 * インゲームの画面
		 */
		void HudScreen::OnEnter()
		{
			levelText_   = Resolve(FindHandle("LevelText"));
			hpBarFill_   = Resolve(FindHandle("HpBarFill"));
			hpText_      = Resolve(FindHandle("HpText"));
			mpBarFill_   = Resolve(FindHandle("MpBarFill"));
			mpText_      = Resolve(FindHandle("MpText"));
			expBarFill_  = Resolve(FindHandle("ExpBarFill"));
			expText_     = Resolve(FindHandle("ExpText"));
			promptText_  = Resolve(FindHandle("Prompt"));
			chestGaugeBack_ = Resolve(FindHandle("ChestGaugeBack"));
			chestGauge_     = Resolve(FindHandle("ChestGauge"));
			shownStatus_ = { -1, -1, -1, -1, -1, -1, -1 };
			shownPrompt_.clear();

			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				const std::string index = std::to_string(i);
				slotFrames_[i]    = Resolve(FindHandle("SlotFrame" + index));
				slotInners_[i]    = Resolve(FindHandle("SlotInner" + index));
				slotNames_[i]     = Resolve(FindHandle("SlotName" + index));
				slotDims_[i]      = Resolve(FindHandle("SlotDim" + index));
				slotCooldowns_[i] = Resolve(FindHandle("SlotCool" + index));
				shownSlotNames_[i].clear();
				shownSlotCooldownTenths_[i] = -1;
			}

			for (int32_t i = 0; i < HUD_NOTIFICATION_COUNT; ++i) {
				const std::string name = "Notice" + std::to_string(i);
				notificationTexts_[i] = Resolve(FindHandle(name));
				shownNotifications_[i].clear();
			}

			for (int32_t i = 0; i < HUD_FLOATING_TEXT_COUNT; ++i) {
				const std::string name = "Float" + std::to_string(i);
				floatingTexts_[i] = Resolve(FindHandle(name));
				shownFloatingTexts_[i].clear();
			}

			if (auto* root = GetRoot()) {
				if (const auto* canvas = root->GetComponent<aq::ui::UICanvasComponent>()) {
					canvasSize_ = canvas->resolution;
				}
			}

			// 入場時は頭上の文字・通知・案内を出さない。
			SetFloatingTexts(nullptr, 0);
			SetNotifications(nullptr, 0);
			SetPrompt("");
			SetChestGauge(false, 0.0f, 0.0f, 0.0f);
		}


		void HudScreen::SetHud(const HudStatus& status)
		{
			// レベル
			if (status.level != shownStatus_.level && levelText_) {
				if (auto* text = levelText_->GetComponent<aq::ui::UITextComponent>()) {
					text->content = "Lv " + std::to_string(status.level);
				}
			}

			// HP
			if (status.hp != shownStatus_.hp || status.maxHp != shownStatus_.maxHp) {
				if (hpBarFill_) {
					if (auto* image = hpBarFill_->GetComponent<aq::ui::UIImageComponent>()) {
						// 塗りは右向き(幅)にだけ効く(04 §4)ので、左から右へ減る。
						image->fillAmount = (status.maxHp > 0)
						                  ? std::clamp(static_cast<float>(status.hp) / static_cast<float>(status.maxHp), 0.0f, 1.0f)
						                  : 0.0f;
					}
				}
				if (hpText_) {
					if (auto* text = hpText_->GetComponent<aq::ui::UITextComponent>()) {
						text->content = "HP " + std::to_string(status.hp) + "/" + std::to_string(status.maxHp);
					}
				}
			}

			// MP
			if (status.mp != shownStatus_.mp || status.maxMp != shownStatus_.maxMp) {
				if (mpBarFill_) {
					if (auto* image = mpBarFill_->GetComponent<aq::ui::UIImageComponent>()) {
						image->fillAmount = (status.maxMp > 0)
						                  ? std::clamp(static_cast<float>(status.mp) / static_cast<float>(status.maxMp), 0.0f, 1.0f)
						                  : 0.0f;
					}
				}
				if (mpText_) {
					if (auto* text = mpText_->GetComponent<aq::ui::UITextComponent>()) {
						text->content = "MP " + std::to_string(status.mp) + "/" + std::to_string(status.maxMp);
					}
				}
			}

			// 経験値(今のレベルの必要量に対する割合。最大レベルは満タンで「MAX」)
			if (status.exp != shownStatus_.exp || status.nextExp != shownStatus_.nextExp) {
				const bool isMax = status.nextExp <= 0;
				if (expBarFill_) {
					if (auto* image = expBarFill_->GetComponent<aq::ui::UIImageComponent>()) {
						image->fillAmount = isMax
						                  ? 1.0f
						                  : std::clamp(static_cast<float>(status.exp) / static_cast<float>(status.nextExp), 0.0f, 1.0f);
					}
				}
				if (expText_) {
					if (auto* text = expText_->GetComponent<aq::ui::UITextComponent>()) {
						text->content = isMax
						              ? std::string("EXP MAX")
						              : "EXP " + std::to_string(status.exp) + "/" + std::to_string(status.nextExp);
					}
				}
			}

			shownStatus_ = status;
		}


		void HudScreen::SetSlots(const HudSlot* slots, const int32_t selectedSlot)
		{
			if (slots == nullptr) { return; }

			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				const HudSlot& slot     = slots[i];
				const bool     selected = (i == selectedSlot);
				const bool     cooling  = slot.hasMagic && slot.cooldown > 0.0f;

				// 枠: 属性色(空は灰)。選択中は枠ごと大きくし、内側を小さくして太枠に見せる。選んでいない枠は少し暗くする。
				const float grow   = selected ? SLOT_SELECTED_GROW : 0.0f;
				const float border = selected ? SLOT_BORDER_SELECTED : SLOT_BORDER;
				if (slotFrames_[i]) {
					if (auto* transform = slotFrames_[i]->GetComponent<aq::ui::UITransformComponent>()) {
						transform->sizeDelta = { SLOT_SIZE.x + grow, SLOT_SIZE.y + grow };
					}
					if (auto* image = slotFrames_[i]->GetComponent<aq::ui::UIImageComponent>()) {
						aq::math::Vector4 color = slot.hasMagic ? slot.color : SLOT_EMPTY_COLOR;
						if (!selected) {
							color.x *= SLOT_UNSELECTED_RATE;
							color.y *= SLOT_UNSELECTED_RATE;
							color.z *= SLOT_UNSELECTED_RATE;
						}
						color.w     = 1.0f;
						image->color = color;
					}
				}
				if (slotInners_[i]) {
					if (auto* transform = slotInners_[i]->GetComponent<aq::ui::UITransformComponent>()) {
						transform->sizeDelta = { SLOT_SIZE.x + grow - border * 2.0f, SLOT_SIZE.y + grow - border * 2.0f };
					}
				}

				// 魔法名(空は「-」)。MP が足りなければ赤くする。
				if (slotNames_[i]) {
					if (auto* text = slotNames_[i]->GetComponent<aq::ui::UITextComponent>()) {
						const std::string& name = slot.hasMagic ? slot.name : std::string(SLOT_EMPTY_TEXT);
						if (shownSlotNames_[i] != name) {
							text->content      = name;
							shownSlotNames_[i] = name;
						}
						text->color = !slot.hasMagic ? SLOT_NAME_EMPTY_COLOR
						            : slot.lackMp    ? SLOT_NAME_LACK_COLOR
						                             : SLOT_NAME_COLOR;
					}
				}

				// 再使用待ち: 暗幕と残り秒数(小数 1 桁。0.0 と出さないよう 0.1 秒単位で切り上げる)。
				if (slotDims_[i]) {
					if (auto* transform = slotDims_[i]->GetComponent<aq::ui::UITransformComponent>()) {
						transform->active    = cooling;
						transform->sizeDelta = { SLOT_SIZE.x + grow, SLOT_SIZE.y + grow };
					}
				}
				if (slotCooldowns_[i]) {
					auto* transform = slotCooldowns_[i]->GetComponent<aq::ui::UITransformComponent>();
					if (transform) { transform->active = cooling; }

					const int32_t tenths = cooling ? static_cast<int32_t>(std::ceil(slot.cooldown * 10.0f)) : -1;
					if (cooling && tenths != shownSlotCooldownTenths_[i]) {
						if (auto* text = slotCooldowns_[i]->GetComponent<aq::ui::UITextComponent>()) {
							char buffer[16];
							std::snprintf(buffer, sizeof(buffer), "%d.%d", tenths / 10, tenths % 10);
							text->content = buffer;
						}
					}
					shownSlotCooldownTenths_[i] = tenths;
				}
			}
		}


		void HudScreen::SetPrompt(const char* text)
		{
			if (!promptText_) { return; }

			const bool show = (text != nullptr && text[0] != '\0');
			if (auto* transform = promptText_->GetComponent<aq::ui::UITransformComponent>()) {
				transform->active = show;
			}
			if (!show) { return; }

			if (shownPrompt_ != text) {
				if (auto* component = promptText_->GetComponent<aq::ui::UITextComponent>()) {
					component->content = text;
				}
				shownPrompt_ = text;
			}
		}


		void HudScreen::SetNotifications(const std::string* lines, const int32_t count)
		{
			const int32_t shownCount = (lines != nullptr) ? std::clamp(count, 0, HUD_NOTIFICATION_COUNT) : 0;
			const int32_t firstRow   = HUD_NOTIFICATION_COUNT - shownCount;   // 下の行から詰める(新しいものが下)

			for (int32_t row = 0; row < HUD_NOTIFICATION_COUNT; ++row) {
				aq::ui::UIObject* object = notificationTexts_[row];
				if (!object) { continue; }

				auto* transform = object->GetComponent<aq::ui::UITransformComponent>();
				if (!transform) { continue; }

				if (row < firstRow) {
					transform->active = false;
					continue;
				}

				transform->active = true;
				const std::string& line = lines[row - firstRow];
				if (shownNotifications_[row] != line) {
					if (auto* text = object->GetComponent<aq::ui::UITextComponent>()) {
						text->content = line;
					}
					shownNotifications_[row] = line;
				}
			}
		}


		void HudScreen::SetFloatingTexts(const HudFloatingText* texts, const int32_t count)
		{
			const int32_t shownCount = (texts != nullptr) ? std::min(count, HUD_FLOATING_TEXT_COUNT) : 0;

			for (int32_t i = 0; i < HUD_FLOATING_TEXT_COUNT; ++i) {
				aq::ui::UIObject* object = floatingTexts_[i];
				if (!object) { continue; }

				auto* transform = object->GetComponent<aq::ui::UITransformComponent>();
				if (!transform) { continue; }

				if (i >= shownCount) {
					transform->active = false;
					continue;
				}

				// 要素は画面の中央を基点にしている(レイアウト JSON のアンカーが既定の中央)ので、中央からのずれで置く。
				const HudFloatingText& item = texts[i];
				transform->active          = true;
				transform->localPosition.x = (item.u - 0.5f) * canvasSize_.x;
				transform->localPosition.y = (item.v - 0.5f) * canvasSize_.y;

				if (auto* text = object->GetComponent<aq::ui::UITextComponent>()) {
					if (shownFloatingTexts_[i] != item.text) {
						text->content          = item.text;
						shownFloatingTexts_[i] = item.text;
					}
					// 色は数値なら白、「無効」なら灰。a が 0 だと TextStyle の色(不透明)に戻るので、0 にはしない。
					text->color = { item.color.x, item.color.y, item.color.z, std::clamp(item.alpha, 0.05f, 1.0f) };
				}
			}
		}


		void HudScreen::SetChestGauge(const bool visible, const float u, const float v, const float fill)
		{
			aq::ui::UIObject* objects[2] = { chestGaugeBack_, chestGauge_ };
			for (aq::ui::UIObject* object : objects) {
				if (!object) { continue; }

				auto* transform = object->GetComponent<aq::ui::UITransformComponent>();
				if (!transform) { continue; }

				transform->active = visible;
				if (!visible) { continue; }

				// 要素は画面の中央を基点にしている(レイアウト JSON のアンカーが既定の中央)ので、中央からのずれで置く(SetFloatingTexts と同じ)。
				transform->localPosition.x = (u - 0.5f) * canvasSize_.x;
				transform->localPosition.y = (v - 0.5f) * canvasSize_.y;
			}

			if (chestGauge_) {
				if (auto* gauge = chestGauge_->GetComponent<aq::ui::UICircleGaugeComponent>()) {
					gauge->fillAmount = std::clamp(fill, 0.0f, 1.0f);
				}
			}
		}


		/************************************/




		/**
		 * クリアとゲームオーバー共通のメニュー画面
		 */
		void MagicMenuScreen::OnEnter()
		{
			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				slotRows_[i] = Resolve(FindHandle("SlotRow" + std::to_string(i)));
				shownSlotLines_[i].clear();
			}
			for (int32_t i = 0; i < MAGIC_MENU_OWNED_COUNT; ++i) {
				ownedRows_[i] = Resolve(FindHandle("OwnedRow" + std::to_string(i)));
				shownOwnedLines_[i].clear();
			}
			hintText_ = Resolve(FindHandle("Hint"));
			shownHint_.clear();
		}


		namespace
		{
			/** 魔法メニューの 1 行を更新する。active=false で隠す。selected はカーソル行、dimmed は操作中でない欄 */
			void SetMenuRow(aq::ui::UIObject* object, std::string& shown, const bool active, const std::string& line,
			                const aq::math::Vector4& color, const bool selected, const bool dimmed)
			{
				if (!object) { return; }

				if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) {
					transform->active = active;
				}
				if (!active) { return; }

				auto* text = object->GetComponent<aq::ui::UITextComponent>();
				if (!text) { return; }

				const std::string content = (selected ? "> " : "  ") + line;
				if (shown != content) {
					text->content = content;
					shown         = content;
				}

				const float rate = selected ? 1.0f : (dimmed ? 0.45f : 0.75f);
				text->color = { color.x * rate, color.y * rate, color.z * rate, 1.0f };
				text->scale = selected ? 1.1f : 1.0f;
			}
		}


		void MagicMenuScreen::SetView(const MagicMenuView& view)
		{
			const bool slotsFocused = (view.focus == MAGIC_MENU_FOCUS_SLOTS);

			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				SetMenuRow(slotRows_[i], shownSlotLines_[i], true, view.slotLines[i], view.slotColors[i],
				           i == view.slotCursor && slotsFocused, !slotsFocused);
			}
			for (int32_t i = 0; i < MAGIC_MENU_OWNED_COUNT; ++i) {
				SetMenuRow(ownedRows_[i], shownOwnedLines_[i], i < view.ownedCount, view.ownedLines[i], view.ownedColors[i],
				           i == view.ownedCursor && !slotsFocused, slotsFocused);
			}

			if (hintText_ && shownHint_ != view.hint) {
				if (auto* text = hintText_->GetComponent<aq::ui::UITextComponent>()) { text->content = view.hint; }
				shownHint_ = view.hint;
			}
		}


		void ResultMenuScreen::OnEnter()
		{
			items_[MENU_RETRY] = Resolve(FindHandle("MenuRetry"));
			items_[MENU_TITLE] = Resolve(FindHandle("MenuTitle"));

			// 入場時は先頭(もう一度)を選んだ見た目にする。
			SetCursor(MENU_RETRY);
		}


		void ClearScreen::OnEnter()
		{
			ResultMenuScreen::OnEnter();
			for (int32_t i = 0; i < CLEAR_STAT_COUNT; ++i) {
				statTexts_[i] = Resolve(FindHandle("Stat" + std::to_string(i)));
			}
		}


		void ClearScreen::SetStats(const ClearStats& stats)
		{
			const int32_t totalSeconds = static_cast<int32_t>(stats.seconds);

			char lines[CLEAR_STAT_COUNT][64];
			std::snprintf(lines[0], sizeof(lines[0]), "かかった時間  %d:%02d", totalSeconds / 60, totalSeconds % 60);
			std::snprintf(lines[1], sizeof(lines[1]), "倒した敵  %d", static_cast<int32_t>(stats.kills));
			std::snprintf(lines[2], sizeof(lines[2]), "到達レベル  %d", static_cast<int32_t>(stats.level));
			std::snprintf(lines[3], sizeof(lines[3]), "手に入れた魔法  %d", static_cast<int32_t>(stats.magics));

			for (int32_t i = 0; i < CLEAR_STAT_COUNT; ++i) {
				if (!statTexts_[i]) { continue; }
				if (auto* text = statTexts_[i]->GetComponent<aq::ui::UITextComponent>()) { text->content = lines[i]; }
			}
		}


		void ResultMenuScreen::SetCursor(const int32_t index)
		{
			for (int32_t i = 0; i < RESULT_MENU_COUNT; ++i) {
				if (!items_[i]) { continue; }
				auto* text = items_[i]->GetComponent<aq::ui::UITextComponent>();
				if (!text) { continue; }

				if (i == index) {
					text->color = { 1.0f, 1.0f, 1.0f, 1.0f };
					text->scale = 1.15f;
				} else {
					text->color = { 0.6f, 0.6f, 0.6f, 0.45f };
					text->scale = 1.0f;
				}
			}
		}
	}
}
