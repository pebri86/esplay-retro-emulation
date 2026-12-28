#include "sdcard.h"
#include "driver/sdmmc_host.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static bool isOpen = false;
static sdmmc_card_t *card = NULL;
static char *mounted_path = NULL;
static const char *TAG = "hal-sdcard";

static int strcicmp(const char *a, const char *b) {
  for (;; a++, b++) {
    int d = tolower((unsigned char)*a) - tolower((unsigned char)*b);
    if (d != 0 || !*a)
      return d;
  }
}

static int file_compare(const void *a, const void *b) {
  const char *sa = *(char *const *)a;
  const char *sb = *(char *const *)b;
  return strcicmp(sa, sb);
}

esp_err_t sdcard_open(const char *base_path) {
  if (isOpen)
    return ESP_OK;
  if (!base_path || base_path[0] == '\0')
    return ESP_ERR_INVALID_ARG;

  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.flags = SDMMC_HOST_FLAG_1BIT;

  sdmmc_slot_config_t slot_config = SDMMC_SLOT_CONFIG_DEFAULT();
  slot_config.width = 1;

  esp_vfs_fat_sdmmc_mount_config_t mount_config = {
      .format_if_mount_failed = false,
      .max_files = 5,
      .allocation_unit_size = CONFIG_WL_SECTOR_SIZE};

  esp_err_t ret = esp_vfs_fat_sdmmc_mount(base_path, &host, &slot_config,
                                          &mount_config, &card);
  if (ret == ESP_OK) {
    isOpen = true;
    mounted_path = strdup(base_path);
    ESP_LOGI(TAG, "SDCard mounted at %s", base_path);
  } else {
    card = NULL;
    ESP_LOGW(TAG, "SDCard mount failed: %s", esp_err_to_name(ret));
  }
  return ret;
}

esp_err_t sdcard_close(void) {
  if (!isOpen)
    return ESP_FAIL;
  esp_err_t ret = esp_vfs_fat_sdcard_unmount(mounted_path, card);
  if (ret == ESP_OK) {
    isOpen = false;
    free(mounted_path);
    mounted_path = NULL;
    card = NULL;
  }
  return ret;
}

void sdcard_get_free_space(uint32_t *tot, uint32_t *free_spc) {
  if (tot)
    *tot = 0;
  if (free_spc)
    *free_spc = 0;
  if (!isOpen || !tot || !free_spc)
    return;

  FATFS *fs = NULL;
  DWORD fre_clust = 0;
  if (f_getfree("0:", &fre_clust, &fs) == FR_OK && fs) {
    *tot = ((fs->n_fatent - 2) * fs->csize) / 2;
    *free_spc = (fre_clust * fs->csize) / 2;
  }
}

int sdcard_files_get(const char *path, const char *extension,
                     char ***filesOut) {
  if (!filesOut)
    return 0;
  *filesOut = NULL;

  if (!path || !extension || extension[0] == '\0')
    return 0;

  const int MAX_FILES = 1024;
  int count = 0;
  char **result = malloc(MAX_FILES * sizeof(char *));
  if (!result)
    return 0;

  DIR *dir = opendir(path);
  if (!dir) {
    free(result);
    return 0;
  }

  struct dirent *entry;
  int ext_len = (int)strlen(extension);

  while ((entry = readdir(dir)) != NULL) {
    if (entry->d_name[0] == '.')
      continue;
    int name_len = (int)strlen(entry->d_name);
    if (name_len <= ext_len)
      continue;

    const char *file_ext = &entry->d_name[name_len - ext_len];
    if (strcasecmp(file_ext, extension) == 0) {
      result[count] = strdup(entry->d_name);
      if (!result[count])
        break;
      count++;
      if (count >= MAX_FILES)
        break;
    }
  }
  closedir(dir);

  if (count > 1)
    qsort(result, count, sizeof(char *), file_compare);

  *filesOut = result;
  return count;
}

void sdcard_files_free(char **files, int count) {
  if (!files)
    return;
  for (int i = 0; i < count; i++)
    free(files[i]);
  free(files);
}

size_t sdcard_get_filesize(const char *path) {
  struct stat st;
  return (stat(path, &st) == 0) ? (size_t)st.st_size : 0;
}

size_t sdcard_copy_file_to_memory(const char *path, void *ptr) {
  if (!path || !ptr)
    return 0;
  FILE *f = fopen(path, "rb");
  if (!f)
    return 0;

  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  if (size <= 0) {
    fclose(f);
    return 0;
  }
  fseek(f, 0, SEEK_SET);

  size_t read = fread(ptr, 1, (size_t)size, f);
  fclose(f);
  return read;
}

char *sdcard_create_savefile_path(const char *base_path, const char *fileName) {
  if (!base_path || !fileName)
    return NULL;
  const char *dot = strrchr(fileName, '.');
  if (!dot || dot[1] == '\0')
    return NULL;

  char ext[16];
  strncpy(ext, dot + 1, sizeof(ext) - 1);
  ext[sizeof(ext) - 1] = '\0';

  char *path = NULL;
  int len = snprintf(NULL, 0, "%s/esplay/data/%s/%s.sav", base_path, ext,
                     fileName);
  if (len < 0)
    return NULL;
  path = malloc((size_t)len + 1);
  if (!path)
    return NULL;
  snprintf(path, (size_t)len + 1, "%s/esplay/data/%s/%s.sav", base_path, ext,
           fileName);
  return path;
}
