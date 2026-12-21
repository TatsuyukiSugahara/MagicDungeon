#include "stdafx.h"
#include "MagicDungeonScreens.h"
#include "GameInput.h"
#include "UI/UIObject.h"
#include "UI/Component/UICanvasComponent.h"
#include "UI/Component/UICircleGaugeComponent.h"
#include "UI/Component/UIImageComponent.h"
#include "UI/Component/UINineSliceComponent.h"
#include "UI/Component/UITextComponent.h"
#include "UI/Component/UITransformComponent.h"
#include "UI/Component/UIWaveGaugeComponent.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace app
{
	namespace md
	{
		int32_t MagicIconIndex(const std::string& magicId)
		{
			// 並びは Tools/GenerateMagicIcons.py のアトラス(上段 左から、下段 左から)と同じ
			static const char* const IDS[] = { "FireBall", "WindCutter", "IceLance", "Thunder", "Holy", "DarkOrb" };
			for (int32_t i = 0; i < static_cast<int32_t>(sizeof(IDS) / sizeof(IDS[0])); ++i) {
				if (magicId == IDS[i]) { return i; }
			}
			return -1;
		}


		namespace
		{
			/** 遅れて減る分(11 §4.2): 下がってから動かし始めるまでの待ち [秒] と、下げる速さ [ゲージ全体に対する割合 / 秒] */
			static constexpr float GAUGE_TRAIL_WAIT_SECONDS = 0.5f;
			static constexpr float GAUGE_TRAIL_DROP_RATE    = 0.6f;

			/**
			 * 回復のなめらかさ(11 §4.2): 表示の値が本当の値へ近づく速さ [1 / 秒](差が毎秒 e^-速さ 倍に縮む)と、
			 * これより近づいたら合わせる差
			 */
			static constexpr float GAUGE_RISE_SPEED = 6.0f;
			static constexpr float GAUGE_RISE_SNAP  = 0.001f;

			/** 空のスロットの枠の色(選んでいない枠の color に掛ける。11 §4.4) */
			static const aq::math::Vector4 SLOT_EMPTY_COLOR = { 0.45f, 0.45f, 0.45f, 1.0f };

			/** MP が足りない魔法のスロット(11 §11.3): アイコンを灰色に寄せる。選んでいない丸の輪は属性色を暗く沈め
			 * (赤にすると炎の属性色と紛れる)、選択中の丸の輪は赤くする */
			static const aq::math::Vector4 SLOT_ICON_LACK_COLOR      = { 0.45f, 0.45f, 0.50f, 1.0f };
			static constexpr float SLOT_FRAME_LACK_RATE = 0.35f;
			static const aq::math::Vector4 SLOT_FRAME_SEL_LACK_COLOR = { 1.00f, 0.45f, 0.45f, 1.0f };

			/**
			 * 魔法ホイール(11 §15)。中心(キャンバスの中央からのずれ。y は下が正)と、スロットの中心が並ぶ円の半径 [px]。
			 * 輪の画像(md_wheel_ring.png。256 px で線の半径 116 px)は、線がスロットの中心を通る大きさで描く
			 */
			static constexpr float WHEEL_CENTER_X     = -775.0f;
			static constexpr float WHEEL_CENTER_Y     = 382.0f;
			static constexpr float WHEEL_RADIUS       = 118.0f;
			static constexpr float WHEEL_RING_SIZE    = WHEEL_RADIUS * 2.0f * 128.0f / 116.0f;

			/** スロットの丸の直径 [px]。上(選択中の位置)と、そこから 120 度離れた位置。間は角度で補間する */
			static constexpr float WHEEL_SLOT_SIZE_TOP  = 136.0f;
			static constexpr float WHEEL_SLOT_SIZE_SIDE = 100.0f;

			/** 丸の直径に対するアイコン・暗幕の大きさ(アイコンは地が透明で、絵はマスの中央寄り 0.88 倍に描いてあるので、四隅が丸の外へ出てもよい) */
			static constexpr float WHEEL_ICON_RATE = 0.80f;
			static constexpr float WHEEL_DIM_RATE  = 0.86f;

			/** キーボードの番号を置く向き(スロットの外向きから反時計回りに 55 度)と、丸の縁からの距離 [px] */
			static constexpr float WHEEL_KEY_TURN_DEG = -55.0f;
			static constexpr float WHEEL_KEY_GAP      = 8.0f;

			/** 回る速さ [1 / 秒](残りが毎秒 e^-速さ 倍に縮む)と、これより近づいたら合わせる差 [スロット] */
			static constexpr float WHEEL_TURN_SPEED = 12.0f;
			static constexpr float WHEEL_TURN_SNAP  = 0.002f;

			/** 選択中の後ろの光の直径 [px] と、明るさの揺れ(不透明度の中心・幅・速さ [ラジアン / 秒]) */
			static constexpr float WHEEL_GLOW_SIZE        = 210.0f;
			static constexpr float WHEEL_GLOW_ALPHA       = 0.40f;
			static constexpr float WHEEL_GLOW_ALPHA_SWING = 0.10f;
			static constexpr float WHEEL_GLOW_PULSE_SPEED = 3.0f;

			/** 選択中を指す三角と丸の上端の間 [px] */
			static constexpr float WHEEL_MARKER_GAP = 14.0f;

			/** 魔法のアイコンのアトラス(Tools/GenerateMagicIcons.py の md_icons.png)の列数と行数 */
			static constexpr int32_t ICON_ATLAS_COLS = 3;
			static constexpr int32_t ICON_ATLAS_ROWS = 2;

			/** ゲーム終了の確認のボタンの文字の色(選んでいない方は明るく、選択中は地が真鍮色なので暗くする。11 §6.2) */
			static const aq::math::Vector4 QUIT_TEXT_COLOR          = { 0.92f, 0.88f, 0.80f, 1.0f };
			static const aq::math::Vector4 QUIT_TEXT_SELECTED_COLOR = { 0.10f, 0.08f, 0.06f, 1.0f };

			/** タイトルの Dim の不透明度(11 §16.3): 3D があるとき・無いとき */
			static constexpr float TITLE_DIM_WITH_3D    = 0.0f;
			static constexpr float TITLE_DIM_WITHOUT_3D = 0.55f;

			/** タイトルの入り(11 §16.3): 暗転が明ける秒数、ロゴが出始めるまでの秒数・出きるまでの秒数・下からずれる量 [px] */
			static constexpr float TITLE_FADE_IN_SECONDS   = 0.8f;
			static constexpr float TITLE_LOGO_DELAY        = 0.3f;
			static constexpr float TITLE_LOGO_SECONDS      = 1.0f;
			static constexpr float TITLE_LOGO_RISE         = 12.0f;

			/** 「PRESS START」: 出始めてから出きるまでの秒数。文字は出たら消えず、後ろの帯の不透明度が下限〜上限を周期 [秒] で明滅する */
			static constexpr float TITLE_PRESS_APPEAR_SECONDS = 0.6f;
			static constexpr float TITLE_PRESS_BG_ALPHA_MIN   = 0.15f;
			static constexpr float TITLE_PRESS_BG_ALPHA_MAX   = 1.0f;
			static constexpr float TITLE_PRESS_PERIOD         = 2.4f;

			/** 開始の演出: 「PRESS START」を大きくする秒数・倍率と、暗転する秒数 */
			static constexpr float TITLE_START_PULSE_SECONDS = 0.15f;
			static constexpr float TITLE_START_PULSE_SCALE   = 1.05f;
			static constexpr float TITLE_START_FADE_SECONDS  = 0.45f;


			/** 割合を [0, 1] で求める。分母が 0 以下なら 0 */
			float Ratio(const int32_t value, const int32_t maxValue)
			{
				return (maxValue > 0) ? std::clamp(static_cast<float>(value) / static_cast<float>(maxValue), 0.0f, 1.0f) : 0.0f;
			}


			/** 要素を中心 (x, y)・一辺 size の正方形に置く(大きさが 0 以下なら大きさは変えない) */
			void PlaceSquare(aq::ui::UIObject* object, const float x, const float y, const float size)
			{
				if (!object) { return; }

				if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) {
					transform->localPosition = { x, y, 0.0f };
					if (size > 0.0f) { transform->sizeDelta = { size, size }; }
				}
			}


			/** 波ゲージに塗りの割合と時間を書く */
			void WriteWaveGauge(aq::ui::UIObject* object, const float fill, const float trail, const float time)
			{
				if (!object) { return; }

				if (auto* gauge = object->GetComponent<aq::ui::UIWaveGaugeComponent>()) {
					gauge->fillAmount  = fill;
					gauge->trailAmount = trail;
					gauge->time        = time;
				}
			}


			/** 画像の不透明度(color の a)を書く */
			void SetImageAlpha(aq::ui::UIObject* object, const float alpha)
			{
				if (!object) { return; }

				if (auto* image = object->GetComponent<aq::ui::UIImageComponent>()) { image->color.w = alpha; }
			}


			/** 0〜1 に収めた割合を、減速の曲線(1 − (1 − t)^3)へ直す */
			float EaseOut(const float t)
			{
				const float u = 1.0f - std::clamp(t, 0.0f, 1.0f);
				return 1.0f - u * u * u;
			}
		}


		/**
		 * タイトル画面
		 */
		void TitleScreen::OnEnter()
		{
			PromptedScreen::OnEnter();
			SetPrompts({ { GameAction::Confirm, "決定" } });

			dim_   = Resolve(FindHandle("Dim"));
			logo_  = Resolve(FindHandle("Logo"));
			press_ = Resolve(FindHandle("Press"));
			pressBg_ = Resolve(FindHandle("PressBg"));
			fade_  = Resolve(FindHandle("Fade"));

			logoBaseY_ = 0.0f;
			if (logo_) {
				if (auto* transform = logo_->GetComponent<aq::ui::UITransformComponent>()) { logoBaseY_ = transform->localPosition.y; }
			}

			ready_         = false;
			starting_      = false;
			startFinished_ = false;
			readyTime_     = 0.0f;
			startTime_     = 0.0f;

			// SetReady までは暗転したまま(11 §16.3)
			SetImageAlpha(dim_, TITLE_DIM_WITHOUT_3D);
			SetImageAlpha(logo_, 0.0f);
			SetImageAlpha(press_, 0.0f);
			SetImageAlpha(pressBg_, 0.0f);
			SetImageAlpha(fade_, 1.0f);
		}


		void TitleScreen::SetReady(const bool has3D)
		{
			if (ready_) { return; }

			ready_     = true;
			readyTime_ = 0.0f;
			SetImageAlpha(dim_, has3D ? TITLE_DIM_WITH_3D : TITLE_DIM_WITHOUT_3D);
		}


		void TitleScreen::BeginStart()
		{
			if (starting_) { return; }

			starting_  = true;
			startTime_ = 0.0f;
		}


		void TitleScreen::OnUpdate(const float dt)
		{
			PromptedScreen::OnUpdate(dt);

			if (!ready_) { return; }

			readyTime_ += dt;

			// 入り: 暗転が明け、ロゴが下から浮かぶ
			float fade = 1.0f - std::clamp(readyTime_ / TITLE_FADE_IN_SECONDS, 0.0f, 1.0f);

			const float logoRate = EaseOut((readyTime_ - TITLE_LOGO_DELAY) / TITLE_LOGO_SECONDS);
			SetImageAlpha(logo_, logoRate);
			if (logo_) {
				if (auto* transform = logo_->GetComponent<aq::ui::UITransformComponent>()) {
					transform->localPosition.y = logoBaseY_ + TITLE_LOGO_RISE * (1.0f - logoRate);
				}
			}

			// 「PRESS START」はロゴが出きってから出る。文字は消さず、後ろの帯がゆっくり明滅する(最初は濃い側から)
			const float pressTime = readyTime_ - (TITLE_LOGO_DELAY + TITLE_LOGO_SECONDS);
			float pressAlpha   = 0.0f;
			float pressBgAlpha = 0.0f;
			if (pressTime > 0.0f) {
				constexpr float TWO_PI = 6.28318531f;
				const float wave   = 0.5f + 0.5f * std::cos(TWO_PI * pressTime / TITLE_PRESS_PERIOD);
				const float appear = std::clamp(pressTime / TITLE_PRESS_APPEAR_SECONDS, 0.0f, 1.0f);
				pressAlpha   = appear;
				pressBgAlpha = appear * (TITLE_PRESS_BG_ALPHA_MIN + (TITLE_PRESS_BG_ALPHA_MAX - TITLE_PRESS_BG_ALPHA_MIN) * wave);
			}
			float pressScale = 1.0f;

			// 開始: 「PRESS START」を一瞬強め、暗転する
			if (starting_) {
				startTime_ += dt;
				pressAlpha   = 1.0f;
				pressBgAlpha = 1.0f;
				if (startTime_ < TITLE_START_PULSE_SECONDS) { pressScale = TITLE_START_PULSE_SCALE; }

				const float startFade = std::clamp(startTime_ / TITLE_START_FADE_SECONDS, 0.0f, 1.0f);
				fade = std::max(fade, startFade);
				if (startTime_ >= TITLE_START_FADE_SECONDS) { startFinished_ = true; }
			}

			SetImageAlpha(press_, pressAlpha);
			SetImageAlpha(pressBg_, pressBgAlpha);
			for (aq::ui::UIObject* object : { press_, pressBg_ }) {
				if (!object) { continue; }
				if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) { transform->localScale = { pressScale, pressScale }; }
			}
			SetImageAlpha(fade_, fade);
		}


		/************************************/


		/**
		 * ローディング画面
		 */
		void LoadingScreen::OnEnter()
		{
			static constexpr const char* HINTS[] = {
				"宝箱は、長押しで開く",
				"階段の近くで Space を押すと、次へ進める",
				"Tab で魔法メニューを開き、スロットの魔法を入れ替えられる",
				"魔法は MP を使う。MP は時間とともに回復する",
				"敵を倒して経験値を貯めると、レベルが上がる",
			};
			static uint32_t hintCounter = 0;

			spinner_ = Resolve(FindHandle("Spinner"));
			text_    = Resolve(FindHandle("LoadingText"));
			time_    = 0.0f;

			if (auto* hint = Resolve(FindHandle("Hint"))) {
				if (auto* text = hint->GetComponent<aq::ui::UITextComponent>()) {
					text->content = HINTS[hintCounter % (sizeof(HINTS) / sizeof(HINTS[0]))];
				}
			}
			++hintCounter;
		}


		void LoadingScreen::OnUpdate(const float dt)
		{
			time_ += dt;

			// リングは 1 周 1.2 秒で回す(円弧の始まりの角度をずらす)
			if (spinner_) {
				if (auto* gauge = spinner_->GetComponent<aq::ui::UICircleGaugeComponent>()) {
					gauge->startAngle = std::fmod(time_ / 1.2f, 1.0f) * 6.2831853f;
				}
			}

			// 「...」は 0.4 秒ごとに点が 1 つずつ増え、3 つのあと 0 に戻る。左揃えなので、文字の位置は動かない
			if (text_) {
				if (auto* text = text_->GetComponent<aq::ui::UITextComponent>()) {
					static constexpr const char* DOTS[] = { "", ".", "..", "..." };
					text->content = std::string("Now Loading") + DOTS[static_cast<uint32_t>(time_ / 0.4f) % 4];
				}
			}
		}


		/************************************/


		/**
		 * インゲームの画面
		 */
		void HudScreen::OnEnter()
		{
			levelText_   = Resolve(FindHandle("LevelText"));
			hpBarFill_   = Resolve(FindHandle("HpBarFill"));
			mpBarFill_   = Resolve(FindHandle("MpBarFill"));
			expBarFill_  = Resolve(FindHandle("ExpBarFill"));
			actionPrompt_.glyph   = Resolve(FindHandle("ActGlyph"));
			actionPrompt_.keycap  = Resolve(FindHandle("ActKeycap"));
			actionPrompt_.keyText = Resolve(FindHandle("ActKeyText"));
			actionPrompt_.label   = Resolve(FindHandle("ActLabel"));
			chestGaugeBack_ = Resolve(FindHandle("ChestGaugeBack"));
			chestGauge_     = Resolve(FindHandle("ChestGauge"));
			wheelRing_      = Resolve(FindHandle("WheelRing"));
			slotGlow_       = Resolve(FindHandle("SlotGlow"));
			wheelMarker_    = Resolve(FindHandle("WheelMarker"));
			wheel_          = 0.0f;
			wheelTarget_    = 0.0f;
			shownSelected_  = -1;
			shownLevel_  = -1;
			hpGauge_     = TrailGauge();
			mpGauge_     = TrailGauge();
			expGauge_    = TrailGauge();
			hasStatus_   = false;
			gaugeTime_   = 0.0f;

			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				const std::string index = std::to_string(i);
				slotFrames_[i]    = Resolve(FindHandle("SlotFrame" + index));
				slotFrameSels_[i] = Resolve(FindHandle("SlotFrameSel" + index));
				slotIcons_[i]     = Resolve(FindHandle("SlotIcon" + index));
				slotEmpties_[i]   = Resolve(FindHandle("SlotEmpty" + index));
				slotKeys_[i]      = Resolve(FindHandle("SlotKey" + index));
				slotDims_[i]      = Resolve(FindHandle("SlotDim" + index));
				slotCooldowns_[i] = Resolve(FindHandle("SlotCool" + index));
				shownSlotIcons_[i] = -2;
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
			SetActionPrompt(false, 0.0f, 0.0f, GameAction::Confirm, "");
			SetChestGauge(false, 0.0f, 0.0f, 0.0f);

			// JSON では全部が輪の中心にあるので、最初の SetSlots を待たずに並べる(待つ間、番号と「+」が重なって見えるため)。
			LayoutWheel();
		}


		void HudScreen::SetHud(const HudStatus& status)
		{
			// レベル(数字だけ)
			if (status.level != shownLevel_ && levelText_) {
				if (auto* text = levelText_->GetComponent<aq::ui::UITextComponent>()) {
					text->content = std::to_string(status.level);
				}
				shownLevel_ = status.level;
			}

			// 割合。経験値は今のレベルの必要量に対する割合で、最大レベルは満タン。
			const float hpFill  = Ratio(status.hp, status.maxHp);
			// MP は自然回復の端数も足す(1 ずつ増えるたびに表示が止まって見えないように。11 §4.2)。満タンなら端数は足さない。
			const float mpCarry = (status.mp < status.maxMp) ? std::clamp(status.mpCarry, 0.0f, 1.0f) : 0.0f;
			const float mpFill  = (status.maxMp > 0)
			                    ? std::clamp((static_cast<float>(status.mp) + mpCarry) / static_cast<float>(status.maxMp), 0.0f, 1.0f)
			                    : 0.0f;
			const float expFill = (status.nextExp <= 0) ? 1.0f : Ratio(status.exp, status.nextExp);

			// 遅れて減る分と回復のなめらかさ(11 §4.2)。最初は表示 = 本当の値(0 から伸びて見えないように)。
			// 下がったら表示をすぐ下げて待ちを始め直す(trail は残す)。上がったら Tick で表示をなめらかに近づける。
			TrailGauge* gauges[3] = { &hpGauge_, &mpGauge_, &expGauge_ };
			const float targets[3] = { hpFill, mpFill, expFill };
			for (int32_t i = 0; i < 3; ++i) {
				TrailGauge& gauge = *gauges[i];
				gauge.target = targets[i];
				if (!hasStatus_) {
					gauge.fill  = gauge.target;
					gauge.trail = gauge.target;
					gauge.wait  = 0.0f;
				} else if (gauge.target < gauge.fill) {
					gauge.fill = gauge.target;
					gauge.wait = GAUGE_TRAIL_WAIT_SECONDS;
				}
				gauge.trail = std::max(gauge.trail, gauge.fill);
			}
			hasStatus_ = true;
		}


		void HudScreen::Tick(const float dt)
		{
			gaugeTime_ += dt;

			// 回復: 表示を本当の値へ指数的に近づける(十分近づいたら合わせる)。
			const float rise = 1.0f - std::exp(-GAUGE_RISE_SPEED * dt);
			TrailGauge* all[3] = { &hpGauge_, &mpGauge_, &expGauge_ };
			for (TrailGauge* gauge : all) {
				if (gauge->fill < gauge->target) {
					gauge->fill += (gauge->target - gauge->fill) * rise;
					if (gauge->target - gauge->fill < GAUGE_RISE_SNAP) { gauge->fill = gauge->target; }
				}
			}

			// 遅れて減る分(HP・MP): 待ちを消費してから、残りの時間で表示の値まで下げる。
			TrailGauge* gauges[2] = { &hpGauge_, &mpGauge_ };
			for (TrailGauge* gauge : gauges) {
				float remaining = dt;
				if (gauge->wait > 0.0f) {
					const float used = std::min(gauge->wait, remaining);
					gauge->wait -= used;
					remaining   -= used;
				}
				if (remaining > 0.0f && gauge->trail > gauge->fill) {
					gauge->trail = std::max(gauge->fill, gauge->trail - GAUGE_TRAIL_DROP_RATE * remaining);
				}
				gauge->trail = std::max(gauge->trail, gauge->fill);
			}

			// 魔法ホイール: 回る先へ指数的に近づける(11 §15)。
			if (wheel_ != wheelTarget_) {
				wheel_ += (wheelTarget_ - wheel_) * (1.0f - std::exp(-WHEEL_TURN_SPEED * dt));
				if (std::fabs(wheelTarget_ - wheel_) < WHEEL_TURN_SNAP) { wheel_ = wheelTarget_; }
			}

			WriteWaveGauge(hpBarFill_, hpGauge_.fill, hpGauge_.trail, gaugeTime_);
			WriteWaveGauge(mpBarFill_, mpGauge_.fill, mpGauge_.trail, gaugeTime_);
			WriteWaveGauge(expBarFill_, expGauge_.fill, expGauge_.fill, gaugeTime_);   // 経験値は遅れて減る分を持たない
		}


		void HudScreen::SetSlots(const HudSlot* slots, const int32_t selectedSlot)
		{
			if (slots == nullptr) { return; }

			// 回る先: 最初は合わせる。1 つ先へ進んだら +1、1 つ戻ったら -1(3 つなので、どの選び方でも近い向きへ 120 度回る)。
			if (selectedSlot >= 0 && selectedSlot < HUD_SLOT_COUNT && selectedSlot != shownSelected_) {
				if (shownSelected_ < 0) {
					wheelTarget_ = static_cast<float>(selectedSlot);
					wheel_       = wheelTarget_;
				} else {
					const int32_t step = (selectedSlot - shownSelected_ + HUD_SLOT_COUNT) % HUD_SLOT_COUNT;
					wheelTarget_ += (step * 2 <= HUD_SLOT_COUNT) ? static_cast<float>(step) : static_cast<float>(step - HUD_SLOT_COUNT);
				}
				shownSelected_ = selectedSlot;
				// 回り具合が大きくなりすぎないよう、1 周ぶん(スロット数)ずつ戻す(見た目は変わらない)。
				const float turns = std::floor(wheelTarget_ / static_cast<float>(HUD_SLOT_COUNT)) * static_cast<float>(HUD_SLOT_COUNT);
				wheelTarget_ -= turns;
				wheel_       -= turns;
			}

			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				const HudSlot& slot     = slots[i];
				const bool     selected = (i == selectedSlot);
				const bool     cooling  = slot.hasMagic && slot.cooldown > 0.0f;

				// 丸: 選んでいない丸(属性色を掛ける。空は灰)と選択中の丸(真鍮の輪)を active で出し分ける(11 §15)。
				if (slotFrames_[i]) {
					if (auto* transform = slotFrames_[i]->GetComponent<aq::ui::UITransformComponent>()) {
						transform->active = !selected;
					}
					if (auto* image = slotFrames_[i]->GetComponent<aq::ui::UIImageComponent>()) {
						aq::math::Vector4 color = !slot.hasMagic ? SLOT_EMPTY_COLOR
						                        : slot.lackMp    ? slot.color * SLOT_FRAME_LACK_RATE
						                                         : slot.color;
						color.w      = 1.0f;
						image->color = color;
					}
				}
				if (slotFrameSels_[i]) {
					if (auto* transform = slotFrameSels_[i]->GetComponent<aq::ui::UITransformComponent>()) {
						transform->active = selected;
					}
					if (auto* image = slotFrameSels_[i]->GetComponent<aq::ui::UIImageComponent>()) {
						image->color = (slot.hasMagic && slot.lackMp) ? SLOT_FRAME_SEL_LACK_COLOR : aq::math::Vector4(1.0f, 1.0f, 1.0f, 1.0f);
					}
				}

				// アイコン(アトラスの uvRect を切り替える。MP が足りなければ灰色に寄せる)と、空のスロットの「+」。
				const bool showIcon = slot.hasMagic && slot.iconIndex >= 0 && slot.iconIndex < ICON_ATLAS_COLS * ICON_ATLAS_ROWS;
				if (slotIcons_[i]) {
					if (auto* transform = slotIcons_[i]->GetComponent<aq::ui::UITransformComponent>()) {
						transform->active = showIcon;
					}
					if (auto* image = slotIcons_[i]->GetComponent<aq::ui::UIImageComponent>()) {
						if (showIcon && shownSlotIcons_[i] != slot.iconIndex) {
							const float w = 1.0f / static_cast<float>(ICON_ATLAS_COLS);
							const float h = 1.0f / static_cast<float>(ICON_ATLAS_ROWS);
							image->uvRect = { w * static_cast<float>(slot.iconIndex % ICON_ATLAS_COLS),
							                  h * static_cast<float>(slot.iconIndex / ICON_ATLAS_COLS), w, h };
						}
						image->color = slot.lackMp ? SLOT_ICON_LACK_COLOR : aq::math::Vector4(1.0f, 1.0f, 1.0f, 1.0f);
					}
					shownSlotIcons_[i] = showIcon ? slot.iconIndex : -1;
				}
				if (slotEmpties_[i]) {
					if (auto* transform = slotEmpties_[i]->GetComponent<aq::ui::UITransformComponent>()) {
						transform->active = !showIcon;
					}
				}

				// 再使用待ち: 暗幕と残り秒数(小数 1 桁。0.0 と出さないよう 0.1 秒単位で切り上げる)。
				if (slotDims_[i]) {
					if (auto* transform = slotDims_[i]->GetComponent<aq::ui::UITransformComponent>()) {
						transform->active = cooling;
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

			LayoutWheel();
		}


		void HudScreen::LayoutWheel()
		{
			constexpr float PI       = 3.14159265f;
			constexpr float STEP_RAD = 2.0f * PI / static_cast<float>(HUD_SLOT_COUNT);
			const bool      showKeys = !GameInput::Get().IsPadLastUsed();   // 番号はキーボードの 1〜3。パッドでは出さない

			// 輪は回り具合に合わせて回す(画面の y が下向きなので、正の角度は時計回り)。
			if (wheelRing_) {
				PlaceSquare(wheelRing_, WHEEL_CENTER_X, WHEEL_CENTER_Y, WHEEL_RING_SIZE);
				if (auto* transform = wheelRing_->GetComponent<aq::ui::UITransformComponent>()) {
					transform->rotation = -wheel_ * 360.0f / static_cast<float>(HUD_SLOT_COUNT);
				}
			}

			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				// 上(-90 度)からの角度。スロット wheel_ が上に来る。
				const float offset = (static_cast<float>(i) - wheel_) * STEP_RAD;
				const float angle  = -0.5f * PI + offset;
				const float x      = WHEEL_CENTER_X + std::cos(angle) * WHEEL_RADIUS;
				const float y      = WHEEL_CENTER_Y + std::sin(angle) * WHEEL_RADIUS;

				// 上からのずれ(-π〜π)が小さいほど大きく。120 度で横の大きさ(なめらかに補間)。
				const float wrapped = std::remainder(offset, 2.0f * PI);
				float       k       = std::clamp(1.0f - std::fabs(wrapped) / STEP_RAD, 0.0f, 1.0f);
				k                   = k * k * (3.0f - 2.0f * k);
				const float size    = WHEEL_SLOT_SIZE_SIDE + (WHEEL_SLOT_SIZE_TOP - WHEEL_SLOT_SIZE_SIDE) * k;

				PlaceSquare(slotFrames_[i], x, y, size);
				PlaceSquare(slotFrameSels_[i], x, y, size);
				PlaceSquare(slotIcons_[i], x, y, size * WHEEL_ICON_RATE);
				PlaceSquare(slotDims_[i], x, y, size * WHEEL_DIM_RATE);
				PlaceSquare(slotEmpties_[i], x, y, 0.0f);
				PlaceSquare(slotCooldowns_[i], x, y, 0.0f);

				if (slotKeys_[i]) {
					const float keyAngle = angle + WHEEL_KEY_TURN_DEG * PI / 180.0f;
					const float keyDist  = size * 0.5f + WHEEL_KEY_GAP;
					PlaceSquare(slotKeys_[i], x + std::cos(keyAngle) * keyDist, y + std::sin(keyAngle) * keyDist, 0.0f);
					if (auto* transform = slotKeys_[i]->GetComponent<aq::ui::UITransformComponent>()) {
						transform->active = showKeys;
					}
				}
			}

			// 選択中の位置(上)の光と三角は動かさない。光はゆっくり明滅させる。
			const float topY = WHEEL_CENTER_Y - WHEEL_RADIUS;
			PlaceSquare(slotGlow_, WHEEL_CENTER_X, topY, WHEEL_GLOW_SIZE);
			if (slotGlow_) {
				if (auto* image = slotGlow_->GetComponent<aq::ui::UIImageComponent>()) {
					image->color.w = WHEEL_GLOW_ALPHA + WHEEL_GLOW_ALPHA_SWING * std::sin(gaugeTime_ * WHEEL_GLOW_PULSE_SPEED);
				}
			}
			if (wheelMarker_) {
				if (auto* transform = wheelMarker_->GetComponent<aq::ui::UITransformComponent>()) {
					transform->localPosition = { WHEEL_CENTER_X, topY - WHEEL_SLOT_SIZE_TOP * 0.5f - WHEEL_MARKER_GAP - transform->sizeDelta.y * 0.5f, 0.0f };
				}
			}
		}


		void HudScreen::SetActionPrompt(const bool visible, const float u, const float v, const GameAction action, const char* label)
		{
			if (!visible) {
				HidePrompt(actionPrompt_);
				return;
			}

			// 要素は画面の中央を基点にしている(SetFloatingTexts と同じ)ので、中央からのずれで置く。
			const bool  pad = GameInput::Get().IsPadLastUsed();
			const float x   = (u - 0.5f) * canvasSize_.x;
			const float y   = (v - 0.5f) * canvasSize_.y;
			PlacePromptGlyph(actionPrompt_, action, pad, x, y);
			// 動作名は、宝箱の長押しゲージの輪(絵より片側 14 px 大きい)にかからない位置から置く。
			PlacePromptLabel(actionPrompt_, label, x + PromptGlyphWidth(action, pad) * 0.5f + 14.0f + PROMPT_LABEL_GAP, y);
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
			// 輪は操作ガイドのボタンの絵(丸ボタンかキーキャップ)を囲む大きさにする(11 §14)。
			const float glyphWidth = PromptGlyphWidth(GameAction::OpenChest, GameInput::Get().IsPadLastUsed());
			const float ringSize   = (glyphWidth + 28.0f > 84.0f) ? glyphWidth + 28.0f : 84.0f;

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
				transform->sizeDelta       = { ringSize, ringSize };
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
			PromptedScreen::OnEnter();
			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				const std::string index = std::to_string(i);
				slotFrames_[i]    = Resolve(FindHandle("SlotFrame" + index));
				slotFrameSels_[i] = Resolve(FindHandle("SlotFrameSel" + index));
				slotIcons_[i]     = Resolve(FindHandle("SlotIcon" + index));
				slotEmpties_[i]   = Resolve(FindHandle("SlotEmpty" + index));
				shownSlotIcons_[i] = -2;
			}
			for (int32_t i = 0; i < MAGIC_MENU_OWNED_COUNT; ++i) {
				const std::string index = std::to_string(i);
				ownedFrames_[i]    = Resolve(FindHandle("OwnedFrame" + index));
				ownedFrameSels_[i] = Resolve(FindHandle("OwnedFrameSel" + index));
				ownedIcons_[i]     = Resolve(FindHandle("OwnedIcon" + index));
				ownedBadges_[i]    = Resolve(FindHandle("OwnedBadge" + index));
				shownOwnedIcons_[i] = -2;
				shownOwnedSlots_[i] = 0;
			}
			detailName_ = Resolve(FindHandle("DetailName"));
			detailInfo_ = Resolve(FindHandle("DetailInfo"));
			shownDetailName_.clear();
			shownDetailInfo_.clear();
		}


		namespace
		{
			/** 要素の表示を切り替える */
			void SetObjectActive(aq::ui::UIObject* object, const bool active)
			{
				if (!object) { return; }
				if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) { transform->active = active; }
			}

			/** 枠(nineSlice)の色を書く */
			void SetFrameColor(aq::ui::UIObject* object, const aq::math::Vector4& color)
			{
				if (!object) { return; }
				if (auto* nineSlice = object->GetComponent<aq::ui::UINineSliceComponent>()) { nineSlice->color = color; }
			}

			/** アイコンの画像の切り出し(アトラスの番号)を書く。番号が範囲外なら隠す。shown は出している番号(変わったときだけ書く) */
			void SetIcon(aq::ui::UIObject* object, int32_t& shown, const int32_t iconIndex)
			{
				const bool show = (iconIndex >= 0 && iconIndex < ICON_ATLAS_COLS * ICON_ATLAS_ROWS);
				SetObjectActive(object, show);
				if (!show) { shown = -1; return; }
				if (shown == iconIndex || !object) { return; }
				if (auto* image = object->GetComponent<aq::ui::UIImageComponent>()) {
					const float w = 1.0f / static_cast<float>(ICON_ATLAS_COLS);
					const float h = 1.0f / static_cast<float>(ICON_ATLAS_ROWS);
					image->uvRect = { w * static_cast<float>(iconIndex % ICON_ATLAS_COLS), h * static_cast<float>(iconIndex / ICON_ATLAS_COLS), w, h };
				}
				shown = iconIndex;
			}

			/** 文字を書く(変わったときだけ) */
			void SetText(aq::ui::UIObject* object, std::string& shown, const std::string& content, const aq::math::Vector4* color)
			{
				if (!object) { return; }
				auto* text = object->GetComponent<aq::ui::UITextComponent>();
				if (!text) { return; }
				if (shown != content) {
					text->content = content;
					shown         = content;
				}
				if (color) { text->color = *color; }
			}

			/** 操作中でない欄のカーソルの枠の色(暗くする) */
			static const aq::math::Vector4 MENU_FRAME_SEL_DIM_COLOR = { 0.65f, 0.65f, 0.65f, 1.0f };
			static const aq::math::Vector4 MENU_FRAME_SEL_COLOR     = { 1.0f, 1.0f, 1.0f, 1.0f };
		}


		void MagicMenuScreen::SetView(const MagicMenuView& view)
		{
			const bool slotsFocused = (view.focus == MAGIC_MENU_FOCUS_SLOTS);

			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				const bool selected = (i == view.slotCursor);   // スロット欄のカーソルは操作中でなくても出す
				SetObjectActive(slotFrames_[i], !selected);
				SetObjectActive(slotFrameSels_[i], selected);
				SetFrameColor(slotFrameSels_[i], slotsFocused ? MENU_FRAME_SEL_COLOR : MENU_FRAME_SEL_DIM_COLOR);
				SetIcon(slotIcons_[i], shownSlotIcons_[i], view.slotIcons[i]);
				SetObjectActive(slotEmpties_[i], view.slotIcons[i] < 0);
			}

			for (int32_t i = 0; i < MAGIC_MENU_OWNED_COUNT; ++i) {
				const bool valid    = (i < view.ownedCount);
				const bool selected = valid && !slotsFocused && (i == view.ownedCursor);
				SetObjectActive(ownedFrames_[i], valid && !selected);
				SetObjectActive(ownedFrameSels_[i], selected);
				SetIcon(ownedIcons_[i], shownOwnedIcons_[i], valid ? view.ownedIcons[i] : -1);

				// 入っているスロットの番号(未装備は出さない)
				const uint8_t slotNumber = valid ? view.ownedSlots[i] : 0;
				SetObjectActive(ownedBadges_[i], slotNumber > 0);
				if (slotNumber > 0 && shownOwnedSlots_[i] != slotNumber && ownedBadges_[i]) {
					if (auto* text = ownedBadges_[i]->GetComponent<aq::ui::UITextComponent>()) {
						text->content = std::to_string(slotNumber);
					}
				}
				shownOwnedSlots_[i] = slotNumber;
			}

			// 詳細: カーソルの魔法 1 つだけ文字で出す(11 §11.4)。
			const aq::math::Vector4 infoColor = { 0.85f, 0.85f, 0.80f, 1.0f };
			SetText(detailName_, shownDetailName_, view.detailName, &view.detailColor);
			SetText(detailInfo_, shownDetailInfo_, view.detailInfo, &infoColor);

			// 操作ガイド(11 §13)。スロット欄は決定・外す・閉じる、所持魔法欄はセット・戻る
			if (slotsFocused) {
				SetPrompts({ { GameAction::Confirm, "決定" }, { GameAction::Attack, "外す" }, { GameAction::MagicMenu, "閉じる" } });
			} else {
				SetPrompts({ { GameAction::Confirm, "セット" }, { GameAction::MagicMenu, "戻る" } });
			}
		}


		/************************************/




		/**
		 * ゲーム終了の確認
		 */
		void QuitConfirmScreen::OnEnter()
		{
			PromptedScreen::OnEnter();
			SetPrompts({ { GameAction::Confirm, "決定" }, { GameAction::Menu, "戻る" } });

			backs_[QUIT_CURSOR_YES]    = Resolve(FindHandle("YesBack"));
			backSels_[QUIT_CURSOR_YES] = Resolve(FindHandle("YesBackSel"));
			texts_[QUIT_CURSOR_YES]    = Resolve(FindHandle("YesText"));
			backs_[QUIT_CURSOR_NO]     = Resolve(FindHandle("NoBack"));
			backSels_[QUIT_CURSOR_NO]  = Resolve(FindHandle("NoBackSel"));
			texts_[QUIT_CURSOR_NO]     = Resolve(FindHandle("NoText"));

			// 最初は「いいえ」(誤って終了しないため。11 §6.1)。
			SetCursor(QUIT_CURSOR_NO);
		}


		void QuitConfirmScreen::SetCursor(const int32_t index)
		{
			for (int32_t i = 0; i < QUIT_CURSOR_COUNT; ++i) {
				const bool selected = (i == index);

				if (backs_[i]) {
					if (auto* transform = backs_[i]->GetComponent<aq::ui::UITransformComponent>()) { transform->active = !selected; }
				}
				if (backSels_[i]) {
					if (auto* transform = backSels_[i]->GetComponent<aq::ui::UITransformComponent>()) { transform->active = selected; }
				}
				if (texts_[i]) {
					if (auto* text = texts_[i]->GetComponent<aq::ui::UITextComponent>()) {
						text->color = selected ? QUIT_TEXT_SELECTED_COLOR : QUIT_TEXT_COLOR;
					}
				}
			}
		}


		/************************************/




		/**
		 * クリアとゲームオーバー共通のメニュー画面
		 */
		void ResultMenuScreen::OnEnter()
		{
			PromptedScreen::OnEnter();
			SetPrompts({ { GameAction::Confirm, "決定" } });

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
