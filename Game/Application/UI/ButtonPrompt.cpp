#include "stdafx.h"
#include "ButtonPrompt.h"
#include "GameInput.h"
#include "UI/UIObject.h"
#include "UI/Component/UIImageComponent.h"
#include "UI/Component/UITextComponent.h"
#include "UI/Component/UITransformComponent.h"
#include "UI/Font/FontAsset.h"
#include "UI/Font/FontAssetCache.h"
#include <cstring>


namespace app
{
	namespace md
	{
		namespace
		{
			/** 操作ガイドの文字のフォント(MagicDungeon.textstyle.json の fontPath と同じ) */
			constexpr const char* PROMPT_FONT_PATH = "Assets/Font/BIZUDPGothic/atlas.json";

			// 配置(キャンバスは 1920×1080 で、要素の基点は画面の中央)
			constexpr float RIGHT_EDGE   = 888.0f;   // 右端(右の余白 72)
			constexpr float CENTER_Y     = 420.0f;   // 並びの中心の高さ(HUD の下端の案内文 Info(y=490)と重ならないよう、少し上)
			constexpr float GLYPH_SIZE   = 56.0f;
			constexpr float KEYCAP_PAD   = 30.0f;    // キーキャップの文字の左右の余白の合計
			constexpr float KEY_FONT     = 26.0f;
			constexpr float LABEL_FONT   = 34.0f;
			constexpr float ENTRY_GAP    = 44.0f;    // 項目と項目の間
			constexpr float PAD_CELL_COUNT = 6.0f;   // md_buttons.png のマスの数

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
				{ GameAction::OpenChest, 5, "E"     },   // パッド R2(L2 でもよいが、絵は R2。10 §2.1)
				{ GameAction::Interact,  5, "E"     },   // 階段も同じ(12 §2.2)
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
				if (auto* text = object->GetComponent<aq::ui::UITextComponent>()) {
					if (text->content != content) { text->content = content; }
				}
			}

			void Hide(aq::ui::UIObject* object) { SetBox(object, false, 0.0f, 0.0f, 0.0f, 0.0f); }
		}


		float PromptGlyphWidth(const GameAction action, const bool pad)
		{
			if (pad) { return GLYPH_SIZE; }
			const GlyphInfo* info  = FindGlyph(action);
			const float      width = EstimateWidth(info ? info->keyName : "", KEY_FONT) + KEYCAP_PAD;
			return (width > GLYPH_SIZE) ? width : GLYPH_SIZE;
		}


		float PromptLabelWidth(const char* label)
		{
			return EstimateWidth(label, LABEL_FONT) + 8.0f;
		}


		void PlacePromptGlyph(const PromptParts& parts, const GameAction action, const bool pad, const float centerX, const float centerY)
		{
			const GlyphInfo* info = FindGlyph(action);
			if (pad) {
				SetBox(parts.glyph, info != nullptr, centerX, centerY, GLYPH_SIZE, GLYPH_SIZE);
				Hide(parts.keycap);
				Hide(parts.keyText);
				if (info && parts.glyph) {
					if (auto* image = parts.glyph->GetComponent<aq::ui::UIImageComponent>()) {
						const float w = 1.0f / PAD_CELL_COUNT;
						image->uvRect = { w * static_cast<float>(info->padCell), 0.0f, w, 1.0f };
					}
				}
				return;
			}

			const float width = PromptGlyphWidth(action, false);
			Hide(parts.glyph);
			SetBox(parts.keycap, info != nullptr, centerX, centerY, width, GLYPH_SIZE);
			SetBox(parts.keyText, info != nullptr, centerX, centerY, width, GLYPH_SIZE);
			SetText(parts.keyText, info ? info->keyName : "");
		}


		void PlacePromptLabel(const PromptParts& parts, const char* label, const float left, const float centerY)
		{
			const float width = PromptLabelWidth(label);
			SetBox(parts.label, true, left + width * 0.5f, centerY, width, 50.0f);
			SetText(parts.label, label);
		}


		void HidePrompt(const PromptParts& parts)
		{
			Hide(parts.glyph);
			Hide(parts.keycap);
			Hide(parts.keyText);
			Hide(parts.label);
		}


		/************************************/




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
			hidden_   = false;
			Layout();
		}


		bool PromptedScreen::IsPromptFontReady()
		{
			const auto font = aq::ui::FontAssetCache::Get().Load(PROMPT_FONT_PATH);
			return font && font->IsCompleted() && font->GetFontAsset() != nullptr && font->GetFontAsset()->GetAtlasSRV() != nullptr;
		}


		void PromptedScreen::SetPromptsAlpha(const float alpha)
		{
			for (const PromptParts& parts : slots_) {
				for (aq::ui::UIObject* object : { parts.glyph, parts.keycap, parts.keyText, parts.label }) {
					if (!object) { continue; }
					if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) { transform->alpha = alpha; }
				}
			}
		}


		void PromptedScreen::OnPause()
		{
			hidden_ = true;
			Layout();
		}


		void PromptedScreen::OnResume()
		{
			hidden_ = false;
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

			// 右の項目から順に、右端から左へ詰めて置く
			float right = RIGHT_EDGE;
			for (int32_t i = PROMPT_MAX - 1; i >= 0; --i) {
				const PromptParts& parts = slots_[i];
				if (hidden_ || static_cast<uint32_t>(i) >= count_) {
					HidePrompt(parts);
					continue;
				}

				const PromptEntry& entry      = entries_[i];
				const float        labelWidth = PromptLabelWidth(entry.label);
				const float        glyphWidth = PromptGlyphWidth(entry.action, shownPad_);

				PlacePromptLabel(parts, entry.label, right - labelWidth, CENTER_Y);
				right -= labelWidth + PROMPT_LABEL_GAP;
				PlacePromptGlyph(parts, entry.action, shownPad_, right - glyphWidth * 0.5f, CENTER_Y);
				right -= glyphWidth + ENTRY_GAP;
			}
		}
	}
}
