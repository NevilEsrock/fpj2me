/* PC preview of the GUI screens: writes PPM files. Not part of the phone build. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gui_ui.h"
static uint16_t fbuf[320 * 320]; static int W = 240, H = 320;
static void save(const char *name) {
	char p[200]; FILE *f; snprintf(p, sizeof p, "/tmp/gui_shots/%s.ppm", name); f = fopen(p, "wb"); fprintf(f, "P6\n%d %d\n255\n", W, H);
	for (int i = 0; i < W * H; i++) { unsigned c = fbuf[i]; fputc((c >> 11) * 255 / 31, f); fputc(((c >> 5) & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f); }
	fclose(f);
}
static uint16_t icons[6][48 * 48];
static void mk_icon(int k, uint32_t a, uint32_t b) {      /* demo pictures */
	for (int y = 0; y < 48; y++) for (int x = 0; x < 48; x++) {
		uint32_t c = gd_mix(a, b, (x + y) * 255 / 94); int dx = x - 24, dy = y - 24;
		if (k % 3 == 0 && dx * dx + dy * dy < 150) c = 0xffffff;
		if (k % 3 == 1 && abs(dx) + abs(dy) < 14) c = 0xffe066;
		if (k % 3 == 2 && x > 14 && x < 34 && y > 10 && y < 38) c = 0x1b2b44;
		icons[k][y * 48 + x] = (uint16_t)((((c >> 19) & 31) << 11) | (((c >> 10) & 63) << 5) | ((c >> 3) & 31));
	}
}
static ui_item items[14];
static void mk(int i, const char *n, const char *sub, const char *v, int proper, int icon, uint32_t tint) {
	memset(&items[i], 0, sizeof items[i]); snprintf(items[i].name, 48, "%s", n); snprintf(items[i].sub, 56, "%s", sub); snprintf(items[i].ver, 12, "%s", v);
	items[i].proper = proper; items[i].tint = tint; if (icon >= 0) { items[i].icon = icons[icon]; items[i].iw = items[i].ih = 48; }
}
int main(int argc, char **argv) {
	gd_t g; ui_theme t; int n = 12;
	if (argc > 2) { W = atoi(argv[1]); H = atoi(argv[2]); }
	if (argc > 3) ui_set_theme(atoi(argv[3]));
	system("mkdir -p /tmp/gui_shots");
	mk_icon(0, 0x2f7de1, 0x7a3fe0); mk_icon(1, 0xe0662f, 0xe0b52f); mk_icon(2, 0x2fa86a, 0x1f6f9a); mk_icon(3, 0xc0392b, 0x6c1d45); mk_icon(4, 0x16a085, 0x2c3e50); mk_icon(5, 0xf39c12, 0xd35400);
	mk(0, "Space Raiders 3D", "space_raiders_240x320.jar", "1.0.4", 1, 0, 0);
	mk(1, "Racing Fever", "racing_fever.jar", "2.1", 1, 1, 0);
	mk(2, "Puzzle Quest Mobile", "pq_mobile_nokia.jar", "1.2.0", 1, 2, 0);
	mk(3, "Tower Defense Classic", "td_classic.jar", "1.0", 1, 3, 0);
	mk(4, "Bounce Tales", "bounce_s40.jar", "1.5", 1, 4, 0);
	mk(5, "Brick Breaker", "brick_breaker.jar", "3.0.1", 1, 5, 0);
	mk(6, "Brick Breaker", "brick_breaker_hd.jar", "3.0.1", 1, 5, 0);
	mk(7, "Snake Deluxe", "snake_dlx.jar", "1.1", 1, -1, 0x2fa86a);
	mk(8, "Football Manager Lite", "fml_2009.jar", "9.0", 1, -1, 0xc0392b);
	mk(9, "unknown_game_a", "", "", 0, -1, 0x4a5268);
	mk(10, "old_midlet", "", "", 0, -1, 0x4a5268);
	mk(11, "test3", "", "", 0, -1, 0x4a5268);
	gd_init(&g, fbuf, W, H); ui_theme_init(&t, W, H, 0, 0);
	/* 1 list view */
	ui_clear(&g); ui_header(&g, &t, "FPJVM", "12 midlets"); ui_list(&g, &t, items, n, 1, 0, 1); ui_softbar(&g, &t, "Menu", "Run", "Exit"); save("01_list");
	/* list, scrolled to the partial entries */
	ui_clear(&g); ui_header(&g, &t, "FPJVM", "12 midlets"); ui_list(&g, &t, items, n, 10, 6, 1); ui_softbar(&g, &t, "Menu", "Run", "Exit"); save("02_list_end");
	/* 2 grid view */
	ui_clear(&g); ui_header(&g, &t, "FPJVM", "12 midlets"); ui_grid(&g, &t, items, n, 4, 0, W >= 200 ? 3 : 2, W >= 200 ? 3 : 2); ui_softbar(&g, &t, "Menu", "Run", "Exit"); save("03_grid");
	/* 3 folder view */
	ui_clear(&g); ui_header(&g, &t, "FPJVM  folders", "12"); ui_plain_list(&g, &t, items, n, 2, 0); ui_softbar(&g, &t, "Menu", "Run", "Exit"); save("04_folder");
	{ /* 4 main menu */
		const char *e[] = { "New MIDlet", "Refresh Contents", "Configurations", "View type", "System Stats" };
		ui_clear(&g); ui_header(&g, &t, "FPJVM", "12 midlets"); ui_list(&g, &t, items, n, 1, 0, 1); ui_softbar(&g, &t, "Menu", "Run", "Exit");
		ui_popup(&g, &t, "Menu", e, NULL, 5, 2); ui_softbar(&g, &t, "Select", NULL, "Back"); save("05_menu");
	}
	{ /* 5 content menu */
		const char *e[] = { "Run", "Delete", "MIDlet config", "Properties", "Refresh MIDlet data" };
		ui_clear(&g); ui_header(&g, &t, "FPJVM", "12 midlets"); ui_list(&g, &t, items, n, 1, 0, 1); ui_softbar(&g, &t, "Menu", "Run", "Exit");
		ui_popup(&g, &t, "Racing Fever", e, NULL, 5, 0); save("06_content_menu");
	}
	{ /* 6 confirm */
		const char *b[] = { "Run", "Configure and Run", "Cancel" };
		ui_clear(&g); ui_header(&g, &t, "New MIDlet", NULL); ui_list(&g, &t, items, n, 1, 0, 1);
		ui_dialog(&g, &t, "racing_fever.jar", "Start this MIDlet now?", b, 3, 1); save("07_confirm");
	}
	{ /* 7 delete confirm */
		const char *b[] = { "Delete", "Cancel" };
		ui_clear(&g); ui_header(&g, &t, "FPJVM", "12 midlets"); ui_list(&g, &t, items, n, 1, 0, 1);
		ui_dialog(&g, &t, "Delete", "Delete the data folder of Racing Fever? Its saved games are deleted too.", b, 2, 1); save("08_delete");
	}
	{ /* 8 midlet config */
		ui_row r[] = { { "Add config", "", 2 }, { "midlet_resolution", "176x208", 0 }, { "scale", "integer", 0 }, { "m3g_res_div", "2", 0 }, { "diagonal_keys", "1", 1 }, { "draw_direction", "90", 0 } };
		ui_clear(&g); ui_header(&g, &t, "MIDlet config", "Racing Fever"); ui_rows(&g, &t, r, 6, 3, 0); ui_softbar(&g, &t, "Save", "Edit", "Back"); save("09_midlet_cfg");
	}
	{ /* 9 settings GUI */
		ui_row r[] = { { "View type", "Grid view", 0 }, { "Grid columns", "3", 0 }, { "Grid rows", "3", 0 }, { "Keep GUI in memory", "1", 1 }, { "Sort by name", "1", 1 }, { "Show jar name", "1", 1 } };
		ui_clear(&g); ui_header(&g, &t, "GUI settings", NULL); ui_rows(&g, &t, r, 6, 0, 0); ui_softbar(&g, &t, "Change", NULL, "Back"); save("10_settings");
	}
	{ /* 10 properties */
		ui_row r[] = { { "Name", "Racing Fever", 0 }, { "Vendor", "Example Games", 0 }, { "Version", "2.1", 0 }, { "Jar", "/games/java/racing_fever.jar", 0 }, { "MIDlet-1", "Racing Fever, /icon.png, com.example.Race", 0 } };
		ui_clear(&g); ui_header(&g, &t, "Properties", NULL); ui_props(&g, &t, r, 5, 0); ui_softbar(&g, &t, NULL, NULL, "Back"); save("11_properties");
	}
	return 0;
}
