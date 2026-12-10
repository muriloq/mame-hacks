// license:BSD-3-Clause
// copyright-holders:Bryan McPhail
/*****************************************************************************

    Irem M92 video hardware, Bryan McPhail, mish@tendril.co.uk

    Brief Overview:

        3 scrolling playfields, 512 by 512.
        Each playfield can enable rowscroll, change shape (to 1024 by 512),
        be enabled/disabled and change position in VRAM.

        Tiles can have several priority values:
            0 = standard
            1 = Top 8 pens appear over sprites (split tilemap)
            2 = Whole tile appears over sprites
            3 = ?  Seems to be the whole tile is over sprites (as 2).

        Sprites have 2 priority values:
            0 = standard
            1 = Sprite appears over all tiles, including high priority pf1

        Raster interrupts can be triggered at any line of the screen redraw,
        typically used in games like R-Type Leo to multiplex the top playfield.

*****************************************************************************

    Master Control registers:

        Word 0: Playfield 1 control
            Bit  0x40:  1 = Rowscroll enable, 0 = disable
            Bit  0x10:  0 = Playfield enable, 1 = disable
            Bit  0x04:  0 = 512 x 512 playfield, 1 = 1024 x 512 playfield
            Bits 0x03:  Playfield location in VRAM (0, 0x4000, 0x8000, 0xc000)
        Word 1: Playfield 2 control (as above)
        Word 2: Playfield 3 control (as above)
        Word 3: Raster IRQ position.

    The raster IRQ position is offset by 128+8 from the first visible line,
    suggesting there are 8 lines before the first visible one.

*****************************************************************************/

#include "emu.h"
#include "m92.h"

/*****************************************************************************/

void m92_state::sprite_dma(int amount)
{
	u16 src_objbank = m_videocontrol << 7 & 0x400;
	u16 *source = &m_spriteram[src_objbank];
	u16 dest_offs = 0;

	const bool sort = BIT(m_dmacontrol[2], 0);
	const bool skip_layer7 = !BIT(m_dmacontrol[2], 3);

	// copy sprites, optionally sort by layer
	for (int layer = 0; layer < 8; layer++)
	{
		for (int offs = 0, numcols = 0; offs < 0x400; offs += 4 * numcols)
		{
			int curlayer = (source[offs] >> 13) & 7;
			numcols = 1 << ((source[offs] >> 11) & 3);

			if ((!sort || (sort && layer == curlayer)) && !(curlayer == 7 && skip_layer7))
			{
				for (int i = 0; i < 4; i++)
					m_spriteram_buffer[dest_offs + i] = source[offs + i];

				dest_offs += 4 * numcols;
				if (dest_offs >= amount)
					return;
			}
		}

		if (layer == 6 && skip_layer7)
			return;
	}
}

TIMER_CALLBACK_MEMBER(m92_state::dma_done)
{
	m_dma_busy = 1;
	m_upd71059c->ir1_w(1);
}

void m92_state::dmacontrol_w(offs_t offset, u16 data, u16 mem_mask)
{
	/*
	offset 0: sprite list size (negative)

	offset 1: enable direct memory access
	          bit 0: sprites (0xf8000-0xf87ff)
	          bit 1: palette (0xf8800-0xf8fff)

	offset 2: DMA transfer mode
	          bit 0: sort sprites by layer
	          bit 1: split sprites based on Y position (unused?)
	          bit 3: 1 = copy all layers, 0 = skip layer 7
	          bits 8-10: destination palette bank

	offset 3: ? (always 0)
	offset 4: start DMA transfer
	offset 5: ?
	*/
	COMBINE_DATA(&m_dmacontrol[offset]);
	//logerror("%s: dmacontrol_w %08x %08x\n",m_maincpu->pc(),offset,data);

	// the data written doesn't matter, confirmed by several games
	if (offset == 4)
	{
		int clocks = 0x400;

		// palette
		int src_palbank = m_videocontrol << 6 & 0xc00;
		int dest_palbank = m_dmacontrol[2] << 2 & 0x1c00;

		for (int i = 0; i < 0x400; i++)
			m_palette->write16(i | dest_palbank, m_paletteram[i | src_palbank]);

		// sprites
		for (int i = 0; i < 0x400; i++)
			m_spriteram_buffer[i] = 0;

		if (m_dmacontrol[0] & 0xff)
		{
			int amount = (0x100 - (m_dmacontrol[0] & 0xff)) * 4;
			clocks += amount;
			sprite_dma(amount);
		}

		// assume it can transfer 1 word per 2*pixel clock
		// The extended display is presentation-only; DMA still uses the board clock.
		const attotime pixel_period = m_inthunt_border
			? m_screen->frame_period() / (424 * 262)
			: m_screen->pixel_period();
		m_dma_timer->adjust(pixel_period / 2 * clocks);

		m_dma_busy = 0;
		m_upd71059c->ir1_w(0);
	}
}

void m92_state::videocontrol_w(offs_t offset, u16 data, u16 mem_mask)
{
	/*
	    Many games write:
	        0x2000
	        0x201b in alternate frames.

	    It appears that the only games requiring the palette bank logic
	    are Major Title 2, Ninja Baseball Bat Man, Dream Soccer '94
	    and Gun Force 2.
	*/

	/*
	    fedc ba98 7654 3210
	    xx.. .... .... ....   palette high bits
	    ..x. .... .... ....   enable OBJ priority
	    ...x .... .... ....   enable CPU access to palette?
	    .... x... .... ....   unused?
	    .... .xxx .... ....   direct palette bank
	    .... .... x... ....   disable sprites
	    .... .... .x.. ....   ?
	    .... .... ..xx ....   DMA palette bank
	    .... .... .... x...   DMA OBJ bank
	    .... .... .... .xx.   CPU palette bank
	    .... .... .... ...x   CPU OBJ bank
	*/
	if ((m_videocontrol ^ data) & mem_mask & 0xc000)
		machine().tilemap().mark_all_dirty();

	COMBINE_DATA(&m_videocontrol);
	//logerror("%s: videocontrol_w %d = %02x\n",m_maincpu->pc(),offset,data);
}

u16 m92_state::spriteram_r(offs_t offset)
{
	if (BIT(m_dmacontrol[1], 0))
		return m_spriteram_buffer[offset];
	else
		return m_spriteram[offset | (m_videocontrol << 10 & 0x400)];
}

void m92_state::spriteram_w(offs_t offset, u16 data, u16 mem_mask)
{
	if (BIT(m_dmacontrol[1], 0))
		COMBINE_DATA(&m_spriteram_buffer[offset]);
	else
		COMBINE_DATA(&m_spriteram[offset | (m_videocontrol << 10 & 0x400)]);
}

u16 m92_state::paletteram_r(offs_t offset)
{
	if (BIT(m_dmacontrol[1], 1))
		return m_palette->read16(offset | (m_videocontrol << 2 & 0x1c00));
	else
		return m_paletteram[offset | (m_videocontrol << 9 & 0xc00)];
}

void m92_state::paletteram_w(offs_t offset, u16 data, u16 mem_mask)
{
	if (BIT(m_dmacontrol[1], 1))
		m_palette->write16(offset | (m_videocontrol << 2 & 0x1c00), data, mem_mask);
	else
		COMBINE_DATA(&m_paletteram[offset | (m_videocontrol << 9 & 0xc00)]);
}

/*****************************************************************************/

TILE_GET_INFO_MEMBER(m92_state::get_pf_tile_info)
{
	M92_pf_layer_info *layer = (M92_pf_layer_info *)tilemap.user_data();
	const unsigned layer_number = layer - m_pf_layer;
	const offs_t source = (&tilemap == layer->tmap) ? inthunt_arena_tile(layer_number, tile_index) : tile_index;
	const bool reflected = source != tile_index;
	tile_index = 2 * source + layer->vram_base;

	int attrib = m_vram_data[tile_index + 1] ^ (reflected ? 0x0200 : 0);
	int tile = m_vram_data[tile_index] + ((attrib & 0x8000) << 1);

	tileinfo.set(0,
			tile,
			(attrib & 0x7f) | (m_videocontrol >> 7 & 0x180),
			TILE_FLIPYX(attrib >> 9));

	if (attrib & 0x100)
		tileinfo.group = 2;
	else if (attrib & 0x80)
		tileinfo.group = 1;
	else
		tileinfo.group = 0;
}

/*****************************************************************************/

void m92_state::vram_w(offs_t offset, u16 data, u16 mem_mask)
{
	COMBINE_DATA(&m_vram_data[offset]);

	for (int laynum = 0; laynum < 3; laynum++)
	{
		if ((offset & 0x6000) == m_pf_layer[laynum].vram_base)
		{
			const offs_t tile = (offset & 0x1fff) / 2;
			m_pf_layer[laynum].tmap->mark_tile_dirty(tile);
			const int edge = m_inthunt_arena_edge[laynum];
			if (edge >= 0)
			{
				const offs_t mirror = (tile & ~63U) | ((2 * edge - 1 - tile) & 63);
				if (inthunt_arena_tile(laynum, mirror) == tile)
					m_pf_layer[laynum].tmap->mark_tile_dirty(mirror);
			}
			m_pf_layer[laynum].wide_tmap->mark_tile_dirty((offset & 0x3fff) / 2);
		}
		if ((offset & 0x6000) == m_pf_layer[laynum].vram_base + 0x2000)
			m_pf_layer[laynum].wide_tmap->mark_tile_dirty((offset & 0x3fff) / 2);
	}
}

/*****************************************************************************/

void m92_state::master_control_w(offs_t offset, u16 data, u16 mem_mask)
{
	u16 old = m_pf_master_control[offset];
	M92_pf_layer_info *layer;

	COMBINE_DATA(&m_pf_master_control[offset]);

	switch (offset)
	{
		case 0: /* Playfield 1 (top layer) */
		case 1: /* Playfield 2 (middle layer) */
		case 2: /* Playfield 3 (bottom layer) */
			layer = &m_pf_layer[offset];

			/* update VRAM base (bits 0-1) */
			layer->vram_base = (m_pf_master_control[offset] & 3) * 0x2000;

			/* update size (bit 2) */
			if (m_pf_master_control[offset] & 0x04)
			{
				layer->tmap->enable(false);
				layer->wide_tmap->enable((~m_pf_master_control[offset] >> 4) & 1);
			}
			else
			{
				layer->tmap->enable((~m_pf_master_control[offset] >> 4) & 1);
				layer->wide_tmap->enable(false);
			}

			/* mark everything dirty of the VRAM base or size changes */
			if ((old ^ m_pf_master_control[offset]) & 0x07)
			{
				layer->tmap->mark_all_dirty();
				layer->wide_tmap->mark_all_dirty();
			}
			break;

		case 3:
			m_raster_irq_position = (m_pf_master_control[3] & 0x1ff) - 128;
			m_upd71059c->ir2_w(0);
			break;
	}
}

/*****************************************************************************/

void m92_state::video_start()
{
	m_dma_timer = timer_alloc(FUNC(m92_state::dma_done), this);

	memset(m_pf_master_control, 0, sizeof(m_pf_master_control));
	memset(&m_pf_layer, 0, sizeof(m_pf_layer));

	for (int laynum = 0; laynum < 3; laynum++)
	{
		M92_pf_layer_info *layer = &m_pf_layer[laynum];

		/* allocate two tilemaps per layer, one normal, one wide */
		layer->tmap = &machine().tilemap().create(*m_gfxdecode, tilemap_get_info_delegate(*this, FUNC(m92_state::get_pf_tile_info)), TILEMAP_SCAN_ROWS, 8,8, 64,64);
		layer->wide_tmap = &machine().tilemap().create(*m_gfxdecode, tilemap_get_info_delegate(*this, FUNC(m92_state::get_pf_tile_info)), TILEMAP_SCAN_ROWS, 8,8, 128,64);

		/* set the user data for each one to point to the layer */
		layer->tmap->set_user_data(&m_pf_layer[laynum]);
		layer->wide_tmap->set_user_data(&m_pf_layer[laynum]);

		/* set scroll offsets */
		layer->tmap->set_scrolldx(2 * laynum, -2 * laynum + 8);
		layer->tmap->set_scrolldy(-128, -128);
		layer->wide_tmap->set_scrolldx(2 * laynum - 256, -2 * laynum + 8 - 256);
		layer->wide_tmap->set_scrolldy(-128, -128);

		/* layer group 0 - totally transparent in front half */
		layer->tmap->set_transmask(0, 0xffff, (laynum == 2) ? 0x0000 : 0x0001);
		layer->wide_tmap->set_transmask(0, 0xffff, (laynum == 2) ? 0x0000 : 0x0001);

		/* layer group 1 - pens 0-7 transparent in front half */
		layer->tmap->set_transmask(1, 0x00ff, (laynum == 2) ? 0xff00 : 0xff01);
		layer->wide_tmap->set_transmask(1, 0x00ff, (laynum == 2) ? 0xff00 : 0xff01);

		/* layer group 2 - pen 0 transparent in front half */
		layer->tmap->set_transmask(2, 0x0001, (laynum == 2) ? 0xfffe : 0xffff);
		layer->wide_tmap->set_transmask(2, 0x0001, (laynum == 2) ? 0xfffe : 0xffff);

		save_item(NAME(layer->vram_base), laynum);
		save_item(NAME(layer->control), laynum);
	}

	m_paletteram_buffer.resize(m_palette->entries());
	m_palette->basemem().set(m_paletteram_buffer, ENDIANNESS_LITTLE, 2);

	save_item(NAME(m_pf_master_control));
	save_item(NAME(m_videocontrol));
	save_item(NAME(m_raster_irq_position));
	save_item(NAME(m_dma_busy));
	save_item(NAME(m_paletteram_buffer));
	if (m_inthunt_format)
	{
		inthunt_install_limits();
		save_item(NAME(m_inthunt_border));
		save_item(NAME(m_inthunt_arena_edge));
		save_item(NAME(m_inthunt_terrain_column));
		save_item(NAME(m_inthunt_terrain_actor));
		machine().save().register_postload(save_prepost_delegate(FUNC(m92_state::inthunt_configure_view), this));
	}
}

void ppan_state::video_start()
{
	m92_state::video_start();

	for (int laynum = 0; laynum < 3; laynum++)
	{
		M92_pf_layer_info *layer = &m_pf_layer[laynum];

		/* set scroll offsets */
		layer->tmap->set_scrolldx(2 * laynum + 11, -2 * laynum + 11);
		layer->tmap->set_scrolldy(-8, -8);
		layer->wide_tmap->set_scrolldx(2 * laynum - 256 + 11, -2 * laynum + 11 - 256);
		layer->wide_tmap->set_scrolldy(-8, -8);
	}
}

/*****************************************************************************/

void m92_state::draw_sprites(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, bool title_water)
{
	/*
	offset 0: lllccrry yyyyyyyy - layer (handled at sprite_dma), columns, rows, y
	offset 1: cccccccc cccccccc - code
	offset 2: ......yx cccccccc - flip y, flip x, color (high bit can also mean priority)
	offset 3: .......x xxxxxxxx - x
	*/
	u16 *source = m_spriteram_buffer;

	const bool pri_enabled = BIT(m_videocontrol, 13);
	const u8 cmask = pri_enabled ? 0x7f : 0xff;
	const u16 chigh = BIT(m_videocontrol, 15) ? 0x100 : 0;
	const int center = 80 + m_inthunt_border;
	const bool wide_playfield = m_inthunt_border && (cliprect.left() < center || cliprect.right() > center + 319);

	for (int offs = 0; offs < 0x400; )
	{
		// In The Hunt writes the full signed X before the board wraps it.
		// Retaining it distinguishes the two edges in a panorama.
		int x = wide_playfield ? s16(source[offs+3]) : source[offs+3] & 0x1ff;
		int y = source[offs+0] & 0x1ff;
		int code = source[offs+1];
		int color = (source[offs+2] & cmask) | chigh;
		int pri = pri_enabled ? ((~source[offs+2] >> 6) & 2) : 2;
		int flipx = (source[offs+2] >> 8) & 1;
		int flipy = (source[offs+2] >> 9) & 1;
		int numcols = 1 << ((source[offs+0] >> 11) & 3);
		int numrows = 1 << ((source[offs+0] >> 9) & 3);

		offs += 4 * numcols;

		// The title uses sprites for the water gradient and the shoreline.
		if (title_water && code != 0x57a0 && (code < 0x6e5f || code > 0x6e65))
			continue;

		x = wide_playfield ? x - 16 : (x - 16) & 0x1ff;
		y = 384 - 16 - y;

		if (flipx) x += 16 * (numcols - 1);

		for (int col = 0; col < numcols; col++)
		{
			int s_ptr = 8 * col;
			if (!flipy) s_ptr += numrows - 1;

			for (int row = 0; row < numrows; row++)
			{
				if (flip_screen())
				{
					m_gfxdecode->gfx(1)->prio_transpen(bitmap,cliprect,
							code + s_ptr, color, !flipx, !flipy,
							464 - x + m_inthunt_border, 240 - (y - row * 16),
							screen.priority(), pri, 0);

					// wrap around x on the original raster
					if (!wide_playfield)
						m_gfxdecode->gfx(1)->prio_transpen(bitmap,cliprect,
							code + s_ptr, color, !flipx, !flipy,
							464 - x + 512 + m_inthunt_border, 240 - (y - row * 16),
							screen.priority(), pri, 0);
				}
				else
				{
					m_gfxdecode->gfx(1)->prio_transpen(bitmap,cliprect,
							code + s_ptr, color, flipx, flipy,
							x + m_inthunt_border, y - row * 16,
							screen.priority(), pri, 0);

					// wrap around x on the original raster
					if (!wide_playfield)
						m_gfxdecode->gfx(1)->prio_transpen(bitmap,cliprect,
							code + s_ptr, color, flipx, flipy,
							x - 512 + m_inthunt_border, y - row * 16,
							screen.priority(), pri, 0);
				}
				if (flipy) s_ptr++;
				else s_ptr--;
			}
			if (flipx) x -= 16;
			else x += 16;
		}
	}
}

void ppan_state::draw_sprites(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, bool)
{
	u16 *source = m_spriteram; // sprite buffer control is never triggered
	const int amount = (source[0] & 0xff) * 4;

	for (int offs = 4; offs <= amount; )
	{
		int x = source[offs+3] & 0x1ff;
		int y = source[offs+0] & 0x1ff;
		int code = source[offs+1];
		int color = source[offs+2] & 0x007f;
		int pri = (~source[offs+2] >> 6) & 2;
		int flipx = (source[offs+2] >> 8) & 1;
		int flipy = (source[offs+2] >> 9) & 1;
		int numcols = 1 << ((source[offs+0] >> 11) & 3);
		int numrows = 1 << ((source[offs+0] >> 9) & 3);

		offs += 4 * numcols;

		y = 384 - 16 - y - 7;
		y -= 128;
		if (y < 0) y += 512;

		if (flipx) x += 16 * (numcols - 1);

		for (int col = 0; col < numcols; col++)
		{
			int s_ptr = 8 * col;
			if (!flipy) s_ptr += numrows - 1;

			for (int row = 0; row < numrows; row++)
			{
				if (flip_screen())
				{
					m_gfxdecode->gfx(1)->prio_transpen(bitmap,cliprect,
							code + s_ptr, color, !flipx, !flipy,
							464 - x, 240 - (y - row * 16),
							screen.priority(), pri, 0);

					// wrap around x
					m_gfxdecode->gfx(1)->prio_transpen(bitmap,cliprect,
							code + s_ptr, color, !flipx, !flipy,
							464 - x + 512, 240 - (y - row * 16),
							screen.priority(), pri, 0);
				}
				else
				{
					m_gfxdecode->gfx(1)->prio_transpen(bitmap,cliprect,
							code + s_ptr, color, flipx, flipy,
							x, y - row * 16,
							screen.priority(), pri, 0);

					// wrap around x
					m_gfxdecode->gfx(1)->prio_transpen(bitmap,cliprect,
							code + s_ptr, color, flipx, flipy,
							x - 512, y - row * 16,
							screen.priority(), pri, 0);
				}
				if (flipy) s_ptr++;
				else s_ptr--;
			}
			if (flipx) x -= 16;
			else x += 16;
		}
	}
}

/*****************************************************************************/

void m92_state::m92_update_scroll_positions()
{
	/*
	    Playfield 3 rowscroll data is 0xdfc00 - 0xdffff
	    Playfield 2 rowscroll data is 0xdf800 - 0xdfbff
	    Playfield 1 rowscroll data is 0xdf400 - 0xdf7ff

	    It appears to be hardwired to those locations.

	    In addition, each playfield is staggered 2 pixels horizontally from the
	    previous one.  This is most obvious in Hook & Blademaster.
	*/

	for (int laynum = 0; laynum < 3; laynum++)
	{
		M92_pf_layer_info *layer = &m_pf_layer[laynum];

		if (m_pf_master_control[laynum] & 0x40)
		{
			const u16 *scrolldata = m_vram_data + (0xf400 + 0x400 * laynum) / 2;

			layer->tmap->set_scroll_rows(512);
			layer->wide_tmap->set_scroll_rows(512);
			for (int i = 0; i < 512; i++)
			{
				layer->tmap->set_scrollx(i, scrolldata[i]);
				layer->wide_tmap->set_scrollx(i, scrolldata[i]);
			}
		}
		else
		{
			layer->tmap->set_scroll_rows(1);
			layer->wide_tmap->set_scroll_rows(1);
			layer->tmap->set_scrollx(0, layer->control[2]);
			layer->wide_tmap->set_scrollx(0, layer->control[2]);
		}

		layer->tmap->set_scrolly(0, layer->control[0]);
		layer->wide_tmap->set_scrolly(0, layer->control[0]);
	}
}

/*****************************************************************************/

void m92_state::inthunt_extend_stage_entry()
{
	// The horizontal stage entrances load their scenery from column 12.
	// Reflect that edge into the unused columns before the submarine appears.
	// Put both the graphic and its attributes in VRAM so terrain queries see
	// the same tiles. The game's normal streaming reclaims these columns.
	constexpr int first_column = 12;
	for (int layer = 1; layer < 3; ++layer)
	{
		const int base = m_pf_layer[layer].vram_base;
		for (int row = 0; row < 64; ++row)
		{
			for (int col = 0; col < first_column; ++col)
			{
				const int dest = base + 2 * (row * 64 + col);
				const int src = base + 2 * (row * 64 + 2 * first_column - 1 - col);
				vram_w(dest, m_vram_data[src], 0xffff);
				vram_w(dest + 1, m_vram_data[src + 1] ^ 0x0200, 0xffff);
			}
		}
	}
}

void m92_state::m92_draw_background(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	if ((~m_pf_master_control[2] >> 4) & 1)
	{
		m_pf_layer[2].wide_tmap->draw(screen, bitmap, cliprect, TILEMAP_DRAW_LAYER1, 0);
		m_pf_layer[2].tmap->draw(screen, bitmap, cliprect, TILEMAP_DRAW_LAYER1, 0);
		m_pf_layer[2].wide_tmap->draw(screen, bitmap, cliprect, TILEMAP_DRAW_LAYER0, 1);
		m_pf_layer[2].tmap->draw(screen, bitmap, cliprect, TILEMAP_DRAW_LAYER0, 1);
	}

	m_pf_layer[1].wide_tmap->draw(screen, bitmap, cliprect, TILEMAP_DRAW_LAYER1, 0);
	m_pf_layer[1].tmap->draw(screen, bitmap, cliprect, TILEMAP_DRAW_LAYER1, 0);
	m_pf_layer[1].wide_tmap->draw(screen, bitmap, cliprect, TILEMAP_DRAW_LAYER0, 1);
	m_pf_layer[1].tmap->draw(screen, bitmap, cliprect, TILEMAP_DRAW_LAYER0, 1);

}

void m92_state::m92_draw_tiles(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	m92_draw_background(screen, bitmap, cliprect);

	// The front playfield also carries the HUD. Keep its bottom strip in
	// the original viewport while the scenery behind it can extend.
	const auto draw_front = [&](const rectangle &area)
	{
		if (area.empty())
			return;
		m_pf_layer[0].wide_tmap->draw(screen, bitmap, area, TILEMAP_DRAW_LAYER1, 0);
		m_pf_layer[0].tmap->draw(screen, bitmap, area, TILEMAP_DRAW_LAYER1, 0);
		m_pf_layer[0].wide_tmap->draw(screen, bitmap, area, TILEMAP_DRAW_LAYER0, 1);
		m_pf_layer[0].tmap->draw(screen, bitmap, area, TILEMAP_DRAW_LAYER0, 1);
	};
	if (m_inthunt_border && cliprect.bottom() >= 224)
	{
		draw_front(cliprect & rectangle(cliprect.left(), cliprect.right(), 8, 223));
		draw_front(cliprect & rectangle(80 + m_inthunt_border, 399 + m_inthunt_border, 224, 247));
	}
	else
		draw_front(cliprect);
}


void m92_state::inthunt_draw_ultrawide_tiles(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	const int scroll = m_maincpu->space(AS_PROGRAM).read_word(0xeb70a) + 16;
	auto [left, right] = inthunt_ultrawide_tile_edges(scroll);
	if (flip_screen())
		std::tie(left, right) = std::pair{ 480 - right, 480 - left };
	left += m_inthunt_border;
	right += m_inthunt_border;

	// The 560-pixel view is wider than the 512-pixel tile ring. Reflect
	// the live outer scenery and its priority at the two ring boundaries.
	const rectangle source(left, right - 1, cliprect.top(), cliprect.bottom());
	m92_draw_tiles(screen, bitmap, source);
	bitmap_ind8 &priority = screen.priority();
	for (int y = cliprect.top(); y <= cliprect.bottom(); ++y)
	{
		const auto copy_pixel = [&](int x, int from)
		{
			bitmap.pix(y, x) = bitmap.pix(y, from);
			priority.pix(y, x) = priority.pix(y, from);
		};
		for (int x = cliprect.left(); x < left; ++x)
			copy_pixel(x, 2 * left - 1 - x);
		for (int x = right; x <= cliprect.right(); ++x)
			copy_pixel(x, 2 * right - 1 - x);
	}
}

void m92_state::inthunt_draw_backdrop(screen_device &screen, bitmap_ind16 &bitmap,
		const rectangle &cliprect, const rectangle &center, inthunt_backdrop backdrop)
{
	m92_draw_background(screen, bitmap, center);
	if (backdrop == inthunt_backdrop::TITLE && !BIT(m_videocontrol, 7))
		draw_sprites(screen, bitmap, center, true);

	const int left = center.left();
	const int right = center.right();
	const bool flipped = flip_screen();
	bitmap_ind8 &priority = screen.priority();
	for (int y = center.top(); y <= center.bottom(); ++y)
	{
		// The water tilemap repeats every eight tiles. Sample an entire
		// period in screen phase, with the live gradient and wave effects.
		const bool water = backdrop == inthunt_backdrop::TITLE && (flipped ? y < 96 : y >= 160);
		const auto copy_pixel = [&](int x, int reflected)
		{
			const int source = water ? left + 128 + ((x - left) & 63) : reflected;
			bitmap.pix(y, x) = bitmap.pix(y, source);
			priority.pix(y, x) = priority.pix(y, source);
		};
		for (int x = cliprect.left(); x < left; ++x)
			copy_pixel(x, 2 * left - 1 - x);
		for (int x = right + 1; x <= cliprect.right(); ++x)
			copy_pixel(x, 2 * right + 1 - x);
	}

	// Repaint the center with the original layer and sprite order.
	bitmap.fill(0, center);
	screen.priority().fill(0, center);
}

u32 m92_state::screen_update_m92(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	/* Flipscreen appears hardwired to the dipswitch - strange */
	if (m_dsw->read() & 0x100)
		flip_screen_set(0);
	else
		flip_screen_set(1);

	screen.priority().fill(0, cliprect);
	bitmap.fill(0, cliprect);

	m92_update_scroll_positions();
	const auto backdrop = inthunt_scene_backdrop();
	if (m_inthunt_border)
		inthunt_update_arena_edge();
	rectangle playfield = cliprect;
	bool ultrawide_playfield = false;
	if (m_inthunt_border)
	{
		const auto [left, right] = backdrop == inthunt_backdrop::NONE ? inthunt_playfield_borders() : std::pair{ 0, 0 };
		ultrawide_playfield = left == 120 && right == 120;
		const int center = 80 + m_inthunt_border;
		playfield &= flip_screen()
			? rectangle(center - right, center + 319 + left, 8, 247)
			: rectangle(center - left, center + 319 + right, 8, 247);
	}
	if (!playfield.empty())
	{
		if (backdrop != inthunt_backdrop::NONE)
			inthunt_draw_backdrop(screen, bitmap, cliprect, playfield, backdrop);
		if (ultrawide_playfield)
			inthunt_draw_ultrawide_tiles(screen, bitmap, playfield);
		else
			m92_draw_tiles(screen, bitmap, playfield);
		if (!BIT(m_videocontrol, 7))
		{
			draw_sprites(screen, bitmap, playfield);
			if (backdrop == inthunt_backdrop::SHAFT)
			{
				// Parts of large sprites can cross into the scenery beside the shaft.
				const rectangle left(cliprect.left(), playfield.left() - 1, playfield.top(), playfield.bottom());
				const rectangle right(playfield.right() + 1, cliprect.right(), playfield.top(), playfield.bottom());
				if (!left.empty())
					draw_sprites(screen, bitmap, left);
				if (!right.empty())
					draw_sprites(screen, bitmap, right);
			}
		}
	}

	return 0;
}
