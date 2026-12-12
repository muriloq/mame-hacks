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
#include "emuopts.h"
#include "fileio.h"

#include "util/png.h"

#include <unordered_map>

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

void m92_state::inthunt_cache_wave_frames()
{
	// The World program animates four-column blocks every eight ticks.
	// Index every authored frame so a streamed or retained block can be
	// identified without mistaking the adjacent shore for open water.
	for (unsigned plane = 0; plane < 2; ++plane)
	{
		auto &blocks = m_inthunt_wave_blocks[plane];
		blocks.clear();
		const unsigned rows = plane ? 2 : 4;
		const unsigned frames = plane ? 4 : 8;
		const unsigned variants = plane ? 10 : 15;
		for (unsigned index = 0; index < variants; ++index)
		{
			// Prefer the open-water cycle if an authored frame is shared
			// with the edge of a shoreline cycle.
			const unsigned variant = (index + 4) % variants;
			// Each frame contains four adjacent block descriptors. All
			// four participate in the wave, including its shoreline ends.
			for (unsigned block = 0; block < 4; ++block)
			{
				const unsigned source = (plane ? 0x1de0 : 0x1188) + variant * frames * 8 + block * 2;
				for (unsigned frame = 0; frame < frames; ++frame)
				{
					std::array<u16, 16> tiles{};
					for (unsigned y = 0; y < rows; ++y)
						for (unsigned x = 0; x < 4; ++x)
							tiles[y * 4 + x] = inthunt_rom_tile(source + frame * 8, y, x).first;
					blocks.emplace(tiles, source);
				}
			}
		}
	}
}

u16 m92_state::inthunt_wave_frame(unsigned layer, int row, int column, u16 code)
{
	const int top = layer == 1 ? 28 : 29;
	const int rows = layer == 1 ? 4 : 2;
	if (row < top || row >= top + rows)
		return code;

	const int scroll = s16(m_maincpu->space(AS_PROGRAM).read_word(0xeb70a + 4 * (layer - 1)));
	const int first = (scroll + 96) >> 3;
	if (column >= first && column < first + 40)
		return code;

	std::array<u16, 16> tiles{};
	for (int y = 0; y < rows; ++y)
		for (int x = 0; x < 4; ++x)
			tiles[y * 4 + x] = inthunt_scenery_tile(layer, top + y, (column & ~3) + x, scroll, false).first;
	const auto &blocks = m_inthunt_wave_blocks[layer - 1];
	const auto found = blocks.find(tiles);
	unsigned source = found != blocks.end() ? found->second : 0;
	if (!source && code)
	{
		// A shoreline block can contain both animated water and static
		// rocks. Match the individual water cell, using its neighbours
		// to distinguish animation variants; never replace the rocks.
		const unsigned cell = (row - top) * 4 + (column & 3);
		unsigned best = tiles.size() + 1;
		for (const auto &[candidate, sequence] : blocks)
			if (candidate[cell] == code)
			{
				unsigned differences = 0;
				for (unsigned i = 0; i < tiles.size(); ++i)
					differences += tiles[i] != candidate[i];
				if (differences < best)
				{
					best = differences;
					source = sequence;
				}
			}
	}
	if (!source)
		return code;
	const unsigned frame = m_maincpu->space(AS_PROGRAM).read_word(0xe0274) & (layer == 1 ? 0x38 : 0x18);
	return inthunt_rom_tile(source + frame, row - top, column).first;
}

std::pair<u16, u16> m92_state::inthunt_matching_tile(unsigned layer, int row, int column, int first, int last)
{
	auto &cache = m_inthunt_edges[layer - 1];
	const u16 base = m_pf_layer[layer].vram_base;
	const auto native = [&](int y, int x)
	{
		const unsigned offset = base + (y & 63) * 128 + (x & 63) * 2;
		return std::pair{ m_vram_data[offset], m_vram_data[offset + 1] };
	};
	if (column >= first && column <= last)
		return native(row, column);

	const u64 frame = m_screen->frame_number();
	if (cache.frame != frame || cache.first != first || cache.last != last || cache.vram_base != base)
	{
		cache.frame = frame;
		cache.first = first;
		cache.last = last;
		cache.vram_base = base;
		cache.rows = 0;
	}

	constexpr int size = INTHUNT_BLOCK_SIZE;
	gfx_element &gfx = *m_gfxdecode->gfx(0);
	const auto read_block = [&](int y, int x)
	{
		inthunt_edge_block block;
		block.graphic = 14695981039346656037ULL;
		for (int dy = 0; dy < size; ++dy)
		{
			for (int dx = 0; dx < size; ++dx)
			{
				const auto cell = native(y + dy, x + dx);
				block.cells[dy][dx] = cell;
				const unsigned tile = cell.first + ((cell.second & 0x8000) << 1);
				block.graphic = (block.graphic ^ tile) * 1099511628211ULL;
			}
		}
		return block;
	};
	const bool shaft_background = layer == 2 && m_inthunt_map_stage == 4 && gfx.has_pen_usage();
	const auto make_edges = [&](inthunt_edge_block &block)
	{
		for (int y = 0; y < size; ++y)
		{
			for (int x = 0; x < size; ++x)
			{
				const auto [code, attr] = block.cells[y][x];
				const unsigned tile = (code + ((attr & 0x8000) << 1)) % gfx.elements();
				if (shaft_background)
				{
					const unsigned color = (attr & 0x7f) | (m_videocontrol >> 7 & 0x180);
					const unsigned palette = gfx.colorbase() + color * gfx.granularity();
					u32 used = gfx.pen_usage(tile);
					while (used && m_palette->pen_color(palette + std::countr_zero(used)) == rgb_t::black())
						used &= used - 1;
					block.black_cells += !used;
				}
				if (x && x != size - 1 && y && y != size - 1)
					continue;
				const u8 *const pens = gfx.get_data(tile);
				const int stride = gfx.rowbytes();
				const int flipx = BIT(attr, 9) ? 7 : 0;
				const int flipy = BIT(attr, 10) ? 7 : 0;
				for (int i = 0; i < 8; ++i)
				{
					const unsigned shift = 4 * i;
					if (!y)
						block.edges[TOP][x] |= u32(pens[flipy * stride + (i ^ flipx)]) << shift;
					if (y == size - 1)
						block.edges[BOTTOM][x] |= u32(pens[(7 ^ flipy) * stride + (i ^ flipx)]) << shift;
					if (!x)
						block.edges[LEFT_EDGE][y] |= u32(pens[(i ^ flipy) * stride + flipx]) << shift;
					if (x == size - 1)
						block.edges[RIGHT_EDGE][y] |= u32(pens[(i ^ flipy) * stride + (7 ^ flipx)]) << shift;
				}
			}
		}
	};
	const auto mismatch = [](const inthunt_edge_block &a, inthunt_edge ea, const inthunt_edge_block &b, inthunt_edge eb)
	{
		const int end = INTHUNT_BLOCK_SIZE - 1;
		unsigned cost = 0;
		for (int i = 0; i <= end; ++i)
		{
			cost += std::popcount(a.edges[ea][i] ^ b.edges[eb][i]);
			const u16 ap = ea == TOP ? a.cells[0][i].second : ea == BOTTOM ? a.cells[end][i].second : a.cells[i][ea == LEFT_EDGE ? 0 : end].second;
			const u16 bp = eb == TOP ? b.cells[0][i].second : eb == BOTTOM ? b.cells[end][i].second : b.cells[i][eb == LEFT_EDGE ? 0 : end].second;
			if ((ap ^ bp) & 0x007f)
				cost += 8;
		}
		return cost;
	};

	const int block_row = row / size;
	const int width = std::min(INTHUNT_EDGE_BLOCKS, (2 * m_inthunt_border + 8 * size + 6) / (8 * size));
	while (cache.rows <= block_row)
	{
		const int block_y = cache.rows++;
		const int y = block_y * size;
		for (unsigned side = 0; side < 2; ++side)
		{
			const int seam = side ? last - size + 1 : first;
			const int outward = side ? 1 : -1;
			const u16 terrain_mask = layer == 1 ? 0xf800 : 0;
			std::array<inthunt_edge_block, 24> candidates{};
			candidates[0] = read_block(y, seam);
			make_edges(candidates[0]);
			const auto &boundary = candidates[0];
			unsigned count = 1;

			// Borrow intact blocks inside the room. For the solid layer,
			// each of their 16 cells must keep the seam's collision class.
			for (const int dy : { 0, -4, 4, -8, 8, -12, 12, -2, 2, -6, 6, -16, 16, -20, 20, -24, 24 })
			{
				// Room loads leave unrelated rows elsewhere in the ring.
				// Preserve the cavern's current horizontal strata.
				if (dy && (m_inthunt_map_stage == 0 || m_inthunt_map_stage == 3))
					continue;
				// Search farther only when the nearby room has too few
				// distinct blocks to break up the horizontal pattern.
				if ((dy % 4 || dy < -12 || dy > 12) && count >= 4)
					break;
				for (int i = 0; i < 36 && count < candidates.size(); ++i)
				{
					auto block = read_block(y + dy, seam - i * outward);
					bool compatible = true;
					int same_palette = 0;
					for (int r = 0; r < size; ++r)
					{
						for (int c = 0; c < size; ++c)
						{
							const auto [code, attr] = block.cells[r][c];
							const auto [seam_code, seam_attr] = boundary.cells[r][c];
							const u16 diff = attr ^ seam_attr;
							compatible &= !(diff & terrain_mask);
							// The blank background tile is often scratch VRAM.
							// Keep it only where the real seam is also blank.
							compatible &= layer != 2 || code || attr || !(seam_code || seam_attr);
							same_palette += !(diff & 0x007f);
						}
					}
					if (!compatible || (dy && same_palette < size * size / 2))
						continue;
					const auto end = candidates.begin() + count;
					if (std::none_of(candidates.begin(), end, [&](const inthunt_edge_block &other)
						{ return other.graphic == block.graphic; }))
					{
						make_edges(block);
						candidates[count++] = block;
					}
				}
			}

			const auto inner = side ? LEFT_EDGE : RIGHT_EDGE;
			const auto outer = side ? RIGHT_EDGE : LEFT_EDGE;
			const inthunt_edge_block *previous = &boundary;
			for (int distance = 0; distance < width; ++distance)
			{
				const int x = seam + (distance + 1) * size * outward;
				const unsigned seed = (u32(x) * 0x9e3779b9U ^ (u32(y) * 0x85ebca6bU)) >> 16;
				const auto *above = block_y ? &cache.blocks[block_y - 1][side][distance] : nullptr;
				unsigned best = 0;
				unsigned best_score = 0xffffffffU;
				for (unsigned i = 0; i < count; ++i)
				{
					const unsigned index = (i + seed) % count;
					const auto &block = candidates[index];
					const bool cavern = m_inthunt_map_stage == 3 || m_inthunt_map_stage == 0;
					unsigned score = (cavern ? 32 : 3) * mismatch(*previous, outer, block, inner);
					// The shaft's resident map has black cells behind
					// foreground rocks. Avoid exposing them in the wing.
					score += 8192 * block.black_cells;
					score += previous->graphic == block.graphic ? (cavern ? 128 : 4096) : 0;
					if (above)
					{
						score += (cavern ? 24 : 2) * mismatch(*above, BOTTOM, block, TOP);
						score += above->graphic == block.graphic ? (cavern ? 64 : 2048) : 0;
					}
					if (distance >= 2 && cache.blocks[block_y][side][distance - 2].graphic == block.graphic)
						score += 96;
					score += ((seed ^ u32(block.graphic)) * 0x27d4eb2dU) >> 26;
					if (score < best_score)
					{
						best = index;
						best_score = score;
					}
				}
				auto &selected = cache.blocks[block_y][side][distance];
				selected = candidates[best];
				previous = &selected;
			}
		}
	}

	const bool right = column > last;
	const int distance = right ? column - last - 1 : first - column - 1;
	const int x = right ? distance % size : size - 1 - distance % size;
	const auto &block = cache.blocks[block_row][right][std::min(distance / size, width - 1)];
	return block.cells[row % size][x];
}

TILE_GET_INFO_MEMBER(m92_state::get_pf_tile_info)
{
	M92_pf_layer_info *layer = (M92_pf_layer_info *)tilemap.user_data();
	const unsigned layer_number = layer - m_pf_layer;
	u16 code, attrib;
	if (layer_number && &tilemap == m_inthunt_scenery[layer_number - 1])
	{
		const int camera = m_inthunt_scenery_camera[layer_number - 1];
		const int pan = m_inthunt_scenery_pan[layer_number - 1];
		const int origin = (camera + pan - 240) >> 3;
		const int column = origin + ((int(tile_index & 127) - origin) & 127);
		const int row = tile_index / 128;
		const int origin_x = camera + 80 - 2 * int(layer_number);
		const bool use_left = column * 8 < origin_x;
		const bool match = m_inthunt_match_edges[!use_left] || (layer_number == 2 && m_inthunt_load_lava);
		std::tie(code, attrib) = inthunt_scenery_tile(layer_number, row, column, camera, match);
		// The boss's cave reuses the old water rows for its ice roof.
		// Never animate those replacement tiles as surface waves.
		if (m_inthunt_map_stage == 0 && m_maincpu->space(AS_PROGRAM).read_word(0xeb700) < 0x1680)
			code = inthunt_wave_frame(layer_number, row, column, code);
	}
	else
	{
		tile_index = 2 * tile_index + layer->vram_base;
		code = m_vram_data[tile_index];
		attrib = m_vram_data[tile_index + 1];
		if ((&tilemap == m_inthunt_tunnel_front[0] || &tilemap == m_inthunt_tunnel_front[1]) && (attrib & 0x100))
		{
			// Mirror the tunnel's foreground scenery, never its HUD/text.
			code = 0;
			attrib = 0;
		}
	}
	const int tile = code + ((attrib & 0x8000) << 1);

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
			m_pf_layer[laynum].tmap->mark_tile_dirty((offset & 0x1fff) / 2);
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
		if (m_inthunt_world_rom)
		{
			inthunt_load_artwork();
			inthunt_cache_wave_frames();
		}
		save_item(NAME(m_inthunt_border));
		save_item(NAME(m_inthunt_tunnel_shake));
		save_item(NAME(m_inthunt_fire_held));
		save_item(NAME(m_inthunt_fire_started));
		for (unsigned plane = 0; plane < 2; ++plane)
		{
			auto &scenery = m_inthunt_scenery[plane];
			scenery = &machine().tilemap().create(*m_gfxdecode, tilemap_get_info_delegate(*this, FUNC(m92_state::get_pf_tile_info)), TILEMAP_SCAN_ROWS, 8, 8, 128, 64);
			scenery->set_user_data(&m_pf_layer[plane + 1]);
			scenery->set_scrolldy(-128, -128);
			scenery->set_transmask(0, 0xffff, plane ? 0x0000 : 0x0001);
			scenery->set_transmask(1, 0x00ff, plane ? 0xff00 : 0xff01);
			scenery->set_transmask(2, 0x0001, plane ? 0xfffe : 0xffff);
		}
		for (unsigned wide = 0; wide < 2; ++wide)
		{
			auto &front = m_inthunt_tunnel_front[wide];
			front = &machine().tilemap().create(*m_gfxdecode, tilemap_get_info_delegate(*this, FUNC(m92_state::get_pf_tile_info)), TILEMAP_SCAN_ROWS, 8, 8, 64 << wide, 64);
			front->set_user_data(&m_pf_layer[0]);
			front->set_scrolldy(-128, -128);
			front->set_transmask(0, 0xffff, 0x0001);
			front->set_transmask(1, 0x00ff, 0xff01);
			front->set_transmask(2, 0x0001, 0xffff);
		}
		save_item(NAME(m_inthunt_map_stage));
		save_item(NAME(m_inthunt_stream_column));
		save_item(NAME(m_inthunt_stream_source));
		save_item(NAME(m_inthunt_stream_stride));
		save_item(NAME(m_inthunt_stream_row));
		save_item(NAME(m_inthunt_history_column));
		save_item(NAME(m_inthunt_history));
		save_item(NAME(m_inthunt_terrain_column));
		save_item(NAME(m_inthunt_terrain_row));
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

void m92_state::draw_sprites(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, sprite_pass pass)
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
	const int offset = m_inthunt_pan + (m_inthunt_viewport_tremor ? 0 : m_inthunt_shake);
	const int sprite_offset = m_inthunt_border + (flip_screen() ? offset : -offset);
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
		const bool water = code == 0x57a0 || (code >= 0x6e5f && code <= 0x6e65);
		const bool title_wave = code >= 0x5942 && code < 0x5b00 && ((color & 0x7f) == 0x0d || (color & 0x7f) == 0x0f);
		const bool card_background = (code >= 0x2d88 && code <= 0x2da0)
			|| (code >= 0x2f3d && code <= 0x2f6b)
			|| (code >= 0x3c77 && code <= 0x3c8d);
		if ((pass == sprite_pass::TITLE_WATER && !water) || (pass == sprite_pass::TITLE_ACTORS && (water || title_wave))
			|| (pass == sprite_pass::CARD_BACKGROUND && !card_background) || (pass == sprite_pass::CARD_ACTORS && card_background))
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
							464 - x + sprite_offset, 240 - (y - row * 16),
							screen.priority(), pri, 0);

					// wrap around x on the original raster
					if (!wide_playfield)
						m_gfxdecode->gfx(1)->prio_transpen(bitmap,cliprect,
							code + s_ptr, color, !flipx, !flipy,
							464 - x + 512 + sprite_offset, 240 - (y - row * 16),
							screen.priority(), pri, 0);
				}
				else
				{
					m_gfxdecode->gfx(1)->prio_transpen(bitmap,cliprect,
							code + s_ptr, color, flipx, flipy,
							x + sprite_offset, y - row * 16,
							screen.priority(), pri, 0);

					// wrap around x on the original raster
					if (!wide_playfield)
						m_gfxdecode->gfx(1)->prio_transpen(bitmap,cliprect,
							code + s_ptr, color, flipx, flipy,
							x - 512 + sprite_offset, y - row * 16,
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

void ppan_state::draw_sprites(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, sprite_pass)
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

void m92_state::m92_update_scroll_positions(bool panorama, bool shaft)
{
	/*
	    Playfield 3 rowscroll data is 0xdfc00 - 0xdffff
	    Playfield 2 rowscroll data is 0xdf800 - 0xdfbff
	    Playfield 1 rowscroll data is 0xdf400 - 0xdf7ff

	    It appears to be hardwired to those locations.

	    In addition, each playfield is staggered 2 pixels horizontally from the
	    previous one.  This is most obvious in Hook & Blademaster.
	*/

	const bool native_tunnel = m_inthunt_border && inthunt_final_tunnel();

	for (int laynum = 0; laynum < 3; laynum++)
	{
		M92_pf_layer_info *layer = &m_pf_layer[laynum];
		// The shaft boss already shakes playfield 1 in the hardware register.
		// The tunnel is composed without tremor, then the complete
		// extended viewport is moved once. PF1 already contains the
		// hardware tremor, so cancel it while composing that scene.
		const int shake = m_inthunt_viewport_tremor ? (laynum == 1 ? -m_inthunt_shake : 0)
			: laynum == 1 ? 0 : m_inthunt_shake;

		if (m_pf_master_control[laynum] & 0x40)
		{
			const u16 *scrolldata = m_vram_data + (0xf400 + 0x400 * laynum) / 2;

			layer->tmap->set_scroll_rows(512);
			layer->wide_tmap->set_scroll_rows(512);
			for (int i = 0; i < 512; i++)
			{
				layer->tmap->set_scrollx(i, scrolldata[i] + shake);
				layer->wide_tmap->set_scrollx(i, scrolldata[i] + shake);
			}
		}
		else
		{
			layer->tmap->set_scroll_rows(1);
			layer->wide_tmap->set_scroll_rows(1);
			layer->tmap->set_scrollx(0, layer->control[2] + shake);
			layer->wide_tmap->set_scrollx(0, layer->control[2] + shake);
		}

		layer->tmap->set_scrolly(0, layer->control[0]);
		layer->wide_tmap->set_scrolly(0, layer->control[0]);
		if (laynum && m_inthunt_border && (!panorama || m_inthunt_mirror_playfield || native_tunnel))
		{
			const int normal = 2 * laynum + m_inthunt_border;
			const int flipped = -2 * laynum + 8 + m_inthunt_border;
			layer->tmap->set_scrolldx(normal, flipped);
			layer->wide_tmap->set_scrolldx(normal - 256, flipped - 256);
		}
		if (laynum && panorama && !m_inthunt_mirror_playfield && !native_tunnel)
		{
			auto &scenery = *m_inthunt_scenery[laynum - 1];
			const int layer_x = s16(m_maincpu->space(AS_PROGRAM).read_word(0xeb70a + 4 * (laynum - 1)));
			// The final boss keeps the software camera moving after the
			// last scenery strip. Freeze the tile scroll independently of
			// the viewport and of the actors' screen-relative coordinates.
			const int scenery_x = inthunt_final_arena() ? INTHUNT_FINAL_CAMERA_X / laynum : layer_x;
			const int pan = shaft ? 0 : std::max<int>(m_inthunt_pan, m_inthunt_border - scenery_x);
			m_inthunt_scenery_camera[laynum - 1] = scenery_x;
			m_inthunt_scenery_pan[laynum - 1] = pan;
			const int tile_pan = pan + scenery_x - layer_x;
			const int normal = 2 * laynum + m_inthunt_border - tile_pan;
			const int flipped = -2 * laynum + 8 + m_inthunt_border - tile_pan;
			layer->tmap->set_scrolldx(normal, flipped);
			layer->wide_tmap->set_scrolldx(normal - 256, flipped - 256);
			scenery.set_scrolldx(normal, flipped);
			const bool rowscroll = BIT(m_pf_master_control[laynum], 6);
			scenery.set_scroll_rows(rowscroll ? 512 : 1);
			if (rowscroll)
			{
				const u16 *const scroll = m_vram_data + (0xf400 + 0x400 * laynum) / 2;
				for (int i = 0; i < 512; ++i)
					scenery.set_scrollx(i, scroll[i] + shake);
			}
			else
				scenery.set_scrollx(0, layer->control[2] + shake);
			scenery.set_scrolly(0, layer->control[0]);
			scenery.mark_all_dirty();
		}
	}
}

/*****************************************************************************/

void m92_state::m92_draw_background(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, bool panorama)
{
	if (cliprect.empty())
		return;
	for (int layer = 2; layer >= 1; --layer)
	{
		if (BIT(m_pf_master_control[layer], 4))
			continue;
		const int pan = panorama ? m_inthunt_scenery_pan[layer - 1] + (m_inthunt_viewport_tremor ? 0 : m_inthunt_shake) : 0;
		const int native_left = 80 + m_inthunt_border + (flip_screen() ? pan : -pan);
		const rectangle native(native_left, native_left + 319, cliprect.top(), cliprect.bottom());
		for (unsigned priority = 0; priority < 2; ++priority)
		{
			const u32 flags = priority ? TILEMAP_DRAW_LAYER0 : TILEMAP_DRAW_LAYER1;
			rectangle live = cliprect;
			if (panorama && !BIT(m_pf_master_control[layer], 2))
			{
				if (layer == 2 && m_inthunt_load_lava)
				{
					m_inthunt_scenery[layer - 1]->draw(screen, bitmap, cliprect, flags, priority);
					continue;
				}
				// Keep the original raster and palette effects across the
				// arcade viewport. Only fetch extra tiles for the wings.
				live &= native;
				const rectangle left(cliprect.left(), std::min(cliprect.right(), native.left() - 1), cliprect.top(), cliprect.bottom());
				const rectangle right(std::max(cliprect.left(), native.right() + 1), cliprect.right(), cliprect.top(), cliprect.bottom());
				if (!left.empty())
					m_inthunt_scenery[layer - 1]->draw(screen, bitmap, left, flags, priority);
				if (!right.empty())
					m_inthunt_scenery[layer - 1]->draw(screen, bitmap, right, flags, priority);
			}
			if (!live.empty())
			{
				m_pf_layer[layer].wide_tmap->draw(screen, bitmap, live, flags, priority);
				m_pf_layer[layer].tmap->draw(screen, bitmap, live, flags, priority);
			}
		}
	}
}

void m92_state::inthunt_load_artwork()
{
	emu_file file(machine().options().art_path(), OPEN_FLAG_READ);
	std::unordered_map<u32, u16> colors;

	const auto load = [&](const char *name, bitmap_ind16 &dest, int width, int height, bool foreground)
	{
		if (file.open(name))
			return false;
		bitmap_argb32 image;
		const auto error = util::png_read_bitmap(file, image);
		file.close();
		if (error || image.width() != width || image.height() != height)
		{
			osd_printf_warning("In The Hunt: invalid scenery artwork %s\n", name);
			return false;
		}

		bitmap_ind16 pens(width, height);
		for (int y = 0; y < height; ++y)
			for (int x = 0; x < width; ++x)
			{
				const rgb_t pixel = image.pix(y, x);
				u16 flags = 0;
				if (foreground)
				{
					if (!BIT(pixel.a(), 7))
					{
						pens.pix(y, x) = 0;
						continue;
					}
					// Alpha carries coverage, opacity, the shaft wall bit and the mixed
					// stage's original five terrain attribute bits.
					flags = INTHUNT_ART_PRESENT | (u16(pixel.a() & 31) << 8);
					if (BIT(pixel.a(), 5))
						flags |= INTHUNT_ART_SOLID;
					if (!BIT(pixel.a(), 6))
					{
						pens.pix(y, x) = flags;
						continue;
					}
					flags |= INTHUNT_ART_OPAQUE;
				}
				const u32 rgb = u32(pixel) & 0xffffff;
				const auto [entry, added] = colors.try_emplace(rgb, colors.size());
				if (added)
				{
					if (colors.size() > INTHUNT_ART_COLORS)
					{
						osd_printf_warning("In The Hunt: scenery artwork uses too many colors\n");
						return false;
					}
					m_palette->set_pen_color(INTHUNT_ART_PALETTE + entry->second, rgb_t(0xff000000 | rgb));
				}
				pens.pix(y, x) = flags | entry->second;
			}
		dest = std::move(pens);
		return true;
	};

	if (!load("inthunt/mixed-foreground.png", m_inthunt_mixed_front, 1520, 1776, true)
		|| !load("inthunt/mixed-background.png", m_inthunt_mixed_back, 240, 240, false))
	{
		m_inthunt_mixed_front.reset();
		m_inthunt_mixed_back.reset();
	}
	if (!load("inthunt/shaft-foreground.png", m_inthunt_shaft_front, 344, 3056, true)
		|| !load("inthunt/shaft-background.png", m_inthunt_shaft_back, 344, 1648, false))
	{
		m_inthunt_shaft_front.reset();
		m_inthunt_shaft_back.reset();
	}
}

int m92_state::inthunt_wing_column(int x)
{
	if (x < 0)
		return std::max(0, x + 120);
	if (x >= 320)
		return std::min(239, x - 200);
	return -1;
}

int m92_state::inthunt_shaft_column(int x)
{
	// The right strip includes the three mouths cut into the original rim.
	if (x >= 216)
		return std::min(343, x - 96);
	return inthunt_wing_column(x);
}

u16 m92_state::inthunt_shaft_pixel(int x, int row) const
{
	const int column = inthunt_shaft_column(x);
	if (!m_inthunt_shaft_front.valid() || column < 0 || row < 0 || row >= m_inthunt_shaft_front.height())
		return 0;
	return m_inthunt_shaft_front.pix(row, column);
}

u16 m92_state::inthunt_mixed_pixel(int x, int row) const
{
	const int column = x - 1480;
	if (!m_inthunt_mixed_front.valid() || m_pf_layer[2].control[2] != 820
		|| column < 0 || column >= m_inthunt_mixed_front.width() || row < 0 || row >= m_inthunt_mixed_front.height())
		return 0;
	return m_inthunt_mixed_front.pix(row, column);
}

void m92_state::inthunt_draw_scenery(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	const bool shaft = m_inthunt_map_stage == 4 && m_inthunt_shaft_front.valid();
	const bool mixed = false; // The cavern now uses its live resident tilemaps.
	if (!shaft && !mixed)
		return;

	address_space &program = m_maincpu->space(AS_PROGRAM);
	if (shaft && program.read_word(0xe0270) != 4)
		return;
	// The mixed-stage scenery starts after the stationary cavern backdrop loads.
	if (mixed && m_pf_layer[2].control[2] != 820)
		return;

	const int camera_x = s16(program.read_word(0xeb70a));
	const int camera_y = s16(program.read_word(0xeb70c));
	const int background_y = shaft ? 1408 + s16(m_pf_layer[2].control[0]) : 0;
	const int shift = m_inthunt_scenery_pan[0] + m_inthunt_shake;
	const bool flipped = flip_screen();
	const bool front_enabled = !BIT(m_pf_master_control[1], 4);
	const bool back_enabled = !BIT(m_pf_master_control[2], 4);
	const bitmap_ind16 &back = shaft ? m_inthunt_shaft_back : m_inthunt_mixed_back;

	for (int y = cliprect.top(); y <= cliprect.bottom(); ++y)
	{
		const int line = flipped ? 247 - y : y - 8;
		const int row = camera_y + line;
		const int back_row = background_y + line;
		if (back_row < 0 || back_row >= back.height())
			continue;

		for (int x = cliprect.left(); x <= cliprect.right(); ++x)
		{
			const int local = (flipped ? 399 + m_inthunt_border - x : x - 80 - m_inthunt_border) + shift;
			const int wing = shaft ? inthunt_shaft_column(local) : inthunt_wing_column(local);
			if (wing < 0)
				continue;

			const u16 sample = shaft ? inthunt_shaft_pixel(local, 2816 + row) : inthunt_mixed_pixel(camera_x + local, row);
			if (!(sample & INTHUNT_ART_PRESENT))
				continue;

			u8 &priority = screen.priority().pix(y, x);
			if (front_enabled && (sample & INTHUNT_ART_OPAQUE))
			{
				bitmap.pix(y, x) = INTHUNT_ART_PALETTE + (sample & (INTHUNT_ART_COLORS - 1));
				if (shaft)
					priority = (sample & INTHUNT_ART_SOLID) ? 1 : 0;
			}
			else
			{
				bitmap.pix(y, x) = back_enabled ? INTHUNT_ART_PALETTE + back.pix(back_row, wing) : 0;
				priority = 0;
			}
		}
	}
}

void m92_state::inthunt_draw_front_scenery(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	if (cliprect.empty())
		return;
	for (unsigned wide = 0; wide < 2; ++wide)
	{
		auto &front = *m_inthunt_tunnel_front[wide];
		const auto &native = *(wide ? m_pf_layer[0].wide_tmap : m_pf_layer[0].tmap);
		front.enable(native.enabled());
		front.set_flip(native.flip());
		const int offset = wide ? 256 : 0;
		front.set_scrolldx(m_inthunt_border - offset, 8 + m_inthunt_border - offset);
		front.set_scroll_rows(native.scroll_rows());
		for (unsigned row = 0; row < native.scroll_rows(); ++row)
			front.set_scrollx(row, native.scrollx(row));
		front.set_scrolly(0, native.scrolly());
		front.mark_all_dirty();
		front.draw(screen, bitmap, cliprect, TILEMAP_DRAW_LAYER1, 0);
		front.draw(screen, bitmap, cliprect, TILEMAP_DRAW_LAYER0, 1);
	}
}

void m92_state::m92_draw_tiles(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, bool panorama)
{
	if (cliprect.empty())
		return;
	if (m_inthunt_mirror_playfield)
	{
		// Copy exactly 54/120 pixels from each edge of the native scene.
		// Tremor is applied to the completed viewport after actors/HUD,
		// so it cannot expose a border at either original 4:3 join.
		const int left = 80 + m_inthunt_border;
		const rectangle center(left, left + 319, cliprect.top(), cliprect.bottom());
		m92_draw_background(screen, bitmap, cliprect & center);
		// PF0 also carries animated foreground water in this tunnel.
		// Composite its scenery before the reflection so its motion has
		// the same outer viewport boundary as both background planes.
		inthunt_draw_front_scenery(screen, bitmap, cliprect & center);
		bitmap_ind8 &priority = screen.priority();
		for (int y = cliprect.top(); y <= cliprect.bottom(); ++y)
			for (int x = cliprect.left(); x <= cliprect.right(); ++x)
				if (x < center.left() || x > center.right())
				{
					const int source = left + inthunt_reflect_tunnel_x(x - left);
					bitmap.pix(y, x) = bitmap.pix(y, source);
					priority.pix(y, x) = priority.pix(y, source);
				}
	}
	else
	{
		// In the final horizontal tunnel, expose the board's scrolling
		// tilemaps directly. Their ring continues naturally past 4:3;
		// neither a reflected wing nor a frozen camera belongs here.
		const bool native_tunnel = m_inthunt_border && inthunt_final_tunnel();
		m92_draw_background(screen, bitmap, cliprect, panorama && !native_tunnel);
		if (panorama && !native_tunnel)
			inthunt_draw_scenery(screen, bitmap, cliprect);
	}

	m92_draw_front(screen, bitmap, cliprect, panorama);
}

void m92_state::m92_draw_front(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, bool panorama)
{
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
	if (m_inthunt_border)
	{
		const int shake = m_inthunt_viewport_tremor ? 0 : flip_screen() ? m_inthunt_shake : -m_inthunt_shake;
		const int center = 80 + m_inthunt_border + shake;
		auto &front = m_pf_layer[0];
		// The opening briefing is on the front plane. Keep it and the
		// HUD centered while the stage scrolls in behind the text.
		const int front_pan = panorama ? std::min<int>(m_inthunt_pan, 0) : 0;
		if (front_pan)
		{
			const int shift = flip_screen() ? front_pan : -front_pan;
			front.tmap->set_scrolldx(m_inthunt_border - front_pan, 8 + m_inthunt_border - front_pan);
			front.wide_tmap->set_scrolldx(m_inthunt_border - 256 - front_pan, 8 + m_inthunt_border - 256 - front_pan);
			draw_front(cliprect & rectangle(center + shift, center + shift + 319, 8, 223));
			front.tmap->set_scrolldx(m_inthunt_border, 8 + m_inthunt_border);
			front.wide_tmap->set_scrolldx(m_inthunt_border - 256, 8 + m_inthunt_border - 256);
		}
		else
			draw_front(cliprect & rectangle(center, center + 319, 8, 223));
		draw_front(cliprect & rectangle(center, center + 319, 224, 247));

		if (panorama && m_inthunt_map_stage == 5)
		{
			// The horizontal tunnel's foreground water scrolls normally
			// through both wings; its HUD stays in the native frame.
			inthunt_draw_front_scenery(screen, bitmap, cliprect & rectangle(cliprect.left(), center - 1, 8, 247));
			inthunt_draw_front_scenery(screen, bitmap, cliprect & rectangle(center + 320, cliprect.right(), 8, 247));
		}

		// The harbour (also the first attract demo) puts its surface
		// foam on PF0, alongside the HUD. The native water actor updates
		// all 64 columns of rows 36-39, independently of the scenery.
		// Extend that band only; keep the briefing and HUD centred.
		if (panorama && m_inthunt_map_stage == 2 && (m_pf_master_control[0] & 0x54) == 0x40)
		{
			bool surface = false;
			for (int row = 36; row < 40 && !surface; ++row)
				for (int col = 0; col < 4; ++col)
				{
					const unsigned cell = front.vram_base + row * 128 + col * 2;
					if (m_vram_data[cell] && (m_vram_data[cell + 1] & 0x1ff) == 0x90)
						surface = true;
				}
			if (surface)
			{
				const int wave_left = center + (flip_screen() ? front_pan : -front_pan);
				if (front_pan)
				{
					front.tmap->set_scrolldx(m_inthunt_border - front_pan, 8 + m_inthunt_border - front_pan);
					front.wide_tmap->set_scrolldx(m_inthunt_border - 256 - front_pan, 8 + m_inthunt_border - 256 - front_pan);
				}
				int top = (36 * 8 - 128 - front.control[0]) & 511;
				if (flip_screen())
					top = (256 - top - 32) & 511;
				for (int y = top - 512; y <= cliprect.bottom(); y += 512)
				{
					draw_front(cliprect & rectangle(cliprect.left(), wave_left - 1, y, y + 31));
					draw_front(cliprect & rectangle(wave_left + 320, cliprect.right(), y, y + 31));
				}
				if (front_pan)
				{
					front.tmap->set_scrolldx(m_inthunt_border, 8 + m_inthunt_border);
					front.wide_tmap->set_scrolldx(m_inthunt_border - 256, 8 + m_inthunt_border - 256);
				}
			}
		}
	}
	else
		draw_front(cliprect);
}


void m92_state::inthunt_draw_title_waves(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect)
{
	const bool flipped = flip_screen();
	const rectangle &visible = screen.visible_area();
	const int full_scale_x = (visible.width() << 16) / 320;
	const int impact_x = visible.left() + visible.width() / 2;
	const auto project_x = [&](int x, int y)
	{
		// Widen the foreground sea, tapering to the original title-sized
		// impact area at the horizon. The title itself is not stretched.
		const int depth = std::clamp(flipped ? 95 - y : y - 160, 0, 87);
		const int scale_x = 0x10000 + (full_scale_x - 0x10000) * depth / 87;
		return impact_x + (((x - 240) * scale_x + 0x8000) >> 16);
	};

	for (int offs = 0; offs < 0x400; )
	{
		const u16 size = m_spriteram_buffer[offs];
		const u16 code = m_spriteram_buffer[offs + 1];
		const u16 attr = m_spriteram_buffer[offs + 2];
		const int x = (m_spriteram_buffer[offs + 3] - 16) & 0x1ff;
		offs += 4 << ((size >> 11) & 3);

		// Project the authored launch wakes across the wider sea. A single
		// increasing X transform keeps every wake travelling toward the
		// same central impact point where the title rises; reflected wing
		// copies would reverse that horizontal motion and diverge from it.
		if (code >= 0x5942 && code < 0x5b00 && ((attr & 0x7f) == 0x0d || (attr & 0x7f) == 0x0f))
		{
			const int cols = 1 << ((size >> 11) & 3);
			const int rows = 1 << ((size >> 9) & 3);
			const bool flipx = BIT(attr, 8), flipy = BIT(attr, 9);
			const int color = (attr & (BIT(m_videocontrol, 13) ? 0x7f : 0xff)) | (BIT(m_videocontrol, 15) ? 0x100 : 0);
			for (int col = 0; col < cols; ++col)
				for (int row = 0; row < rows; ++row)
				{
					const int tile = code + 8 * col + (flipy ? row : rows - 1 - row);
					const int sx = x + 16 * (flipx ? cols - 1 - col : col);
					const int sy = 368 - (size & 511) - row * 16;
					const int native_x = flipped ? 464 - sx : sx;
					const int draw_y = flipped ? 240 - sy : sy;
					for (int y = std::max(draw_y, cliprect.top()); y <= std::min(draw_y + 15, cliprect.bottom()); ++y)
					{
						const int draw_x = project_x(native_x, y);
						const unsigned width = project_x(native_x + 16, y) - draw_x;
						const rectangle line(cliprect.left(), cliprect.right(), y, y);
						m_gfxdecode->gfx(1)->zoom_transpen(bitmap, line, tile, color, flipx != flipped, flipy != flipped,
							draw_x, draw_y, width << 12, 0x10000, 0);
					}
				}
			continue;
		}
	}
}

void m92_state::inthunt_draw_backdrop(screen_device &screen, bitmap_ind16 &bitmap,
		const rectangle &cliprect, const rectangle &center, inthunt_backdrop backdrop)
{
	m92_draw_background(screen, bitmap, center);
	if (backdrop == inthunt_backdrop::CARD)
	{
		if (!BIT(m_videocontrol, 7))
			draw_sprites(screen, bitmap, center, sprite_pass::CARD_BACKGROUND);
		return;
	}
	if (backdrop == inthunt_backdrop::TITLE && !BIT(m_videocontrol, 7))
		draw_sprites(screen, bitmap, center, sprite_pass::TITLE_WATER);
	if (backdrop == inthunt_backdrop::ENDING)
	{
		// Extend scenery only. The authored ending actors and captions
		// retain their original coordinates in the centered 4:3 frame.
		inthunt_draw_front_scenery(screen, bitmap, center);
	}

	const int left = center.left();
	const int right = center.right();
	const bool flipped = flip_screen();
	bitmap_ind8 &priority = screen.priority();
	for (int y = center.top(); y <= center.bottom(); ++y)
	{
		address_space &program = m_maincpu->space(AS_PROGRAM);
		if (backdrop == inthunt_backdrop::ENDING && program.read_word(0xe0080) < 0x356e
			&& (flipped ? y < 96 : y >= 160))
			continue;
		// The water tilemap repeats every eight tiles. Sample an entire
		// period in screen phase, with the live gradient and wave effects.
		// Use the same water pass in the centre and wings, rather than
		// redrawing the native gradient over a differently sampled edge.
		const bool water = backdrop == inthunt_backdrop::TITLE && (flipped ? y < 96 : y >= 160);
		if (water)
		{
			// Keep the authored water beneath the logo intact. Sampling a
			// different centre strip introduced dark bands after a coin.
			for (int x = cliprect.left(); x < left; ++x)
			{
				const int source = left + ((x - left) & 63);
				bitmap.pix(y, x) = bitmap.pix(y, source);
				priority.pix(y, x) = priority.pix(y, source);
			}
			for (int x = right + 1; x <= cliprect.right(); ++x)
			{
				const int source = right - 63 + ((x - right - 1) & 63);
				bitmap.pix(y, x) = bitmap.pix(y, source);
				priority.pix(y, x) = priority.pix(y, source);
			}
		}
		else
		{
			for (int x = cliprect.left(); x < left; ++x)
			{
				bitmap.pix(y, x) = bitmap.pix(y, 2 * left - 1 - x);
				priority.pix(y, x) = priority.pix(y, 2 * left - 1 - x);
			}
			for (int x = right + 1; x <= cliprect.right(); ++x)
			{
				bitmap.pix(y, x) = bitmap.pix(y, 2 * right + 1 - x);
				priority.pix(y, x) = priority.pix(y, 2 * right + 1 - x);
			}
		}
	}

	if (backdrop == inthunt_backdrop::TITLE && !BIT(m_videocontrol, 7))
		inthunt_draw_title_waves(screen, bitmap, cliprect);

	// The title water is already complete; draw only its actors next.
	if (backdrop != inthunt_backdrop::TITLE)
	{
		bitmap.fill(0, center);
		screen.priority().fill(0, center);
	}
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

	const auto backdrop = inthunt_scene_backdrop();
	const bool shaft = backdrop == inthunt_backdrop::SHAFT;
	const auto [left, right] = (backdrop == inthunt_backdrop::NONE || shaft) ? inthunt_playfield_borders() : std::pair{ 0, 0 };
	const bool panoramic = left || right;
	std::tie(m_inthunt_match_edges[0], m_inthunt_match_edges[1]) = panoramic ? inthunt_edge_sides() : std::pair{ false, false };
	m_inthunt_pan = panoramic ? inthunt_camera_pan() : 0;
	m_inthunt_load_lava = false;
	m_inthunt_mirror_playfield = panoramic && inthunt_mirror_playfield();
	m_inthunt_viewport_tremor = panoramic && (m_inthunt_mirror_playfield || inthunt_final_tunnel());
	m_inthunt_shake = m_inthunt_viewport_tremor ? m_inthunt_tunnel_shake : 0;
	if (panoramic)
	{
		address_space &program = m_maincpu->space(AS_PROGRAM);
		const u16 camera = program.read_word(0xeb700);
		const u16 stage = program.read_word(0xe0084);
		m_inthunt_load_lava = stage == 3 && camera >= 0x02c0 && camera < 0x02c8;
	}
	if (m_inthunt_border)
	{
		if (panoramic)
			inthunt_prepare_scenery(m_maincpu->space(AS_PROGRAM).read_word(0xe0084));
		else if (backdrop != inthunt_backdrop::SHAFT)
			inthunt_prepare_scenery(-1);
	}
	m92_update_scroll_positions(panoramic, shaft);
	rectangle playfield = cliprect;
	if (m_inthunt_border && !panoramic)
		playfield &= rectangle(80 + m_inthunt_border, 399 + m_inthunt_border, 8, 247);

	if (!playfield.empty())
	{
		if (backdrop != inthunt_backdrop::NONE && backdrop != inthunt_backdrop::CARD && !shaft)
			inthunt_draw_backdrop(screen, bitmap, cliprect, playfield, backdrop);
		if (backdrop == inthunt_backdrop::TITLE)
			m92_draw_front(screen, bitmap, playfield, false);
		else
			m92_draw_tiles(screen, bitmap, playfield, panoramic);
		if (!BIT(m_videocontrol, 7))
			draw_sprites(screen, bitmap, playfield, backdrop == inthunt_backdrop::TITLE ? sprite_pass::TITLE_ACTORS
				: sprite_pass::ALL);
	}

	if (m_inthunt_viewport_tremor && m_inthunt_shake)
	{
		const int shift = flip_screen() ? m_inthunt_shake : -m_inthunt_shake;
		const rectangle area = cliprect & screen.visible_area();
		for (int y = area.top(); y <= area.bottom(); ++y)
		{
			const int begin = shift > 0 ? area.right() : area.left();
			const int end = shift > 0 ? area.left() - 1 : area.right() + 1;
			const int step = shift > 0 ? -1 : 1;
			for (int x = begin; x != end; x += step)
			{
				const int source = x - shift;
				const bool inside = source >= area.left() && source <= area.right();
				bitmap.pix(y, x) = inside ? bitmap.pix(y, source) : 0;
				screen.priority().pix(y, x) = inside ? screen.priority().pix(y, source) : 0;
			}
		}
	}

	return 0;
}
