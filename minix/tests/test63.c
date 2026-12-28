
/* Code to test runtime linking functionality.
 * Load a shared object at runtime and verify that arguments passed to
 * and from a function that is dynamically looked up make sense.
 * This tests that (a) dynamic linking works at all (otherwise all the dl*
 * functions don't work) and (b) the dynamic loading functionality works
 * and (c) the PLT is sane and calling convention makes sense.
 *
 * We have to pass an absolute path to dlopen() for which we rely on 
 * the test run script.
 *
 * The module we load is in mod.c.
 */

#include <stdlib.h>
#include <stdio.h>
#include <dlfcn.h>
#include <string.h>
#include <unistd.h>

int max_error = 2;
#include "common.h"


#include "magic.h"

/* No memory may be both writable and executable: not the text of the shared
 * objects that ld.elf_so maps in particular.
 */
static void check_map(void)
{
  char line[256], path[64];
  int text = 0;
  FILE *fp;

  snprintf(path, sizeof(path), "/proc/%d/map", (int) getpid());
  if(!(fp = fopen(path, "r"))) { e(16); return; }
  while(fgets(line, sizeof(line), fp)) {
	if(strstr(line, "rwx")) {
		fprintf(stderr, "writable text: %s", line);
		e(17);
	}
	if(strstr(line, "r-x")) text++;
  }
  fclose(fp);

  /* At least the program, ld.elf_so, libc and the module. */
  if(text < 4) e(18);
}

int main (int argc, char *argv[])
{
  void *dlhandle;
  long (*modf) (long, long *, long);
  int (*modatexit) (long *);
  long v, *cookie = NULL, *constructed, cookie2 = 0;
  static long exitflag = 0;
  
  start(63);

  if(argc != 2) {
	fprintf(stderr, "Usage: %s <module>\n", argv[0]);
	exit(1);
  }

  if(!(dlhandle = dlopen(argv[1], RTLD_LAZY))) e(1);

  /* A shared object's .init_array must run at dlopen(). */
  if(!(constructed = (long *) dlsym(dlhandle, "modconstructed"))) e(14);
  if(*constructed <= 0) {
	fprintf(stderr, "module constructor did not run at dlopen\n");
	e(15);
  }

  if(!(modf = dlsym(dlhandle, "modfunction"))) e(2);
  if(!(cookie = (long *) dlsym(dlhandle, "cookie"))) e(3);

  if(*cookie == MAGIC2) { fprintf(stderr, "cookie already set\n"); e(4); }
  if(cookie2 == MAGIC3) { fprintf(stderr, "cookie2 already set\n"); e(5); }

  v = modf(MAGIC4, &cookie2, MAGIC5);

  if(v != MAGIC1) { fprintf(stderr, "return value wrong\n"); e(9); }
  if(*cookie != MAGIC2) { fprintf(stderr, "cookie set wrongly\n"); e(6); }
  if(cookie2 != MAGIC3) { fprintf(stderr, "cookie2 set wrongly\n"); e(7); }

  /* An atexit() handler registered by the module must run at dlclose(). */
  if(!(modatexit = dlsym(dlhandle, "modatexit"))) e(10);
  if(modatexit(&exitflag) != 0) e(11);
  if(exitflag != 0) { fprintf(stderr, "atexit handler ran early\n"); e(12); }

  check_map();

  dlclose(dlhandle);

  if(exitflag != MAGIC6) {
	fprintf(stderr, "module atexit handler did not run at dlclose\n");
	e(13);
  }

  if(v != MAGIC1) { fprintf(stderr, "wrong return value.\n"); e(8); }

  quit();

  return(0);
}
