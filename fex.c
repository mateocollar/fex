#include <stdint.h>
#define _DEFAULT_SOURCE
#include <dirent.h>
// #include <errno.h>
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

typedef struct file_info {
  char *name;
  long long size;
  int is_dir; // 0=directory,1=file
} file_info;

typedef struct dir_list {
  file_info *files;
  int count;
  int capacity;
} dir_list;

int compare_files(const void *a, const void *b) {
  const file_info *fa = (const file_info *)a;
  const file_info *fb = (const file_info *)b;

  if (strcmp(fa->name, "..") == 0)
    return -1;
  if (strcmp(fb->name, "..") == 0)
    return 1;

  if (!fa->is_dir && fb->is_dir)
    return -1;

  if (fa->is_dir && !fb->is_dir)
    return 1;

  return strcasecmp(fa->name, fb->name);
}

void fex_read_dir(const char *path, dir_list *dlist) {
  DIR *dir = opendir(path);
  if (dir == NULL) {
    perror("Error al abrir el directorio");
    return;
  }

  for (int i = 0; i < dlist->count; i++) {
    free(dlist->files[i].name);
  }

  dlist->count = 0;

  struct dirent *entry;

  while ((entry = readdir(dir)) != NULL) {
    if (strcmp(entry->d_name, ".") == 0) {
      continue;
    }

    if (dlist->count >= dlist->capacity) {
      int new_cap = dlist->capacity * 2;
      file_info *temp = realloc(dlist->files, new_cap * sizeof(file_info));
      if (temp == NULL) {
        perror("Error: no se pudo reasignar memoria para fex.");
        closedir(dir);
        return;
      }
      dlist->files = temp;
      dlist->capacity = new_cap;
    }

    file_info new_file = {0};

    new_file.name = strdup(entry->d_name);
    if (new_file.name == NULL) {
      perror("Error: No se pudo duplicar el nombre.");
      closedir(dir);
      return;
    }

    char full_path[4096];
    size_t path_len = strlen(path);
    if (path_len > 0 && path[path_len - 1] == '\\') {
      snprintf(full_path, sizeof(full_path), "%s%s", path, entry->d_name);
    } else {
      snprintf(full_path, sizeof(full_path), "%s\\%s", path, entry->d_name);
    }
    struct stat st;
    if (stat(full_path, &st) == 0) {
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
    } else {
      free(new_file.name);
      continue;
    }
  }

  closedir(dir);

  if (dlist->count > 0) {
    qsort(dlist->files, dlist->count, sizeof(file_info), compare_files);
  }
}

/* helper */

void normalize_path(char *path) {
  for (size_t i = 0; path[i] != '\0'; i++) {
    if (path[i] == '/')
      path[i] = '\\';
  }
}

void clamp_cursor(dir_list *dlist, int *cursor, int *offset, int visible) {
  if (dlist->count == 0) {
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

void format_size(long long bytes, char *out, size_t out_size) {
  const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
  double value = (double)bytes;
  int unit = 0;

  while (value >= 1024.0 && unit < 4) {
    value /= 1024.0;
    unit++;
  }

  if (unit == 0)
    snprintf(out, out_size, "%lld %s", bytes, units[unit]);
  else
    snprintf(out, out_size, "%.1f %s", value, units[unit]);
}

/* function dedicated to move between folders */

void go_back(char *path) {
  char *last_slash = strrchr(path, '\\');

  if (last_slash == NULL)
    return;

  if (last_slash == path + 2 && path[1] == ':') {
    path[3] = '\0';
    return;
  }

  *last_slash = '\0';
}

int main(int argc, char *argv[]) {
  char path[4096]; // before const char *path
  dir_list *dlist = malloc(sizeof(dir_list));
  dlist->count = 0;
  dlist->capacity = 20;
  dlist->files = malloc(dlist->capacity * sizeof(file_info));

  if (argc > 1) {
    snprintf(path, sizeof(path), "%s", argv[1]);
  } else {
    if (getcwd(path, sizeof(path)) == NULL) {
      perror("Error al obtener el directorio actual.");
      free(dlist->files);
      free(dlist);
      return 1;
    }
  }

  normalize_path(path);

  fex_read_dir(path, dlist);

  if (tb_init() > 0) {
    fprintf(stderr, "Error al inicializar termbox2\n");
    return 1;
  }

  int cursor = 0; // idx of *files in dir_list
  int offset = 0;
  int running = 1;

  while (running) {
    tb_clear();

    int visible = tb_height() - 2;
    if (visible < 1)
      visible = 1;

    int end = offset + visible;
    if (end > dlist->count)
      end = dlist->count;

    tb_printf(0, 0, TB_CYAN, TB_DEFAULT, "%s", path);
    for (int i = offset; i < end; i++) {
      int y = (i - offset) + 1;
      int is_dir = (dlist->files[i].is_dir == 0);

      uint32_t fg = is_dir ? TB_GREEN : TB_DEFAULT;
      uint32_t bg = TB_DEFAULT;

      if (i == cursor) {
        fg = TB_BLACK;
        bg = TB_WHITE;
        for (int x = 0; x < tb_width(); x++)
          tb_set_cell(x, y, ' ', fg, bg);
      }

      tb_printf(0, y, fg, bg, "%s%s", dlist->files[i].name, is_dir ? "/" : "");

      if (!is_dir) {
        char size_str[32];
        format_size(dlist->files[i].size, size_str, sizeof(size_str));

        int len = (int)strlen(size_str);
        tb_printf(tb_width() - len - 1, y, fg, bg, "%s", size_str);
      }
    }

    tb_printf(0, tb_height() - 1, TB_DEFAULT, TB_DEFAULT, "[%d/%d]",
              dlist->count ? cursor + 1 : 0, dlist->count);

    tb_present();

    struct tb_event ev;
    tb_poll_event(&ev);

    if (ev.type == TB_EVENT_KEY) {
      switch (ev.key) {
      case TB_KEY_ESC:
      case TB_KEY_CTRL_C:
        running = 0;
        break;

      case TB_KEY_ARROW_DOWN:
        if (cursor < dlist->count - 1) {
          cursor++;
          if (cursor >= offset + visible) {
            offset = cursor - visible + 1;
          }
        }
        break;

      case TB_KEY_ARROW_UP:
        if (cursor > 0) {
          cursor--;
          if (cursor < offset) {
            offset = cursor;
          }
        }
        break;

      case TB_KEY_TAB:
      case TB_KEY_ENTER:

        if (dlist->files[cursor].is_dir ==
            0) { // in the struct we defined: 0=directory,1=file
          const char *name = dlist->files[cursor].name;

          if (strcmp(name, "..") == 0) {
            go_back(path);
          } else {
            size_t path_len = strlen(path);
            snprintf(path + path_len, sizeof(path) - path_len, "\\%s", name);
          }
          fex_read_dir(path, dlist);
          clamp_cursor(dlist, &cursor, &offset, visible);
        }
        break;

      // RIGHT = DAUGHTER
      case TB_KEY_ARROW_RIGHT:
        if (strcmp(dlist->files[cursor].name, "..") == 0)
          break;

        if (dlist->files[cursor].is_dir == 0) {
          const char *name = dlist->files[cursor].name;

          size_t path_len = strlen(path);
          snprintf(path + path_len, sizeof(path) - path_len, "\\%s", name);
          fex_read_dir(path, dlist);
          clamp_cursor(dlist, &cursor, &offset, visible);
        }

        break;

      // LEFT  = FATHER
      case TB_KEY_ARROW_LEFT:

        go_back(path);
        fex_read_dir(path, dlist);
        clamp_cursor(dlist, &cursor, &offset, visible);
        break;
      }
    }
  } // end while

  tb_shutdown();

  free(dlist->files);
  free(dlist);
  return 0;
}
