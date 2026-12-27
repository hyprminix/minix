/* Copyright libuv contributors. All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

/* MINIX 3: system information from procfs (/proc/meminfo, /proc/loadavg,
 * /proc/uptime, /proc/cpuinfo).  Event loop: posix-poll.c.  Threads:
 * NetBSD's libpthread over MINIX kernel threads. */

#include "uv.h"
#include "internal.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int uv__minix_read(const char* path, char* buf, size_t len) {
  int fd;
  ssize_t n;

  fd = uv__open_cloexec(path, O_RDONLY);
  if (fd < 0)
    return fd;
  n = read(fd, buf, len - 1);
  uv__close(fd);
  if (n < 0)
    return UV__ERR(errno);
  buf[n] = '\0';
  return 0;
}

/* /proc/meminfo: pagesize total free largest cached (pages) */
static int uv__minix_meminfo(uint64_t* total, uint64_t* freemem) {
  char buf[128];
  unsigned long ps, t, f, l, c;

  if (uv__minix_read("/proc/meminfo", buf, sizeof(buf)) != 0)
    return -1;
  if (sscanf(buf, "%lu %lu %lu %lu %lu", &ps, &t, &f, &l, &c) != 5)
    return -1;
  *total = (uint64_t) t * ps;
  *freemem = (uint64_t) (f + c) * ps;
  return 0;
}


void uv_loadavg(double avg[3]) {
  char buf[128];

  avg[0] = avg[1] = avg[2] = 0.0;
  if (uv__minix_read("/proc/loadavg", buf, sizeof(buf)) == 0)
    sscanf(buf, "%lf %lf %lf", &avg[0], &avg[1], &avg[2]);
}


int uv_exepath(char* buffer, size_t* size) {
  /* No executable path in MINIX procfs; callers fall back to argv[0]. */
  if (buffer == NULL || size == NULL || *size == 0)
    return UV_EINVAL;
  return UV_ENOSYS;
}


uint64_t uv_get_free_memory(void) {
  uint64_t total, freemem;

  if (uv__minix_meminfo(&total, &freemem) != 0)
    return 0;
  return freemem;
}


uint64_t uv_get_total_memory(void) {
  uint64_t total, freemem;

  if (uv__minix_meminfo(&total, &freemem) != 0)
    return 0;
  return total;
}


uint64_t uv_get_constrained_memory(void) {
  return uv__get_rlimit_max_memory();
}


uint64_t uv_get_available_memory(void) {
  return uv_get_free_memory();
}


int uv_resident_set_memory(size_t* rss) {
  *rss = 0;
  return UV_ENOSYS;
}


int uv_uptime(double* uptime) {
  char buf[64];

  if (uv__minix_read("/proc/uptime", buf, sizeof(buf)) != 0 ||
      sscanf(buf, "%lf", uptime) != 1)
    return UV_EIO;
  return 0;
}


int uv_cpu_info(uv_cpu_info_t** cpu_infos, int* count) {
  char buf[4096];
  char model[128];
  char* line;
  char* save;
  int n, mhz, i;
  uv_cpu_info_t* ci;

  if (uv__minix_read("/proc/cpuinfo", buf, sizeof(buf)) != 0)
    return UV_EIO;
  n = 0;
  mhz = 0;
  strcpy(model, "unknown");
  for (line = strtok_r(buf, "\n", &save); line != NULL;
       line = strtok_r(NULL, "\n", &save)) {
    char* v = strchr(line, ':');
    if (v == NULL)
      continue;
    v++;
    while (*v == ' ')
      v++;
    if (strncmp(line, "processor", 9) == 0)
      n++;
    else if (strncmp(line, "model name", 10) == 0 && n == 1)
      snprintf(model, sizeof(model), "%s", v);
    else if (strncmp(line, "cpu MHz", 7) == 0 && n == 1)
      mhz = atoi(v);
  }
  if (n == 0)
    n = 1;

  ci = uv__calloc(n, sizeof(*ci));
  if (ci == NULL)
    return UV_ENOMEM;
  for (i = 0; i < n; i++) {
    ci[i].model = uv__strdup(model);
    if (ci[i].model == NULL) {
      uv_free_cpu_info(ci, i);
      return UV_ENOMEM;
    }
    ci[i].speed = mhz;
  }
  *cpu_infos = ci;
  *count = n;
  return 0;
}
