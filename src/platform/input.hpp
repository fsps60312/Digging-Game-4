#pragma once

#include "core/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace dg4 {

enum class Key : uint16_t {
	Unknown = 0,
	W, A, S, D,
	T, G, F, H, R, Y,
	Z, X, Q, E,
	N, P, L, C, M,
	Digit0, Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9,
	F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
	Escape, Space, Enter, Tab, LeftShift, LeftCtrl,
	LeftBracket, RightBracket, Backslash, Slash, PageUp, PageDown,
	Left, Right, Up, Down,
	Count
};

class InputState {
public:
	static constexpr size_t kKeyCount = static_cast<size_t>(Key::Count);

	void BeginFrame() {
		prev_ = curr_;
	}

	void SetKey(Key k, bool down) {
		const size_t idx = static_cast<size_t>(k);
		if (idx < kKeyCount) curr_[idx] = down;
	}

	void ClearKeys() {
		curr_.fill(false);
	}

	bool IsDown(Key k) const {
		const size_t idx = static_cast<size_t>(k);
		return idx < kKeyCount ? curr_[idx] : false;
	}

	bool WasPressed(Key k) const {
		const size_t idx = static_cast<size_t>(k);
		return idx < kKeyCount ? (curr_[idx] && !prev_[idx]) : false;
	}

	void SetCursorPos(const Vec2d& p) { cursor_pos_ = p; }
	Vec2d CursorPos() const { return cursor_pos_; }

private:
	std::array<bool, kKeyCount> curr_{};
	std::array<bool, kKeyCount> prev_{};
	Vec2d cursor_pos_{};
};

} // namespace dg4
