#include "stdafx.h"
#include "UiMotion.h"
#include <algorithm>
#include <cmath>


namespace app
{
	namespace md
	{
		namespace
		{
			static constexpr float MOTION_PI = 3.14159265f;

			/** EaseOutBack が 1 を越える強さ(この値で約 10%) */
			static constexpr float BACK_OVERSHOOT = 1.70158f;

			/** Pulse の頂点を手前に寄せる指数(0.58 で t = 0.3 が頂点) */
			static constexpr float PULSE_SKEW = 0.58f;
		}


		float EaseOut(const float t)
		{
			const float u = 1.0f - std::clamp(t, 0.0f, 1.0f);
			return 1.0f - u * u * u;
		}


		float EaseIn(const float t)
		{
			const float u = std::clamp(t, 0.0f, 1.0f);
			return u * u;
		}


		float EaseOutBack(const float t)
		{
			const float u = std::clamp(t, 0.0f, 1.0f) - 1.0f;
			return 1.0f + (BACK_OVERSHOOT + 1.0f) * u * u * u + BACK_OVERSHOOT * u * u;
		}


		float Pulse(const float t)
		{
			// 端は sin の誤差を残さず 0 にする(止まっているときに大きさが揺れないように)
			if (t <= 0.0f || t >= 1.0f) { return 0.0f; }
			return std::sin(MOTION_PI * std::pow(t, PULSE_SKEW));
		}


		float Shake(const float t, const float cycles)
		{
			if (t <= 0.0f || t >= 1.0f) { return 0.0f; }
			const float decay = std::pow(1.0f - t, 1.5f);
			return std::sin(2.0f * MOTION_PI * cycles * t) * decay;
		}


		float Approach(const float value, const float target, const float speed, const float dt, const float snap)
		{
			const float next = value + (target - value) * (1.0f - std::exp(-speed * dt));
			return (std::fabs(target - next) < snap) ? target : next;
		}


		float UiTimer::Rate(const float seconds, const float delay) const
		{
			if (time_ < 0.0f) { return 1.0f; }
			return std::clamp((time_ - delay) / seconds, 0.0f, 1.0f);
		}
	}
}
