// license:BSD-3-Clause
// copyright-holders:Jarek Parchanski, Nicola Salmoria, Mirko Buffoni
// Modified by Murilo Saraiva de Queiroz, 2026-12-07. Added Choplifter widescreen scenery, sprites and collision handling.
/*************************************************************************

    System1 / System 2
    original driver by Jarek Parchanski & Mirko Buffoni

    Many thanks to Roberto Ventura, for precious information about
    System 1 hardware.

**************************************************************************

    The System 1/System 2 video hardware is composed of two tilemap
    layers and a sprite layer.

    The tilemap layers are built up out of "pages" of 32x32 tilemaps.
    Each tile is described by two bytes, meaning each page is 2k bytes
    in size. One of the tilemaps is fixed in position, while the other
    has registers for scrolling that vary between board variants.

    The original System 1 hardware simply had two fixed pages. Page 0
    was the scrolling tilemap, and page 1 was the fixed tilemap.

    With later boards and the introduction of System 2, this was
    expanded to support up to 8 pages. The fixed tilemap was hard-
    coded to page 0, but the scrolling tilemap was extended. Instead
    of a single page, the scrolling tilemap consisted of 4 pages glued
    together to form an effective large 64x64 tilemap. Further, each
    of the 4 pages that made up the scrolling tilemap could be
    independently selected from one of the 8 available pages. This
    unique paged tilemap system would continue on to form the basis of
    Sega's tilemap systems for their 16-bit era.

    Up to 32 sprites can be displayed. They are rendered one scanline
    ahead of the beam into 12-bit line buffers which store the sprite
    pixel data and sprite index. During rendering, collisions are
    checked between sprites and if one is found a bit is set in a
    special 32x32x1 collision RAM indiciating which pair of sprites
    collided. Note that the sprite color is derived directly from the
    sprite index, giving each sprite its own set of 16 colors.

    The 11-bit output from the two tilemaps (3 bits of pixel data,
    6 bits of color, 2 bits of priority), plus the 9-bit output from
    the sprite line buffer (4 bits of pixel data, 5 bits of color)
    are combined in a final step to produce the final pixel value. To
    do this, a lookup PROM is used which accepts as input the priority
    bits from the two tilemaps and the whether each of the incoming
    pixel values is transparent (color 0).

    The output of the lookup PROM is a 4-bit value. The lower 2 bits
    select sprite data (0), fixed tilemap (1) or scrolling tilemap (2).
    9 bits of data from the appropriate source are used as a lookup
    into a palette RAM, and the lookup PROM's low 2 bits are used as
    the upper 2 bits of the palette RAM address, providing 512
    independent colors for each source.

    The upper 2 bits of the lookup PROM are used for an additional
    mixer collision detection. Bit 2 indicates that a collision
    should be recorded, and bit 3 indicates which of two banks of
    collision flags should be set. Each bank is 32 entries long, and
    the sprite index is used to select which bit within the bank to
    set.

    On the original System 1 hardware, the palette RAM value was used
    directly as RGB, with 3 bits each of red and green, and 2 bits of
    blue. Later hardware added an extra indirection layer, where the
    8-bit palette RAM value passed into 3 256x4 palette PROMs, one for
    each color.

    Collision data is accessed via a 4k window that is broken into
    4 equal-sized sections. The first section returns data from the
    2x32x1 mixer collision; the data for the collision is returned in
    D0, and a summary bit indicating that some sort of collision has
    occurred is returned in D7. The specific collision bit is cleared
    by writing to the equivalent address in the same region. The
    collision summary bit is cleared by writing to the second region.

    The third and fourth collision regions operate similarly, but
    return data for the 32x32x1 sprite collisions.

**************************************************************************

    TODO:
    - Sprite vs background alignment is off sometimes, best visible when
      scrolling, eg. in regulus, brain. Yet it is correct in other games,
      such as wboy.
    - not sure if sprite priorities are completely accurate

*************************************************************************/

#include "emu.h"
#include "system1.h"
#include "video/resnet.h"

#include "multibyte.h"

void system1_state::system1_palette(palette_device &palette) const
{
	/*
	  There are two kind of color handling: in the System 1 games, values in the
	  palette RAM are directly mapped to colors with the usual BBGGGRRR format;
	  in the System 2 ones (Choplifter, WBML, etc.), the value in the palette RAM
	  is a lookup offset for three palette PROMs in RRRRGGGGBBBB format.

	  It's hard to tell for sure because they use resistor packs, but here's
	  what I think the values are from measurment with a volt meter:

	  Blue: .250K ohms
	  Blue: .495K ohms
	  Green:.250K ohms
	  Green:.495K ohms
	  Green:.995K ohms
	  Red:  .495K ohms
	  Red:  .250K ohms
	  Red:  .995K ohms

	  accurate to +/- .003K ohms.
	*/

	if (m_color_prom != nullptr)
	{
		for (int pal = 0; pal < 256; pal++)
		{
			u8 val;
			val = m_color_prom[pal + 0 * 256];
			u8 r = 0x0e * BIT(val, 0) + 0x1f * BIT(val, 1) + 0x43 * BIT(val, 2) + 0x8f * BIT(val, 3);

			val = m_color_prom[pal + 1 * 256];
			u8 g = 0x0e * BIT(val, 0) + 0x1f * BIT(val, 1) + 0x43 * BIT(val, 2) + 0x8f * BIT(val, 3);

			val = m_color_prom[pal + 2 * 256];
			u8 b = 0x0e * BIT(val, 0) + 0x1f * BIT(val, 1) + 0x43 * BIT(val, 2) + 0x8f * BIT(val, 3);

			palette.set_indirect_color(pal, rgb_t(r, g, b));
		}
	}
	else
	{
		static constexpr int resistances_rg[3] = { 995, 495, 250 };
		static constexpr int resistances_b [2] = { 495, 250 };

		double weights_r[3], weights_g[3], weights_b[2];
		compute_resistor_weights(0, 255,    -1.0,
				3,  resistances_rg, weights_r,  0,    0,
				3,  resistances_rg, weights_g,  0,    0,
				2,  resistances_b,  weights_b,  0,    0);

		for (int i = 0; i < 256; i++)
		{
			int bit0, bit1, bit2;

			// red component
			bit0 = BIT(i, 0);
			bit1 = BIT(i, 1);
			bit2 = BIT(i, 2);
			int const r = combine_weights(weights_r, bit0, bit1, bit2);

			// green component
			bit0 = BIT(i, 3);
			bit1 = BIT(i, 4);
			bit2 = BIT(i, 5);
			int const g = combine_weights(weights_g, bit0, bit1, bit2);

			// blue component
			bit0 = BIT(i, 6);
			bit1 = BIT(i, 7);
			int const b = combine_weights(weights_b, bit0, bit1);

			palette.set_indirect_color(i, rgb_t(r, g, b));
		}
	}
}

/*************************************
 *
 *  Tile callback
 *
 *************************************/

TILE_GET_INFO_MEMBER(system1_state::tile_get_info)
{
	const u8 *rambase = (const u8 *)tilemap.user_data();
	u32 tiledata = rambase[tile_index*2+0] | (rambase[tile_index*2+1] << 8);
	u32 code = ((tiledata >> 4) & 0x800) | (tiledata & 0x7ff);
	u32 color = (tiledata >> 5) & 0xff;

	tileinfo.set(0, code, color, 0);
}


/*************************************
 *
 *  Video startup
 *
 *************************************/

void system1_state::video_start_common(int pagecount)
{
	int pagenum;

	// allocate memory for the collision arrays
	m_mix_collide = make_unique_clear<u8[]>(64);
	m_sprite_collide = make_unique_clear<u8[]>(1024);

	// allocate memory for videoram
	m_tilemap_pages = pagecount;
	m_videoram = make_unique_clear<u8[]>(0x800 * pagecount);

	// create the tilemap pages
	for (pagenum = 0; pagenum < pagecount; pagenum++)
	{
		m_tilemap_page[pagenum] = &machine().tilemap().create(*m_gfxdecode, tilemap_get_info_delegate(*this, FUNC(system1_state::tile_get_info)), TILEMAP_SCAN_ROWS, 8,8, 32,32);
		m_tilemap_page[pagenum]->set_transparent_pen(0);
		m_tilemap_page[pagenum]->set_user_data(m_videoram.get() + 0x800 * pagenum);
	}

	// allocate a temporary bitmap for sprite rendering
	m_screen->register_screen_bitmap(m_sprite_bitmap);
	if (m_screen->visible_area().width() > 512)
	{
		m_screen->register_screen_bitmap(m_choplift_exit_bitmap);
		save_item(NAME(m_choplift_sprite_frame));
		save_item(NAME(m_choplift_sprite_history));
		save_item(NAME(m_choplift_playfield));
		save_item(NAME(m_choplift_next_shot_frame));
		save_item(STRUCT_MEMBER(m_choplift_sprites, last));
		save_item(STRUCT_MEMBER(m_choplift_sprites, exit));
		save_item(STRUCT_MEMBER(m_choplift_sprites, x));
		save_item(STRUCT_MEMBER(m_choplift_sprites, exit_x));
		save_item(STRUCT_MEMBER(m_choplift_sprites, dx));
		save_item(STRUCT_MEMBER(m_choplift_sprites, exit_dx));
		save_item(STRUCT_MEMBER(m_choplift_sprites, entry_frames));
		save_item(STRUCT_MEMBER(m_choplift_sprites, exit_frames));
		save_item(STRUCT_MEMBER(m_choplift_sprites, active));
		save_item(STRUCT_MEMBER(m_choplift_sprites, left_clipped));
	}

	// register for save states
	save_item(NAME(m_video_mode));
	save_item(NAME(m_mix_collide_summary));
	save_item(NAME(m_sprite_collide_summary));
	save_item(NAME(m_videoram_bank));
	save_pointer(NAME(m_videoram), 0x800 * pagecount);
	save_pointer(NAME(m_mix_collide), 64);
	save_pointer(NAME(m_sprite_collide), 1024);
}


void system1_state::video_start()
{
	video_start_common(2);
}


VIDEO_START_MEMBER(system1_state,system2)
{
	video_start_common(8);
}


/*************************************
 *
 *  Video control
 *
 *************************************/

void system1_state::common_videomode_w(u8 data)
{
	// A new record sets the screen orientation before drawing the table,
	// without changing the blank bit.
	if (m_choplift_playfield && m_maincpu->pcbase() == 0x8440 && m_bank1->entry() == 3)
		m_choplift_playfield = false;

	// Choplifter leaves parts of gameplay VRAM untouched when changing
	// screens. The original program blanks before drawing each new scene.
	if (m_screen->visible_area().width() > 512 && BIT(m_video_mode ^ data, 4))
	{
		switch (m_maincpu->pcbase())
		{
		case 0x193a: // Show the demonstration playfield.
		case 0x19fb: // Show the player's playfield.
			m_choplift_playfield = true;
			break;
		case 0x005b: // Return to the title after a real game.
		case 0x0402: // Show the title after clearing the video.
		case 0x00b2: // High scores after the demonstration.
		case 0x00f1: // Start/credit screen.
		case 0x02e7: // Title screen.
			m_choplift_playfield = false;
			break;
		}
	}

	// bit 4 is screen blank
	m_video_mode = data;

	// bit 7 is flip screen
	flip_screen_set(data & 0x80);
}


/*************************************
 *
 *  Mixer collision I/O
 *
 *************************************/

u8 system1_state::mixer_collision_r(offs_t offset)
{
//  m_screen->update_now();
	m_screen->update_partial(m_screen->vpos());
	return m_mix_collide[offset & 0x3f] | 0x7e | (m_mix_collide_summary << 7);
}

void system1_state::mixer_collision_w(offs_t offset, u8 data)
{
//  m_screen->update_now();
	m_screen->update_partial(m_screen->vpos());
	m_mix_collide[offset & 0x3f] = 0;
}

void system1_state::mixer_collision_reset_w(u8 data)
{
//  m_screen->update_now();
	m_screen->update_partial(m_screen->vpos());
	m_mix_collide_summary = 0;
}


/*************************************
 *
 *  Sprite collision I/O
 *
 *************************************/

u8 system1_state::sprite_collision_r(offs_t offset)
{
//  m_screen->update_now();
	m_screen->update_partial(m_screen->vpos());
	return m_sprite_collide[offset & 0x3ff] | 0x7e | (m_sprite_collide_summary << 7);
}

void system1_state::sprite_collision_w(offs_t offset, u8 data)
{
//  m_screen->update_now();
	m_screen->update_partial(m_screen->vpos());
	m_sprite_collide[offset & 0x3ff] = 0;
}

void system1_state::sprite_collision_reset_w(u8 data)
{
//  m_screen->update_now();
	m_screen->update_partial(m_screen->vpos());
	m_sprite_collide_summary = 0;
}


/*************************************
 *
 *  Video RAM access
 *
 *************************************/

inline void system1_state::videoram_wait_states(cpu_device *cpu)
{
	/* The main Z80's CPU clock is halted whenever an access to VRAM happens,
	   and is only restarted by the FIXST signal, which occurs once every
	   'n' pixel clocks. 'n' is determined by the horizontal control PAL. */

	/* this assumes 4 5MHz pixel clocks per FIXST, or 3.2 4MHz CPU clocks,
	   and is based on a dump of 315-5137 */
	const u32 cpu_cycles_per_fixst = 32; // 3.2 * 10
	const u32 fixst_offset = cpu_cycles_per_fixst / 2;
	const u64 total_cycles = cpu->total_cycles() * 10ULL;
	u32 cycles_until_next_fixst = cpu_cycles_per_fixst - ((total_cycles - fixst_offset) % cpu_cycles_per_fixst);

	cpu->adjust_icount(-((cycles_until_next_fixst + 5) / 10));
}

u8 system1_state::videoram_r(offs_t offset)
{
	if (!machine().side_effects_disabled())
		videoram_wait_states(m_maincpu);
	offset |= 0x1000 * ((m_videoram_bank >> 1) % (m_tilemap_pages / 2));
	return m_videoram[offset];
}

void system1_state::videoram_w(offs_t offset, u8 data)
{
	videoram_wait_states(m_maincpu);
	offset |= 0x1000 * ((m_videoram_bank >> 1) % (m_tilemap_pages / 2));

	// force a partial update if the page is changing
	if (m_tilemap_pages > 2 && offset >= 0x740 && offset < 0x748 && offset % 2 == 0)
	{
		//m_screen->update_now();
		m_screen->update_partial(m_screen->vpos());
	}

	m_videoram[offset] = data;
	m_tilemap_page[offset / 0x800]->mark_tile_dirty((offset % 0x800) / 2);
}

void system1_state::videoram_bank_w(u8 data)
{
	m_videoram_bank = data;
}


/*************************************
 *
 *  Palette RAM access
 *
 *************************************/

void system1_state::paletteram_w(offs_t offset, u8 data)
{
	m_paletteram[offset] = data;
	m_palette->set_pen_indirect(offset, m_paletteram[offset]);
}


/*************************************
 *
 *  Sprite rendering
 *
 *************************************/

namespace {

int sprite_x(const u8 *data)
{
	return get_u16le(data + 2) & 0x1ff;
}

constexpr int choplift_hud_height = 44;
constexpr int choplift_entry_frames = 8;
constexpr int choplift_exit_frames = 96;

} // anonymous namespace

void system1_state::draw_sprite(bitmap_ind16 &bitmap, const rectangle &cliprect, const rectangle &collisionclip, const u8 *data, int slot, int xstart)
{
	const int flipscreen = flip_screen();
	u16 srcaddr = get_u16le(data + 6);
	const u16 stride = get_u16le(data + 4);
	const u32 gfxbanks = m_spriterom.bytes() / 0x8000;
	const u8 bank = (BIT(data[3], 7) | (BIT(data[3], 6) << 1) | (BIT(data[3], 5) << 2)) % gfxbanks;
	const u8 *const gfx = &m_spriterom[bank * 0x8000];
	const int top = flipscreen ? 255 - data[1] : data[0] + 1;
	const int bottom = flipscreen ? 255 - data[0] : data[1] + 1;

	for (int y = top; y < bottom; ++y)
	{
		srcaddr += stride;
		if (!cliprect.containsy(y))
			continue;

		u16 *const dest = &bitmap.pix(y);
		const int step = BIT(srcaddr, 15) ? -1 : 1;
		for (int x = xstart, address = srcaddr; ; x += 4, address += step)
		{
			const u8 packed = gfx[address & 0x7fff];
			const bool backwards = BIT(address, 15);
			const u8 first = backwards ? packed & 15 : packed >> 4;
			const u8 second = backwards ? packed >> 4 : packed & 15;
			if (first == 15)
				break;

			for (int i = 0; i < (second == 15 ? 2 : 4); ++i)
			{
				const u8 color = i < 2 ? first : second;
				const int px = flipscreen ? 510 - (x + i) : x + i;
				if (color && cliprect.containsx(px))
				{
					const int previous = dest[px];
					if (collisionclip.containsx(px) && (previous & 15))
						m_sprite_collide[((previous >> 4) & 31) + 32 * slot] = m_sprite_collide_summary = 1;
					dest[px] = (slot << 4) | color;
				}
			}

			if (second == 15)
				break;
		}
	}
}

int system1_state::choplift_playfield_origin(int centered_origin) const
{
	// Keep the expanded view on the map while the native camera reaches
	// its left stop. The ROM still handles the endpoint and return trip.
	if (m_choplift_playfield && !flip_screen() && m_videoram[0x740] == 1)
		return std::min(centered_origin, int(get_u16le(&m_ram[0x0a6])));
	return centered_origin;
}

void system1_state::draw_sprites(bitmap_ind16 &bitmap, const rectangle &cliprect, int xoffset, int xorigin)
{
	rectangle collisionclip = cliprect;
	if (xorigin && !m_choplift_playfield)
		collisionclip.setx(xorigin, xorigin + 511);
	const int origin = flip_screen() ? -xorigin : xorigin;
	for (int slot = 0; slot < 32; ++slot)
	{
		const u8 *const data = &m_spriteram[slot * 16];
		if (data[0] == 0xff) // End of the hardware sprite list.
			break;
		// Bit 2 marks records prepared by Choplifter's widened ROM routine.
		const int x = m_choplift_playfield && BIT(data[3], 2)
			? get_u16le(data + 2) & 0x3ff : sprite_x(data) + origin;
		draw_sprite(bitmap, cliprect, collisionclip, data, slot, x + xoffset);
	}
}

void system1_state::update_choplift_sprites(u64 frame, int xoffset, int xorigin, int width)
{
	if (m_choplift_sprite_history && frame == m_choplift_sprite_frame)
		return;

	const bool previous = m_choplift_sprite_history && frame == m_choplift_sprite_frame + 1;
	const bool scrolling = !flip_screen() && m_videoram[0x740] == 1;
	bool end_of_list = false;
	for (int slot = 0; slot < 32; ++slot)
	{
		auto &motion = m_choplift_sprites[slot];
		const u8 *const data = &m_spriteram[slot * 16];
		end_of_list |= data[0] == 0xff;
		if (BIT(data[3], 2))
		{
			motion = choplift_sprite_motion{};
			motion.entry_frames = choplift_entry_frames;
			continue;
		}
		const bool active = !end_of_list && data[0] < 223 && data[0] < data[1];
		const int native_x = sprite_x(data);
		int x = native_x + xoffset;
		const bool continuing = previous && scrolling && motion.active;
		u16 source = get_u16le(data + 6);
		bool left_clipped = false;
		if (active && continuing && native_x < 4 && std::abs(x - motion.x) <= 128
			&& (data[3] & 0xe0) == (motion.last[3] & 0xe0)
			&& get_u16le(data + 4) == get_u16le(motion.last + 4)
			&& std::abs(int(data[0]) - int(motion.last[0])) <= 8)
		{
			// The ROM clips left-moving sprites by skipping packed graphics
			// bytes and keeping their X within the first four samples.
			const u16 full_source = get_u16le(motion.last + 6);
			const int skipped = (BIT(source, 15) ? full_source - source : source - full_source) & 0x7fff;
			if (BIT(source, 15) == BIT(full_source, 15) && skipped > 0 && skipped <= 32
				&& std::abs(x - 4 * skipped - motion.x) <= 24)
			{
				x -= 4 * skipped;
				source = full_source;
				left_clipped = true;
			}
		}

		const bool replaced = active && std::abs(x - motion.x) > 80;
		if (!previous || !scrolling)
		{
			motion = choplift_sprite_motion{};
			motion.entry_frames = choplift_entry_frames;
		}
		else
		{
			if (continuing && (!active || replaced)
				&& ((motion.x <= 30 && motion.dx <= 3) || (motion.x >= 490 && motion.dx >= -3)))
			{
				std::copy_n(motion.last, sizeof(motion.last), motion.exit);
				motion.exit_x = motion.x + xorigin;
				const int speed = std::max(2, std::abs(int(motion.dx)));
				motion.exit_dx = motion.x <= 30 ? -speed : speed;
				motion.exit_frames = choplift_exit_frames;
			}
			if (active && (!motion.active || replaced))
			{
				motion.entry_frames = (x <= 40 || x >= 480) ? 0 : choplift_entry_frames;
				motion.dx = 0;
			}
			else if (active)
			{
				const int dx = x - motion.x;
				if (dx)
					motion.dx = std::abs(dx) <= 24 ? dx : 0;
				if (motion.entry_frames < choplift_entry_frames)
					++motion.entry_frames;
			}
		}

		if (motion.exit_frames)
		{
			motion.exit_x += motion.exit_dx;
			--motion.exit_frames;
			if (motion.exit_x >= width || motion.exit_x < -128)
				motion.exit_frames = 0;
		}
		motion.active = active;
		motion.left_clipped = left_clipped;
		motion.x = x;
		if (active)
		{
			std::copy_n(data, sizeof(motion.last), motion.last);
			put_u16le(motion.last + 6, source);
		}
	}
	m_choplift_sprite_frame = frame;
	m_choplift_sprite_history = true;
}


/*************************************
 *
 *  Generic update code
 *
 *************************************/

namespace {

// Choplifter keeps a 32-column ring in video RAM for each parallax strip.
// Its ROM holds the adjacent columns that the game has yet to load.
struct choplift_strip
{
	const u8 *rom = nullptr;
	int table = 0;
	int end = 0;
	int first_column = 0;
	int ring_column = 0;
	int top = 0;
	int height = 0;
	bool repeat_sea = false;

	u16 tile(int column, int row, bool fill_outside_map) const
	{
		const int header = height == 1 ? 0 : 2;
		const int columns = (end - table - header) / 2;
		// The carrier stage's waves repeat every eight columns, including
		// past the ends of the course where the camera stops.
		if (repeat_sea && columns >= 8)
		{
			if (column < 0)
				column &= 7;
			else if (column >= columns)
				column = columns - 8 + ((column - columns) & 7);
		}
		const int entry = table + header + 2 * std::clamp(column, 0, columns - 1);
		if (height == 1)
			return get_u16le(rom + entry);

		// A multi-row strip holds a pointer to its fill tile and one pointer
		// per column. A column starts with a row and a run of tile words.
		if (!fill_outside_map || (column >= 0 && column < columns))
		{
			const int patch = get_u16le(rom + entry) - 0x8000;
			if (patch >= 0 && patch < 0x4000 && rom[patch] <= row)
			{
				int offset = patch + 1;
				for (int r = rom[patch]; r <= row && offset + 1 < 0x4000 && rom[offset] != 0xff; ++r, offset += 2)
					if (r == row)
						return get_u16be(rom + offset);
			}
		}
		const int fill = get_u16le(rom + table) - 0x8000;
		return (fill >= 0 && fill + 2 * row + 1 < 0x4000) ? get_u16be(rom + fill + 2 * row) : 0;
	}
};

} // anonymous namespace

void system1_state::video_update_common(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, bitmap_ind16 &fgpixmap, bitmap_ind16 **bgpixmaps, const int *bgrowscroll, int bgyscroll, int spritexoffs, int hud_origin)
{
	if (m_video_mode & 0x10)
	{
		m_choplift_sprite_history = false;
		bitmap.fill(0, cliprect);
		return;
	}
	m_sprite_bitmap.fill(0, cliprect);
	const bool wide_playfield = hud_origin && m_choplift_playfield;
	const int xorigin = choplift_playfield_origin(hud_origin);
	if (wide_playfield && cliprect.top() < choplift_hud_height)
	{
		// The strips beside the HUD are outside the playfield. Clip sprites
		// there before they can populate either collision latch.
		const rectangle hud = cliprect & rectangle(hud_origin, hud_origin + 511, 0, choplift_hud_height - 1);
		if (!hud.empty())
			draw_sprites(m_sprite_bitmap, hud, spritexoffs, hud_origin);
		const rectangle field = cliprect & rectangle(cliprect.left(), cliprect.right(), choplift_hud_height, cliprect.bottom());
		if (!field.empty())
			draw_sprites(m_sprite_bitmap, field, spritexoffs, xorigin);
	}
	else
	{
		draw_sprites(m_sprite_bitmap, cliprect, spritexoffs, xorigin);
	}
	if (wide_playfield)
	{
		update_choplift_sprites(screen.frame_number(), spritexoffs, xorigin, screen.visible_area().width());
		m_choplift_exit_bitmap.fill(0, cliprect);
		const rectangle no_collisions(0, -1, 0, -1);
		for (int slot = 0; slot < 32; ++slot)
		{
			const auto &motion = m_choplift_sprites[slot];
			if (motion.exit_frames)
				draw_sprite(m_choplift_exit_bitmap, cliprect, no_collisions, motion.exit, slot, motion.exit_x);
			if (motion.left_clipped)
				draw_sprite(m_choplift_exit_bitmap, cliprect, no_collisions, motion.last, slot, motion.x + xorigin);
		}
	}
	else if (xorigin)
	{
		m_choplift_sprite_history = false;
	}

	const int backdrop_x = ((2 - bgrowscroll[0]) / 2) & 0x1ff;
	const u16 backdrop = 0x400 | (bgpixmaps[backdrop_x >> 8]->pix(bgyscroll & 0xff, backdrop_x & 0xff) & 0x1ff);
	enum class backdrop_art { none, sunset, city };
	backdrop_art art = backdrop_art::none;
	std::array<choplift_strip, 8> strips{};
	if (wide_playfield && !flip_screen() && m_videoram[0x740] == 1)
	{
		// The stage selects a ROM bank. RAM at $ce4d holds the same column
		// descriptors the original streamer uses at $231f.
		const u8 *const program = m_maincpu_region->base();
		const int stage = m_ram[0x082] & 7;
		const int bank = (program[0x2462 + 3 * stage] >> 2) & 3;
		const u8 *const rom = program + 0x10000 + bank * 0x4000;
		const int count = m_ram[0xe4b];
		const u8 *const descriptors = &m_ram[0xe4d];
		const int first_table = get_u16le(descriptors) - 0x8000;
		if (count > 0 && count <= int(strips.size()) && first_table >= 0 && first_table + 3 < 0x4000)
		{
			// Either the fill tiles or the first column patch can start
			// immediately after the final column table, depending on the stage.
			int payload = std::min(get_u16le(rom + first_table), get_u16le(rom + first_table + 2)) - 0x8000;
			// The forest has two column tables sharing one set of tile patches.
			for (int i = 0; i < 8; ++i)
			{
				const u8 *const entry = program + 0x2460 + 3 * i;
				const int map = get_u16le(entry) - 0x8000;
				if (((entry[2] >> 2) & 3) == bank && map > first_table)
					payload = std::min(payload, map);
			}
			const u8 flags = m_ram[0xe4c] & 0xf0;
			if (flags == 0x40)
				art = backdrop_art::sunset;
			else if (flags == 0x80)
				art = backdrop_art::city;

			for (int i = 0; i < count; ++i)
			{
				const u8 *const descriptor = descriptors + i * 16;
				const int table = get_u16le(descriptor) - 0x8000;
				const int end = i + 1 < count ? get_u16le(descriptor + 16) - 0x8000 : payload;
				const int destination = get_u16le(descriptor + 2) - 0xe800;
				const int height = descriptor[7];
				if (table >= 0 && end <= 0x4000 && end - table >= (height == 1 ? 2 : 4)
					&& destination >= 0 && destination < 0x800 && height > 0 && height <= 32)
					strips[i] = { rom, table, end, get_u16le(descriptor + 4), (destination & 0x3f) / 2, destination / 64,
						height, art == backdrop_art::sunset && height == 1 };
			}
		}
	}

	const auto lookup = [this](u16 sprite, u16 fg, u16 bg)
	{
		const u8 index = (((sprite & 15) == 0) << 0) | (((fg & 7) == 0) << 1) | (((fg >> 9) & 3) << 2)
			| (((bg & 7) == 0) << 4) | (((bg >> 9) & 3) << 5);
		return m_lookup_prom[index];
	};
	const auto latch_collision = [this](u8 priority, u16 sprite)
	{
		if (!(priority & 4))
			m_mix_collide[((priority & 8) << 2) | ((sprite >> 4) & 31)] = m_mix_collide_summary = 1;
	};
	auto const pen = [](u8 priority, u16 sprite, u16 fg, u16 bg)
	{
		switch (priority & 3)
		{
		case 0: return sprite & 0x1ff;
		case 1: return 0x200 | (fg & 0x1ff);
		default: return 0x400 | (bg & 0x1ff);
		}
	};

	// iterate over rows
	for (int y = cliprect.top(); y <= cliprect.bottom(); y++)
	{
		const u16 *const fgbase = &fgpixmap.pix(y & 0xff);
		const u16 *const sprbase = &m_sprite_bitmap.pix(y & 0xff);
		const u16 *const exitbase = wide_playfield ? &m_choplift_exit_bitmap.pix(y & 0xff) : nullptr;
		u16 *const dstbase = &bitmap.pix(y);
		const int bgy = (y + bgyscroll) & 0x1ff;
		const int bgxscroll = bgrowscroll[y >> 3 & 0x1f];

		// get the base of the left and right pixmaps for the effective background Y
		const u16 *const bgbase[2] = { &bgpixmaps[(bgy >> 8) * 2 + 0]->pix(bgy & 0xff), &bgpixmaps[(bgy >> 8) * 2 + 1]->pix(bgy & 0xff) };

		const int tile_y = (bgy & 0xff) / 8;
		const choplift_strip *strip = nullptr;
		if (wide_playfield)
			for (const auto &candidate : strips)
				if (candidate.rom && tile_y >= candidate.top && tile_y < candidate.top + candidate.height)
				{
					strip = &candidate;
					break;
				}

		const int ring_x = strip ? ((256 - bgxscroll - 16 * strip->ring_column) & 0x1ff) - 256 : 0;
		int last_column = -100;
		const u8 *tile_pixels = nullptr;
		int tile_color = 0;
		auto const background_pixel = [&](int x) -> u16
		{
			const int sample = x + ring_x;
			const int column = (sample - (sample & 15)) / 16;
			if (strip && (column < 0 || column >= 32))
			{
				if (column != last_column)
				{
					// End the first stage's clouds at the end of their table.
					// Use the native sky fill so the last cloud doesn't stretch.
					const bool fill_outside_map = hud_origin > 86 && strip->top == 5 && strip->height == 12;
					const u16 data = strip->tile(strip->first_column + column, tile_y - strip->top, fill_outside_map);
					const int code = ((data >> 4) & 0x800) | (data & 0x7ff);
					gfx_element &gfx = *m_gfxdecode->gfx(0);
					tile_pixels = gfx.get_data(code) + (bgy & 7) * gfx.rowbytes();
					tile_color = ((data >> 5) & 0xff) * 8;
					last_column = column;
				}
				return tile_color | tile_pixels[(sample & 15) / 2];
			}

			const int bgx = ((x - bgxscroll) & 0x3ff) / 2;
			return bgbase[bgx >> 8][bgx & 0xff];
		};

		// These two stages put fixed scenery on the foreground page underneath
		// the HUD. Continue only the scenery rows through the overscan and sides.
		const int fgrow = (y & 0xff) / 8;
		const bool extend_art = fgrow >= 6 && ((art == backdrop_art::sunset && fgrow <= 20)
			|| (art == backdrop_art::city && fgrow <= 27));
		auto const foreground_pixel = [&](int x) -> u16
		{
			if (!extend_art)
				return 0;
			if (art == backdrop_art::sunset)
			{
				// Twelve consecutive cloud tiles form one repeat. Use the
				// underlying cloud tile on the row with fixed island silhouettes.
				const int sample = ((x - 16) % 192 + 192) % 192;
				const u16 data = get_u16le(&m_videoram[64 * fgrow + 2]) + sample / 16;
				const int code = ((data >> 4) & 0x800) | (data & 0x7ff);
				gfx_element &gfx = *m_gfxdecode->gfx(0);
				return ((data >> 5) & 0xff) * 8 | gfx.get_data(code)[(y & 7) * gfx.rowbytes() + (sample & 15) / 2];
			}
			if (fgrow >= 21)
				return fgbase[8 + (((x - 16) & 127) / 2)];

			// The city is a single panorama. Reflect its edge to continue
			// the horizon, then repeat the separate water tiles below it.
			return fgbase[(x < 16 ? 31 - x : 991 - x) / 2];
		};

		// iterate over pixels
		for (int x = cliprect.left(); x <= cliprect.right(); x++)
		{
			const int native_x = x - (y < choplift_hud_height ? hud_origin : xorigin);
			const u16 sprpix = sprbase[x];
			u16 visible_sprite = sprpix;
			if (wide_playfield)
			{
				if (!(sprpix & 15))
					visible_sprite = exitbase[x];
				else
				{
					// New arrivals don't exist in sprite RAM before the game
					// activates them. Reveal them over the first few frames.
					const int age = m_choplift_sprites[(sprpix >> 4) & 31].entry_frames;
					static constexpr int reveal[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
					if (age < choplift_entry_frames && reveal[y & 3][x & 3] >= (age + 1) * 2)
						visible_sprite = 0;
				}
			}

			// At the native left stop, preserve the masked column before
			// the rock wall instead of drawing scenery beyond the course.
			const bool overscan = wide_playfield && y >= choplift_hud_height
				&& ((xorigin > 0 && native_x < 16) || native_x >= 496);
			if ((hud_origin && (native_x < 0 || native_x >= 512)) || (overscan && extend_art))
			{
				if (!wide_playfield || y < choplift_hud_height)
				{
					dstbase[x] = backdrop;
					continue;
				}
				const u16 bg = background_pixel(native_x);
				const u16 fg = foreground_pixel(native_x);
				if (sprpix & 15)
					latch_collision(lookup(sprpix, fg, bg), sprpix);
				const u8 priority = lookup(visible_sprite, fg, bg);
				dstbase[x] = extend_art ? pen(priority, visible_sprite, fg, bg)
					: ((visible_sprite & 15) && !(priority & 3)) ? visible_sprite & 0x1ff : 0x400 | (bg & 0x1ff);
				continue;
			}
			const int bgx = ((native_x - bgxscroll) / 2) & 0x1ff;
			const u16 fgpix = fgbase[(native_x / 2) & 0xff];
			const u16 bgpix = bgbase[bgx >> 8][bgx & 0xff];
			const u8 priority = lookup(sprpix, fgpix, bgpix);

			// The original overscan masks cover a tile at each edge below the HUD.
			if (overscan && (sprpix & 15)
				&& m_palette->pen_color(pen(lookup(0, fgpix, bgpix), 0, fgpix, bgpix)) == rgb_t::black())
				latch_collision(lookup(sprpix, 0, background_pixel(native_x)), sprpix);
			else
				latch_collision(priority, sprpix);
			dstbase[x] = pen(visible_sprite == sprpix ? priority : lookup(visible_sprite, fgpix, bgpix), visible_sprite, fgpix, bgpix);

			if (overscan && m_palette->pen_color(dstbase[x]) == rgb_t::black())
			{
				const u16 bg = background_pixel(native_x);
				dstbase[x] = ((visible_sprite & 15) && !(lookup(visible_sprite, 0, bg) & 3))
					? visible_sprite & 0x1ff : 0x400 | (bg & 0x1ff);
			}
		}
	}
}


/*************************************
 *
 *  Board-specific update front-ends
 *
 *************************************/

u32 system1_state::screen_update_system1(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	bitmap_ind16 *bgpixmaps[4];
	int bgrowscroll[32];

	// all 4 background pages are the same, fixed to page 0
	bgpixmaps[0] = bgpixmaps[1] = bgpixmaps[2] = bgpixmaps[3] = &m_tilemap_page[0]->pixmap();

	// foreground is fixed to page 1
	bitmap_ind16 &fgpixmap = m_tilemap_page[1]->pixmap();

	// get fixed scroll offsets
	int xscroll = (s16)((m_videoram[0xffc] | (m_videoram[0xffd] << 8)) + 28);
	int yscroll = m_videoram[0xfbd];

	// adjust for flipping
	if (flip_screen())
	{
		xscroll = 640 - (xscroll & 0x1ff);
		yscroll = 764 - (yscroll & 0x1ff);
	}

	// fill in the row scroll table
	for (int y = 0; y < 32; y++)
		bgrowscroll[y] = xscroll;

	// common update
	video_update_common(screen, bitmap, cliprect, fgpixmap, bgpixmaps, bgrowscroll, yscroll, 0);
	return 0;
}


u32 system1_state::screen_update_system2(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	bitmap_ind16 *bgpixmaps[4];
	int rowscroll[32];
	int xscroll, yscroll;
	int sprxoffset;

	// 4 independent background pages
	bgpixmaps[0] = &m_tilemap_page[m_videoram[0x740] & 7]->pixmap();
	bgpixmaps[1] = &m_tilemap_page[m_videoram[0x742] & 7]->pixmap();
	bgpixmaps[2] = &m_tilemap_page[m_videoram[0x744] & 7]->pixmap();
	bgpixmaps[3] = &m_tilemap_page[m_videoram[0x746] & 7]->pixmap();

	// foreground is fixed to page 0
	bitmap_ind16 &fgpixmap = m_tilemap_page[0]->pixmap();

	// get scroll offsets
	if (!flip_screen())
	{
		xscroll = ((m_videoram[0x7c0] | (m_videoram[0x7c1] << 8)) & 0x1ff) - 512 + 10;
		yscroll = m_videoram[0x7ba];
		sprxoffset = 14;
	}
	else
	{
		xscroll = 512 + 512 + 10 - (((m_videoram[0x7f6] | (m_videoram[0x7f7] << 8)) & 0x1ff) - 512 + 10);
		yscroll = 512 + 512 - m_videoram[0x784];
		sprxoffset = -14;
	}

	// fill in the row scroll table
	for (int y = 0; y < 32; y++)
		rowscroll[y] = xscroll;

	// common update
	video_update_common(screen, bitmap, cliprect, fgpixmap, bgpixmaps, rowscroll, yscroll, sprxoffset);
	return 0;
}


u32 system1_state::screen_update_system2_rowscroll(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	bitmap_ind16 *bgpixmaps[4];
	int rowscroll[32];
	int yscroll;
	int sprxoffset;

	// 4 independent background pages
	bgpixmaps[0] = &m_tilemap_page[m_videoram[0x740] & 7]->pixmap();
	bgpixmaps[1] = &m_tilemap_page[m_videoram[0x742] & 7]->pixmap();
	bgpixmaps[2] = &m_tilemap_page[m_videoram[0x744] & 7]->pixmap();
	bgpixmaps[3] = &m_tilemap_page[m_videoram[0x746] & 7]->pixmap();

	// foreground is fixed to page 0
	bitmap_ind16 &fgpixmap = m_tilemap_page[0]->pixmap();

	// get scroll offsets
	if (!flip_screen())
	{
		for (int y = 0; y < 32; y++)
			rowscroll[y] = ((m_videoram[0x7c0 + y * 2] | (m_videoram[0x7c1 + y * 2] << 8)) & 0x1ff) - 512 + 10;

		yscroll = m_videoram[0x7ba];
		sprxoffset = 14;
	}
	else
	{
		for (int y = 0; y < 32; y++)
			rowscroll[y] = 512 + 512 + 10 - (((m_videoram[0x7fe - y * 2] | (m_videoram[0x7ff - y * 2] << 8)) & 0x1ff) - 512 + 10);

		yscroll = 512 + 512 - m_videoram[0x784];
		sprxoffset = -14;
	}

	// common update
	const int xorigin = std::max(0, (screen.visible_area().width() - 512) / 2);
	video_update_common(screen, bitmap, cliprect, fgpixmap, bgpixmaps, rowscroll, yscroll, sprxoffset, xorigin);
	return 0;
}
