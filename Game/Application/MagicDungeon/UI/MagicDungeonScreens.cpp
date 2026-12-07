#include "stdafx.h"
#include "MagicDungeonScreens.h"
#include "UI/UIObject.h"
#include "UI/Component/UICanvasComponent.h"
#include "UI/Component/UIImageComponent.h"
#include "UI/Component/UITextComponent.h"
#include "UI/Component/UITransformComponent.h"
#include <algorithm>
#include <string>

namespace app
{
	namespace md
	{
		/**
		 * インゲームの画面
		 */
		void HudScreen::OnEnter()
		{
			levelText_   = Resolve(FindHandle("LevelText"));
			hpBarFill_   = Resolve(FindHandle("HpBarFill"));
			hpText_      = Resolve(FindHandle("HpText"));
			expBarFill_  = Resolve(FindHandle("ExpBarFill"));
			expText_     = Resolve(FindHandle("ExpText"));
			shownStatus_ = { -1, -1, -1, -1, -1 };

			for (int i = 0; i < HUD_NOTIFICATION_COUNT; ++i) {
				const std::string name = "Notice" + std::to_string(i);
				notificationTexts_[i] = Resolve(FindHandle(name));
				shownNotifications_[i].clear();
			}

			for (int i = 0; i < HUD_FLOATING_TEXT_COUNT; ++i) {
				const std::string name = "Float" + std::to_string(i);
				floatingTexts_[i]       = Resolve(FindHandle(name));
				shownFloatingValues_[i] = -1;
			}

			if (auto* root = GetRoot()) {
				if (const auto* canvas = root->GetComponent<aq::ui::UICanvasComponent>()) {
					canvasSize_ = canvas->resolution;
				}
			}

			// 入場時は頭上の文字と通知を出さない。
			SetFloatingTexts(nullptr, 0);
			SetNotifications(nullptr, 0);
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


		void HudScreen::SetNotifications(const std::string* lines, const int count)
		{
			const int shownCount = (lines != nullptr) ? std::clamp(count, 0, HUD_NOTIFICATION_COUNT) : 0;
			const int firstRow   = HUD_NOTIFICATION_COUNT - shownCount;   // 下の行から詰める(新しいものが下)

			for (int row = 0; row < HUD_NOTIFICATION_COUNT; ++row) {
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


		void HudScreen::SetFloatingTexts(const HudFloatingText* texts, const int count)
		{
			const int shownCount = (texts != nullptr) ? std::min(count, HUD_FLOATING_TEXT_COUNT) : 0;

			for (int i = 0; i < HUD_FLOATING_TEXT_COUNT; ++i) {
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
					if (shownFloatingValues_[i] != item.value) {
						text->content           = std::to_string(item.value);
						shownFloatingValues_[i] = item.value;
					}
					// 色の a が 0 だと TextStyle の色(不透明)に戻るので、0 にはしない。
					text->color.w = std::clamp(item.alpha, 0.05f, 1.0f);
				}
			}
		}


		/************************************/




		/**
		 * クリアとゲームオーバー共通のメニュー画面
		 */
		void ResultMenuScreen::OnEnter()
		{
			items_[MENU_RETRY] = Resolve(FindHandle("MenuRetry"));
			items_[MENU_TITLE] = Resolve(FindHandle("MenuTitle"));

			// 入場時は先頭(もう一度)を選んだ見た目にする。
			SetCursor(MENU_RETRY);
		}


		void ResultMenuScreen::SetCursor(const int index)
		{
			for (int i = 0; i < RESULT_MENU_COUNT; ++i) {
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
