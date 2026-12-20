#include "stdafx.h"
#include "MenuRepeat.h"


namespace app
{
	namespace md
	{
		void MenuRepeat::Reset()
		{
			held_      = 0;
			remaining_ = 0.0f;
		}


		int32_t MenuRepeat::Update(const int32_t held, const float dt, bool& repeated)
		{
			repeated = false;

			if (held == 0) {
				Reset();
				return 0;
			}

			// 押した瞬間(向きが変わった場合も)。
			if (held != static_cast<int32_t>(held_)) {
				held_      = static_cast<int8_t>(held);
				remaining_ = FIRST_DELAY;
				return held;
			}

			// 押し続けている。
			remaining_ -= dt;
			if (remaining_ > 0.0f) { return 0; }

			remaining_ = INTERVAL;
			repeated   = true;
			return held;
		}
	}
}
