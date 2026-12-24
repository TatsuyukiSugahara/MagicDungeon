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
		aq::math::Vector4 MagicIconColor(const int32_t iconIndex)
		{
			// 並びはアトラスの列(属性。MagicTable.h の MAGIC_ATTRIBUTES)と同じ。Tools/GenerateMagicIcons.py の光の色を、暗い背景で文字が読めるよう白へ寄せた
			static const aq::math::Vector4 COLORS[] = {
				{ 1.00f, 0.62f, 0.30f, 1.0f },   // FireBall
				{ 0.50f, 0.95f, 0.72f, 1.0f },   // WindCutter
				{ 0.52f, 0.78f, 1.00f, 1.0f },   // IceLance
				{ 1.00f, 0.84f, 0.38f, 1.0f },   // Thunder
				{ 1.00f, 0.92f, 0.70f, 1.0f },   // Holy
				{ 0.78f, 0.60f, 1.00f, 1.0f },   // DarkOrb
			};
			if (iconIndex < 0) { return { 1.0f, 1.0f, 1.0f, 1.0f }; }
			return COLORS[iconIndex % static_cast<int32_t>(sizeof(COLORS) / sizeof(COLORS[0]))];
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

			/** 丸の直径に対するアイコン・暗幕の大きさ(絵の丸は画像の 0.84 倍で、縁が輪に重なる。極大魔法の棘は輪の外へ出る。11 §19) */
			static constexpr float WHEEL_ICON_RATE = 1.12f;
			static constexpr float WHEEL_DIM_RATE  = 0.86f;

			/** 再使用待ちの弧の大きさ(丸の直径に対する倍率。輪の内側に沿わせる) */
			static constexpr float WHEEL_ARC_RATE  = 0.88f;

			/** キーボードの番号を置く向き(スロットの外向きから反時計回りに 55 度)と、丸の縁からの距離 [px] */
			static constexpr float WHEEL_KEY_TURN_DEG = -55.0f;
			static constexpr float WHEEL_KEY_GAP      = 8.0f;

			/** 回る速さ [1 / 秒](残りが毎秒 e^-速さ 倍に縮む)と、これより近づいたら合わせる差 [スロット] */
			static constexpr float WHEEL_TURN_SPEED = 12.0f;
			static constexpr float WHEEL_TURN_SNAP  = 0.002f;

			/** 選択中の後ろの光の直径 [px] と、明るさの揺れ(不透明度の中心・幅・速さ [ラジアン / 秒]) */
			static constexpr float WHEEL_GLOW_SIZE        = 210.0f;
			static constexpr float WHEEL_GLOW_ALPHA       = 0.28f;
			static constexpr float WHEEL_GLOW_ALPHA_SWING = 0.06f;
			static constexpr float WHEEL_GLOW_PULSE_SPEED = 3.0f;

			/** 選択中を指す三角と丸の上端の間 [px] */
			static constexpr float WHEEL_MARKER_GAP = 14.0f;

			/** 入り: 左上の表示がずれる量 [px]・段ごとの遅れ・1 段の秒数、ホイールの秒数・始めの大きさ(11 §18.3) */
			static constexpr float HUD_ENTER_SLIDE         = 40.0f;
			static constexpr float HUD_ENTER_FADE_SECONDS  = 0.40f;       // 暗転が明ける秒数
			static constexpr float HUD_ENTER_DELAY         = 0.20f;       // 明けかけてから HUD を出す
			static constexpr float HUD_ENTER_MAX_DT        = 1.0f / 30.0f;   // 読み込み直後の長い 1 フレームで動きが飛ばないように
			static constexpr float HUD_ENTER_STAGGER       = 0.05f;
			static constexpr float HUD_ENTER_SECONDS       = 0.30f;
			static constexpr float HUD_ENTER_WHEEL_SECONDS = 0.30f;
			static constexpr float HUD_ENTER_WHEEL_SCALE   = 0.90f;

			/** スロットの反応: 秒数と、大きさの変化(丸の倍率)・ずれ [px] */
			static constexpr float SLOT_SELECT_DELAY   = 0.08f;   // 丸が上に近づいてから弾むように遅らせる
			static constexpr float SLOT_SELECT_SECONDS = 0.20f;
			static constexpr float SLOT_SELECT_POP     = 0.08f;
			static constexpr float SLOT_SELECT_NOD     = 6.0f;
			static constexpr float SLOT_CAST_SECONDS   = 0.18f;
			static constexpr float SLOT_CAST_PRESS     = 0.08f;
			static constexpr float SLOT_READY_SECONDS  = 0.25f;
			static constexpr float SLOT_READY_POP      = 0.06f;
			static constexpr float SLOT_DENY_SECONDS   = 0.30f;
			static constexpr float SLOT_DENY_SHIFT     = 10.0f;
			static constexpr float SLOT_DENY_CYCLES    = 3.0f;

			/** 広がる輪: 撃ったとき・待ちが終わったときの、消えるときの大きさ(丸の倍率)・秒数・濃さ */
			static constexpr float BURST_CAST_SCALE    = 1.28f;
			static constexpr float BURST_CAST_SECONDS  = 0.22f;
			static constexpr float BURST_CAST_ALPHA    = 0.90f;
			static constexpr float BURST_READY_SCALE   = 1.18f;
			static constexpr float BURST_READY_SECONDS = 0.25f;
			static constexpr float BURST_READY_ALPHA   = 0.60f;

			/** md_burst_ring.png は 128 px で輪の半径 60 px。輪が丸の縁(半径 = 直径の 0.48)に重なる大きさにする倍率 */
			static constexpr float BURST_IMAGE_RATE = 0.97f * 64.0f / 60.0f;

			/** HP ゲージの反応: 揺れる秒数・幅 [px]・往復の回数、筋を明るくする強さ、脈打つ割合・周期 [秒]・強さの幅 */
			static constexpr float HP_HIT_SECONDS   = 0.25f;
			static constexpr float HP_HIT_SHIFT     = 4.0f;
			static constexpr float HP_HIT_CYCLES    = 2.5f;
			static constexpr float HP_HIT_GLOW      = 1.0f;
			static constexpr float HP_LOW_RATE      = 0.25f;
			static constexpr float HP_LOW_PERIOD    = 1.0f;
			static constexpr float HP_LOW_GLOW_MIN  = 0.45f;
			static constexpr float HP_LOW_GLOW_MAX  = 1.60f;

			/** レベルが上がったとき: 秒数、数字の大きさの増し分、金の色、縦線の長さ [px] と伸びる量 */
			static constexpr float LEVEL_UP_SECONDS   = 0.90f;
			static constexpr float LEVEL_UP_POP       = 0.40f;
			static const aq::math::Vector4 LEVEL_UP_COLOR = { 1.0f, 0.80f, 0.35f, 1.0f };
			static constexpr float LEVEL_LINE_LENGTH  = 64.0f;
			static constexpr float LEVEL_LINE_STRETCH = 32.0f;

			/**
			 * 魔法の獲得(11 §18.4)。時刻は演出の始まりからの秒数。
			 * 位置はキャンバスの中央からのずれ [px]
			 */
			static constexpr float ACQUIRE_ICON_Y        = -264.0f;
			static constexpr float ACQUIRE_ICON_SIZE     = 156.0f;
			static constexpr float ACQUIRE_ICON_SECONDS  = 0.35f;   // 弾んで出る秒数
			static constexpr float ACQUIRE_ICON_FROM     = 0.35f;   // 始めの大きさ(倍率)
			static constexpr float ACQUIRE_ICON_DRIFT    = 0.05f;   // 見せている間にゆっくり大きくなる量(倍率)
			static constexpr float ACQUIRE_BAND_SECONDS  = 0.28f;
			static constexpr float ACQUIRE_BAND_FROM     = 0.25f;   // 帯の始めの幅(倍率)
			static constexpr float ACQUIRE_BAND_ALPHA    = 0.90f;
			static constexpr float ACQUIRE_RING_DELAY    = 0.05f;
			static constexpr float ACQUIRE_RING_SECONDS  = 0.32f;
			static constexpr float ACQUIRE_RING_FROM     = 0.80f;   // アイコンに対する倍率
			static constexpr float ACQUIRE_RING_TO       = 1.75f;
			static constexpr float ACQUIRE_NAME_DELAY    = 0.26f;
			static constexpr float ACQUIRE_SUB_DELAY     = 0.34f;
			static constexpr float ACQUIRE_TEXT_SECONDS  = 0.25f;
			static constexpr float ACQUIRE_TEXT_SLIDE    = 20.0f;
			static constexpr float ACQUIRE_FLY_START     = 1.50f;
			static constexpr float ACQUIRE_FLY_SECONDS   = 0.45f;
			static constexpr float ACQUIRE_FLY_ARC       = 150.0f;  // 弧のふくらみ(上向き)
			static constexpr float ACQUIRE_FULL_HOLD     = 2.20f;   // 空きが無いとき、消え始めるまで
			static constexpr float ACQUIRE_OUT_SECONDS   = 0.25f;
			static constexpr float ACQUIRE_TRAIL_STEP    = 0.007f;  // 残像 1 つの遅れ [秒]
			static constexpr float ACQUIRE_TRAIL_ALPHA   = 0.26f;
			static constexpr float ARRIVE_SECONDS        = 0.32f;
			static constexpr float ARRIVE_POP            = 0.22f;
			static constexpr float ARRIVE_BURST_SCALE    = 1.90f;
			static constexpr float ARRIVE_BURST_SECONDS  = 0.45f;

			/** 魔法メニュー(11 §18.5): 出入りの秒数とずれ [px]、カーソルの速さ [1 / 秒]・丸に対する大きさ・光の大きさ */
			static constexpr float MENU_DIM_SECONDS     = 0.10f;    // 暗幕。先に暗くして、後ろの HUD と重なって見えないようにする
			static constexpr float MENU_OPEN_DELAY      = 0.05f;
			static constexpr float MENU_OPEN_SECONDS    = 0.15f;
			static constexpr float MENU_DETAIL_OPEN_DELAY = 0.10f;  // 右の詳細は、左の列より少し遅れて出る
			static constexpr float MENU_OPEN_SLIDE      = 20.0f;
			static constexpr float MENU_CLOSE_SECONDS   = 0.09f;
			static constexpr float MENU_CLOSE_SLIDE     = 10.0f;
			static constexpr float MENU_CURSOR_SPEED    = 24.0f;
			static constexpr float MENU_CURSOR_RATE     = 1.12f;
			static constexpr float MENU_GLOW_RATE       = 210.0f / 136.0f;
			static constexpr float MENU_TARGET_RATE     = 1.20f;
			static constexpr float MENU_ICON_RATE       = 1.12f;    // 丸に対するアイコンの大きさ(絵の丸は画像の 0.84 倍で、極大魔法の棘が輪の外へ出る。11 §19)
			static constexpr float MENU_ICON_SELECTED   = 1.10f;    // カーソルのあるアイコンの倍率
			static constexpr float MENU_TARGET_SPEED    = 16.0f;

			/** 詳細が替わったとき: 秒数、文字のずれ [px]、行ごとの遅れ、アイコンの始めの大きさ */
			static constexpr float MENU_DETAIL_SECONDS  = 0.16f;
			static constexpr float MENU_DETAIL_SLIDE    = 16.0f;
			static constexpr float MENU_DETAIL_STAGGER  = 0.02f;
			static constexpr float MENU_DETAIL_ICON     = 0.90f;

			/** セット・外す: 飛ぶ秒数・弧のふくらみ [px]、着いた丸の弾み、外したアイコンが縮む秒数 */
			static constexpr float MENU_ASSIGN_SECONDS  = 0.18f;
			static constexpr float MENU_ASSIGN_ARC      = 24.0f;
			static constexpr float MENU_POP_SECONDS     = 0.24f;
			static constexpr float MENU_POP             = 0.10f;
			static constexpr float MENU_CLEAR_SECONDS   = 0.16f;
			static constexpr float MENU_CURSOR_HIDE     = 0.06f;    // セットしている間、カーソルを消す・着いてから出す秒数
			static constexpr float MENU_CURSOR_SHOW     = 0.08f;

			/** 魔法が無い丸の輪の色 */
			static const aq::math::Vector4 MENU_EMPTY_SLOT_COLOR  = { 0.45f, 0.45f, 0.45f, 1.0f };
			static const aq::math::Vector4 MENU_EMPTY_OWNED_COLOR = { 0.20f, 0.20f, 0.20f, 1.0f };

			/** HUD を隠す・出す秒数 */
			static constexpr float HUD_COVER_SECONDS = 0.07f;

			/** ロード画面の文字と線を出すまでの秒数と、出る秒数 */
			static constexpr float LOADING_SHOW_DELAY   = 0.30f;
			static constexpr float LOADING_DARK_DELAY   = 1.00f;   // 白い地のまま待つ秒数(13 §3)
			static constexpr float LOADING_DARK_SECONDS = 0.30f;   // それより長引いたとき、黒へ変える秒数
			static constexpr float LOADING_SHOW_SECONDS = 0.20f;

			/** ロゴの後ろの暗がりの濃さ */
			static constexpr float TITLE_LOGO_SHADE_ALPHA = 0.60f;

			/** MP が全回復したときに筋が光る秒数と強さ */
			static constexpr float MP_FLASH_SECONDS = 0.60f;
			static constexpr float MP_FLASH_GLOW    = 1.20f;

			/** ジャスト回避で画面の縁が光る秒数と、始めの濃さ。敵が止まる長さ(Growth.json の justFreeze)に合わせ、尾を引いて消す */
			static constexpr float JUST_EDGE_SECONDS = 0.60f;
			static constexpr float JUST_EDGE_ALPHA   = 0.55f;

			/** 通知: 出る秒数・ずれ [px]、消える前に薄くする秒数、行が滑る速さ [1 / 秒] */
			static constexpr float NOTICE_IN_SECONDS  = 0.15f;
			static constexpr float NOTICE_IN_SLIDE    = 24.0f;
			static constexpr float NOTICE_OUT_SECONDS = 0.30f;
			static constexpr float NOTICE_MOVE_SPEED  = 18.0f;

			/** 頭上の文字と操作ガイドが出る秒数と、始めの大きさ */
			static constexpr float FLOAT_POP_SECONDS  = 0.12f;
			static constexpr float FLOAT_POP_SCALE    = 1.30f;
			static constexpr float PROMPT_POP_SECONDS = 0.12f;
			static constexpr float PROMPT_POP_SCALE   = 0.85f;

			/** 魔法のアイコンのアトラス(Tools/GenerateMagicIcons.py の md_icons.png)の列数と行数 */
			/** 画面の縁の絵(霜・闇・炎・稲光)の濃さと、出入りで外へ広げる割合(14 §5.1) */
			static constexpr float VEIL_ALPHAS[HUD_VEIL_COUNT]  = { 0.60f, 1.00f, 0.55f, 0.90f };
			static constexpr float VEIL_SPREADS[HUD_VEIL_COUNT] = { 0.30f, 0.30f, 0.35f, 0.04f };

			static constexpr int32_t ICON_ATLAS_COLS = 6;
			static constexpr int32_t ICON_ATLAS_ROWS = 3;

			/** ゲーム終了の確認のボタンの文字の色(選んでいない方は明るく、選択中は地が真鍮色なので暗くする。11 §6.2) */
			static const aq::math::Vector4 ITEM_COLOR          = { 0.52f, 0.50f, 0.46f, 1.0f };
			static const aq::math::Vector4 ITEM_SELECTED_COLOR = { 0.96f, 0.94f, 0.89f, 1.0f };
			static constexpr float ITEM_SELECTED_SCALE = 1.08f;
			static constexpr float ITEM_MOVE_SPEED     = 34.0f;   // 明るさと下線が移る速さ [1 / 秒]

			/** ゲーム終了の確認(11 §18.6): 帯が開く秒数・文字の遅れと秒数、閉じる秒数 */
			static constexpr float QUIT_OPEN_SECONDS  = 0.15f;
			static constexpr float QUIT_TEXT_DELAY    = 0.04f;
			static constexpr float QUIT_TEXT_SECONDS  = 0.11f;
			static constexpr float QUIT_CLOSE_SECONDS = 0.12f;

			/** 結果の画面(11 §18.6): 暗くなる秒数、見出しの秒数と始めの字間 [em]、線、結果の行、項目の時刻 [秒] */
			static constexpr float RESULT_DIM_SECONDS     = 0.40f;
			static constexpr float RESULT_HEADER_DELAY    = 0.15f;
			static constexpr float RESULT_HEADER_SECONDS  = 0.70f;
			static constexpr float RESULT_HEADER_SPACING  = 0.24f;   // 始めに足しておく字間(詰まりながら現れる)
			static constexpr float RESULT_LINE_DELAY      = 0.35f;
			static constexpr float RESULT_LINE_SECONDS    = 0.45f;
			static constexpr float RESULT_STAT_DELAY      = 0.50f;
			static constexpr float RESULT_STAT_STAGGER    = 0.08f;
			static constexpr float RESULT_STAT_SECONDS    = 0.22f;
			static constexpr float RESULT_STAT_SLIDE      = 24.0f;
			static constexpr float RESULT_MENU_DELAY      = 0.60f;
			static constexpr float RESULT_MENU_SECONDS    = 0.25f;

			/** タイトルの Dim の不透明度(11 §16.3): 3D があるとき・無いとき */
			static constexpr float TITLE_DIM_WITH_3D    = 0.0f;
			static constexpr float TITLE_DIM_WITHOUT_3D = 0.55f;

			/** タイトルの入り(11 §16.3): 暗転が明ける秒数、ロゴが出始めるまでの秒数・出きるまでの秒数・下からずれる量 [px] */
			static constexpr float TITLE_FADE_IN_SECONDS   = 0.4f;
			static constexpr float TITLE_LOGO_DELAY        = 0.3f;
			static constexpr float TITLE_LOGO_SECONDS      = 1.0f;
			static constexpr float TITLE_LOGO_RISE         = 12.0f;

			/** 後ろの場面が黒から明ける秒数と、明け始めてから「PRESS START」が出るまでの秒数 */
			static constexpr float TITLE_SCENE_SECONDS     = 1.6f;
			static constexpr float TITLE_PRESS_DELAY       = 0.9f;

			/** 「PRESS START」: 出始めてから出きるまでの秒数。文字は出たら消えず、後ろの帯の不透明度が下限〜上限を周期 [秒] で明滅する */
			static constexpr float TITLE_PRESS_APPEAR_SECONDS = 0.6f;
			static constexpr float TITLE_PRESS_BG_ALPHA_MIN   = 0.15f;
			static constexpr float TITLE_PRESS_BG_ALPHA_MAX   = 1.0f;
			static constexpr float TITLE_PRESS_PERIOD         = 2.4f;

			/** 開始の演出: 「PRESS START」を大きくする秒数・倍率と、暗転する秒数 */
			static constexpr float TITLE_START_PULSE_SECONDS = 0.15f;
			static constexpr float TITLE_START_PULSE_SCALE   = 1.05f;
			static constexpr float TITLE_INTRO_TEXT_SECONDS  = 0.25f;   // 3D の開始の演出で、ロゴと文字が消える秒数(13 §3)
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


			/** 要素(と子)の不透明度を書く(部品の color には触らない) */
			void SetObjectAlpha(aq::ui::UIObject* object, const float alpha)
			{
				if (!object) { return; }

				if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) { transform->alpha = alpha; }
			}


			/** 文字の大きさの倍率を書く(文字には transform の localScale が効かない) */
			void SetTextScale(aq::ui::UIObject* object, const float scale)
			{
				if (!object) { return; }

				if (auto* text = object->GetComponent<aq::ui::UITextComponent>()) { text->scale = scale; }
			}


			/** 要素の表示を切り替える */
			void SetObjectActive(aq::ui::UIObject* object, const bool active)
			{
				if (!object) { return; }
				if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) { transform->active = active; }
			}


			/** アイコンの画像の切り出し(アトラスの番号)と色を書く */
			void SetIconImage(aq::ui::UIObject* object, const int32_t iconIndex)
			{
				if (!object || iconIndex < 0 || iconIndex >= ICON_ATLAS_COLS * ICON_ATLAS_ROWS) { return; }
				if (auto* image = object->GetComponent<aq::ui::UIImageComponent>()) {
					const float w = 1.0f / static_cast<float>(ICON_ATLAS_COLS);
					const float h = 1.0f / static_cast<float>(ICON_ATLAS_ROWS);
					image->uvRect = { w * static_cast<float>(iconIndex % ICON_ATLAS_COLS), h * static_cast<float>(iconIndex / ICON_ATLAS_COLS), w, h };
				}
			}


			/** 要素の JSON に書いた位置を読む */
			aq::math::Vector2 ReadPosition(const aq::ui::UIObject* object)
			{
				if (!object) { return { 0.0f, 0.0f }; }
				const auto* transform = object->GetComponent<aq::ui::UITransformComponent>();
				return transform ? aq::math::Vector2{ transform->localPosition.x, transform->localPosition.y } : aq::math::Vector2{ 0.0f, 0.0f };
			}


			/** 通知欄の部品(帯・線・文字)を置く。同じ行の 3 つに同じ高さと不透明度を書いて、一緒に動かす */
			void PlaceNoticePart(aq::ui::UIObject* object, const float x, const float y, const float alpha)
			{
				if (!object) { return; }
				if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) {
					transform->localPosition.x = x;
					transform->localPosition.y = y;
					transform->alpha           = alpha;
				}
			}


			/** 選ばれ具合 weight(0〜1)で、項目の文字の明るさと大きさを書く */
			void SetItemWeight(aq::ui::UIObject* object, const float weight)
			{
				if (!object) { return; }
				if (auto* text = object->GetComponent<aq::ui::UITextComponent>()) {
					text->color = ITEM_COLOR * (1.0f - weight) + ITEM_SELECTED_COLOR * weight;
					text->scale = 1.0f + (ITEM_SELECTED_SCALE - 1.0f) * weight;
				}
			}


			/** 画像の不透明度(color の a)を書く */
			void SetImageAlpha(aq::ui::UIObject* object, const float alpha)
			{
				if (!object) { return; }

				if (auto* image = object->GetComponent<aq::ui::UIImageComponent>()) { image->color.w = alpha; }
			}


			/** 画像を明るさ(0 が黒、1 が白)と不透明度で塗る。白は、暗い絵に重ねても灰色に濁らないよう、少し暖かい色にする */
			void SetImageGray(aq::ui::UIObject* object, const float brightness, const float alpha)
			{
				if (!object) { return; }

				if (auto* image = object->GetComponent<aq::ui::UIImageComponent>()) { image->color = { brightness, brightness * 0.95f, brightness * 0.84f, alpha }; }
			}


			/** 画面を覆う地の明るさ(SetScreenCover) */
			float s_screenCover = 0.0f;
		}


		void SetScreenCover(const float brightness)
		{
			s_screenCover = brightness;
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
			logoShade_ = Resolve(FindHandle("LogoShade"));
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
			promptAlpha_   = 0.0f;
			introTime_     = 0.0f;
			readyTime_     = 0.0f;
			startTime_     = 0.0f;
			introTextTime_ = -1.0f;
			white_         = 0.0f;
			dimTarget_     = TITLE_DIM_WITHOUT_3D;

			// 場面の準備ができるまでは、黒い地(Dim)にロゴだけを出す(11 §16.3)
			SetImageAlpha(dim_, 1.0f);
			SetImageAlpha(logo_, 0.0f);
			SetImageAlpha(press_, 0.0f);
			SetPromptsAlpha(0.0f);
			SetImageAlpha(pressBg_, 0.0f);
			SetImageAlpha(fade_, 1.0f);
		}


		void TitleScreen::SetReady(const bool has3D)
		{
			if (ready_) { return; }

			ready_     = true;
			readyTime_ = 0.0f;
			dimTarget_ = has3D ? TITLE_DIM_WITH_3D : TITLE_DIM_WITHOUT_3D;
		}


		void TitleScreen::BeginStart()
		{
			if (starting_) { return; }

			starting_  = true;
			startTime_ = 0.0f;
		}


		void TitleScreen::BeginIntro()
		{
			if (introTextTime_ < 0.0f) { introTextTime_ = 0.0f; }
		}


		void TitleScreen::OnUpdate(const float dt)
		{
			PromptedScreen::OnUpdate(dt);

			// 読み込みで長い 1 フレームがあっても、動きが飛ばないように進める量を抑える
			introTime_ += std::min(dt, HUD_ENTER_MAX_DT);
			if (ready_) { readyTime_ += std::min(dt, HUD_ENTER_MAX_DT); }

			// 入り: 黒い地にロゴが下から浮かび、場面の準備ができたら後ろが明ける
			float fade = 1.0f - std::clamp(introTime_ / TITLE_FADE_IN_SECONDS, 0.0f, 1.0f);
			{
				const float scene = std::clamp(readyTime_ / TITLE_SCENE_SECONDS, 0.0f, 1.0f);
				const float open  = scene * scene * (3.0f - 2.0f * scene);
				SetImageAlpha(dim_, 1.0f + (dimTarget_ - 1.0f) * open);
			}

			const float logoRate = EaseOut((introTime_ - TITLE_LOGO_DELAY) / TITLE_LOGO_SECONDS);
			SetImageAlpha(logo_, logoRate);
			SetImageAlpha(logoShade_, TITLE_LOGO_SHADE_ALPHA * logoRate);
			if (logo_) {
				if (auto* transform = logo_->GetComponent<aq::ui::UITransformComponent>()) {
					transform->localPosition.y = logoBaseY_ + TITLE_LOGO_RISE * (1.0f - logoRate);
				}
			}

			// 「PRESS START」はロゴが出きって、場面が明けてきてから出る。文字は消さず、後ろの帯がゆっくり明滅する(最初は濃い側から)
			const float pressTime = std::min(introTime_ - (TITLE_LOGO_DELAY + TITLE_LOGO_SECONDS), readyTime_ - TITLE_PRESS_DELAY);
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

			// 3D の開始の演出: ロゴと文字と上下の帯を消す(13 §3)
			float textRate = 1.0f;
			if (introTextTime_ >= 0.0f) {
				introTextTime_ += std::min(dt, HUD_ENTER_MAX_DT);
				textRate = 1.0f - std::clamp(introTextTime_ / TITLE_INTRO_TEXT_SECONDS, 0.0f, 1.0f);
				pressAlpha   *= textRate;
				pressBgAlpha *= textRate;
				SetImageAlpha(logo_, logoRate * textRate);
				SetImageAlpha(logoShade_, TITLE_LOGO_SHADE_ALPHA * logoRate * textRate);
				for (const char* const band : { "BandTop", "BandBottom" }) { SetObjectAlpha(Resolve(FindHandle(band)), textRate); }
			}

			SetImageAlpha(press_, pressAlpha);
			if (pressAlpha > 0.0f && IsPromptFontReady()) { promptAlpha_ = std::min(1.0f, promptAlpha_ + dt / TITLE_PRESS_APPEAR_SECONDS); }
			SetPromptsAlpha(promptAlpha_ * textRate);
			SetImageAlpha(pressBg_, pressBgAlpha);
			for (aq::ui::UIObject* object : { press_, pressBg_ }) {
				if (!object) { continue; }
				if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) { transform->localScale = { pressScale, pressScale }; }
			}
			if (white_ > 0.0f) { SetImageGray(fade_, 1.0f, white_); }
			else               { SetImageGray(fade_, 0.0f, fade); }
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
			dim_     = Resolve(FindHandle("Dim"));
			SetImageGray(dim_, s_screenCover, 1.0f);   // 画面を替えたフレームは、この値のまま描かれる
			aq::StartupMarkf("[md] cover: loading bright=%.2f", static_cast<double>(s_screenCover));   // 自動確認用。書式は固定(13 §5)

			// すぐ読み終わるなら黒いまま通り過ぎる。文字と線は少し待ってから一緒に出す(線だけが先に出ないように)。
			static const char* const PART_NAMES[PART_COUNT] = { "GameName", "GameNameLine", "Hint", "Spinner", "LoadingText", "LineBrass", "LineRed" };
			for (int32_t i = 0; i < PART_COUNT; ++i) {
				parts_[i] = Resolve(FindHandle(PART_NAMES[i]));
				SetObjectAlpha(parts_[i], 0.0f);
			}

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

			// 白い地のまま長引いたら黒へ変える。文字は黒い地に合わせてあるので、黒くなってから出す(13 §3)
			if (s_screenCover > 0.0f && time_ > LOADING_DARK_DELAY) {
				s_screenCover = std::max(0.0f, s_screenCover - dt / LOADING_DARK_SECONDS);
				if (s_screenCover <= 0.0f) { time_ = LOADING_SHOW_DELAY; }
			}
			SetImageGray(dim_, s_screenCover, 1.0f);

			const float shown = (s_screenCover > 0.0f) ? 0.0f : EaseOut((time_ - LOADING_SHOW_DELAY) / LOADING_SHOW_SECONDS);
			for (aq::ui::UIObject* part : parts_) { SetObjectAlpha(part, shown); }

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
			dim_         = Resolve(FindHandle("Dim"));
			aq::StartupMarkf("[md] cover: hud bright=%.2f", static_cast<double>(s_screenCover));   // 自動確認用。書式は固定(13 §5)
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
			slotBurst_      = Resolve(FindHandle("SlotBurst"));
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
			tickDt_      = 0.0f;
			promptShown_ = false;
			worldReady_  = false;
			covered_      = false;
			coverVisible_ = 1.0f;
			SetObjectAlpha(GetRoot(), 1.0f);

			// 左上の表示の要素と、JSON に書いた元の位置
			{
				static const char* const STATUS_NAMES[STATUS_ROW_COUNT][STATUS_PART_COUNT] = {
					{ "LevelText", "LevelLine" },
					{ "HpBarTrack", "HpBarFill" },
					{ "MpBarTrack", "MpBarFill" },
					{ "ExpBarTrack", "ExpBarFill" },
				};
				for (int32_t row = 0; row < STATUS_ROW_COUNT; ++row) {
					for (int32_t i = 0; i < STATUS_PART_COUNT; ++i) {
						MovingPart& part = statusParts_[row][i];
						part        = MovingPart();
						part.object = Resolve(FindHandle(STATUS_NAMES[row][i]));
						if (!part.object) { continue; }
						if (const auto* transform = part.object->GetComponent<aq::ui::UITransformComponent>()) {
							part.base = { transform->localPosition.x, transform->localPosition.y };
						}
					}
				}
				if (hpBarFill_) {
					if (const auto* gauge = hpBarFill_->GetComponent<aq::ui::UIWaveGaugeComponent>()) { hpGlow_ = gauge->glowColor; }
				}
				if (mpBarFill_) {
					if (const auto* gauge = mpBarFill_->GetComponent<aq::ui::UIWaveGaugeComponent>()) { mpGlow_ = gauge->glowColor; }
				}
			}

			// 魔法の獲得の演出
			{
				acquireShade_ = Resolve(FindHandle("AcquireShade"));
				acquireBand_ = Resolve(FindHandle("AcquireBand"));
				acquireRing_ = Resolve(FindHandle("AcquireRing"));
				acquireName_ = Resolve(FindHandle("AcquireName"));
				acquireSub_  = Resolve(FindHandle("AcquireSub"));
				acquireIcon_ = Resolve(FindHandle("AcquireIcon"));
				for (int32_t i = 0; i < ACQUIRE_TRAIL_COUNT; ++i) { acquireTrails_[i] = Resolve(FindHandle("AcquireTrail" + std::to_string(i))); }
				acquireTimer_.Stop();
				arriveTimer_.Stop();
				mpFlashTimer_.Stop();
				justEdge_ = Resolve(FindHandle("JustEdge"));
				static const char* const VEIL_NAMES[HUD_VEIL_COUNT] = { "VeilFrost", "VeilDark", "VeilFire", "VeilVolt" };
				for (int32_t i = 0; i < HUD_VEIL_COUNT; ++i) { veils_[i] = Resolve(FindHandle(VEIL_NAMES[i])); }
				SetVeils({ 0.0f, 0.0f, 0.0f, 0.0f });
				justTimer_.Stop();
				SetImageAlpha(justEdge_, 0.0f);
				acquireFresh_ = false;
				for (HudSlot& slot : lastSlots_) { slot = HudSlot(); }
			}

			// 反応は入りだけ始め、ほかは終わった状態にしておく
			enterTimer_.Start();
			for (UiTimer* timer : { &hpHitTimer_, &levelTimer_, &selectTimer_, &castTimer_, &denyTimer_, &burstTimer_, &promptTimer_ }) { timer->Stop(); }

			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				readyTimers_[i].Stop();
				prevSlotIcons_[i]     = -1;
				prevSlotCooldowns_[i] = 0.0f;

				const std::string index = std::to_string(i);
				slotFrames_[i]    = Resolve(FindHandle("SlotFrame" + index));
				slotFrameSels_[i] = Resolve(FindHandle("SlotFrameSel" + index));
				slotIcons_[i]     = Resolve(FindHandle("SlotIcon" + index));
				slotEmpties_[i]   = Resolve(FindHandle("SlotEmpty" + index));
				slotKeys_[i]      = Resolve(FindHandle("SlotKey" + index));
				slotDims_[i]      = Resolve(FindHandle("SlotDim" + index));
				slotCooldowns_[i] = Resolve(FindHandle("SlotCool" + index));
				slotArcs_[i]      = Resolve(FindHandle("SlotArc" + index));
				shownSlotIcons_[i] = -2;
				shownSlotCooldownTenths_[i] = -1;
			}

			for (int32_t i = 0; i < HUD_NOTIFICATION_COUNT; ++i) {
				const std::string name = "Notice" + std::to_string(i);
				notificationTexts_[i] = Resolve(FindHandle(name));
				shownNotifications_[i].clear();
				noticeIds_[i]   = 0;
				noticeBases_[i] = { 0.0f, 0.0f };
				if (notificationTexts_[i]) {
					if (const auto* transform = notificationTexts_[i]->GetComponent<aq::ui::UITransformComponent>()) {
						noticeBases_[i] = { transform->localPosition.x, transform->localPosition.y };
					}
				}

				noticeShades_[i] = Resolve(FindHandle("NoticeShade" + std::to_string(i)));
				noticeLines_[i]  = Resolve(FindHandle("NoticeLine" + std::to_string(i)));
				noticeShadeX_[i] = ReadPosition(noticeShades_[i]).x;
				noticeLineX_[i]  = ReadPosition(noticeLines_[i]).x;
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
			LayoutStatus();
			LayoutAcquire();
		}


		void HudScreen::OnPause()
		{
			covered_ = true;

			// 獲得の演出の途中でメニューを開くと、付け替えで飛ぶ先と中身が食い違うので、着いた状態にしておく(11 §18.4)。
			// 開いている間は動かないので、広がりかけの輪も残さない。
			FinishAcquire();
			arriveTimer_.Stop();
			burstTimer_.Stop();
			if (shownSelected_ >= 0) { SetSlots(lastSlots_, shownSelected_); }
		}


		void HudScreen::OnUpdate(const float dt)
		{
			const float target = covered_ ? 0.0f : 1.0f;
			if (coverVisible_ == target) { return; }

			const float step = dt / HUD_COVER_SECONDS;
			coverVisible_ = covered_ ? std::max(0.0f, coverVisible_ - step) : std::min(1.0f, coverVisible_ + step);
			SetObjectAlpha(GetRoot(), coverVisible_);
		}


		void HudScreen::SetHud(const HudStatus& status)
		{
			// レベル(数字だけ)
			if (status.level != shownLevel_ && levelText_) {
				if (auto* text = levelText_->GetComponent<aq::ui::UITextComponent>()) {
					text->content = std::to_string(status.level);
				}
				if (shownLevel_ >= 0 && status.level > shownLevel_) { levelTimer_.Start(); }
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
					if (i == 0) { hpHitTimer_.Start(); }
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
			tickDt_     = dt;

			if (worldReady_) { enterTimer_.Update(std::min(dt, HUD_ENTER_MAX_DT)); }
			for (UiTimer* timer : { &hpHitTimer_, &levelTimer_, &selectTimer_, &castTimer_, &denyTimer_, &burstTimer_, &promptTimer_, &acquireTimer_, &arriveTimer_, &mpFlashTimer_, &justTimer_ }) { timer->Update(dt); }
			for (UiTimer& timer : readyTimers_) { timer.Update(dt); }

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

			LayoutStatus();
		}


		void HudScreen::LayoutStatus()
		{
			// 地の明るさはロード画面から引き継ぐ(開始の演出のあとは白。13 §3)
			const float cover = 1.0f - enterTimer_.Rate(HUD_ENTER_FADE_SECONDS);
			// 白から明けるときは、入ってすぐの重いフレームの間は白のまま待ち、そのあと一気に明ける(霞んだ絵を長く見せない)
			const float whiteCover = std::min(1.0f, cover / 0.7f);
			SetImageGray(dim_, s_screenCover, (s_screenCover > 0.0f) ? whiteCover * whiteCover : cover);
			if (cover <= 0.0f) { s_screenCover = 0.0f; }
			SetImageAlpha(justEdge_, justTimer_.IsPlaying(JUST_EDGE_SECONDS) ? JUST_EDGE_ALPHA * (1.0f - EaseOut(justTimer_.Rate(JUST_EDGE_SECONDS))) : 0.0f);

			const float hpShift = HP_HIT_SHIFT * Shake(hpHitTimer_.Rate(HP_HIT_SECONDS), HP_HIT_CYCLES);

			for (int32_t row = 0; row < STATUS_ROW_COUNT; ++row) {
				// 入り: 上の段から順に、左から滑り込みながら現れる
				const float enter = EaseOut(enterTimer_.Rate(HUD_ENTER_SECONDS, HUD_ENTER_DELAY + HUD_ENTER_STAGGER * static_cast<float>(row)));
				const float x     = -HUD_ENTER_SLIDE * (1.0f - enter);
				const float y     = (row == STATUS_ROW_HP) ? hpShift : 0.0f;
				for (const MovingPart& part : statusParts_[row]) {
					if (!part.object) { continue; }
					if (auto* transform = part.object->GetComponent<aq::ui::UITransformComponent>()) {
						transform->localPosition.x = part.base.x + x;
						transform->localPosition.y = part.base.y + y;
						transform->alpha           = enter;
					}
				}
			}

			// HP の筋: 減った瞬間は白く明るくして戻す。残りが少ない間は明るさを脈打たせる
			if (hpBarFill_) {
				if (auto* gauge = hpBarFill_->GetComponent<aq::ui::UIWaveGaugeComponent>()) {
					const float hit   = hpHitTimer_.IsPlaying(HP_HIT_SECONDS) ? 1.0f - hpHitTimer_.Rate(HP_HIT_SECONDS) : 0.0f;
					float       power = 1.0f + HP_HIT_GLOW * hit;
					if (hasStatus_ && hpGauge_.target > 0.0f && hpGauge_.target <= HP_LOW_RATE) {
						constexpr float TWO_PI = 6.28318531f;
						const float wave = 0.5f + 0.5f * std::sin(TWO_PI * gaugeTime_ / HP_LOW_PERIOD);
						power += (HP_LOW_GLOW_MIN + (HP_LOW_GLOW_MAX - HP_LOW_GLOW_MIN) * wave) - 1.0f;
					}
					gauge->glowColor = {
						hpGlow_.x + (1.0f - hpGlow_.x) * hit,
						hpGlow_.y + (1.0f - hpGlow_.y) * hit,
						hpGlow_.z + (1.0f - hpGlow_.z) * hit,
						hpGlow_.w * power
					};
				}
			}

			// MP の筋: 全回復したときに明るくして戻す
			if (mpBarFill_) {
				if (auto* gauge = mpBarFill_->GetComponent<aq::ui::UIWaveGaugeComponent>()) {
					const float flash = mpFlashTimer_.IsPlaying(MP_FLASH_SECONDS) ? 1.0f - mpFlashTimer_.Rate(MP_FLASH_SECONDS) : 0.0f;
					gauge->glowColor = {
						mpGlow_.x + (1.0f - mpGlow_.x) * flash,
						mpGlow_.y + (1.0f - mpGlow_.y) * flash,
						mpGlow_.z + (1.0f - mpGlow_.z) * flash,
						mpGlow_.w * (1.0f + MP_FLASH_GLOW * flash)
					};
				}
			}

			// レベル: 数字が弾んで金から白へ戻り、縦線が伸び縮みする
			const float level = levelTimer_.Rate(LEVEL_UP_SECONDS);
			if (levelText_) {
				if (auto* text = levelText_->GetComponent<aq::ui::UITextComponent>()) {
					const float rest = 1.0f - EaseOut(level);
					text->scale = 1.0f + LEVEL_UP_POP * rest;
					text->color = {
						1.0f + (LEVEL_UP_COLOR.x - 1.0f) * rest,
						1.0f + (LEVEL_UP_COLOR.y - 1.0f) * rest,
						1.0f + (LEVEL_UP_COLOR.z - 1.0f) * rest,
						1.0f
					};
				}
			}
			if (aq::ui::UIObject* line = statusParts_[STATUS_ROW_LEVEL][1].object) {
				if (auto* transform = line->GetComponent<aq::ui::UITransformComponent>()) {
					transform->sizeDelta.y = LEVEL_LINE_LENGTH + LEVEL_LINE_STRETCH * Pulse(level);
				}
			}
		}


		void HudScreen::StartBurst(const int32_t slot, const aq::math::Vector4& color, const float scale, const float seconds, const float alpha)
		{
			burstSlot_    = slot;
			burstScale_   = scale;
			burstSeconds_ = seconds;
			burstAlpha_   = alpha;
			burstTimer_.Start();
			if (!slotBurst_) { return; }

			if (auto* image = slotBurst_->GetComponent<aq::ui::UIImageComponent>()) {
				image->color = color;
			}
		}


		void HudScreen::ShakeSlot()
		{
			denyTimer_.Start();
		}


		void HudScreen::FlashMp()
		{
			mpFlashTimer_.Start();
		}


		void HudScreen::FlashJust()
		{
			justTimer_.Start();
			mpFlashTimer_.Start();
		}


		void HudScreen::SetVeils(const float (&rates)[HUD_VEIL_COUNT])
		{
			for (int32_t i = 0; i < HUD_VEIL_COUNT; ++i) {
				const float rate = rates[i];
				SetObjectActive(veils_[i], rate > 0.0f);
				SetImageAlpha(veils_[i], rate * VEIL_ALPHAS[i]);
				if (!veils_[i]) { continue; }

				// 縁から内へ寄せる: 薄いうちは大きく広げて、画面の外に置く。
				if (auto* transform = veils_[i]->GetComponent<aq::ui::UITransformComponent>()) {
					const float scale     = 1.0f + VEIL_SPREADS[i] * (1.0f - rate);
					transform->localScale = { scale, scale };
				}
			}
		}


		void HudScreen::PlayAcquire(const HudAcquire& acquire)
		{
			FinishAcquire();

			acquire_      = acquire;
			acquireFresh_ = true;
			acquireTimer_.Start();
			arriveTimer_.Stop();

			SetIconImage(acquireIcon_, acquire_.iconIndex);
			for (aq::ui::UIObject* trail : acquireTrails_) { SetIconImage(trail, acquire_.iconIndex); }

			const aq::math::Vector4 bright = MagicIconColor(acquire_.iconIndex);
			if (acquireRing_) {
				if (auto* image = acquireRing_->GetComponent<aq::ui::UIImageComponent>()) { image->color = bright; }
			}
			if (acquireName_) {
				if (auto* text = acquireName_->GetComponent<aq::ui::UITextComponent>()) {
					text->content = acquire_.name;
					text->color   = bright;
				}
			}
			if (acquireSub_) {
				if (auto* text = acquireSub_->GetComponent<aq::ui::UITextComponent>()) {
					text->content = (acquire_.slot >= 0) ? (acquire_.grand ? "極大魔法を習得" : "魔法を習得")
					              : (acquire_.grand ? "極大魔法を習得  魔法メニューでセット" : "スロットがいっぱい  魔法メニューでセット");
				}
			}
		}


		bool HudScreen::IsAcquireFlying() const
		{
			return acquire_.slot >= 0 && acquireTimer_.IsPlaying(ACQUIRE_FLY_START + ACQUIRE_FLY_SECONDS);
		}


		void HudScreen::FinishAcquire()
		{
			if (acquireTimer_.GetTime() < 0.0f) { return; }

			acquireTimer_.Stop();
			if (acquire_.slot >= 0 && acquire_.slot < HUD_SLOT_COUNT) {
				arriveSlot_ = acquire_.slot;
				arriveTimer_.Start();
				StartBurst(acquire_.slot, MagicIconColor(acquire_.iconIndex), ARRIVE_BURST_SCALE, ARRIVE_BURST_SECONDS, 1.0f);
			}
		}


		void HudScreen::LayoutAcquire()
		{
			const float time    = acquireTimer_.GetTime();
			const bool  hasSlot = (acquire_.slot >= 0 && acquire_.slot < HUD_SLOT_COUNT);
			const float outAt   = hasSlot ? ACQUIRE_FLY_START : ACQUIRE_FULL_HOLD;

			// 終わったら全部隠す(空きが無いときは、消えきったら終わり)
			if (time >= 0.0f && !hasSlot && time >= outAt + ACQUIRE_OUT_SECONDS) { acquireTimer_.Stop(); }
			const bool shown = (acquireTimer_.GetTime() >= 0.0f);
			for (aq::ui::UIObject* object : { acquireShade_, acquireBand_, acquireRing_, acquireName_, acquireSub_, acquireIcon_ }) { SetObjectActive(object, shown); }
			for (aq::ui::UIObject* trail : acquireTrails_) { SetObjectActive(trail, false); }
			if (!shown) { return; }

			const float out = 1.0f - EaseIn(acquireTimer_.Rate(ACQUIRE_OUT_SECONDS, outAt));

			// 帯: 中央から左右へ広がる
			{
				const float rate = EaseOut(acquireTimer_.Rate(ACQUIRE_BAND_SECONDS));
				if (acquireBand_) {
					if (auto* transform = acquireBand_->GetComponent<aq::ui::UITransformComponent>()) {
						transform->localScale.x = ACQUIRE_BAND_FROM + (1.0f - ACQUIRE_BAND_FROM) * rate;
						transform->alpha        = ACQUIRE_BAND_ALPHA * rate * out;
					}
				}
				SetObjectAlpha(acquireShade_, rate * out);
			}

			// アイコンから広がる輪
			{
				const float t    = acquireTimer_.Rate(ACQUIRE_RING_SECONDS, ACQUIRE_RING_DELAY);
				const float size = ACQUIRE_ICON_SIZE * (ACQUIRE_RING_FROM + (ACQUIRE_RING_TO - ACQUIRE_RING_FROM) * EaseOut(t));
				PlaceSquare(acquireRing_, 0.0f, ACQUIRE_ICON_Y, size);
				SetObjectAlpha(acquireRing_, (t > 0.0f) ? (1.0f - t) : 0.0f);
			}

			// 名前と 2 行目: 少しずつ遅れて、右から滑り込む
			{
				aq::ui::UIObject* texts[2]  = { acquireName_, acquireSub_ };
				const float       delays[2] = { ACQUIRE_NAME_DELAY, ACQUIRE_SUB_DELAY };
				for (int32_t i = 0; i < 2; ++i) {
					if (!texts[i]) { continue; }
					if (auto* transform = texts[i]->GetComponent<aq::ui::UITransformComponent>()) {
						const float rate = EaseOut(acquireTimer_.Rate(ACQUIRE_TEXT_SECONDS, delays[i]));
						transform->localPosition.x = ACQUIRE_TEXT_SLIDE * (1.0f - rate);
						transform->alpha           = rate * out;
					}
				}
			}

			// アイコン: 弾んで出て、ゆっくり大きくなり、弧を描いてスロットへ縮みながら飛ぶ
			const auto place = [&](aq::ui::UIObject* object, const float at, const float alpha)
				{
					const float in    = std::clamp(at / ACQUIRE_ICON_SECONDS, 0.0f, 1.0f);
					const float drift = 1.0f + ACQUIRE_ICON_DRIFT * std::clamp(at / ACQUIRE_FLY_START, 0.0f, 1.0f);
					const float show  = ACQUIRE_ICON_SIZE * (ACQUIRE_ICON_FROM + (1.0f - ACQUIRE_ICON_FROM) * EaseOutBack(in)) * drift;
					float x    = 0.0f;
					float y    = ACQUIRE_ICON_Y;
					float size = show;
					if (hasSlot && at > ACQUIRE_FLY_START) {
						// 動き出しはゆっくり、着くときは速いまま入る(着いた反応が効くように)
						const float t = std::clamp((at - ACQUIRE_FLY_START) / ACQUIRE_FLY_SECONDS, 0.0f, 1.0f);
						const float e = t * t * (1.6f - 0.6f * t);
						const aq::math::Vector2 goal = slotPositions_[acquire_.slot];
						x    = goal.x * e;
						y    = ACQUIRE_ICON_Y + (goal.y - ACQUIRE_ICON_Y) * e - ACQUIRE_FLY_ARC * 4.0f * e * (1.0f - e);
						size = show + (slotSizes_[acquire_.slot] * WHEEL_ICON_RATE - show) * e;
					}
					PlaceSquare(object, x, y, size);
					SetObjectAlpha(object, alpha);
				};
			const float appear = EaseOut(time / 0.12f);
			place(acquireIcon_, time, hasSlot ? appear : appear * out);

			if (hasSlot && time > ACQUIRE_FLY_START) {
				for (int32_t i = 0; i < ACQUIRE_TRAIL_COUNT; ++i) {
					SetObjectActive(acquireTrails_[i], true);
					const float fade = 1.0f - static_cast<float>(i) / static_cast<float>(ACQUIRE_TRAIL_COUNT);
					place(acquireTrails_[i], time - ACQUIRE_TRAIL_STEP * static_cast<float>(i + 1), ACQUIRE_TRAIL_ALPHA * fade);
				}
			}
		}


		void HudScreen::SetSlots(const HudSlot* slots, const int32_t selectedSlot)
		{
			if (slots == nullptr) { return; }

			// 獲得の演出: 着いたか、待たずに使い始めた(撃った・自分で切り替えた)ら、着いた状態にする。
			if (acquire_.slot >= 0 && acquireTimer_.GetTime() >= 0.0f) {
				const bool switched = (!acquireFresh_ && selectedSlot != shownSelected_);
				const bool used     = (acquire_.slot < HUD_SLOT_COUNT && slots[acquire_.slot].cooldown > 0.0f);
				if (switched || used || !IsAcquireFlying()) { FinishAcquire(); }
			}
			acquireFresh_ = false;
			if (slots != lastSlots_) {
				for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) { lastSlots_[i] = slots[i]; }
			}

			// 回る先: 最初は合わせる。1 つ先へ進んだら +1、1 つ戻ったら -1(3 つなので、どの選び方でも近い向きへ 120 度回る)。
			if (selectedSlot >= 0 && selectedSlot < HUD_SLOT_COUNT && selectedSlot != shownSelected_) {
				if (shownSelected_ < 0) {
					wheelTarget_ = static_cast<float>(selectedSlot);
					wheel_       = wheelTarget_;
				} else {
					const int32_t step = (selectedSlot - shownSelected_ + HUD_SLOT_COUNT) % HUD_SLOT_COUNT;
					selectTimer_.Start();
					wheelTarget_ += (step * 2 <= HUD_SLOT_COUNT) ? static_cast<float>(step) : static_cast<float>(step - HUD_SLOT_COUNT);
				}
				shownSelected_ = selectedSlot;
				// 回り具合が大きくなりすぎないよう、1 周ぶん(スロット数)ずつ戻す(見た目は変わらない)。
				const float turns = std::floor(wheelTarget_ / static_cast<float>(HUD_SLOT_COUNT)) * static_cast<float>(HUD_SLOT_COUNT);
				wheelTarget_ -= turns;
				wheel_       -= turns;
			}

			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				// 飛んでいる間は、入る先を空に見せる(魔法そのものはもう使える)。
				static const HudSlot EMPTY_SLOT;
				const HudSlot& slot     = (IsAcquireFlying() && i == acquire_.slot) ? EMPTY_SLOT : slots[i];
				const bool     selected = (i == selectedSlot);
				const bool     cooling  = slot.hasMagic && slot.cooldown > 0.0f;

				// 再使用待ちは魔法に付くので、前のフレームと同じ魔法のときだけ比べる(メニューで付け替えただけでは反応しない)。
				// 待ちが増えたら撃った、0 になったら待ちが終わった。
				if (slot.hasMagic && slot.iconIndex >= 0 && slot.iconIndex == prevSlotIcons_[i]) {
					if (slot.cooldown > prevSlotCooldowns_[i]) {
						castSlot_ = i;
						castTimer_.Start();
						StartBurst(i, MagicIconColor(slot.iconIndex), BURST_CAST_SCALE, BURST_CAST_SECONDS, BURST_CAST_ALPHA);
					} else if (prevSlotCooldowns_[i] > 0.0f && slot.cooldown <= 0.0f) {
						readyTimers_[i].Start();
						// 撃った輪が広がっている間は、そちらを残す
						if (!burstTimer_.IsPlaying(burstSeconds_)) {
							StartBurst(i, MagicIconColor(slot.iconIndex), BURST_READY_SCALE, BURST_READY_SECONDS, BURST_READY_ALPHA);
						}
					}
				}
				prevSlotIcons_[i]     = slot.hasMagic ? slot.iconIndex : -1;
				prevSlotCooldowns_[i] = slot.cooldown;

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
				if (slotArcs_[i]) {
					// 上から時計回りに減っていく。色は魔法に合わせる
					SetObjectActive(slotArcs_[i], cooling);
					if (auto* gauge = slotArcs_[i]->GetComponent<aq::ui::UICircleGaugeComponent>()) {
						gauge->fillAmount = slot.cooldownRate;
						gauge->color      = MagicIconColor(slot.iconIndex);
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
			LayoutAcquire();
		}


		void HudScreen::LayoutWheel()
		{
			constexpr float PI       = 3.14159265f;
			constexpr float STEP_RAD = 2.0f * PI / static_cast<float>(HUD_SLOT_COUNT);
			const bool      showKeys = !GameInput::Get().IsPadLastUsed();   // 番号はキーボードの 1〜3。パッドでは出さない

			// 入り: 全体が中心から少し広がりながら現れる
			const float enter     = EaseOut(enterTimer_.Rate(HUD_ENTER_WHEEL_SECONDS, HUD_ENTER_DELAY));
			const float wheelRate = HUD_ENTER_WHEEL_SCALE + (1.0f - HUD_ENTER_WHEEL_SCALE) * enter;
			const float radius    = WHEEL_RADIUS * wheelRate;

			// 輪は回り具合に合わせて回す(画面の y が下向きなので、正の角度は時計回り)。
			if (wheelRing_) {
				PlaceSquare(wheelRing_, WHEEL_CENTER_X, WHEEL_CENTER_Y, WHEEL_RING_SIZE * wheelRate);
				if (auto* transform = wheelRing_->GetComponent<aq::ui::UITransformComponent>()) {
					transform->rotation = -wheel_ * 360.0f / static_cast<float>(HUD_SLOT_COUNT);
					transform->alpha    = enter;
				}
			}

			// 選択中の丸の位置と大きさ(光を一緒に動かす)。まだ選択を受け取っていなければ上の位置
			float selectedX    = WHEEL_CENTER_X;
			float selectedY    = WHEEL_CENTER_Y - radius;
			float selectedSize = WHEEL_SLOT_SIZE_TOP * wheelRate;
			bool  burstShown   = false;

			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				// 上(-90 度)からの角度。スロット wheel_ が上に来る。
				const float offset = (static_cast<float>(i) - wheel_) * STEP_RAD;
				const float angle  = -0.5f * PI + offset;
				float       x      = WHEEL_CENTER_X + std::cos(angle) * radius;
				const float y      = WHEEL_CENTER_Y + std::sin(angle) * radius;

				// 上からのずれ(-π〜π)が小さいほど大きく。120 度で横の大きさ(なめらかに補間)。
				const float wrapped = std::remainder(offset, 2.0f * PI);
				float       k       = std::clamp(1.0f - std::fabs(wrapped) / STEP_RAD, 0.0f, 1.0f);
				k                   = k * k * (3.0f - 2.0f * k);
				float       size    = (WHEEL_SLOT_SIZE_SIDE + (WHEEL_SLOT_SIZE_TOP - WHEEL_SLOT_SIZE_SIDE) * k) * wheelRate;

				// 広がる輪は、弾む前の大きさから広げる(丸の弾みと一緒に脈打たないように)
				if (slotBurst_ && i == burstSlot_ && burstTimer_.IsPlaying(burstSeconds_)) {
					const float t = burstTimer_.Rate(burstSeconds_);
					PlaceSquare(slotBurst_, x, y, size * BURST_IMAGE_RATE * (1.0f + (burstScale_ - 1.0f) * EaseOut(t)));
					SetObjectAlpha(slotBurst_, burstAlpha_ * (1.0f - t) * enter);
					burstShown = true;
				}

				// 反応: 切り替えと待ちの終わりは弾み、撃つと沈み、撃てないと横に揺れる
				float pop = 1.0f + SLOT_READY_POP * Pulse(readyTimers_[i].Rate(SLOT_READY_SECONDS));
				if (i == arriveSlot_) { pop += ARRIVE_POP * Pulse(arriveTimer_.Rate(ARRIVE_SECONDS)); }
				if (i == castSlot_) { pop -= SLOT_CAST_PRESS * Pulse(castTimer_.Rate(SLOT_CAST_SECONDS)); }
				if (i == shownSelected_) {
					pop += SLOT_SELECT_POP * Pulse(selectTimer_.Rate(SLOT_SELECT_SECONDS, SLOT_SELECT_DELAY));
					x   += SLOT_DENY_SHIFT * Shake(denyTimer_.Rate(SLOT_DENY_SECONDS), SLOT_DENY_CYCLES);
				}
				slotPositions_[i] = { x, y };
				slotSizes_[i]     = size;
				size *= pop;
				if (i == shownSelected_) {
					selectedX    = x;
					selectedY    = y;
					selectedSize = size;
				}

				PlaceSquare(slotFrames_[i], x, y, size);
				PlaceSquare(slotFrameSels_[i], x, y, size);
				PlaceSquare(slotIcons_[i], x, y, size * WHEEL_ICON_RATE);
				PlaceSquare(slotDims_[i], x, y, size * WHEEL_DIM_RATE);
				PlaceSquare(slotArcs_[i], x, y, size * WHEEL_ARC_RATE);
				PlaceSquare(slotEmpties_[i], x, y, 0.0f);
				PlaceSquare(slotCooldowns_[i], x, y, 0.0f);
				SetTextScale(slotEmpties_[i], wheelRate * pop);
				SetTextScale(slotCooldowns_[i], wheelRate * pop);
				for (aq::ui::UIObject* object : { slotFrames_[i], slotFrameSels_[i], slotIcons_[i], slotDims_[i], slotEmpties_[i], slotCooldowns_[i], slotArcs_[i], slotKeys_[i] }) {
					SetObjectAlpha(object, enter);
				}

				if (slotKeys_[i]) {
					const float keyAngle = angle + WHEEL_KEY_TURN_DEG * PI / 180.0f;
					const float keyDist  = size * 0.5f + WHEEL_KEY_GAP;
					PlaceSquare(slotKeys_[i], x + std::cos(keyAngle) * keyDist, y + std::sin(keyAngle) * keyDist, 0.0f);
					if (auto* transform = slotKeys_[i]->GetComponent<aq::ui::UITransformComponent>()) {
						transform->active = showKeys;
					}
				}
			}

			if (!burstShown && slotBurst_) {
				if (auto* transform = slotBurst_->GetComponent<aq::ui::UITransformComponent>()) { transform->active = false; }
			} else if (slotBurst_) {
				if (auto* transform = slotBurst_->GetComponent<aq::ui::UITransformComponent>()) { transform->active = true; }
			}

			// 光は選択中の丸に付いて動き、ゆっくり明滅する。
			PlaceSquare(slotGlow_, selectedX, selectedY, WHEEL_GLOW_SIZE * selectedSize / WHEEL_SLOT_SIZE_TOP);
			SetImageAlpha(slotGlow_, WHEEL_GLOW_ALPHA + WHEEL_GLOW_ALPHA_SWING * std::sin(gaugeTime_ * WHEEL_GLOW_PULSE_SPEED));
			SetObjectAlpha(slotGlow_, enter);

			// 山形は上の位置を指したまま、切り替えたときに下へうなずく。
			if (wheelMarker_) {
				if (auto* transform = wheelMarker_->GetComponent<aq::ui::UITransformComponent>()) {
					const float nod = SLOT_SELECT_NOD * Pulse(selectTimer_.Rate(SLOT_SELECT_SECONDS, SLOT_SELECT_DELAY));
					transform->localPosition = {
						WHEEL_CENTER_X,
						WHEEL_CENTER_Y - radius - WHEEL_SLOT_SIZE_TOP * 0.5f - WHEEL_MARKER_GAP - transform->sizeDelta.y * 0.5f + nod,
						0.0f
					};
					transform->alpha = enter;
				}
			}
		}


		void HudScreen::SetActionPrompt(const bool visible, const float u, const float v, const GameAction action, const char* label)
		{
			if (visible && !promptShown_) { promptTimer_.Start(); }
			promptShown_ = visible;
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

			// 出るときは少し小さい所から現れる(文字は localScale が効かないので text の倍率で合わせる)。
			const float rate  = EaseOut(promptTimer_.Rate(PROMPT_POP_SECONDS));
			const float scale = PROMPT_POP_SCALE + (1.0f - PROMPT_POP_SCALE) * rate;
			for (aq::ui::UIObject* object : { actionPrompt_.glyph, actionPrompt_.keycap, actionPrompt_.keyText, actionPrompt_.label }) {
				if (!object) { continue; }
				if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) {
					transform->localScale = { scale, scale };
					transform->alpha      = rate;
				}
				SetTextScale(object, scale);
			}
		}


		void HudScreen::SetNotifications(const HudNotice* notices, const int32_t count)
		{
			const int32_t shownCount = (notices != nullptr) ? std::clamp(count, 0, HUD_NOTIFICATION_COUNT) : 0;
			const int32_t firstRow   = HUD_NOTIFICATION_COUNT - shownCount;   // 下の行から詰める(新しいものが下)

			// 前のフレームの行(番号と高さ)。行がずれても、同じ番号の高さを引き継ぐ。
			uint32_t prevIds[HUD_NOTIFICATION_COUNT];
			float    prevY[HUD_NOTIFICATION_COUNT];
			for (int32_t row = 0; row < HUD_NOTIFICATION_COUNT; ++row) {
				prevIds[row] = noticeIds_[row];
				prevY[row]   = noticeY_[row];
			}

			for (int32_t row = 0; row < HUD_NOTIFICATION_COUNT; ++row) {
				noticeIds_[row] = 0;
				aq::ui::UIObject* object = notificationTexts_[row];
				if (!object) { continue; }

				auto* transform = object->GetComponent<aq::ui::UITransformComponent>();
				if (!transform) { continue; }

				// 帯と線は、文字と同じ行の分だけ出す。
				const bool shown = (row >= firstRow);
				transform->active = shown;
				SetObjectActive(noticeShades_[row], shown);
				SetObjectActive(noticeLines_[row], shown);
				if (!shown) { continue; }

				const HudNotice& notice = notices[row - firstRow];
				if (shownNotifications_[row] != notice.text) {
					if (auto* text = object->GetComponent<aq::ui::UITextComponent>()) {
						text->content = notice.text;
					}
					shownNotifications_[row] = notice.text;
				}

				// 高さ: 初めて出た行はそのまま置き、押し上がった行は今の高さから滑らせる。
				float y = noticeBases_[row].y;
				for (int32_t i = 0; i < HUD_NOTIFICATION_COUNT; ++i) {
					if (prevIds[i] == notice.id && notice.id != 0) {
						y = Approach(prevY[i], noticeBases_[row].y, NOTICE_MOVE_SPEED, tickDt_, 0.5f);
						break;
					}
				}
				noticeIds_[row] = notice.id;
				noticeY_[row]   = y;

				const float in    = EaseOut(notice.age / NOTICE_IN_SECONDS);
				const float slide = -NOTICE_IN_SLIDE * (1.0f - in);
				const float alpha = std::min(in, std::clamp(notice.remaining / NOTICE_OUT_SECONDS, 0.0f, 1.0f));
				PlaceNoticePart(object, noticeBases_[row].x + slide, y, alpha);
				PlaceNoticePart(noticeShades_[row], noticeShadeX_[row] + slide, y, alpha);
				PlaceNoticePart(noticeLines_[row], noticeLineX_[row] + slide, y, alpha);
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
				transform->alpha           = std::clamp(item.alpha, 0.0f, 1.0f);

				if (auto* text = object->GetComponent<aq::ui::UITextComponent>()) {
					if (shownFloatingTexts_[i] != item.text) {
						text->content          = item.text;
						shownFloatingTexts_[i] = item.text;
					}
					// 色は数値なら白、「無効」なら灰。薄くするのは transform の alpha(縁も一緒に消える)。
					text->color = { item.color.x, item.color.y, item.color.z, 1.0f };
					text->scale = FLOAT_POP_SCALE + (1.0f - FLOAT_POP_SCALE) * EaseOut(item.age / FLOAT_POP_SECONDS);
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

			// 位置と大きさは JSON の値を使う
			const auto readCell = [](aq::ui::UIObject* object) -> Cell
				{
					Cell cell;
					if (!object) { return cell; }
					if (const auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) {
						cell.position = { transform->localPosition.x, transform->localPosition.y };
						cell.size     = transform->sizeDelta.x;
					}
					return cell;
				};

			dim_  = Resolve(FindHandle("Dim"));
			body_ = Resolve(FindHandle("Body"));
			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				const std::string index = std::to_string(i);
				slotFrames_[i]     = Resolve(FindHandle("SlotFrame" + index));
				slotIcons_[i]      = Resolve(FindHandle("SlotIcon" + index));
				slotEmpties_[i]    = Resolve(FindHandle("SlotEmpty" + index));
				slotCells_[i]      = readCell(slotFrames_[i]);
				shownSlotIcons_[i] = -2;
			}
			for (int32_t i = 0; i < MAGIC_MENU_OWNED_COUNT; ++i) {
				const std::string index = std::to_string(i);
				ownedFrames_[i]     = Resolve(FindHandle("OwnedFrame" + index));
				ownedIcons_[i]      = Resolve(FindHandle("OwnedIcon" + index));
				ownedBadges_[i]     = Resolve(FindHandle("OwnedBadge" + index));
				ownedCells_[i]      = readCell(ownedFrames_[i]);
				shownOwnedIcons_[i] = -2;
				shownOwnedSlots_[i] = 0;
			}
			cursor_     = Resolve(FindHandle("Cursor"));
			cursorGlow_ = Resolve(FindHandle("CursorGlow"));
			slotTarget_ = Resolve(FindHandle("SlotTarget"));
			flyIcon_    = Resolve(FindHandle("FlyIcon"));
			detailIcon_ = Resolve(FindHandle("DetailIcon"));
			detailName_ = Resolve(FindHandle("DetailName"));
			detailLine_ = Resolve(FindHandle("DetailLine"));
			detailHint_ = Resolve(FindHandle("DetailHint"));
			shownHint_.clear();
			for (int32_t i = 0; i < MAGIC_MENU_DETAIL_COUNT; ++i) {
				const std::string index = std::to_string(i);
				detailKeys_[i]   = Resolve(FindHandle("DetailKey" + index));
				detailValues_[i] = Resolve(FindHandle("DetailValue" + index));
				shownDetailValues_[i].clear();
			}
			detailNameX_  = readCell(detailName_).position.x;
			detailKeyX_   = readCell(detailKeys_[0]).position.x;
			detailValueX_ = readCell(detailValues_[0]).position.x;
			shownDetailName_.clear();
			shownDetailIcon_ = -2;

			hasView_     = false;
			targetAlpha_ = 0.0f;
			time_        = 0.0f;
			for (UiTimer* timer : { &closeTimer_, &detailTimer_, &assignTimer_, &popTimer_, &clearTimer_ }) { timer->Stop(); }

			// 最初の 1 フレームは値を受け取る前に描かれるので、消えた状態から始める(11 §18.1)。
			openTimer_.Start();
			SetObjectAlpha(dim_, 0.0f);
			SetObjectAlpha(body_, 0.0f);
		}


		namespace
		{
			/** 画像の色を書く(不透明度は元のまま) */
			void SetImageColor(aq::ui::UIObject* object, const aq::math::Vector4& color)
			{
				if (!object) { return; }
				if (auto* image = object->GetComponent<aq::ui::UIImageComponent>()) { image->color = { color.x, color.y, color.z, 1.0f }; }
			}

			/** アイコンの画像の切り出し(アトラスの番号)を書く。番号が範囲外なら隠す。shown は出している番号(変わったときだけ書く) */
			void SetIcon(aq::ui::UIObject* object, int32_t& shown, const int32_t iconIndex)
			{
				const bool show = (iconIndex >= 0 && iconIndex < ICON_ATLAS_COLS * ICON_ATLAS_ROWS);
				SetObjectActive(object, show);
				if (!show) { shown = -1; return; }
				if (shown == iconIndex || !object) { return; }
				SetIconImage(object, iconIndex);
				shown = iconIndex;
			}

			/** 文字を書く(変わったときだけ) */
			void SetText(aq::ui::UIObject* object, std::string& shown, const std::string& content)
			{
				if (!object || shown == content) { return; }
				if (auto* text = object->GetComponent<aq::ui::UITextComponent>()) { text->content = content; }
				shown = content;
			}

			/** 要素の x と不透明度を書く(滑り込みに使う) */
			void SetSlide(aq::ui::UIObject* object, const float x, const float alpha)
			{
				if (!object) { return; }
				if (auto* transform = object->GetComponent<aq::ui::UITransformComponent>()) {
					transform->localPosition.x = x;
					transform->alpha           = alpha;
				}
			}
		}


		void MagicMenuScreen::SetView(const MagicMenuView& view)
		{
			const bool slotsFocused = (view.focus == MAGIC_MENU_FOCUS_SLOTS);

			// 飛んでいる間は、丸の色・アイコン・番号を前のままにし、着いたコマで替える
			if (assignTimer_.IsPlaying(MENU_ASSIGN_SECONDS)) {
				view_ = view;
				return;
			}

			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				const bool filled = (view.slotIcons[i] >= 0);
				SetImageColor(slotFrames_[i], filled ? view.slotColors[i] : MENU_EMPTY_SLOT_COLOR);
				SetIcon(slotIcons_[i], shownSlotIcons_[i], view.slotIcons[i]);
				SetObjectActive(slotEmpties_[i], !filled);
			}

			for (int32_t i = 0; i < MAGIC_MENU_OWNED_COUNT; ++i) {
				// まだ持っていないマスは、暗い輪だけを出す(あといくつ集められるかが分かる)
				const bool valid = (view.ownedIcons[i] >= 0);
				SetImageColor(ownedFrames_[i], valid ? view.ownedColors[i] : MENU_EMPTY_OWNED_COLOR);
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

			// 詳細: カーソルの魔法 1 つだけ文字で出す(11 §11.4)。替わったら滑り込ませる(最初は画面と一緒に出るので動かさない)。
			if (hasView_ && view.detailName != shownDetailName_) { detailTimer_.Start(); }
			SetText(detailName_, shownDetailName_, view.detailName);
			SetIcon(detailIcon_, shownDetailIcon_, view.detailIcon);
			if (detailName_) {
				if (auto* text = detailName_->GetComponent<aq::ui::UITextComponent>()) {
					text->color = (view.detailIcon >= 0) ? MagicIconColor(view.detailIcon) : aq::math::Vector4(0.55f, 0.53f, 0.50f, 1.0f);
				}
			}
			for (int32_t i = 0; i < MAGIC_MENU_DETAIL_COUNT; ++i) {
				SetText(detailValues_[i], shownDetailValues_[i], view.detailValues[i]);
				SetObjectActive(detailKeys_[i], !view.detailValues[i].empty());
				SetObjectActive(detailValues_[i], !view.detailValues[i].empty());
			}

			SetText(detailHint_, shownHint_, (view.detailIcon >= 0) ? "" : !slotsFocused ? "宝箱から手に入る" : (view.ownedCount > 0) ? "所持魔法から選んでセットできる" : "宝箱を開けると魔法が手に入る");

			// 操作ガイド(11 §13)。スロット欄は決定・外す・閉じる、所持魔法欄はセット・戻る。効かない操作は出さない
			if (slotsFocused && view.ownedCount == 0) {
				SetPrompts({ { GameAction::MagicMenu, "閉じる" } });
			} else if (slotsFocused && view.slotIcons[view.slotCursor] < 0) {
				SetPrompts({ { GameAction::Confirm, "決定" }, { GameAction::MagicMenu, "閉じる" } });
			} else if (slotsFocused) {
				SetPrompts({ { GameAction::Confirm, "決定" }, { GameAction::Attack, "外す" }, { GameAction::MagicMenu, "閉じる" } });
			} else if (view.ownedIcons[view.ownedCursor] < 0) {
				SetPrompts({ { GameAction::MagicMenu, "戻る" } });
			} else {
				SetPrompts({ { GameAction::Confirm, "セット" }, { GameAction::MagicMenu, "戻る" } });
			}

			view_ = view;
			if (!hasView_) {
				// 最初は滑らせず、カーソルを合わせる
				cursorNow_ = slotsFocused ? slotCells_[view.slotCursor] : ownedCells_[view.ownedCursor];
				hasView_   = true;
			}
		}


		void MagicMenuScreen::PlayAssign(const int32_t ownedIndex, const int32_t slot)
		{
			if (ownedIndex < 0 || ownedIndex >= MAGIC_MENU_OWNED_COUNT || slot < 0 || slot >= HUD_SLOT_COUNT) { return; }
			SetIconImage(flyIcon_, view_.ownedIcons[ownedIndex]);
			assignFrom_ = ownedIndex;
			assignTo_   = slot;
			clearTimer_.Stop();
			popTimer_.Stop();
			assignTimer_.Start();
		}


		void MagicMenuScreen::PlayClear(const int32_t slot, const int32_t iconIndex)
		{
			if (slot < 0 || slot >= HUD_SLOT_COUNT || iconIndex < 0) { return; }
			SetIconImage(flyIcon_, iconIndex);
			assignTo_ = slot;
			assignTimer_.Stop();
			popTimer_.Stop();
			clearTimer_.Start();
		}


		void MagicMenuScreen::BeginClose()
		{
			if (closeTimer_.GetTime() < 0.0f) { closeTimer_.Start(); }
		}


		bool MagicMenuScreen::IsCloseFinished() const
		{
			return closeTimer_.GetTime() >= MENU_CLOSE_SECONDS;
		}


		void MagicMenuScreen::OnUpdate(const float dt)
		{
			PromptedScreen::OnUpdate(dt);

			time_ += dt;
			// 開いた直後は、画像とフォントの読み込みで 1 フレームが長くなることがある。動きが飛ばないよう、進める量を抑える。
			openTimer_.Update(std::min(dt, HUD_ENTER_MAX_DT));
			for (UiTimer* timer : { &closeTimer_, &detailTimer_, &assignTimer_, &popTimer_, &clearTimer_ }) { timer->Update(dt); }

			// 出入り: 開くときは左から滑り込み、閉じるときは少し戻りながら消える
			{
				const bool  closing = (closeTimer_.GetTime() >= 0.0f);
				const float in      = EaseOut(openTimer_.Rate(MENU_OPEN_SECONDS, MENU_OPEN_DELAY));
				const float out     = closing ? EaseIn(closeTimer_.Rate(MENU_CLOSE_SECONDS)) : 0.0f;
				const float alpha   = in * (1.0f - out);
				SetObjectAlpha(dim_, EaseOut(openTimer_.Rate(MENU_DIM_SECONDS)) * (1.0f - out));
				SetSlide(body_, -MENU_OPEN_SLIDE * (1.0f - in) - MENU_CLOSE_SLIDE * out, alpha);
			}
			if (!hasView_) { return; }

			const bool slotsFocused = (view_.focus == MAGIC_MENU_FOCUS_SLOTS);

			// カーソル: 選んだ丸へ滑る。欄を移るときは大きさも変わる。
			const Cell& goal = slotsFocused ? slotCells_[view_.slotCursor] : ownedCells_[view_.ownedCursor];
			if (!assignTimer_.IsPlaying(MENU_ASSIGN_SECONDS)) {
				cursorNow_.position.x = Approach(cursorNow_.position.x, goal.position.x, MENU_CURSOR_SPEED, dt, 0.3f);
				cursorNow_.position.y = Approach(cursorNow_.position.y, goal.position.y, MENU_CURSOR_SPEED, dt, 0.3f);
				cursorNow_.size       = Approach(cursorNow_.size, goal.size, MENU_CURSOR_SPEED, dt, 0.1f);
			}
			const float cursorSize = cursorNow_.size * MENU_CURSOR_RATE;
			// セットしている間は、飛ぶアイコンだけを見せる(カーソルも一緒に動くと、何が動いたか分からない)
			float cursorAlpha = 1.0f;
			if (assignTimer_.IsPlaying(MENU_ASSIGN_SECONDS)) {
				cursorAlpha = 1.0f - assignTimer_.Rate(MENU_CURSOR_HIDE);
				if (cursorAlpha <= 0.0f) { cursorNow_ = goal; }
			} else if (popTimer_.IsPlaying(MENU_CURSOR_SHOW)) {
				cursorAlpha = popTimer_.Rate(MENU_CURSOR_SHOW);
			}
			SetObjectAlpha(cursor_, cursorAlpha);
			SetObjectAlpha(cursorGlow_, cursorAlpha);
			PlaceSquare(cursor_, cursorNow_.position.x, cursorNow_.position.y, cursorSize);
			PlaceSquare(cursorGlow_, cursorNow_.position.x, cursorNow_.position.y, cursorSize * MENU_GLOW_RATE);
			SetImageAlpha(cursorGlow_, WHEEL_GLOW_ALPHA + WHEEL_GLOW_ALPHA_SWING * std::sin(time_ * WHEEL_GLOW_PULSE_SPEED));

			// 入れる先のスロットの輪
			targetAlpha_ = Approach(targetAlpha_, slotsFocused ? 0.0f : 1.0f, MENU_TARGET_SPEED, dt, 0.01f);
			{
				const Cell& target = slotCells_[view_.slotCursor];
				PlaceSquare(slotTarget_, target.position.x, target.position.y, target.size * MENU_TARGET_RATE);
				SetObjectAlpha(slotTarget_, targetAlpha_);
			}

			// アイコン: カーソルのあるものは少し大きく。
			const bool  flying    = assignTimer_.IsPlaying(MENU_ASSIGN_SECONDS);
			if (assignTimer_.GetTime() >= MENU_ASSIGN_SECONDS) {
				assignTimer_.Stop();
				popTimer_.Start();
			}
			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				const bool  selected = slotsFocused && (i == view_.slotCursor);
				const float pop      = (i == assignTo_) ? 1.0f + MENU_POP * Pulse(popTimer_.Rate(MENU_POP_SECONDS)) : 1.0f;
				PlaceSquare(slotFrames_[i], slotCells_[i].position.x, slotCells_[i].position.y, slotCells_[i].size * pop);
				PlaceSquare(slotIcons_[i], slotCells_[i].position.x, slotCells_[i].position.y,
				            slotCells_[i].size * MENU_ICON_RATE * (selected ? MENU_ICON_SELECTED : 1.0f) * pop);
			}
			for (int32_t i = 0; i < MAGIC_MENU_OWNED_COUNT; ++i) {
				const bool selected = !slotsFocused && (i == view_.ownedCursor);
				PlaceSquare(ownedIcons_[i], ownedCells_[i].position.x, ownedCells_[i].position.y,
				            ownedCells_[i].size * MENU_ICON_RATE * (selected ? MENU_ICON_SELECTED : 1.0f));
			}

			// 飛ぶアイコン(セット)と、縮んで消えるアイコン(外す)
			const bool clearing = clearTimer_.IsPlaying(MENU_CLEAR_SECONDS);
			SetObjectActive(flyIcon_, flying || clearing);
			for (int32_t i = 0; i < HUD_SLOT_COUNT; ++i) {
				// 飛んでくるアイコンと重ならないよう、入る先の中身(前の魔法か「+」)は近づくにつれて消す
				const float rest = (flying && i == assignTo_) ? 1.0f - EaseOut(assignTimer_.Rate(MENU_ASSIGN_SECONDS)) : 1.0f;
				SetObjectAlpha(slotIcons_[i], rest);
				SetObjectAlpha(slotEmpties_[i], rest);
			}
			if (flying) {
				const float t    = EaseOut(assignTimer_.Rate(MENU_ASSIGN_SECONDS));
				const Cell& from = ownedCells_[assignFrom_];
				const Cell& to   = slotCells_[assignTo_];
				PlaceSquare(flyIcon_, from.position.x + (to.position.x - from.position.x) * t - MENU_ASSIGN_ARC * 4.0f * t * (1.0f - t),
				            from.position.y + (to.position.y - from.position.y) * t, (from.size + (to.size - from.size) * t) * MENU_ICON_RATE);
				SetObjectAlpha(flyIcon_, 1.0f);
			} else if (clearing) {
				const float t  = EaseIn(clearTimer_.Rate(MENU_CLEAR_SECONDS));
				const Cell& at = slotCells_[assignTo_];
				PlaceSquare(flyIcon_, at.position.x, at.position.y, std::max(1.0f, at.size * MENU_ICON_RATE * (1.0f - 0.6f * t)));
				SetObjectAlpha(flyIcon_, 1.0f - t);
			}

			// 詳細: 替わったら、アイコンが少し大きくなり、文字が上の行から順に右から滑り込む
			{
				const float open = EaseOut(openTimer_.Rate(MENU_OPEN_SECONDS, MENU_DETAIL_OPEN_DELAY));
				const float icon = EaseOut(detailTimer_.Rate(MENU_DETAIL_SECONDS)) * open;
				SetObjectAlpha(detailLine_, open);
				SetObjectAlpha(detailHint_, icon);
				if (detailIcon_) {
					if (auto* transform = detailIcon_->GetComponent<aq::ui::UITransformComponent>()) {
						const float scale = MENU_DETAIL_ICON + (1.0f - MENU_DETAIL_ICON) * icon;
						transform->localScale = { scale, scale };
						transform->alpha      = icon;
					}
				}
				SetSlide(detailName_, detailNameX_ + MENU_DETAIL_SLIDE * (1.0f - icon), icon);
				for (int32_t i = 0; i < MAGIC_MENU_DETAIL_COUNT; ++i) {
					const float rate = EaseOut(detailTimer_.Rate(MENU_DETAIL_SECONDS, MENU_DETAIL_STAGGER * static_cast<float>(i + 1))) * open;
					SetSlide(detailKeys_[i], detailKeyX_ + MENU_DETAIL_SLIDE * (1.0f - rate), rate);
					SetSlide(detailValues_[i], detailValueX_ + MENU_DETAIL_SLIDE * (1.0f - rate), rate);
				}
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

			dim_        = Resolve(FindHandle("Dim"));
			band_       = Resolve(FindHandle("Band"));
			lineTop_    = Resolve(FindHandle("BandLineTop"));
			lineBottom_ = Resolve(FindHandle("BandLineBottom"));
			body_       = Resolve(FindHandle("Body"));
			guide_      = Resolve(FindHandle("Guide"));
			underline_  = Resolve(FindHandle("Underline"));
			texts_[QUIT_CURSOR_YES] = Resolve(FindHandle("YesText"));
			texts_[QUIT_CURSOR_NO]  = Resolve(FindHandle("NoText"));

			bandHeight_ = 0.0f;
			if (band_) {
				if (const auto* transform = band_->GetComponent<aq::ui::UITransformComponent>()) { bandHeight_ = transform->sizeDelta.y; }
			}

			// 最初は「いいえ」(誤って終了しないため。11 §6.1)。
			cursor_ = QUIT_CURSOR_NO;
			for (int32_t i = 0; i < QUIT_CURSOR_COUNT; ++i) {
				textX_[i]   = ReadPosition(texts_[i]).x;
				weights_[i] = (i == cursor_) ? 1.0f : 0.0f;
			}
			underlineX_ = textX_[cursor_];

			openTimer_.Start();
			closeTimer_.Stop();
			Layout();
		}


		void QuitConfirmScreen::SetCursor(const int32_t index)
		{
			if (index >= 0 && index < QUIT_CURSOR_COUNT) { cursor_ = index; }
		}


		void QuitConfirmScreen::BeginClose()
		{
			if (closeTimer_.GetTime() < 0.0f) { closeTimer_.Start(); }
		}


		bool QuitConfirmScreen::IsCloseFinished() const
		{
			return closeTimer_.GetTime() >= QUIT_CLOSE_SECONDS;
		}


		void QuitConfirmScreen::OnUpdate(const float dt)
		{
			PromptedScreen::OnUpdate(dt);

			openTimer_.Update(std::min(dt, HUD_ENTER_MAX_DT));
			closeTimer_.Update(dt);
			for (int32_t i = 0; i < QUIT_CURSOR_COUNT; ++i) {
				weights_[i] = Approach(weights_[i], (i == cursor_) ? 1.0f : 0.0f, ITEM_MOVE_SPEED, dt, 0.005f);
			}
			underlineX_ = Approach(underlineX_, textX_[cursor_], ITEM_MOVE_SPEED, dt, 0.3f);
			Layout();
		}


		void QuitConfirmScreen::Layout()
		{
			// 帯は上下に開き、文字は少し遅れて出る。閉じるときは高さを保ったまま一緒に消える(縮めると、文字が帯の外に残る)
			const bool  closing = (closeTimer_.GetTime() >= 0.0f);
			const float out     = closing ? EaseIn(closeTimer_.Rate(QUIT_CLOSE_SECONDS)) : 0.0f;
			const float spread  = EaseOut(openTimer_.Rate(QUIT_OPEN_SECONDS));
			const float open    = spread * (1.0f - out);
			const float texts   = EaseOut(openTimer_.Rate(QUIT_TEXT_SECONDS, QUIT_TEXT_DELAY)) * (1.0f - out);
			const float height  = bandHeight_ * spread;

			SetObjectAlpha(dim_, open);
			SetObjectAlpha(band_, 1.0f - out);
			SetObjectAlpha(body_, texts);
			SetObjectAlpha(guide_, texts);
			if (band_) {
				if (auto* transform = band_->GetComponent<aq::ui::UITransformComponent>()) { transform->sizeDelta.y = height; }
			}
			aq::ui::UIObject* lines[2] = { lineTop_, lineBottom_ };
			for (int32_t i = 0; i < 2; ++i) {
				if (!lines[i]) { continue; }
				if (auto* transform = lines[i]->GetComponent<aq::ui::UITransformComponent>()) {
					transform->localPosition.y = (i == 0 ? -0.5f : 0.5f) * height;
					transform->alpha           = open;
				}
			}

			for (int32_t i = 0; i < QUIT_CURSOR_COUNT; ++i) { SetItemWeight(texts_[i], weights_[i]); }
			if (underline_) {
				if (auto* transform = underline_->GetComponent<aq::ui::UITransformComponent>()) { transform->localPosition.x = underlineX_; }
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
			dim_        = Resolve(FindHandle("Dim"));
			shade_      = Resolve(FindHandle("CenterShade"));
			header_     = Resolve(FindHandle("Header"));
			headerLine_ = Resolve(FindHandle("HeaderLine"));
			underline_  = Resolve(FindHandle("Underline"));
			guide_      = Resolve(FindHandle("Guide"));

			// 入場時は先頭(もう一度)を選んだ見た目にする。
			cursor_ = MENU_RETRY;
			for (int32_t i = 0; i < RESULT_MENU_COUNT; ++i) {
				itemY_[i]   = ReadPosition(items_[i]).y;
				weights_[i] = (i == cursor_) ? 1.0f : 0.0f;
			}
			underlineOffset_ = ReadPosition(underline_).y - itemY_[MENU_RETRY];
			underlineY_      = itemY_[cursor_];
			headerSpacing_   = 0.0f;
			if (header_) {
				if (const auto* text = header_->GetComponent<aq::ui::UITextComponent>()) { headerSpacing_ = text->letterSpacing; }
			}

			enterTimer_.Start();
			Layout();
		}


		void ResultMenuScreen::SetCursor(const int32_t index)
		{
			if (index >= 0 && index < RESULT_MENU_COUNT) { cursor_ = index; }
		}


		void ResultMenuScreen::OnUpdate(const float dt)
		{
			PromptedScreen::OnUpdate(dt);

			enterTimer_.Update(std::min(dt, HUD_ENTER_MAX_DT));
			for (int32_t i = 0; i < RESULT_MENU_COUNT; ++i) {
				weights_[i] = Approach(weights_[i], (i == cursor_) ? 1.0f : 0.0f, ITEM_MOVE_SPEED, dt, 0.005f);
			}
			underlineY_ = Approach(underlineY_, itemY_[cursor_], ITEM_MOVE_SPEED, dt, 0.3f);
			Layout();
		}


		void ResultMenuScreen::Layout()
		{
			SetObjectAlpha(dim_, EaseOut(enterTimer_.Rate(RESULT_DIM_SECONDS)));
			SetObjectAlpha(shade_, EaseOut(enterTimer_.Rate(RESULT_DIM_SECONDS)));

			// 見出しは、広い字間から詰まりながら現れる。下の線は中央から左右へ伸びる
			if (header_) {
				const float rate = enterTimer_.Rate(RESULT_HEADER_SECONDS, RESULT_HEADER_DELAY);
				SetObjectAlpha(header_, EaseOut(rate));
				if (auto* text = header_->GetComponent<aq::ui::UITextComponent>()) {
					text->letterSpacing = headerSpacing_ + RESULT_HEADER_SPACING * (1.0f - EaseOut(rate));
				}
			}
			if (headerLine_) {
				if (auto* transform = headerLine_->GetComponent<aq::ui::UITransformComponent>()) {
					const float rate = EaseOut(enterTimer_.Rate(RESULT_LINE_SECONDS, RESULT_LINE_DELAY));
					transform->localScale.x = std::max(rate, 0.01f);
					transform->alpha        = rate;
				}
			}

			const float menu = EaseOut(enterTimer_.Rate(RESULT_MENU_SECONDS, RESULT_MENU_DELAY));
			for (int32_t i = 0; i < RESULT_MENU_COUNT; ++i) {
				SetItemWeight(items_[i], weights_[i]);
				SetObjectAlpha(items_[i], menu);
			}
			if (underline_) {
				if (auto* transform = underline_->GetComponent<aq::ui::UITransformComponent>()) {
					transform->localPosition.y = underlineY_ + underlineOffset_;
					transform->alpha           = menu;
				}
			}
			SetObjectAlpha(guide_, menu);
		}


		void ClearScreen::OnEnter()
		{
			ResultMenuScreen::OnEnter();
			for (int32_t i = 0; i < CLEAR_STAT_COUNT; ++i) {
				statKeys_[i]   = Resolve(FindHandle("StatKey" + std::to_string(i)));
				statValues_[i] = Resolve(FindHandle("StatValue" + std::to_string(i)));
				statLines_[i]  = Resolve(FindHandle("StatLine" + std::to_string(i)));
			}
			statKeyX_   = ReadPosition(statKeys_[0]).x;
			statValueX_ = ReadPosition(statValues_[0]).x;
			LayoutStats();
		}


		void ClearScreen::OnUpdate(const float dt)
		{
			ResultMenuScreen::OnUpdate(dt);
			LayoutStats();
		}


		void ClearScreen::LayoutStats()
		{
			for (int32_t i = 0; i < CLEAR_STAT_COUNT; ++i) {
				const float rate  = EaseOut(enterTimer_.Rate(RESULT_STAT_SECONDS, RESULT_STAT_DELAY + RESULT_STAT_STAGGER * static_cast<float>(i)));
				const float shift = RESULT_STAT_SLIDE * (1.0f - rate);
				SetSlide(statKeys_[i], statKeyX_ - shift, rate);
				SetSlide(statValues_[i], statValueX_ + shift, rate);
				SetObjectAlpha(statLines_[i], rate);
			}
		}


		void ClearScreen::SetStats(const ClearStats& stats)
		{
			const int32_t totalSeconds = static_cast<int32_t>(stats.seconds);

			char time[32];
			std::snprintf(time, sizeof(time), "%d:%02d", totalSeconds / 60, totalSeconds % 60);

			const std::string values[CLEAR_STAT_COUNT] = { time, std::to_string(stats.kills), std::to_string(stats.level), std::to_string(stats.magics) };
			for (int32_t i = 0; i < CLEAR_STAT_COUNT; ++i) {
				if (!statValues_[i]) { continue; }
				if (auto* text = statValues_[i]->GetComponent<aq::ui::UITextComponent>()) { text->content = values[i]; }
			}
		}
	}
}
