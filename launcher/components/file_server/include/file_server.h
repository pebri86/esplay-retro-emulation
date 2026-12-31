#pragma once

#include <stdio.h>
#include "esp_err.h"

esp_err_t start_file_server(const char *base_path);
esp_err_t stop_file_server(void);