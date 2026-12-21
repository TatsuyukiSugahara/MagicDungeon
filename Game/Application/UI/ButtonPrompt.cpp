#include "stdafx.h"
#include "ButtonPrompt.h"
#include "GameInput.h"
#include "UI/UIObject.h"
#include "UI/Component/UIImageComponent.h"
#include "UI/Component/UITextComponent.h"
#include "UI/Component/UITransformComponent.h"
#include <cstring>


namespace app
{
	namespace md
	{
		namespace
		{
			// 配置(キャンバスは 1920×1080 で、要素の基点は画面の中央)
			constexpr float RIGHT_EDGE   = 888.0f;   // 右端(右の余白 72)
			constexpr float CENTER_Y     = 420.0f;   // 並びの中心の高さ(HUD の下端の案内文 Info(y=490)と重ならないよう、少し上)
			constexpr float GLYPH_SIZE   = 56.0f;
			constexpr float KEYCAP_PAD   = 30.0f;    // キーキャップの文字の左右の余白の合計
			constexpr float KEY_FONT     = 26.0f;
			constexpr float LABEL_FONT   = 34.0f;
			constexpr float LABEL_GAP    = 12.0f;    // ボタンと動作名の間
			constexpr float ENTRY_GAP    = 44.0f;    // 項目と項目の間
			constexpr float PAD_CELL_COUNT = 5.0f;   // md_buttons.png のマスの数

			/** GameAction ごとの絵(パッドは md_buttons.png の列。キーボードはキーの名前。GameInput.cpp の割り当てと同じ) */
			struct GlyphInfo
			{
				GameAction  action;
				int32_t     padCell;
				const char* keyName;
			};

			constexpr GlyphInfo GLYPHS[] = {
				{ GameAction::Confirm,   0, "Space" },   // パッド A
				{ GameAction::CastMagic, 1, "G"     },   // パッド B
				{ GameAction::Attack,    2, "Enter" },   // パッド X
				{ GameAction::MagicMenu, 3, "Tab"   },   // パッド Y
				{ GameAction::Menu,      4, "Esc"   },   // パッド Start(メニューの絵)
			};

			const GlyphInfo* FindGlyph(const GameAction action)
			{
				for (const GlyphInfo& info : GLYPHS) {
					if (info.action == action) { return &info; }
				}
				return nullptr;
			}

			/** 文字列の幅の見積もり(半角は 0.55 文字、それ以外は 1 文字)。測れないので、置く位置を決めるだけに使う */
			float EstimateWidth(const char* text, const float fontSize)
			{
				float width = 0.0f;
				for (const char* p = text; *p != 0; ++p) {
					const uint8_t byte = static_cast<uint8_t>(*p);
					if (byte < 0x80)               { width += fontSize * 0.55f; }
					else if ((byte & 0xC0) != 0x80) { width += fontSize; }   // 先頭のバイトだけ数える
				}
				return width;
			}

			void SetBox(aq::ui::UIObject* object, const bool active, const float x, const float y, const float w, const float h)
			{
				if (!object) { return; }
				if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) {
					transform->active              = active;
					transform->localPosition.x     = x;
					transform->localPosition.y     = y;
					transform->sizeDelta           = { w, h };
				}
			}

			void SetText(aq::ui::UIObject* object, const char* content)
			{
				if (!object) { return; }
				if (auto* text = object->GetComponent<aq::ui::UITextComponent>()) { text->content = content; }
			}
		}


		void PromptedScreen::OnEnter()
		{
			for (int32_t i = 0; i < PROMPT_MAX; ++i) {
				const std::string n = std::to_string(i);
				slots_[i].glyph   = Resolve(FindHandle("PGlyph" + n));
				slots_[i].keycap  = Resolve(FindHandle("PKeycap" + n));
				slots_[i].keyText = Resolve(FindHandle("PKeyText" + n));
				slots_[i].label   = Resolve(FindHandle("PLabel" + n));
			}
			count_    = 0;
			shownPad_ = GameInput::Get().IsPadLastUsed();
			dirty_    = true;
			Layout();
		}


		void PromptedScreen::OnUpdate(const float /*dt*/)
		{
			if (GameInput::Get().IsPadLastUsed() != shownPad_) { dirty_ = true; }
			if (dirty_) { Layout(); }
		}


		void PromptedScreen::SetPrompts(const std::initializer_list<PromptEntry> entries)
		{
			const uint32_t count = static_cast<uint32_t>(entries.size() < PROMPT_MAX ? entries.size() : PROMPT_MAX);

			bool same = (count == count_);
			uint32_t i = 0;
			for (const PromptEntry& entry : entries) {
				if (i >= count) { break; }
				if (same && (entry.action != entries_[i].action || std::strcmp(entry.label, entries_[i].label) != 0)) { same = false; }
				entries_[i] = entry;
				++i;
			}
			count_ = count;
			if (!same) { dirty_ = true; }
		}


		void PromptedScreen::Layout()
		{
			dirty_    = false;
			shownPad_ = GameInput::Get().IsPadLastUsed();

			float right = RIGHT_EDGE;
			for (int32_t i = PROMPT_MAX - 1; i >= 0; --i) {
				Slot& slot = slots_[i];
				if (static_cast<uint32_t>(i) >= count_) {
					SetBox(slot.glyph, false, 0, 0, 0, 0);
					SetBox(slot.keycap, false, 0, 0, 0, 0);
					SetBox(slot.keyText, false, 0, 0, 0, 0);
					SetBox(slot.label, false, 0, 0, 0, 0);
					continue;
				}

				const PromptEntry& entry = entries_[i];
				const GlyphInfo*   info  = FindGlyph(entry.action);

				const float labelWidth = EstimateWidth(entry.label, LABEL_FONT) + 8.0f;
				SetBox(slot.label, true, right - labelWidth * 0.5f, CENTER_Y, labelWidth, 50.0f);
				SetText(slot.label, entry.label);
				right -= labelWidth + LABEL_GAP;

				float glyphWidth = GLYPH_SIZE;
				if (shownPad_) {
					glyphWidth = GLYPH_SIZE;
					SetBox(slot.glyph, info != nullptr, right - glyphWidth * 0.5f, CENTER_Y, GLYPH_SIZE, GLYPH_SIZE);
					SetBox(slot.keycap, false, 0, 0, 0, 0);
					SetBox(slot.keyText, false, 0, 0, 0, 0);
					if (info && slot.glyph) {
						if (auto* image = slot.glyph->GetComponent<aq::ui::UIImageComponent>()) {
							const float w = 1.0f / PAD_CELL_COUNT;
							image->uvRect = { w * static_cast<float>(info->padCell), 0.0f, w, 1.0f };
						}
					}
				} else {
					const char* keyName = info ? info->keyName : "";
					const float textWidth = EstimateWidth(keyName, KEY_FONT);
					glyphWidth = textWidth + KEYCAP_PAD > GLYPH_SIZE ? textWidth + KEYCAP_PAD : GLYPH_SIZE;
					SetBox(slot.glyph, false, 0, 0, 0, 0);
					SetBox(slot.keycap, info != nullptr, right - glyphWidth * 0.5f, CENTER_Y, glyphWidth, GLYPH_SIZE);
					SetBox(slot.keyText, info != nullptr, right - glyphWidth * 0.5f, CENTER_Y - 2.0f, glyphWidth, GLYPH_SIZE);
					SetText(slot.keyText, keyName);
				}
				right -= glyphWidth + ENTRY_GAP;
			}
		}
	}
}
