#include "stdafx.h"
#include "PlayerInputSystem.h"
#include "ECS/DungeonSessionComponent.h"
#include "ECS/PlayerComponents.h"
#include <cmath>


namespace app
{
	namespace md
	{
		namespace ecs
		{
			namespace
			{
				/** 歩く(Shift)を押している間の移動の入力の倍率。毎秒 5 m × 0.5 = 2.5 m で歩きのアニメの範囲(3 m 未満)に入る(09 §12 段4-4) */
				static constexpr float WALK_INPUT_SCALE = 0.5f;
				/** R2 / L2 をここまで押し込んだら「押している」とする割合(10 §4) */
				static constexpr float TRIGGER_HOLD_THRESHOLD = 0.6f;

				/** 回避を押してから覚えておく時間 [秒](12 §2.1) */
				static constexpr float DODGE_BUFFER_TIME = 0.15f;
			}


			void PlayerInputSystem::Update()
			{
				// GameInput はメインスレッドの入力更新(EntityContext::Update より前)で確定しているので、読むだけなら安全。
				const auto& input = GameInput::Get();

				// キー(W A S D・十字キー)とスティックを足して、長さを 1 までに抑える(斜めが速くならないように)。
				aq::math::Vector2 move = input.GetStick(GameAction::Move);
				if (input.IsPressed(GameAction::MoveRight))    { move.x += 1.0f; }
				if (input.IsPressed(GameAction::MoveLeft))     { move.x -= 1.0f; }
				if (input.IsPressed(GameAction::MoveForward))  { move.y += 1.0f; }
				if (input.IsPressed(GameAction::MoveBackward)) { move.y -= 1.0f; }

				const float length = std::sqrt(move.x * move.x + move.y * move.y);
				if (length > 1.0f) {
					move.x /= length;
					move.y /= length;
				}

				// 歩く(Shift)を押している間は、移動の入力を弱める。
				if (input.IsPressed(GameAction::Walk)) {
					move.x *= WALK_INPUT_SCALE;
					move.y *= WALK_INPUT_SCALE;
				}

				// 視点操作: 右スティックと矢印キー。
				aq::math::Vector2 look = input.GetStick(GameAction::Look);
				if (input.IsPressed(GameAction::LookRight)) { look.x += 1.0f; }
				if (input.IsPressed(GameAction::LookLeft))  { look.x -= 1.0f; }
				if (input.IsPressed(GameAction::LookUp))    { look.y += 1.0f; }
				if (input.IsPressed(GameAction::LookDown))  { look.y -= 1.0f; }
				look.x = std::fmax(-1.0f, std::fmin(1.0f, look.x));
				look.y = std::fmax(-1.0f, std::fmin(1.0f, look.y));

				// 宝箱の長押しと階段(E / R2 / L2。10 §2.1・12 §2.2)。トリガーは軸の値で見て、バックエンドごとの押した判定の差をなくす。
				const bool triggerHeld = input.GetTriggerMax() >= TRIGGER_HOLD_THRESHOLD;
				const bool chestHeld   = input.IsPressed(GameAction::OpenChest) || triggerHeld;
				const bool interact    = input.IsTriggered(GameAction::Interact);

				// 回避(Space / パッド A)。止まっている間(メニュー・結果が出たあと)に押した物は、画面の決定なので覚えない。
				const bool  playing = IsGameplayActive();
				const bool  dodge   = playing && input.IsTriggered(GameAction::Dodge);
				const float dt      = aq::Engine::GetDeltaTime();

				// 物理攻撃(Enter / マウス左 / パッド X)と魔法(G / マウス右 / パッド B)。
				const bool attack = input.IsTriggered(GameAction::Attack);
				const bool cast   = input.IsTriggered(GameAction::CastMagic);

				// スロットの直接指定(1〜3)と前後(パッド LB / RB)。同じフレームに複数押したら番号の大きい方 / 打ち消し。
				int32_t slotSelect = 0;
				if (input.IsTriggered(GameAction::Slot1)) { slotSelect = 1; }
				if (input.IsTriggered(GameAction::Slot2)) { slotSelect = 2; }
				if (input.IsTriggered(GameAction::Slot3)) { slotSelect = 3; }

				int32_t slotStep = 0;
				if (input.IsTriggered(GameAction::SlotPrev)) { slotStep -= 1; }
				if (input.IsTriggered(GameAction::SlotNext)) { slotStep += 1; }

				aq::ecs::Foreach<PlayerInputComponent>([&](const aq::ecs::Entity&, PlayerInputComponent* playerInput)
					{
						playerInput->move              = move;
						playerInput->look              = look;
						playerInput->interactTriggered = interact || (triggerHeld && !playerInput->triggerHeld);
						playerInput->triggerHeld       = triggerHeld;
						playerInput->chestHeld         = chestHeld;
						playerInput->attackTriggered   = attack;
						playerInput->castTriggered     = cast;
						playerInput->slotSelect        = slotSelect;
						playerInput->slotStep          = slotStep;

						if (dodge) {
							playerInput->dodgeBuffer = DODGE_BUFFER_TIME;
							playerInput->dodgeMove   = move;
						} else {
							playerInput->dodgeBuffer = playing ? std::fmax(0.0f, playerInput->dodgeBuffer - dt) : 0.0f;
						}
					});
			}
		}
	}
}
