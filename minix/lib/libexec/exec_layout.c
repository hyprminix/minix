/* Address space randomization: where to put the parts of a new program. */
#define _SYSTEM 1

#include <minix/type.h>
#include <minix/const.h>
#include <minix/ipc.h>
#include <minix/syslib.h>
#include <minix/sysutil.h>
#include <sys/param.h>
#include <errno.h>
#include <sys/exec.h>
#include <libexec.h>
#include <machine/elf.h>
#include <machine/vmparam.h>

#if defined(__x86_64__)
/* Each of these gets a random address of its own, so that one that leaks tells
 * nothing about the others (from high to low addresses):
 *  - the stack ends in the last 1TB of the address space;
 *  - the dynamic linker, and below it everything that is mapped without an
 *    address, libraries among them, start in the 16TB that end 2TB from the
 *    top;
 *  - position-independent programs, with their heap behind them, start in the
 *    16TB from PIE_BASE.
 */
#define TB		((vir_bytes) 1 << 40)
#define STACK_RANGE	(1 * TB)
#define MMAP_GAP	(2 * TB)
#define MMAP_RANGE	(16 * TB)
#define PIE_BASE	((vir_bytes) 0x555555554000)
#define PIE_RANGE	(16 * TB)
#else
/* The address space is too small; there are no PIE programs in the system. */
#define PIE_BASE	((vir_bytes) 0x00400000)
#endif

#define PTRSIZE	sizeof(char *)

#if defined(__x86_64__)
/*===========================================================================*
 *				random_offset				     *
 *===========================================================================*/
static vir_bytes random_offset(vir_bytes range)
{
/* Return a random multiple of the page size below 'range', a power of two.
 * Return zero if the boot monitor variable "no_aslr" is set (for debugging),
 * or if the kernel does not supply random numbers.
 */
  static int enabled = -1;
  unsigned long value;

  if (enabled < 0) {
	long no_aslr = 0;

	env_parse("no_aslr", "d", 0, &no_aslr, 0, 1);
	enabled = !no_aslr;
  }

  if (!enabled || ipc_minix_random(&value) != OK)
	return 0;

  return ((vir_bytes) value * PAGE_SIZE) & (range - 1);
}

/*===========================================================================*
 *				relocate_frame				     *
 *===========================================================================*/
static int relocate_frame(char *frame, size_t frame_len, vir_bytes vsp,
	vir_bytes down)
{
/* The C library made the initial stack for address 'vsp'.  Adapt the pointers
 * in it for an address that is 'down' bytes lower.  Return FALSE, without
 * having changed anything, if it does not look like the C library's work.
 */
  vir_bytes *p, *end;
  struct ps_strings *psp;
  int pass, i;

  if (frame_len % PTRSIZE || frame_len < PTRSIZE + sizeof(*psp))
	return FALSE;

  psp = (struct ps_strings *) (frame + frame_len - sizeof(*psp));
  end = (vir_bytes *) psp;

  if ((vir_bytes) psp->ps_argvstr != vsp + PTRSIZE ||
      (vir_bytes) psp->ps_envstr < vsp ||
      (vir_bytes) psp->ps_envstr >= vsp + frame_len)
	return FALSE;

  for (pass = 0; pass < 2; pass++) {
	p = (vir_bytes *) frame + 1;		/* skip argc */
	for (i = 0; i < 2; i++) {		/* argv, environment */
		for (; p < end && *p != 0; p++) {
			if (*p < vsp || *p >= vsp + frame_len)
				return FALSE;
			if (pass == 1)
				*p -= down;
		}
		if (p++ >= end)
			return FALSE;
	}
  }

  psp->ps_argvstr = (char **) ((vir_bytes) psp->ps_argvstr - down);
  psp->ps_envstr = (char **) ((vir_bytes) psp->ps_envstr - down);

  return TRUE;
}
#endif /* defined(__x86_64__) */

/*===========================================================================*
 *				libexec_random_layout			     *
 *===========================================================================*/
int libexec_random_layout(struct exec_info *execi, char *frame, vir_bytes vsp,
	vir_bytes *down)
{
/* Choose where the program, its mappings and its stack go.  'frame' is the
 * initial stack, of execi->frame_len bytes, made for address 'vsp'.  If it can
 * be moved, change it and execi->stack_high for a stack that is '*down' bytes
 * lower, and return TRUE.
 */
#if defined(__x86_64__)
  vir_bytes top = rounddown(execi->stack_high, PAGE_SIZE);

  execi->pie_base = PIE_BASE + random_offset(PIE_RANGE);
  execi->mmap_top = top - MMAP_GAP - random_offset(MMAP_RANGE);

  *down = random_offset(STACK_RANGE);
  if (*down != 0 && relocate_frame(frame, execi->frame_len, vsp, *down)) {
	execi->stack_high -= *down;
	return TRUE;
  }
#endif

  return FALSE;
}

/*===========================================================================*
 *				libexec_pie_offset			     *
 *===========================================================================*/
vir_bytes libexec_pie_offset(struct exec_info *execi)
{
/* Return the load offset for a program without an ELF interpreter: zero, unless
 * it can be loaded anywhere (ET_DYN).
 */
  const Elf_Ehdr *ehdr = (Elf_Ehdr *) execi->hdr;
  const Elf_Phdr *phdr;
  vir_bytes base, align = PAGE_SIZE;
  int i;

  if (libexec_check_elf(execi) != OK || ehdr->e_type != ET_DYN)
	return 0;

  base = execi->pie_base != 0 ? execi->pie_base : PIE_BASE;

  phdr = (const Elf_Phdr *) (execi->hdr + ehdr->e_phoff);
  for (i = 0; i < ehdr->e_phnum; i++) {
	if (phdr[i].p_type == PT_LOAD && phdr[i].p_align > align &&
	    powerof2(phdr[i].p_align) && phdr[i].p_align <= base)
		align = phdr[i].p_align;
  }

  return rounddown(base, align);
}
