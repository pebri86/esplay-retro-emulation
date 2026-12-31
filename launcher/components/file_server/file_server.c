/* HTTP File Server for ESPlay Launcher

   Updated for ESP-IDF v5.5+ with a modern responsive web UI.
*/

#include "file_server.h"
#include "appfs.h"
#include "esp_err.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_vfs.h"
#include "esp_vfs_fat.h"
#include "uri_encode.h"
#include <ctype.h>
#include <dirent.h>
#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/unistd.h>

#if defined(CONFIG_FATFS_MAX_LFN)
#define FILE_PATH_MAX (ESP_VFS_PATH_MAX + CONFIG_FATFS_MAX_LFN)
#else
#define FILE_PATH_MAX (ESP_VFS_PATH_MAX + 255)
#endif

#define MAX_UPLOAD_SIZE (128 * 1024 * 1024)
#define SCRATCH_BUFSIZE 8192
#define APPFS_SECTOR_SIZE 4096

struct file_server_data {
  char base_path[ESP_VFS_PATH_MAX + 1];
  char scratch[SCRATCH_BUFSIZE];
};

static const char *TAG = "file_server";

extern const unsigned char favicon_ico_start[] asm("_binary_favicon_ico_start");
extern const unsigned char favicon_ico_end[] asm("_binary_favicon_ico_end");
extern const unsigned char web_style_css_start[] asm("_binary_web_style_css_start");
extern const unsigned char web_style_css_end[] asm("_binary_web_style_css_end");
extern const unsigned char web_app_js_start[] asm("_binary_web_app_js_start");
extern const unsigned char web_app_js_end[] asm("_binary_web_app_js_end");

static void fs_format_bytes(uint64_t bytes, char *buf, size_t len) {
  if (bytes >= (1024ULL * 1024ULL * 1024ULL)) {
    snprintf(buf, len, "%.1f GB",
             (double)bytes / (1024.0 * 1024.0 * 1024.0));
  } else if (bytes >= (1024ULL * 1024ULL)) {
    snprintf(buf, len, "%.1f MB", (double)bytes / (1024.0 * 1024.0));
  } else if (bytes >= 1024ULL) {
    snprintf(buf, len, "%.0f KB", (double)bytes / 1024.0);
  } else {
    snprintf(buf, len, "%u B", (unsigned)bytes);
  }
}

static bool SD_getFreeSpace(uint32_t *tot, uint32_t *free_spc) {
  FATFS *fs = NULL;
  DWORD fre_clust = 0;
  if (f_getfree("0:", &fre_clust, &fs) == FR_OK && fs) {
    DWORD tot_sect = (fs->n_fatent - 2) * fs->csize;
    DWORD fre_sect = fre_clust * fs->csize;
    *tot = tot_sect / 2;
    *free_spc = fre_sect / 2;
    return true;
  }
  *tot = 0;
  *free_spc = 0;
  return false;
}

static void resp_send_escaped(httpd_req_t *req, const char *s) {
  char buf[256];
  size_t pos = 0;
  if (!s)
    return;

  for (; *s; s++) {
    const char *piece = s;
    size_t plen = 1;
    switch (*s) {
    case '&':
      piece = "&amp;";
      plen = 5;
      break;
    case '<':
      piece = "&lt;";
      plen = 4;
      break;
    case '>':
      piece = "&gt;";
      plen = 4;
      break;
    case '"':
      piece = "&quot;";
      plen = 6;
      break;
    case '\'':
      piece = "&#39;";
      plen = 5;
      break;
    default:
      break;
    }
    if (pos + plen >= sizeof(buf)) {
      httpd_resp_send_chunk(req, buf, pos);
      pos = 0;
    }
    memcpy(buf + pos, piece, plen);
    pos += plen;
  }
  if (pos)
    httpd_resp_send_chunk(req, buf, pos);
}

static void send_page_head(httpd_req_t *req, const char *subtitle,
                           int active_tab) {
  httpd_resp_set_type(req, "text/html");
  httpd_resp_sendstr_chunk(
      req,
      "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
      "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
      "<title>ESPlay 3</title><link rel=\"icon\" href=\"/favicon.ico\">"
      "<link rel=\"stylesheet\" href=\"/style.css\">"
      "<script src=\"/app.js\" defer></script></head><body>"
      "<header class=\"top\"><div class=\"brand\"><div class=\"logo\">ES</div>"
      "<div><h1>ESPlay 3</h1><p>");
  resp_send_escaped(req, subtitle);
  httpd_resp_sendstr_chunk(req, "</p></div></div><div class=\"chips\">");

  char chip[96], b1[24], b2[24];
  uint32_t tot = 0, fr = 0;
  if (SD_getFreeSpace(&tot, &fr)) {
    fs_format_bytes((uint64_t)fr * 1024ULL, b1, sizeof(b1));
    snprintf(chip, sizeof(chip),
             "<span class=\"chip ok\">SD <strong>%s</strong> free</span>", b1);
  } else {
    snprintf(chip, sizeof(chip),
             "<span class=\"chip warn\">SD not mounted</span>");
  }
  httpd_resp_sendstr_chunk(req, chip);

  size_t app_free = appfsGetFreeMem();
  fs_format_bytes((uint64_t)app_free, b2, sizeof(b2));
  snprintf(chip, sizeof(chip),
           "<span class=\"chip\">AppFS <strong>%s</strong> free</span>", b2);
  httpd_resp_sendstr_chunk(req, chip);

  httpd_resp_sendstr_chunk(req, "</div></header><nav class=\"tabs\">");
  httpd_resp_sendstr_chunk(
      req, active_tab == 0 ? "<a class=\"active\" href=\"/\">SD Card</a>"
                           : "<a href=\"/\">SD Card</a>");
  httpd_resp_sendstr_chunk(
      req,
      active_tab == 1 ? "<a class=\"active\" href=\"/appfs\">Installed Apps</a>"
                      : "<a href=\"/appfs\">Installed Apps</a>");
  httpd_resp_sendstr_chunk(req, "</nav><main class=\"wrap\">");
}

static void send_page_foot(httpd_req_t *req) {
  httpd_resp_sendstr_chunk(
      req,
      "</main><footer class=\"foot\">ESPlay 3 &middot; Retro Emulation "
      "Launcher</footer></body></html>");
  httpd_resp_send_chunk(req, NULL, 0);
}

static esp_err_t send_error_page(httpd_req_t *req, const char *status,
                                 const char *title, const char *message) {
  httpd_resp_set_status(req, status);
  send_page_head(req, "Something went wrong", -1);
  httpd_resp_sendstr_chunk(req, "<section class=\"card\"><h2>");
  resp_send_escaped(req, title);
  httpd_resp_sendstr_chunk(req, "</h2><p class=\"muted\">");
  resp_send_escaped(req, message);
  httpd_resp_sendstr_chunk(
      req,
      "</p><div class=\"field-row\"><a class=\"btn primary\" href=\"/\">SD "
      "Card</a><a class=\"btn\" href=\"/appfs\">Installed Apps</a></div>"
      "</section>");
  send_page_foot(req);
  return ESP_OK;
}

static esp_err_t serve_embedded(httpd_req_t *req, const unsigned char *start,
                                const unsigned char *end, const char *mime,
                                bool cache) {
  httpd_resp_set_type(req, mime);
  if (cache)
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=3600");
  return httpd_resp_send(req, (const char *)start, end - start);
}

static bool path_is_safe(const char *path) {
  if (strchr(path, '\\'))
    return false;
  const char *p = path;
  while (*p) {
    while (*p == '/')
      p++;
    if (!*p)
      break;
    const char *slash = strchr(p, '/');
    size_t clen = slash ? (size_t)(slash - p) : strlen(p);
    if (clen == 2 && p[0] == '.' && p[1] == '.')
      return false;
    if (!slash)
      break;
    p = slash + 1;
  }
  return true;
}

static bool decode_uri_path(char *out, size_t out_size, const char *uri,
                            size_t prefix_len, bool trim_trailing) {
  if (!uri || strlen(uri) < prefix_len)
    return false;
  const char *src = uri + prefix_len;
  size_t len = strcspn(src, "?#");
  if (len >= out_size)
    return false;

  uri_decode(src, len, out);
  if (strchr(out, '\\'))
    return false;

  size_t start = 0;
  while (out[start] == '/')
    start++;
  if (start)
    memmove(out, out + start, strlen(out + start) + 1);

  if (trim_trailing) {
    size_t l = strlen(out);
    while (l > 0 && out[l - 1] == '/')
      out[--l] = '\0';
  }
  return path_is_safe(out);
}

static bool join_base(char *out, size_t out_size, const char *base,
                      const char *rel) {
  int n;
  if (rel && rel[0])
    n = snprintf(out, out_size, "%s/%s", base, rel);
  else
    n = snprintf(out, out_size, "%s", base);
  return n > 0 && (size_t)n < out_size;
}

static bool encode_href(const char *raw, char *out, size_t out_size) {
  size_t len = strlen(raw);
  if (len * 3 + 1 > out_size)
    return false;
  uri_encode(raw, len, out);
  return true;
}

static void redirect_to_parent(httpd_req_t *req, const char *rel) {
  char parent[FILE_PATH_MAX];
  char raw[FILE_PATH_MAX + 4];
  char enc[(FILE_PATH_MAX + 4) * 3];

  snprintf(parent, sizeof(parent), "%s", rel ? rel : "");
  char *slash = strrchr(parent, '/');
  if (slash)
    *slash = '\0';
  else
    parent[0] = '\0';
  snprintf(raw, sizeof(raw), "/%s%s", parent, parent[0] ? "/" : "");
  if (!encode_href(raw, enc, sizeof(enc)))
    snprintf(enc, sizeof(enc), "/");

  httpd_resp_set_status(req, "303 See Other");
  httpd_resp_set_hdr(req, "Location", enc);
  httpd_resp_sendstr(req, "OK");
}

static void set_content_type_from_file(httpd_req_t *req, const char *filename) {
  const char *dot = strrchr(filename, '.');
  const char *mime = "application/octet-stream";
  if (dot) {
    dot++;
    if (strcasecmp(dot, "html") == 0 || strcasecmp(dot, "htm") == 0)
      mime = "text/html";
    else if (strcasecmp(dot, "css") == 0)
      mime = "text/css";
    else if (strcasecmp(dot, "js") == 0)
      mime = "application/javascript";
    else if (strcasecmp(dot, "json") == 0)
      mime = "application/json";
    else if (strcasecmp(dot, "txt") == 0 || strcasecmp(dot, "md") == 0)
      mime = "text/plain";
    else if (strcasecmp(dot, "pdf") == 0)
      mime = "application/pdf";
    else if (strcasecmp(dot, "png") == 0)
      mime = "image/png";
    else if (strcasecmp(dot, "jpg") == 0 || strcasecmp(dot, "jpeg") == 0)
      mime = "image/jpeg";
    else if (strcasecmp(dot, "gif") == 0)
      mime = "image/gif";
    else if (strcasecmp(dot, "svg") == 0)
      mime = "image/svg+xml";
    else if (strcasecmp(dot, "ico") == 0)
      mime = "image/x-icon";
    else if (strcasecmp(dot, "mp3") == 0)
      mime = "audio/mpeg";
    else if (strcasecmp(dot, "wav") == 0)
      mime = "audio/wav";
    else if (strcasecmp(dot, "ogg") == 0)
      mime = "audio/ogg";
    else if (strcasecmp(dot, "flac") == 0)
      mime = "audio/flac";
    else if (strcasecmp(dot, "zip") == 0)
      mime = "application/zip";
  }
  httpd_resp_set_type(req, mime);
}

static void file_badge(const char *name, bool is_dir, char *out,
                       size_t out_size) {
  if (is_dir) {
    snprintf(out, out_size, "DIR");
    return;
  }
  const char *dot = strrchr(name, '.');
  if (!dot || dot[1] == '\0') {
    snprintf(out, out_size, "FILE");
    return;
  }
  size_t i = 0;
  for (const char *p = dot + 1; *p && i < 5 && i < out_size - 1; p++, i++) {
    out[i] = (char)toupper((unsigned char)*p);
  }
  out[i] = '\0';
  if (i == 0)
    snprintf(out, out_size, "FILE");
}

static void send_fs_row(httpd_req_t *req, const char *rel, const char *name,
                        bool is_dir, uint64_t size) {
  char raw[FILE_PATH_MAX + 300];
  char enc[(FILE_PATH_MAX + 300) * 3];
  char badge[8], sz[24];

  if (rel && rel[0])
    snprintf(raw, sizeof(raw), "/%s/%s", rel, name);
  else
    snprintf(raw, sizeof(raw), "/%s", name);
  if (!encode_href(raw, enc, sizeof(enc)))
    snprintf(enc, sizeof(enc), "/");

  file_badge(name, is_dir, badge, sizeof(badge));
  if (is_dir)
    snprintf(sz, sizeof(sz), "-");
  else
    fs_format_bytes(size, sz, sizeof(sz));

  httpd_resp_sendstr_chunk(req, "<tr><td class=\"name\"><a href=\"");
  httpd_resp_sendstr_chunk(req, enc);
  httpd_resp_sendstr_chunk(req, "\">");
  resp_send_escaped(req, name);
  httpd_resp_sendstr_chunk(req, "</a></td><td><span class=\"badge");
  if (is_dir)
    httpd_resp_sendstr_chunk(req, " dir");
  httpd_resp_sendstr_chunk(req, "\">");
  httpd_resp_sendstr_chunk(req, badge);
  httpd_resp_sendstr_chunk(req, "</span></td><td class=\"size\">");
  httpd_resp_sendstr_chunk(req, sz);
  httpd_resp_sendstr_chunk(req, "</td><td class=\"actions\">");

  if (!is_dir) {
    httpd_resp_sendstr_chunk(
        req,
        "<form method=\"post\" action=\"/delete");
    httpd_resp_sendstr_chunk(req, enc);
    httpd_resp_sendstr_chunk(
        req,
        "\" onsubmit=\"return confirm('Delete this file?')\"><button "
        "class=\"btn danger small\" type=\"submit\">Delete</button></form>");
  }

  httpd_resp_sendstr_chunk(req, "</td></tr>");
}

static void send_parent_row(httpd_req_t *req, const char *rel) {
  char parent[FILE_PATH_MAX];
  char raw[FILE_PATH_MAX + 4];
  char enc[(FILE_PATH_MAX + 4) * 3];

  snprintf(parent, sizeof(parent), "%s", rel);
  char *slash = strrchr(parent, '/');
  if (slash)
    *slash = '\0';
  else
    parent[0] = '\0';
  snprintf(raw, sizeof(raw), "/%s%s", parent, parent[0] ? "/" : "");
  if (!encode_href(raw, enc, sizeof(enc)))
    snprintf(enc, sizeof(enc), "/");

  httpd_resp_sendstr_chunk(
      req,
      "<tr><td class=\"name\"><a href=\"");
  httpd_resp_sendstr_chunk(req, enc);
  httpd_resp_sendstr_chunk(
      req,
      "\">Up one level</a></td><td><span class=\"badge dir\">DIR</span></td>"
      "<td class=\"size\">-</td><td class=\"actions\"></td></tr>");
}

static bool stat_entry(const char *dirpath, const char *name, char *entrypath,
                       size_t entrypath_size, struct stat *st) {
  int n = snprintf(entrypath, entrypath_size, "%s/%s", dirpath, name);
  if (n <= 0 || (size_t)n >= entrypath_size)
    return false;
  return stat(entrypath, st) == 0;
}

static esp_err_t http_resp_dir_html(httpd_req_t *req, const char *dirpath,
                                    const char *rel) {
  send_page_head(req, "SD Card file manager", 0);

  httpd_resp_sendstr_chunk(
      req,
      "<section class=\"card\"><div class=\"card-head\"><div><h2>Upload to SD "
      "Card</h2><p class=\"muted\">Send ROMs, music and files to <code>/");
  if (rel && rel[0])
    resp_send_escaped(req, rel);
  httpd_resp_sendstr_chunk(
      req,
      "</code></p></div></div>"
      "<div class=\"dropzone\" id=\"dropzone\">"
      "<input type=\"file\" id=\"newfile\" class=\"sr-only\">"
      "<label for=\"newfile\" class=\"btn primary\">Choose File</label>"
      "<span class=\"muted\" id=\"filename\">No file selected</span></div>"
      "<div class=\"field-row\"><label for=\"filepath\">Destination</label>"
      "<input id=\"filepath\" type=\"text\" autocomplete=\"off\" "
      "placeholder=\"roms/game.nes\">"
      "<button id=\"btn-upload\" class=\"btn primary\" type=\"button\" "
      "onclick=\"doUpload()\">Upload</button></div>"
      "<div class=\"progress\" id=\"progress\"><div class=\"progress-bar\" "
      "id=\"progress-bar\"></div></div>"
      "<p id=\"msgbox\" class=\"msg\" hidden></p></section>");

  httpd_resp_sendstr_chunk(
      req,
      "<section class=\"card\"><div class=\"card-head\"><div><h2>Files</h2>"
      "<p class=\"muted\">");
  if (rel && rel[0]) {
    httpd_resp_sendstr_chunk(req, "/");
    resp_send_escaped(req, rel);
  } else {
    httpd_resp_sendstr_chunk(req, "SD card root");
  }
  httpd_resp_sendstr_chunk(req, "</p></div></div>");

  DIR *dir = opendir(dirpath);
  if (!dir) {
    httpd_resp_sendstr_chunk(
        req,
        "<div class=\"empty\">SD card is not mounted or the folder cannot be "
        "read. Insert a FAT32 microSD card and reboot.</div></section>");
    send_page_foot(req);
    return ESP_OK;
  }

  httpd_resp_sendstr_chunk(
      req,
      "<div class=\"table-wrap\"><table><thead><tr><th>Name</th><th>Type</th>"
      "<th>Size</th><th class=\"actions\">Actions</th></tr></thead><tbody>");

  int rows = 0;
  if (rel && rel[0]) {
    send_parent_row(req, rel);
    rows++;
  }

  struct dirent *entry;
  struct stat st;
  char entrypath[FILE_PATH_MAX];

  rewinddir(dir);
  while ((entry = readdir(dir)) != NULL) {
    if (entry->d_name[0] == '.')
      continue;
    if (!stat_entry(dirpath, entry->d_name, entrypath, sizeof(entrypath), &st))
      continue;
    if (!S_ISDIR(st.st_mode))
      continue;
    send_fs_row(req, rel, entry->d_name, true, 0);
    rows++;
  }

  rewinddir(dir);
  while ((entry = readdir(dir)) != NULL) {
    if (entry->d_name[0] == '.')
      continue;
    if (!stat_entry(dirpath, entry->d_name, entrypath, sizeof(entrypath), &st))
      continue;
    if (!S_ISREG(st.st_mode))
      continue;
    send_fs_row(req, rel, entry->d_name, false, (uint64_t)st.st_size);
    rows++;
  }
  closedir(dir);

  if (rows == 0) {
    httpd_resp_sendstr_chunk(
        req,
        "<tr><td colspan=\"4\"><div class=\"empty\">This folder is empty. "
        "Upload a file above.</div></td></tr>");
  }

  httpd_resp_sendstr_chunk(req, "</tbody></table></div></section>");
  send_page_foot(req);
  return ESP_OK;
}

static esp_err_t appfs_page_handler(httpd_req_t *req) {
  send_page_head(req, "Installed apps & app installer", 1);

  httpd_resp_sendstr_chunk(
      req,
      "<section class=\"card\"><div class=\"card-head\"><div><h2>Install "
      "App</h2><p class=\"muted\">Upload an application package to internal "
      "flash (AppFS).</p></div></div>"
      "<div class=\"dropzone\"><input type=\"file\" id=\"appfile\" "
      "class=\"sr-only\"><label for=\"appfile\" class=\"btn primary\">Choose "
      "App</label><span class=\"muted\">Select an application image "
      "(.app / .emu / .game / .fw)</span></div>"
      "<div class=\"field-row\"><label for=\"appname\">App name</label>"
      "<input id=\"appname\" type=\"text\" autocomplete=\"off\" "
      "placeholder=\"esplay-gnuboy.emu\">"
      "<button id=\"btn-install\" class=\"btn primary\" type=\"button\" "
      "onclick=\"doInstall()\">Install</button></div>"
      "<div class=\"progress\" id=\"progress\"><div class=\"progress-bar\" "
      "id=\"progress-bar\"></div></div>"
      "<p id=\"msgbox\" class=\"msg\" hidden></p></section>");

  size_t app_total = appfsGetTotalMem();
  size_t app_free = appfsGetFreeMem();
  size_t app_used = app_total > app_free ? app_total - app_free : 0;
  char b1[24], b2[24], b3[24], line[384];
  fs_format_bytes(app_used, b1, sizeof(b1));
  fs_format_bytes(app_free, b2, sizeof(b2));
  fs_format_bytes(app_total, b3, sizeof(b3));
  int pct = app_total ? (int)((app_used * 100) / app_total) : 0;

  snprintf(line, sizeof(line),
           "<section class=\"card\"><div class=\"card-head\"><div><h2>"
           "Installed Apps</h2><p class=\"muted\">Stored in the internal "
           "AppFS partition</p></div></div>"
           "<div class=\"storage-line\"><span><strong>%s</strong> used</span>"
           "<span>%s free of %s</span></div>"
           "<div class=\"bar\"><span style=\"width:%d%%\"></span></div>",
           b1, b2, b3, pct);
  httpd_resp_sendstr_chunk(req, line);

  int count = 0;
  int fd = APPFS_INVALID_FD;
  while (1) {
    fd = appfsNextEntry(fd);
    if (fd == APPFS_INVALID_FD)
      break;
    if (count == 0) {
      httpd_resp_sendstr_chunk(
          req,
          "<div class=\"table-wrap\" style=\"margin-top:14px\"><table><thead>"
          "<tr><th>Name</th><th>Size</th><th class=\"actions\">Actions</th>"
          "</tr></thead><tbody>");
    }
    const char *name = NULL;
    int size = 0;
    appfsEntryInfo(fd, &name, &size);
    if (!name)
      continue;
    fs_format_bytes((uint64_t)(size > 0 ? size : 0), b1, sizeof(b1));
    char line2[64];
    snprintf(line2, sizeof(line2),
             "<tr><td class=\"name\">");
    httpd_resp_sendstr_chunk(req, line2);
    resp_send_escaped(req, name);
    httpd_resp_sendstr_chunk(req, "</td><td class=\"size\">");
    httpd_resp_sendstr_chunk(req, b1);
    httpd_resp_sendstr_chunk(
        req,
        "</td><td class=\"actions\"><form method=\"post\" action=\"/uninstall/");
    snprintf(line2, sizeof(line2), "%d", fd);
    httpd_resp_sendstr_chunk(req, line2);
    httpd_resp_sendstr_chunk(
        req,
        "\" onsubmit=\"return confirm('Uninstall this app?')\"><button "
        "class=\"btn danger small\" type=\"submit\">Uninstall</button></form>"
        "</td></tr>");
    count++;
  }

  if (count == 0) {
    httpd_resp_sendstr_chunk(
        req,
        "<div class=\"empty\">No apps installed yet. Upload a package above "
        "to get started.</div>");
  } else {
    httpd_resp_sendstr_chunk(req, "</tbody></table></div>");
  }

  httpd_resp_sendstr_chunk(req, "</section>");
  send_page_foot(req);
  return ESP_OK;
}

static esp_err_t serve_file(httpd_req_t *req, const char *filepath,
                            const char *filename) {
  FILE *fd = fopen(filepath, "rb");
  if (!fd)
    return send_error_page(req, "500 Internal Server Error", "Read error",
                           "Failed to open the requested file.");

  set_content_type_from_file(req, filename);
  char *chunk = ((struct file_server_data *)req->user_ctx)->scratch;
  size_t chunksize;
  do {
    chunksize = fread(chunk, 1, SCRATCH_BUFSIZE, fd);
    if (chunksize > 0) {
      if (httpd_resp_send_chunk(req, chunk, chunksize) != ESP_OK) {
        fclose(fd);
        httpd_resp_send_chunk(req, NULL, 0);
        return ESP_FAIL;
      }
    }
  } while (chunksize != 0);

  fclose(fd);
  httpd_resp_send_chunk(req, NULL, 0);
  return ESP_OK;
}

static esp_err_t get_handler(httpd_req_t *req) {
  struct file_server_data *server = req->user_ctx;

  if (strcmp(req->uri, "/style.css") == 0 ||
      strncmp(req->uri, "/style.css?", 10) == 0) {
    return serve_embedded(req, web_style_css_start, web_style_css_end,
                          "text/css", true);
  }
  if (strcmp(req->uri, "/app.js") == 0 ||
      strncmp(req->uri, "/app.js?", 7) == 0) {
    return serve_embedded(req, web_app_js_start, web_app_js_end,
                          "application/javascript", true);
  }
  if (strcmp(req->uri, "/favicon.ico") == 0) {
    return serve_embedded(req, favicon_ico_start, favicon_ico_end,
                          "image/x-icon", true);
  }
  if (strcmp(req->uri, "/appfs") == 0 ||
      strncmp(req->uri, "/appfs?", 7) == 0) {
    return appfs_page_handler(req);
  }

  char rel[FILE_PATH_MAX];
  if (!decode_uri_path(rel, sizeof(rel), req->uri, 1, true)) {
    return send_error_page(req, "400 Bad Request", "Invalid path",
                           "The requested path is not allowed.");
  }

  if (rel[0] == '\0')
    return http_resp_dir_html(req, server->base_path, rel);

  char filepath[FILE_PATH_MAX + 8];
  if (!join_base(filepath, sizeof(filepath), server->base_path, rel)) {
    return send_error_page(req, "400 Bad Request", "Path too long",
                           "The requested path is too long.");
  }

  struct stat st;
  if (stat(filepath, &st) != 0) {
    return send_error_page(req, "404 Not Found", "File not found",
                           "The requested file or folder does not exist.");
  }

  if (S_ISDIR(st.st_mode)) {
    size_t ulen = strlen(req->uri);
    if (ulen == 0 || req->uri[ulen - 1] != '/') {
      char loc[640];
      snprintf(loc, sizeof(loc), "%s/", req->uri);
      httpd_resp_set_status(req, "301 Moved Permanently");
      httpd_resp_set_hdr(req, "Location", loc);
      httpd_resp_send(req, NULL, 0);
      return ESP_OK;
    }
    return http_resp_dir_html(req, filepath, rel);
  }

  if (!S_ISREG(st.st_mode)) {
    return send_error_page(req, "400 Bad Request", "Invalid file",
                           "This path is not a regular file.");
  }

  return serve_file(req, filepath, rel);
}

static esp_err_t receive_to_file(httpd_req_t *req, FILE *fd, char *buf) {
  int remaining = (int)req->content_len;
  while (remaining > 0) {
    int received =
        httpd_req_recv(req, buf, (size_t)(remaining > SCRATCH_BUFSIZE
                                              ? SCRATCH_BUFSIZE
                                              : remaining));
    if (received == HTTPD_SOCK_ERR_TIMEOUT)
      continue;
    if (received <= 0)
      return ESP_FAIL;
    if (fwrite(buf, 1, (size_t)received, fd) != (size_t)received)
      return ESP_FAIL;
    remaining -= received;
  }
  return ESP_OK;
}

static esp_err_t upload_post_handler(httpd_req_t *req) {
  struct file_server_data *server = req->user_ctx;
  char rel[FILE_PATH_MAX];
  if (!decode_uri_path(rel, sizeof(rel), req->uri, 8, false) ||
      rel[0] == '\0' || rel[strlen(rel) - 1] == '/') {
    return send_error_page(req, "400 Bad Request", "Invalid file path",
                           "Specify a file name after the upload path.");
  }
  if (req->content_len == 0) {
    return send_error_page(req, "400 Bad Request", "Empty upload",
                           "The uploaded file is empty.");
  }
  if (req->content_len > MAX_UPLOAD_SIZE) {
    return send_error_page(req, "413 Payload Too Large", "File too large",
                           "Files larger than 128 MB are not supported.");
  }

  char filepath[FILE_PATH_MAX + 8];
  if (!join_base(filepath, sizeof(filepath), server->base_path, rel)) {
    return send_error_page(req, "400 Bad Request", "Path too long",
                           "The destination path is too long.");
  }

  struct stat st;
  if (stat(filepath, &st) == 0) {
    return send_error_page(req, "409 Conflict", "File already exists",
                           "Delete the existing file or choose another name.");
  }

  FILE *fd = fopen(filepath, "wb");
  if (!fd) {
    return send_error_page(req, "500 Internal Server Error",
                           "Cannot create file",
                           "Failed to create the destination file.");
  }

  if (receive_to_file(req, fd, server->scratch) != ESP_OK) {
    fclose(fd);
    unlink(filepath);
    return send_error_page(req, "500 Internal Server Error", "Upload failed",
                           "Connection lost while receiving the file.");
  }
  fclose(fd);
  redirect_to_parent(req, rel);
  return ESP_OK;
}

static esp_err_t install_apps_handler(httpd_req_t *req) {
  struct file_server_data *server = req->user_ctx;
  char name[128];
  if (!decode_uri_path(name, sizeof(name), req->uri, 9, false) ||
      name[0] == '\0' || strchr(name, '/')) {
    return send_error_page(req, "400 Bad Request", "Invalid app name",
                           "Use a simple file name for the application.");
  }
  if (req->content_len == 0 || req->content_len > (size_t)INT_MAX) {
    return send_error_page(req, "400 Bad Request", "Invalid app size",
                           "The uploaded application has an invalid size.");
  }
  if (req->content_len > appfsGetFreeMem()) {
    return send_error_page(req, "400 Bad Request", "Not enough space",
                           "There is not enough free space in AppFS.");
  }
  if (appfsExists(name)) {
    return send_error_page(req, "409 Conflict", "App already exists",
                           "Uninstall the existing app or choose another name.");
  }

  appfs_handle_t handle = APPFS_INVALID_FD;
  esp_err_t err =
      appfsCreateFile(name, req->content_len, &handle);
  if (err != ESP_OK || handle == APPFS_INVALID_FD) {
    return send_error_page(req, "500 Internal Server Error",
                           "Cannot create app",
                           "Failed to allocate space in AppFS.");
  }

  /* AppFS files cannot be overwritten in place: erase the entire reserved
   * range up front so non-4K-aligned HTTP chunks never write onto stale bits. */
  size_t erase_size =
      ((req->content_len + APPFS_SECTOR_SIZE - 1) / APPFS_SECTOR_SIZE) *
      APPFS_SECTOR_SIZE;
  err = appfsErase(handle, 0, erase_size);
  if (err != ESP_OK) {
    appfsDeleteFile(name);
    return send_error_page(req, "500 Internal Server Error",
                           "Cannot erase app space",
                           "Failed to prepare the AppFS space for writing.");
  }

  size_t remaining = req->content_len;
  size_t address = 0;
  char *buf = server->scratch;
  bool failed = false;

  while (remaining > 0) {
    size_t want = remaining > APPFS_SECTOR_SIZE ? APPFS_SECTOR_SIZE : remaining;
    int received = httpd_req_recv(req, buf, want);
    if (received == HTTPD_SOCK_ERR_TIMEOUT)
      continue;
    if (received <= 0) {
      failed = true;
      break;
    }
    err = appfsWrite(handle, address, (uint8_t *)buf, (size_t)received);
    if (err != ESP_OK) {
      failed = true;
      break;
    }
    address += (size_t)received;
    remaining -= (size_t)received;
  }

  if (failed) {
    appfsDeleteFile(name);
    return send_error_page(req, "500 Internal Server Error",
                           "Installation failed",
                           "The application could not be written to flash.");
  }

  httpd_resp_set_status(req, "303 See Other");
  httpd_resp_set_hdr(req, "Location", "/appfs");
  httpd_resp_sendstr(req, "OK");
  return ESP_OK;
}

static esp_err_t uninstall_apps_handler(httpd_req_t *req) {
  char idx[32];
  if (!decode_uri_path(idx, sizeof(idx), req->uri, 11, true) ||
      idx[0] == '\0') {
    return send_error_page(req, "400 Bad Request", "Invalid app",
                           "Missing application identifier.");
  }
  char *end = NULL;
  long value = strtol(idx, &end, 10);
  if (!end || *end != '\0' || value < 0 || value > INT_MAX) {
    return send_error_page(req, "400 Bad Request", "Invalid app",
                           "Invalid application identifier.");
  }
  appfs_handle_t fd = (appfs_handle_t)value;
  if (!appfsFdValid(fd)) {
    return send_error_page(req, "404 Not Found", "App not found",
                           "The application no longer exists.");
  }
  const char *name = NULL;
  appfsEntryInfo(fd, &name, NULL);
  if (!name) {
    return send_error_page(req, "404 Not Found", "App not found",
                           "The application no longer exists.");
  }
  if (appfsDeleteFile(name) != ESP_OK) {
    return send_error_page(req, "500 Internal Server Error",
                           "Uninstall failed",
                           "The application could not be removed.");
  }
  httpd_resp_set_status(req, "303 See Other");
  httpd_resp_set_hdr(req, "Location", "/appfs");
  httpd_resp_sendstr(req, "OK");
  return ESP_OK;
}

static esp_err_t delete_post_handler(httpd_req_t *req) {
  struct file_server_data *server = req->user_ctx;
  char rel[FILE_PATH_MAX];
  if (!decode_uri_path(rel, sizeof(rel), req->uri, 8, false) ||
      rel[0] == '\0' || rel[strlen(rel) - 1] == '/') {
    return send_error_page(req, "400 Bad Request", "Invalid path",
                           "No file was specified for deletion.");
  }

  char filepath[FILE_PATH_MAX + 8];
  if (!join_base(filepath, sizeof(filepath), server->base_path, rel)) {
    return send_error_page(req, "400 Bad Request", "Path too long",
                           "The file path is too long.");
  }

  struct stat st;
  if (stat(filepath, &st) != 0) {
    return send_error_page(req, "404 Not Found", "File not found",
                           "The file does not exist.");
  }
  if (S_ISDIR(st.st_mode)) {
    return send_error_page(req, "400 Bad Request", "Cannot delete folder",
                           "Only regular files can be deleted here.");
  }
  if (unlink(filepath) != 0) {
    return send_error_page(req, "500 Internal Server Error",
                           "Delete failed", "The file could not be deleted.");
  }

  redirect_to_parent(req, rel);
  return ESP_OK;
}

static struct file_server_data *server_data = NULL;
static httpd_handle_t server_handle = NULL;

esp_err_t start_file_server(const char *base_path) {
  if (!base_path || strcmp(base_path, "/sd") != 0)
    return ESP_ERR_INVALID_ARG;
  if (server_data)
    return ESP_ERR_INVALID_STATE;

  server_data = calloc(1, sizeof(struct file_server_data));
  if (!server_data)
    return ESP_ERR_NO_MEM;
  strlcpy(server_data->base_path, base_path, sizeof(server_data->base_path));

  httpd_handle_t server = NULL;
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.stack_size = 12288;
  config.uri_match_fn = httpd_uri_match_wildcard;
  config.max_uri_handlers = 8;
  config.lru_purge_enable = true;

  if (httpd_start(&server, &config) != ESP_OK) {
    free(server_data);
    server_data = NULL;
    return ESP_FAIL;
  }
  server_handle = server;

  const httpd_uri_t uris[] = {
      {.uri = "/upload/*",
       .method = HTTP_POST,
       .handler = upload_post_handler,
       .user_ctx = server_data},
      {.uri = "/install/*",
       .method = HTTP_POST,
       .handler = install_apps_handler,
       .user_ctx = server_data},
      {.uri = "/uninstall/*",
       .method = HTTP_POST,
       .handler = uninstall_apps_handler,
       .user_ctx = server_data},
      {.uri = "/delete/*",
       .method = HTTP_POST,
       .handler = delete_post_handler,
       .user_ctx = server_data},
      {.uri = "/*",
       .method = HTTP_GET,
       .handler = get_handler,
       .user_ctx = server_data}};

  for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
    if (httpd_register_uri_handler(server, &uris[i]) != ESP_OK) {
      ESP_LOGE(TAG, "Failed to register handler %s", uris[i].uri);
    }
  }

  ESP_LOGI(TAG, "File server started");
  return ESP_OK;
}

esp_err_t stop_file_server(void) {
  if (!server_handle && !server_data)
    return ESP_ERR_INVALID_STATE;

  if (server_handle) {
    httpd_stop(server_handle);
    server_handle = NULL;
  }
  free(server_data);
  server_data = NULL;
  ESP_LOGI(TAG, "File server stopped");
  return ESP_OK;
}
