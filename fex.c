// SPDX-License-Identifier: GPL-2.0

#include <stddef.h>
#include <stdint.h>

#define _DEFAULT_SOURCE
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define TB_IMPL
#define TB_WINDOWS
#include "termbox2_win.h"

struct file_info {
	char		*name;
	long long	 size;
	int		 is_dir;	/* 0 = directory, 1 = file */
};

struct dir_list {
	struct file_info *files;
	int		 count;
	int		 capacity;
};

static int compare_files(const void *a, const void *b)
{
	const struct file_info *fa = a;
	const struct file_info *fb = b;

	if (!strcmp(fa->name, ".."))
		return -1;

	if (!strcmp(fb->name, ".."))
		return 1;

	if (!fa->is_dir && fb->is_dir)
		return -1;

	if (fa->is_dir && !fb->is_dir)
		return 1;

	return strcasecmp(fa->name, fb->name);
}

static void fex_read_dir(const char *path, struct dir_list *dlist)
{
	DIR *dir;
	struct dirent *entry;
	int i;

	dir = opendir(path);
	if (!dir) {
		perror("Error al abrir el directorio");
		return;
	}

	for (i = 0; i < dlist->count; i++)
		free(dlist->files[i].name);

	dlist->count = 0;

	while ((entry = readdir(dir)) != NULL) {
		struct file_info new_file = { 0 };
		struct stat st;
		char full_path[PATH_MAX];
		size_t path_len;
		int new_capacity;
		struct file_info *tmp;

		if (!strcmp(entry->d_name, "."))
			continue;

		if (dlist->count >= dlist->capacity) {
			new_capacity = dlist->capacity * 2;

			tmp = realloc(dlist->files,
				      new_capacity * sizeof(*tmp));
			if (!tmp) {
				perror("Error: no se pudo reasignar memoria para fex");
				closedir(dir);
				return;
			}

			dlist->files = tmp;
			dlist->capacity = new_capacity;
		}

		new_file.name = strdup(entry->d_name);
		if (!new_file.name) {
			perror("Error: No se pudo duplicar el nombre");
			closedir(dir);
			return;
		}

		path_len = strlen(path);

		if (path_len && path[path_len - 1] == '\\')
			snprintf(full_path, sizeof(full_path), "%s%s",
				 path, entry->d_name);
		else
			snprintf(full_path, sizeof(full_path), "%s\\%s",
				 path, entry->d_name);

		if (stat(full_path, &st) < 0) {
			free(new_file.name);
			continue;
		}

		if (S_ISDIR(st.st_mode)) {
			new_file.is_dir = 0;
			new_file.size = -1;
		} else if (S_ISREG(st.st_mode)) {
			new_file.is_dir = 1;
			new_file.size = st.st_size;
		} else {
			new_file.is_dir = 1;
			new_file.size = 0;
		}

		dlist->files[dlist->count++] = new_file;
	}

	closedir(dir);

	if (dlist->count > 0)
		qsort(dlist->files, dlist->count, sizeof(*dlist->files),
		      compare_files);
}

static void normalize_path(char *path)
{
	size_t i;

	for (i = 0; path[i] != '\0'; i++) {
		if (path[i] == '/')
			path[i] = '\\';
	}
}

static void clamp_cursor(struct dir_list *dlist, int *cursor, int *offset,
			 int visible)
{
	if (!dlist->count) {
		*cursor = 0;
		*offset = 0;
		return;
	}

	if (*cursor >= dlist->count)
		*cursor = dlist->count - 1;

	if (*cursor < *offset)
		*offset = *cursor;

	if (*cursor >= *offset + visible)
		*offset = *cursor - visible + 1;

	if (*offset < 0)
		*offset = 0;
}

static void format_size(long long bytes, char *out, size_t out_size)
{
	static const char *units[] = {
		"B", "KiB", "MiB", "GiB", "TiB"
	};
	double value = bytes;
	int unit = 0;

	while (value >= 1024.0 && unit < 4) {
		value /= 1024.0;
		unit++;
	}

	if (!unit)
		snprintf(out, out_size, "%lld %s", bytes, units[unit]);
	else
		snprintf(out, out_size, "%.1f %s", value, units[unit]);
}

static void go_back(char *path)
{
	char *last_slash;

	last_slash = strrchr(path, '\\');
	if (!last_slash)
		return;

	if (last_slash == path + 2 && path[1] == ':') {
		path[3] = '\0';
		return;
	}

	*last_slash = '\0';
}

static void enter_directory(char *path, const char *name,
			    struct dir_list *dlist, int *cursor, int *offset,
			    int visible)
{
	size_t path_len;

	if (!strcmp(name, "..")) {
		go_back(path);
	} else {
		path_len = strlen(path);
		snprintf(path + path_len, sizeof(path) - path_len, "\\%s",
			 name);
	}

	fex_read_dir(path, dlist);
	clamp_cursor(dlist, cursor, offset, visible);
}

int main(int argc, char *argv[])
{
	struct dir_list *dlist;
	char path[PATH_MAX];
	struct tb_event ev;
	int cursor = 0;
	int offset = 0;
	int running = 1;
	int visible;
	int end;
	int i;

	dlist = malloc(sizeof(*dlist));
	if (!dlist) {
		perror("Error: no se pudo asignar memoria para fex");
		return 1;
	}

	dlist->count = 0;
	dlist->capacity = 20;

	dlist->files = malloc(dlist->capacity * sizeof(*dlist->files));
	if (!dlist->files) {
		perror("Error: no se pudo asignar memoria para fex");
		free(dlist);
		return 1;
	}

	if (argc > 1) {
		snprintf(path, sizeof(path), "%s", argv[1]);
	} else {
		if (!getcwd(path, sizeof(path))) {
			perror("Error al obtener el directorio actual");
			free(dlist->files);
			free(dlist);
			return 1;
		}
	}

	normalize_path(path);
	fex_read_dir(path, dlist);

	if (tb_init() > 0) {
		fprintf(stderr, "Error al inicializar termbox2\n");
		free(dlist->files);
		free(dlist);
		return 1;
	}

	while (running) {
		uint32_t fg;
		uint32_t bg;

		tb_clear();

		visible = tb_height() - 3;
		if (visible < 1)
			visible = 1;

		end = offset + visible;
		if (end > dlist->count)
			end = dlist->count;

		tb_printf(0, 0, TB_CYAN, TB_DEFAULT, "%s", path);

		for (i = offset; i < end; i++) {
			int y = i - offset + 1;
			int is_dir = dlist->files[i].is_dir == 0;

			fg = is_dir ? TB_GREEN : TB_DEFAULT;
			bg = TB_DEFAULT;

			if (i == cursor) {
				int x;

				fg = TB_BLACK;
				bg = TB_WHITE;

				for (x = 0; x < tb_width(); x++)
					tb_set_cell(x, y, ' ', fg, bg);
			}

			tb_printf(0, y, fg, bg, "%s%s",
				  dlist->files[i].name, is_dir ? "/" : "");

			if (!is_dir) {
				char size_str[32];
				int len;

				format_size(dlist->files[i].size, size_str,
					    sizeof(size_str));

				len = strlen(size_str);
				tb_printf(tb_width() - len - 1, y, fg, bg,
					  "%s", size_str);
			}
		}

		tb_printf(0, tb_height() - 2, TB_DEFAULT, TB_DEFAULT,
			  "[%d/%d]",
			  dlist->count ? cursor + 1 : 0, dlist->count);

		tb_present();
		tb_poll_event(&ev);

		if (ev.type != TB_EVENT_KEY)
			continue;

		switch (ev.key) {
		case TB_KEY_ESC:
		case TB_KEY_CTRL_C:
			running = 0;
			break;

		case TB_KEY_ARROW_DOWN:
			if (cursor < dlist->count - 1) {
				cursor++;

				if (cursor >= offset + visible)
					offset = cursor - visible + 1;
			}
			break;

		case TB_KEY_ARROW_UP:
			if (cursor > 0) {
				cursor--;

				if (cursor < offset)
					offset = cursor;
			}
			break;

		case TB_KEY_TAB:
		case TB_KEY_ENTER:
			if (dlist->files[cursor].is_dir == 0)
				enter_directory(path,
						dlist->files[cursor].name,
						dlist, &cursor, &offset,
						visible);
			break;

		case TB_KEY_ARROW_RIGHT:
			if (!strcmp(dlist->files[cursor].name, ".."))
				break;

			if (dlist->files[cursor].is_dir == 0)
				enter_directory(path,
						dlist->files[cursor].name,
						dlist, &cursor, &offset,
						visible);
			break;

		case TB_KEY_ARROW_LEFT:
			go_back(path);
			fex_read_dir(path, dlist);
			clamp_cursor(dlist, &cursor, &offset, visible);
			break;
		}
	}

	tb_shutdown();

	for (i = 0; i < dlist->count; i++)
		free(dlist->files[i].name);

	free(dlist->files);
	free(dlist);

	return 0;
}
