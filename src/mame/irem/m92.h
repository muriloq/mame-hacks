// license:BSD-3-Clause
// copyright-holders:Bryan McPhail
/*************************************************************************

    Irem M92 hardware

*************************************************************************/
#ifndef MAME_IREM_M92_H
#define MAME_IREM_M92_H

#pragma once

#include "cpu/nec/v25.h"
#include "machine/pic8259.h"
#include "machine/timer.h"
#include "sound/okim6295.h"

#include "emupal.h"
#include "screen.h"
#include "tilemap.h"

#include <map>


class m92_state : public driver_device
{
public:
	m92_state(const machine_config &mconfig, device_type type, const char *tag) :
		driver_device(mconfig, type, tag),
		m_paletteram(*this, "paletteram", 0x2000, ENDIANNESS_LITTLE),
		m_spriteram(*this, "spriteram", 0x1000, ENDIANNESS_LITTLE),
		m_spriteram_buffer(*this, "spriteram_buffer", 0x800, ENDIANNESS_LITTLE),
		m_vram_data(*this, "vram_data"),
		m_dmacontrol(*this, "dmacontrol"),
		m_maincpu(*this, "maincpu"),
		m_soundcpu(*this, "soundcpu"),
		m_gfxdecode(*this, "gfxdecode"),
		m_screen(*this, "screen"),
		m_palette(*this, "palette"),
		m_upd71059c(*this, "upd71059c"),
		m_mainbank(*this, "mainbank"),
		m_dsw(*this, "DSW"),
		m_inthunt_format(*this, "INTHUNT_FORMAT"),
		m_inthunt_players(*this, "P1_P2")
	{ }

	void m92(machine_config &config) ATTR_COLD;
	void m92_banked(machine_config &config) ATTR_COLD;
	void inthunt(machine_config &config) ATTR_COLD;
	void inthunt_world(machine_config &config) ATTR_COLD;
	void lethalth(machine_config &config) ATTR_COLD;
	void hook(machine_config &config) ATTR_COLD;
	void psoldier(machine_config &config) ATTR_COLD;
	void rtypeleo(machine_config &config) ATTR_COLD;
	void gunforc2(machine_config &config) ATTR_COLD;
	void geostorma(machine_config &config) ATTR_COLD;
	void bmaster(machine_config &config) ATTR_COLD;
	void nbbatman(machine_config &config) ATTR_COLD;
	void uccops(machine_config &config) ATTR_COLD;
	void dsoccr94j(machine_config &config) ATTR_COLD;
	void gunforce(machine_config &config) ATTR_COLD;
	void majtitl2(machine_config &config) ATTR_COLD;
	void majtitl2a(machine_config &config) ATTR_COLD;
	void mysticri(machine_config &config) ATTR_COLD;
	void leaguemna(machine_config &config) ATTR_COLD;

	void init_bank() ATTR_COLD;

	int dma_busy_r() { return m_dma_busy; }

protected:
	struct M92_pf_layer_info
	{
		tilemap_t *tmap = nullptr;
		tilemap_t *wide_tmap = nullptr;
		u16 vram_base = 0;
		u16 control[4]{};
	};

	virtual void video_start() override ATTR_COLD;
	virtual void machine_reset() override ATTR_COLD;

	memory_share_creator<u16> m_paletteram;
	memory_share_creator<u16> m_spriteram;
	memory_share_creator<u16> m_spriteram_buffer;
	required_shared_ptr<u16> m_vram_data;
	required_shared_ptr<u16> m_dmacontrol;
	required_device<cpu_device> m_maincpu;
	optional_device<v35_device> m_soundcpu;
	required_device<gfxdecode_device> m_gfxdecode;
	required_device<screen_device> m_screen;
	required_device<palette_device> m_palette;
	required_device<pic8259_device> m_upd71059c;

	optional_memory_bank m_mainbank;
	required_ioport m_dsw;
	optional_ioport m_inthunt_format;
	optional_ioport m_inthunt_players;
	u16 m_inthunt_fire_held = 0;
	u64 m_inthunt_fire_started[4]{};
	u16 inthunt_players_r();

	int m_inthunt_border = 0;
	bool m_inthunt_world_rom = false;
	static constexpr int INTHUNT_HISTORY_COLUMNS = 32;
	static constexpr int INTHUNT_BLOCK_SIZE = 4; // Four 8-pixel hardware tiles per edge.
	static constexpr int INTHUNT_EDGE_BLOCKS = 8;
	enum inthunt_edge : unsigned { TOP, BOTTOM, LEFT_EDGE, RIGHT_EDGE };
	struct inthunt_edge_block
	{
		std::pair<u16, u16> cells[INTHUNT_BLOCK_SIZE][INTHUNT_BLOCK_SIZE]{};
		u32 edges[4][INTHUNT_BLOCK_SIZE]{};
		u64 graphic = 0;
		u8 black_cells = 0;
	};
	struct inthunt_edge_cache
	{
		u64 frame = 0;
		int first = 0, last = 0;
		int rows = 0;
		u16 vram_base = 0;
		inthunt_edge_block blocks[64 / INTHUNT_BLOCK_SIZE][2][INTHUNT_EDGE_BLOCKS]{};
	};
	bool m_inthunt_match_edges[2]{};
	bool m_inthunt_load_lava = false;
	inthunt_edge_cache m_inthunt_edges[2];
	static constexpr int INTHUNT_FINAL_CAMERA_X = 0x0fe0;
	tilemap_t *m_inthunt_scenery[2]{};
	tilemap_t *m_inthunt_tunnel_front[2]{};
	s32 m_inthunt_map_stage = -1;
	s32 m_inthunt_stream_column[2]{};
	s32 m_inthunt_scenery_camera[2]{};
	s32 m_inthunt_scenery_pan[2]{};
	s16 m_inthunt_pan = 0;
	s16 m_inthunt_shake = 0;
	s16 m_inthunt_tunnel_shake = 0;
	bool m_inthunt_mirror_playfield = false;
	bool m_inthunt_viewport_tremor = false;
	u16 m_inthunt_stream_source[2]{};
	u16 m_inthunt_stream_stride[2]{};
	u8 m_inthunt_stream_row[2]{};
	s32 m_inthunt_history_column[2][INTHUNT_HISTORY_COLUMNS]{};
	u16 m_inthunt_history[2][INTHUNT_HISTORY_COLUMNS][64][2]{};
	static constexpr u16 INTHUNT_ART_PALETTE = 0x2000;
	static constexpr u16 INTHUNT_ART_COLORS = 256;
	static constexpr u16 INTHUNT_ART_PRESENT = 0x8000;
	static constexpr u16 INTHUNT_ART_OPAQUE = 0x4000;
	static constexpr u16 INTHUNT_ART_SOLID = 0x2000;
	bitmap_ind16 m_inthunt_mixed_front, m_inthunt_mixed_back;
	bitmap_ind16 m_inthunt_shaft_front, m_inthunt_shaft_back;
	void inthunt_load_artwork();
	static int inthunt_wing_column(int x);
	static int inthunt_shaft_column(int x);
	u16 inthunt_shaft_pixel(int x, int row) const;
	u16 inthunt_mixed_pixel(int x, int row) const;
	void inthunt_draw_front_scenery(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect);
	void inthunt_draw_scenery(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect);
	void inthunt_configure_view();
	bool inthunt_show_playfield();
	enum class inthunt_backdrop { NONE, TITLE, RANKING, CARD, SHAFT, ENDING };
	inthunt_backdrop inthunt_scene_backdrop();
	void inthunt_prepare_scenery(int stage);
	void inthunt_record_strip();
	int inthunt_camera_pan() const;
	std::pair<u16, u16> inthunt_scenery_tile(unsigned layer, int row, int column, int camera, bool match_edges);
	std::pair<u16, u16> inthunt_rom_tile(unsigned source, unsigned row, unsigned column) const;
	std::pair<u16, u16> inthunt_matching_tile(unsigned layer, int row, int column, int first, int last);
	std::pair<bool, bool> inthunt_edge_sides();
	bool inthunt_final_arena() const;
	bool inthunt_final_tunnel() const;
	bool inthunt_mirror_playfield() const;
	static int inthunt_reflect_tunnel_x(int x);
	u16 inthunt_wave_frame(unsigned layer, int row, int column, u16 code);
	void inthunt_cache_wave_frames();
	std::map<std::array<u16, 16>, u16> m_inthunt_wave_blocks[2];
	s32 m_inthunt_terrain_column = 0;
	s32 m_inthunt_terrain_row = 0;
	u16 m_inthunt_terrain_actor = 0;
	std::pair<int, int> inthunt_playfield_borders();
	void inthunt_install_limits();

	emu_timer *m_dma_timer = nullptr;
	s32 m_raster_irq_position = -1;
	u16 m_videocontrol = 0;
	u8 m_dma_busy = 0;
	M92_pf_layer_info m_pf_layer[3];
	u16 m_pf_master_control[4]{};
	std::vector<u16> m_paletteram_buffer;

	void coincounter_w(u8 data);
	void bankswitch_w(u8 data);
	void sound_reset_w(u16 data);
	void sprite_dma(int amount);
	void dmacontrol_w(offs_t offset, u16 data, u16 mem_mask = ~0);
	void videocontrol_w(offs_t offset, u16 data, u16 mem_mask = ~0);
	u16 spriteram_r(offs_t offset);
	void spriteram_w(offs_t offset, u16 data, u16 mem_mask = ~0);
	u16 paletteram_r(offs_t offset);
	void paletteram_w(offs_t offset, u16 data, u16 mem_mask = ~0);
	void vram_w(offs_t offset, u16 data, u16 mem_mask = ~0);
	template<int Layer> void pf_control_w(offs_t offset, u16 data, u16 mem_mask = ~0);
	void master_control_w(offs_t offset, u16 data, u16 mem_mask = ~0);
	TILE_GET_INFO_MEMBER(get_pf_tile_info);
	u32 screen_update_m92(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect);
	TIMER_DEVICE_CALLBACK_MEMBER(scanline_interrupt);
	enum class sprite_pass { ALL, TITLE_WATER, TITLE_ACTORS, CARD_BACKGROUND, CARD_ACTORS };
	virtual void draw_sprites(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, sprite_pass pass = sprite_pass::ALL);
	void m92_update_scroll_positions(bool panorama = false, bool shaft = false);
	void m92_draw_background(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, bool panorama = false);
	void m92_draw_front(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, bool panorama);
	void inthunt_draw_title_waves(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect);
	void inthunt_draw_backdrop(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, const rectangle &center, inthunt_backdrop backdrop);
	void m92_draw_tiles(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, bool panorama = false);

	void lethalth_map(address_map &map) ATTR_COLD;
	void m92_map(address_map &map) ATTR_COLD;
	void m92_banked_map(address_map &map) ATTR_COLD;
	void m92_banked_portmap(address_map &map) ATTR_COLD;
	void m92_base_map(address_map &map) ATTR_COLD;
	void m92_portmap(address_map &map) ATTR_COLD;
	void inthunt_world_portmap(address_map &map) ATTR_COLD;
	void majtitl2_map(address_map &map) ATTR_COLD;
	void sound_map(address_map &map) ATTR_COLD;

	TIMER_CALLBACK_MEMBER(dma_done);
};


// Peter Pan (bootleg of Hook, OKI sound, different sprite hardware)
class ppan_state : public m92_state
{
public:
	ppan_state(const machine_config &mconfig, device_type type, const char *tag) :
		m92_state(mconfig, type, tag),
		m_oki(*this, "oki")
	{ }

	void ppan(machine_config &config) ATTR_COLD;

protected:
	virtual void video_start() override ATTR_COLD;

	virtual void draw_sprites(screen_device &screen, bitmap_ind16 &bitmap, const rectangle &cliprect, sprite_pass pass) override;

private:
	required_device<okim6295_device> m_oki;

	void ppan_map(address_map &map) ATTR_COLD;
	void ppan_portmap(address_map &map) ATTR_COLD;
};


// Ninja Baseball Bat Man II (bootleg, very different hardware)
class nbb2b_state : public m92_state
{
public:
	nbb2b_state(const machine_config &mconfig, device_type type, const char *tag) :
		m92_state(mconfig, type, tag)
	{ }

	void nbbatman2bl(machine_config &config) ATTR_COLD;

private:
	void nbbatman2bl_map(address_map &map) ATTR_COLD;
};

#endif // MAME_IREM_M92_H
