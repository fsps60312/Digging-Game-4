#pragma once

#include <cstdint>

namespace dg4 {

namespace constants {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;
inline constexpr double kHalfPi = 0.5 * kPi;
inline constexpr double kDegToRad = kPi / 180.0;

// World physics & grid dimensions (matching CSRT scale)
inline constexpr double kGravity = 9.8;
inline constexpr double kBlockWidth = 6.0;
inline constexpr double kBlockHeight = 6.0;
inline constexpr double kBlockDepth = 5.0;
inline constexpr double kBlockGap = 0.2;

// Default window & compute shader dispatch configuration
inline constexpr int kDefaultScreenWidth = 1280;
inline constexpr int kDefaultScreenHeight = 720;
inline constexpr int kWorkGroupSizeX = 8;
inline constexpr int kWorkGroupSizeY = 8;

} // namespace constants

} // namespace dg4
