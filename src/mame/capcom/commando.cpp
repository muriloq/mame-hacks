// license:BSD-3-Clause
// copyright-holders: Nicola Salmoria
// Modified by Murilo Saraiva de Queiroz, 2026-12-07. Added optional dual-stick controls, extended fire and air support.
/*******************************************************************************

Commando (C) 1985 Capcom

Memory map (preliminary):

MAIN CPU
0000-bfff ROM
d000-d3ff Video RAM
d400-d7ff Color RAM
d800-dbff background video RAM
dc00-dfff background color RAM
e000-ffff RAM
fe00-ff7f Sprites

read:
c000      IN0
c001      IN1
c002      IN2
c003      DSW1
c004      DSW2

write:
c808-c809 background scroll x position
c80a-c80b background scroll y position

SOUND CPU
0000-3fff ROM
4000-47ff RAM

write:
8000      YM2203 #1 control
8001      YM2203 #1 write
8002      YM2203 #2 control
8003      YM2203 #2 write

********************************************************************************

BTANB:
- there is an ingame typo bug that doesn't display the bonus life values correctly
  on the title screen in 'commando', 'commandoj' and 'spaceinv'
- when sprites move over the top edge of the screen, sometimes they'll appear at
  the bottom of the screen for 1 frame

Notes by Jose Tejada (jotego):

The main CPU frequency is 3 MHz, after a two-stage FF clock divider.
The CPU clock is gated by bus arbitration logic. The CPU clock is halted until
video hardware has an opening in memory access, then the CPU is allowed to access
common memory. This slows down the CPU but doesn't alter its basic 3MHz frequency.

There is also a DMA circuit that copies object data from the CPU RAM to a buffer
this also slows down the CPU as it is halted during that time.

********************************************************************************

Commando (Capcom, 1985)
Hardware info by Guru

PCB Layout
----------

Top board (parts face up)

85605-C-1
   |----------|           |----------|
|--|----------|-----------|----------|--|
|                                       |
|                                       |
|            MB8416                     |
|                                       |
| VT11.5A                               |
|                                       |
| VT12.6A                               |
|                                       |
| VT13.7A                               |
|                                       |
| VT14.8A                               |
|                                       |
| VT15.9A                               |
|                                       |
| VT16.10A                              |
|---------------------------------------|
Notes:
      MB8416 - Fujitsu MB8416 2kBx8-bit SRAM (background tile RAM)
         VT* - 27C128 EPROM (background tiles)


Middle board (parts face up)

85605-A-2           |----------|           |----------|
|-------------------|----------|-----------|----------|--|
|DIP-A  DIP-B  24S10.1D             24S10.1H        12MHz|
|              24S10.2D                                  |
|              24S10.3D                                  |
|                                                        |
|                                                        |
|5             VT01.5D                                   |
|6                                                       |
|P                                                       |
|I                                          24S10.6L     |
|N                                                       |
|                        MB8128(1)                  6264 |
|      LM324  YM3014     MB8128(2)                CM03.8M|
|               YM3014   CM02.9F                  CM04.9M|
|               YM2203                            CUSTOM |
|HA1368 VOL VOL YM2203   Z80A(2)                  Z80A(1)|
|--------------------------------------------------------|
Notes:
        Z80A(1) - Z80A CPU. Clock 3.000MHz [12/4] (main CPU)
        Z80A(2) - Z80A CPU. Clock 3.000MHz [12/4] (sound CPU)
         YM2203 - Yamaha YM2203 FM Operator Type-N(OPN) sound chip. Clock 1.500MHz [12/8]
         YM3014 - Yamaha YM3014 Serial Input Floating D/A Converter. Clock 1.000MHz [12/12]
      MB8128(1) - Mitsubishi M58725 2kBx8-bit SRAM (character/text layer RAM)
      MB8128(2) - Mitsubishi M58725 2kBx8-bit SRAM (sound program RAM)
           6264 - Hitachi HM6264 8kBx8-bit SRAM (main program RAM)
         CUSTOM - DIP48 custom chip. On bootlegs this is replaced by a PAL, 74LS245 and 74LS08 on a plug-in sub-board
        CM02.9F - 27C128 EPROM (sound program)
        CM03.8M - 27C128 EPROM (main program)
        CM04.9M - 27C256 EPROM (main program)
        VT01.5D - 27C128 EPROM (characters/text layer)
           DIP* - 8-position DIP switch
          LM324 - Texas Instruments LM324 Quad Operational Amplifier
         HA1368 - Hitachi HA1368 5.3W Mono Audio Power Amplifier
          56PIN - 56-pin edge connector (not JAMMA)
       24S10.1D - Texas Instruments TBP24S10 bi-polar PROM (red color PROM)
       24S10.2D - Texas Instruments TBP24S10 bi-polar PROM (green color PROM)
       24S10.3D - Texas Instruments TBP24S10 bi-polar PROM (blue color PROM)
       24S10.1H - Texas Instruments TBP24S10 bi-polar PROM (palette selector PROM)
       24S10.6L - Texas Instruments TBP24S10 bi-polar PROM (interrupt timing PROM)
          HSync - 15.6196kHz
          VSync - 59.6170Hz


Bottom board (parts face up)

85605-B-1           |----------|           |----------|
|-------------------|----------|-----------|----------|--|
|2114                                                    |
|2114                                                    |
|                                                        |
|                                                        |
|                                2114 2114 2148          |
|                                2114 2114 2148          |
|                                                        |
|                                                        |
|                  24S10.6E                              |
|                                                        |
|                  VT05.7E  VT08.7H                      |
|                                                        |
|                  VT06.8E  VT09.8H                      |
|                                              2148 2148 |
|                  VT07.9E  VT10.9H                      |
|--------------------------------------------------------|
Notes:
      24S10.6E - Texas Instruments TBP24S10 bi-polar PROM (video timing PROM)
           VT* - 27C128 EPROM (sprites)
          2114 - Mitsubishi M5L2114 1kBx4-bit SRAM (sprite RAM)
          2148 - Intel P2148 1kBx4-bit SRAM (sprite RAM)

*******************************************************************************/

#include "emu.h"

#include "cpu/z80/z80.h"
#include "machine/gen_latch.h"
#include "machine/timer.h"
#include "sound/ymopn.h"
#include "video/bufsprite.h"

#include "emupal.h"
#include "screen.h"
#include "speaker.h"
#include "tilemap.h"
#include "commando_aim_sprites.h"

#include <cmath>
#include <numbers>


namespace {

constexpr uint8_t DUAL_STICK_ROUNDS = 3;
constexpr uint8_t DUAL_STICK_SHOT_INTERVAL = 3;
// Native cardinal bullet speed (the World ROM's $029a, doubled), in 8.8 units.
struct aim_velocity { int16_t x, y; };
constexpr aim_velocity AIM_VELOCITIES_12[] = {
	{ 0, 1332 }, { 666, 1154 }, { 1154, 666 }, { 1332, 0 },
	{ 1154, -666 }, { 666, -1154 }, { 0, -1332 }, { -666, -1154 },
	{ -1154, -666 }, { -1332, 0 }, { -1154, 666 }, { -666, 1154 }
};
constexpr aim_velocity AIM_VELOCITIES_16[] = {
	{ 0, 1332 }, { 510, 1231 }, { 942, 942 }, { 1231, 510 },
	{ 1332, 0 }, { 1231, -510 }, { 942, -942 }, { 510, -1231 },
	{ 0, -1332 }, { -510, -1231 }, { -942, -942 }, { -1231, -510 },
	{ -1332, 0 }, { -1231, 510 }, { -942, 942 }, { -510, 1231 }
};
constexpr uint8_t EXTENDED_SHOT_LIFETIME = 23;
constexpr int ORIGINAL_BULLETS = 6;
constexpr int EXTRA_BULLETS = 4;
constexpr int BULLET_SLOTS = ORIGINAL_BULLETS + EXTRA_BULLETS;
constexpr int GRENADE_SLOTS = 8;
constexpr offs_t BULLET_BYTES = 0x20;
constexpr offs_t SPRITE_BYTES = 4;
constexpr offs_t ORIGINAL_BULLET_RAM = 0xe200;
constexpr offs_t ORIGINAL_BULLET_SPRITES = 0xff48;
constexpr offs_t ORIGINAL_GRENADE_SPRITES = ORIGINAL_BULLET_SPRITES + ORIGINAL_BULLETS * SPRITE_BYTES;
constexpr offs_t PROJECTILE_RAM = 0xc100;
constexpr offs_t PROJECTILE_SPRITES = 0xc400;
constexpr int HELICOPTER_PHASES = 6;
constexpr int HELICOPTER_SPRITES = 9;
constexpr int HELICOPTER_BODY_SPRITES = 22;
constexpr int AIR_PASS_FRAMES = 202;
constexpr int AIR_DROP_FRAME = 30;
constexpr int AIR_GRENADE_FUSE = 18;
constexpr int AIR_BLAST_FRAMES = 16;
constexpr int MAX_GRENADE_STOCK = 99; // Two packed BCD digits in the World ROM.
constexpr offs_t GRENADE_STOCK = 0xeda8;
constexpr unsigned AIR_SUPPORT_SETTING = 0;
constexpr unsigned MORE_BULLETS_SETTING = 1;

class commando_state : public driver_device
{
public:
	commando_state(const machine_config &mconfig, device_type type, const char *tag) :
		driver_device(mconfig, type, tag),
		m_maincpu(*this, "maincpu"),
		m_audiocpu(*this, "audiocpu"),
		m_screen(*this, "screen"),
		m_gfxdecode(*this, "gfxdecode"),
		m_palette(*this, "palette"),
		m_spriteram(*this, "spriteram"),
		m_videoram(*this, "videoram%u", 1U),
		m_colorram(*this, "colorram%u", 1U),
		m_decrypted_opcodes(*this, "decrypted_opcodes"),
		m_irqprom(*this, "irqprom"),
		m_dual_stick(*this, "DUAL_STICK"),
		m_enhancements(*this, "ENHANCEMENTS"),
		m_aim(*this, "AIM"),
		m_aim_x(*this, "AIM_X"),
		m_aim_y(*this, "AIM_Y"),
		m_move_x(*this, "MOVE_X"),
		m_move_y(*this, "MOVE_Y"),
		m_air_support(*this, "AIR_SUPPORT")
	{ }

	void init_spaceinv();
	void init_commando();

	void commando(machine_config &config);

protected:
	virtual void machine_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;
	virtual void video_start() override ATTR_COLD;

private:
	// devices
	required_device<cpu_device> m_maincpu;
	required_device<cpu_device> m_audiocpu;
	required_device<screen_device> m_screen;
	required_device<gfxdecode_device> m_gfxdecode;
	required_device<palette_device> m_palette;
	required_device<buffered_spriteram8_device> m_spriteram;

	// memory pointers
	required_shared_ptr_array<uint8_t, 2> m_videoram;
	required_shared_ptr_array<uint8_t, 2> m_colorram;
	required_shared_ptr<uint8_t> m_decrypted_opcodes;
	required_region_ptr<uint8_t> m_irqprom;

	optional_ioport m_dual_stick;
	optional_ioport m_enhancements;
	optional_ioport m_aim;
	optional_ioport m_aim_x;
	optional_ioport m_aim_y;
	optional_ioport m_move_x;
	optional_ioport m_move_y;
	optional_ioport m_air_support;
	struct aim_input
	{
		uint8_t angle = 0xff;
		int16_t vx = 0, vy = 0;
		bool analog = false;
	};
	bool m_has_analog_aim = false;
	uint8_t m_aim_mode = 8;
	bool m_aim_analog = false;
	int16_t m_aim_vx = 0, m_aim_vy = 0;
	bool m_pending_aim = false;
	uint16_t m_pending_aim_slot = 0;
	int16_t m_pending_aim_vx = 0, m_pending_aim_vy = 0;
	bool m_aim_held = false;
	u64 m_aim_next_fire = 0;
	uint8_t m_aim_angle = 0xff;
	u64 m_shot_pose_until = 0;
	uint8_t m_shot_angle = 0;
	uint8_t m_shot_aim_frame = 0xff;
	uint8_t m_player_aim_frame = 0xff;
	uint8_t m_player_walk_frame = 0;
	uint8_t m_player_walk_tick = 0;
	uint32_t m_player_last_position = 0;
	bool m_has_analog_move = false;
	bool m_move_analog = false;
	int16_t m_move_vx = 0, m_move_vy = 0;
	uint8_t m_move_frame = 0xff;
	std::array<commando_aim::sprite, 28 * commando_aim::WALK_FRAMES> m_player_aim_sprites;
	bool m_has_expanded_bullets = false;
	uint8_t m_extra_bullet_ram[EXTRA_BULLETS * BULLET_BYTES]{};
	uint8_t m_extra_bullet_sprites[EXTRA_BULLETS * SPRITE_BYTES]{};
	uint8_t m_extra_bullet_buffer[EXTRA_BULLETS * SPRITE_BYTES]{};

	uint8_t m_helicopter[HELICOPTER_PHASES][HELICOPTER_SPRITES * SPRITE_BYTES]{};
	uint8_t m_helicopter_body[HELICOPTER_BODY_SPRITES * SPRITE_BYTES]{};
	uint16_t m_helicopter_visible[HELICOPTER_PHASES]{};
	uint8_t m_helicopter_captured = 0;
	bool m_air_support_held = false;
	u64 m_air_pass_start = 0;
	uint8_t m_air_stock_at_press = 0;
	uint8_t m_air_grenade_count = 0;
	uint8_t m_air_blast_index = MAX_GRENADE_STOCK;
	int m_air_grenade_age = 0;
	uint8_t m_air_grenade_x[MAX_GRENADE_STOCK]{};
	uint8_t m_air_grenade_y[MAX_GRENADE_STOCK]{};

	// video-related
	tilemap_t *m_bg_tilemap = nullptr;
	tilemap_t *m_fg_tilemap = nullptr;
	uint8_t m_scroll_x[2]{};
	uint8_t m_scroll_y[2]{};

	// interrupt-related
	uint8_t m_irq_vector = 0xff;

	template <uint8_t Which> void videoram_w(offs_t offset, uint8_t data);
	template <uint8_t Which> void colorram_w(offs_t offset, uint8_t data);
	void scrollx_w(offs_t offset, uint8_t data);
	void scrolly_w(offs_t offset, uint8_t data);
	void control_w(uint8_t data);
	void sprite_latch_w(uint8_t data);
	bool enhancement_enabled(unsigned shift) const;
	bool player_one_active(address_space &program);
	bool dual_stick_active(address_space &program);
	bool expanded_bullets_active(address_space &program);
	void install_expanded_bullets(address_space &program);
	void update_air_support(address_space &program);
	void release_air_grenades(address_space &program);
	void detonate_air_grenades(address_space &program);
	void air_blast_position_r(address_space &program, offs_t offset, uint8_t &data);
	void queue_game_command(address_space &program, uint8_t command, uint8_t argument);
	void queue_game_sound(address_space &program, uint8_t sound);
	void capture_helicopter(address_space &program);
	int air_pass_elapsed() const;
	uint8_t aim_angle_r();
	unsigned aim_direction_count();
	aim_input read_aim();
	aim_input read_stick(unsigned count, uint16_t x, uint16_t y);
	unsigned movement_direction_count();
	void install_analog_movement(address_space &program);
	void install_analog_aim(address_space &program);
	uint8_t aim_fire_r();
	void aim_burst_operand_r(address_space &program, offs_t offset, uint8_t &data);
	void aim_shot_queue_r(address_space &program, uint8_t &data);
	void initials_fire_r(address_space &program, uint8_t &data);
	void player_sprite_r(address_space &program, offs_t offset, uint8_t &data);
	TILE_GET_INFO_MEMBER(get_bg_tile_info);
	TILE_GET_INFO_MEMBER(get_fg_tile_info);
	uint32_t screen_update(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect);
	TIMER_DEVICE_CALLBACK_MEMBER(scanline);
	IRQ_CALLBACK_MEMBER(maincpu_acknowledge_irq);
	IRQ_CALLBACK_MEMBER(audiocpu_acknowledge_irq);
	void draw_sprites(bitmap_ind16 &bitmap, const rectangle &cliprect);
	void draw_sprite(bitmap_ind16 &bitmap, const rectangle &cliprect, const uint8_t *entry);
	void draw_aiming_player(bitmap_ind16 &bitmap, const rectangle &cliprect, const uint8_t *entries);
	void draw_air_support(bitmap_ind16 &bitmap, const rectangle &cliprect, int elapsed);
	void draw_air_grenades(bitmap_ind16 &bitmap, const rectangle &cliprect);
	void draw_helicopter_sprite(bitmap_ind16 &bitmap, const rectangle &cliprect, const uint8_t *entry, int base_x);

	void main_map(address_map &map) ATTR_COLD;
	void decrypted_opcodes_map(address_map &map) ATTR_COLD;
	void sound_map(address_map &map) ATTR_COLD;
};


template <uint8_t Which>
void commando_state::videoram_w(offs_t offset, uint8_t data)
{
	m_videoram[Which][offset] = data;
	Which ? m_fg_tilemap->mark_tile_dirty(offset) : m_bg_tilemap->mark_tile_dirty(offset);
}

template <uint8_t Which>
void commando_state::colorram_w(offs_t offset, uint8_t data)
{
	m_colorram[Which][offset] = data;
	Which ? m_fg_tilemap->mark_tile_dirty(offset) : m_bg_tilemap->mark_tile_dirty(offset);
}

void commando_state::scrollx_w(offs_t offset, uint8_t data)
{
	m_scroll_x[offset] = data;
	m_bg_tilemap->set_scrollx(0, m_scroll_x[0] | (m_scroll_x[1] << 8));
}

void commando_state::scrolly_w(offs_t offset, uint8_t data)
{
	m_scroll_y[offset] = data;
	m_bg_tilemap->set_scrolly(0, m_scroll_y[0] | (m_scroll_y[1] << 8));
}

void commando_state::control_w(uint8_t data)
{
	// bits 0 and 1 are coin counters
	machine().bookkeeping().coin_counter_w(0, data & 0x01);
	machine().bookkeeping().coin_counter_w(1, data & 0x02);

	// bit 4 resets the sound CPU
	m_audiocpu->set_input_line(INPUT_LINE_RESET, (data & 0x10) ? ASSERT_LINE : CLEAR_LINE);

	// bit 7 flips screen
	flip_screen_set(data & 0x80);
}

TILE_GET_INFO_MEMBER(commando_state::get_bg_tile_info)
{
	int const attr = m_colorram[0][tile_index];
	int const code = m_videoram[0][tile_index] + ((attr & 0xc0) << 2);
	int const color = attr & 0x0f;
	int const flags = TILE_FLIPYX((attr & 0x30) >> 4);

	tileinfo.set(1, code, color, flags);
}

TILE_GET_INFO_MEMBER(commando_state::get_fg_tile_info)
{
	int const attr = m_colorram[1][tile_index];
	int const code = m_videoram[1][tile_index] + ((attr & 0xc0) << 2);
	int const color = attr & 0x0f;
	int const flags = TILE_FLIPYX((attr & 0x30) >> 4);

	tileinfo.set(0, code, color, flags);
}

void commando_state::video_start()
{
	m_bg_tilemap = &machine().tilemap().create(*m_gfxdecode, tilemap_get_info_delegate(*this, FUNC(commando_state::get_bg_tile_info)), TILEMAP_SCAN_COLS, 16, 16, 32, 32);
	m_fg_tilemap = &machine().tilemap().create(*m_gfxdecode, tilemap_get_info_delegate(*this, FUNC(commando_state::get_fg_tile_info)), TILEMAP_SCAN_ROWS, 8, 8, 32, 32);

	m_fg_tilemap->set_transparent_pen(3);
	for (unsigned walk = 0; walk < commando_aim::WALK_FRAMES; ++walk)
	{
		for (unsigned i = 0; i < 12; ++i)
			m_player_aim_sprites[i * commando_aim::WALK_FRAMES + walk] = commando_aim::make_sprite(AIM_VELOCITIES_12[i].x, AIM_VELOCITIES_12[i].y, walk);
		for (unsigned i = 0; i < 16; ++i)
			m_player_aim_sprites[(12 + i) * commando_aim::WALK_FRAMES + walk] = commando_aim::make_sprite(AIM_VELOCITIES_16[i].x, AIM_VELOCITIES_16[i].y, walk);
	}
}

void commando_state::draw_sprites(bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	const uint8_t *const spriteram = m_spriteram->buffer();
	int const air_elapsed = air_pass_elapsed();
	int const helicopter_x = -56 + 2 * air_elapsed;
	static constexpr uint8_t palm_frames[] = { 0x02, 0x10, 0x12, 0x10 };
	// The World sprite list reserves $ff38-$ff43 for P1's two/three tiles.
	const bool analog_player = m_player_aim_frame < 28
		&& spriteram[0x138 + 2] && !(spriteram[0x138 + 1] & 0xf0);

	for (int offs = m_spriteram->bytes() - SPRITE_BYTES; offs >= 0; offs -= SPRITE_BYTES)
	{
		const uint8_t *const entry = spriteram + offs;
		if (analog_player && offs >= 0x138 && offs <= 0x140)
		{
			if (offs == 0x138)
				draw_aiming_player(bitmap, cliprect, spriteram + 0x138);
			continue;
		}
		// In gameplay the tree sprites are packed from $fe30 onward. Apply the
		// opening's four palm poses to the crowns under the passing helicopter.
		int const x = entry[3] - (BIT(entry[1], 0) ? 256 : 0);
		if (air_elapsed >= 0 && offs >= 0x30 && offs < 0xc0 && entry[2]
			&& (entry[1] & 0xf0) == 0xb0 && (entry[0] & 0xf6) == 0x02 && std::abs(x - helicopter_x) < 80)
		{
			uint8_t palm[SPRITE_BYTES] = { entry[0], entry[1], entry[2], entry[3] };
			palm[0] += palm_frames[(air_elapsed / 4) & 3] - 0x02;
			draw_sprite(bitmap, cliprect, palm);
		}
		else
		{
			draw_sprite(bitmap, cliprect, entry);
		}
		// Insert the extra bullets between the original bullets and grenades.
		if (m_has_expanded_bullets && offs == ORIGINAL_GRENADE_SPRITES - 0xfe00 && enhancement_enabled(MORE_BULLETS_SETTING))
		{
			for (int extra = EXTRA_BULLETS - 1; extra >= 0; --extra)
			{
				const uint8_t *const entry = m_extra_bullet_buffer + extra * SPRITE_BYTES;
				if (entry[2])
					draw_sprite(bitmap, cliprect, entry);
			}
		}
	}
	if (air_elapsed >= 0)
	{
		draw_air_grenades(bitmap, cliprect);
		draw_air_support(bitmap, cliprect, air_elapsed);
	}
}

void commando_state::draw_air_support(bitmap_ind16 &bitmap, const rectangle &cliprect, int elapsed)
{
	int const phase = elapsed % HELICOPTER_PHASES;
	// Native X is vertical on screen after the game's ROT270 orientation.
	int const x = -56 + 2 * elapsed;
	for (int i = HELICOPTER_BODY_SPRITES - 1; i >= 0; --i)
		draw_helicopter_sprite(bitmap, cliprect, m_helicopter_body + i * SPRITE_BYTES, x);
	for (int i = HELICOPTER_SPRITES - 1; i >= 0; --i)
		if (BIT(m_helicopter_visible[phase], i))
			draw_helicopter_sprite(bitmap, cliprect, m_helicopter[phase] + i * SPRITE_BYTES, x);
}

void commando_state::draw_air_grenades(bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	if (!m_air_grenade_count)
		return;

	address_space &program = m_maincpu->space(AS_PROGRAM);
	if (m_air_grenade_age < AIR_GRENADE_FUSE)
	{
		uint8_t const code = program.read_byte(0x915c + ((AIR_GRENADE_FUSE - m_air_grenade_age) >> 3));
		int const height = (AIR_GRENADE_FUSE - m_air_grenade_age) * 2;
		for (int i = 0; i < m_air_grenade_count; ++i)
		{
			int const x = m_air_grenade_x[i] + height;
			if (x <= 255)
			{
				uint8_t const sprite[] = { code, 0x10, m_air_grenade_y[i], uint8_t(x) };
				draw_sprite(bitmap, cliprect, sprite);
			}
		}
		return;
	}

	int const remaining = AIR_GRENADE_FUSE + AIR_BLAST_FRAMES - m_air_grenade_age;
	uint8_t const code = program.read_byte(0x92c3 + ((remaining >> 2) & 3));
	for (int i = 0; i < m_air_grenade_count; ++i)
	{
		for (int tile = 0; tile < 4; ++tile)
		{
			int const x = m_air_grenade_x[i] + (BIT(tile, 1) ? -8 : 8);
			uint8_t const y = m_air_grenade_y[i] + (BIT(tile, 0) ? 8 : -8);
			uint8_t const sprite[] = { uint8_t(code + (tile & 1) + (tile & 2) * 4),
				uint8_t(0x70 | (x < 0)), y, uint8_t(x) };
			draw_sprite(bitmap, cliprect, sprite);
		}
	}
}

void commando_state::draw_helicopter_sprite(bitmap_ind16 &bitmap, const rectangle &cliprect, const uint8_t *entry, int base_x)
{
	int const x = base_x + int8_t(entry[3]);
	if (x < -15 || x > 255)
		return;
	uint8_t sprite[SPRITE_BYTES] = {
		entry[0], uint8_t((entry[1] & ~1) | (x < 0)), uint8_t(128 + int8_t(entry[2])), uint8_t(x)
	};
	draw_sprite(bitmap, cliprect, sprite);
}

int commando_state::air_pass_elapsed() const
{
	u64 const frame = m_screen->frame_number();
	return m_air_pass_start && enhancement_enabled(AIR_SUPPORT_SETTING) && frame >= m_air_pass_start && frame - m_air_pass_start < AIR_PASS_FRAMES
		? int(frame - m_air_pass_start) : -1;
}

void commando_state::capture_helicopter(address_space &program)
{
	if (m_helicopter_captured == (1U << HELICOPTER_PHASES) - 1
		|| program.read_byte(0xe000) != 3 || program.read_byte(0xe001) != 3
		|| !program.read_byte(0xe160) || program.read_byte(0xe173))
		return;

	uint8_t const phase = program.read_byte(0xe177);
	if (phase >= HELICOPTER_PHASES || BIT(m_helicopter_captured, phase))
		return;

	// The opening builds the body at $fe4c and the moving blades at $fe18.
	// Keep both as sprite records relative to the helicopter's origin.
	const uint8_t *const opening = m_spriteram->buffer() + 0x18;
	uint8_t const y = program.read_byte(0xe163);
	uint8_t const x = program.read_byte(0xe165);
	auto save_sprite = [x, y](const uint8_t *entry, uint8_t *saved)
	{
		saved[0] = entry[0];
		saved[1] = entry[1];
		saved[2] = entry[2] - y;
		saved[3] = entry[3] - x;
	};
	uint16_t visible = 0;
	int count = 0;
	for (int i = 0; i < HELICOPTER_SPRITES; ++i)
	{
		const uint8_t *const entry = opening + i * SPRITE_BYTES;
		if (!entry[2])
			continue;
		save_sprite(entry, m_helicopter[phase] + i * SPRITE_BYTES);
		visible |= 1U << i;
		++count;
	}
	static constexpr int opening_sprite_counts[] = { 7, 9, 9, 7, 7, 3 };
	if (count == opening_sprite_counts[phase])
	{
		const uint8_t *const body = m_spriteram->buffer() + 0x4c;
		for (int i = 0; i < HELICOPTER_BODY_SPRITES; ++i)
			if (!body[i * SPRITE_BYTES + 2])
				return;
		if (!m_helicopter_captured)
			for (int i = 0; i < HELICOPTER_BODY_SPRITES; ++i)
				save_sprite(body + i * SPRITE_BYTES, m_helicopter_body + i * SPRITE_BYTES);
		m_helicopter_visible[phase] = visible;
		m_helicopter_captured |= 1U << phase;
	}
}

void commando_state::draw_sprite(bitmap_ind16 &bitmap, const rectangle &cliprect, const uint8_t *entry)
{
	// bit 1 of attr is not used
	int const attr = entry[1];
	int const bank = (attr & 0xc0) >> 6;
	int const code = entry[0] + 256 * bank;
	int const color = (attr & 0x30) >> 4;
	int flipx = attr & 0x04;
	int flipy = attr & 0x08;
	int sx = entry[3] - ((attr & 0x01) << 8);
	int sy = entry[2];

	if (flip_screen())
	{
		sx = 240 - sx;
		sy = 240 - sy;
		flipx = !flipx;
		flipy = !flipy;
	}

	if (bank < 3)
		m_gfxdecode->gfx(2)->transpen(bitmap, cliprect, code, color, flipx, flipy, sx, sy, 15);
}

void commando_state::draw_aiming_player(bitmap_ind16 &bitmap, const rectangle &cliprect, const uint8_t *entries)
{
	const int origin_x = entries[3] - (BIT(entries[1], 0) ? 256 : 0);
	const int origin_y = entries[2];
	const auto put = [&](int x, int y, uint16_t pen)
	{
		if (flip_screen()) { x = 255 - x; y = 255 - y; }
		if (cliprect.contains(x, y))
			bitmap.pix(y, x) = pen;
	};
	gfx_element *const gfx = m_gfxdecode->gfx(2);
	const auto &frame = m_player_aim_sprites[m_player_aim_frame * commando_aim::WALK_FRAMES + m_player_walk_frame];
	for (int y = 0; y < commando_aim::SIZE; ++y)
		for (int x = 0; x < commando_aim::SIZE; ++x)
		{
			const int pen = frame[y * commando_aim::SIZE + x];
			if (pen != commando_aim::TRANSPARENT)
				// Undo ROT270, which the screen applies after sprite composition.
				put(origin_x + 15 - y, origin_y - 8 + x, gfx->colorbase() + pen);
		}
}

void commando_state::sprite_latch_w(uint8_t data)
{
	m_spriteram->copy();
	if (!m_dual_stick)
		return;

	address_space &program = m_maincpu->space(AS_PROGRAM);
	const unsigned aim_count = aim_direction_count(), move_count = movement_direction_count();
	const bool aiming = dual_stick_active(program) && aim_count != 8;
	const bool moving = move_count != 8 && player_one_active(program);
	const uint32_t position = (uint32_t(program.read_byte(0xe103)) << 24)
		| (uint32_t(program.read_byte(0xe104)) << 16)
		| (uint32_t(program.read_byte(0xe105)) << 8) | program.read_byte(0xe106);
	if ((aiming || moving) && player_one_active(program)
		&& program.read_byte(0xe001) == 4 && program.read_byte(0xe100) == 0xff)
	{
		const aim_input aim = aiming ? read_aim() : aim_input{};
		const unsigned count = aim.analog ? aim_count : (moving ? move_count : aim_count);
		if (aim.analog)
		{
			for (unsigned i = 0; i < count; ++i)
			{
				const aim_velocity velocity = count == 12 ? AIM_VELOCITIES_12[i] : AIM_VELOCITIES_16[i];
				if (velocity.x == aim.vx && velocity.y == aim.vy)
					m_player_aim_frame = (count == 12 ? 0 : 12) + i;
			}
		}
		else if (dual_stick_active(program) && aim_count == 8 && m_aim_angle != 0xff)
		{
			// All eight legacy headings exist exactly in the 16-way artwork,
			// including 45-degree diagonals absent from 12-way movement.
			const unsigned sector = (((320 - m_aim_angle) & 255) * 16 + 128) / 256 % 16;
			m_player_aim_frame = 12 + sector;
		}
		else if (m_move_frame != 0xff && moving)
			m_player_aim_frame = m_move_frame;
		else if (m_screen->frame_number() < m_shot_pose_until && m_shot_aim_frame != 0xff)
			m_player_aim_frame = m_shot_aim_frame;
		else if (m_player_aim_frame == 0xff || !(program.read_byte(0xe113) & 0x80))
		{
			// Digital movement and manual shooting still select a matching full
			// body pose. Analog movement supplies its exact sector above.
			const unsigned angle = program.read_byte(0xe102);
			const unsigned sector = (((320 - angle) & 255) * count + 128) / 256 % count;
			m_player_aim_frame = (count == 12 ? 0 : 12) + sector;
		}
		// Animate actual displacement, including movement that scrolls the
		// camera. Firing in place and pressing into a wall keep a stable stance.
		const bool walking = position != m_player_last_position || program.read_word(0xe057) != 0;
		m_player_walk_tick = walking ? (m_player_walk_tick + 1) % 24 : 0;
		m_player_walk_frame = walking ? 1 + m_player_walk_tick / 6 : 0;
	}
	else
	{
		m_player_aim_frame = 0xff;
		m_player_walk_frame = m_player_walk_tick = 0;
	}
	m_player_last_position = position;
	capture_helicopter(program);
	if (!enhancement_enabled(AIR_SUPPORT_SETTING) || !player_one_active(program) || program.read_byte(0xe001) != 4)
	{
		m_air_support_held = BIT(m_air_support->read(), 0);
		m_air_pass_start = 0;
		m_air_stock_at_press = 0;
		m_air_grenade_count = 0;
	}
	if (!expanded_bullets_active(program))
	{
		std::fill(std::begin(m_extra_bullet_ram), std::end(m_extra_bullet_ram), 0);
		std::fill(std::begin(m_extra_bullet_sprites), std::end(m_extra_bullet_sprites), 0);
	}
	std::copy(std::begin(m_extra_bullet_sprites), std::end(m_extra_bullet_sprites), m_extra_bullet_buffer);
	for (int i = 0; i < EXTRA_BULLETS; ++i)
		if (!m_extra_bullet_ram[i * BULLET_BYTES])
			m_extra_bullet_buffer[i * SPRITE_BYTES + 2] = 0;
}

uint32_t commando_state::screen_update(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	m_bg_tilemap->draw(screen, bitmap, cliprect, 0, 0);
	draw_sprites(bitmap, cliprect);
	m_fg_tilemap->draw(screen, bitmap, cliprect, 0, 0);
	return 0;
}


// Memory Maps

bool commando_state::enhancement_enabled(unsigned shift) const
{
	return m_enhancements && BIT(m_enhancements->read(), shift);
}

bool commando_state::player_one_active(address_space &program)
{
	// World RAM: game mode 3 is a real game, and bit 0 selects player two.
	return (program.read_byte(0xe000) == 3) && !BIT(program.read_byte(0xe019), 0);
}

bool commando_state::dual_stick_active(address_space &program)
{
	return BIT(m_dual_stick->read(), 0) && player_one_active(program);
}

bool commando_state::expanded_bullets_active(address_space &program)
{
	return m_has_expanded_bullets && enhancement_enabled(MORE_BULLETS_SETTING)
		&& player_one_active(program) && program.read_byte(0xe001) == 4;
}

void commando_state::install_expanded_bullets(address_space &program)
{
	struct operand
	{
		offs_t address;
		uint8_t original;
		uint8_t replacement;
	};
	static constexpr operand patches[] = {
		// Enemy collision checks, including the destructible obstacles and projectiles.
		{ 0x1d83, 0xe2, PROJECTILE_RAM >> 8 },
		{ 0x1d88, ORIGINAL_BULLETS, BULLET_SLOTS },
		{ 0x3525, 0xe2, PROJECTILE_RAM >> 8 },
		{ 0x352a, ORIGINAL_BULLETS, BULLET_SLOTS },
		{ 0xaf2b, 0xe2, PROJECTILE_RAM >> 8 },
		{ 0xaf2d, ORIGINAL_BULLETS, BULLET_SLOTS },
		// Projectile update loop, including its eight existing grenade records.
		{ 0x8e9d, 0xe2, PROJECTILE_RAM >> 8 },
		{ 0x8e9f, ORIGINAL_BULLETS + GRENADE_SLOTS, BULLET_SLOTS + GRENADE_SLOTS },
		{ 0x8ea5, 0x48, PROJECTILE_SPRITES & 0xff },
		{ 0x8ea6, 0xff, PROJECTILE_SPRITES >> 8 },
		// Find an empty slot when the player fires.
		{ 0x9372, 0xe2, PROJECTILE_RAM >> 8 },
		{ 0x9377, ORIGINAL_BULLETS, BULLET_SLOTS },
	};
	for (const operand &patch : patches)
	{
		if (program.read_byte(patch.address) != patch.original)
		{
			logerror("Expanded bullets require the original Commando (World) projectile code\n");
			return;
		}
	}

	// Alias the original bullet and grenade RAM on either side of the new
	// slots. Other game routines can still reach the original addresses.
	constexpr offs_t extra_ram = PROJECTILE_RAM + ORIGINAL_BULLETS * BULLET_BYTES;
	constexpr offs_t grenade_ram = PROJECTILE_RAM + BULLET_SLOTS * BULLET_BYTES;
	program.install_ram(PROJECTILE_RAM, extra_ram - 1, program.get_write_ptr(ORIGINAL_BULLET_RAM));
	program.install_ram(extra_ram, grenade_ram - 1, m_extra_bullet_ram);
	program.install_ram(grenade_ram, grenade_ram + GRENADE_SLOTS * BULLET_BYTES - 1,
		program.get_write_ptr(ORIGINAL_BULLET_RAM + ORIGINAL_BULLETS * BULLET_BYTES));

	constexpr offs_t extra_sprites = PROJECTILE_SPRITES + ORIGINAL_BULLETS * SPRITE_BYTES;
	constexpr offs_t grenade_sprites = PROJECTILE_SPRITES + BULLET_SLOTS * SPRITE_BYTES;
	program.install_ram(PROJECTILE_SPRITES, extra_sprites - 1, program.get_write_ptr(ORIGINAL_BULLET_SPRITES));
	program.install_ram(extra_sprites, grenade_sprites - 1, m_extra_bullet_sprites);
	program.install_ram(grenade_sprites, grenade_sprites + GRENADE_SLOTS * SPRITE_BYTES - 1,
		program.get_write_ptr(ORIGINAL_GRENADE_SPRITES));

	for (const operand &patch : patches)
	{
		program.install_read_tap(patch.address, patch.address, "expanded_bullets",
			[this, &program, value = patch.replacement](offs_t offset, uint8_t &data, uint8_t mem_mask)
			{
				if (!machine().side_effects_disabled() && expanded_bullets_active(program))
					data = value;
			});
	}
	m_has_expanded_bullets = true;
}

unsigned commando_state::aim_direction_count()
{
	if (m_has_analog_aim)
	{
		switch (m_dual_stick->read() & 6)
		{
		case 2: return 12;
		case 4: return 16;
		}
	}
	return 8;
}

commando_state::aim_input commando_state::read_aim()
{
	const unsigned count = aim_direction_count();
	if (count == 8)
		return { m_maincpu->space(AS_PROGRAM).read_byte(0x8b30 + (m_aim->read() & 0x0f)) };

	return read_stick(count, m_aim_x->read(), m_aim_y->read());
}

commando_state::aim_input commando_state::read_stick(unsigned count, uint16_t raw_x, uint16_t raw_y)
{
	const int x = int(raw_x) - 0x8000;
	const int y = int(raw_y) - 0x8000;
	// Ten percent radial neutral zone, after MAME's axis calibration.
	if (int64_t(x) * x + int64_t(y) * y <= 3277LL * 3277)
		return {};

	// Screen-space up is zero; sectors advance clockwise. Native angles run
	// counterclockwise from right, over a full unsigned byte.
	const double turns = std::atan2(double(x), -double(y)) / (2 * std::numbers::pi);
	const unsigned sector = (int(std::floor(turns * count + 0.5)) + int(count)) % count;
	const aim_velocity velocity = count == 12 ? AIM_VELOCITIES_12[sector] : AIM_VELOCITIES_16[sector];
	return { uint8_t(64 - (sector * 256 + count / 2) / count), velocity.x, velocity.y, true };
}

unsigned commando_state::movement_direction_count()
{
	if (m_has_analog_move)
	{
		switch (m_dual_stick->read() & 0x18)
		{
		case 0x08: return 12;
		case 0x10: return 16;
		}
	}
	return 8;
}

void commando_state::install_analog_movement(address_space &program)
{
	const uint8_t *const rom = memregion("maincpu")->base();
	// The only caller of $8e52 is the player movement routine. Inject the
	// heading before its idle test, and velocity before tentative coordinates
	// are calculated. The original terrain/enemy tests, bounds and scrolling
	// then accept or reject that same candidate position normally.
	if (m_decrypted_opcodes[0x8e6a] != 0x7e || m_decrypted_opcodes[0x8ac9] != 0xcd
		|| rom[0x8aca] != 0x52 || rom[0x8acb] != 0x8e
		|| m_decrypted_opcodes[0x8b52] != 0xdd || m_decrypted_opcodes[0x8b53] != 0x70
		|| rom[0x8b54] != 0x0d)
	{
		logerror("Analog movement requires the original Commando (World) movement routine\n");
		return;
	}
	program.install_read_tap(0xe004, 0xe005, "analog_movement_input",
		[this, &program](offs_t, uint8_t &data, uint8_t)
		{
			if (machine().side_effects_disabled() || m_maincpu->pcbase() != 0x8e6a
				|| m_maincpu->state_int(Z80_IX) != 0xe100)
				return;
			m_move_analog = false;
			m_move_frame = 0xff;
			const unsigned count = movement_direction_count();
			if (count == 8 || !player_one_active(program) || program.read_byte(0xe001) != 4
				|| program.read_byte(0xe100) != 0xff)
				return;
			const aim_input move = read_stick(count, m_move_x->read(), m_move_y->read());
			if (!move.analog)
				return; // Digital controls retain their original eight directions.
			m_move_analog = true;
			const auto scale = [](int value, int speed)
			{
				const int n = value * speed;
				return (n + (n < 0 ? -666 : 666)) / 1332;
			};
			// Preserve the native cardinal strides: $0126 horizontally and
			// $0100 vertically, including the game's pixel-aspect correction.
			m_move_vx = scale(move.vx, 0x126);
			m_move_vy = scale(move.vy, 0x100);
			for (unsigned i = 0; i < count; ++i)
			{
				const aim_velocity velocity = count == 12 ? AIM_VELOCITIES_12[i] : AIM_VELOCITIES_16[i];
				if (velocity.x == move.vx && velocity.y == move.vy)
					m_move_frame = (count == 12 ? 0 : 12) + i;
			}
			static constexpr uint8_t directions[] = { 8, 9, 1, 5, 4, 6, 2, 10 };
			const unsigned sector = (((320 - move.angle) & 255) * 8 + 128) / 256 % 8;
			data = (data & 0xf0) | directions[sector];
		});
	program.install_read_tap(0x8b54, 0x8b54, "analog_movement_velocity",
		[this, &program](offs_t, uint8_t &, uint8_t)
		{
			if (!machine().side_effects_disabled() && m_maincpu->pcbase() == 0x8b52
				&& m_maincpu->state_int(Z80_IX) == 0xe100 && m_move_analog
				&& movement_direction_count() != 8 && player_one_active(program))
			{
				m_maincpu->set_state_int(Z80_DE, uint16_t(m_move_vx));
				m_maincpu->set_state_int(Z80_BC, uint16_t(m_move_vy));
			}
		});
	m_has_analog_move = true;
}

void commando_state::install_analog_aim(address_space &program)
{
	const uint8_t *const rom = memregion("maincpu")->base();
	// Verify the four native velocity writes and the jump after initialization.
	for (unsigned i = 0; i < 4; ++i)
	{
		const offs_t pc = i < 2 ? 0x93c6 + 3 * i : 0x93cf + 3 * (i - 2);
		if (m_decrypted_opcodes[pc] != 0xdd || m_decrypted_opcodes[pc + 1] != (i & 1 ? 0x75 : 0x74)
			|| rom[pc + 2] != 0x0b + i)
		{
			logerror("Analog aim requires the original Commando (World) bullet initialization\n");
			return;
		}
	}
	if (m_decrypted_opcodes[0x93d9] != 0xc3 || rom[0x93da] != 0x47 || rom[0x93db] != 0x86)
	{
		logerror("Analog aim requires the original Commando (World) bullet initialization exit\n");
		return;
	}
	program.install_read_tap(0x93da, 0x93da, "analog_bullet_velocity",
		[this, &program](offs_t, uint8_t &, uint8_t)
		{
			if (machine().side_effects_disabled() || m_maincpu->pcbase() != 0x93d9 || !m_pending_aim)
				return;
			m_pending_aim = false;
			if (!dual_stick_active(program) || m_maincpu->state_int(Z80_IX) != m_pending_aim_slot)
				return;
			// Keep the native position updates, collision checks and sprite records.
			// Velocity words are stored high byte first in each bullet's RAM slot.
			program.write_byte(m_pending_aim_slot + 0x0b, uint16_t(m_pending_aim_vx) >> 8);
			program.write_byte(m_pending_aim_slot + 0x0c, uint16_t(m_pending_aim_vx) & 0xff);
			program.write_byte(m_pending_aim_slot + 0x0d, uint16_t(m_pending_aim_vy) >> 8);
			program.write_byte(m_pending_aim_slot + 0x0e, uint16_t(m_pending_aim_vy) & 0xff);
		});
	m_has_analog_aim = true;
}

uint8_t commando_state::aim_angle_r()
{
	address_space &program = m_maincpu->space(AS_PROGRAM);
	if (!machine().side_effects_disabled())
		m_pending_aim = false;
	if (!dual_stick_active(program))
		return program.read_byte(0xe102);

	uint8_t const angle = m_aim_angle != 0xff ? m_aim_angle : program.read_byte(0xe102);
	if (!machine().side_effects_disabled())
	{
		// The game reads this angle only after reserving a bullet slot.
		m_shot_angle = angle;
		m_shot_aim_frame = 0xff;
		if (m_aim_analog && m_aim_angle != 0xff)
		{
			// Face the nearest original pose; clockwise wins an exact tie.
			m_shot_angle = (angle + 15) & 0xe0;
			if (m_shot_angle == 0x80)
				m_shot_angle = 0x7f;
			const unsigned count = aim_direction_count();
			for (unsigned i = 0; i < count; ++i)
			{
				const aim_velocity velocity = count == 12 ? AIM_VELOCITIES_12[i] : AIM_VELOCITIES_16[i];
				if (velocity.x == m_aim_vx && velocity.y == m_aim_vy)
					m_shot_aim_frame = (count == 12 ? 0 : 12) + i;
			}
			m_pending_aim_slot = m_maincpu->state_int(Z80_IX);
			m_pending_aim_vx = m_aim_vx;
			m_pending_aim_vy = m_aim_vy;
			m_pending_aim = true;
		}
		m_shot_pose_until = m_screen->frame_number() + 8;
	}
	return angle;
}

void commando_state::update_air_support(address_space &program)
{
	bool const held = BIT(m_air_support->read(), 0);
	bool const pressed = held && !m_air_support_held;
	m_air_support_held = held;
	if (!enhancement_enabled(AIR_SUPPORT_SETTING) || !player_one_active(program) || program.read_byte(0xe001) != 4)
		return;

	int const elapsed = air_pass_elapsed();
	if (elapsed < 0)
	{
		uint8_t const stock = program.read_byte(GRENADE_STOCK);
		if (pressed && stock && program.read_byte(0xe100) == 0xff
			&& m_helicopter_captured == (1U << HELICOPTER_PHASES) - 1)
		{
			m_air_pass_start = m_screen->frame_number();
			m_air_stock_at_press = stock;
		}
		return;
	}

	if (elapsed >= AIR_DROP_FRAME && m_air_stock_at_press)
	{
		if (program.read_byte(0xe100) == 0xff)
			release_air_grenades(program);
		m_air_stock_at_press = 0;
		return;
	}

	if (!m_air_grenade_count)
		return;

	++m_air_grenade_age;
	if (m_air_grenade_age < AIR_GRENADE_FUSE + AIR_BLAST_FRAMES && program.read_byte(0xe062))
	{
		// Keep the landing positions tied to the map as the screen scrolls.
		for (int i = 0; i < m_air_grenade_count; ++i)
			--m_air_grenade_x[i];
	}
	if (m_air_grenade_age == AIR_GRENADE_FUSE)
		detonate_air_grenades(program);
	if (m_air_grenade_age == AIR_GRENADE_FUSE + AIR_BLAST_FRAMES)
		m_air_grenade_count = 0;
}

void commando_state::release_air_grenades(address_space &program)
{
	uint8_t const stock = program.read_byte(GRENADE_STOCK);
	uint8_t const used = std::min(stock, m_air_stock_at_press);
	m_air_grenade_count = std::min<int>(MAX_GRENADE_STOCK, 10 * (used >> 4) + (used & 0x0f));
	if (!m_air_grenade_count)
		return;

	int const remaining = 10 * (stock >> 4) + (stock & 0x0f) - m_air_grenade_count;
	program.write_byte(GRENADE_STOCK, (remaining / 10 << 4) | (remaining % 10));
	queue_game_command(program, 0x0b, 0); // Refresh the original grenade HUD.
	queue_game_sound(program, 0x06);
	m_air_grenade_age = 0;

	uint8_t const player_x = program.read_byte(0xe105);
	uint8_t const player_y = program.read_byte(0xe103);
	for (int i = 0; i < m_air_grenade_count; ++i)
	{
		uint8_t x = 24 + machine().rand() % 192;
		uint8_t const y = 32 + machine().rand() % 176;
		if (std::abs(int(y) - int(player_y)) < 40 && std::abs(int(x) - int(player_x)) < 40)
			x += x < 120 ? 96 : -96;
		m_air_grenade_x[i] = x;
		m_air_grenade_y[i] = y;
	}
}

void commando_state::detonate_air_grenades(address_space &program)
{
	// The manual grenade has one object and one blast position. Test each
	// target against the whole salvo with the original $91a1/$91cf hitboxes.
	auto const in_blast = [this](uint8_t x, uint8_t y, int x_before, int x_size, int y_before, int y_size)
	{
		for (int i = 0; i < m_air_grenade_count; ++i)
			if (uint8_t(x - m_air_grenade_x[i] + x_before) < x_size
				&& uint8_t(y - m_air_grenade_y[i] + y_before) < y_size)
				return true;
		return false;
	};

	int hits = 0;
	for (offs_t soldier = 0xe600; soldier < 0xe700; soldier += 0x20)
		if (program.read_byte(soldier) == 0xff
			&& in_blast(program.read_byte(soldier + 5), program.read_byte(soldier + 3), 0x28, 0x40, 0x18, 0x31))
		{
			program.write_byte(soldier, 0x3f);
			++hits;
		}
	for (offs_t object = 0xe800; object < 0xe8c0; object += 0x10)
		if (program.read_byte(object) == 0xff && !program.read_byte(object + 6)
			&& in_blast(program.read_byte(object + 5), program.read_byte(object + 3), 0x13, 0x19, 0x0e, 0x0f))
		{
			program.write_byte(object, 0x3f);
			++hits;
		}
	if (program.read_byte(0xe100) == 0xff
		&& in_blast(program.read_byte(0xe105), program.read_byte(0xe103), 0x10, 0x21, 0x10, 0x21))
		program.write_byte(0xe100, 0x3f);

	// Each target scores once, even if it was covered by several explosions.
	for (; hits > 0; hits -= 8)
		queue_game_command(program, 0x05, program.read_byte(0x92bb + std::min(hits, 8) - 1));
	queue_game_sound(program, 0x07);
}

void commando_state::air_blast_position_r(address_space &program, offs_t offset, uint8_t &data)
{
	if (!m_air_grenade_count || m_air_grenade_age != AIR_GRENADE_FUSE
		|| machine().side_effects_disabled() || !enhancement_enabled(AIR_SUPPORT_SETTING) || !player_one_active(program))
		return;

	// Special targets use a shared explosion flag and call $1ae1 with their
	// own hitbox in HL/DE. Present a matching blast to that original routine.
	if (offset == 0xe09c)
	{
		if (!data && m_maincpu->pcbase() != 0x1ae1)
			data = 1;
	}
	else if (offset == 0xe09d && m_maincpu->pcbase() == 0x1ae1)
	{
		uint16_t const target = m_maincpu->state_int(Z80_IX);
		uint16_t const y_range = m_maincpu->state_int(Z80_HL);
		uint16_t const x_range = m_maincpu->state_int(Z80_DE);
		uint8_t const y = program.read_byte(target + 3);
		uint8_t const x = program.read_byte(target + 5);
		m_air_blast_index = MAX_GRENADE_STOCK;
		for (int i = 0; i < m_air_grenade_count; ++i)
		{
			if (uint8_t(m_air_grenade_y[i] - y + (y_range >> 8)) < (y_range & 0xff)
				&& uint8_t(m_air_grenade_x[i] - x + (x_range >> 8)) < (x_range & 0xff))
			{
				m_air_blast_index = i;
				data = m_air_grenade_y[i];
				return;
			}
		}
		// With no matching air blast, either test the manual grenade or fail
		// the native comparison by returning exactly the upper bound.
		if (!program.read_byte(0xe09c))
			data = y + (y_range & 0xff) - (y_range >> 8);
	}
	else if (offset == 0xe09e && m_maincpu->pcbase() == 0x1aea && m_air_blast_index < m_air_grenade_count)
	{
		data = m_air_grenade_x[m_air_blast_index];
	}
}

void commando_state::queue_game_command(address_space &program, uint8_t command, uint8_t argument)
{
	// The original RST $38 command queue for the HUD and score.
	uint16_t const slot = program.read_word(0xed80);
	if (program.read_byte(slot) == 0xff)
	{
		program.write_byte(slot, command);
		program.write_byte(slot + 1, argument);
		program.write_word(0xed80, 0xed00 | ((slot + 2) & 0x3f));
	}
}

void commando_state::queue_game_sound(address_space &program, uint8_t sound)
{
	// Use the same buffered sound path as the manual grenade.
	uint16_t const slot = program.read_word(0xed86);
	if (program.read_byte(slot) == 0xff)
	{
		program.write_byte(slot, sound);
		program.write_word(0xed86, 0xed40 | ((slot + 1) & 0x1f));
	}
}

void commando_state::player_sprite_r(address_space &program, offs_t offset, uint8_t &data)
{
	bool const angle_read = offset == 0xe102 && m_maincpu->pcbase() == 0x8cbe;
	bool const idle_read = offset == 0xe113 && m_maincpu->pcbase() == 0x8cb1;
	if ((!angle_read && !idle_read) || machine().side_effects_disabled())
		return;

	u64 const frame = m_screen->frame_number();
	if (!m_shot_pose_until || frame > m_shot_pose_until
		|| !dual_stick_active(program) || program.read_byte(0xe100) != 0xff)
		return;

	// Redraw even when standing still, including once to restore the idle pose.
	// Change only the sprite routine's reads, leaving the player state alone.
	if (idle_read)
		data &= 0x7f;
	else if (frame < m_shot_pose_until)
		data = m_shot_angle;
}

uint8_t commando_state::aim_fire_r()
{
	address_space &program = m_maincpu->space(AS_PROGRAM);
	uint8_t const original = program.read_byte(0xe00c);
	if (machine().side_effects_disabled())
		return original;

	const unsigned mode = aim_direction_count();
	if (mode != m_aim_mode)
	{
		// Do not reinterpret a queued burst's old heading in a new mode.
		if (dual_stick_active(program) && program.read_byte(0xe001) == 4)
			program.write_byte(0xe089, 0);
		m_aim_mode = mode;
		m_aim_angle = 0xff;
		m_aim_analog = false;
		m_aim_held = false;
		m_pending_aim = false;
		m_aim_next_fire = 0;
		m_shot_pose_until = 0;
	}

	if (!dual_stick_active(program) || program.read_byte(0xe001) != 4)
	{
		m_aim_held = false;
		m_aim_angle = 0xff;
		m_aim_analog = false;
		m_pending_aim = false;
		m_shot_pose_until = 0;
		return original;
	}

	const aim_input aim = read_aim();
	const auto latch_aim = [this, &aim]()
	{
		m_aim_angle = aim.angle;
		m_aim_analog = aim.analog;
		m_aim_vx = aim.vx;
		m_aim_vy = aim.vy;
	};
	bool const was_held = m_aim_held;
	m_aim_held = aim.angle != 0xff;
	uint8_t const queued = program.read_byte(0xe089);
	if (!queued)
	{
		m_aim_angle = 0xff;
		m_aim_analog = false;
	}
	if (!m_aim_held)
		return original;

	if (m_aim_angle != 0xff || ((original & 7) == 1))
		latch_aim();

	u64 const frame = m_screen->frame_number();
	if (!queued && (!was_held || frame >= m_aim_next_fire))
	{
		// Start a fresh burst without adding to a burst still being fired.
		m_aim_next_fire = frame + DUAL_STICK_ROUNDS * DUAL_STICK_SHOT_INTERVAL;
		latch_aim();
		return (original & ~7) | 1;
	}
	return original;
}

void commando_state::aim_burst_operand_r(address_space &program, offs_t offset, uint8_t &data)
{
	if (m_aim_angle == 0xff || machine().side_effects_disabled())
		return;

	// Substitute only the immediate operands read by the aimed burst routine.
	switch (offset)
	{
	case 0x9351:
		if (m_maincpu->pcbase() == 0x9350 && dual_stick_active(program))
			data = DUAL_STICK_ROUNDS;
		break;
	case 0x936a:
		if (m_maincpu->pcbase() == 0x9369 && dual_stick_active(program))
			data = DUAL_STICK_SHOT_INTERVAL;
		break;
	}
}

void commando_state::aim_shot_queue_r(address_space &program, uint8_t &data)
{
	if (!data || m_aim_angle == 0xff || m_maincpu->pcbase() != 0x9358
		|| machine().side_effects_disabled() || !dual_stick_active(program)
		|| program.read_byte(0xe07c) != 1)
		return;

	// When the next shot is due, let it wait for a free slot instead of
	// letting the original allocator discard it. The queued count stays put.
	bool const expanded = expanded_bullets_active(program);
	offs_t const base = expanded ? PROJECTILE_RAM : ORIGINAL_BULLET_RAM;
	int const slots = expanded ? BULLET_SLOTS : ORIGINAL_BULLETS;
	for (offs_t slot = base; slot < base + slots * BULLET_BYTES; slot += BULLET_BYTES)
		if (!program.read_byte(slot))
			return;

	data = 0;
}

void commando_state::initials_fire_r(address_space &program, uint8_t &data)
{
	// The ROM already checks for a fresh press. Intercept only that check in
	// the initials routine, which normally allows four shots in flight.
	if (m_maincpu->pcbase() != 0x9ae8 || (data & 7) != 1 || machine().side_effects_disabled())
		return;

	// Don't let a right-stick direction confirm a letter if the controller
	// also reports it through the assigned fire input.
	if (dual_stick_active(program) && read_aim().angle != 0xff)
	{
		data &= ~7;
		return;
	}

	for (offs_t shot = 0xe200; shot < 0xe240; shot += 0x10)
		if (program.read_byte(shot))
		{
			data &= ~7;
			return;
		}
}

void commando_state::main_map(address_map &map)
{
	map(0x0000, 0xbfff).rom();
	map(0xc000, 0xc000).portr("SYSTEM");
	map(0xc001, 0xc001).portr("P1");
	map(0xc002, 0xc002).portr("P2");
	map(0xc003, 0xc003).portr("DSW1");
	map(0xc004, 0xc004).portr("DSW2");
	map(0xc800, 0xc800).w("soundlatch", FUNC(generic_latch_8_device::write));
	map(0xc804, 0xc804).w(FUNC(commando_state::control_w));
	map(0xc806, 0xc806).w(FUNC(commando_state::sprite_latch_w));
	map(0xc808, 0xc809).w(FUNC(commando_state::scrollx_w));
	map(0xc80a, 0xc80b).w(FUNC(commando_state::scrolly_w));
	map(0xd000, 0xd3ff).ram().w(FUNC(commando_state::videoram_w<1>)).share(m_videoram[1]);
	map(0xd400, 0xd7ff).ram().w(FUNC(commando_state::colorram_w<1>)).share(m_colorram[1]);
	map(0xd800, 0xdbff).ram().w(FUNC(commando_state::videoram_w<0>)).share(m_videoram[0]);
	map(0xdc00, 0xdfff).ram().w(FUNC(commando_state::colorram_w<0>)).share(m_colorram[0]);
	map(0xe000, 0xfdff).ram();
	map(0xfe00, 0xff7f).ram().share("spriteram");
	map(0xff80, 0xffff).ram();
}

void commando_state::decrypted_opcodes_map(address_map &map)
{
	map(0x0000, 0xbfff).rom().share(m_decrypted_opcodes);
}

void commando_state::sound_map(address_map &map)
{
	map(0x0000, 0x3fff).rom();
	map(0x4000, 0x47ff).ram();
	map(0x6000, 0x6000).r("soundlatch", FUNC(generic_latch_8_device::read));
	map(0x8000, 0x8001).w("ym1", FUNC(ym2203_device::write));
	map(0x8002, 0x8003).w("ym2", FUNC(ym2203_device::write));
}

// Input Ports

static INPUT_PORTS_START( commando )
	PORT_START("SYSTEM")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_START1 )
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_START2 )
	PORT_BIT( 0x0c, IP_ACTIVE_LOW, IPT_UNUSED )
	PORT_BIT( 0x30, IP_ACTIVE_LOW, IPT_UNKNOWN )
	PORT_BIT( 0x40, IP_ACTIVE_LOW, IPT_COIN2 )
	PORT_BIT( 0x80, IP_ACTIVE_LOW, IPT_COIN1 )

	PORT_START("P1")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_JOYSTICK_RIGHT ) PORT_8WAY
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_JOYSTICK_LEFT ) PORT_8WAY
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_JOYSTICK_DOWN ) PORT_8WAY
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_JOYSTICK_UP ) PORT_8WAY
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_BUTTON1 )
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_BUTTON2 )
	PORT_BIT( 0xc0, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("P2")
	PORT_BIT( 0x01, IP_ACTIVE_LOW, IPT_JOYSTICK_RIGHT ) PORT_8WAY PORT_COCKTAIL
	PORT_BIT( 0x02, IP_ACTIVE_LOW, IPT_JOYSTICK_LEFT ) PORT_8WAY PORT_COCKTAIL
	PORT_BIT( 0x04, IP_ACTIVE_LOW, IPT_JOYSTICK_DOWN ) PORT_8WAY PORT_COCKTAIL
	PORT_BIT( 0x08, IP_ACTIVE_LOW, IPT_JOYSTICK_UP ) PORT_8WAY PORT_COCKTAIL
	PORT_BIT( 0x10, IP_ACTIVE_LOW, IPT_BUTTON1 ) PORT_COCKTAIL
	PORT_BIT( 0x20, IP_ACTIVE_LOW, IPT_BUTTON2 ) PORT_COCKTAIL
	PORT_BIT( 0xc0, IP_ACTIVE_LOW, IPT_UNUSED )

	PORT_START("DSW1")
	PORT_DIPNAME( 0x03, 0x03, "Starting Area" ) PORT_DIPLOCATION("SW1:8,7")
	PORT_DIPSETTING(    0x03, "0 (Forest 1)" )
	PORT_DIPSETTING(    0x01, "2 (Desert 1)" )
	PORT_DIPSETTING(    0x02, "4 (Forest 2)" )
	PORT_DIPSETTING(    0x00, "6 (Desert 2)" )
	PORT_DIPNAME( 0x0c, 0x0c, DEF_STR( Lives ) ) PORT_DIPLOCATION("SW1:6,5")
	PORT_DIPSETTING(    0x04, "2" )
	PORT_DIPSETTING(    0x0c, "3" )
	PORT_DIPSETTING(    0x08, "4" )
	PORT_DIPSETTING(    0x00, "5" )
	PORT_DIPNAME( 0x30, 0x30, DEF_STR( Coin_B ) ) PORT_DIPLOCATION("SW1:4,3")
	PORT_DIPSETTING(    0x00, DEF_STR( 4C_1C ) )
	PORT_DIPSETTING(    0x20, DEF_STR( 3C_1C ) )
	PORT_DIPSETTING(    0x10, DEF_STR( 2C_1C ) )
	PORT_DIPSETTING(    0x30, DEF_STR( 1C_1C ) )
	PORT_DIPNAME( 0xc0, 0xc0, DEF_STR( Coin_A ) ) PORT_DIPLOCATION("SW1:1,2")
	PORT_DIPSETTING(    0x00, DEF_STR( 2C_1C ) )
	PORT_DIPSETTING(    0xc0, DEF_STR( 1C_1C ) )
	PORT_DIPSETTING(    0x40, DEF_STR( 1C_2C ) )
	PORT_DIPSETTING(    0x80, DEF_STR( 1C_3C ) )

	PORT_START("DSW2")
	PORT_DIPNAME( 0x07, 0x07, DEF_STR( Bonus_Life ) ) PORT_DIPLOCATION("SW2:8,7,6")
	PORT_DIPSETTING(    0x07, "10K 50K+" )
	PORT_DIPSETTING(    0x03, "10K 60K+" )
	PORT_DIPSETTING(    0x05, "20K 60K+" )
	PORT_DIPSETTING(    0x01, "20K 70K+" )
	PORT_DIPSETTING(    0x06, "30K 70K+" )
	PORT_DIPSETTING(    0x02, "30K 80K+" )
	PORT_DIPSETTING(    0x04, "40K 100K+" )
	PORT_DIPSETTING(    0x00, DEF_STR( None ) )
	PORT_DIPNAME( 0x08, 0x08, DEF_STR( Demo_Sounds ) ) PORT_DIPLOCATION("SW2:5")
	PORT_DIPSETTING(    0x00, DEF_STR( Off ) )
	PORT_DIPSETTING(    0x08, DEF_STR( On ) )
	PORT_DIPNAME( 0x10, 0x10, DEF_STR( Difficulty ) ) PORT_DIPLOCATION("SW2:4")
	PORT_DIPSETTING(    0x10, DEF_STR( Normal ) )
	PORT_DIPSETTING(    0x00, DEF_STR( Difficult ) )
	PORT_DIPNAME( 0x20, 0x00, DEF_STR( Flip_Screen ) ) PORT_DIPLOCATION("SW2:3")
	PORT_DIPSETTING(    0x00, DEF_STR( Off ) )
	PORT_DIPSETTING(    0x20, DEF_STR( On ) )
	PORT_DIPNAME( 0xc0, 0x00, DEF_STR( Cabinet ) ) PORT_DIPLOCATION("SW2:2,1")
	PORT_DIPSETTING(    0x00, DEF_STR( Upright ) )
	PORT_DIPSETTING(    0x40, "Upright Two Players" )
	PORT_DIPSETTING(    0xc0, DEF_STR( Cocktail ) )
INPUT_PORTS_END

static INPUT_PORTS_START( commando_world )
	PORT_INCLUDE(commando)

	PORT_START("DUAL_STICK")
	PORT_CONFNAME( 0x01, 0x00, "Dual Stick (P1)" )
	PORT_CONFSETTING(    0x00, DEF_STR( Off ) )
	PORT_CONFSETTING(    0x01, DEF_STR( On ) )
	PORT_CONFNAME( 0x06, 0x00, "Aim Directions (P1)" )
	PORT_CONFSETTING(    0x00, "8" )
	PORT_CONFSETTING(    0x02, "12" )
	PORT_CONFSETTING(    0x04, "16" )

	PORT_CONFNAME( 0x18, 0x00, "Movement Directions (P1)" )
	PORT_CONFSETTING(    0x00, "8" )
	PORT_CONFSETTING(    0x08, "12" )
	PORT_CONFSETTING(    0x10, "16" )

	PORT_START("ENHANCEMENTS")
	PORT_CONFNAME( 0x01, 0x00, "Air Support (P1)" )
	PORT_CONFSETTING(    0x00, DEF_STR( Off ) )
	PORT_CONFSETTING(    0x01, DEF_STR( On ) )
	PORT_CONFNAME( 0x02, 0x00, "More Bullets (P1)" )
	PORT_CONFSETTING(    0x00, DEF_STR( Off ) )
	PORT_CONFSETTING(    0x02, DEF_STR( On ) )

	PORT_START("AIM")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_JOYSTICKRIGHT_RIGHT ) PORT_8WAY PORT_NAME("P1 Aim Right")
	PORT_BIT( 0x02, IP_ACTIVE_HIGH, IPT_JOYSTICKRIGHT_LEFT ) PORT_8WAY PORT_NAME("P1 Aim Left")
	PORT_BIT( 0x04, IP_ACTIVE_HIGH, IPT_JOYSTICKRIGHT_DOWN ) PORT_8WAY PORT_NAME("P1 Aim Down")
	PORT_BIT( 0x08, IP_ACTIVE_HIGH, IPT_JOYSTICKRIGHT_UP ) PORT_8WAY PORT_NAME("P1 Aim Up")

	PORT_START("AIM_X")
	PORT_BIT( 0xffff, 0x8000, IPT_AD_STICK_X ) PORT_NAME("P1 Aim X (Analog)") PORT_SENSITIVITY(100) PORT_KEYDELTA(0)
		PORT_CODE(JOYCODE_Z_INDEXED(0)) PORT_CODE_DEC(INPUT_CODE_INVALID) PORT_CODE_INC(INPUT_CODE_INVALID)
	PORT_START("AIM_Y")
	PORT_BIT( 0xffff, 0x8000, IPT_AD_STICK_Y ) PORT_NAME("P1 Aim Y (Analog)") PORT_SENSITIVITY(100) PORT_KEYDELTA(0)
		PORT_CODE(JOYCODE_W_INDEXED(0)) PORT_CODE_DEC(INPUT_CODE_INVALID) PORT_CODE_INC(INPUT_CODE_INVALID)

	PORT_START("MOVE_X")
	PORT_BIT( 0xffff, 0x8000, IPT_AD_STICK_X ) PORT_NAME("P1 Move X (Analog)") PORT_SENSITIVITY(100) PORT_KEYDELTA(0)
		PORT_CODE(JOYCODE_X_INDEXED(0)) PORT_CODE_DEC(INPUT_CODE_INVALID) PORT_CODE_INC(INPUT_CODE_INVALID)
	PORT_START("MOVE_Y")
	PORT_BIT( 0xffff, 0x8000, IPT_AD_STICK_Y ) PORT_NAME("P1 Move Y (Analog)") PORT_SENSITIVITY(100) PORT_KEYDELTA(0)
		PORT_CODE(JOYCODE_Y_INDEXED(0)) PORT_CODE_DEC(INPUT_CODE_INVALID) PORT_CODE_INC(INPUT_CODE_INVALID)

	PORT_START("AIR_SUPPORT")
	PORT_BIT( 0x01, IP_ACTIVE_HIGH, IPT_BUTTON3 ) PORT_NAME("P1 Air Support")
INPUT_PORTS_END

static INPUT_PORTS_START( commandou )
	PORT_INCLUDE(commando)

	PORT_MODIFY("DSW2")
	PORT_SERVICE_DIPLOC( 0x08, IP_ACTIVE_LOW, "SW2:5" )
INPUT_PORTS_END

/* Graphics Layouts */

static const gfx_layout charlayout =
{
	8, 8,
	RGN_FRAC(1,1),
	2,
	{ 4, 0 },
	{ 0, 1, 2, 3, 8+0, 8+1, 8+2, 8+3 },
	{ 0*16, 1*16, 2*16, 3*16, 4*16, 5*16, 6*16, 7*16 },
	16*8
};

static const gfx_layout tilelayout =
{
	16, 16,
	RGN_FRAC(1,3),
	3,
	{ RGN_FRAC(0,3), RGN_FRAC(1,3), RGN_FRAC(2,3) },
	{ 0, 1, 2, 3, 4, 5, 6, 7,
			16*8+0, 16*8+1, 16*8+2, 16*8+3, 16*8+4, 16*8+5, 16*8+6, 16*8+7 },
	{ 0*8, 1*8, 2*8, 3*8, 4*8, 5*8, 6*8, 7*8,
			8*8, 9*8, 10*8, 11*8, 12*8, 13*8, 14*8, 15*8 },
	32*8
};

static const gfx_layout spritelayout =
{
	16, 16,
	RGN_FRAC(1,2),
	4,
	{ RGN_FRAC(1,2)+4, RGN_FRAC(1,2)+0, 4, 0 },
	{ 0, 1, 2, 3, 8+0, 8+1, 8+2, 8+3,
			32*8+0, 32*8+1, 32*8+2, 32*8+3, 33*8+0, 33*8+1, 33*8+2, 33*8+3 },
	{ 0*16, 1*16, 2*16, 3*16, 4*16, 5*16, 6*16, 7*16,
			8*16, 9*16, 10*16, 11*16, 12*16, 13*16, 14*16, 15*16 },
	64*8
};

// Graphics Decode Information

static GFXDECODE_START( gfx_commando )
	GFXDECODE_ENTRY( "chars",   0, charlayout,   192, 16 ) // colors 192-255
	GFXDECODE_ENTRY( "tiles",   0, tilelayout,     0, 16 ) // colors   0-127
	GFXDECODE_ENTRY( "sprites", 0, spritelayout, 128,  4 ) // colors 128-191
GFXDECODE_END

// Interrupt Generator

TIMER_DEVICE_CALLBACK_MEMBER(commando_state::scanline)
{
	// interrupts at scanline specified in PROM
	const int scanline = param;
	const uint8_t irq = m_irqprom[scanline & 0xff];

	// RST 08h at scanline 109 (unused)
	// RST 10h at scanline 240 (vblank)
	if (irq & 8)
	{
		m_irq_vector = 0xc7 | (irq << 3 & 0x18);
		m_maincpu->set_input_line(0, ASSERT_LINE);
	}

	// 4 audio interrupts per frame
	if (irq & 4)
		m_audiocpu->set_input_line(0, ASSERT_LINE);
}

IRQ_CALLBACK_MEMBER(commando_state::maincpu_acknowledge_irq)
{
	m_maincpu->set_input_line(0, CLEAR_LINE);
	return m_irq_vector;
}

IRQ_CALLBACK_MEMBER(commando_state::audiocpu_acknowledge_irq)
{
	m_audiocpu->set_input_line(0, CLEAR_LINE);
	return 0xff;
}

// Machine Driver

void commando_state::machine_start()
{
	save_item(NAME(m_scroll_x));
	save_item(NAME(m_scroll_y));
	save_item(NAME(m_irq_vector));
	if (m_dual_stick)
	{
		save_item(NAME(m_aim_mode));
		save_item(NAME(m_aim_analog));
		save_item(NAME(m_aim_vx));
		save_item(NAME(m_aim_vy));
		save_item(NAME(m_pending_aim));
		save_item(NAME(m_pending_aim_slot));
		save_item(NAME(m_pending_aim_vx));
		save_item(NAME(m_pending_aim_vy));
		save_item(NAME(m_aim_held));
		save_item(NAME(m_aim_next_fire));
		save_item(NAME(m_aim_angle));
		save_item(NAME(m_shot_pose_until));
		save_item(NAME(m_shot_angle));
		save_item(NAME(m_shot_aim_frame));
		save_item(NAME(m_player_aim_frame));
		save_item(NAME(m_player_walk_frame));
		save_item(NAME(m_player_walk_tick));
		save_item(NAME(m_player_last_position));
		save_item(NAME(m_move_analog));
		save_item(NAME(m_move_vx));
		save_item(NAME(m_move_vy));
		save_item(NAME(m_move_frame));
		save_item(NAME(m_extra_bullet_ram));
		save_item(NAME(m_extra_bullet_sprites));
		save_item(NAME(m_extra_bullet_buffer));
		save_item(NAME(m_helicopter));
		save_item(NAME(m_helicopter_body));
		save_item(NAME(m_helicopter_visible));
		save_item(NAME(m_helicopter_captured));
		save_item(NAME(m_air_support_held));
		save_item(NAME(m_air_pass_start));
		save_item(NAME(m_air_stock_at_press));
		save_item(NAME(m_air_grenade_count));
		save_item(NAME(m_air_blast_index));
		save_item(NAME(m_air_grenade_age));
		save_item(NAME(m_air_grenade_x));
		save_item(NAME(m_air_grenade_y));
	}
}

void commando_state::machine_reset()
{
	m_scroll_x[0] = 0;
	m_scroll_x[1] = 0;
	m_scroll_y[0] = 0;
	m_scroll_y[1] = 0;
	m_aim_held = false;
	m_aim_next_fire = 0;
	m_aim_angle = 0xff;
	m_aim_mode = m_dual_stick ? aim_direction_count() : 8;
	m_aim_analog = false;
	m_aim_vx = m_aim_vy = 0;
	m_pending_aim = false;
	m_pending_aim_slot = 0;
	m_pending_aim_vx = m_pending_aim_vy = 0;
	m_shot_pose_until = 0;
	m_shot_angle = 0;
	m_shot_aim_frame = m_player_aim_frame = m_move_frame = 0xff;
	m_player_walk_frame = m_player_walk_tick = 0;
	m_player_last_position = 0;
	m_move_analog = false;
	m_move_vx = m_move_vy = 0;
	m_air_support_held = false;
	m_air_pass_start = 0;
	m_air_stock_at_press = 0;
	m_air_grenade_count = 0;
	m_air_blast_index = MAX_GRENADE_STOCK;
	m_air_grenade_age = 0;
	std::fill(std::begin(m_extra_bullet_ram), std::end(m_extra_bullet_ram), 0);
	std::fill(std::begin(m_extra_bullet_sprites), std::end(m_extra_bullet_sprites), 0);
	std::fill(std::begin(m_extra_bullet_buffer), std::end(m_extra_bullet_buffer), 0);
}


void commando_state::commando(machine_config &config)
{
	static constexpr XTAL MAIN = 12_MHz_XTAL;
	static constexpr XTAL PHI_B = MAIN / 2 / 2;
	static constexpr XTAL PHI_MAIN = MAIN / 2 / 2; // As seen in the schematics:
	// the signal goes into a bus arbitration logic that doesn't affect its frequency
	// although the CPU gets slowed down when accessing char/background memories

	// basic machine hardware
	Z80(config, m_maincpu, PHI_MAIN); // 3 MHz
	m_maincpu->set_addrmap(AS_PROGRAM, &commando_state::main_map);
	m_maincpu->set_addrmap(AS_OPCODES, &commando_state::decrypted_opcodes_map);
	m_maincpu->set_irq_acknowledge_callback(FUNC(commando_state::maincpu_acknowledge_irq));

	Z80(config, m_audiocpu, PHI_B); // 3 MHz
	m_audiocpu->set_addrmap(AS_PROGRAM, &commando_state::sound_map);
	m_audiocpu->set_irq_acknowledge_callback(FUNC(commando_state::audiocpu_acknowledge_irq));

	TIMER(config, "scantimer").configure_scanline(FUNC(commando_state::scanline), "screen", 0, 1);

	// video hardware
	screen_device &screen(SCREEN(config, "screen"));
	screen.set_raw(MAIN / 2, 384, 0, 256, 262, 16, 240); // hsync is 306..333 (offset by 128), vsync is 251..253 (offset by 6)
	screen.set_screen_update(FUNC(commando_state::screen_update));
	screen.set_palette(m_palette);

	GFXDECODE(config, m_gfxdecode, m_palette, gfx_commando);
	PALETTE(config, m_palette, palette_device::RGB_444_PROMS, "proms", 256);

	BUFFERED_SPRITERAM8(config, m_spriteram);

	// sound hardware
	SPEAKER(config, "mono").front_center();

	GENERIC_LATCH_8(config, "soundlatch");

	YM2203(config, "ym1", PHI_B / 2).add_route(ALL_OUTPUTS, "mono", 0.15);
	YM2203(config, "ym2", PHI_B / 2).add_route(ALL_OUTPUTS, "mono", 0.15);
}


// ROMs

ROM_START( commando )
	ROM_REGION( 0xc000, "maincpu", 0 )
	ROM_LOAD( "cm04.9m",  0x0000, 0x8000, CRC(8438b694) SHA1(e154478d8f1b635355bd777370acabe49cb9d309) )
	ROM_LOAD( "cm03.8m",  0x8000, 0x4000, CRC(35486542) SHA1(531a85c9e03970ce037be84f2240c2df6f6e3ec1) )

	ROM_REGION( 0x10000, "audiocpu", 0 )
	ROM_LOAD( "cm02.9f",  0x0000, 0x4000, CRC(f9cc4a74) SHA1(ee8dd73919c6f47f62cc6d999de9510db9f79b8f) )

	ROM_REGION( 0x4000, "chars", 0 )
	ROM_LOAD( "vt01.5d",  0x0000, 0x4000, CRC(505726e0) SHA1(2435c87c9c9d78a6e703cf0e1f6a0288207fcd4c) )

	ROM_REGION( 0x18000, "tiles", 0 )
	ROM_LOAD( "vt11.5a",  0x00000, 0x4000, CRC(7b2e1b48) SHA1(5d49e1d8146e4ef744445b68f35677302e875a85) ) // SCR X
	ROM_LOAD( "vt12.6a",  0x04000, 0x4000, CRC(81b417d3) SHA1(5ec7e3f0c8069384a5f6eb39232c228b9d7b8c0c) ) // SCR X
	ROM_LOAD( "vt13.7a",  0x08000, 0x4000, CRC(5612dbd2) SHA1(9e4e1a22b6cbf60607b9a81dae34482ae55f7c47) ) // SCR Y
	ROM_LOAD( "vt14.8a",  0x0c000, 0x4000, CRC(2b2dee36) SHA1(8792278464fa3da47176582025f6673a15a581e2) ) // SCR Y
	ROM_LOAD( "vt15.9a",  0x10000, 0x4000, CRC(de70babf) SHA1(6717e23baf55f84d3143fb432140a7c3e102ac26) ) // SCR Z
	ROM_LOAD( "vt16.10a", 0x14000, 0x4000, CRC(14178237) SHA1(f896e71c7004349c9a46155edfd9f0aaa186065d) ) // SCR Z

	ROM_REGION( 0x18000, "sprites", 0 )
	ROM_LOAD( "vt05.7e",  0x00000, 0x4000, CRC(79f16e3d) SHA1(04e1f03a4d6b4cc2b81bce3a290bbb95de900d35) )
	ROM_LOAD( "vt06.8e",  0x04000, 0x4000, CRC(26fee521) SHA1(2fbfc73ee860f72a20229a01d4da9f5cc2e858d3) )
	ROM_LOAD( "vt07.9e",  0x08000, 0x4000, CRC(ca88bdfd) SHA1(548b05460bc7983cc81f15c70e87f47d10db2812) )
	ROM_LOAD( "vt08.7h",  0x0c000, 0x4000, CRC(2019c883) SHA1(883c0156ceab99f4849fe36972c4162b4ac8c216) )
	ROM_LOAD( "vt09.8h",  0x10000, 0x4000, CRC(98703982) SHA1(ba9a9b0dcadd4f52502828408c4a19b0bd518351) )
	ROM_LOAD( "vt10.9h",  0x14000, 0x4000, CRC(f069d2f8) SHA1(2c92300a9407470b34965021de882f1f7a84730c) )

	ROM_REGION( 0x0100, "irqprom", 0 )
	ROM_LOAD( "vtb5.6l",  0x0000, 0x0100, CRC(712ac508) SHA1(5349d722ab6733afdda65f6e0a98322f0d515e86) ) // interrupt timing

	ROM_REGION( 0x500, "proms", 0 )
	ROM_LOAD( "vtb1.1d",  0x0000, 0x0100, CRC(3aba15a1) SHA1(8b057f6e26155dd9e48bde182e680fce4519f600) ) // red
	ROM_LOAD( "vtb2.2d",  0x0100, 0x0100, CRC(88865754) SHA1(ca6dddca98baf00a65b2fb70b69cf4704ef8c831) ) // green
	ROM_LOAD( "vtb3.3d",  0x0200, 0x0100, CRC(4c14c3f6) SHA1(644ac17c7413f094ec9a15cba87bbd421b26321f) ) // blue
	ROM_LOAD( "vtb4.1h",  0x0300, 0x0100, CRC(b388c246) SHA1(038f9851699331ad887b6281a9df053dca3db8fd) ) // palette selector (not used)
	ROM_LOAD( "vtb6.6e",  0x0400, 0x0100, CRC(0eaf5158) SHA1(bafd4108708f66cd7b280e47152b108f3e254fc9) ) // video timing (not used)
ROM_END

ROM_START( commandou )
	ROM_REGION( 0xc000, "maincpu", 0 )
	ROM_LOAD( "u4-f.9m",  0x0000, 0x8000, CRC(a6118935) SHA1(d5811968b23d61e344e151747bcc3c0ed2b9497b) )
	ROM_LOAD( "u3-f.8m",  0x8000, 0x4000, CRC(24f49684) SHA1(d38a7bd9f3b506747a03f6b94c3f8a2d9fc59166) )

	ROM_REGION( 0x10000, "audiocpu", 0 )
	ROM_LOAD( "cm02.9f",  0x0000, 0x4000, CRC(f9cc4a74) SHA1(ee8dd73919c6f47f62cc6d999de9510db9f79b8f) )

	ROM_REGION( 0x4000, "chars", 0 )
	ROM_LOAD( "vt01.5d",  0x0000, 0x4000, CRC(505726e0) SHA1(2435c87c9c9d78a6e703cf0e1f6a0288207fcd4c) )

	ROM_REGION( 0x18000, "tiles", 0 )
	ROM_LOAD( "vt11.5a",  0x00000, 0x4000, CRC(7b2e1b48) SHA1(5d49e1d8146e4ef744445b68f35677302e875a85) ) // SCR X
	ROM_LOAD( "vt12.6a",  0x04000, 0x4000, CRC(81b417d3) SHA1(5ec7e3f0c8069384a5f6eb39232c228b9d7b8c0c) ) // SCR X
	ROM_LOAD( "vt13.7a",  0x08000, 0x4000, CRC(5612dbd2) SHA1(9e4e1a22b6cbf60607b9a81dae34482ae55f7c47) ) // SCR Y
	ROM_LOAD( "vt14.8a",  0x0c000, 0x4000, CRC(2b2dee36) SHA1(8792278464fa3da47176582025f6673a15a581e2) ) // SCR Y
	ROM_LOAD( "vt15.9a",  0x10000, 0x4000, CRC(de70babf) SHA1(6717e23baf55f84d3143fb432140a7c3e102ac26) ) // SCR Z
	ROM_LOAD( "vt16.10a", 0x14000, 0x4000, CRC(14178237) SHA1(f896e71c7004349c9a46155edfd9f0aaa186065d) ) // SCR Z

	ROM_REGION( 0x18000, "sprites", 0 )
	ROM_LOAD( "vt05.7e",  0x00000, 0x4000, CRC(79f16e3d) SHA1(04e1f03a4d6b4cc2b81bce3a290bbb95de900d35) )
	ROM_LOAD( "vt06.8e",  0x04000, 0x4000, CRC(26fee521) SHA1(2fbfc73ee860f72a20229a01d4da9f5cc2e858d3) )
	ROM_LOAD( "vt07.9e",  0x08000, 0x4000, CRC(ca88bdfd) SHA1(548b05460bc7983cc81f15c70e87f47d10db2812) )
	ROM_LOAD( "vt08.7h",  0x0c000, 0x4000, CRC(2019c883) SHA1(883c0156ceab99f4849fe36972c4162b4ac8c216) )
	ROM_LOAD( "vt09.8h",  0x10000, 0x4000, CRC(98703982) SHA1(ba9a9b0dcadd4f52502828408c4a19b0bd518351) )
	ROM_LOAD( "vt10.9h",  0x14000, 0x4000, CRC(f069d2f8) SHA1(2c92300a9407470b34965021de882f1f7a84730c) )

	ROM_REGION( 0x0100, "irqprom", 0 )
	ROM_LOAD( "vtb5.6l",  0x0000, 0x0100, CRC(712ac508) SHA1(5349d722ab6733afdda65f6e0a98322f0d515e86) ) // interrupt timing

	ROM_REGION( 0x500, "proms", 0 )
	ROM_LOAD( "vtb1.1d",  0x0000, 0x0100, CRC(3aba15a1) SHA1(8b057f6e26155dd9e48bde182e680fce4519f600) ) // red
	ROM_LOAD( "vtb2.2d",  0x0100, 0x0100, CRC(88865754) SHA1(ca6dddca98baf00a65b2fb70b69cf4704ef8c831) ) // green
	ROM_LOAD( "vtb3.3d",  0x0200, 0x0100, CRC(4c14c3f6) SHA1(644ac17c7413f094ec9a15cba87bbd421b26321f) ) // blue
	ROM_LOAD( "vtb4.1h",  0x0300, 0x0100, CRC(b388c246) SHA1(038f9851699331ad887b6281a9df053dca3db8fd) ) // palette selector (not used)
	ROM_LOAD( "vtb6.6e",  0x0400, 0x0100, CRC(0eaf5158) SHA1(bafd4108708f66cd7b280e47152b108f3e254fc9) ) // video timing (not used)
ROM_END

ROM_START( commandoj )
	ROM_REGION( 0xc000, "maincpu", 0 )
	ROM_LOAD( "so04.9m", 0x0000, 0x8000, CRC(d3f2bfb3) SHA1(738a5673ac6a907cb04cfb125e8aab3f7437b9d2) )
	ROM_LOAD( "so03.8m", 0x8000, 0x4000, CRC(ed01f472) SHA1(fa181293ae8f0fee78d412259eb81f6de1e1307a) )

	ROM_REGION( 0x10000, "audiocpu", 0 )
	ROM_LOAD( "so02.9f", 0x0000, 0x4000, CRC(ca20aca5) SHA1(206a8fd4a8985e7ceed7de8349ba02627e881503) )

	ROM_REGION( 0x4000, "chars", 0 )
	ROM_LOAD( "vt01.5d",  0x0000, 0x4000, CRC(505726e0) SHA1(2435c87c9c9d78a6e703cf0e1f6a0288207fcd4c) )

	ROM_REGION( 0x18000, "tiles", 0 )
	ROM_LOAD( "vt11.5a",  0x00000, 0x4000, CRC(7b2e1b48) SHA1(5d49e1d8146e4ef744445b68f35677302e875a85) ) // SCR X
	ROM_LOAD( "vt12.6a",  0x04000, 0x4000, CRC(81b417d3) SHA1(5ec7e3f0c8069384a5f6eb39232c228b9d7b8c0c) ) // SCR X
	ROM_LOAD( "vt13.7a",  0x08000, 0x4000, CRC(5612dbd2) SHA1(9e4e1a22b6cbf60607b9a81dae34482ae55f7c47) ) // SCR Y
	ROM_LOAD( "vt14.8a",  0x0c000, 0x4000, CRC(2b2dee36) SHA1(8792278464fa3da47176582025f6673a15a581e2) ) // SCR Y
	ROM_LOAD( "vt15.9a",  0x10000, 0x4000, CRC(de70babf) SHA1(6717e23baf55f84d3143fb432140a7c3e102ac26) ) // SCR Z
	ROM_LOAD( "vt16.10a", 0x14000, 0x4000, CRC(14178237) SHA1(f896e71c7004349c9a46155edfd9f0aaa186065d) ) // SCR Z

	ROM_REGION( 0x18000, "sprites", 0 )
	ROM_LOAD( "vt05.7e",  0x00000, 0x4000, CRC(79f16e3d) SHA1(04e1f03a4d6b4cc2b81bce3a290bbb95de900d35) )
	ROM_LOAD( "vt06.8e",  0x04000, 0x4000, CRC(26fee521) SHA1(2fbfc73ee860f72a20229a01d4da9f5cc2e858d3) )
	ROM_LOAD( "vt07.9e",  0x08000, 0x4000, CRC(ca88bdfd) SHA1(548b05460bc7983cc81f15c70e87f47d10db2812) )
	ROM_LOAD( "vt08.7h",  0x0c000, 0x4000, CRC(2019c883) SHA1(883c0156ceab99f4849fe36972c4162b4ac8c216) )
	ROM_LOAD( "vt09.8h",  0x10000, 0x4000, CRC(98703982) SHA1(ba9a9b0dcadd4f52502828408c4a19b0bd518351) )
	ROM_LOAD( "vt10.9h",  0x14000, 0x4000, CRC(f069d2f8) SHA1(2c92300a9407470b34965021de882f1f7a84730c) )

	ROM_REGION( 0x0100, "irqprom", 0 )
	ROM_LOAD( "vtb5.6l",  0x0000, 0x0100, CRC(712ac508) SHA1(5349d722ab6733afdda65f6e0a98322f0d515e86) ) // interrupt timing

	ROM_REGION( 0x500, "proms", 0 )
	ROM_LOAD( "vtb1.1d",  0x0000, 0x0100, CRC(3aba15a1) SHA1(8b057f6e26155dd9e48bde182e680fce4519f600) ) // red
	ROM_LOAD( "vtb2.2d",  0x0100, 0x0100, CRC(88865754) SHA1(ca6dddca98baf00a65b2fb70b69cf4704ef8c831) ) // green
	ROM_LOAD( "vtb3.3d",  0x0200, 0x0100, CRC(4c14c3f6) SHA1(644ac17c7413f094ec9a15cba87bbd421b26321f) ) // blue
	ROM_LOAD( "vtb4.1h",  0x0300, 0x0100, CRC(b388c246) SHA1(038f9851699331ad887b6281a9df053dca3db8fd) ) // palette selector (not used)
	ROM_LOAD( "vtb6.6e",  0x0400, 0x0100, CRC(0eaf5158) SHA1(bafd4108708f66cd7b280e47152b108f3e254fc9) ) // video timing (not used)
ROM_END

ROM_START( commandob )
	ROM_REGION( 0xc000, "maincpu", 0 )
	ROM_LOAD( "commandob_04_9m_27256.bin",  0x0000, 0x8000, CRC(348a7654) SHA1(f3668c47c154a9c7d7afeabb0259c9bc56e847ac) )
	ROM_LOAD( "cm03.8m",  0x8000, 0x4000, CRC(35486542) SHA1(531a85c9e03970ce037be84f2240c2df6f6e3ec1) )

	ROM_REGION( 0x10000, "audiocpu", 0 )
	ROM_LOAD( "cm02.9f",  0x0000, 0x4000, CRC(f9cc4a74) SHA1(ee8dd73919c6f47f62cc6d999de9510db9f79b8f) )

	ROM_REGION( 0x4000, "chars", 0 )
	ROM_LOAD( "vt01.5d",  0x0000, 0x4000, CRC(505726e0) SHA1(2435c87c9c9d78a6e703cf0e1f6a0288207fcd4c) )

	ROM_REGION( 0x18000, "tiles", 0 )
	ROM_LOAD( "vt11.5a",  0x00000, 0x4000, CRC(7b2e1b48) SHA1(5d49e1d8146e4ef744445b68f35677302e875a85) ) // SCR X
	ROM_LOAD( "vt12.6a",  0x04000, 0x4000, CRC(81b417d3) SHA1(5ec7e3f0c8069384a5f6eb39232c228b9d7b8c0c) ) // SCR X
	ROM_LOAD( "vt13.7a",  0x08000, 0x4000, CRC(5612dbd2) SHA1(9e4e1a22b6cbf60607b9a81dae34482ae55f7c47) ) // SCR Y
	ROM_LOAD( "vt14.8a",  0x0c000, 0x4000, CRC(2b2dee36) SHA1(8792278464fa3da47176582025f6673a15a581e2) ) // SCR Y
	ROM_LOAD( "vt15.9a",  0x10000, 0x4000, CRC(de70babf) SHA1(6717e23baf55f84d3143fb432140a7c3e102ac26) ) // SCR Z
	ROM_LOAD( "vt16.10a", 0x14000, 0x4000, CRC(14178237) SHA1(f896e71c7004349c9a46155edfd9f0aaa186065d) ) // SCR Z

	ROM_REGION( 0x18000, "sprites", 0 )
	ROM_LOAD( "vt05.7e",  0x00000, 0x4000, CRC(79f16e3d) SHA1(04e1f03a4d6b4cc2b81bce3a290bbb95de900d35) )
	ROM_LOAD( "vt06.8e",  0x04000, 0x4000, CRC(26fee521) SHA1(2fbfc73ee860f72a20229a01d4da9f5cc2e858d3) )
	ROM_LOAD( "vt07.9e",  0x08000, 0x4000, CRC(ca88bdfd) SHA1(548b05460bc7983cc81f15c70e87f47d10db2812) )
	ROM_LOAD( "vt08.7h",  0x0c000, 0x4000, CRC(2019c883) SHA1(883c0156ceab99f4849fe36972c4162b4ac8c216) )
	ROM_LOAD( "vt09.8h",  0x10000, 0x4000, CRC(98703982) SHA1(ba9a9b0dcadd4f52502828408c4a19b0bd518351) )
	ROM_LOAD( "vt10.9h",  0x14000, 0x4000, CRC(f069d2f8) SHA1(2c92300a9407470b34965021de882f1f7a84730c) )

	/* I did not dump the PROMs of the bootleg board, I'm just adding the parent ones, it has the same
	   number of PROMs on the same board locations as the original board. */
	ROM_REGION( 0x0100, "irqprom", 0 )
	ROM_LOAD( "vtb5.6l",  0x0000, 0x0100, CRC(712ac508) SHA1(5349d722ab6733afdda65f6e0a98322f0d515e86) ) // interrupt timing

	ROM_REGION( 0x500, "proms", 0 )
	ROM_LOAD( "vtb1.1d",  0x0000, 0x0100, CRC(3aba15a1) SHA1(8b057f6e26155dd9e48bde182e680fce4519f600) ) // red
	ROM_LOAD( "vtb2.2d",  0x0100, 0x0100, CRC(88865754) SHA1(ca6dddca98baf00a65b2fb70b69cf4704ef8c831) ) // green
	ROM_LOAD( "vtb3.3d",  0x0200, 0x0100, CRC(4c14c3f6) SHA1(644ac17c7413f094ec9a15cba87bbd421b26321f) ) // blue
	ROM_LOAD( "vtb4.1h",  0x0300, 0x0100, CRC(b388c246) SHA1(038f9851699331ad887b6281a9df053dca3db8fd) ) // palette selector (not used)
	ROM_LOAD( "vtb6.6e",  0x0400, 0x0100, CRC(0eaf5158) SHA1(bafd4108708f66cd7b280e47152b108f3e254fc9) ) // video timing (not used)

	/* There's a 16L8A PAL (with a 74LS244P and a 74LS367AP) on a tiny sub-board between the CPU1 ROMs
	   and the CPU1 (a Z80 compatible NEC D780C-1). This sub-board is plugged on what seems to be
	   a ROM socket. */
	ROM_REGION( 0x0200, "plds", 0 )
	ROM_LOAD( "commandob_pal16l8a.bin", 0x0000, 0x0104, NO_DUMP ) // I Didn't try to dump it...
ROM_END

ROM_START( commandob2 )
	ROM_REGION( 0xc000, "maincpu", 0 )
	ROM_LOAD( "10",  0x0000, 0x8000, CRC(ab5d1469) SHA1(05935155365bef3c40823101303a3857af1c71e6) )
	ROM_LOAD( "11",  0x8000, 0x4000, CRC(d1a43ba1) SHA1(dbaedcd3a1b489a01b7f783fda6fcad203758717) )

	ROM_REGION( 0x10000, "audiocpu", 0 )
	ROM_LOAD( "8,so02.9f",  0x0000, 0x4000, CRC(ca20aca5) SHA1(206a8fd4a8985e7ceed7de8349ba02627e881503) )

	ROM_REGION( 0x4000, "chars", 0 )
	ROM_LOAD( "7,vt01.5d",  0x0000, 0x4000, CRC(505726e0) SHA1(2435c87c9c9d78a6e703cf0e1f6a0288207fcd4c) )

	ROM_REGION( 0x18000, "tiles", 0 )
	ROM_LOAD( "17,vt11.5a",  0x00000, 0x4000, CRC(7b2e1b48) SHA1(5d49e1d8146e4ef744445b68f35677302e875a85) ) // SCR X
	ROM_LOAD( "16,vt12.6a",  0x04000, 0x4000, CRC(81b417d3) SHA1(5ec7e3f0c8069384a5f6eb39232c228b9d7b8c0c) ) // SCR X
	ROM_LOAD( "15,vt13.7a",  0x08000, 0x4000, CRC(5612dbd2) SHA1(9e4e1a22b6cbf60607b9a81dae34482ae55f7c47) ) // SCR Y
	ROM_LOAD( "14,vt14.8a",  0x0c000, 0x4000, CRC(2b2dee36) SHA1(8792278464fa3da47176582025f6673a15a581e2) ) // SCR Y
	ROM_LOAD( "13,vt15.9a",  0x10000, 0x4000, CRC(de70babf) SHA1(6717e23baf55f84d3143fb432140a7c3e102ac26) ) // SCR Z
	ROM_LOAD( "12,vt16.10a", 0x14000, 0x4000, CRC(14178237) SHA1(f896e71c7004349c9a46155edfd9f0aaa186065d) ) // SCR Z

	ROM_REGION( 0x18000, "sprites", 0 )
	ROM_LOAD( "3,vt05.7e",  0x00000, 0x4000, CRC(79f16e3d) SHA1(04e1f03a4d6b4cc2b81bce3a290bbb95de900d35) )
	ROM_LOAD( "2,vt06.8e",  0x04000, 0x4000, CRC(26fee521) SHA1(2fbfc73ee860f72a20229a01d4da9f5cc2e858d3) )
	ROM_LOAD( "1,vt07.9e",  0x08000, 0x4000, CRC(ca88bdfd) SHA1(548b05460bc7983cc81f15c70e87f47d10db2812) )
	ROM_LOAD( "6,vt08.7h",  0x0c000, 0x4000, CRC(2019c883) SHA1(883c0156ceab99f4849fe36972c4162b4ac8c216) )
	ROM_LOAD( "5,vt09.8h",  0x10000, 0x4000, CRC(98703982) SHA1(ba9a9b0dcadd4f52502828408c4a19b0bd518351) )
	ROM_LOAD( "4,vt10.9h",  0x14000, 0x4000, CRC(f069d2f8) SHA1(2c92300a9407470b34965021de882f1f7a84730c) )

	/* I did not dump the PROMs of the bootleg board, I'm just adding the parent ones, it has the same
	   number of PROMs on the same board locations as the original board. */
	ROM_REGION( 0x0100, "irqprom", 0 )
	ROM_LOAD( "vtb5.6l",  0x0000, 0x0100, CRC(712ac508) SHA1(5349d722ab6733afdda65f6e0a98322f0d515e86) ) // interrupt timing

	ROM_REGION( 0x500, "proms", 0 )
	ROM_LOAD( "vtb1.1d",  0x0000, 0x0100, CRC(3aba15a1) SHA1(8b057f6e26155dd9e48bde182e680fce4519f600) ) // red
	ROM_LOAD( "vtb2.2d",  0x0100, 0x0100, CRC(88865754) SHA1(ca6dddca98baf00a65b2fb70b69cf4704ef8c831) ) // green
	ROM_LOAD( "vtb3.3d",  0x0200, 0x0100, CRC(4c14c3f6) SHA1(644ac17c7413f094ec9a15cba87bbd421b26321f) ) // blue
	ROM_LOAD( "vtb4.1h",  0x0300, 0x0100, CRC(b388c246) SHA1(038f9851699331ad887b6281a9df053dca3db8fd) ) // palette selector (not used)
	ROM_LOAD( "vtb6.6e",  0x0400, 0x0100, CRC(0eaf5158) SHA1(bafd4108708f66cd7b280e47152b108f3e254fc9) ) // video timing (not used)

	/* There's a 16L8 PAL (with a 74LS245 and a 74LS08) on a tiny sub-board between the CPU1 ROMs
	   and the CPU1 (a Z80 compatible NEC D780C-1). This sub-board is plugged on what seems to be
	   a ROM socket.

	PAL16L8 (SWELT-019A)

	Pin 1  - Pin 12 of 27256 (D1) and Pin 3 of 74LS245 (A2) (Input)
	Pin 2  - Pin 13 of 27256 (D2) and Pin 4 of 74LS245 (A3) (Input)
	Pin 3  - Pin 15 of 27256 (D3) and Pin 5 of 74LS245 (A4) (Input)
	Pin 4  - Pin 8 of 74LS08 (Input)
	Pin 5  - Pin 17 of 27256 (D5) and Pin 7 of 74LS245 (A6) (Input)
	Pin 6  - Pin 18 of 27256 (D6) and Pin 8 of 74LS245 (A7) (Input)
	Pin 7  - Pin 19 of 27256 (D7) and Pin 9 of 74LS245 (A8) (Input)
	Pin 8  - Pin 6 of 74LS14 (Input)
	Pin 9  - Pin 11 of 74LS08 (Input)
	Pin 10 - Ground
	Pin 11 - Pin 22 of Z80 (~WD) and Pin 1 of 74LS245 (DIR) (Input)
	Pin 12 - Pin 19 of 74LS245 (~OE) (Output)
	Pin 13 - Pin 13 of Z80 (D7) (Input?, Output)
	Pin 14 - Pin 10 of Z80 (D6) (Input?, Output)
	Pin 15 - Pin 9 of Z80 (D5) (Input?, Output)
	Pin 16 - Not Used (Input?, Output)
	Pin 17 - Pin 8 of Z80 (D3) (Input?, Output)
	Pin 18 - Pin 12 of Z80 (D2) (Input?, Output)
	Pin 19 - Pin 15 of Z80 (D1) (Output)
	Pin 20 - VCC

	------------------------------------------------------------------------------

	Pin 14 of Z80 (D0) to Pin 11 of 27256 (D0)
	Pin 7 of Z80 (D4) to Pin 16 of 27256 (D4)
	*/

	ROM_REGION( 0x0200, "plds", 0 )
	ROM_LOAD( "commandob2_pal16l8.bin", 0x000000, 0x000104, CRC(bdbcaf02) SHA1(148591f95a343c8ffa2eaa02764c91557aa523d3) )
ROM_END

// mix of ROMs from Mercenario and other commando bootlegs, only the first maincpu ROM is unique
ROM_START( commandob3 )
	ROM_REGION( 0xc000, "maincpu", 0 )
	ROM_LOAD( "b5.10n",  0x0000, 0x4000, CRC(df8f4e9a) SHA1(72f08dc70a72c183c3f071ed47b1d060516e545a) ) // like mercenario but for byte 0x00 changed to the encrypted one
	ROM_LOAD( "b4.9n",   0x4000, 0x4000, CRC(aca99905) SHA1(609cf3d180ceb0c67e2deff9db16fa56c8948a97) ) // like mercenario
	ROM_LOAD( "b3.8n",   0x8000, 0x4000, CRC(35486542) SHA1(531a85c9e03970ce037be84f2240c2df6f6e3ec1) ) // like commandob

	ROM_REGION( 0x10000, "audiocpu", 0 )
	ROM_LOAD( "b2.9f",   0x0000, 0x4000, CRC(f9cc4a74) SHA1(ee8dd73919c6f47f62cc6d999de9510db9f79b8f) ) // 2c.9f

	ROM_REGION( 0x4000, "chars", 0 )
	ROM_LOAD( "b1.5d",   0x0000, 0x4000, CRC(505726e0) SHA1(2435c87c9c9d78a6e703cf0e1f6a0288207fcd4c) )

	ROM_REGION( 0x18000, "tiles", 0 )
	ROM_LOAD( "b12.5a",  0x00000, 0x4000, CRC(7b2e1b48) SHA1(5d49e1d8146e4ef744445b68f35677302e875a85) ) // 11c.5a
	ROM_LOAD( "b13.6a",  0x04000, 0x4000, CRC(81b417d3) SHA1(5ec7e3f0c8069384a5f6eb39232c228b9d7b8c0c) ) // 12c.6a
	ROM_LOAD( "b14.7a",  0x08000, 0x4000, CRC(5612dbd2) SHA1(9e4e1a22b6cbf60607b9a81dae34482ae55f7c47) ) // 13c.7a
	ROM_LOAD( "b15.8a",  0x0c000, 0x4000, CRC(2b2dee36) SHA1(8792278464fa3da47176582025f6673a15a581e2) ) // 14c.8a
	ROM_LOAD( "b16.9a",  0x10000, 0x4000, CRC(de70babf) SHA1(6717e23baf55f84d3143fb432140a7c3e102ac26) ) // 15c.9a
	ROM_LOAD( "b17.10a", 0x14000, 0x4000, CRC(14178237) SHA1(f896e71c7004349c9a46155edfd9f0aaa186065d) ) // 16c.10a

	ROM_REGION( 0x18000, "sprites", 0 )
	ROM_LOAD( "b6.7e",   0x00000, 0x4000, CRC(79f16e3d) SHA1(04e1f03a4d6b4cc2b81bce3a290bbb95de900d35) ) // 5c.7e
	ROM_LOAD( "b7.8e",   0x04000, 0x4000, CRC(26fee521) SHA1(2fbfc73ee860f72a20229a01d4da9f5cc2e858d3) ) // 6c.8e
	ROM_LOAD( "b8.9e",   0x08000, 0x4000, CRC(ca88bdfd) SHA1(548b05460bc7983cc81f15c70e87f47d10db2812) ) // 7c.9e
	ROM_LOAD( "b9.7h",   0x0c000, 0x4000, CRC(2019c883) SHA1(883c0156ceab99f4849fe36972c4162b4ac8c216) ) // 8c.7h
	ROM_LOAD( "b10.8h",  0x10000, 0x4000, CRC(98703982) SHA1(ba9a9b0dcadd4f52502828408c4a19b0bd518351) ) // 9c.8h
	ROM_LOAD( "b11.9h",  0x14000, 0x4000, CRC(f069d2f8) SHA1(2c92300a9407470b34965021de882f1f7a84730c) ) // 10c.9h

	ROM_REGION( 0x0100, "irqprom", 0 )
	ROM_LOAD( "vtb5.6l", 0x0000, 0x0100, CRC(712ac508) SHA1(5349d722ab6733afdda65f6e0a98322f0d515e86) ) // interrupt timing

	ROM_REGION( 0x500, "proms", 0 )
	ROM_LOAD( "vtb1.1d", 0x0000, 0x0100, CRC(3aba15a1) SHA1(8b057f6e26155dd9e48bde182e680fce4519f600) ) // red
	ROM_LOAD( "vtb2.2d", 0x0100, 0x0100, CRC(88865754) SHA1(ca6dddca98baf00a65b2fb70b69cf4704ef8c831) ) // green
	ROM_LOAD( "vtb3.3d", 0x0200, 0x0100, CRC(4c14c3f6) SHA1(644ac17c7413f094ec9a15cba87bbd421b26321f) ) // blue
	ROM_LOAD( "vtb4.1h", 0x0300, 0x0100, CRC(b388c246) SHA1(038f9851699331ad887b6281a9df053dca3db8fd) ) // palette selector (not used)
	ROM_LOAD( "vtb6.6e", 0x0400, 0x0100, CRC(0eaf5158) SHA1(bafd4108708f66cd7b280e47152b108f3e254fc9) ) // video timing (not used)
ROM_END

ROM_START( commandou2 )
	ROM_REGION( 0xc000, "maincpu", 0 )
	ROM_LOAD( "uc4.9m",   0x0000, 0x8000, CRC(89ee8e17) SHA1(68db271af8b0f400ca95df5672983bfb87f3f84a) )
	ROM_LOAD( "uc3.8m",   0x8000, 0x4000, CRC(72a1a529) SHA1(fe7797206e38bd78e817b6c351d5cb943720fe6c) )

	ROM_REGION( 0x10000, "audiocpu", 0 )
	ROM_LOAD( "cd02.9f",  0x0000, 0x4000, CRC(f9cc4a74) SHA1(ee8dd73919c6f47f62cc6d999de9510db9f79b8f) )

	ROM_REGION( 0x4000, "chars", 0 )
	ROM_LOAD( "vt01.5d",  0x0000, 0x4000, CRC(505726e0) SHA1(2435c87c9c9d78a6e703cf0e1f6a0288207fcd4c) )

	ROM_REGION( 0x18000, "tiles", 0 )
	ROM_LOAD( "vt11.5a",  0x00000, 0x4000, CRC(7b2e1b48) SHA1(5d49e1d8146e4ef744445b68f35677302e875a85) ) // SCR X
	ROM_LOAD( "vt12.6a",  0x04000, 0x4000, CRC(81b417d3) SHA1(5ec7e3f0c8069384a5f6eb39232c228b9d7b8c0c) ) // SCR X
	ROM_LOAD( "vt13.7a",  0x08000, 0x4000, CRC(5612dbd2) SHA1(9e4e1a22b6cbf60607b9a81dae34482ae55f7c47) ) // SCR Y
	ROM_LOAD( "vt14.8a",  0x0c000, 0x4000, CRC(2b2dee36) SHA1(8792278464fa3da47176582025f6673a15a581e2) ) // SCR Y
	ROM_LOAD( "vt15.9a",  0x10000, 0x4000, CRC(de70babf) SHA1(6717e23baf55f84d3143fb432140a7c3e102ac26) ) // SCR Z
	ROM_LOAD( "vt16.10a", 0x14000, 0x4000, CRC(14178237) SHA1(f896e71c7004349c9a46155edfd9f0aaa186065d) ) // SCR Z

	ROM_REGION( 0x18000, "sprites", 0 )
	ROM_LOAD( "vt05.7e",  0x00000, 0x4000, CRC(79f16e3d) SHA1(04e1f03a4d6b4cc2b81bce3a290bbb95de900d35) )
	ROM_LOAD( "vt06.8e",  0x04000, 0x4000, CRC(26fee521) SHA1(2fbfc73ee860f72a20229a01d4da9f5cc2e858d3) )
	ROM_LOAD( "vt07.9e",  0x08000, 0x4000, CRC(ca88bdfd) SHA1(548b05460bc7983cc81f15c70e87f47d10db2812) )
	ROM_LOAD( "vt08.7h",  0x0c000, 0x4000, CRC(2019c883) SHA1(883c0156ceab99f4849fe36972c4162b4ac8c216) )
	ROM_LOAD( "vt09.8h",  0x10000, 0x4000, CRC(98703982) SHA1(ba9a9b0dcadd4f52502828408c4a19b0bd518351) )
	ROM_LOAD( "vt10.9h",  0x14000, 0x4000, CRC(f069d2f8) SHA1(2c92300a9407470b34965021de882f1f7a84730c) )

	ROM_REGION( 0x0100, "irqprom", 0 )
	ROM_LOAD( "vtb-5.6l",  0x0000, 0x0100, CRC(712ac508) SHA1(5349d722ab6733afdda65f6e0a98322f0d515e86) ) // interrupt timing

	ROM_REGION( 0x500, "proms", 0 )
	ROM_LOAD( "vtb-1.1d",  0x0000, 0x0100, CRC(3aba15a1) SHA1(8b057f6e26155dd9e48bde182e680fce4519f600) ) // red
	ROM_LOAD( "vtb-2.2d",  0x0100, 0x0100, CRC(88865754) SHA1(ca6dddca98baf00a65b2fb70b69cf4704ef8c831) ) // green
	ROM_LOAD( "vtb-3.3d",  0x0200, 0x0100, CRC(4c14c3f6) SHA1(644ac17c7413f094ec9a15cba87bbd421b26321f) ) // blue
	ROM_LOAD( "vtb-4.1h",  0x0300, 0x0100, CRC(b388c246) SHA1(038f9851699331ad887b6281a9df053dca3db8fd) ) // palette selector (not used)
	ROM_LOAD( "vtb-6.6e",  0x0400, 0x0100, CRC(0eaf5158) SHA1(bafd4108708f66cd7b280e47152b108f3e254fc9) ) // video timing (not used)
ROM_END

ROM_START( sinvasn )
	ROM_REGION( 0xc000, "maincpu", 0 )
	ROM_LOAD( "sp04.9m",  0x0000, 0x8000, CRC(33f9601e) SHA1(71182227b77fccbbc1d89b5828aa86dcc64ca05e) )
	ROM_LOAD( "sp03.8m",  0x8000, 0x4000, CRC(c7fb43b3) SHA1(36d0dffdacc36a6b6a77101d942c0821846f3275) )

	ROM_REGION( 0x10000, "audiocpu", 0 )
	ROM_LOAD( "u2.9f",    0x0000, 0x4000, CRC(cbf8c40e) SHA1(0c8dce034d96d075e012cbb8f68c2817b860d969) )

	ROM_REGION( 0x04000, "chars", 0 )
	ROM_LOAD( "u1.5d",    0x0000, 0x4000, CRC(f477e13a) SHA1(ec5b80f5d508501e72cba028dc45b2c307ac452b) )

	ROM_REGION( 0x18000, "tiles", 0 )
	ROM_LOAD( "vt11.5a",  0x00000, 0x4000, CRC(7b2e1b48) SHA1(5d49e1d8146e4ef744445b68f35677302e875a85) ) // SCR X
	ROM_LOAD( "vt12.6a",  0x04000, 0x4000, CRC(81b417d3) SHA1(5ec7e3f0c8069384a5f6eb39232c228b9d7b8c0c) ) // SCR X
	ROM_LOAD( "vt13.7a",  0x08000, 0x4000, CRC(5612dbd2) SHA1(9e4e1a22b6cbf60607b9a81dae34482ae55f7c47) ) // SCR Y
	ROM_LOAD( "vt14.8a",  0x0c000, 0x4000, CRC(2b2dee36) SHA1(8792278464fa3da47176582025f6673a15a581e2) ) // SCR Y
	ROM_LOAD( "vt15.9a",  0x10000, 0x4000, CRC(de70babf) SHA1(6717e23baf55f84d3143fb432140a7c3e102ac26) ) // SCR Z
	ROM_LOAD( "vt16.10a", 0x14000, 0x4000, CRC(14178237) SHA1(f896e71c7004349c9a46155edfd9f0aaa186065d) ) // SCR Z

	ROM_REGION( 0x18000, "sprites", 0 )
	ROM_LOAD( "u5.e7",    0x00000, 0x4000, CRC(2a97c933) SHA1(bfddb0c0f930a7caffad7e52d394d72c09ffb45f) )
	ROM_LOAD( "sp06.e8",  0x04000, 0x4000, CRC(d7887212) SHA1(43ad98263d6314d40abf33087127c23a3ad72335) )
	ROM_LOAD( "sp07.e9",  0x08000, 0x4000, CRC(9abe7a20) SHA1(5f1b851bd66a3ab818b893286d3ebf2194f425c4) )
	ROM_LOAD( "u8.h7",    0x0c000, 0x4000, CRC(d6b4aa2e) SHA1(5bbf536f73010182b9150dd4fb1e2a42b5b380b0) )
	ROM_LOAD( "sp09.h8",  0x10000, 0x4000, CRC(3985b318) SHA1(ac4c67c3af42121869c1b9470377404bc88793c2) )
	ROM_LOAD( "sp10.h9",  0x14000, 0x4000, CRC(3c131b0f) SHA1(dd3e63199120502c03eedd024a2eed3b5d3e2a1c) )

	ROM_REGION( 0x0100, "irqprom", 0 )
	ROM_LOAD( "vtb5.6l",  0x0000, 0x0100, CRC(712ac508) SHA1(5349d722ab6733afdda65f6e0a98322f0d515e86) ) // interrupt timing

	ROM_REGION( 0x0500, "proms", 0 )
	ROM_LOAD( "vtb1.1d",  0x0000, 0x0100, CRC(3aba15a1) SHA1(8b057f6e26155dd9e48bde182e680fce4519f600) ) // red
	ROM_LOAD( "vtb2.2d",  0x0100, 0x0100, CRC(88865754) SHA1(ca6dddca98baf00a65b2fb70b69cf4704ef8c831) ) // green
	ROM_LOAD( "vtb3.3d",  0x0200, 0x0100, CRC(4c14c3f6) SHA1(644ac17c7413f094ec9a15cba87bbd421b26321f) ) // blue
	ROM_LOAD( "vtb4.1h",  0x0300, 0x0100, CRC(b388c246) SHA1(038f9851699331ad887b6281a9df053dca3db8fd) ) // palette selector (not used)
	ROM_LOAD( "vtb6.6e",  0x0400, 0x0100, CRC(0eaf5158) SHA1(bafd4108708f66cd7b280e47152b108f3e254fc9) ) // video timing (not used)
ROM_END

ROM_START( sinvasnb )
	ROM_REGION( 0xc000, "maincpu", 0 )
	ROM_LOAD( "u4",       0x0000, 0x8000, CRC(834ba0de) SHA1(85f40559e6a436f3f752b6e862a419a5b9481fa8) )
	ROM_LOAD( "u3",       0x8000, 0x4000, CRC(07e4ee3a) SHA1(6d7665b3072f075893ef37e55147b10271d069ef) )

	ROM_REGION( 0x10000, "audiocpu", 0 )
	ROM_LOAD( "u2",       0x0000, 0x4000, CRC(cbf8c40e) SHA1(0c8dce034d96d075e012cbb8f68c2817b860d969) )

	ROM_REGION( 0x04000, "chars", 0 )
	ROM_LOAD( "u1",       0x0000, 0x4000, CRC(f477e13a) SHA1(ec5b80f5d508501e72cba028dc45b2c307ac452b) )

	ROM_REGION( 0x18000, "tiles", 0 )
	ROM_LOAD( "vt11.5a",  0x00000, 0x4000, CRC(7b2e1b48) SHA1(5d49e1d8146e4ef744445b68f35677302e875a85) ) // SCR X
	ROM_LOAD( "vt12.6a",  0x04000, 0x4000, CRC(81b417d3) SHA1(5ec7e3f0c8069384a5f6eb39232c228b9d7b8c0c) ) // SCR X
	ROM_LOAD( "vt13.7a",  0x08000, 0x4000, CRC(5612dbd2) SHA1(9e4e1a22b6cbf60607b9a81dae34482ae55f7c47) ) // SCR Y
	ROM_LOAD( "vt14.8a",  0x0c000, 0x4000, CRC(2b2dee36) SHA1(8792278464fa3da47176582025f6673a15a581e2) ) // SCR Y
	ROM_LOAD( "vt15.9a",  0x10000, 0x4000, CRC(de70babf) SHA1(6717e23baf55f84d3143fb432140a7c3e102ac26) ) // SCR Z
	ROM_LOAD( "vt16.10a", 0x14000, 0x4000, CRC(14178237) SHA1(f896e71c7004349c9a46155edfd9f0aaa186065d) ) // SCR Z

	ROM_REGION( 0x18000, "sprites", 0 )
	ROM_LOAD( "u5",       0x00000, 0x4000, CRC(2a97c933) SHA1(bfddb0c0f930a7caffad7e52d394d72c09ffb45f) )
	ROM_LOAD( "vt06.e8",  0x04000, 0x4000, CRC(26fee521) SHA1(2fbfc73ee860f72a20229a01d4da9f5cc2e858d3) )
	ROM_LOAD( "vt07.e9",  0x08000, 0x4000, CRC(ca88bdfd) SHA1(548b05460bc7983cc81f15c70e87f47d10db2812) )
	ROM_LOAD( "u8",       0x0c000, 0x4000, CRC(d6b4aa2e) SHA1(5bbf536f73010182b9150dd4fb1e2a42b5b380b0) )
	ROM_LOAD( "vt09.h8",  0x10000, 0x4000, CRC(98703982) SHA1(ba9a9b0dcadd4f52502828408c4a19b0bd518351) )
	ROM_LOAD( "vt10.h9",  0x14000, 0x4000, CRC(f069d2f8) SHA1(2c92300a9407470b34965021de882f1f7a84730c) )

	ROM_REGION( 0x0100, "irqprom", 0 )
	ROM_LOAD( "vtb5.6l",  0x0000, 0x0100, CRC(712ac508) SHA1(5349d722ab6733afdda65f6e0a98322f0d515e86) ) // interrupt timing

	ROM_REGION( 0x0500, "proms", 0 )
	ROM_LOAD( "vtb1.1d",  0x0000, 0x0100, CRC(3aba15a1) SHA1(8b057f6e26155dd9e48bde182e680fce4519f600) ) // red
	ROM_LOAD( "vtb2.2d",  0x0100, 0x0100, CRC(88865754) SHA1(ca6dddca98baf00a65b2fb70b69cf4704ef8c831) ) // green
	ROM_LOAD( "vtb3.3d",  0x0200, 0x0100, CRC(4c14c3f6) SHA1(644ac17c7413f094ec9a15cba87bbd421b26321f) ) // blue
	ROM_LOAD( "vtb4.1h",  0x0300, 0x0100, CRC(b388c246) SHA1(038f9851699331ad887b6281a9df053dca3db8fd) ) // palette selector (not used)
	ROM_LOAD( "vtb6.6e",  0x0400, 0x0100, CRC(0eaf5158) SHA1(bafd4108708f66cd7b280e47152b108f3e254fc9) ) // video timing (not used)
ROM_END

ROM_START( mercenario )
	ROM_REGION( 0xc000, "maincpu", 0 )
	ROM_LOAD( "4ac.bin",  0x0000, 0x4000, CRC(59ebf408) SHA1(ce2c06580a9fc902b1f6409249f25eba8216af8a) )
	ROM_LOAD( "4bc.bin",  0x4000, 0x4000, CRC(aca99905) SHA1(609cf3d180ceb0c67e2deff9db16fa56c8948a97) )
	ROM_LOAD( "b3.8n",    0x8000, 0x4000, CRC(f998d08a) SHA1(05d86daeaaffbf5f67c77b630b91064c9ae7b6d4) )

	ROM_REGION( 0x10000, "audiocpu", 0 )
	ROM_LOAD( "cm02.9f",  0x0000, 0x4000, CRC(f9cc4a74) SHA1(ee8dd73919c6f47f62cc6d999de9510db9f79b8f) ) // 2c.9f

	ROM_REGION( 0x4000, "chars", 0 )
	ROM_LOAD( "1c.5d",    0x0000, 0x4000, CRC(fe3ebe35) SHA1(298f1620e83929af01bc9c999262c022e9421c41) )

	ROM_REGION( 0x18000, "tiles", 0 )
	ROM_LOAD( "vt11.5a",  0x00000, 0x4000, CRC(7b2e1b48) SHA1(5d49e1d8146e4ef744445b68f35677302e875a85) ) // 11c.5a
	ROM_LOAD( "vt12.6a",  0x04000, 0x4000, CRC(81b417d3) SHA1(5ec7e3f0c8069384a5f6eb39232c228b9d7b8c0c) ) // 12c.6a
	ROM_LOAD( "vt13.7a",  0x08000, 0x4000, CRC(5612dbd2) SHA1(9e4e1a22b6cbf60607b9a81dae34482ae55f7c47) ) // 13c.7a
	ROM_LOAD( "vt14.8a",  0x0c000, 0x4000, CRC(2b2dee36) SHA1(8792278464fa3da47176582025f6673a15a581e2) ) // 14c.8a
	ROM_LOAD( "vt15.9a",  0x10000, 0x4000, CRC(de70babf) SHA1(6717e23baf55f84d3143fb432140a7c3e102ac26) ) // 15c.9a
	ROM_LOAD( "vt16.10a", 0x14000, 0x4000, CRC(14178237) SHA1(f896e71c7004349c9a46155edfd9f0aaa186065d) ) // 16c.10a

	ROM_REGION( 0x18000, "sprites", 0 )
	ROM_LOAD( "vt05.7e",  0x00000, 0x4000, CRC(79f16e3d) SHA1(04e1f03a4d6b4cc2b81bce3a290bbb95de900d35) ) // 5c.7e
	ROM_LOAD( "vt06.8e",  0x04000, 0x4000, CRC(26fee521) SHA1(2fbfc73ee860f72a20229a01d4da9f5cc2e858d3) ) // 6c.8e
	ROM_LOAD( "vt07.9e",  0x08000, 0x4000, CRC(ca88bdfd) SHA1(548b05460bc7983cc81f15c70e87f47d10db2812) ) // 7c.9e
	ROM_LOAD( "vt08.7h",  0x0c000, 0x4000, CRC(2019c883) SHA1(883c0156ceab99f4849fe36972c4162b4ac8c216) ) // 8c.7h
	ROM_LOAD( "vt09.8h",  0x10000, 0x4000, CRC(98703982) SHA1(ba9a9b0dcadd4f52502828408c4a19b0bd518351) ) // 9c.8h
	ROM_LOAD( "vt10.9h",  0x14000, 0x4000, CRC(f069d2f8) SHA1(2c92300a9407470b34965021de882f1f7a84730c) ) // 10c.9h

	ROM_REGION( 0x0100, "irqprom", 0 )
	ROM_LOAD( "vtb5.6l",  0x0000, 0x0100, CRC(712ac508) SHA1(5349d722ab6733afdda65f6e0a98322f0d515e86) ) // interrupt timing

	ROM_REGION( 0x500, "proms", 0 )
	ROM_LOAD( "vtb1.1d",  0x0000, 0x0100, CRC(3aba15a1) SHA1(8b057f6e26155dd9e48bde182e680fce4519f600) ) // red
	ROM_LOAD( "vtb2.2d",  0x0100, 0x0100, CRC(88865754) SHA1(ca6dddca98baf00a65b2fb70b69cf4704ef8c831) ) // green
	ROM_LOAD( "vtb3.3d",  0x0200, 0x0100, CRC(4c14c3f6) SHA1(644ac17c7413f094ec9a15cba87bbd421b26321f) ) // blue
	ROM_LOAD( "vtb4.1h",  0x0300, 0x0100, CRC(b388c246) SHA1(038f9851699331ad887b6281a9df053dca3db8fd) ) // palette selector (not used)
	ROM_LOAD( "vtb6.6e",  0x0400, 0x0100, CRC(0eaf5158) SHA1(bafd4108708f66cd7b280e47152b108f3e254fc9) ) // video timing (not used)
ROM_END


// Driver Initialization

void commando_state::init_commando()
{
	uint8_t *rom = memregion("maincpu")->base();

	// the first opcode is *not* encrypted
	m_decrypted_opcodes[0] = rom[0];
	for (int A = 1; A < 0xc000; A++)
	{
		uint8_t src = rom[A];
		m_decrypted_opcodes[A] = (src & 0x11) | ((src & 0xe0) >> 4) | ((src & 0x0e) << 4);
	}

	if (m_dual_stick)
	{
		// Redirect fire and bullet angle in the World program.
		// The Z80 reads operands from AS_PROGRAM, not the decrypted opcode map.
		if (m_decrypted_opcodes[0x933a] != 0x3a || rom[0x933b] != 0x0c || rom[0x933c] != 0xe0
			|| m_decrypted_opcodes[0x9391] != 0x3a || rom[0x9392] != 0x02 || rom[0x9393] != 0xe1
			|| rom[0x9351] != 2 || rom[0x936a] != 4 || rom[0x93b8] != 19)
		{
			logerror("Dual Stick requires the original Commando (World) program ROM\n");
			return;
		}

		address_space &program = m_maincpu->space(AS_PROGRAM);
		program.install_read_handler(0xc005, 0xc005, read8smo_delegate(*this, FUNC(commando_state::aim_angle_r)));
		program.install_read_handler(0xc006, 0xc006, read8smo_delegate(*this, FUNC(commando_state::aim_fire_r)));
		program.install_read_tap(0xe00c, 0xe014, "initials_fire",
			[this, &program](offs_t offset, uint8_t &data, uint8_t mem_mask)
			{
				if (offset == 0xe00c || offset == 0xe014)
					initials_fire_r(program, data);
			});
		program.install_read_tap(0x9351, 0x936a, "aim_burst_operands",
			[this, &program](offs_t offset, uint8_t &data, uint8_t mem_mask)
			{
				aim_burst_operand_r(program, offset, data);
			});
		program.install_read_tap(0x93b8, 0x93b8, "extended_shot_lifetime",
			[this, &program](offs_t offset, uint8_t &data, uint8_t mem_mask)
			{
				if (m_maincpu->pcbase() == 0x93b5 && !machine().side_effects_disabled() && expanded_bullets_active(program))
					data = EXTENDED_SHOT_LIFETIME;
			});
		program.install_read_tap(0xe089, 0xe089, "aim_shot_queue",
			[this, &program](offs_t offset, uint8_t &data, uint8_t mem_mask)
			{
				aim_shot_queue_r(program, data);
			});
		program.install_read_tap(0xe102, 0xe113, "player_shot_pose",
			[this, &program](offs_t offset, uint8_t &data, uint8_t mem_mask)
			{
				player_sprite_r(program, offset, data);
			});
		// Update the salvo once per gameplay tick when the native grenade routine
		// loads its sprite pointer, after the enemy movement for that tick.
		program.install_read_tap(0x9109, 0x9109, "air_grenade_update",
			[this, &program](offs_t offset, uint8_t &data, uint8_t mem_mask)
			{
				if (m_maincpu->pcbase() == 0x9107 && !machine().side_effects_disabled())
					update_air_support(program);
			});
		program.install_read_tap(0xe09c, 0xe09e, "air_blast_position",
			[this, &program](offs_t offset, uint8_t &data, uint8_t mem_mask)
			{
				air_blast_position_r(program, offset, data);
			});
		rom[0x933b] = 0x06;
		rom[0x933c] = 0xc0;
		rom[0x9392] = 0x05;
		rom[0x9393] = 0xc0;
		install_expanded_bullets(program);
		install_analog_aim(program);
		install_analog_movement(program);
	}
}

void commando_state::init_spaceinv()
{
	uint8_t *rom = memregion("maincpu")->base();

	// the first opcode *is* encrypted
	for (int A = 0; A < 0xc000; A++)
	{
		uint8_t src = rom[A];
		m_decrypted_opcodes[A] = (src & 0x11) | ((src & 0xe0) >> 4) | ((src & 0x0e) << 4);
	}
}

} // anonymous namespace


// Game Drivers

GAME( 1985, commando,   0,        commando, commando_world, commando_state, init_commando, ROT270, "Capcom",                   "Commando (World)",                 MACHINE_SUPPORTS_SAVE )
GAME( 1985, commandou,  commando, commando, commandou,commando_state, init_commando, ROT270, "Capcom (Data East USA license)", "Commando (US set 1)",              MACHINE_SUPPORTS_SAVE )
GAME( 1985, commandou2, commando, commando, commando, commando_state, init_commando, ROT270, "Capcom (Data East USA license)", "Commando (US set 2)",              MACHINE_SUPPORTS_SAVE )
GAME( 1985, commandoj,  commando, commando, commando, commando_state, init_commando, ROT270, "Capcom",                         "Senjou no Ookami (Japan)",         MACHINE_SUPPORTS_SAVE )
GAME( 1985, commandob,  commando, commando, commando, commando_state, init_spaceinv, ROT270, "bootleg",                        "Commando (bootleg set 1)",         MACHINE_SUPPORTS_SAVE )
GAME( 1985, commandob2, commando, commando, commando, commando_state, init_commando, ROT270, "bootleg",                        "Commando (bootleg set 2)",         MACHINE_SUPPORTS_SAVE )
GAME( 1985, commandob3, commando, commando, commando, commando_state, init_commando, ROT270, "bootleg",                        "Commando (bootleg set 3)",         MACHINE_SUPPORTS_SAVE )
GAME( 1985, sinvasn,    commando, commando, commando, commando_state, init_commando, ROT270, "Capcom",                         "Space Invasion (Europe)",          MACHINE_SUPPORTS_SAVE )
GAME( 1985, sinvasnb,   commando, commando, commando, commando_state, init_spaceinv, ROT270, "bootleg",                        "Space Invasion (bootleg)",         MACHINE_SUPPORTS_SAVE )
GAME( 1985, mercenario, commando, commando, commando, commando_state, init_spaceinv, ROT270, "bootleg",                        "Mercenario (bootleg of Commando)", MACHINE_SUPPORTS_SAVE )
