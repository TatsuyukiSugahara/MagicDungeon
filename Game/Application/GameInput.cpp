#include "stdafx.h"
#include "GameInput.h"



namespace app
{
	GameInput* GameInput::sInstance_ = nullptr;


	void GameInput::Initialize()
	{
		if (!sInstance_) sInstance_ = new GameInput();
	}


	void GameInput::Finalize()
	{
		if (sInstance_) { delete sInstance_; sInstance_ = nullptr; }
	}


	GameInput::GameInput()
	{
		SetupMaps();
#if defined(AQ_PLATFORM_UWP)
		// Xbox(UWP)はキーボードが無いのでゲームパッドマップを既定にする
		// (左スティック=移動 / 右スティック=カメラ / D-Pad=移動)。
		UseGamepadMap();
		padLastUsed_ = true;
#else
		UseKeyboardMap();
#endif
	}


	void GameInput::UpdateLastDevice()
	{
		using namespace aq::hid;

		// パッドを先に見る(同じフレームに両方なら、パッドを優先)
		const uint32_t buttonCount = PadState::BUTTON_COUNT;
		for (uint32_t i = 0; i < buttonCount; ++i) {
			if (IsPadPressed(0, static_cast<PadButton>(i))) { padLastUsed_ = true; return; }
		}
		const float STICK_THRESHOLD = 0.5f;
		if (std::fabs(GetPadAxis(0, PadAxis::LX)) > STICK_THRESHOLD || std::fabs(GetPadAxis(0, PadAxis::LY)) > STICK_THRESHOLD) {
			padLastUsed_ = true;
			return;
		}

		for (uint32_t i = 1; i < KeyboardState::KEY_COUNT; ++i) {
			if (IsKeyPressed(static_cast<KeyBoardType>(i))) { padLastUsed_ = false; return; }
		}
		if (IsMousePressed(MouseButton::Left) || IsMousePressed(MouseButton::Right)) { padLastUsed_ = false; }
	}


	float GameInput::GetTriggerMax(uint32_t padIndex) const
	{
		const float left  = aq::hid::GetPadAxis(padIndex, aq::hid::PadAxis::LTrigger);
		const float right = aq::hid::GetPadAxis(padIndex, aq::hid::PadAxis::RTrigger);
		return (left > right) ? left : right;
	}


	void GameInput::SetupMaps()
	{
		using namespace aq::hid;

		keyboardMap_.Bind(GameAction::MoveLeft,     BindKey(KeyBoardType::A));
		keyboardMap_.Bind(GameAction::MoveRight,    BindKey(KeyBoardType::D));
		keyboardMap_.Bind(GameAction::MoveForward,  BindKey(KeyBoardType::W));
		keyboardMap_.Bind(GameAction::MoveBackward, BindKey(KeyBoardType::S));
		keyboardMap_.Bind(GameAction::LookLeft,     BindKey(KeyBoardType::Left));
		keyboardMap_.Bind(GameAction::LookRight,    BindKey(KeyBoardType::Right));
		keyboardMap_.Bind(GameAction::LookUp,       BindKey(KeyBoardType::Up));
		keyboardMap_.Bind(GameAction::LookDown,     BindKey(KeyBoardType::Down));
		keyboardMap_.Bind(GameAction::Confirm,      BindKey(KeyBoardType::Space));
		// キーボードマップ使用時 (デスクトップ既定) でもパッド 0 を併用できるように、
		// スティックに加えてボタンも重ねて登録する (Bind は同一アクションへ複数積める)。
		// これが無いとデスクトップでは A ボタン (Confirm) が一度も効かない。
		keyboardMap_.Bind(GameAction::Confirm,      BindPad(PadButton::A));
		keyboardMap_.Bind(GameAction::MoveLeft,     BindPad(PadButton::DLeft));
		keyboardMap_.Bind(GameAction::MoveRight,    BindPad(PadButton::DRight));
		keyboardMap_.Bind(GameAction::MoveForward,  BindPad(PadButton::DUp));
		keyboardMap_.Bind(GameAction::MoveBackward, BindPad(PadButton::DDown));
		keyboardMap_.BindStick(GameAction::Move,    BindLStick());

		// マジックダンジョン用(01_ゲームルール設計.md §1)。
		// KeyBoardType に J / K / Q / E が無いので、エンジンは変えずに、ある範囲のキーとマウスで割り当てる
		// (2026-12-07 に決定。Tab は後でエンジンに足した。11 §1)。矢印キーはカメラ(視点)に使うので、攻撃と魔法はキー(Enter / G)とマウスのボタンを併用する。
		// スロットの前後切り替え(SlotPrev / SlotNext)のキーは P4 で決める(今はパッドだけ)。
		keyboardMap_.Bind(GameAction::Slot1,        BindKey(KeyBoardType::Num1));
		keyboardMap_.Bind(GameAction::Slot2,        BindKey(KeyBoardType::Num2));
		keyboardMap_.Bind(GameAction::Slot3,        BindKey(KeyBoardType::Num3));
		keyboardMap_.Bind(GameAction::Attack,       BindKey(KeyBoardType::Enter));
		keyboardMap_.Bind(GameAction::Attack,       BindMouse(MouseButton::Left));
		keyboardMap_.Bind(GameAction::CastMagic,    BindKey(KeyBoardType::G));
		keyboardMap_.Bind(GameAction::CastMagic,    BindMouse(MouseButton::Right));
		keyboardMap_.Bind(GameAction::Menu,         BindKey(KeyBoardType::Escape));
		keyboardMap_.Bind(GameAction::MagicMenu,    BindKey(KeyBoardType::Tab));      // 魔法メニュー(11 §5)
		keyboardMap_.Bind(GameAction::Walk,         BindKey(KeyBoardType::Shift));   // 押している間は歩く(09 §12 段4-4)
		keyboardMap_.Bind(GameAction::OpenChest,    BindKey(KeyBoardType::E));       // 宝箱の長押し(パッドは R2 / L2 を GetTriggerMax で読む。10 §2.1)
		keyboardMap_.Bind(GameAction::Interact,     BindKey(KeyBoardType::E));       // 階段(パッドは同じく R2 / L2)
		// 回避。Space と A は画面の決定(Confirm)にも使うが、遊んでいる間は回避だけに効く(12 §2.2)。
		keyboardMap_.Bind(GameAction::Dodge,        BindKey(KeyBoardType::Space));
		keyboardMap_.Bind(GameAction::Dodge,        BindPad(PadButton::A));
		keyboardMap_.Bind(GameAction::Attack,       BindPad(PadButton::X));
		keyboardMap_.Bind(GameAction::CastMagic,    BindPad(PadButton::B));
		keyboardMap_.Bind(GameAction::SlotPrev,     BindPad(PadButton::LB));
		keyboardMap_.Bind(GameAction::SlotNext,     BindPad(PadButton::RB));
		keyboardMap_.Bind(GameAction::Menu,         BindPad(PadButton::Start));
		keyboardMap_.Bind(GameAction::MagicMenu,    BindPad(PadButton::Y));

		gamepadMap_.Bind(GameAction::MoveLeft,     BindPad(PadButton::DLeft));
		gamepadMap_.Bind(GameAction::MoveRight,    BindPad(PadButton::DRight));
		gamepadMap_.Bind(GameAction::MoveForward,  BindPad(PadButton::DUp));
		gamepadMap_.Bind(GameAction::MoveBackward, BindPad(PadButton::DDown));
		gamepadMap_.Bind(GameAction::Confirm,      BindPad(PadButton::A));
		gamepadMap_.BindStick(GameAction::Move,    BindLStick());
		gamepadMap_.BindStick(GameAction::Look,    BindRStick());

		// マジックダンジョン用(キーボードが無い環境なのでパッドだけ)。
		gamepadMap_.Bind(GameAction::Attack,       BindPad(PadButton::X));
		gamepadMap_.Bind(GameAction::CastMagic,    BindPad(PadButton::B));
		gamepadMap_.Bind(GameAction::SlotPrev,     BindPad(PadButton::LB));
		gamepadMap_.Bind(GameAction::SlotNext,     BindPad(PadButton::RB));
		gamepadMap_.Bind(GameAction::Menu,         BindPad(PadButton::Start));
		gamepadMap_.Bind(GameAction::MagicMenu,    BindPad(PadButton::Y));
		gamepadMap_.Bind(GameAction::Dodge,        BindPad(PadButton::A));
	}
}
