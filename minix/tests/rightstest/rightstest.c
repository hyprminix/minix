/* Test the limits on what system services can do.
 *
 * This service runs as root and has some powerful kernel calls (see
 * rightstest.conf).  All tests are done while it starts: if anything is allowed
 * that should not be, it fails to start.  What it tries is harmless on a system
 * that does allow it.
 */
#include <minix/drivers.h>
#include <minix/ds.h>
#include <minix/rs.h>
#include <minix/vm.h>
#include <machine/pci.h>
#include <machine/vmparam.h>
#include <sys/mman.h>
#include <signal.h>

static int errors;

static void
check(const char * what, int r, int expected)
{

	if (r == expected)
		return;
	printf("rightstest: %s: got %d, expected %d\n", what, r, expected);
	errors++;
}

/* Add a range of physical memory to our own rights. */
static int
add_mem(phys_bytes base, phys_bytes limit)
{
	struct minix_mem_range mr;

	memset(&mr, 0, sizeof(mr));
	mr.mr_base = base;
	mr.mr_limit = limit;
	return sys_privctl(SELF, SYS_PRIV_ADD_MEM, &mr);
}

static void
test_privctl(void)
{
	struct io_range ior;

	/* The management of processes is for RS. */
	check("privctl update",
	    sys_privctl(SELF, SYS_PRIV_UPDATE_SYS, NULL), EPERM);

	/* Not for a user process: all of them would get it. */
	ior.ior_base = 0x80;
	ior.ior_limit = 0x80;
	check("I/O port for init",
	    sys_privctl(INIT_PROC_NR, SYS_PRIV_ADD_IO, &ior), EPERM);
	check("I/O port for myself",
	    sys_privctl(SELF, SYS_PRIV_ADD_IO, &ior), OK);

#if defined(__i386__) || defined(__x86_64__)
	/* RAM is off limits, also as part of a larger range. */
	check("RAM", add_mem(0x1000000, 0x1000fff), EPERM);
	check("RAM at 1 MB", add_mem(0xff000, 0x100000), EPERM);
	check("all memory", add_mem(0, (phys_bytes)-1), EPERM);
	check("reversed range", add_mem(0xb8fff, 0xb8000), EINVAL);
	check("video memory", add_mem(0xb8000, 0xb8fff), OK);
#endif
}

static void
test_kill(void)
{

	check("negative signal", sys_kill(DS_PROC_NR, -1), EINVAL);
	check("signal to a service", sys_kill(DS_PROC_NR, SIGCHLD), EPERM);
}

/* A service that runs as root is not allowed to manage services. */
static void
test_rs(void)
{
	message m;

	/* There is no request at this address: EFAULT if we were allowed to. */
	memset(&m, 0, sizeof(m));
	check("RS_UP", _taskcall(RS_PROC_NR, RS_UP, &m), EPERM);
}

/* Only the memory of a process that waits for us can be accessed. */
static void
test_copy(void)
{
	static char buf[16];

	check("copy from init", sys_clientcopy(INIT_PROC_NR, PAGE_SIZE, SELF,
	    (vir_bytes)buf, sizeof(buf)), EPERM);
	check("copy to init", sys_clientcopy(SELF, (vir_bytes)buf, INIT_PROC_NR,
	    PAGE_SIZE, sizeof(buf)), EPERM);
	check("copy from DS", sys_clientcopy(DS_PROC_NR, PAGE_SIZE, SELF,
	    (vir_bytes)buf, sizeof(buf)), EPERM);
	check("copy between others", sys_clientcopy(INIT_PROC_NR, PAGE_SIZE,
	    INIT_PROC_NR, PAGE_SIZE, sizeof(buf)), EPERM);
	check("copy from the kernel", sys_clientcopy(SYSTEM, PAGE_SIZE, SELF,
	    (vir_bytes)buf, sizeof(buf)), EINVAL);
}

static void
test_remap(void)
{
	void *p;

	/* In a service the error codes are negative, but errno is not. */
	errno = 0;
	p = vm_remap(sef_self(), DS_PROC_NR, NULL, (void *)PAGE_SIZE,
	    PAGE_SIZE);
	check("map memory of DS", p == MAP_FAILED ? -errno : OK, EPERM);
}

/* Without PCI devices in our configuration, we get none. */
static void
test_pci(void)
{
	endpoint_t pci;
	message m;
	int devind, val;

	if (ds_retrieve_label_endpt("pci", &pci) != OK)
		return;

	memset(&m, 0, sizeof(m));
	if (_taskcall(pci, BUSC_PCI_FIRST_DEV, &m) != OK)
		return;
	devind = m.m1_i1;

	memset(&m, 0, sizeof(m));
	m.m1_i1 = devind;
	check("reserve a PCI device", _taskcall(pci, BUSC_PCI_RESERVE, &m),
	    EPERM);

	/* Reading is fine.  Write the same value again. */
	memset(&m, 0, sizeof(m));
	m.m2_i1 = devind;
	m.m2_i2 = PCI_ILR;
	check("read a PCI register", _taskcall(pci, BUSC_PCI_ATTR_R8, &m), OK);
	val = m.m2_l1;

	memset(&m, 0, sizeof(m));
	m.m2_i1 = devind;
	m.m2_i2 = PCI_ILR;
	m.m2_l1 = val;
	check("write a PCI register", _taskcall(pci, BUSC_PCI_ATTR_W8, &m),
	    EPERM);
}

static int
init(int __unused type, sef_init_info_t * __unused info)
{

	test_privctl();
	test_kill();
	test_rs();
	test_copy();
	test_remap();
	test_pci();

	return errors ? EGENERIC : OK;
}

static void
got_signal(int sig)
{

	if (sig == SIGTERM)
		sef_exit(0);
}

int
main(void)
{
	message m;
	int r, status;

	sef_setcb_init_fresh(init);
	sef_setcb_signal_handler(got_signal);
	sef_startup();

	for (;;) {
		if ((r = sef_receive_status(ANY, &m, &status)) != OK)
			panic("rightstest: receive failed: %d", r);
	}
}
