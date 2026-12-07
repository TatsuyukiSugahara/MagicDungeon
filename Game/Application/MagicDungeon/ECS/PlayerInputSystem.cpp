#include "stdafx.h"
#include "DungeonSystems.h"
#include "MagicDungeon/ECS/PlayerComponents.h"
#include <cmath>


namespace app
{
	namespace md
	{
		namespace ecs
		{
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

				// 視点操作: 右スティックと矢印キー。
				aq::math::Vector2 look = input.GetStick(GameAction::Look);
				if (input.IsPressed(GameAction::LookRight)) { look.x += 1.0f; }
				if (input.IsPressed(GameAction::LookLeft))  { look.x -= 1.0f; }
				if (input.IsPressed(GameAction::LookUp))    { look.y += 1.0f; }
				if (input.IsPressed(GameAction::LookDown))  { look.y -= 1.0f; }
				look.x = std::fmax(-1.0f, std::fmin(1.0f, look.x));
				look.y = std::fmax(-1.0f, std::fmin(1.0f, look.y));

				// TODO(P4): 調べる入力の割り当てを見直す(01 §1)。P1 は Confirm(Space / パッド A)。
				const bool interact = input.IsTriggered(GameAction::Confirm);

				// 物理攻撃(Enter / マウス左 / パッド X)。
				const bool attack = input.IsTriggered(GameAction::Attack);

				aq::ecs::Foreach<PlayerInputComponent>([&move, &look, interact, attack](const aq::ecs::Entity&, PlayerInputComponent* playerInput)
					{
						playerInput->move              = move;
						playerInput->look              = look;
						playerInput->interactTriggered = interact;
						playerInput->attackTriggered   = attack;
					});
			}
		}
	}
}
