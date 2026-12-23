# Symmetric multiprocessing: on by default on amd64, CONFIG_SMP=no turns it
# off. For the kernel and SCHED only, which must agree on both settings.
# Include before <bsd.own.mk>. After a change, clean both object
# directories: make does not notice it.
#
# Services that include the kernel's process table (IS, procfs, ...) are
# built without these. The table is the same for them up to 32 CPUs.
.if ${MACHINE_ARCH} == "x86_64"
CONFIG_SMP?=		yes
.if ${CONFIG_SMP} != "no"
CONFIG_MAX_CPUS?=	8
.endif
.endif
