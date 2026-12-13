// license:BSD-3-Clause
// copyright-holders:Murilo Queiroz
// Full-body pixel art for the World driver's analog aiming/movement modes.
// Coordinates are upright on the monitor; pens use the native player palette.
#ifndef MAME_CAPCOM_COMMANDO_AIM_SPRITES_H
#define MAME_CAPCOM_COMMANDO_AIM_SPRITES_H

#include <array>
#include <cstdlib>
#include <cstdint>

namespace commando_aim {

constexpr int SIZE = 32;
constexpr int TRANSPARENT = 15;
using sprite = std::array<uint8_t, SIZE * SIZE>;
constexpr int WALK_FRAMES = 5; // Standing, then four steps.

inline sprite make_sprite(int vx, int vy, unsigned walk = 0)
{
	sprite pixels;
	pixels.fill(TRANSPARENT);
	const auto put = [&pixels](int x, int y, int pen)
	{
		if (x >= 0 && x < SIZE && y >= 0 && y < SIZE)
			pixels[y * SIZE + x] = pen;
	};
	const auto line = [&put](int x0, int y0, int x1, int y1, int pen, int radius = 0)
	{
		const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
		const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
		int error = dx + dy;
		for (;;)
		{
			for (int y = -radius; y <= radius; ++y)
				for (int x = -radius; x <= radius; ++x)
					put(x0 + x, y0 + y, pen);
			if (x0 == x1 && y0 == y1)
				break;
			const int twice = 2 * error;
			if (twice >= dy) { error += dy; x0 += sx; }
			if (twice <= dx) { error += dx; y0 += sy; }
		}
	};
	// Fixed-point coordinates keep the artwork aligned with the bullet vectors.
	const auto scale = [](int value, int length)
	{
		const int n = value * length;
		return (n + (n < 0 ? -666 : 666)) / 1332;
	};
	const int dx = vx, dy = -vy;
	// Keep the rifle on the outside of the helmet when aiming up-left or
	// up-right, so a rear-facing pose never hides its own barrel.
	const int handedness = dx < 0 ? -1 : 1;
	const int px = -dy * handedness, py = dx * handedness;
	const int mount_x = 16 + scale(px, 3), mount_y = 20 + scale(py, 3);
	// Both legs belong to the same directional frame as the torso. Project
	// the stride along the facing vector, with a small vertical offset for
	// the original three-quarter view. Never borrow pixels from ROM tiles.
	static constexpr int strides[WALK_FRAMES] = { 0, -2, 0, 2, 0 };
	const int stride = strides[walk % WALK_FRAMES];
	for (int side : { -1, 1 })
	{
		const int hip_x = 16 + scale(px, side * 2);
		const int hip_y = 22 + scale(py, side);
		const int foot_x = 16 + scale(px, side * 3) + scale(dx, side * stride);
		const int foot_y = 26 + scale(py, side) + scale(dy, side * stride);
		line(hip_x, hip_y, foot_x, foot_y, 3, 1);
		line(hip_x, hip_y, foot_x, foot_y - 1, side > 0 ? 1 : 2);
		line(foot_x, foot_y, foot_x + scale(dx, 2), foot_y + scale(dy, 2), 0, 1);
		line(foot_x, foot_y, foot_x + scale(dx, 2), foot_y + scale(dy, 2), 8);
	}
	const auto arms = [&]()
	{
		for (int side : { -1, 1 })
		{
			const int shoulder_x = 16 + scale(px, side * 3);
			const int shoulder_y = 19 + scale(py, side * 2);
			const int elbow_x = 16 + scale(px, side * 4) + scale(dx, 3);
			const int elbow_y = 20 + scale(py, side * 3) + scale(dy, 3);
			const int hand_x = mount_x + scale(dx, side == 1 ? 3 : 5);
			const int hand_y = mount_y + scale(dy, side == 1 ? 3 : 5);
			line(shoulder_x, shoulder_y, elbow_x, elbow_y, 3, 1);
			line(shoulder_x, shoulder_y, elbow_x, elbow_y, 1);
			line(elbow_x, elbow_y, hand_x, hand_y, 8, 1);
			line(elbow_x, elbow_y, hand_x, hand_y, 7);
		}
	};
	const auto rifle = [&]()
	{
		const int butt_x = mount_x + scale(dx, 1), butt_y = mount_y + scale(dy, 1);
		const int end_x = mount_x + scale(dx, 10), end_y = mount_y + scale(dy, 10);
		line(butt_x, butt_y, mount_x + scale(dx, 6), mount_y + scale(dy, 6), 0, 1);
		line(butt_x, butt_y, end_x, end_y, 14);
		line(mount_x + scale(dx, 3), mount_y + scale(dy, 3), end_x, end_y, 12);
		put(end_x, end_y, 0);
		put(mount_x + scale(dx, 4), mount_y + scale(dy, 4), 7);
	};
	if (dy < 0) { arms(); rifle(); }

	// Jacket, shoulder straps, belt and the top of the trousers.
	static constexpr char jacket[][11] = {
		"..333333..", ".33211233.", "3321111233", "3211111223",
		"3212211223", ".32211223.", "..222222..", "..333333..",
		"..222222.."
	};
	for (int y = 0; y < 9; ++y)
		for (int x = 0; x < 10; ++x)
			if (jacket[y][x] != '.')
				put(11 + x, 15 + y, jacket[y][x] - '0');
	// Gold webbing is visible on the back; the face turns with the weapon.
	if (dy < 0)
	{
		line(13, 16, 17, 21, 5);
		line(13, 15, 17, 20, 4);
	}
	else
		line(13, 17, 17, 21, 5);
	static constexpr char helmet[][7] = {
		"..211.", ".32111", "332111", "332122", ".3322."
	};
	const int head_x = 13 + scale(dx, 1), head_y = 10 + scale(dy, 1);
	for (int y = 0; y < 5; ++y)
		for (int x = 0; x < 6; ++x)
			if (helmet[y][x] != '.')
				put(head_x + x, head_y + y, helmet[y][x] - '0');
	if (dy >= 0)
	{
		line(head_x + 2, head_y + 5, head_x + 4, head_y + 5, 8);
		line(head_x + 2, head_y + 4, head_x + 4, head_y + 4, 7);
	}
	else if (dx != 0)
		put(head_x + (dx > 0 ? 5 : 0), head_y + 4, 7);
	if (dy >= 0) { arms(); rifle(); }
	return pixels;
}

} // namespace commando_aim

#endif // MAME_CAPCOM_COMMANDO_AIM_SPRITES_H
